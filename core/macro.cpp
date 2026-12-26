#include "macro.hpp"
#include <cstring>
#include <stdexcept>
namespace macro {
using sim::Event;
size_t firstAt(std::vector<Event> const& e, int t) { return std::lower_bound(e.begin(), e.end(), t, [](Event const& a, int v) { return a.tick < v; }) - e.begin(); }
static size_t fixAt(std::vector<Fix> const& e, int t) { return std::lower_bound(e.begin(), e.end(), t, [](Fix const& a, int v) { return a.tick < v; }) - e.begin(); }

std::string stateDiff(uint16_t a, uint16_t b) {
    std::string o; if (!(a & 1) || !(b & 1)) return o;
    auto say = [&](int mask, char const* n) { if ((a ^ b) & mask) o += (o.empty() ? "" : ", ") + std::string(n); };
    say(7 << 1, "gamemode"); say(7 << 4, "speed"); say(1 << 7, "gravity"); say(1 << 8, "size"); say(1 << 9, "direction"); say(1 << 10, "rotation"); say(1 << 11, "dash"); return o;
}
bool Take::input(int t, bool down, bool p2, double frac, int button) { if (!down && !held(p2, button)) return false; events.push_back({t, down, p2, frac, uint8_t(button)}); return true; }
void Take::rewind(int t) { events.resize(firstAt(events, t)); fixes.resize(fixAt(fixes, t)); std::erase_if(picks, [t](Pick const& p) { return p.tick >= t; }); length = std::min(length, t); }
void Take::reconcile(int t, std::vector<Event> const& like, size_t n) { for (int q = 0; q < 2; q++) for (int b = 0; b < 3; b++) if (bool want = macro::held(like, n, q, b); held(q, b) != want) events.push_back({t, want, bool(q), 0, uint8_t(b)}); }

static constexpr char kMagic[4] = {'N', 'P', 'M', '2'}; // files starting NPM1 (up to v0.2) are read as well
struct Out {
    std::vector<uint8_t> b;
    void u(uint64_t v) { do { b.push_back(uint8_t((v & 127) | (v > 127 ? 128 : 0))); v >>= 7; } while (v); }
    void i(int64_t v) { u(uint64_t(v) << 1 ^ uint64_t(v >> 63)); }
    template <class T> void raw(T v) { uint8_t t[sizeof v]; std::memcpy(t, &v, sizeof v); b.insert(b.end(), t, t + sizeof v); }
    void s(std::string const& v, size_t max = 200) { size_t n = std::min(v.size(), max); u(n); b.insert(b.end(), v.begin(), v.begin() + n); }
};
struct In {
    uint8_t const *p, *e;
    void need(size_t n) { if (size_t(e - p) < n) throw std::runtime_error("truncated"); }
    uint64_t u() { uint64_t v = 0; for (int s = 0; s < 64; s += 7) { need(1); uint8_t c = *p++; v |= uint64_t(c & 127) << s; if (c < 128) return v; } throw std::runtime_error("varint"); }
    int64_t i() { uint64_t v = u(); return int64_t(v >> 1) ^ -int64_t(v & 1); }
    template <class T> T raw() { need(sizeof(T)); T v; std::memcpy(&v, p, sizeof v); p += sizeof v; return v; }
    std::string s() { size_t n = u(); need(n); std::string v(p, p + n); p += n; return v; }
    int tick() { uint64_t v = u(); if (v > 100000000) throw std::runtime_error("tick"); return int(v); }
};
static void head(Out& o, Macro const& m) {
    o.b.insert(o.b.end(), kMagic, kMagic + 4); o.s(m.name); o.s(m.level); o.i(m.levelId); o.i(m.created); o.u(uint64_t(std::max(0, m.length))); o.u(m.events.size()); o.raw(m.percent); o.u(m.complete | m.twoPlayer << 1);
}
static int head(In& r, Header& h, bool* two = nullptr) {
    r.need(4); int v = r.p[3] - '0'; if (std::memcmp(r.p, kMagic, 3) || v < 1 || v > 2) throw std::runtime_error("magic"); r.p += 4;
    h.name = r.s(); h.level = r.s(); h.levelId = int(r.i()); h.created = r.i(); h.length = r.tick(); h.inputs = uint32_t(r.u()); h.percent = r.raw<float>(); auto f = r.u(); h.complete = f & 1; if (two) *two = f & 2; return v;
}
std::vector<uint8_t> save(Macro const& m) {
    Out o; head(o, m); int t = 0;
    // most inputs need two or three bytes; the sub-frame position is stored only when there is one
    for (auto& e : m.events) { uint32_t f = uint32_t(std::clamp(e.frac * 65536, 0.0, 65535.0)); o.u(uint64_t(std::max(0, e.tick - t)) << 5 | uint64_t(e.button & 3) << 3 | uint64_t(e.down) | uint64_t(e.p2) << 1 | uint64_t(f > 0) << 2); if (f) o.raw(uint16_t(f)); t = std::max(t, e.tick); }
    o.u(m.fixes.size()); t = 0; for (auto& f : m.fixes) { o.u(uint64_t(std::max(0, f.tick - t)) << 2 | uint64_t(f.xv != 0) << 1 | uint64_t(f.p2)); t = std::max(t, f.tick); o.raw(f.x); o.raw(f.y); o.raw(f.vy); o.raw(f.rot); o.raw(f.state); if (f.xv != 0) o.raw(f.xv); }
    o.u(m.notes.size()); for (auto& [k, v] : m.notes) { o.u(uint64_t(std::max(0, k))); o.s(v); }
    o.raw(m.seed); o.u(m.picks.size()); for (auto& p : m.picks) { o.u(uint64_t(std::max(0, p.tick)) << 1 | uint64_t(p.p2)); o.raw(p.x); o.raw(p.y); } return o.b; // the last part is missing in files from before v0.4
}
bool header(std::vector<uint8_t> const& d, Header& h) { try { In r{d.data(), d.data() + d.size()}; head(r, h); return true; } catch (std::exception const&) { return false; } }
bool load(std::vector<uint8_t> const& d, Macro& out) {
    try {
        In r{d.data(), d.data() + d.size()}; Header h; Macro m; bool old = head(r, h, &m.twoPlayer) == 1;
        m.name = h.name; m.level = h.level; m.levelId = h.levelId; m.created = h.created; m.length = h.length; m.percent = h.percent; m.complete = h.complete;
        int64_t t = 0; auto add = [&](uint64_t v) { t += int64_t(std::min<uint64_t>(v, 200000000)); if (t > 100000000) throw std::runtime_error("tick"); return int(t); };
        if (h.inputs > d.size()) return false;
        for (uint32_t i = 0; i < h.inputs; i++) { auto v = r.u(); Event e{add(v >> (old ? 3 : 5)), bool(v & 1), bool(v & 2)}; if (!old) e.button = uint8_t(std::min<uint64_t>(v >> 3 & 3, 2)); if (v & 4) e.frac = r.raw<uint16_t>() / 65536.0; m.events.push_back(e); }
        auto n = r.u(); if (n > d.size()) return false; t = 0;
        for (uint64_t i = 0; i < n; i++) { auto v = r.u(); Fix f; f.tick = add(v >> (old ? 1 : 2)); f.p2 = v & 1; f.x = r.raw<float>(); f.y = r.raw<float>(); f.vy = r.raw<double>(); f.rot = r.raw<float>(); if (!old) { f.state = r.raw<uint16_t>(); if (v & 2) f.xv = r.raw<float>(); } if (!std::isfinite(f.xv) || !std::isfinite(f.x) || !std::isfinite(f.y) || !std::isfinite(f.vy) || !std::isfinite(f.rot)) return false; m.fixes.push_back(f); }
        n = r.u(); if (n > d.size()) return false; for (uint64_t i = 0; i < n; i++) { int k = r.tick(); m.notes[k] = r.s(); }
        if (!old) m.seed = r.raw<uint64_t>();
        if (!old && r.p < r.e) { n = r.u(); if (n > d.size()) return false; for (uint64_t i = 0; i < n; i++) { auto v = r.u(); if (v >> 1 > 100000000) return false; Pick p; p.tick = int(v >> 1); p.p2 = v & 1; p.x = r.raw<float>(); p.y = r.raw<float>(); if (!std::isfinite(p.x) || !std::isfinite(p.y)) return false; m.picks.push_back(p); } }
        out = std::move(m); return true;
    } catch (std::exception const&) { return false; }
}
static void changed(Macro& m, int tick) { std::erase_if(m.picks, [tick](Pick const& p) { return p.tick >= tick; }); m.fixes.resize(fixAt(m.fixes, tick)); m.length = std::max(m.length, m.events.empty() ? 0 : m.events.back().tick + 1); m.complete = false; }
int move(Macro& m, int i, int by) {
    if (i < 0 || i >= int(m.events.size())) return i;
    auto& e = m.events[i]; int was = e.tick, lo = 0, hi = 100000000; // inputs of one button may not pass or meet each other
    for (int j = i - 1; j >= 0; j--) if (m.events[j].p2 == e.p2 && m.events[j].button == e.button) { lo = m.events[j].tick + 1; break; }
    for (size_t j = i + 1; j < m.events.size(); j++) if (m.events[j].p2 == e.p2 && m.events[j].button == e.button) { hi = m.events[j].tick - 1; break; }
    if (lo > hi) return i;
    e.tick = std::clamp(e.tick + by, lo, hi); if (e.tick == was) return i; e.frac = 0; int now = e.tick;
    if (auto n = m.notes.extract(was)) { n.key() = now; m.notes.insert(std::move(n)); }
    while (i > 0 && m.events[i - 1].tick > now) { std::swap(m.events[i], m.events[i - 1]); i--; }
    while (i + 1 < int(m.events.size()) && m.events[i + 1].tick < now) { std::swap(m.events[i], m.events[i + 1]); i++; }
    changed(m, std::min(was, now)); return i;
}
int insert(Macro& m, int t, bool down, bool p2, int button) { t = std::max(0, t); auto at = m.events.begin() + firstAt(m.events, t + 1); int i = int(at - m.events.begin()); m.events.insert(at, {t, down, p2, 0, uint8_t(button)}); changed(m, t); return i; }
int erase(Macro& m, int i) { if (i < 0 || i >= int(m.events.size())) return i; int t = m.events[i].tick; m.events.erase(m.events.begin() + i); m.notes.erase(t); changed(m, t); return std::min(i, int(m.events.size()) - 1); }
int flip(Macro& m, int i) { if (i >= 0 && i < int(m.events.size())) { m.events[i].down = !m.events[i].down; changed(m, m.events[i].tick); } return i; }
Macro splice(Macro const& m, Take const& t, int from, int to) {
    Macro o = m; o.events.resize(firstAt(m.events, from)); o.fixes.resize(fixAt(m.fixes, from));
    for (size_t i = firstAt(t.events, from); i < t.events.size() && t.events[i].tick < to; i++) o.events.push_back(t.events[i]);
    for (size_t i = fixAt(t.fixes, from); i < t.fixes.size() && t.fixes[i].tick < to; i++) o.fixes.push_back(t.fixes[i]);
    if (to < (1 << 29)) { // the old ending picks up with whatever it was holding at that point
        Take a; a.events = std::move(o.events); a.reconcile(to, m.events, firstAt(m.events, to)); o.events = std::move(a.events);
        o.events.insert(o.events.end(), m.events.begin() + firstAt(m.events, to), m.events.end());
    } else o.length = t.length;
    std::erase_if(o.picks, [&](Pick const& p) { return p.tick >= from && p.tick < to; }); for (auto& p : t.picks) if (p.tick >= from && p.tick < to) o.picks.push_back(p);
    std::stable_sort(o.picks.begin(), o.picks.end(), [](Pick const& a, Pick const& b) { return a.tick < b.tick; });
    for (auto i = o.notes.lower_bound(from); i != o.notes.end() && i->first < to;) i = o.notes.erase(i);
    return o;
}
std::string safeName(std::string s) {
    std::string o; for (unsigned char c : s) if (c >= 32 && !std::strchr("/\\:*?\"<>|", c)) o += char(c); 
    while (!o.empty() && (o.back() == ' ' || o.back() == '.')) o.pop_back(); while (!o.empty() && (o[0] == '.' || o[0] == ' ')) o.erase(0, 1);
    if (o.size() > 48) { o.resize(48); while (!o.empty() && (uint8_t(o.back()) & 0xC0) == 0x80) o.pop_back(); if (!o.empty() && uint8_t(o.back()) >= 0xC0) o.pop_back(); }
    return o.empty() ? "Macro" : o;
}
}
