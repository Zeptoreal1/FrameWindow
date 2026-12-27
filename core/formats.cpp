#include "formats.hpp"
#include <algorithm>
#include <cstdlib>
#include <cstring>
#include <map>
#include <memory>
#include <stdexcept>
namespace formats {
namespace {
struct Val {
    enum T { Nil, Bool, Num, Str, Arr, Map } t = Nil; double n = 0; std::string s; std::vector<Val> a; std::map<std::string, Val> m;
    Val const* get(char const* k) const { auto i = m.find(k); return i == m.end() ? nullptr : &i->second; }
    double num(char const* k, double d) const { auto v = get(k); return v && (v->t == Num || v->t == Bool) ? v->n : d; }
};
struct Rd {
    uint8_t const* p; uint8_t const* e;
    void need(size_t n) { if (size_t(e - p) < n) throw std::runtime_error("file is truncated"); }
    uint8_t u8() { need(1); return *p++; }
    uint64_t be(int n) { need(n); uint64_t v = 0; while (n--) v = v << 8 | *p++; return v; }
    uint64_t var() { uint64_t v = 0; for (int s = 0; s < 64; s += 7) { uint8_t b = u8(); v |= uint64_t(b & 127) << s; if (!(b & 128)) return v; } throw std::runtime_error("bad varint"); }
    std::string str(size_t n) { need(n); std::string s(p, p + n); p += n; return s; }
    std::string vstr() { return str(var()); }
};
Val pack(Rd& r, int depth = 0) {
    if (depth > 64) throw std::runtime_error("nested too deeply");
    auto num = [](double d) { Val v; v.t = Val::Num; v.n = d; return v; };
    auto str = [&](size_t n) { Val v; v.t = Val::Str; v.s = r.str(n); return v; };
    auto arr = [&](size_t n) { Val v; v.t = Val::Arr; for (size_t i = 0; i < n; i++) v.a.push_back(pack(r, depth + 1)); return v; };
    auto map = [&](size_t n) { Val v; v.t = Val::Map; for (size_t i = 0; i < n; i++) { auto k = pack(r, depth + 1); v.m[k.s] = pack(r, depth + 1); } return v; };
    uint8_t c = r.u8();
    if (c < 0x80) return num(c);
    if (c < 0x90) return map(c & 15);
    if (c < 0xa0) return arr(c & 15);
    if (c < 0xc0) return str(c & 31);
    if (c >= 0xe0) return num(int8_t(c));
    switch (c) {
        case 0xc0: return {};
        case 0xc2: case 0xc3: { Val v; v.t = Val::Bool; v.n = c & 1; return v; }
        case 0xc4: case 0xd9: return str(r.u8());
        case 0xc5: case 0xda: return str(r.be(2));
        case 0xc6: case 0xdb: return str(r.be(4));
        case 0xca: { uint32_t u = uint32_t(r.be(4)); float f; std::memcpy(&f, &u, 4); return num(f); }
        case 0xcb: { uint64_t u = r.be(8); double f; std::memcpy(&f, &u, 8); return num(f); }
        case 0xcc: return num(double(r.be(1))); case 0xcd: return num(double(r.be(2)));
        case 0xce: return num(double(r.be(4))); case 0xcf: return num(double(r.be(8)));
        case 0xd0: return num(int8_t(r.be(1))); case 0xd1: return num(int16_t(r.be(2)));
        case 0xd2: return num(int32_t(r.be(4))); case 0xd3: return num(double(int64_t(r.be(8))));
        case 0xdc: return arr(r.be(2)); case 0xdd: return arr(r.be(4));
        case 0xde: return map(r.be(2)); case 0xdf: return map(r.be(4));
    }
    throw std::runtime_error("unsupported msgpack type");
}
struct Js {
    char const* p; char const* e;
    void ws() { while (p < e && std::strchr(" \t\r\n", *p) && *p) p++; }
    char peek() { ws(); if (p >= e) throw std::runtime_error("JSON ends early"); return *p; }
    void eat(char c) { if (peek() != c) throw std::runtime_error("malformed JSON"); p++; }
    std::string str() { eat('"'); std::string o; while (p < e && *p != '"') { if (*p == '\\' && p + 1 < e) p++; o += *p++; } eat('"'); return o; }
    Val val(int d = 0) {
        if (d > 64) throw std::runtime_error("nested too deeply");
        Val v; char c = peek();
        if (c == '{') { v.t = Val::Map; p++; if (peek() == '}') { p++; return v; } while (true) { auto k = str(); eat(':'); v.m[k] = val(d + 1); if (peek() == ',') { p++; peek(); continue; } eat('}'); return v; } }
        if (c == '[') { v.t = Val::Arr; p++; if (peek() == ']') { p++; return v; } while (true) { v.a.push_back(val(d + 1)); if (peek() == ',') { p++; continue; } eat(']'); return v; } }
        if (c == '"') { v.t = Val::Str; v.s = str(); return v; }
        for (auto [w, b] : {std::pair{"true", 1}, {"false", 0}, {"null", -1}}) if (size_t(e - p) >= std::strlen(w) && !std::strncmp(p, w, std::strlen(w))) { p += std::strlen(w); if (b >= 0) { v.t = Val::Bool; v.n = b; } return v; }
        char* q; std::string tmp(p, std::min<size_t>(e - p, 40)); v.n = std::strtod(tmp.c_str(), &q); if (q == tmp.c_str()) throw std::runtime_error("malformed JSON");
        p += q - tmp.c_str(); v.t = Val::Num; return v;
    }
};
void addTree(Macro& m, Val const& v) {
    m.fps = v.num("framerate", v.num("fps", 240)); m.platformer = v.num("platformer", 0);
    auto in = v.get("inputs"); if (!in) in = v.get("macro"); if (!in) in = v.get("events");
    if (!in || in->t != Val::Arr) throw std::runtime_error("no input list in this file");
    for (auto& i : in->a) {
        if (i.t != Val::Map) continue;
        if (i.get("player_1") || i.get("player_2")) { // TASBot
            for (int p = 0; p < 2; p++) if (auto q = i.get(p ? "player_2" : "player_1")) { int c = int(q->num("click", 0)); if (c) m.events.push_back({int(i.num("frame", 0)), c == 1, p == 1}); }
            continue;
        }
        int b = int(i.num("btn", i.num("button", 1))); if (b < 1 || b > 3) continue; m.platformer |= b > 1;
        m.events.push_back({int(i.num("frame", 0)), i.num("down", i.num("hold", 0)) != 0, i.num("2p", i.num("player2", 0)) != 0, 0, uint8_t(b - 1)});
    }
}
}
Macro readMacro(std::vector<uint8_t> const& d) {
    Macro m;
    try {
        if (d.size() > 4 && !std::memcmp(d.data(), "GDR", 3)) {
            m.format = "gdr2"; Rd r{d.data() + 3, d.data() + d.size()};
            r.var(); bool ext = !r.vstr().empty(); r.vstr(); r.vstr(); r.be(4); r.var();
            uint64_t f = r.be(8); std::memcpy(&m.fps, &f, 8);
            r.var(); r.var(); r.var(); m.platformer = r.var(); r.vstr(); r.var(); r.var(); r.vstr();
            r.str(r.var()); for (auto n = r.var(); n--;) r.var();
            uint64_t n = r.var(), p1 = r.var(), at = 0;
            for (uint64_t i = 0; i < n; i++) {
                if (i == p1) at = 0;
                uint64_t c = r.var(); int btn = m.platformer ? int(c >> 1 & 3) : 1;
                at += m.platformer ? c >> 3 : c >> 1;
                if (ext) r.str(r.var());
                if (btn >= 1) m.events.push_back({int(at), bool(c & 1), i >= p1, 0, uint8_t(btn - 1)});
            }
        } else {
            size_t i = 0; while (i < d.size() && std::isspace(d[i])) i++;
            if (i == d.size()) throw std::runtime_error("file is empty");
            if (d[i] == '{') { m.format = "json"; Js j{(char const*)d.data(), (char const*)d.data() + d.size()}; addTree(m, j.val()); }
            else if ((d[i] & 0xf0) == 0x80 || d[i] == 0xde || d[i] == 0xdf) { m.format = "gdr"; Rd r{d.data(), d.data() + d.size()}; addTree(m, pack(r)); }
            else if (std::string s(d.begin(), d.end()); s.starts_with("input=") || s.find("\ninput=") != s.npos) { // GD Solver: input=<tick>,<buttons>, bit 0 player 1 and bit 1 player 2
                m.format = "gdsolver"; int was = 0; for (size_t a = 0; a < s.size();) {
                    size_t b = s.find('\n', a); if (b == s.npos) b = s.size(); std::string l = s.substr(a, b - a); a = b + 1; int t = 0, now = 0;
                    if (l.starts_with("attempt=")) { m.events.clear(); was = 0; } // only the last attempt is the one that gets through
                    else if (std::sscanf(l.c_str(), "input=%d,%d", &t, &now) == 2 && t >= 0) { for (int q = 0; q < 2; q++) if ((now ^ was) >> q & 1) m.events.push_back({t, bool(now >> q & 1), q == 1}); was = now; }
                }
            }
            else {
                m.format = "text"; size_t a = 0; bool first = true;
                while (a < s.size()) {
                    size_t b = s.find('\n', a); if (b == s.npos) b = s.size();
                    std::string l = s.substr(a, b - a); a = b + 1; int dn = 0, p2 = 0; double fr = 0;
                    int c = std::sscanf(l.c_str(), "%lf %d %d", &fr, &dn, &p2);
                    if (c == 1 && first) m.fps = fr; else if (c >= 2) m.events.push_back({int(fr), dn != 0, p2 != 0});
                    else if (c > 0 || l.find_first_not_of(" \r\t#") != l.npos) { if (l[0] != '#') throw std::runtime_error("unrecognised macro format"); }
                    if (c >= 1) first = false;
                }
            }
        }
        if (!(m.fps > 0 && m.fps < 1e6)) throw std::runtime_error("invalid frame rate");
        if (m.events.empty()) throw std::runtime_error("macro has no jump inputs");
        if (m.fps != 240) for (auto& e : m.events) { double t = e.tick * 240.0 / m.fps; e.tick = int(t + 1e-6); e.frac = std::max(0.0, t - e.tick); if (e.frac < 1e-4) e.frac = 0; }
        std::stable_sort(m.events.begin(), m.events.end(), [](auto& a, auto& b) { return a.tick + a.frac < b.tick + b.frac; });
        // repeated presses/releases carry no input
        bool h[2][3] = {}; std::erase_if(m.events, [&](auto& e) { auto& now = h[e.p2][e.button]; if (now == e.down) return true; now = e.down; return false; });
    } catch (std::exception const& e) { m.error = e.what(); m.events.clear(); }
    return m;
}
std::vector<uint8_t> writeGdr2(std::vector<sim::Event> const& ev, std::string const& name, int id, int ver) {
    std::vector<uint8_t> o{'G', 'D', 'R'};
    auto var = [&](uint64_t v) { while (v > 127) { o.push_back(v & 127 | 128); v >>= 7; } o.push_back(uint8_t(v)); };
    auto str = [&](std::string const& s) { var(s.size()); o.insert(o.end(), s.begin(), s.end()); };
    auto be = [&](uint64_t v, int n) { while (n--) o.push_back(uint8_t(v >> (8 * n))); };
    var(2); str(""); str(""); str("");
    float dur = ev.empty() ? 0 : ev.back().tick / 240.f; uint32_t u; std::memcpy(&u, &dur, 4); be(u, 4);
    var(ver); double f = 240; uint64_t q; std::memcpy(&q, &f, 8); be(q, 8);
    bool plat = std::any_of(ev.begin(), ev.end(), [](auto& e) { return e.button != sim::kJump; }); // only then do inputs carry a button
    var(0); var(0); var(0); var(plat); str("Hairline"); var(1); var(id); str(name); var(0); var(0);
    var(ev.size()); var(std::count_if(ev.begin(), ev.end(), [](auto& e) { return !e.p2; }));
    for (bool p2 : {false, true}) { int at = 0; for (auto& e : ev) if (e.p2 == p2) { uint64_t d = uint64_t(e.tick - at); var(plat ? d << 3 | uint64_t(e.button + 1) << 1 | uint64_t(e.down) : d << 1 | uint64_t(e.down)); at = e.tick; } }
    return o;
}
static std::string esc(std::string const& s) { std::string o; for (char c : s) { if (c == '"' || c == '\\') o += '\\'; if ((unsigned char)c >= 32) o += c; } return o; }
std::string checkJson(analysis::Check const& c, sim::World const& w, std::vector<sim::State> const* tr, std::string const& run, std::function<int(uint32_t)> const& gameId) {
    static char const* kinds[] = {"solid", "hazard", "slope", "orb", "pad", "gamemode portal", "gravity portal", "size portal", "speed portal", "dual portal", "teleport", "special block", "force block", "gravity trigger", "reverse trigger", "rotate trigger", "time warp", "teleport trigger", "spawn trigger"};
    static char const* modes[] = {"cube", "ship", "ball", "ufo", "wave", "robot", "spider", "swing"};
    std::string o = "{" + run; char b[400]; auto add = [&](auto... a) { std::snprintf(b, sizeof b, a...); o += b; };
    add(", \"steps\": %d, \"differing\": %d, \"corrected\": %d, \"list\": [", c.ticks, c.real, int(c.slips.size()) - c.real); int n = 0;
    for (auto& s : c.slips) if (s.real && n < 300) {
        size_t q = size_t(s.tick - 1 - c.first); bool in = tr && s.tick > c.first && q + 1 < tr->size(); auto p = in ? (*tr)[q].p[0] : sim::Player{}, g = in ? (*tr)[q + 1].p[0] : sim::Player{};
        add("%s\n      {\"tick\": %d, \"what\": \"%s\", \"input\": %s, \"mode\": \"%s\", \"x\": %.4f, \"y\": %.4f, \"vy\": %.4f, \"gameX\": %.4f, \"gameY\": %.4f, \"gameVy\": %.4f", n++ ? "," : "", s.tick, s.what.c_str(), s.input ? "true" : "false", modes[int(p.mode) & 7], p.x, p.y, p.vy, g.x, g.y, g.vy);
        add(", \"dx\": %.4f, \"dy\": %.4f, \"dvy\": %.4f, \"speed\": %d, \"flip\": %d, \"mini\": %d, \"hold\": %d, \"ground\": %d, \"floor\": %.0f, \"ceiling\": %.0f", s.dx[0], s.dy[0], s.dvy[0], p.speed, p.flip, p.mini, p.finger, p.ground, p.floorY, std::min(p.ceilY, 99999.f));
        if (auto k = w.find(s.by)) add(", \"object\": {\"id\": %d, \"kind\": \"%s\", \"x\": %.2f, \"y\": %.2f, \"w\": %.2f, \"h\": %.2f, \"angle\": %.3f, \"radius\": %.2f, \"moves\": %s}", gameId ? gameId(s.by) : 0, kinds[int(k->kind)], k->x, k->y, k->hw * 2, k->hh * 2, k->angle, k->radius, k->track >= 0 ? "true" : "false");
        o += "}";
    }
    return o + "]}";
}
std::string exportJson(analysis::Report const& r, nandl::Settings const& s, bool refined, std::string const& name, std::string const& check) {
    auto rows = analysis::toRows(r, refined); auto sol = nandl::solve(rows.rows, s); auto cum = nandl::cumulative(rows.rows, s);
    std::string o; char b[512];
    auto add = [&](auto... a) { std::snprintf(b, sizeof b, a...); o += b; };
    add("{\n  \"format\": \"nandl-calculator\",\n  \"version\": 1,\n  \"settings\": {\"gameFps\": %.17g, \"windowFps\": %.17g, \"respawnSeconds\": %.17g, \"timeUnit\": \"seconds\"},\n  \"frameWindows\": [\n", s.gameFps, s.windowFps, s.respawn);
    for (size_t i = 0; i < rows.rows.size(); i++) add("    {\"input\": %d, \"timePosition\": %.17g, \"frameWindow\": %.17g}%s\n", rows.rows[i].input, rows.rows[i].time, *rows.rows[i].window, i + 1 < rows.rows.size() ? "," : "");
    o += "  ],\n  \"nanPrecision\": {\n    \"level\": \"" + esc(name) + "\",\n"; if (!check.empty()) o += "    \"simulationCheck\": " + check + ",\n";
    add("    \"windowSource\": \"%s\",\n    \"modifiers\": {\"kt\": %.17g, \"ku\": %.17g, \"kc\": %.17g},\n    \"targetSeconds\": %.17g,\n", refined ? "refined sub-tick estimate" : "measured ticks", s.kt, s.ku, s.kc, s.target);
    if (sol.ok) add("    \"result\": {\"precision\": %.17g, \"lnSuccessProbability\": %.17g, \"successProbability\": %.17g, \"expectedAttempts\": %.17g, \"expectedAttemptSeconds\": %.17g, \"expectedCompletionSeconds\": %.17g},\n", sol.L, sol.stats.logP, sol.stats.success(), std::min(sol.stats.attempts(), 1e308), sol.stats.attemptTime, sol.stats.total());
    else o += "    \"result\": null,\n    \"error\": \"" + esc(sol.error) + "\",\n";
    int hist[8] = {}; for (int e : rows.event) hist[analysis::bucket(r.windows[e].ticks())]++;
    add("    \"distribution\": {\"1\": %d, \"2\": %d, \"3\": %d, \"4\": %d, \"5-6\": %d, \"7-8\": %d, \"9-12\": %d, \"13+\": %d},\n    \"events\": [\n", hist[0], hist[1], hist[2], hist[3], hist[4], hist[5], hist[6], hist[7]);
    int base = r.checkpoints.empty() ? 0 : r.checkpoints[0].tick; std::map<int, int> row; for (size_t i = 0; i < rows.event.size(); i++) row[rows.event[i]] = int(i);
    for (size_t i = 0; i < r.events.size(); i++) {
        auto& e = r.events[i]; auto& w = r.windows[i];
        add("      {\"tick\": %d, \"subTick\": %.6g, \"time\": %.9g, \"type\": \"%s\", \"button\": \"%s\", \"player\": %d, \"analysed\": %s", e.tick, e.frac, (e.tick - base + e.frac) / 240.0, e.down ? "press" : "release", sim::nameOf(e.button), e.p2 ? 2 : 1, w.analysed ? "true" : "false");
        if (w.analysed) {
            add(", \"measuredTicks\": %d, \"refinedTicks\": %.4f, \"searchLimited\": %s, \"budgetExceeded\": %s, \"mismatch\": %s, \"measuredInGame\": %s, \"intervals\": [", w.ticks(), w.width(), w.capLo || w.capHi ? "true" : "false", w.incomplete ? "true" : "false", w.suspect ? "true" : "false", w.real ? "true" : "false");
            for (size_t k = 0; k < w.parts.size(); k++) add("%s{\"earliest\": %d, \"latest\": %d, \"refinedEarliest\": %.4f, \"refinedLatest\": %.4f}", k ? ", " : "", w.parts[k].lo, w.parts[k].hi, w.parts[k].rlo, w.parts[k].rhi);
            o += "]";
        }
        if (auto it = row.find(int(i)); it != row.end()) add(", \"input\": %d, \"cumulativePrecision\": %.9g", it->second + 1, cum[it->second]);
        o += i + 1 < r.events.size() ? "},\n" : "}\n";
    }
    return o + "    ]\n  }\n}\n";
}
std::string exportCsv(analysis::Report const& r) {
    std::string o = "index,tick,time_s,type,button,player,measured_ticks,refined_ticks,earliest,latest,intervals\n"; char b[200]; int base = r.checkpoints.empty() ? 0 : r.checkpoints[0].tick;
    for (size_t i = 0; i < r.events.size(); i++) {
        auto& e = r.events[i]; auto& w = r.windows[i]; bool m = w.main >= 0;
        std::snprintf(b, sizeof b, "%zu,%d,%.6f,%s,%s,%d,%d,%.3f,%d,%d,%zu\n", i + 1, e.tick, (e.tick - base + e.frac) / 240.0, e.down ? "press" : "release", sim::nameOf(e.button), e.p2 ? 2 : 1, w.ticks(), w.width(), m ? w.parts[w.main].lo : 0, m ? w.parts[w.main].hi : 0, w.parts.size()); o += b;
    }
    return o;
}
std::string levelStringFromGmd(std::string const& s, std::string& name) {
    auto grab = [&](char const* k) -> std::string {
        auto a = s.find(std::string("<k>") + k + "</k>"); if (a == s.npos) return "";
        a = s.find("<s>", a); if (a == s.npos) return ""; auto b = s.find("</s>", a); return b == s.npos ? "" : s.substr(a + 3, b - a - 3);
    };
    name = grab("k2"); return grab("k4");
}
}
