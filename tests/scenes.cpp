// Runs the real analyser over demonstration levels and prints everything it produced, for tests/render.mjs.
#include "../core/formats.hpp"
#include "../core/ui.hpp"
#include "levels.hpp"
#include <chrono>
#include <cstdio>
using namespace analysis; using Lv = std::shared_ptr<Level>; using layout::Style;
static std::string esc(std::string const& s) { std::string o; for (char c : s) { if (c == '"' || c == '\\') o += '\\'; o += c; } return o; }
static std::string rgb(layout::Rgb c) { char b[32]; std::snprintf(b, sizeof b, "rgb(%d,%d,%d)", c.r, c.g, c.b); return b; }
static Params par(bool precise) { auto p = precise ? Params::precise() : Params::quick(); p.fine = precise ? 8 : 4; p.maxShift = 16; return p; }
static void objs(World const& w) { std::printf("\"objs\":["); for (size_t i = 0; i < w.objs.size(); i++) { auto& o = w.objs[i]; std::printf("%s[%d,%d,%.4f,%.4f,%g,%g,%g,%u]", i ? "," : "", int(o.kind), o.sub, o.x, o.y, o.hw, o.hh, o.radius, o.id); } std::printf("]"); }
static nandl::Solution sol; static std::vector<double> cum;
static void report(Report const& r, bool path = true) {
    auto st = layout::halves(r.windows) ? Style::Fine : Style::Sub; std::printf("\"rows\":["); for (int i = 0; i < layout::rows(st); i++) std::printf("%s[\"%s\",\"%s\"]", i ? "," : "", layout::row(st, i).name, rgb(layout::row(st, i).c).c_str()); std::printf("],");
    if (path) { std::printf("\"path\":["); for (size_t i = 0; i < r.path.size(); i++) std::printf("%s[%.2f,%.2f]", i ? "," : "", r.path[i][0], r.path[i][1]); std::printf("],"); }
    std::printf("\"death\":"); if (r.deathTick >= 0) std::printf("[%g,%g]", r.deathX, r.deathY); else std::printf("null");
    std::vector<layout::Mark> m; std::vector<int> id; for (int i = 0; i < int(r.events.size()); i++) { auto& w = r.windows[i]; size_t k = r.events[i].tick; if (!w.analysed || k >= r.path.size() || (w.main >= 0 && w.open())) continue; m.push_back({r.path[k][0], r.path[k][1], layout::text(w, st, true, !r.events[i].down).size() * 8.6f}); id.push_back(i); }
    auto L = layout::place(m, 1.f); std::printf(",\"marks\":["); 
    for (size_t i = 0; i < m.size(); i++) { auto& w = r.windows[id[i]]; std::printf("%s[%.2f,%.2f,\"%s\",\"%s\",%.2f,%.2f,%.2f,%d,%d,%.4f,[", i ? "," : "", m[i].x, m[i].y, rgb(layout::colour(w, st, true)).c_str(), layout::text(w, st, true, !r.events[id[i]].down).c_str(), L[i].x, L[i].y, L[i].scale, r.events[id[i]].tick, w.main < 0 ? -1 : layout::rowOf(w, st), w.width());
        bool a = true; for (auto& l : layout::notes(r, size_t(id[i]), st, true, 16)) { std::printf("%s[", a ? "" : ","); a = false; bool b = true; for (auto& p : l) { std::printf("%s[\"%s\",\"%s\"]", b ? "" : ",", esc(p.s).c_str(), rgb(p.c).c_str()); b = false; } std::printf("]"); } std::printf("]]"); }
    auto rows = toRows(r, true); sol = rows.rows.empty() ? nandl::Solution{} : nandl::solve(rows.rows, {}); cum = nandl::cumulative(rows.rows, {}); std::printf("],\"L\":%.4f,\"inputs\":[", sol.ok ? sol.L : 0); double a = 0; for (size_t i = 0; i < cum.size(); i++) { a += sol.stats.logp[i]; std::printf("%s[%d,%.4f,%.6f]", i ? "," : "", r.events[rows.event[i]].tick, cum[i], a / sol.stats.logP); } std::printf("]");
}
struct Clock { std::chrono::steady_clock::time_point t = std::chrono::steady_clock::now(); double ms() { return std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t).count(); } };
static void sheet(std::vector<ui::Item> const& o, char const* name, bool last = false, float w = 420, float h = 284) {
    std::printf("{\"name\":\"%s\",\"w\":%g,\"h\":%g,\"items\":[", name, w, h); for (size_t i = 0; i < o.size(); i++) { auto& t = o[i]; std::printf("%s[%d,%d,%g,%g,%g,%g,\"%s\",%d,%g,%d,\"%s\",%d,%d]", i ? "," : "", int(t.kind), t.arg, t.x, t.y, t.w, t.h, esc(t.s).c_str(), int(t.look), t.scale, int(t.align), rgb(t.c).c_str(), t.on, int(t.id)); } std::printf("]}%s\n", last ? "" : ",");
}
static void sheet(ui::Model const& m, char const* name, bool last = false) { sheet(ui::build(m), name, last); }
int main() {
    std::printf("{\"edit\":{"); double dragMs = 0; int dragN = 0;
    { // 1. the editor: spikes are dragged and every number is worked out again
        B b; auto& p = b.l.start.p[0]; p.mode = Mode::Wave; p.y = 135; p.ceilY = 300; p.ground = false; State s = b.l.start; std::vector<Event> ev; std::vector<int> turns{40, 46, 40, 48, 44, 40, 46, 38, 44}; std::vector<double> want{0, 6, 4.4, 4, 5, 3.4, 9, 2.6, 7};
        auto gates = wave(b, turns, want, ev, s, 0.975); auto lv = b.done(s.tick - 2); objs(lv->world); std::printf(",\"frames\":["); bool first = true;
        Analyzer a0(lv, par(true)); auto prev = a0.baseline(ev); a0.windowsFor(prev); auto prevL = lv; std::vector<float> at(lv->world.objs.size()); double per = 2 * speedOf(1) / 240;
        auto frame = [&](int obj, float dy, bool precise, int hold, char const* say) {
            auto l = std::make_shared<Level>(*prevL); float x = 0, y = 0; for (size_t i = 0; i < l->world.objs.size(); i++) if (int(l->world.objs[i].id) == obj) { l->world.objs[i].y = lv->world.objs[i].y + dy; x = l->world.objs[i].x; y = l->world.objs[i].y; }
            Clock c; l->world.build(); auto [d0, d1] = dirtyTicks(prev, prevL->world, l->world); Analyzer q(l, par(precise)); auto r = precise ? q.baseline(ev) : q.baseline(ev, &prev, d0, d1); if (precise) q.windowsFor(r); else { q.windowsFor(r, 0, 1 << 30, &prev, d0, d1); }
            double ms = c.ms(); if (!precise) { dragMs += ms; dragN++; } std::printf("%s{\"obj\":%d,\"x\":%.3f,\"y\":%.3f,\"ms\":%.2f,\"hold\":%d,\"say\":\"%s\",", first ? "" : ",\n", obj, x, y, ms, hold, say); first = false; report(r); std::printf("}"); prev = r; prevL = l;
        };
        frame(0, 0, true, 50, "Every ring is one input, with its frame window");
        auto drag = [&](int obj, double from, double to, int n, char const* say) { for (int i = 1; i <= n; i++) { double k = double(i) / n; k = k * k * (3 - 2 * k); frame(obj, float(from + (to - from) * k), false, 1, say); } };
        int up = int(gates[2].top); double q = -per * (4 - .25); // turn 3 has 4 frames; closing the gap from above to 0.25
        drag(up, 0, q, 130, "Dragging one spike down: 4 frames ..."); frame(up, float(q), true, 110, "... to 0.25 of a frame"); drag(up, q, q - 1.6, 30, "A hair further"); frame(up, float(q - 1.6), true, 90, "Now no timing works: x"); drag(up, q - 1.6, q, 30, "Back again"); frame(up, float(q), true, 40, "0.25 again");
        int lo = int(gates[4].top); double z = -per * (3.4 - .9); drag(lo, 0, z, 70, "Another spike: 3.4 frames ..."); frame(lo, float(z), true, 90, "... to 0.9 of a frame"); std::printf("]}"); std::fprintf(stderr, "edit: %d drag steps, %.2f ms on average\n", dragN, dragMs / dragN);
    }
    std::printf(",\n\"goal\":{");
    { // 2. Set Goal: the flag is dragged and a route is found for it
        B b; for (int i = 0; i < 44; i++) if (i < 12 || i > 13) b.block(15 + 30.f * i, 15); b.spike(315, 45); b.spike(345, 45); b.block(525, 45); b.block(615, 75); b.block(705, 105); b.block(795, 105); auto& saw = b.add(Kind::Hazard, 0, 885, 190); saw.radius = 20; b.spike(855, 45); b.spike(1005, 45); b.spike(1035, 45); b.l.start.p[0].y = 45; auto lv = b.done(1000); objs(lv->world); std::printf(",\"frames\":["); int N = 70;
        for (int f = 0; f <= N; f++) { double k = double(f) / N; k = k * k * (3 - 2 * k); double gx = 440 + k * 670, gy = 60 + 50 * std::sin(k * 3.14); auto l = std::make_shared<Level>(*lv); Clock c; auto ro = findRoute(*l, l->start, {gx, gy, 45}, 8, 250, {}); if (!ro.found) ro = findRoute(*l, l->start, {gx, gy, 45}, 4, 500, {}); l->endTick = int(gx / 311.58 * 240) + 1; auto ev = ro.found ? centre(l, ro.events, Params::quick(), {}) : ro.events; Analyzer a(l, par(f == N)); auto r = a.baseline(ev); a.windowsFor(r); std::printf("%s{\"obj\":0,\"x\":0,\"y\":0,\"goal\":[%g,%g],\"ms\":%.2f,\"hold\":%d,\"say\":\"%s\",", f ? ",\n" : "", gx, gy, c.ms(), f == N ? 70 : 3, ro.found ? "Set Goal: drag the flag, the route follows" : "No route to that spot"); report(r); std::printf("}"); }
        std::printf("]}");
    }
    std::printf(",\n\"run\":{"); Report full; int endTick = 0;
    { // 3. a whole run
        B b; auto& p0 = b.l.start.p[0]; p0.mode = Mode::Wave; p0.y = 130; p0.ceilY = 300; p0.ground = false; State s = b.l.start; std::vector<Event> ev;
        std::vector<int> turns{60, 44, 40, 46, 36, 32, 44, 40, 30, 28, 42, 46, 34, 30, 44, 40, 26, 24, 28, 30, 44, 42, 36, 34, 50, 44, 30, 34, 40, 44}; std::vector<double> want{0, 7, 5.5, 8, 4.5, 3.6, 6.5, 2.7, 3.2, 1.8, 5.2, 9, 2.2, 1.3, 4.1, 6, .9, 1.6, 2.4, .42, 7.5, 3.8, 1.9, .7, 11, 5, 2.1, .25, 4.6, 8};
        wave(b, turns, want, ev, s); int at = s.tick; float x = float(s.p[0].x), tail = x + 70; b.add(Kind::ModePortal, int(Mode::Ship), tail, 150, 17, 150);
        for (int k = 0; k < 6; k++) { auto& o = b.add(Kind::Hazard, 0, tail + 150 + 150.f * k, 150); o.radius = 22; o.track = k; Track t; for (int i = 0; i < 4800; i++) t.off.push_back({0, 70 * std::sin(i / 60.f + k * 1.7f)}); b.l.world.tracks.push_back(t); }
        float c = tail + 1120; b.add(Kind::ModePortal, int(Mode::Cube), c, 150, 17, 150); for (int k = 0; k < 6; k++) for (int q = 0; q < 3; q++) b.spike(c + 260 + 200.f * k + 30 * q, 15); endTick = int((c + 1480) / 311.58 * 240);
        auto lv = b.done(at); State from = lv->start; { size_t q = 0; while (from.tick < at) { while (q < ev.size() && ev[q].tick <= from.tick) press(from, lv->world, ev[q++].down, false, false); step(from, lv->world); } }
        auto rest = std::make_shared<Level>(*lv); rest->start = from; rest->endTick = endTick; auto ro = findRoute(*lv, from, {c + 1430, 15, 90}, 4, 800, {}); auto tailEv = centre(rest, ro.events, Params::quick(), {}); ev.insert(ev.end(), tailEv.begin(), tailEv.end()); lv->endTick = endTick;
        Clock ck; Analyzer a(lv, par(true)); full = a.baseline(ev); a.windowsFor(full); a.varyFor(full); double ms = ck.ms(); objs(lv->world); std::printf(",\"ms\":%.1f,", ms); report(full); std::printf("}"); int wrong = 0; for (size_t k = 1; k < want.size(); k++) wrong += std::abs(full.windows[k - 1].width() - want[k]) > 0.12;
        std::fprintf(stderr, "run: route %d, %zu inputs, death %d, %.0f ms precise, %d of %zu built windows measured wrong, L %.2f\n", ro.found, full.events.size(), full.deathTick, ms, wrong, want.size() - 1, sol.L); for (size_t k = 1; k < want.size(); k++) if (std::abs(full.windows[k - 1].width() - want[k]) > 0.12) std::fprintf(stderr, "  %zu want %.2f got %.2f\n", k, want[k], full.windows[k - 1].width());
        FILE* f = std::fopen("example-export.json", "w"); if (f) { auto t = formats::exportJson(full, {}, true, "Test level"); std::fwrite(t.data(), 1, t.size(), f); std::fclose(f); }
    }
    std::printf(",\n\"zig\":{"); { // a straight zigzag of two to three frame inputs, the kind that used to come out as x
        B b; auto& p0 = b.l.start.p[0]; p0.mode = Mode::Wave; p0.y = 150; p0.ceilY = 300; p0.ground = false; State s = b.l.start; std::vector<Event> ev; std::vector<int> turns{40}; std::vector<double> want{0}; for (int i = 0; i < 44; i++) { turns.push_back(26 + (i * 5) % 7); want.push_back(i % 11 == 6 ? 1.4 : i % 13 == 9 ? .8 : 2.3 + .1 * ((i * 3) % 7)); }
        wave(b, turns, want, ev, s); auto lv = b.done(s.tick - 2); Analyzer a(lv, par(true)); auto r = a.baseline(ev); a.windowsFor(r); a.varyFor(r); objs(lv->world); std::printf(","); int x = 0; for (auto& w : r.windows) x += layout::impossible(w); std::fprintf(stderr, "zig: %zu inputs, death %d, %d impossible\n", ev.size(), r.deathTick, x); report(r); std::printf("}"); }
    std::printf(",\n\"panel\":[\n"); // 4. the panel's pages, filled with the run above
    ui::Model m; m.style = Style::Sub; m.haveRun = m.choose = true; sheet(m, "1 Analyse asks how precise"); m.choose = false; m.haveResults = true; m.run = "Test level 100%"; m.runInfo = "0:20"; m.counts.assign(10, 0); int hard = 0, n = 0; for (size_t i = 0; i < full.windows.size(); i++) { auto& w = full.windows[i]; if (!w.analysed || w.main < 0 || w.open()) continue; n++; m.counts[layout::rowOf(w, Style::Sub)]++; if (w.width() < full.windows[hard].width()) hard = int(i); }
    auto& t = sol.stats; double hw = full.windows[hard].width(); auto f = [](char const* a, double v) { char b[40]; std::snprintf(b, sizeof b, a, v); return std::string(b); }; m.value = f("%.2f", sol.L); m.unit = "NaNDL precision"; m.facts = {{"Chance per try", f("%.3g%%", t.success() * 100)}, {"Average tries", f("%.0f", t.attempts())}, {"Time per try", f("%.2fs", t.attemptTime)}, {f("Hardest: #%.0f", hard + 1), f("%.2f frames", hw)}, {"That is", f("%.2f ms", layout::ms(hw))}, {"Missable at 90 FPS", f("%.0f of ", layout::atRate(full.windows, 90).miss) + f("%.0f", layout::atRate(full.windows, 90).count)}}; sheet(m, "2 Results");
    m.page = ui::Page::Macros; m.instant = m.autoSend = true; m.rows = {{"Test level 100%", f("%.0f inputs  0:20  100%%", full.events.size()), true}, {"Test level 64%", "71 inputs  0:13  64%"}, {"Test level 64% (2)", "68 inputs  0:13  64%"}, {"Other level 31%", "40 inputs  0:21  31%", false, true}}; m.selected = 0; m.section = "Grey names are from other levels"; sheet(m, "3 Macros");
    m.page = ui::Page::Edit; m.title = "Test level 100%"; m.dirty = true; m.rows.clear(); for (int i = 0; i < 5; i++) { auto& e = full.events[i]; m.rows.push_back({f("#%.0f ", i + 1) + (e.down ? "Press" : "Release") + (i == 2 ? ": wait for it" : ""), f("frame %.0f", e.tick) + f("  %.3fs", e.tick / 240.), i == 2}); } m.pages = 12; m.section = f("Re-record from %.0f", full.events[2].tick); sheet(m, "4 Edit");
    m.page = ui::Page::Goal; m.editor = true; m.flag = true; m.pages = 1; m.target = "6 frames"; m.section = "Whole level"; m.rows = {{"Input 4: 2 -> 6 ticks. Move object 18 by +0, +5 units.", "", false, false, true}, {"Input 9: 3 -> 6 ticks. Move object 41 by +0, -3 units.", "", false, false, true}, {"Input 12: 1 ticks. No single move of up to 1 block reaches 6.", "", false, false, false}}; for (auto& r : m.rows) if (!r.button) r.right.clear(); sheet(m, "5 Set Goal (editor)");
    m.page = ui::Page::Options; m.editor = false; m.frames = "Auto: sub-frame"; m.size = "100%"; m.screen = "Auto: 90"; m.rate = f("%.0f of ", layout::atRate(full.windows, 90).miss) + f("%.0f inputs under 1 frame", layout::atRate(full.windows, 90).count); sheet(m, "6 Options");
    ui::Beat b; b.level = "Deadlocked"; b.done = .374f; b.step = .62f; b.round = 41; b.seconds = 754; b.searching = true; sheet(ui::beatPage(b), "7 Auto beat at work"); ui::Beat live = b; auto card = ui::beatCard(b); b.is = ui::Beat::Is::Stuck; b.done = .714f; sheet(ui::beatPage(b), "8 Auto beat found no way");
    sheet(card, "Over the menus while it works", false, ui::kBeatW, ui::kBeatH); b.is = ui::Beat::Is::Beaten; b.note = "It is in your macros"; b.left = 14; sheet(ui::beatCard(b), "When it is done", false, ui::kBeatW, ui::kBeatH); sheet(ui::beatStrip(b), "While the run is shown", false, ui::kStripW, ui::kStripH); sheet(ui::beatWatch(live), "Under the live view", true, ui::kWatchW, ui::kWatchH); std::printf("]}\n");
}
