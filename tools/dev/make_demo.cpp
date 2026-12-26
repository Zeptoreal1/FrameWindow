// Development tool: builds the demo level and the macro that beats it.
// usage: make_demo <level string out> <macro.npm out> [inputs as text]     then tools/dev/pack_level.py turns the string into .gdlvl
// Only ordinary objects are used (spikes, saws, portals), placed so that every wave input has a chosen frame window.
#include "../../core/analyzer.hpp"
#include "../../core/formats.hpp"
#include "../../core/layout.hpp"
#include "../../core/macro.hpp"
#include <cmath>
#include <cstdio>
#include <fstream>
#include <memory>
using namespace sim; using namespace analysis;
static Level L; static std::string out; static uint32_t id = 1;
static std::string num(double v) { char b[32]; std::snprintf(b, sizeof b, "%.4f", v); std::string s = b; while (s.back() == '0') s.pop_back(); if (s.back() == '.') s.pop_back(); return s; }
static void put(int gd, double x, double y, std::string const& more = "") { out += "1," + std::to_string(gd) + ",2," + num(x) + ",3," + num(y - 90) + more + ";"; }
// what the game will read back: a position with four decimals, as a float
static Obj& add(Kind k, int sub, double x, double y, float hw, float hh) { Obj o; o.id = id++; o.kind = k; o.sub = uint8_t(sub); o.x = std::stof(num(x)); o.y = std::stof(num(y - 90)) + 90; o.hw = hw; o.hh = hh; L.world.objs.push_back(o); return L.world.objs.back(); }
static void spike(double x, double y, bool down, bool pillar = true) { // id 8, hitbox 6 x 12
    add(Kind::Hazard, 0, x, y, 3, 6); put(8, x, y, down ? ",5,1" : "");
    if (pillar) for (int i = 0; i < 25; i++) { double q = down ? y + 21 + 12 * i : y - 21 - 12 * i; if (q < 96 || q > 384) break; add(Kind::Solid, 0, x, q, 6, 6); put(1, x, q, ",32,0.4"); } // real blocks up to the edge, so there is no way round the spikes
}
static void saw(double x, double y) { add(Kind::Hazard, 0, x, y, 21.6f, 21.6f).radius = 21.6f; put(89, x, y); }
static void portal(int gd, Mode m, double x, double y) { add(Kind::ModePortal, int(m), x, y, 17, 43); put(gd, x, y); }
int main(int c, char** v) {
    if (c < 3) return 2; L.world.ground = 90; auto& p = L.start.p[0]; p.mode = Mode::Wave; p.x = 0; p.y = 105; p.floorY = 90; p.ceilY = 390; p.ground = p.standing = true; p.speed = 1;
    World none; none.ground = 90; State s = L.start; std::vector<Event> ev; double per = 2 * speedOf(1) / 240; bool hold = false;
    // the wave slides along the ground first, so it does not matter how exactly the game places it at the start
    std::vector<int> turns{150, 90, 44, 40, 46, 36, 32, 44, 40, 30, 28, 42, 46, 34, 30, 44, 40, 26, 24, 28, 30, 44, 42, 36, 34, 50, 44, 30, 34, 40, 44};
    std::vector<double> want{0, 10, 7, 5.5, 8, 4.5, 3.6, 6.5, 2.7, 3.2, 1.8, 5.2, 9, 2.2, 1.3, 4.1, 6, .9, 1.6, 2.4, .42, 7.5, 3.8, 1.9, .7, 11, 5, 2.1, .25, 4.6, 8};
    for (size_t k = 0; k < turns.size(); k++) {
        if (k) { hold = !hold; ev.push_back({s.tick, hold}); press(s, none, hold, false, false); }
        std::vector<Player> P; for (int i = 0; i < turns[k]; i++) { P.push_back(s.p[0]); step(s, none); } if (!k) continue;
        auto pair = [&](int at, double up, double down) { double x = P[at].x, hi = -1e9, lo = 1e9, h = 5; for (auto& q : P) if (std::abs(q.x - x) < h + 3) { hi = std::max(hi, q.y); lo = std::min(lo, q.y); } spike(x, hi + h + up + 6, true); if (lo - h - down - 6 > 96) spike(x, lo - h - down - 6, false); };
        int g = std::min(turns[k] - 9, turns[k] * 6 / 10); pair(g, per * want[k] / 2, per * want[k] / 2);
        for (int i = 9; i < turns[k] - 6; i += 12) if (std::abs(i - g) > 9) pair(i, 26, 26);
    }
    int at = s.tick; double tail = s.p[0].x + 70; portal(13, Mode::Ship, tail, 240);
    for (int k = 0; k < 6; k++) saw(tail + 210 + 150 * k, 240 + (k % 2 ? 45 : -45));
    for (int k = 0; k < 35; k++) { spike(tail + 90 + 30 * k, 105, false, false); spike(tail + 90 + 30 * k, 375, true, false); } // no resting on the floor or the ceiling
    double q = tail + 1190; portal(12, Mode::Cube, q, 240); L.world.build(); auto lv = std::make_shared<Level>(L);
    auto play = [&](State from, int to) { size_t n = 0; while (n < ev.size() && ev[n].tick < from.tick) n++; while (from.tick < to && !from.dead()) { while (n < ev.size() && ev[n].tick <= from.tick) press(from, lv->world, ev[n++].down, false, false); step(from, lv->world); } return from; };
    State from = play(lv->start, at); if (from.dead()) { std::printf("the wave part kills at tick %d\n", from.tick); return 1; }
    int gate = int((q + 10) / speedOf(1) * 240); auto rest = std::make_shared<Level>(*lv); rest->start = from; rest->endTick = gate; auto ro = findRoute(*lv, from, {q - 5, 240, 60}, 4, 800, {}); if (!ro.found) { std::puts("no route"); return 1; }
    auto more = centre(rest, ro.events, Params::precise(), {}); if (!more.empty() && more.back().down) more.push_back({gate, false}); ev.insert(ev.end(), more.begin(), more.end());
    // the cube: single jumps, each over three spikes that stand under the middle of it
    State u = play(from, gate + 5); while (!u.p[0].ground && !u.dead()) step(u, lv->world); for (int wait : {60, 45, 90, 30, 75, 50}) {
        for (int i = 0; i < wait; i++) step(u, lv->world); if (u.dead()) { std::puts("the ship part kills"); return 1; }
        ev.push_back({u.tick, true}); double x0 = u.p[0].x; press(u, lv->world, true, false, false); for (int i = 0; i < 12; i++) step(u, lv->world); ev.push_back({u.tick, false}); press(u, lv->world, false, false, false); while (!u.p[0].ground && !u.dead()) step(u, lv->world);
        for (int n = -1; n < 2; n++) spike((x0 + u.p[0].x) / 2 + 30 * n, 105, false, false); }
    L.world.build(); lv = std::make_shared<Level>(L); int end = int((L.world.objs.back().x + 330) / speedOf(1) * 240);
    ev.back().frac = 0.5; // letting go in a cube does nothing, but an input inside a frame makes the mod show parts of frames
    lv->endTick = end; auto P = Params::precise(); P.fine = 8; Analyzer a(lv, P); auto r = a.baseline(ev); a.windowsFor(r); int wrong = 0; std::printf("%zu inputs, dies at %d, %zu solid objects\n", ev.size(), r.deathTick, L.world.objs.size());
    // the first press comes off the ground, where being early costs nothing
    for (size_t k = 2; k < want.size(); k++) { double w = r.windows[k - 1].width(); bool bad = std::abs(w - want[k]) > .13; wrong += bad; std::printf("%g%s ", std::round(w * 100) / 100, bad ? ("(!" + num(want[k]) + ")").c_str() : ""); } std::printf("\n%d differ from the plan; the rest:", wrong); for (size_t k = want.size() - 1; k < r.windows.size(); k++) std::printf(" %s%.1f", r.windows[k].open() ? ">" : "", r.windows[k].width()); std::puts("");
    if (c > 3) { std::ofstream i(v[3]); for (auto& e : ev) i << "input=" << e.tick << ',' << e.down << '\n'; }
    macro::Macro m; m.name = "Hairline Demo 100%"; m.level = "Hairline Demo"; m.events = ev; m.length = end; m.percent = 100; m.complete = true;
    std::ofstream(v[1]) << out; auto b = macro::save(m); std::ofstream(v[2], std::ios::binary).write(reinterpret_cast<char const*>(b.data()), std::streamsize(b.size())); return wrong || r.deathTick >= 0;
}
