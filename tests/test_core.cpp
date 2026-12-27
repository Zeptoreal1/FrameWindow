#include "levels.hpp"
#include "../core/mend.hpp"
#include "../core/tape.hpp"
#include "../core/formats.hpp"
#include "../core/help.hpp"
#include <gdr/gdr.hpp>
#include <chrono>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <cstring>
#include <future>
#include <random>
#include "gameplay.hpp"
#include "measured.hpp"
#include "check.hpp"
using namespace analysis;
static int fails = 0, checks = 0;
#define CHECK(c, ...) do { checks++; if (!(c)) { fails++; std::printf("FAIL %s:%d %s  ", __FILE__, __LINE__, #c); std::printf(__VA_ARGS__); std::puts(""); } } while (0)
static char const* names[] = {"cube", "ship", "ball", "ufo", "wave", "robot", "spider", "swing"};

static void physics() {
    B b; auto lv = b.done(400);
    for (int sp = 0; sp < 5; sp++) {
        State s; s.p[0].speed = int8_t(sp); step(s, lv->world); press(s, lv->world, true, false, false); press(s, lv->world, false, false, false);
        // a tap this short is still a jump: press consumed on the tick it is held
        press(s, lv->world, true, false, false); double top = 0; int air = 0;
        step(s, lv->world); press(s, lv->world, false, false, false);
        while (!s.p[0].ground && air < 400) { step(s, lv->world); top = std::max(top, s.p[0].y); air++; }
        std::printf("  cube speed %d: apex %.2f blocks, airtime %d ticks (%.3f s), length %.2f blocks\n", sp, (top - 15) / 30, air + 1, (air + 1) / 240., (air + 1) / 240. * speedOf(sp) / 30);
        CHECK(top - 15 > 58 && top - 15 < 70, "apex %f", top);
    }
    // cube at 1x: a jump clears three spikes and never four
    for (int n : {3, 4}) {
        B c; for (int i = 0; i < n; i++) c.spike(300 + 30 * i, 15); auto l = c.done(500); int ok = 0;
        for (int t = 100; t < 260; t++) { Analyzer a(l, {}); auto r = a.baseline({{t, true}, {t + 5, false}}); ok += r.deathTick < 0; }
        std::printf("  %d spikes: %d working ticks\n", n, ok); CHECK(n == 3 ? ok > 0 : ok == 0, "%d", ok);
    }
}
// The numbers of 2.2091, worked out by hand from its constants: velocity after one tick, a flight against
// the plain sum, and what every orb and pad does to every mode.
static void numbers() {
    auto near = [](double a, double b) { return std::abs(a - b) < 6e-4; }; World none; none.build();
    static double const jump[] = {10.620032, 11.180032, 11.420032, 11.230032, 11.230032}, grav[] = {.940199, .958199, .957199, .961199, .961199}, ups[] = {251.16008, 311.58009, 387.42014, 468.00014, 576.0002};
    for (int sp = 0; sp < 5; sp++) {
        CHECK(std::abs(speedOf(sp) - ups[sp]) < 1e-3, "speed %d is %f", sp, speedOf(sp));
        State s; s.p[0].speed = int8_t(sp); press(s, none, true, false, false); double v = jump[sp], y = 15; bool ok = true;
        for (int i = 0; i < 90; i++) { step(s, none); v -= .225 * grav[sp]; v = std::round(v * 1000) / 1000; y += .225 * v; ok &= std::abs(s.p[0].vy - v) < 2e-3 && std::abs(s.p[0].y - y) < .02; }
        CHECK(ok, "speed %d flight: vy %f, by hand %f", sp, s.p[0].vy, v);
    }
    auto body = [](Mode m, bool mini, bool flip) { State s; auto& p = s.p[0]; p.mode = m; p.mini = mini; p.flip = flip; p.y = 150; p.ground = p.standing = false; if (m != Mode::Cube && m != Mode::Robot) p.ceilY = 300; return s; };
    for (int f = 0; f < 2; f++) { double d = f ? -1 : 1; // clicks and limits, both ways up
        State s = body(Mode::Ufo, false, f); press(s, none, true, false, false); step(s, none); CHECK(near(s.p[0].vy * d, 7 - .225 * .958199 * 1.2 * .5) || near(s.p[0].vy * d, 7 - .225 * .958199 * .8 * .5), "ufo click %f", s.p[0].vy);
        s = body(Mode::Ufo, true, f); press(s, none, true, false, false); step(s, none); CHECK(std::abs(s.p[0].vy * d - (8 * .85 - .225 * .958199 * 1.2 * .5 / .85)) < .06, "mini ufo click %f", s.p[0].vy);
        for (bool mini : {false, true}) for (bool hold : {true, false}) { s = body(Mode::Ship, mini, f); if (hold) press(s, none, true, false, false); double top = 0; for (int i = 0; i < 250; i++) { s.p[0].y = 150; step(s, none); top = std::max(top, std::abs(s.p[0].vy)); } CHECK(near(top, (hold ? 8 : 6.4) / (mini ? .85 : 1)), "ship limit %f", top); }
        for (bool mini : {false, true}) { s = body(Mode::Wave, mini, f); double y = s.p[0].y, x = s.p[0].x; step(s, none); CHECK(near((s.p[0].y - y) / (s.p[0].x - x), -d * (mini ? 2 : 1)), "wave slope"); }
        s = body(Mode::Swing, false, f); s.p[0].vy = 4; press(s, none, true, false, false); step(s, none); CHECK(s.p[0].flip != bool(f) && near(s.p[0].vy, 4 * .8 + d * .225 * .958199 * .4), "swing %f", s.p[0].vy);
        s = body(Mode::Ball, false, f); s.p[0].ground = true; press(s, none, true, false, false); step(s, none); CHECK(s.p[0].flip != bool(f) && !s.p[0].hold && near(s.p[0].vy, d * (11.180032 / 2 * .6 + .225 * .958199 * .6)), "ball %f", s.p[0].vy);
    }
    // orbs and pads: strength for cube ship ball ufo robot spider, normal size, 1x speed
    struct Row { Boost b; double orb[6], pad[6]; }; double const J = 11.180032;
    for (Row const& r : {Row{Boost::Yellow, {1, 1, 1, 1, .9, 1}, {1, 1, 1, 1, 1, 1}}, Row{Boost::Pink, {.72, .37, .77, .42, .72, .72}, {.65, .35, .7, .4, .65, .7}}, Row{Boost::Red, {1.38, 1, 1.34, 1.02, 1.28, 1.34}, {1.25, .63, 1.25, .6, 1.25, 1.25}}})
        for (int i = 0; i < 6; i++) {
            Mode m = (Mode[]){Mode::Cube, Mode::Ship, Mode::Ball, Mode::Ufo, Mode::Robot, Mode::Spider}[i];
            for (Kind k : {Kind::Orb, Kind::Pad}) for (bool mini : {false, true}) {
                if (mini && r.b == Boost::Red && (m == Mode::Ship || m == Mode::Ufo)) continue; // these have their own numbers
                B b; b.add(k, int(r.b), 20, 150, 18, 18); auto lv = b.done(50); State s = body(m, mini, false); step(s, lv->world); s.p[0].vy = 0; s.p[0].y = 150; bool veh = m == Mode::Ship || m == Mode::Ufo;
                if (k == Kind::Orb) { press(s, lv->world, true, false, false); }
                else { b.l.world.objs[0].x = 31; auto l2 = b.done(50); s = body(m, mini, false); for (int q = 0; q < 40 && std::abs(s.p[0].vy) < 3.5; q++) { s.p[0].y = 150; step(s, l2->world); } }
                double want = k == Kind::Orb ? J * r.orb[i] * (m == Mode::Ball || m == Mode::Spider ? .7 : 1) : 16 * r.pad[i] * (m == Mode::Ball || m == Mode::Spider ? .6 : 1); if (mini) want *= .8;
                CHECK(std::abs(s.p[0].vy - want) < 2e-3, "%s %d on mode %d mini %d: %f, by hand %f", k == Kind::Orb ? "orb" : "pad", int(r.b), i, mini, s.p[0].vy, want); (void)veh;
            }
        }
    { // blue orb: 0.8 jumps, then the flip halves it; green: flips first, so the full jump the other way; black: -15 straight down
        for (auto [b, want, flip] : {std::tuple{Boost::Blue, J * .8 / 2, true}, {Boost::Green, -J, true}, {Boost::Black, -15., false}}) { B q; q.add(Kind::Orb, int(b), 30, 150, 18, 18); auto lv = q.done(50); State s = body(Mode::Cube, false, false); step(s, lv->world); press(s, lv->world, true, false, false); CHECK(std::abs(s.p[0].vy - want) < 2e-3 && s.p[0].flip == flip, "orb %d: %f, by hand %f", int(b), s.p[0].vy, want); }
        B q; q.add(Kind::Pad, int(Boost::Blue), 31, 150, 18, 18); auto lv = q.done(50); State s = body(Mode::Cube, false, false); for (int i = 0; i < 40 && !s.p[0].flip; i++) { s.p[0].y = 150; step(s, lv->world); } CHECK(s.p[0].flip && std::abs(s.p[0].vy - 6.4) < 2e-3, "blue pad %f", s.p[0].vy);
    }
    { // a flying portal halves the speed, and ship to UFO halves it for each of the two
        B b; b.portal(Mode::Ship, 40, 150); auto lv = b.done(90); State s = body(Mode::Cube, false, false); double v = 0; while (s.p[0].mode == Mode::Cube && s.tick < 80) { s.p[0].vy = -4; s.p[0].y = 150; v = -4 - .225 * .958199; step(s, lv->world); } CHECK(near(s.p[0].vy, v / 2) || std::abs(s.p[0].vy - v / 2) < 1e-3, "ship portal %f", s.p[0].vy);
        B c; c.portal(Mode::Ufo, 40, 150); auto l2 = c.done(90); s = body(Mode::Ship, false, false); while (s.p[0].mode == Mode::Ship && s.tick < 80) { s.p[0].vy = -4; s.p[0].y = 150; v = -4 - .225 * .958199 * .8 * .4; step(s, l2->world); } CHECK(std::abs(s.p[0].vy - v / 4) < 1e-3, "ship to ufo %f, by hand %f", s.p[0].vy, v / 4);
    }
    { // spider: straight to the ceiling block's underside, or to the band when nothing is there
        B b; for (int i = 0; i < 9; i++) b.block(15 + 30 * i, 165); auto lv = b.done(90); State s = body(Mode::Spider, false, false); s.p[0].y = 13.5; s.p[0].ground = true; step(s, lv->world); press(s, lv->world, true, false, false); CHECK(std::abs(s.p[0].y - 136.5) < 1e-3 && s.p[0].flip, "spider to a block: %f", s.p[0].y);
        s = body(Mode::Spider, false, false); s.p[0].y = 13.5; step(s, none); press(s, none, true, false, false); CHECK(std::abs(s.p[0].y - 286.5) < 1e-3, "spider to the band: %f", s.p[0].y);
    }
    { // robot: holding keeps the velocity for 1.5 / 0.0225 = 67 ticks
        State s = body(Mode::Robot, false, false); s.p[0].ground = true; press(s, none, true, false, false); int n = 0; double v = s.p[0].vy; CHECK(near(v, J / 2), "robot jump %f", v); do { step(s, none); n++; } while (std::abs(s.p[0].vy - v) < 1e-9 && n < 200); CHECK(n == 68, "robot boost lasted %d ticks", n - 1);
    }
    { // running into a wall kills, landing on it does not, and a spike's box is where the game says
        B b; b.block(200, 15); auto lv = b.done(300); Analyzer a(lv, {}); auto r = a.baseline({}); CHECK(r.deathTick > 0 && r.killer == 1 && std::abs(r.deathX - (200 - 15 - 4.5)) < 1.4, "wall at %f", r.deathX);
        B c; for (int i = 0; i < 20; i++) c.block(200 + 30 * i, 15); auto l2 = c.done(400); int ok = 0; float top = 0; for (int t = 90; t < 140; t++) { Analyzer q(l2, {}); auto z = q.baseline({{t, true}, {t + 3, false}}); if (z.deathTick < 0) { ok++; top = z.path.back()[1]; } } CHECK(ok > 20 && std::abs(top - 45) < 1e-3, "%d landings at %f", ok, top);
    }
    std::printf("  %d numbers agree with hand arithmetic\n", checks - fails);
}
// A wave moves in straight lines, so delaying its turn by d ticks lowers it by exactly 2*v*d.
// That gives the true tick count of a gap by arithmetic, down to frame perfects.
static void tight() {
    double v = speedOf(1) / 240; int seen[9] = {};
    for (int k = 0; k < 400; k++) {
        double slack = 0.5 + k * 0.053, top = 180 + (k * 7 % 13) * 0.21; B b; auto& p = b.l.start.p[0]; p.mode = Mode::Wave; p.y = 200; p.ceilY = 300; p.flip = false;
        // passes x = 300 rising; the gap is [top - 10 - slack, top]
        float lo = float(top - 10 - slack); b.add(Kind::Hazard, 0, 300, float(top) + 40, 0.5f, 40); b.add(Kind::Hazard, 0, 300, lo - 40, 0.5f, 40); auto lv = b.done(300);
        auto alive = [&](int t) { double lowY = 1e9, hiY = -1e9; for (int i = 1; i <= 300; i++) { double x = i * v, y = i <= t ? 200 - i * v : 200 - t * v + (i - t) * v; if (y - 5 < 0) return false; if (std::abs(x - 300) < 5.5) { lowY = std::min(lowY, y); hiY = std::max(hiY, y); } } return hiY + 5 <= top && lowY - 5 >= lo; };
        int first = -1, n = 0; for (int t = 1; t < 230; t++) if (alive(t)) { if (first < 0) first = t; n++; }
        if (first < 0) continue;
        Analyzer a(lv, {.maxShift = 24, .lookahead = 0, .adjust = 0, .tail = 160}); auto r = a.baseline({{first, true}}); auto w = a.window(r, 0); CHECK(w.ticks() == n && w.parts.size() == 1, "slack %.2f: %d vs analytic %d", slack, w.ticks(), n); if (n < 9) seen[n]++;
    }
    std::printf("  analytic wave gaps matched:"); for (int i = 1; i < 9; i++) if (seen[i]) std::printf(" %dx %d-tick", seen[i], i); std::puts(""); CHECK(seen[1] > 5 && seen[2] > 5, "too few tight cases");
}
static void brute(std::mt19937& rng) { // integer windows == exhaustive replay when no re-timing is allowed
    int compared = 0, ones = 0;
    for (int trial = 0; trial < 60; trial++) {
        B b; Mode m = Mode(trial % 8); auto& p = b.l.start.p[0]; p.mode = m; p.y = m == Mode::Cube || m == Mode::Robot || m == Mode::Ball || m == Mode::Spider ? 15 : 150; if (m != Mode::Cube && m != Mode::Robot) p.ceilY = m == Mode::Ball ? 240 : m == Mode::Spider ? 270 : 300;
        for (int i = 0; i < 7; i++) { float x = 330 + 130.f * i + rng() % 60; if (m == Mode::Cube || m == Mode::Robot) b.spike(x, 15); else b.add(Kind::Hazard, 0, x, rng() % 2 ? 20 + rng() % 90 : 280 - rng() % 90, 5, 10 + rng() % 25); }
        auto lv = b.done(1000); auto route = findRoute(*lv, lv->start, {1150, 100, 500}, 6, 400, {});
        if (route.events.empty()) continue;
        Params q = Params::precise(); q.lookahead = 0; q.refine = 0; q.tail = 40; q.settle = false;
        Analyzer a(lv, q); auto r = a.baseline(route.events); CHECK(r.deathTick < 0 || r.deathTick > int(1150 / speedOf(1) * 240) - 2, "%s route dies at %d", names[int(m)], r.deathTick);
        a.windowsFor(r);
        for (size_t i = 0; i < r.events.size(); i++) {
            if (!r.windows[i].analysed) continue; int lo = i ? r.events[i - 1].tick + 1 - r.events[i].tick : -24; lo = std::max(lo, -24); lo = std::max(lo, -r.events[i].tick);
            std::vector<int> okd; for (int d = lo; d <= 24; d++) {
                auto e = r.events; e[i].tick += d; for (size_t j = i + 1; j < e.size() && e[j].tick <= e[j - 1].tick; j++) e[j].tick = e[j - 1].tick + 1;
                State s = lv->start; size_t k = 0; int stop = std::max(e[i].tick, r.events[i].tick) + 40; // from the very start, no checkpoints; early and late timings are judged to the same point
                if (stop < e[i].tick + 1) stop = e[i].tick + 1;
                while (s.tick < stop && !s.dead()) { while (k < e.size() && e[k].tick <= s.tick) { press(s, lv->world, e[k].down, false, false); k++; } step(s, lv->world); }
                if (!s.dead()) okd.push_back(d);
            }
            std::vector<int> got; for (auto& in : r.windows[i].parts) for (int d = in.lo; d <= in.hi; d++) got.push_back(d);
            compared++; ones += r.windows[i].ticks() == 1; CHECK(got == okd, "%s input %zu: %zu vs %zu", names[int(m)], i, got.size(), okd.size());
        }
    }
    std::printf("  %d windows equal an exhaustive from-the-start replay (%d are 1-tick)\n", compared, ones);
}
static void modes() {
    for (int m = 0; m < 8; m++) for (int variant = 0; variant < 4; variant++) { // plain, mini, flipped gravity, dual
        B b; b.portal(Mode(m), 150, 105);
        if (variant == 1) b.add(Kind::Size, 1, 180, 60, 15, 60);
        if (variant == 2) b.add(Kind::Gravity, 1, 180, 60, 12, 160);
        if (variant == 3) b.add(Kind::Dual, 1, 180, 60, 17, 160);
        bool free = m == 0 || m == 5; if (variant >= 2 && free) for (int i = 0; i < 40; i++) b.block(150 + 30 * i, 225); // a ceiling to run on
        for (int i = 0; i < 4; i++) b.spike(450 + 190 * i, 15);
        auto lv = b.done(900); auto route = findRoute(*lv, lv->start, {1100, 100, 400}, 6, 600, {});
        CHECK(route.found, "%s variant %d: no route", names[m], variant); if (!route.found) continue;
        Analyzer a(lv, Params::precise()); auto r = a.baseline(route.events); a.windowsFor(r, 0, int(1000 / 311.58 * 240)); int n = 0, z = 0, inc = 0; for (auto& w : r.windows) if (w.analysed) { n++; z += w.main < 0; inc += w.incomplete; }
        CHECK(z == 0, "%s variant %d: %d of %d inputs lost their own timing", names[m], variant, z, n);
        std::printf("  %-6s %-7s %2d inputs, %d over budget\n", names[m], (char const*[]){"", "mini", "flipped", "dual"}[variant], n, inc);
    }
}
static void rules() { // found by stepping beside another simulator (tests/compare_gdsolver.cpp)
    for (bool on : {false, true}) { // pressed between a floor and a ceiling: deadly only where the level asks for it
        B b; for (int i = 0; i < 40; i++) { b.block(15.f + 30 * i, 105); b.block(200.f + 30 * i, 155); } b.l.world.squeeze = on; auto l = b.done(300); State s; auto& p = s.p[0]; p.y = 135; p.mode = Mode::Ball; p.ceilY = 1e9f; for (int i = 0; i < 300 && !p.dead; i++) step(s, l->world); CHECK(p.dead == on, "squeeze %d: dead %d at %d", on, p.dead, s.tick);
    }
    { // which way a slope faces, for every flip and quarter turn: the game's direction number (its own rule, from the flips and rotation) against turning the solid corner by hand
        int const dirs[4][4] = {{0, 4, 3, 5}, {1, 7, 2, 6}, {2, 6, 1, 7}, {3, 5, 0, 4}}; // [flip y | flip x << 1][quarter turns clockwise]
        for (int f = 0; f < 4; f++) for (int q = 0; q < 4; q++) { int x = 1, y = -1; if (f & 2) x = -x; if (f & 1) y = -y; for (int i = 0; i < q; i++) { int t = x; x = y; y = -t; } int want = y < 0 ? (x > 0 ? 0 : 1) : (x < 0 ? 2 : 3); CHECK(slopeCorner(dirs[f][q]) == want, "flip %d, %d turns: %d, by hand %d", f, q, slopeCorner(dirs[f][q]), want); }
    }
    for (bool upside : {false, true}) { // a mini wave zigzag between slopes, recorded and analysed. With every slope upside down, as v0.4 read them, it goes wide open and everything gets a question mark
        B b; auto& p = b.l.start.p[0]; p.mode = Mode::Wave; p.mini = true; p.ceilY = 1e9f; p.ground = p.standing = false; p.x = 15; p.y = 330; State s = b.l.start; double gap = 26; int const n = 24;
        for (int i = 0; i < n; i++) { bool rise = i % 2 == 0; auto& lo = b.add(Kind::Slope, rise ? 0 : 1, 15.f + 30 + 30 * i - 15, 330 - float(gap) / 2 + 30 * 1 - 0.f, 15, 30); (void)lo; auto& hi = b.add(Kind::Slope, rise ? 2 : 3, 30.f + 30 * i, 330 + float(gap) / 2 + 30, 15, 30); (void)hi; }
        std::vector<Event> ev; bool down = false; for (int t = 0; t < 2000 && s.p[0].x < 15 + 30 * n - 4; t++) { int seg = int((s.p[0].x - 15 + speedOf(1) / 480) / 30); bool want = seg % 2 == 0; if (want != down) { ev.push_back({s.tick, want}); down = want; press(s, b.l.world, want, false, false); } step(s, b.l.world); }
        auto real = b.done(s.tick); auto tr = std::make_shared<std::vector<State>>(); State q = real->start; size_t k = 0; while (q.tick < s.tick && !q.dead()) { tr->push_back(q); while (k < ev.size() && ev[k].tick <= q.tick) press(q, real->world, ev[k++].down, false, false); step(q, real->world); } CHECK(!q.dead(), "the zigzag kills at %d", q.tick);
        auto lv = std::make_shared<Level>(*real); if (upside) for (auto& o : lv->world.objs) o.sub ^= 2; lv->world.build(); auto c = std::make_shared<Check>(follow(lv->world, *tr, ev, false)); Params P = Params::quick(); P.fine = 4; Analyzer a(lv, P); a.setTrace(tr, c); auto r = a.baseline(ev); a.windowsFor(r);
        int marked = 0, bad = 0; double most = 0; for (size_t i = 2; i + 3 < r.windows.size(); i++) { auto& w = r.windows[i]; marked += w.suspect; bad += w.main < 0; most = std::max(most, w.width()); } std::printf("  slopes %s: %zu inputs, widest %.1f frames, %d marked ?, %d without a window\n", upside ? "read upside down" : "as they are", ev.size(), most, marked, bad);
        if (upside) CHECK(marked > 10 && bad == marked && most < 12, "misread walls must show ?, not a number: %d marked, %d without, widest %.1f", marked, bad, most); else CHECK(!marked && !bad && most < 12 && !c->real, "%d marked, %d impossible, widest %.1f", marked, bad, most);
    }
    for (int how = 0; how < 3; how++) { // a trigger turns or stretches a hazard, or turns a slope, before the player gets there: the same as if it had always stood like that
        for (int seed = 0; seed < 40; seed++) { std::mt19937 g(seed); B b, c; float x = 200, y = 100.f + g() % 90, a = .3f + .01f * (g() % 90); auto& p = b.l.start.p[0]; p.mode = Mode::Wave; p.y = 135; p.ceilY = 300; p.ground = false; c.l.start = b.l.start;
            auto& o = b.add(how == 2 ? Kind::Slope : Kind::Hazard, 0, x, y, 20, 6); o.track = 0; Shape to{how == 1 ? 40.f : how == 2 ? 6.f : 20.f, how == 1 ? 12.f : how == 2 ? 20.f : 6.f, how == 0 ? a : 0, 0, uint8_t(how == 2 ? 3 : 0)}; Track t; t.start = 5; t.off.push_back({0, 0}); t.turns.push_back({20, to}); b.l.world.tracks.push_back(t);
            auto& f = c.add(how == 2 ? Kind::Slope : Kind::Hazard, to.sub, x, y, to.hw, to.hh); f.angle = to.angle; auto l = b.done(400), m = c.done(400); State s = l->start, z = m->start; for (int i = 0; i < 300; i++) { if (g() % 25 == 0) { bool d = g() & 1; press(s, l->world, d, false, false); press(z, m->world, d, false, false); } step(s, l->world); step(z, m->world); } CHECK(s.p[0].dead == z.p[0].dead && s.tick == z.tick && s.p[0].y == z.p[0].y, "shape %d seed %d: %d at %d, %d at %d", how, seed, s.p[0].dead, s.tick, z.p[0].dead, z.tick); }
    }
    { // wave and swing portals do nothing in a platformer
        B b; b.l.world.platformer = true; b.add(Kind::ModePortal, int(Mode::Wave), 0, 15, 17, 43); b.add(Kind::ModePortal, int(Mode::Swing), 0, 15, 17, 43); auto l = b.done(30); State s; for (int i = 0; i < 5; i++) step(s, l->world); CHECK(s.p[0].mode == Mode::Cube, "platformer portal"); }
    { // a size portal changes the player at once, but on the ground its hitbox only with the next move
        B b; b.add(Kind::Size, 1, 60, 15, 15, 45); auto l = b.done(300); State s; auto& p = s.p[0]; while (!p.mini && s.tick < 200) step(s, l->world); CHECK(p.mini && p.boxed == 30, "boxed %g", double(p.boxed)); step(s, l->world); CHECK(p.boxed == 0, "boxed %g", double(p.boxed)); }
    { // an object on a multiple of 100 is filed in the column below, as in the game
        Obj o; o.x = 1200; CHECK(int(double(o.x) * double(0.01f)) == 11 && int(o.x * 0.01f) == 12, "column"); }
}
static void relations() { // the width of a window after moving the input before, against working the changed run out from the start
    int n = 0, off = 0, inputs = 0; double worst = 0; for (int seed = 0; seed < 6; seed++) {
        B b; auto& p = b.l.start.p[0]; p.mode = Mode::Wave; p.y = 135; p.ceilY = 300; p.ground = false; State s = b.l.start; std::vector<Event> ev; std::vector<int> turns{40, 46, 40, 48, 44, 40, 46, 38, 44}; std::vector<double> want{0, 6, 4.4, 4, 5, 3.4, 4, 2.6, 5}; for (size_t i = 1; i < want.size(); i++) want[i] += .3 * ((seed * 7 + i * 3) % 5);
        wave(b, turns, want, ev, s, 0.975); auto lv = b.done(s.tick - 2); Params q = Params::quick(); q.fine = 4; q.maxShift = 12; Analyzer a(lv, q); auto r = a.baseline(ev); a.windowsFor(r); CHECK(a.varyFor(r, 9), "finished"); CHECK(r.vary.size() == r.windows.size(), "one each");
        for (size_t i = 1; i < r.vary.size(); i++) { auto& v = r.vary[i]; inputs += !v.at.empty(); for (auto& at : v.at) { auto e = ev; auto& m = r.windows[i - 1]; double t = e[i - 1].tick + e[i - 1].frac + m.parts[m.main].rlo + at[0]; e[i - 1].tick = int(std::floor(t + 1e-9)); e[i - 1].frac = std::max(0., t - e[i - 1].tick); if (e[i - 1].frac < 1e-6) e[i - 1].frac = 0; Analyzer z(lv, q); auto y = z.baseline(e); auto w = z.window(y, int(i)); double real = w.main >= 0 ? w.width() : 0; if (w.main < 0) for (auto& x : w.parts) real = std::max(real, x.width()); double d = std::abs(real - at[1]); worst = std::max(worst, d); off += d > .02; n++; } }
    }
    CHECK(n > 100 && !off, "%d of %d differ, worst %.3f", off, n, worst); std::printf("  %d inputs, %d timings of the one before: worst difference %.4f frames\n", inputs, n, worst);
}
static void special() {
    { // a hazard in the middle of a wave's climb: turn early to pass over it, late to pass under
        B b; auto& p = b.l.start.p[0]; p.mode = Mode::Wave; p.y = 200; p.ceilY = 300; b.add(Kind::Hazard, 0, 300, 140, 4, 6); auto lv = b.done(300); bool split = false;
        for (int t = 60; t < 150 && !split; t++) { Analyzer a(lv, {.maxShift = 30, .lookahead = 0, .adjust = 0, .tail = 180}); auto r = a.baseline({{t, true}}); if (r.deathTick >= 0) continue; auto w = a.window(r, 0); if (w.parts.size() > 1) { split = true; std::printf("  disconnected at %d:", t); for (auto& q : w.parts) std::printf(" [%d,%d]", q.lo, q.hi); std::puts(""); } }
        CHECK(split, "no disconnected case");
    }
    { // moving hazard: position must follow its track
        B b; auto& h = b.spike(400, 200); h.track = 0; Track t; t.start = 100; for (int i = 0; i < 200; i++) t.off.push_back({0, -float(i)}); b.l.world.tracks.push_back(t); auto lv = b.done(500);
        Analyzer a(lv, {}); auto r = a.baseline({}); CHECK(r.deathTick > 280 && r.deathTick < 320, "moving hazard: %d", r.deathTick);
        auto lv2 = std::make_shared<Level>(*lv); lv2->world.objs[0].track = -1; Analyzer c(lv2, {}); CHECK(c.baseline({}).deathTick < 0, "static hazard at 200 must miss");
    }
    { // slopes carry the player up and over
        B b; b.add(Kind::Slope, 0, 300, 15); b.block(330, 15); b.block(360, 15); auto lv = b.done(400); Analyzer a(lv, {}); auto r = a.baseline({}); float top = 0; for (auto& p : r.path) top = std::max(top, p[1]);
        CHECK(r.deathTick < 0 && top > 44, "slope: death %d top %f", r.deathTick, top);
    }
    { // sub-tick estimate brackets the integer count
        B b; for (int i = 0; i < 3; i++) b.spike(300 + 30 * i, 15); auto lv = b.done(400); for (int t = 150; t < 260; t++) { Analyzer a(lv, {}); auto r = a.baseline({{t, true}, {t + 5, false}}); if (r.deathTick >= 0) continue; auto w = a.window(r, 0); CHECK(w.ticks() == 14, "%d", w.ticks()); /* clear for 87 ticks, over the spikes for 74 */ std::printf("  triple spike: %d ticks, refined %.3f\n", w.ticks(), w.width()); CHECK(w.width() >= w.ticks() - 1 && w.width() <= w.ticks() + 1, "refined %f", w.width()); break; }
    }
}
static void incremental() {
    B b; b.portal(Mode::Wave, 150, 105); for (int i = 0; i < 25; i++) { b.add(Kind::Hazard, 0, 350 + 90 * i, 30, 5, 30); b.add(Kind::Hazard, 0, 395 + 90 * i, 230, 5, 50); }
    for (int i = 0; i < 3000; i++) b.block(200 + i, 700); // bulk
    auto lv = b.done(1900); auto route = findRoute(*lv, lv->start, {2550, 120, 400}, 5, 400, {}); CHECK(route.found, "route");
    Params p = Params::precise(); Analyzer a(lv, p); auto r = a.baseline(route.events); auto t0 = std::chrono::steady_clock::now(); a.windowsFor(r);
    auto ms = [&] { auto t = std::chrono::steady_clock::now(); double d = std::chrono::duration<double, std::milli>(t - t0).count(); t0 = t; return d; }; double full = ms();
    std::mt19937 g(3); int tot = 0, re = 0; double inc = 0;
    for (int q = 0; q < 12; q++) {
        auto l2 = std::make_shared<Level>(*lv); auto& o = l2->world.objs[1 + g() % 50]; o.y += int(g() % 9) - 4; o.x += int(g() % 9) - 4; l2->world.build();
        t0 = std::chrono::steady_clock::now(); auto [d0, d1] = dirtyTicks(r, lv->world, l2->world); Analyzer i(l2, p); auto x = i.baseline(r.events, &r, d0, d1); i.windowsFor(x, 0, 1 << 30, &r, d0, d1); inc += ms();
        Analyzer f(l2, p); auto y = f.baseline(r.events); f.windowsFor(y); tot += int(x.windows.size()); re += x.reused;
        CHECK(x.deathTick == y.deathTick && x.path.size() == y.path.size(), "baseline differs");
        for (size_t k = 0; k < x.windows.size(); k++) CHECK(x.windows[k].ticks() == y.windows[k].ticks() && x.windows[k].parts.size() == y.windows[k].parts.size(), "edit %d input %zu: %d vs %d", q, k, x.windows[k].ticks(), y.windows[k].ticks());
    }
    std::printf("  full %.1f ms for %zu inputs; edits avg %.1f ms, %d/%d windows reused, results identical\n", full, r.windows.size(), inc / 12, re, tot);
    // cancellation
    int n = 0; Analyzer c(lv, p, [&] { return ++n > 5; }); auto z = c.baseline(route.events); CHECK(!c.windowsFor(z), "cancel ignored");
    // trace-anchored windows equal the plain ones when the trace is this simulator's own run
    auto tr = std::make_shared<std::vector<State>>(); State s = lv->start; size_t k = 0; tr->push_back(s); while (s.tick < 1900 && !s.dead()) { while (k < r.events.size() && r.events[k].tick <= s.tick) press(s, lv->world, r.events[k++].down, false, false); step(s, lv->world); tr->push_back(s); }
    Analyzer v(lv, p); v.setTrace(tr); auto u = v.baseline(r.events); v.windowsFor(u); for (size_t j = 0; j < u.windows.size(); j++) CHECK(u.windows[j].ticks() == r.windows[j].ticks() && !u.windows[j].suspect, "trace %zu: %d vs %d", j, u.windows[j].ticks(), r.windows[j].ticks());
    auto bad = std::make_shared<std::vector<State>>(*tr); for (auto& e : *bad) if (e.tick > 900) e.p[0].y += (e.tick - 900) * 0.2; Analyzer v2(lv, p); v2.setTrace(bad); auto u2 = v2.baseline(r.events); v2.windowsFor(u2); int sus = 0; for (auto& w : u2.windows) sus += w.suspect; CHECK(sus > 0, "a path the simulator cannot reproduce must be flagged");
    auto adv = advise(lv, r, 12, Params::quick(), 300, 900, {}); for (auto& e : adv) std::printf("  %s\n", e.text.c_str()); CHECK(!adv.empty(), "no advice");
}
static void files() {
    gdr::Replay<> g("bot", 1); std::mt19937 r(5); int t = 0; for (int i = 0; i < 300; i++) { t += 1 + r() % 200; g.inputs.push_back({uint64_t(t), 1, false, i % 2 == 0}); } int q = 3; for (int i = 0; i < 80; i++) { q += 1 + r() % 700; g.inputs.push_back({uint64_t(q), 1, true, i % 2 == 0}); }
    g.duration = 12.5f; g.levelInfo = gdr::Level("Bloodbath", 10565740); auto bytes = g.exportData().unwrapOr({}); auto m = formats::readMacro(bytes);
    CHECK(m.error.empty() && m.events.size() == 380, "%s %zu", m.error.c_str(), m.events.size());
    auto back = formats::writeGdr2(m.events, "x", 1, 22091); auto z = gdr::Replay<>::importData(back); CHECK(z.isOk() && z.unwrapOr({}).inputs.size() == 380, "upstream rejects our file");
    std::string txt = "120\n10 1\n15 0\n"; auto x = formats::readMacro({txt.begin(), txt.end()}); CHECK(x.events.size() == 2 && x.events[0].tick == 20 && x.events[1].tick == 30, "text");
    { // GD Solver: lines of tick and buttons; with several attempts only the last one gets through
        auto rd = [](std::string s) { return formats::readMacro({s.begin(), s.end()}); }; auto g = rd("# solved\nattempt=1\nuntil=300\ninput=5,1\nattempt=2\ninput=10,1\ninput=20,3\ninput=30,2\ninput=31,2\ninput=40,0\n");
        CHECK(g.format == "gdsolver" && g.events.size() == 4 && g.events[0].tick == 10 && g.events[0].down && !g.events[0].p2 && g.events[1].tick == 20 && g.events[1].p2 && g.events[2].tick == 30 && !g.events[2].down && !g.events[2].p2 && g.events[3].tick == 40 && g.events[3].p2 && !g.events[3].down, "gd solver: %zu", g.events.size());
        CHECK(rd("input=3,1\ninput=9,0\n").events.size() == 2 && rd("input=x\ninput=-4,1\n").events.empty(), "gd solver without a header, or broken");
        if (auto dir = std::getenv("SOLVER")) { int n = 0, bad = 0; size_t inputs = 0; for (auto& e : std::filesystem::directory_iterator(dir)) if (e.path().extension() == ".txt") { std::ifstream f(e.path()); std::string s((std::istreambuf_iterator<char>(f)), {}); auto m = rd(s); n++; inputs += m.events.size(); bool ok = m.error.empty() && m.events.size() > 5; for (size_t i = 1; i < m.events.size(); i++) ok &= m.events[i].tick >= m.events[i - 1].tick; bad += !ok; if (!ok) std::printf("  %s: %zu inputs %s\n", e.path().filename().c_str(), m.events.size(), m.error.c_str()); } std::printf("  %d solver files, %zu inputs, %d unreadable\n", n, inputs, bad); CHECK(n > 0 && bad == 0, "%d solver files", bad); }
    }
    std::string js = R"({"framerate":240,"inputs":[{"frame":5,"btn":1,"2p":false,"down":true},{"frame":9,"btn":1,"2p":false,"down":false}]})"; CHECK(formats::readMacro({js.begin(), js.end()}).events.size() == 2, "json");
    std::vector<uint8_t> mp{0x82, 0xa9, 'f','r','a','m','e','r','a','t','e', 0xcc, 240, 0xa6, 'i','n','p','u','t','s', 0x91, 0x83, 0xa5, 'f','r','a','m','e', 0x07, 0xa3, 'b','t','n', 0x01, 0xa4, 'd','o','w','n', 0xc3}; auto y = formats::readMacro(mp); CHECK(y.events.size() == 1 && y.events[0].tick == 7, "msgpack %s", y.error.c_str());
    int crashed = 0; for (int i = 0; i < 20000; i++) { auto c = bytes; c.resize(r() % c.size()); for (int k = 0; k < 4 && !c.empty(); k++) c[r() % c.size()] = uint8_t(r()); formats::readMacro(c); crashed++; } CHECK(crashed == 20000, "fuzz");
}
static void fine() { // sub-frame windows against geometry that can be worked out by hand
    // Wave at normal speed climbs and falls at 45 degrees, so two spikes either side of the turn leave a window that is
    // (gap - player height) / speed long. Pressing late by t drops the path by 2 * speed * t.
    int subs = 0; double worst = 0;
    for (double want : {0.25, 0.42, 0.6, 0.9, 1.3, 2.25, 3.7}) for (double phase : {0.0, 0.3, 0.7}) {
        B b; auto& p = b.l.start.p[0]; p.mode = Mode::Wave; p.y = 160; p.ceilY = 320; p.ground = false; World none; State s = b.l.start; std::vector<Event> ev{{40, true, false, phase}};
        double ox = 0, hi = -1e9, low = 1e9; auto run = [&](double off) { State q = b.l.start; double t = 40 + phase + off; int ti = int(std::floor(t)); while (q.tick < 90) { if (q.tick == ti) { double f = t - ti; if (f > 0) step(q, none, f); press(q, none, true, false, false); step(q, none, 1 - f); if (f > 0) q.tick = ti + 1; } else step(q, none); if (ox > 0 && std::abs(q.p[0].x - ox) < q.p[0].half() + 1) { hi = std::max(hi, q.p[0].y); low = std::min(low, q.p[0].y); } } return q; };
        double per = std::abs(run(1).p[0].y - run(-1).p[0].y) / 2, x = b.l.start.p[0].x + 80 * speedOf(1) / 240; double h = b.l.start.p[0].half(); ox = x; run(0); // heights reached while beside the spikes
        b.add(Kind::Hazard, 0, float(x), float(hi + h + per * want * .4 + 30), 1, 30); b.add(Kind::Hazard, 0, float(x), float(low - h - per * want * .6 - 30), 1, 30);
        auto lv = b.done(150); Params P = Params::precise(); P.fine = 8; P.refine = 10; P.lookahead = 0; Analyzer a(lv, P); auto r = a.baseline(ev); CHECK(r.deathTick < 0, "want %.2f phase %.1f dies at %d", want, phase, r.deathTick); if (r.deathTick >= 0) continue;
        auto w = a.window(r, 0); double e = std::abs(w.width() - want); worst = std::max(worst, e); subs += want < 1; CHECK(w.main >= 0 && e < 0.08, "want %.3f got %.3f (phase %.1f)", want, w.width(), phase);
    }
    std::printf("  21 sub-frame windows, worst error %.3f frames (%d of them under one frame)\n", worst, subs);
    // chains of turns: a tight gate later on must not shrink the windows before it
    std::mt19937 g(4); int inputs = 0, off = 0; double err = 0;
    for (int n = 0; n < 12; n++) {
        B b; auto& p = b.l.start.p[0]; p.mode = Mode::Wave; p.y = 150; p.ceilY = 3000; p.ground = false; b.l.world.ground = -3000; p.floorY = -3000; State s = b.l.start; std::vector<Event> ev; std::vector<int> turns{40}; std::vector<double> want{0};
        for (int k = 0; k < 20; k++) { turns.push_back(30 + g() % 20); want.push_back(0.2 + (g() % 1000) / 1000. * (g() % 3 ? 2 : 6)); } wave(b, turns, want, ev, s); auto lv = b.done(s.tick - 2); Params P = Params::precise(); P.fine = 8; Analyzer a(lv, P); auto r = a.baseline(ev); a.windowsFor(r); CHECK(r.deathTick < 0, "chain dies");
        Params Q = Params::quick(); Q.fine = 4; Analyzer a2(lv, Q); auto r2 = a2.baseline(ev); a2.windowsFor(r2); for (size_t k = 0; k < r.windows.size(); k++) { double e = std::max(std::abs(r.windows[k].width() - want[k + 1]), std::abs(r2.windows[k].width() - want[k + 1]) - .15); err = std::max(err, e); off += e > 0.05; inputs++; }
    }
    CHECK(off == 0, "%d of %d chained windows wrong, worst by %.2f", off, inputs, err); std::printf("  %d chained windows of known size, %d wrong, worst error %.3f frames\n", inputs, off, err);
    // text, colours and comments
    using namespace layout; Window w; w.analysed = true; w.main = 0; w.parts = {{0, 0, -0.1, 0.32, true}}; CHECK(text(w, Style::Sub, true) == "0.42" && colour(w, Style::Sub, true) == kPink && rowOf(w, Style::Sub) == 0, "%s", text(w, Style::Sub, true).c_str());
    auto c = comment(w, Style::Sub, true, 24); CHECK(c.size() == 2 && c[1][0].s == "1.75ms" && c[1][1].s == " (571Hz)", "%s%s", c[1][0].s.c_str(), c[1][1].s.c_str()); // the figures in the reference screenshot
    w.parts = {{0, 0, 0.01, 0.42, true}, {2, 1, 1.24, 1.42, true}}; c = comment(w, Style::Sub, true, 24); CHECK(c[0][1].s == "(0.18)" && c[1][2].s == "(1.23, 1.41)", "%s %s", c[0][1].s.c_str(), c[1][2].s.c_str());
    w.main = -1; CHECK(text(w, Style::Sub, true) == "x" && colour(w, Style::Whole, false) == kGrey && comment(w, Style::Sub, true, 24)[0][1].s == "IMPOSSIBLE", "impossible"); w.parts.clear(); CHECK(comment(w, Style::Whole, false, 24)[1][1].s == "IMPOSSIBLE", "impossible 2");
    w.main = 0; int rows[] = {0, 0, 1, 2, 3, 4, 4, 5, 5, 6, 6, 6, 6, 7}; for (int n = 1; n <= 13; n++) { w.parts = {{0, n - 1, -.5, n - .5}}; CHECK(rowOf(w, Style::Whole) == rows[n], "row %d", n); }
    // the game got through although no simulated timing does: no number, never "impossible"
    { Window u; u.analysed = u.suspect = true; CHECK(text(u, Style::Sub, true) == "?" && text(u, Style::Sub, true, true) == "?-" && !impossible(u) && unknown(u) && comment(u, Style::Sub, true, 24)[0][0].s.find("Could not") == 0, "unknown"); u.suspect = false; CHECK(impossible(u) && text(u, Style::Sub, true, true) == "x-", "impossible 3"); }
    CHECK(group("1432") == "1,432" && group("999") == "999" && group("1234567") == "1,234,567" && group("21257.31") == "21,257.31" && group("212.57") == "212.57", "%s", group("21257.31").c_str());
    { Window a; a.analysed = true; a.main = 0; auto at = [&](double x) { a.parts = {{0, 0, 0, x, true}}; return a; }; std::vector<Window> v{at(.3), at(.8), at(4)}; CHECK(halves(v) && rowOf(v[0], Style::Fine) == 0 && rowOf(v[1], Style::Fine) == 1 && rowOf(v[2], Style::Fine) == 4 && std::string(row(Style::Fine, 1).name) == "0.5-1:", "half rows"); v[0] = at(.51); CHECK(!halves(v), "none needed");
      v = {at(4), at(2), at(8)}; auto r = atRate(v, 60); CHECK(r.count == 3 && r.miss == 1 && std::abs(r.worst - .5) < 1e-9 && std::abs(r.all - .5) < 1e-9 && !atRate(v, 120).miss, "at 60: %d", r.miss); CHECK(nextRate(0, 1) == 30 && nextRate(1000, 1) == 30 && nextRate(30, -1) == 1000 && nextRate(100, 1) == 120 && nextRate(100, -1) == 90, "rates"); }
    { auto say = [](std::vector<float> y) { Vary q; q.across = 10.8f; for (size_t i = 0; i < y.size(); i++) q.at.push_back({10.8f * i / (y.size() - 1), y[i]}); std::string s; for (auto& l : relation(q, Style::Sub, true)) for (auto& p : l) s += p.s; return s; };
      for (auto [y, want] : std::vector<std::pair<std::vector<float>, std::string>>{{{2.3f, 2.2f, 2.1f, 2, 1.9f}, "Ranges (2.3) to (1.9)across (10.8)"}, {{2, 2, 2, 2, 2}, ""}, {{3, 3, 3, .5f, .5f}, "Falls sharply to (0.50) @ (6.8)"}, {{1, 3, 5.9f, 3, 1}, "Maximum around (5.9)"}, {{6, 5, 3.5f, 5, 6}, "Minimum (3.5)up to (6.0)"}}) CHECK(say(y) == want, "said '%s', not '%s'", say(y).c_str(), want.c_str()); }
    { Report r; double wide[] = {9, 2.5, 2.9, .4, 2, 7, 1.5, 8}; for (int i = 0; i < 8; i++) { Window q; q.analysed = true; q.main = 0; q.parts = {{0, 1, 0, wide[i], true}}; r.windows.push_back(q); r.events.push_back({100 + 48 * i, i % 2 == 0}); }
      auto say = [&](size_t i) { std::string s; for (auto& l : notes(r, i, Style::Sub, true, 24)) { for (auto& p : l) s += p.s; s += "|"; } return s; }; CHECK(say(1) == "4 hard inputs in 0.6s|(0.40) to (2.9)|" && say(2).empty() && say(3) == "Hardest input (0.40)|0.40 frame window|1.67ms (600Hz)|" && say(6).empty() && say(0).empty(), "%s %s", say(1).c_str(), say(3).c_str());
      r.windows[6].parts.push_back({20, 21, 20, 21, true}); CHECK(say(6).empty(), "too far apart to mention"); }
    CHECK(std::abs(onScreen(1, 90).frames - 0.375) < 1e-9 && onScreen(4, 90).hitChance == 1, "hz");
}
static void macros() {
    using namespace macro; std::mt19937 g(7);
    // Random sessions of playing, checkpoints, deaths and pauses. A plain model - which inputs lie before each checkpoint - says what must be left.
    int respawns = 0, consecutive = 0;
    for (int round = 0; round < 400; round++) {
        Take t; struct Cp { int tick; bool h[2]; }; std::vector<Cp> cps; std::vector<Event> model; bool h[2] = {}; int tick = 0;
        for (int i = 0; i < 600; i++) switch (g() % 12) {
            case 0: { bool q = g() % 4 == 0; h[q] = !h[q]; double f = g() % 3 ? 0 : (g() % 100) / 100.0; CHECK(t.input(tick, h[q], q, f), "input refused"); model.push_back({tick, h[q], q, f}); break; }
            case 1: { bool q = g() % 2; if (!h[q]) CHECK(!t.input(tick, false, q), "stray release recorded"); break; }
            case 2: if (!cps.empty() && cps.back().tick == tick - 1) consecutive++; cps.push_back({tick, {h[0], h[1]}}); break;
            case 3: if (!cps.empty() && g() % 2) cps.pop_back(); break;
            case 4: if (g() % 3 == 0) { // death, then the finger may or may not still be down
                respawns++; if (cps.empty()) { t.clear(); model.clear(); tick = 0; h[0] = h[1] = false; break; }
                auto c = cps.back(); tick = c.tick; t.rewind(tick); std::erase_if(model, [&](Event const& e) { return e.tick >= tick; }); bool now[2] = {bool(g() % 2), c.h[1]}; 
                bool had[2] = {}; for (auto& e : model) had[e.p2] = e.down; for (int q = 0; q < 2; q++) if (had[q] != now[q]) model.push_back({tick, now[q], bool(q)}); { std::vector<Event> like; for (int q = 0; q < 2; q++) if (now[q]) like.push_back({0, true, bool(q)}); t.reconcile(tick, like, like.size()); } h[0] = now[0]; h[1] = now[1]; break; } [[fallthrough]];
            default: tick += 1; t.length = tick; // a tick passes; pausing passes none
        }
        CHECK(t.events == model, "round %d: %zu inputs, expected %zu", round, t.events.size(), model.size());
        for (size_t i = 1; i < t.events.size(); i++) CHECK(t.events[i - 1].tick <= t.events[i].tick, "out of order"); CHECK(t.held(false) == h[0] && t.held(true) == h[1], "held state lost");
    }
    std::printf("  400 random practice sessions, %d respawns, %d checkpoints on consecutive ticks: inputs always exact\n", respawns, consecutive);
    { // cutting back and replaying physics gives the run that was really played
        World w; for (int k = 0; k < 40; k++) { Obj o; o.id = k + 1; o.kind = sim::Kind::Hazard; o.x = 400 + 200 * k; o.y = 12; o.hw = 3; o.hh = 6; w.objs.push_back(o); } w.build();
        for (int round = 0; round < 60; round++) {
            Take t; State s; s.p[0].y = 15; struct Cp { State s; }; std::vector<Cp> cps{{s}}; int deaths = 0; bool hold = false; std::vector<double> ys{};
            while (s.tick < 4000 && deaths < 4000) { if (s.tick % 7 == 0 && !s.dead()) cps.push_back({s}); if (g() % 18 == 0) { hold = !hold; if (t.input(s.tick, hold, false)) press(s, w, hold, false, false); } step(s, w); if (s.dead()) { deaths++; for (int k = g() % 6; k-- && cps.size() > 1;) cps.pop_back(); s = cps.back().s; t.rewind(s.tick); { std::vector<Event> like{{0, bool(s.p[0].hold)}}; t.reconcile(s.tick, like, 1); } hold = s.p[0].hold; } }
            State q; q.p[0].y = 15; size_t k = 0; while (q.tick < s.tick && !q.dead()) { while (k < t.events.size() && t.events[k].tick <= q.tick) { press(q, w, t.events[k].down, false, false); k++; } step(q, w); }
            CHECK(!q.dead() && q.tick == s.tick && std::abs(q.p[0].y - s.p[0].y) < 1e-9, "round %d: replay differs after %d deaths", round, deaths);
        }
    }
    Macro m; m.name = "Best run"; m.level = "Test \xc3\xa9"; m.levelId = 128; m.created = 1790000000; m.length = 240 * 600; m.percent = 98.5f; m.complete = true; int t = 0; bool d = false;
    for (int i = 0; i < 20000; i++) { t += 1 + g() % 12; d = !d; m.events.push_back({t, d, false, g() % 4 ? 0 : (g() % 65536) / 65536.0}); if (i % 2) m.fixes.push_back({t, false, uint16_t(g() & 4095 | 1), float(t) * 1.3f, float(g() % 300), 45, float(g() % 50) / 3, double(g() % 100) / 7}); if (i % 5 == 0) m.events.back().button = uint8_t(g() % 3); } m.seed = 0x123456789abcdefull; m.notes[m.events[5].tick] = "Hard one";
    m.length = t + 1; auto a = std::chrono::steady_clock::now(); auto f = save(m); Macro x; bool ok = load(f, x); double ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - a).count();
    CHECK(ok && x.events == m.events && x.fixes == m.fixes && x.seed == m.seed && x.notes == m.notes && x.name == m.name && x.level == m.level && x.complete && x.percent == 98.5f, "round trip"); Header h; auto few = f; few.resize(kHeaderBytes); CHECK(header(few, h) && h.inputs == 20000 && h.length == m.length, "header");
    std::printf("  20000 inputs: %zu KB on disk, saved and loaded in %.1f ms\n", f.size() / 1024, ms);
    for (int i = 0; i < 20000; i++) { auto c = f; c.resize(g() % 4000); for (int k = 0; k < 4 && !c.empty(); k++) c[g() % c.size()] = uint8_t(g()); Macro z; load(c, z); header(c, h); }
    { // a file written by v0.2.0-beta.2 itself opens unchanged, and stays the same after saving in the new format
        std::FILE* o = std::fopen("tests/data/beta2.npm", "rb"); CHECK(o, "run the tests from the project folder"); std::vector<uint8_t> b(1 << 16); if (o) { b.resize(std::fread(b.data(), 1, b.size(), o)); std::fclose(o); }
        for (int pass = 0; pass < 2; pass++) { Macro v; CHECK(load(b, v), "old file refused"); bool good = v.events.size() == 60 && v.fixes.size() == 60 && v.name == "Old run" && v.levelId == 2 && v.length == 2400 && v.percent == 61.5f && v.notes[10] == "Start" && !v.seed; for (int i = 0; good && i < 60; i++) { auto& e = v.events[i]; auto& f = v.fixes[i]; good = e.tick == 10 + i * 37 && e.down == !(i % 2) && e.button == 0 && e.frac == (i % 9 == 4 ? .25 : 0) && f.tick == e.tick && f.x == float(f.tick) * 1.3f && f.y == 15 + i && f.vy == i / 7. && f.rot == i * 6 && !f.state; } CHECK(good, "old file changed in pass %d", pass); b = save(v); }
    }
    // editing
    Macro e; e.events = {{10, true}, {20, false}, {30, true}, {40, false}}; for (int k = 0; k < 40; k++) e.fixes.push_back({k}); e.notes[20] = "n"; e.length = 60;
    CHECK(move(e, 1, 5) == 1 && e.events[1].tick == 25 && e.notes.count(25) && e.fixes.size() == 20, "move"); move(e, 1, 100); CHECK(e.events[1].tick == 29, "inputs may not pass each other"); move(e, 1, -100); CHECK(e.events[1].tick == 11, "nor meet");
    int i = insert(e, 35, true, true); CHECK(i == 3 && e.events[3].p2, "insert"); CHECK(erase(e, i) == 3 && e.events.size() == 4, "erase"); flip(e, 0); CHECK(!e.events[0].down, "flip");
    // re-recording 100..200 of a longer macro
    Macro o; o.events = {{50, true}, {90, false}, {120, true}, {150, false}, {190, true}, {230, false}, {260, true}}; o.length = 300; Take n; n.events = {{50, true}, {90, false}, {110, true}, {140, false}}; n.length = 200;
    auto z = splice(o, n, 100, 200); std::vector<Event> want{{50, true}, {90, false}, {110, true}, {140, false}, {200, true}, {230, false}, {260, true}}; CHECK(z.events == want && z.length == 300, "splice kept %zu", z.events.size()); auto tail = splice(o, n, 100, 1 << 30); CHECK(tail.events.size() == 4 && tail.length == 200, "splice to the end");
    CHECK(safeName("a/b:c*?. ") == "abc" && safeName("...") == "Macro" && safeName("../../x") == "x", "%s", safeName("../../x").c_str());
}
static void panel() { // every page, with the longest text it can meet
    using namespace ui; int pages = 0, items = 0; double tight = 9; std::string where;
    for (int v = 0; v < 1024; v++) {
        Model m; m.page = Page(v % 5); m.editor = v / 5 & 1; m.haveRun = v / 10 & 1; m.haveResults = v / 20 & 1; m.busy = v / 40 & 1; m.recording = v / 80 & 1; m.style = v / 160 & 1 ? v % 3 == 0 ? layout::Style::Wide : v % 3 == 1 ? layout::Style::Tight : layout::Style::Sub : layout::Style::Whole; bool full = v / 320 & 1; m.accuracy = full ? 1 + v % 3 : 0; m.deep = v % 7 == 3; m.choose = v % 11 == 4; m.playing = v / 640 & 1; if (m.recording) m.playing = false;
        m.run = "Bloodbath 98.50% (12)"; m.runInfo = "12345 inputs, 10:32"; m.value = "1234.56"; m.unit = "NaNDL precision"; m.facts = {{"Chance per try", "10^-123.4"}, {"Average tries", "1.23e+123"}, {"Time to beat", "24.00 h"}, {"Hardest", "0.25 fr"}, {"That is", "1.04 ms"}, {"At 90 Hz", "0.09 fr"}}; m.counts = {1, 22, 333, 1444, 5, 6, 7, 8, 9, 10}; m.warning = "120 timings differ from the game (?)";
        if (full) for (int i = 0; i < 5; i++) m.rows.push_back({"Bloodbath 98.50% (12)", "12345 inputs  10:32  98.5%", i == 1, i > 2, m.page == Page::Goal}); m.pages = full ? 12 : 1; m.pageNo = 10; m.selected = full ? 1 : -1; m.empty = "No macros yet. Press Record."; m.title = "Bloodbath 98.50% (12)"; m.section = "From tick 12345 to 144000"; m.target = "20 frames"; m.flag = full; m.frames = "Auto: sub-frame (CBF)"; m.size = "100%"; m.screen = "Auto: 1000"; m.rate = "12345 of 12345 inputs under 1 frame";
        auto o = build(m); pages++; items += int(o.size());
        auto rect = [](Item const& i) { float x = i.x; if (i.kind == ui::Kind::Text) x += i.align == Align::Left ? i.w / 2 : i.align == Align::Right ? -i.w / 2 : 0; return Rect{x, i.y, i.w, i.h}; };
        for (size_t a = 0; a < o.size(); a++) {
            auto r = rect(o[a]); CHECK(r.x - r.w / 2 >= 6 && r.x + r.w / 2 <= kW - 6 && r.y - r.h / 2 >= 6 && r.y + r.h / 2 <= kH - 36, "page %d: '%s' leaves the panel (%.0f %.0f %.0f %.0f)", int(m.page), o[a].s.c_str(), r.x, r.y, r.w, r.h);
            if (o[a].kind == ui::Kind::Button || o[a].kind == ui::Kind::Text || o[a].kind == ui::Kind::Toggle) { double room = r.w - (o[a].kind == ui::Kind::Button ? 8 : o[a].kind == ui::Kind::Toggle ? 24 : 0), k = room / (o[a].s.size() * 15.5 * o[a].scale + 1e-3); if (k < tight) { tight = k; where = o[a].s; } CHECK(k > 0.55, "page %d: '%s' would shrink to %.0f%%", int(m.page), o[a].s.c_str(), k * 100); }
            for (size_t b = a + 1; b < o.size(); b++) { auto K = [](Item const& i) { return i.kind == ui::Kind::Box ? 0 : i.kind == ui::Kind::Row ? 1 : 2; }; if (K(o[a]) != 2 || K(o[b]) != 2) continue; auto q = rect(o[b]); q.w -= .5f; q.h -= .5f; CHECK(!overlap(r, q), "page %d: '%s' overlaps '%s'", int(m.page), o[a].s.c_str(), o[b].s.c_str()); }
        }
    }
    { // Auto beat: the page, the strip and the card, with the longest text they can meet
        int seen = 0; char const* phases[] = {"solving on the level itself", "verifying the first plan in the game", "watching the level run itself, to see what moves", "recording the moving geometry to the end of the level", "taking the game's starting row of a two-player level", "solving the next piece", "replaying the solution", ""};
        for (int v = 0; v < 192; v++) {
            Beat b; b.is = Beat::Is(v % 3); b.level = "Sonic Wave Infinity X"; b.note = v % 3 == 1 ? "It is in your macros" : "Its best run is kept"; b.done = v & 1 ? 1 : .999f; b.step = v & 2 ? 1 : .5f; b.round = v & 4 ? 12345 : 0; b.seconds = v & 8 ? 359999 : 5; b.left = 20; b.searching = v & 16; b.section = v & 32; b.keeps = v % 5; b.phase = phases[v / 3 % 8];
            struct Sheet { std::vector<Item> o; float w, h, top; }; for (auto& s : {Sheet{beatPage(b), kW, kH, kH - 34}, Sheet{beatWatch(b), kWatchW, kWatchH, kWatchH}, Sheet{beatStrip(b), kStripW, kStripH, kStripH}, Sheet{beatCard(b), kBeatW, kBeatH, kBeatH}}) {
                auto rect = [](Item const& i) { float x = i.x; if (i.kind == ui::Kind::Text) x += i.align == Align::Left ? i.w / 2 : i.align == Align::Right ? -i.w / 2 : 0; return Rect{x, i.y, i.w, i.h}; }; seen++;
                for (size_t a = 0; a < s.o.size(); a++) {
                    auto& i = s.o[a]; auto r = rect(i); CHECK(r.x - r.w / 2 >= 0 && r.x + r.w / 2 <= s.w && r.y - r.h / 2 >= 0 && r.y + r.h / 2 <= s.top, "auto beat: '%s' leaves its sheet", i.s.c_str());
                    if (i.kind == ui::Kind::Button || i.kind == ui::Kind::Text) { double room = r.w - (i.kind == ui::Kind::Button ? 8 : 0), k = room / (i.s.size() * 15.5 * i.scale + 1e-3); CHECK(k > .55, "auto beat: '%s' would shrink to %.0f%%", i.s.c_str(), k * 100); }
                    for (size_t c = a + 1; c < s.o.size(); c++) if (i.kind != ui::Kind::Box && s.o[c].kind != ui::Kind::Box) { auto q = rect(s.o[c]); q.w -= .5f; q.h -= .5f; CHECK(!overlap(r, q), "auto beat: '%s' overlaps '%s'", i.s.c_str(), s.o[c].s.c_str()); }
                }
            }
        }
        auto step = [](char const* p, bool search, bool section) { Beat b; b.phase = p; b.searching = search; b.section = section; return std::string(beatStep(b)); };
        CHECK(step("dp search", true, false) == "Looking for a route" && step("verifying the first plan in the game", false, false) == "Testing the route in the game" && step("secsolve", false, true) == "Trying a hard part in the game itself" && step("solving the next piece", false, false) == "Preparing the level", "steps in plain words");
        CHECK(beatPercent(.999f) == "99%" && beatPercent(1) == "100%" && beatPercent(-1) == "0%" && beatClock(3725) == "1:02:05" && beatClock(65) == "1:05", "percent and clock"); std::printf("  %d Auto beat sheets laid out\n", seen);
    }
    { // every control explains itself, in text that fits the game's message box
        int told = 0; size_t longest = 0; for (int id = 1; id <= int(ui::BeatClose); id++) { auto h = ui::help(ui::Id(id), Page::Results); told += *h.title && *h.text; longest = std::max(longest, std::strlen(h.text)); CHECK(*h.title && std::strlen(h.text) > 40 && std::strlen(h.text) < 330, "control %d has no usable description", id); int open = 0; for (auto c = h.text; *c; c++) open += *c == '<' ? (c[1] == '/' ? -1 : 1) : 0; CHECK(open == 0, "control %d: colour tag left open", id); } std::printf("  %d controls described, longest text %zu characters\n", told, longest);
        // half-frame rows: only when every counted window is under two frames
        using analysis::Window; using layout::Style; auto w = [](double lo, double hi, int ticks) { Window v; v.analysed = true; v.main = 0; v.parts = {{0, ticks - 1, lo, hi, true}}; return v; };
        std::vector<Window> all{w(0, .3, 1), w(0, .5, 1), w(0, .8, 1), w(0, 1.4, 2), w(0, 1.9, 2)}; CHECK(layout::tight(all), "a level of 0 and 1 frame timings"); int want[] = {0, 0, 1, 2, 3}; for (int i = 0; i < 5; i++) CHECK(layout::rowOf(all[i], Style::Tight) == want[i], "window %d in row %d", i, layout::rowOf(all[i], Style::Tight));
        Window x = w(0, 0, 1); x.main = -1; all.push_back(x); CHECK(layout::tight(all), "an impossible one does not change that"); Window o = w(-24, 24, 49); o.capLo = o.capHi = true; all.push_back(o); CHECK(layout::tight(all), "nor does a free release");
        all.push_back(w(0, 3.2, 4)); CHECK(!layout::tight(all), "a 4 frame timing does"); all.resize(2); CHECK(!layout::tight(all), "two inputs are too few to tell"); CHECK(layout::rowOf(w(0, 3, 3), Style::Tight) == 4, "wider ones go to the last row");
    }
    { // sizes in frames of another rate, tenths of a frame, and swift clicks
        using analysis::Window; using layout::Style; auto w = [](double width) { Window v; v.analysed = true; v.main = 0; v.parts = {{0, 0, 0, width, true}}; return v; }; std::vector<Window> all{w(.2), w(.6), w(1), w(1.3)};
        CHECK(layout::text(w(2), Style::Whole, false) == "3" && !layout::tiny(all) && !layout::rated(), "240 is as it was"); layout::rate() = 90;
        CHECK(layout::text(w(2), Style::Whole, false) == "0.75" && layout::tiny(all) && layout::tight(all) && layout::halves(all), "a window of two steps is 0.75 of a 90 FPS frame"); int want[] = {0, 2, 3, 4}; for (int i = 0; i < 4; i++) CHECK(layout::rowOf(all[i], Style::Tiny) == want[i], "window %d in row %d", i, layout::rowOf(all[i], Style::Tiny));
        all.push_back(w(1.5)); CHECK(!layout::tiny(all) && layout::rowOf(all.back(), Style::Tiny) == 5, "over half a frame"); CHECK(layout::atRate(all, 90).miss == 5, "the count of missable ones does not depend on it");
        std::vector<Event> ev{{100, true}, {102, false}, {200, true}, {203, false}, {300, true}, {300, true, true}, {301, false, true}, {309, false}}; CHECK(layout::swifts(ev) == 2 && layout::swifts(ev, 2) == 1 && layout::swifts(ev, 1) == 0, "two let go within a 90 FPS frame, found %d", layout::swifts(ev)); layout::rate() = 240; ev[1].tick = 100; ev[1].frac = .5; CHECK(layout::swifts(ev) == 1, "at 240 only within one step");
    }
    std::printf("  %d page states, %d items: all inside, none overlapping; tightest text '%s' at %.0f%%\n", pages, items, where.c_str(), std::min(1.0, tight) * 100);
    std::mt19937 g(2); int crowded = 0; for (int i = 0; i < 300; i++) { float W = i % 3 ? 711 : 427, H = 320; std::vector<Rect> t; int n = g() % 25; for (int k = 0; k < n; k++) t.push_back({float(g() % int(W)), float(g() % 320), 30, 30}); auto r = freeSpot(float(g() % 900) - 100, float(g() % 500) - 100, 32, 32, W, H, 4, t); CHECK(r.x - 16 >= 4 && r.x + 16 <= W - 4 && r.y - 16 >= 4 && r.y + 16 <= H - 4, "button off screen"); bool hit = false; for (auto& q : t) hit |= overlap(r, q); crowded += hit; } CHECK(crowded == 0, "%d buttons placed on another", crowded);
}
// Every new object and the platformer's movement, by hand. A step moves vy * 0.225 and gravity takes 0.216 (cube, 1x) per tick.
static void gameplay() {
    auto air = [](double x = 0, double y = 600) { State s; auto& p = s.p[0]; p.x = x; p.y = y; p.ground = p.standing = false; return s; }; auto near = [](double a, double b, double e = 2e-3) { return std::abs(a - b) <= e; };
    auto put = [](B& b, Obj& o, Extra e) -> Obj& { o.extra = int(b.l.world.extras.size()); b.l.world.extras.push_back(e); return o; }; double const go = speedOf(1) / 240, G = .216; using E = Extra;
    { // teleport orb: to the exit, or by the exit's distance; an axis can be kept; speed is kept, turned, or replaced
        for (int mode = 0; mode < 6; mode++) {
            B b; Extra e; e.flags = E::kTarget; e.x = 900; e.y = 1200; if (mode == 1) e.flags |= E::kSave; if (mode == 2) e.flags |= E::kKeepX; if (mode == 3) e.flags |= E::kKeepY; if (mode == 4) { e.flags |= E::kStatic; e.force = 10; e.angle = 90; } if (mode == 5) { e.flags |= E::kRedirect; e.angle = 90; e.mod = 2; }
            auto& o = put(b, b.add(Kind::Orb, int(Boost::Teleport), 20, 600, 18, 18), e); (void)o; auto l = b.done(100); State s = air(); s.p[0].vy = -4; press(s, l->world, true, false, false); step(s, l->world); auto& p = s.p[0];
            double y0 = 600 - (4 + G) * .225, x = 900, y = 1200; if (mode == 1) { x = go + 880; y = y0 + 600; } if (mode == 2) x = go; if (mode == 3) y = y0; double v = mode == 4 ? 10 : mode == 5 ? 2 * (4 + G) : -(4 + G);
            CHECK(near(p.x, x) && near(p.y, y) && near(p.vy, v), "teleport orb %d: %f %f v %f, by hand %f %f v %f", mode, p.x, p.y, p.vy, x, y, v);
            step(s, l->world); CHECK(p.x < 902 + (mode == 1) * 5, "teleport orb fired twice"); }
    }
    { // gravity trigger: every later tick pulls by its value; for one player of a dual if told so
        for (float g : {.5f, 2.f}) { B b; b.add(Kind::GravityTrigger, 0, 10, 300).arg = g; auto l = b.done(100); State s = air(); while (s.p[0].x < 10) step(s, l->world); double v = s.p[0].vy; int n = 10; for (int i = 0; i < n; i++) step(s, l->world); CHECK(near(s.p[0].vy, v - n * G * g, .012), "gravity trigger x%.1f: %f, by hand %f", g, s.p[0].vy, v - n * G * g); }
        B b; b.add(Kind::GravityTrigger, 2, 10, 300).arg = 3; auto l = b.done(100); State s = air(); s.dual = true; s.p[1] = s.p[0]; s.p[0].ceilY = s.p[1].ceilY = 1e9f; while (s.p[0].x < 12) step(s, l->world); CHECK(s.p[0].gravMod == 1 && s.p[1].gravMod == 3, "gravity trigger for player 2 only");
    }
    { // force block: pushes by force * 0.225 per tick, from the tick after contact; blocks with one id push once; ranged ones by depth
        for (int two = 0; two < 3; two++) { B b; Extra e; e.force = 1; e.angle = 90; e.id = two == 1 ? 7 : 0; put(b, b.add(Kind::Force, 0, 0, 600, 60, 60), e); if (two) put(b, b.add(Kind::Force, 0, 0, 600, 60, 60), e); auto l = b.done(100); State s = air(); step(s, l->world); double v = s.p[0].vy; for (int i = 0; i < 10; i++) step(s, l->world); double want = v + 10 * ((two == 2 ? 2 : 1) * .225 - G); CHECK(near(s.p[0].vy, want, .012), "force block %d: %f, by hand %f", two, s.p[0].vy, want); }
        B b; Extra e; e.angle = 90; e.flags = E::kRanged; e.lo = 0; e.hi = 2; put(b, b.add(Kind::Force, 0, 0, 600, 60, 60), e); auto l = b.done(100); State s = air(); step(s, l->world); double v = s.p[0].vy, t = (60 - (s.p[0].y - 600)) / 120; step(s, l->world); CHECK(near(s.p[0].vy, v - G + .225 * 2 * t, .003), "ranged force: %f, by hand %f", s.p[0].vy, v - G + .45 * t);
    }
    { // reverse trigger: turns round where it stands; with "reverse sync" both runs meet at the trigger
        for (bool sync : {false, true}) { B b; b.l.world.reverseSync = sync; b.add(Kind::Reverse, 0, 100.5f, 15); auto l = b.done(900); State s; double top = 0; for (int i = 0; i < 100; i++) { step(s, l->world); top = std::max(top, s.p[0].x); } auto& p = s.p[0]; int up = int(std::ceil(100.5 / go)); double want = up * go - (100 - up) * go; CHECK(p.left && near(top, up * go, .01), "reverse at %f", top);
            if (!sync) CHECK(near(p.x, want, .01), "after reversing: %f, by hand %f", p.x, want); else { double owed = 2 * (100.5 - up * go); CHECK(std::abs(p.x - want) <= std::abs(owed) + .02 && std::abs(p.pend) < std::abs(owed), "sync: %f vs %f, still owes %f of %f", p.x, want, p.pend, owed); } }
    }
    { // rotate trigger: gravity to the right, travel up; the ground is then a wall of blocks
        B b; Extra e; e.move = 4; e.ground = 1; put(b, b.add(Kind::Rotate, 0, 50, 15), e); for (int i = 0; i < 40; i++) b.block(150, 15.f + 30 * i); auto l = b.done(900); State s; for (int i = 0; i < 300; i++) step(s, l->world); auto& p = s.p[0];
        int n = int(std::ceil(50 / go)); CHECK(p.side && p.flip && !p.left && !p.dead && near(p.x, 120) && p.ground && near(p.y, 15 + (300 - n) * go, .02), "sideways: x %f y %f", p.x, p.y);
        press(s, l->world, true, false, false); step(s, l->world); press(s, l->world, false, false, false); double least = 200; int air = 1; for (; air < 200 && !p.ground; air++) { step(s, l->world); least = std::min(least, p.x); } CHECK(120 - least > 58 && 120 - least < 70 && air > 90 && air < 110, "sideways jump: %f high, %d ticks", 120 - least, air);
    }
    { // platformer: 0.1125 per tick up to classic speed, half as quick again against the run, walls stop, and nothing moves without a button
        B b; b.l.world.platformer = true; b.block(600, 15); auto l = b.done(900); State s; auto& p = s.p[0]; p.x = 300; auto key = [&](int k, bool d) { press(s, l->world, d, false, false, k); }; for (int i = 0; i < 60; i++) step(s, l->world); CHECK(p.x == 300 && p.xv == 0, "platformer moves by itself");
        key(kGoRight, true); double x = 300, v = 0; int k = 0; for (; k < 40; k++) { step(s, l->world); v += .1125; x += v * .25; } CHECK(near(p.xv, v) && near(p.x, x, .01), "run: %f, by hand %f", p.xv, v); while (p.xv < 4 * go - .01 && k++ < 400) step(s, l->world); CHECK(k >= 46 && k <= 47, "full speed after %d ticks", k); double x0 = p.x; for (int i = 0; i < 24; i++) step(s, l->world); CHECK(near(p.x - x0, 24 * go, .6), "platformer at full speed: %f, classic %f", p.x - x0, 24 * go);
        for (int i = 0; i < 300; i++) step(s, l->world); CHECK(near(p.x, 570) && !p.dead && p.xv < .2, "wall: %f", p.x); press(s, l->world, true, false, false); for (int i = 0; i < 40; i++) step(s, l->world); CHECK(p.x > 570, "over the wall: %f", p.x); press(s, l->world, false, false, false);
        for (int i = 0; i < 100; i++) step(s, l->world); double f = p.xv; key(kGoLeft, true); step(s, l->world); CHECK(near(p.xv, f - .16875), "turning: %f, by hand %f", p.xv, f - .16875); CHECK(p.left, "faces left"); key(kGoLeft, false); step(s, l->world); CHECK(!p.left, "the button still held counts again");
        key(kGoRight, false); int stop = 0; while (p.xv != 0 && stop < 400) { step(s, l->world); stop++; } CHECK(stop > 5 && stop < 80, "stops after %d", stop);
    }
    { // platformer: carried by a platform, keeps its speed when jumping off; a closing wall kills
        B b; b.l.world.platformer = true; Track t; for (int i = 0; i < 400; i++) t.off.push_back({float(i), 0}); b.l.world.tracks.push_back(t); b.block(100, 100).track = 0; auto l = b.done(900); State s; auto& p = s.p[0]; p.x = 100; p.y = 130; for (int i = 0; i < 60; i++) step(s, l->world); CHECK(near(p.x, 160, 1.1) && p.ground, "carried to %f", p.x);
        press(s, l->world, true, false, false); step(s, l->world); step(s, l->world); CHECK(near(p.xv, .9 / .25, .3), "thrown with %f, by hand %f", p.xv, .9 / .25);
        B c; c.l.world.platformer = true; Track u; for (int i = 0; i < 400; i++) u.off.push_back({-float(i) * .5f, 0}); c.l.world.tracks.push_back(u); for (int y = 0; y < 5; y++) { c.block(200, 15.f + 30 * y); c.block(300, 15.f + 30 * y).track = 0; } auto m = c.done(900); State q; q.p[0].x = 240; for (int i = 0; i < 200 && !q.dead(); i++) step(q, m->world); CHECK(q.dead() && q.tick > 80 && q.tick < 150, "crushed at %d", q.tick);
    }
    { // dash orb in platformer: along its own angle at its own speed, until time runs out
        B b; b.l.world.platformer = true; Extra e; e.force = 2; e.hi = .1f; e.mod = 1; put(b, b.add(Kind::Orb, int(Boost::Dash), 20, 600, 18, 18), e).arg = 180; auto l = b.done(100); State s = air(); press(s, l->world, true, false, false); step(s, l->world); auto& p = s.p[0]; CHECK(p.dash && p.left, "platformer dash"); double x = p.x; for (int i = 0; i < 10; i++) step(s, l->world); CHECK(near(x - p.x, 10 * 2 * 5.770002 * .225, .01), "dash went %f", x - p.x); int n = 11; while (p.dash && n < 100) { step(s, l->world); n++; } CHECK(n >= 24 && n <= 27, "dash lasts %d ticks", n);
    }
    int const N = 1000; auto a = std::async(std::launch::async, twins, Way::Left, 0, N, 0), c = std::async(std::launch::async, twins, Way::Side, 0, N, 0), d = std::async(std::launch::async, twins, Way::Plat, 0, N, 0); auto L = a.get(), Q = c.get(), P = d.get();
    std::printf("  mirrored: %d of %d levels (%ld ticks) the same; on the side: %d of %d (%ld); platformer mirrored: %d of %d (%ld)\n", N - L.apart, N, L.ticks, N - Q.apart, N, Q.ticks, N - P.apart, N, P.ticks);
    CHECK(L.apart <= 3, "mirrored levels: %d differ", L.apart); CHECK(Q.apart <= 90, "sideways levels: %d differ", Q.apart); CHECK(P.apart <= 150, "platformer levels: %d differ", P.apart);
}
// Levels that turn back, climb, or are walked with three buttons: a route is found, every window equals trying each
// timing from the very start, and after an edit the kept results equal a fresh analysis.
static void portals() {
    std::mt19937 g(77); int taken = 0, hard = 0, kept = 0; auto R = [&](int n) { return int(g() % n); };
    for (int trial = 0; trial < 60; trial++) { // ship, a cube portal in the air, then triple spikes: the user's own case, and mixtures of other portals
        B b; auto& p = b.l.start.p[0]; p.mode = trial % 3 == 1 ? Mode::Wave : Mode::Ship; p.y = 200; p.ground = p.standing = false; p.ceilY = 300; std::vector<Obj> want; auto portal = [&](Kind k, int sub, float x, float y) { want.push_back(b.add(k, sub, x, y, 17, 43)); };
        for (int i = 0; i < 4; i++) { float y = 100.f + R(100); b.add(Kind::Hazard, 0, 300.f + 120 * i, y, 21, 21).radius = 21; }
        if (trial % 2) { p.mini = true; portal(Kind::Size, 0, 830, 60.f + R(180)); } float px = 960.f + R(40); portal(Kind::ModePortal, trial % 5 == 4 ? 2 : 0, px, 60.f + R(180)); if (trial % 4 == 3) b.add(Kind::ModePortal, trial % 5 == 4 ? 2 : 0, px, want.back().y > 150 ? 40.f : 260.f, 17, 43);
        double end = px + 420; if (trial % 5 != 4) for (int n = 0; n < 3; n++) b.spike(px + 260 + 30 * n, 15);
        auto lv = b.done(3000); Goal goal{end, 30, 60}; Route r; for (int grain : {8, 4}) if (!r.found || r.missed) r = findRoute(*lv, lv->start, goal, grain, 400, {});
        CHECK(r.found, "trial %d: no route", trial); if (!r.found) continue; CHECK(!r.missed, "trial %d: goes past %d portals", trial, r.missed); auto E = b.l; (void)E;
        State s = lv->start; size_t k = 0; std::vector<char> hit(want.size()); bool either = false; while (!s.dead() && s.p[0].x < end) { while (k < r.events.size() && r.events[k].tick <= s.tick) press(s, lv->world, r.events[k++], false); step(s, lv->world); for (size_t i = 0; i < want.size(); i++) hit[i] |= std::abs(s.p[0].x - want[i].x) < 17 + s.p[0].half() && std::abs(s.p[0].y - want[i].y) < 43 + s.p[0].half(); }
        CHECK(!s.dead(), "trial %d: the route dies", trial); either = trial % 4 == 3; CHECK(either || std::count(hit.begin(), hit.end(), 1) == int(hit.size()), "trial %d: a portal was not touched", trial); CHECK(s.p[0].mode == (trial % 5 == 4 ? Mode::Ball : Mode::Cube), "trial %d: ends in mode %d", trial, int(s.p[0].mode)); taken++;
        CHECK(portalsMissed(*lv, r.events, end) == 0, "trial %d: counted wrong", trial); auto m = std::make_shared<Level>(*lv); m->endTick = s.tick; auto c = centre(m, r.events, Params::quick(), {}); CHECK(portalsMissed(*lv, c, end) == 0, "trial %d: centring left a portal", trial); kept++;
    }
    for (int trial = 0; trial < 10; trial++) { // out of reach: still a route, and it says so
        B b; auto& p = b.l.start.p[0]; p.mode = Mode::Ship; p.y = 200; p.ground = p.standing = false; p.ceilY = 300; b.add(Kind::ModePortal, 0, 700, 700.f + R(200), 17, 43); auto lv = b.done(2000); auto r = findRoute(*lv, lv->start, {1000, 150, 60}, 8, 250, {}); CHECK(r.found && r.missed == 1, "unreachable %d: found %d missed %d", trial, r.found, r.missed); hard++;
    }
    { // a straight line through where the number would stand moves the number off it
        layout::Mark m{100, 100, 40}; for (int i = -40; i <= 0; i++) m.line.push_back({100.f + i * 2, 100}); auto l = layout::place({m}, 1)[0]; CHECK(std::abs(l.y - 100) > 3, "the number stands on the path"); m.line.clear(); CHECK(layout::place({m}, 1)[0].y == 100, "without a path: on the left"); }
    std::printf("  %d routes through every portal, %d still so after centring, %d with one out of reach\n", taken, kept, hard);
}
static void paths() {
    std::mt19937 g(9); int compared = 0, ones = 0, reused = 0, all = 0; auto extra = [](B& b, Obj& o, Extra e) -> Obj& { o.extra = int(b.l.world.extras.size()); b.l.world.extras.push_back(e); return o; };
    static char const* kind[] = {"reversed", "sideways", "teleport and forces", "platformer", "platformer on a moving block", "platformer sideways"};
    for (int trial = 0; trial < 24; trial++) {
        int k = trial % 6; B b; Goal goal{0, 0, 40}; auto R = [&](int n) { return int(g() % n); }; std::vector<uint32_t> spikes; auto spike = [&](float x, float y) { spikes.push_back(b.spike(x, y).id); };
        if (k == 0) { b.add(Kind::Reverse, 0, 900, 15); spike(330 + R(60), 15); spike(600 + R(60), 15); goal = {20, 70, 10}; }
        if (k == 1) { Extra e; e.move = 4; e.ground = 1; extra(b, b.add(Kind::Rotate, 0, 600, 15), e); for (int i = 0; i < 50; i++) b.block(700, 15.f + 30 * i); spike(330 + R(60), 15); for (int i = 0; i < 3; i++) b.add(Kind::Hazard, 0, 685 - 6, 300.f + 230 * i + R(60), 6, 3), spikes.push_back(b.id - 1); goal = {670, 1050, 40}; }
        if (k == 2) { spike(300 + R(40), 15); Extra e; e.flags = Extra::kTarget; e.x = 1200; e.y = 90; for (int i = 0; i < 7; i++) spike(500 + 30 * i, 15); extra(b, b.add(Kind::Orb, int(Boost::Teleport), 470, 75, 18, 18), e); b.add(Kind::GravityTrigger, 0, 1300, 15).arg = .7f; Extra f; f.force = .35f; f.angle = 90; extra(b, b.add(Kind::Force, 0, 1560, 40, 60, 60), f); for (int i = 0; i < 4; i++) spike(1500 + 30 * i, 15); goal = {1900, 15, 40}; }
        if (k >= 3) {
            b.l.world.platformer = true; b.l.start.p[0].x = 300;
            if (k == 5) { b.l.start.p[0].side = true; b.l.start.p[0].x = 215; b.l.start.p[0].y = 300; b.l.start.p[0].standing = true; for (int i = 0; i < 40; i++) b.block(185, 15.f + 30 * i); spikes.push_back(b.add(Kind::Hazard, 0, 206, 480.f + R(60), 6, 3).id); b.block(215, 660); goal = {215, 780, 20}; }
            else { spike(420 + R(30), 15); b.block(540, 15); b.block(570, 45); b.block(570, 15); for (int i = 0; i < 4; i++) spike(600 + 30 * i, 15); b.block(720, 45); b.block(720, 15); b.block(630, 90); b.block(600, 90); spike(600, 120); goal = {630, 120, 16};
                if (k == 4) { Track t; for (int i = 0; i < 4000; i++) t.off.push_back({40 * std::sin(i * .02f), 0}); b.l.world.tracks.push_back(t); b.l.world.objs[size_t(b.id) - 4].track = 0; b.l.world.objs[size_t(b.id) - 3].track = 0; spikes.pop_back(); b.l.world.objs.pop_back(); } }
        }
        auto lv = b.done(3000); Route route; for (int grain : {8, 4}) if (!route.found) route = findRoute(*lv, lv->start, goal, grain, 400, {}); CHECK(route.found && !route.events.empty(), "%s: no route (trial %d)", kind[k], trial); if (!route.found) continue;
        Params q = Params::precise(); q.lookahead = 0; q.adjust = 0; q.refine = 0; q.tail = 40; q.settle = false; Analyzer first(lv, q); auto r0 = first.baseline(route.events); int end = goalTick(r0, goal, true); CHECK(end > 0, "%s: the route misses the goal", kind[k]); if (end < 0) continue;
        auto m = std::make_shared<Level>(*lv); m->endTick = end; m->world.build(); Analyzer a(m, q); auto r = a.baseline(route.events); CHECK(r.deathTick < 0 || r.deathTick > end, "%s: dies at %d of %d", kind[k], r.deathTick, end); a.windowsFor(r);
        for (size_t i = 0; i < r.events.size(); i++) {
            if (!r.windows[i].analysed) continue; std::vector<int> okd, got; int lo = -std::min(24, r.events[i].tick); for (size_t j = i; j--;) if (r.events[j].button == r.events[i].button) { lo = std::max(lo, r.events[j].tick + 1 - r.events[i].tick); break; }
            for (int d = lo; d <= 24; d++) {
                std::vector<Event> e[3]; for (auto& x : r.events) e[x.button].push_back(x); auto& mine = e[r.events[i].button]; size_t at = 0; for (size_t j = 0; j < i; j++) at += r.events[j].button == r.events[i].button;
                mine[at].tick += d; for (size_t j = at + 1; j < mine.size() && mine[j].tick <= mine[j - 1].tick; j++) mine[j].tick = mine[j - 1].tick + 1;
                State s = m->start; int stop = std::max(r.events[i].tick, r.events[i].tick + d) + 40; size_t used[3] = {};
                while (s.tick < stop && !s.dead()) { for (int order = 0; order < 3; order++) for (int c = 0; c < 3; c++) while (used[c] < e[c].size() && e[c][used[c]].tick <= s.tick) press(s, m->world, e[c][used[c]++], false); step(s, m->world); }
                if (!s.dead()) okd.push_back(d);
            }
            for (auto& in : r.windows[i].parts) for (int d = in.lo; d <= in.hi; d++) got.push_back(d); compared++; ones += r.windows[i].ticks() == 1; CHECK(got == okd, "%s trial %d input %zu (button %d at %d): %zu vs %zu", kind[k], trial, i, r.events[i].button, r.events[i].tick, got.size(), okd.size());
        }
        Params p = Params::quick(); Analyzer full(m, p); auto base = full.baseline(route.events); full.windowsFor(base);
        for (int q2 = 0; q2 < 3 && !spikes.empty(); q2++) { // edits
            auto l2 = std::make_shared<Level>(*m); auto id = spikes[R(int(spikes.size()))]; for (auto& o : l2->world.objs) if (o.id == id) { o.x += R(9) - 4; o.y += R(5) - 2; } l2->world.build();
            auto [d0, d1] = dirtyTicks(base, m->world, l2->world); Analyzer i(l2, p), f(l2, p); i.setEdit(dirtyRange(m->world, l2->world)); auto x = i.baseline(base.events, &base, d0, d1); i.windowsFor(x, 0, 1 << 30, &base, d0, d1); auto y = f.baseline(base.events); f.windowsFor(y); reused += x.reused; all += int(x.windows.size());
            CHECK(x.deathTick == y.deathTick && x.path.size() == y.path.size(), "%s: baseline differs after an edit", kind[k]); for (size_t w = 0; w < x.windows.size(); w++) CHECK(x.windows[w].ticks() == y.windows[w].ticks(), "%s edit, trial %d, input %zu: %d vs %d", kind[k], trial, w, x.windows[w].ticks(), y.windows[w].ticks());
        }
        if (trial < 6) { std::printf("  %-28s %2zu inputs, %4d ticks, windows", kind[k], r.events.size(), end); for (auto& w : r.windows) if (w.open()) std::printf(" open"); else std::printf(" %d", w.ticks()); std::puts(""); }
    }
    std::printf("  %d windows equal an exhaustive replay (%d are 1-tick); %d of %d kept after edits, all equal a fresh analysis\n", compared, ones, reused, all);
}
static void triggers() {
    auto extra = [](B& b, Obj& o, Extra e) { o.extra = int(b.l.world.extras.size()); b.l.world.extras.push_back(e); }; auto until = [](World const& w, State s, auto&& stop) { while (s.tick < 4000 && !s.dead() && !stop(s)) step(s, w); return s; };
    { // spawn trigger -> after 0.5 s -> spawn trigger -> at once -> gravity trigger, and a warp after 0.25 s
        B b; uint32_t a = b.add(Kind::Spawn, 0, 300, 15).id, c = b.add(Kind::Spawn, 0, 5000, 15).id; b.l.world.objs.back().flags = kWait; uint32_t g = b.add(Kind::GravityTrigger, 0, 100, 15).id; b.l.world.objs.back().flags = kWait; b.l.world.objs.back().arg = .5f; uint32_t t = b.add(Kind::TimeWarp, 0, 50, 15).id; b.l.world.objs.back().flags = kWait; b.l.world.objs.back().arg = .2f;
        b.l.world.links = {{c, g, 0}, {a, c, 120}, {a, t, 180}}; auto lv = b.done(1000); auto& w = lv->world; State s = until(w, lv->start, [](State& s) { return s.p[0].x >= 300; }); int hit = s.tick; CHECK(s.p[0].gravMod == 1, "a waiting trigger went off when it was passed");
        s = until(w, s, [](State& s) { return s.p[0].gravMod != 1; }); CHECK(s.tick - hit == 120 && s.p[0].gravMod == .5f, "gravity after %d ticks", s.tick - hit); double x = 0; s = until(w, s, [&](State& s) { return s.warp != 1; }); CHECK(s.tick - hit == 180 && s.warp == .2f, "warp after %d ticks", s.tick - hit); x = s.p[0].x; step(s, w); CHECK(std::abs(s.p[0].x - x - speedOf(1) / 240 * .2) < 1e-3, "a warped step moves %.5f", s.p[0].x - x);
        // the same, set off by touch, and by a moment noted in the recording
        auto o = lv->world; o.objs[0].flags = kTouch; o.build(); s = until(o, lv->start, [](State& s) { return s.p[0].gravMod != 1; }); CHECK(s.tick < hit + 120 && s.tick > hit + 90, "touched at %d", s.tick - 120); World n = lv->world; n.links.clear(); n.timed = {{77, g}}; n.build(); s = until(n, lv->start, [](State& s) { return s.p[0].gravMod != 1; }); CHECK(s.tick == 78, "timed: %d", s.tick);
        // inputs inside that very tick do not lose or repeat it
        State q = lv->start; q.tick = 77; step(q, n, .25); step(q, n, .75); q.tick = 78; CHECK(q.p[0].gravMod == .5f, "timed trigger lost in a split tick"); World l = lv->world; l.links = {{a, a, 10}, {a, c, 0}, {c, c, 0}, {c, a, 0}}; l.objs[0].flags = l.objs[1].flags = kMulti; l.build(); s = until(l, lv->start, [](State& s) { return s.tick > 900; }); CHECK(s.tick > 900, "loops end");
    }
    for (float f : {.1f, .5f, .9f, 1.f, 1.7f}) { // a warp above 1 does not make a step longer
        B b; b.add(Kind::TimeWarp, 0, 100, 15).arg = f; auto lv = b.done(400); State s = until(lv->world, lv->start, [](State& s) { return s.p[0].x >= 100; }); double x = s.p[0].x; for (int i = 0; i < 20; i++) step(s, lv->world); CHECK(std::abs(s.p[0].x - x - 20 * speedOf(1) / 240 * std::min(f, 1.f)) < 2e-3, "warp %.1f: %.4f", f, s.p[0].x - x);
    }
    { // teleport trigger: there and not a second time; the exit the recorded run took wins over the first one
        B b; Extra e; e.flags = Extra::kTarget; e.x = 100; e.y = 215; extra(b, b.add(Kind::TeleportTrigger, 2, 300, 900), e); uint32_t id = b.id - 1; auto lv = b.done(1000); int n = 0; State s = lv->start; double was = 0; bool at = false; while (s.tick < 900) { was = s.p[0].x; step(s, lv->world); if (s.p[0].x < was) { n++; at = std::abs(s.p[0].x - 100) < 1e-3 && std::abs(s.p[0].y - 215) < 1e-3 && s.p[0].flip; } }
        CHECK(n == 1 && at && s.p[0].x > 400, "teleported %d times, now at %.1f", n, s.p[0].x); auto w = lv->world; w.exits = {{id, 5000, 700, 300}, {id, 230, 600, 250}, {id + 1, 230, 1, 1}}; w.build(); s = until(w, lv->start, [](State& s) { return s.p[0].x > 550; }); CHECK(std::abs(s.p[0].x - 600) < 1e-3 && std::abs(s.p[0].y - 250) < 1e-3, "recorded exit: %.1f %.1f", s.p[0].x, s.p[0].y);
    }
    { // a dual's second player stays where it is
        B b; Extra e; e.flags = Extra::kTarget | Extra::kKeepX; e.y = 400; extra(b, b.add(Kind::TeleportTrigger, 0, 100, 0), e); b.l.start.dual = true; b.l.start.p[1] = b.l.start.p[0]; b.l.start.p[1].flip = true; for (auto& p : b.l.start.p) { p.floorY = 0; p.ceilY = 600; } auto lv = b.done(300); State s = until(lv->world, lv->start, [](State& s) { return s.p[0].y > 300; }); CHECK(s.p[0].y > 300 && s.p[1].y < 300, "%.0f %.0f", s.p[0].y, s.p[1].y);
    }
    { macro::Macro m; m.name = "a"; m.length = 50; m.events = {{3, true}, {9, false}}; m.picks = {{4, false, 1.5f, 2}, {30, true, -7, 8}}; macro::Macro n; CHECK(macro::load(macro::save(m), n) && n.picks == m.picks, "exits kept in the file"); auto old = macro::save(m); old.resize(old.size() - 1 - 2 * 9); CHECK(macro::load(old, n) && n.picks.empty() && n.events == m.events, "a file from before"); macro::move(m, 1, 3); CHECK(m.picks.size() == 1, "an exit after an edit no longer applies"); }
}
static void follows() {
    using analysis::follow; int clean = 0, windows = 0, wrong = 0; long steps = 0;
    for (int seed = 0; seed < 60; seed++) { // the run as the game would show it: nothing differs, nothing is marked, windows are those of the plain analysis
        std::vector<Event> ev; B b = flight(seed, ev); auto lv = b.done(1600); auto s = shoot(lv->world, lv->start, ev, 1600); auto tr = s.trace; auto w = std::make_shared<Level>(*lv); auto c = std::make_shared<Check>(follow(w->world, *tr, ev, false)); steps += c->ticks; clean += c->slips.empty(); CHECK(c->slips.empty(), "seed %d: tick %d %s", seed, c->slips[0].tick, c->slips[0].what.c_str());
        if (seed % 4) continue; Params p = Params::quick(); p.maxShift = 12; Analyzer a(lv, p), t(w, p); t.setTrace(tr, c); auto r = a.baseline(ev), q = t.baseline(ev); a.windowsFor(r); t.windowsFor(q); for (size_t i = 0; i < r.windows.size(); i++) { windows++; wrong += q.windows[i].suspect || q.windows[i].ticks() != r.windows[i].ticks(); }
    }
    CHECK(clean == 60 && wrong == 0, "%d clean, %d windows wrong", clean, wrong); std::printf("  60 flights through teleports with portals at the exit: %ld steps, all reproduced; %d windows, none marked, all equal the plain analysis\n", steps, windows);
    int marked = 0, off = 0, total = 0, plain = 0, named = 0, silent = 0;
    int shown = 0; for (int seed = 0; seed < 24; seed++) { // the game turns gravity over somewhere for a reason the analysis does not know
        std::vector<Event> ev; B b = flight(seed, ev); auto lv = b.done(1600); int at = 500 + seed * 7; B d = b; double x = shoot(lv->world, lv->start, ev, at).end.p[0].x; d.add(Kind::Gravity, 2, float(x), 165, 5, 400); auto truth = d.done(1600); auto s = shoot(truth->world, truth->start, ev, 1600); auto w = std::make_shared<Level>(*lv); auto c = std::make_shared<Check>(follow(w->world, *s.trace, ev, false)); CHECK(c->real >= 1 && c->real <= 2, "seed %d: %d", seed, c->real); if (!c->real) continue; named += c->slips[0].what == "gravity";
        Params p = Params::quick(); p.maxShift = 12; int end = s.end.tick - 1; truth->endTick = w->endTick = end; Analyzer a(truth, p), t(w, p), u(w, p); t.setTrace(s.trace, c); u.setTrace(s.trace); auto r = a.baseline(ev), q = t.baseline(ev), z = u.baseline(ev); a.windowsFor(r); t.windowsFor(q); u.windowsFor(z);
        for (size_t i = 0; i < r.windows.size(); i++) if (r.windows[i].analysed && q.windows[i].analysed && ev[i].tick < end - 100) { total++; marked += q.windows[i].suspect; auto raw = [](Window const& v) { for (auto& p : v.parts) if (p.lo <= 0 && p.hi >= 0) return p.ticks(); return 0; }; shown += !layout::unknown(q.windows[i]) && q.windows[i].ticks() != r.windows[i].ticks(); { bool no = raw(q.windows[i]) != r.windows[i].ticks(); off += no; silent += no && !q.windows[i].suspect; } plain += raw(z.windows[i]) != r.windows[i].ticks(); }
    }
    CHECK(marked < 20, "%d marked ? although the difference was carried over", marked); CHECK(named == 24, "cause named %d times", named); CHECK(off < plain && silent == 0 && shown == 0, "%d wrong, %d of them not marked, %d without learning", off, silent, plain); std::printf("  24 flights where the game does something unknown once: %d of %d windows marked ?, %d of them wrong and %d of those shown as a number (%d wrong when the difference is not learned)\n", marked, total, off, shown, plain);
    { // the camera moves the ship's floor and ceiling all the time: every timing gets the same ones, nothing is marked, and the numbers are those with that ceiling
        int inputs = 0, ask = 0, wrong = 0, closed = 0, wide = 0; for (int seed = 0; seed < 12; seed++) {
            std::mt19937 g(seed); B b; auto& p = b.l.start.p[0]; p.mode = Mode::Ship; p.flip = seed % 2; p.y = 180; p.ground = p.standing = false; p.floorY = 0; p.ceilY = 300;
            auto lv = b.done(1100); auto where = [&](int t) { return float(25 * std::sin(t * .08 + seed)); }; auto run = [&](std::vector<Event> const& e, int to, std::vector<State>* out, bool fly, std::vector<Event>* made) { State s = lv->start; size_t k = 0; if (out) out->push_back(s); bool down = false;
                while (s.tick < to && !s.dead()) { if (fly && s.tick % 14 == 0) { bool up = s.p[0].y + s.p[0].vy * 8 < 150 + 40 * std::sin(s.p[0].x / 150 * 3.14159) ; bool want = up != s.p[0].flip; if (want != down) { down = want; made->push_back({s.tick, want}); press(s, lv->world, want, false, false); } }
                    while (k < e.size() && e[k].tick <= s.tick) press(s, lv->world, e[k++], false); step(s, lv->world); s.p[0].floorY = where(s.tick); s.p[0].ceilY = 300 + where(s.tick); if (out) out->push_back(s); } return s; };
            std::vector<Event> ev; auto tr = std::make_shared<std::vector<State>>(); run({}, 1100, tr.get(), true, &ev); for (size_t i = 60; i < tr->size(); i += 45) { auto& at = (*tr)[i].p[0]; bool up = i / 45 % 2; double far = up ? -1e9 : 1e9; for (auto& z : *tr) if (std::abs(z.p[0].x - at.x) < 21) far = up ? std::max(far, z.p[0].y) : std::min(far, z.p[0].y); float off = 15 + 8 + 1.f + g() % 8; b.add(Kind::Hazard, 0, float(at.x), float(far) + (up ? off : -off), 4, 8); } lv = b.done(1100); tr->clear(); auto e = run(ev, 1100, tr.get(), false, nullptr); if (e.dead() || ev.size() < 6) continue; auto w = std::make_shared<Level>(*lv); w->endTick = 1099; auto c = std::make_shared<Check>(follow(w->world, *tr, ev, false)); CHECK(c->real == 0 && c->slips.size() > 200, "seed %d: %d called real of %zu", seed, c->real, c->slips.size());
            Params q = Params::quick(); q.maxShift = 12; q.lookahead = 0; q.adjust = 0; q.settle = false; q.tail = 40; Analyzer a(w, q); a.setTrace(tr, c); auto r = a.baseline(ev); a.windowsFor(r);
            for (size_t i = 1; i < ev.size() && ev[i].tick < 1000; i++) { auto& v = r.windows[i]; inputs++; ask += v.suspect; wide += v.open(); int lo = 0, hi = 0; auto good = [&](int d) { auto t = ev; t[i].tick += d; if (d && (t[i].tick <= t[i - 1].tick || (i + 1 < t.size() && t[i].tick >= t[i + 1].tick))) return -1; return int(!run(t, std::max(ev[i].tick, t[i].tick) + 40, nullptr, false, nullptr).dead()); };
                if (v.main < 0) { wrong++; continue; } auto& in = v.parts[v.main]; bool same = true; for (int d = in.lo - 1; d <= in.hi + 1; d++) if (int x = d < -12 || d > 12 ? -1 : good(d); x >= 0) same &= (x == 1) == (d >= in.lo && d <= in.hi); (void)lo; (void)hi; wrong += !same; closed += !v.open(); } }
        CHECK(inputs > 60 && !ask && !wrong && closed > 10, "%d inputs, %d marked, %d wrong, %d closed", inputs, ask, wrong, closed); std::printf("  ships under a ceiling that keeps moving: %d inputs (%d wide open), %d marked ?, %d wrong against trying each timing\n", inputs, wide, ask, wrong); }
    { // small corrections by the drift fix neither mark windows nor spoil them; a deadly-looking object the run went through does not make everything impossible
        std::vector<Event> ev; B b = flight(3, ev); auto lv = b.done(1600); int n = 0; auto s = shoot(lv->world, lv->start, ev, 1200, [&](State& s) { if (s.tick % 150 == 0) { s.p[0].y += .3; n++; } }); auto w = std::make_shared<Level>(*lv); w->endTick = s.end.tick - 1; auto c = std::make_shared<Check>(follow(w->world, *s.trace, ev, false)); CHECK(n > 2 && c->real == 0 && int(c->slips.size()) == n, "%d corrections, %zu found, %d real", n, c->slips.size(), c->real);
        Params p = Params::quick(); p.maxShift = 12; Analyzer t(w, p); t.setTrace(s.trace, c); auto q = t.baseline(ev); t.windowsFor(q); int sus = 0; for (auto& v : q.windows) sus += v.suspect; CHECK(sus == 0, "%d marked for drift", sus);
        auto g = shoot(lv->world, lv->start, ev, 1600); auto h = b; auto& at = (*g.trace)[600].p[0]; h.add(Kind::Hazard, 0, float(at.x), float(at.y), 10, 10); auto bad = h.done(1600); auto cc = std::make_shared<Check>(follow(bad->world, *g.trace, ev, false)); CHECK(cc->real >= 1 && cc->slips[0].by == h.id - 1 && cc->slips[0].what.find("went through") == 0, "ghost not found"); Analyzer e(bad, p); e.setTrace(g.trace, cc); auto y = e.baseline(ev); e.windowsFor(y); int dead = 0, flagged = 0; for (auto& v : y.windows) { dead += layout::impossible(v); flagged += v.suspect; } CHECK(dead == 0 && flagged > 0, "%d impossible, %d marked", dead, flagged);
        auto json = formats::checkJson(*cc, bad->world, g.trace.get(), "\"modVersion\": \"t\"", [](uint32_t) { return 8; }); CHECK(json.find("\"differing\": 0") == std::string::npos && json.find("\"object\": {\"id\": 8") != std::string::npos, "%s", json.c_str());
        auto full = formats::exportJson(y, {}, false, "x", json); CHECK(full.find("simulationCheck") != std::string::npos, "export"); 
    }
    { // wide windows: a jump over one spike with a long, known run-up; reach finds the true width, and only for the windows that need it
        B b; for (int k = 0; k < 5; k++) b.add(Kind::Hazard, 0, 500.f + 600 * k, 3, 1, 3); auto lv = b.done(2700); std::vector<Event> ev; for (int k = 0; k < 5; k++) { int t = int((500 + 600 * k) / speedOf(1) * 240) - 50; ev.push_back({t, true}); ev.push_back({t + 3, false}); } Params p = Params::quick(), q = p; q.reach = layout::kEasyReach; Analyzer a(lv, p), c(lv, q); auto r = a.baseline(ev), y = c.baseline(ev, &r, 1 << 30, -1); a.windowsFor(r); c.windowsFor(y, 0, 1 << 30, &r, 1 << 30, -1);
        CHECK(layout::easy(r.windows) && layout::easy(y.windows), "an easy level"); for (int k = 0; k < 5; k++) { int n = 0; for (int d = -60; d <= 60; d++) { std::vector<Event> e = ev; e[k * 2].tick += d; e[k * 2 + 1].tick = std::max(e[k * 2 + 1].tick, e[k * 2].tick + 1); auto z = Analyzer(lv, p).baseline(e); n += z.deathTick < 0; } auto& v = y.windows[k * 2]; CHECK(v.ticks() == n && !v.capHi && n > 49, "jump %d: %d, by trying everything %d, before %d", k, v.ticks(), n, r.windows[k * 2].ticks()); CHECK(layout::rowOf(v, layout::Style::Wide) == 8, "counts as 50+"); }
        Window v; v.analysed = true; v.main = 0; auto row = [&](int n) { v.parts = {{0, n - 1, 0, double(n)}}; return std::string(layout::row(layout::Style::Wide, layout::rowOf(v, layout::Style::Wide)).name); }; for (auto [n, want] : {std::pair{9, "9+:"}, {10, "9+:"}, {11, "11+:"}, {14, "13+:"}, {15, "15+:"}, {17, "17+:"}, {20, "17+:"}, {21, "21+:"}, {29, "21+:"}, {30, "30+:"}, {40, "40+:"}, {49, "40+:"}, {50, "50+:"}, {121, "50+:"}}) CHECK(row(n) == want, "%d frames in row %s", n, row(n).c_str());
        row(8); std::vector<Window> all(4, v); CHECK(!layout::easy(all), "eight frames is not that easy"); row(5); CHECK(layout::text(v, layout::Style::Whole, false) == "5" && layout::text(v, layout::Style::Whole, false, true) == "5-", "releases end in -"); v.suspect = v.capLo = true; CHECK(layout::text(v, layout::Style::Whole, false, true) == "5-+?", "%s", layout::text(v, layout::Style::Whole, false, true).c_str());
    }
}
static void ends() { // runs that end early: whatever happens at the end says nothing about the inputs before it
    for (int seed = 0; seed < 6; seed++) { // a wall right behind the finish line changes nothing
        std::vector<Event> ev; B b = flight(seed, ev), c = b; auto lv = b.done(1600); auto s = shoot(lv->world, lv->start, ev, 1600); int fin = -1; for (auto& e : ev) if (e.tick > 700 && fin < 0) fin = e.tick + 12; std::erase_if(ev, [&](Event const& e) { return e.tick >= fin; });
        if (fin < 0 || int(s.trace->size()) <= fin || s.trace->back().dead()) continue; double x = (*s.trace)[size_t(fin)].p[0].x; c.add(Kind::Hazard, 0, float(x + 45), 300, 20, 900); auto wall = c.done(1600); wall->endTick = wall->finish = lv->endTick = lv->finish = fin; Params p = Params::max(); p.maxShift = 12; p.reach = 0;
        auto run = [&](std::shared_ptr<Level> l) { Analyzer a(l, p); auto r = a.baseline(ev); a.windowsFor(r); return r; }; auto u = run(lv), v = run(wall); wall->finish = 0; auto w = run(wall); int same = 0, was = 0; for (size_t i = 0; i < ev.size(); i++) same += u.windows[i].main >= 0 && v.windows[i].main >= 0 && u.windows[i].ticks() == v.windows[i].ticks(), was += w.windows[i].main >= 0 && w.windows[i].ticks() == u.windows[i].ticks();
        CHECK(same == int(ev.size()), "seed %d: %d of %zu windows the same with a wall behind the finish", seed, same, ev.size()); CHECK(was < int(ev.size()), "seed %d: the wall was not in the way", seed);
    }
    int runs = 0, inputs = 0, last = 0, wrong = 0; std::mt19937 g(5);
    for (int seed = 0; seed < 24; seed++) {
        std::vector<Event> ev; B b = flight(seed, ev); auto lv = b.done(1600); int cut = 500 + int(g() % 900); bool crash = seed % 2;
        if (crash) std::erase_if(ev, [&](Event const& e) { return e.tick >= cut; }); // the player stops pressing and flies into something
        auto s = shoot(lv->world, lv->start, ev, 1600); auto tr = std::make_shared<std::vector<State>>(*s.trace);
        if (!crash) { while (tr->back().tick > cut) tr->pop_back(); tr->back().p[0].dead = true; std::erase_if(ev, [&](Event const& e) { return e.tick >= cut; }); } // it dies of something the analysis does not know
        else if (!tr->back().dead()) continue;
        for (bool full : {false, true}) {
            auto w = std::make_shared<Level>(*lv); w->endTick = tr->back().tick; auto t = std::make_shared<std::vector<State>>(*tr); auto c = std::make_shared<Check>(follow(w->world, *t, ev, false));
            Params p = full ? Params::precise() : Params::quick(); p.maxShift = 12; Analyzer a(w, p); a.setTrace(t, c); auto r = a.baseline(ev); a.windowsFor(r); runs++; int before = 0;
            for (size_t i = 0; i < r.windows.size(); i++) if (auto& v = r.windows[i]; v.analysed) { inputs++; before += v.ended; wrong += layout::impossible(v) || layout::unknown(v); if (v.ended) CHECK(layout::text(v, layout::Style::Whole, false).empty(), "a mark on the last input"); }
            CHECK(before <= 2, "%d inputs without a next one", before); last += before;
        }
    }
    CHECK(runs > 30 && wrong == 0, "%d of %d inputs marked although they worked", wrong, inputs); std::printf("  %d runs that die on the way: %d inputs, none called impossible or unknown, %d were the last before the end\n", runs, inputs, last);
    { // let go and pressed again within one tick
        std::vector<Event> ev; B b = flight(2, ev); auto lv = b.done(1600); std::vector<Event> two; for (auto& e : ev) { two.push_back(e); if (e.down && two.size() % 5 == 1) { two.push_back({e.tick + 2, false}); two.push_back({e.tick + 2, true}); } } std::stable_sort(two.begin(), two.end(), [](auto& a, auto& b) { return a.tick < b.tick; });
        auto s = shoot(lv->world, lv->start, two, 1600); Params p = Params::quick(); p.maxShift = 12; auto w = std::make_shared<Level>(*lv); w->endTick = s.end.tick - 1; Analyzer a(w, p); a.setTrace(s.trace); auto r = a.baseline(two); a.windowsFor(r); int bad = 0, n = 0; for (auto& v : r.windows) { n += v.analysed; bad += layout::impossible(v) || layout::unknown(v); } CHECK(two.size() > ev.size() && n > 10 && bad == 0, "%d of %d marked", bad, n); }
    { // an input that really cannot work is still called so: a wall across the way, with nothing after it
        B b; b.add(Kind::Hazard, 0, 900, 300, 5, 400); auto lv = b.done(900); std::vector<Event> ev{{300, true}, {320, false}, {560, true}, {580, false}}; Params p = Params::quick(); Analyzer a(lv, p); auto r = a.baseline(ev); a.windowsFor(r); int bad = 0; for (auto& v : r.windows) bad += layout::impossible(v); CHECK(r.deathTick > 580 && bad == 1 && layout::impossible(r.windows[3]), "%d impossible", bad); }
}
static void keeping() { // what was measured, in its file and back on top of the worked out numbers
    World w; Obj o; o.x = 100; w.objs.push_back(o); std::vector<Event> ev{{10, true}, {20, false}, {30, true}}; auto key = measure::keyOf(ev, w); auto ev2 = ev; ev2[1].tick++; auto w2 = w; w2.objs[0].x++; auto w3 = w; w3.objs[0].id += 7; CHECK(key != measure::keyOf(ev2, w) && key != measure::keyOf(ev, w2) && key == measure::keyOf(ev, w3), "keys");
    std::vector<Window> a(3); a[0].parts = {{-2, 3, -2.25, 3.5, true}}; a[0].main = 0; a[0].real = a[0].capHi = true; a[2] = a[0]; a[2].parts[0] = {0, 0, -.5, .5, false}; a[2].capHi = false; auto d = measure::save(key, a); std::vector<Window> b; CHECK(measure::load(d, key, 3, b) && b.size() == 3 && b[0].real && b[0].capHi && b[0].parts[0].lo == -2 && b[0].parts[0].rhi == 3.5 && b[0].parts[0].fine && !b[1].real && b[2].ticks() == 1, "round trip");
    CHECK(!measure::load(d, key + 1, 3, b) && !measure::load(d, key, 4, b), "another run"); std::mt19937 g(4); for (int i = 0; i < 20000; i++) { auto c = d; for (int k = 0; k < 3; k++) c[g() % c.size()] = uint8_t(g()); if (i % 3 == 0) c.resize(g() % c.size()); std::vector<Window> z; if (measure::load(c, key, 3, z)) for (auto& v : z) CHECK(!v.real || (v.parts.size() == 1 && v.parts[0].lo <= 0 && v.parts[0].hi >= 0), "a damaged file"); }
    std::vector<Window> t(3); for (auto& v : t) { v.analysed = true; v.suspect = true; v.main = -1; v.from = 5; } measure::apply(t, a); CHECK(t[0].ticks() == 6 && !layout::unknown(t[0]) && !layout::impossible(t[0]) && t[0].from == 5 && layout::unknown(t[1]) && t[2].ticks() == 1, "put on top");
}
static void measured() { // the game is right and the simulation is not: the numbers have to be the game's
    keeping(); char const* names[] = {"cube", "ship", "wave"}; Mode modes[] = {Mode::Cube, Mode::Ship, Mode::Wave};
    for (int k = 0; k < 3; k++) { if (auto o = std::getenv("ONLY"); o && std::atoi(o) != k) continue; Measured m; for (int seed = 0; seed < 8; seed++) { B a, b; std::vector<Event> ev; if (!twoLevels(seed * 7 + k, modes[k], a, b, ev, 1500)) continue; measureRun(a.done(1500), b.done(1500), ev, m, std::getenv("SAY") ? 1 : 0); }
        std::printf("  %s: %d inputs; simulation with wrong hitboxes right about %d, the game's measurement about %d (%d wider, %d narrower than the reference search), %d changed by what was believed before; %.1f attempts each (%.1f without a first guess), %.0f ticks each\n", names[k], m.inputs, m.known, m.same, m.over, m.below, m.open, double(m.flights) / m.inputs, double(m.blind) / m.inputs, double(m.ticks) / m.inputs);
        std::printf("     windows of 8 frames or less: %d, simulation right about %d, measured %d exactly and %d within a frame\n", m.tight, m.tightKnown, m.tightSame, m.tightNear);
        CHECK(m.inputs > 40 && m.none == 0 && m.marks == 0 && m.apart == 0, "%s: %d not measured, %d marked", names[k], m.none, m.marks); CHECK(m.same > 2 * m.known && m.tightNear * 10 >= m.tight * 9, "%s: %d right, simulation %d", names[k], m.same, m.known); }
    if (std::getenv("ONLY")) return; Measured m; for (int seed = 0; seed < 4; seed++) { B a, b; std::vector<Event> ev; if (twoLevels(seed * 7 + 1, Mode::Ship, a, b, ev, 900)) measureRun(a.done(900), b.done(900), ev, m, 0, 30); } CHECK(m.marks == 0 && m.inputs > 40 && m.none < m.inputs / 2 && m.over * 10 <= m.inputs && m.tightNear * 10 >= m.tight * 8, "unfaithful checkpoints: %d of %d right, %d wider, %d left alone, %d of %d tight ones", m.same, m.inputs, m.over, m.none, m.tightNear, m.tight); std::printf("  checkpoints the game brings back wrong now and then: %d inputs, %d right, %d left as they were\n", m.inputs, m.same, m.none);
}
static void again() { // Analyse again, on an unchanged level, as often as you like: the same numbers and the whole recording every time
    int runs = 0, ghosts = 0, inputs = 0; auto like = [](Window const& a, Window const& b) { return a.analysed == b.analysed && a.main == b.main && a.suspect == b.suspect && std::abs(a.width() - b.width()) < 1e-9; };
    for (int seed = 0; seed < 8; seed++) {
        std::vector<Event> ev; B b = flight(seed, ev); auto plain = b.done(1600); auto s = shoot(plain->world, plain->start, ev, 1600); if (s.trace->size() < 900) continue;
        // something the game let the player through although the simulation calls it deadly
        auto& mid = (*s.trace)[s.trace->size() / 2].p[0]; auto& wall = b.add(Kind::Hazard, 0, float(mid.x), float(mid.y), 4, 4); (void)wall; auto game = *b.done(1600); game.endTick = s.trace->back().tick; runs++;
        std::shared_ptr<Level> before; std::shared_ptr<Report> first, prev; std::shared_ptr<std::vector<State>> tr = std::make_shared<std::vector<State>>(*s.trace); size_t whole = tr->size();
        auto pass = [&](Level const& open) { // what the background thread does with one press of the button
            auto lv = std::make_shared<Level>(open); lv->world.build(); int d0 = 0, d1 = 1 << 30; if (prev) std::tie(d0, d1) = dirtyTicks(*prev, before->world, lv->world);
            auto t = std::make_shared<std::vector<State>>(*tr); auto c = std::make_shared<Check>(settle(lv->world, *t, ev, false, prev ? &before->world : nullptr, d0)); Params p = Params::quick(); p.maxShift = 12;
            Analyzer a(lv, p); if (prev) a.setEdit(dirtyRange(before->world, lv->world)); a.setTrace(t, c); auto r = std::make_shared<Report>(a.baseline(ev)); a.windowsFor(*r); for (auto& o : lv->world.objs) ghosts += (o.flags & kGhost) != 0; tr = t; before = lv; prev = r; return c->real; };
        int real = pass(game); first = prev; CHECK(first->deathTick < 0 && real > 0, "seed %d: died at %d", seed, first->deathTick);
        for (int k = 0; k < 3; k++) { int n = pass(game); int off = 0; for (size_t i = 0; i < first->windows.size(); i++) { inputs++; off += !like(first->windows[i], prev->windows[i]); } CHECK(tr->size() == whole && prev->deathTick == first->deathTick && !off && n == real, "seed %d, press %d: recording %zu of %zu, death %d, %d windows changed, %d of %d steps noted", seed, k + 2, tr->size(), whole, prev->deathTick, off, n, real); }
        // a real edit further on still cuts the recording there, and what was learned before it stays
        auto moved = game; float x = float((*s.trace)[whole * 3 / 4].p[0].x); Obj o; o.id = 99999; o.kind = Kind::Hazard; o.x = x; o.y = 5000; o.hw = o.hh = 5; moved.world.objs.push_back(o); pass(moved); CHECK(tr->size() < whole && tr->size() > whole / 2 && prev->deathTick < 0, "seed %d after an edit: %zu of %zu, death %d", seed, tr->size(), whole, prev->deathTick);
    }
    CHECK(runs >= 5 && ghosts > 0, "%d runs", runs); std::printf("  %d recordings analysed four times each: %d windows compared, nothing changed and nothing was cut\n", runs, inputs);
}
static void tapes() { // Auto beat's live view: which try is shown, and how it is played
    using namespace tape; auto at = [](float x, float y = 105) { Step s; s.x = x; s.y = y; return s; }; Recorder r; for (int t = 1; t <= 500; t++) r.add(t, at(t)); CHECK(!r.last(), "nothing to show while the first try runs"); r.died();
    auto a = r.last(); CHECK(a && a->died && a->steps.size() == 500 && a->reached() == 500, "the first try, whole"); r.died(); CHECK(r.last() == a, "dying twice is one death");
    for (int t = 301; t <= 900; t++) r.add(t, at(t, 200)); r.close(); auto b = r.last(); CHECK(b != a && !b->died && b->steps.size() == 900 && b->steps[299].y == 105 && b->steps[300].y == 200, "from a checkpoint: what came before is shared"); CHECK(a->steps.size() == 500 && a->steps[300].y == 105, "the old one is left alone");
    for (int t = 1; t <= 200; t++) r.add(t, at(t)); r.died(); CHECK(r.last() == b, "a short look around does not replace it"); r.add(5000, at(5000)); for (int t = 5001; t < 5200; t++) r.add(t, at(t)); r.died(); CHECK(r.last()->steps.size() == 200 && r.last()->reached() == 5199, "begun in the middle"); r.add(-1, at(0)); r.add(1LL << 40, at(0));
    tape::Player p; p.run(.016, nullptr); CHECK(!p.ready(), "nothing yet"); auto big = std::make_shared<Try>(); for (int t = 0; t < 4800; t++) big->steps.push_back(at(t, 105 + (t > 3000 ? 300 : 0))); p.run(.016, big); CHECK(p.ready() && std::abs(double(p.index()) - (4799 - 1920)) < 2, "starts 8 seconds before the end (%zu)", p.index());
    double secs = 0; while (!p.ended() && secs < 20) { p.run(1 / 60., big); secs += 1 / 60.; float d = std::abs(p.camY(320) - p.now().y); CHECK(p.now().y < 160 || d <= 90.01f, "the player stays on screen (%.0f)", d); } CHECK(std::abs(secs - 8) < .1, "at normal speed (%.2f s)", secs); CHECK(p.camY(320) >= 180, "the ground stays at the bottom");
    for (int i = 0; i < 40; i++) p.run(1 / 60., a); CHECK(p.playing() == big, "the end stays a moment"); for (int i = 0; i < 12; i++) p.run(1 / 60., a); CHECK(p.playing() == a && p.index() < 60, "then the newer try, from its start when it is short"); p.run(1e9, a); CHECK(p.index() <= 499, "a long pause does no harm");
    std::printf("  live view: tries, checkpoints and playback\n");
}
static void repairs() { // a macro made for slightly different physics
    using namespace analysis; B b; b.l.world.ground = 90; auto& p = b.l.start.p[0]; p.y = 105; p.floorY = 90; p.ground = p.standing = true; for (int k = 0; k < 14; k++) for (int q = 0; q < 3; q++) b.spike(420 + 300.f * k + 30 * q, 105); auto lv = b.done(1 << 20); float end = 420 + 300 * 14; int stop = 8000; std::vector<Event> good; for (int k = 0; k < 14; k++) { int t = int((450 + 300 * k - 66) / 311.58 * 240); good.push_back({t, true}); good.push_back({t + 6, false}); }
    auto plays = mend::play(*lv, good, end, stop); CHECK(plays.whole, "the run itself gets through (died at %.0f)", plays.x); auto same = mend::repair(*lv, good, end, stop); CHECK(same.whole && same.added == 0 && same.dropped == 0, "a good macro stays as it is");
    int fixed = 0; std::mt19937 rng(5); for (int n = 0; n < 6; n++) { auto bad = good; for (size_t i = 0; i < bad.size(); i += 2) { int d = int(rng() % 19) - 9; bad[i].tick += d; bad[i + 1].tick += d; } if (mend::play(*lv, bad, end, stop).whole) { fixed++; continue; } auto r = mend::repair(*lv, bad, end, stop, 20, 400); auto again = mend::play(*lv, r.events, end, stop); CHECK(r.whole == again.whole, "what it says is what happens"); bool order = true; for (size_t i = 1; i < r.events.size(); i++) order &= r.events[i].tick >= r.events[i - 1].tick; CHECK(order, "inputs stay in order"); fixed += r.whole; } CHECK(fixed == 6, "shaken macros repaired: %d of 6", fixed);
    std::vector<Event> none; CHECK(!mend::play(*lv, none, end, stop).whole, "no inputs, no way through"); auto e = mend::repair(*lv, none, end, stop); CHECK(e.events.size() == size_t(e.added * 2) || !e.whole, "an empty macro does no harm"); int asked = 0; auto quit = mend::repair(*lv, std::vector<Event>{{700, true}, {706, false}}, end, stop, 12, 400, [&] { return ++asked > 3; }); CHECK(!quit.whole, "it can be stopped");
    std::printf("  macro repair: %d of 6 shaken macros get through again\n", fixed);
}
int main(int argc, char** argv) { // argument: one section, or none for all
    struct { char const* n; void (*f)(); } all[] = {{"numbers", numbers}, {"portals", portals}, {"physics", physics}, {"brute", [] { std::mt19937 g(1); brute(g); }}, {"tight", tight}, {"modes", modes}, {"special", special}, {"incremental", incremental}, {"files", files}, {"fine", fine}, {"macros", macros}, {"panel", panel}, {"gameplay", gameplay}, {"paths", paths}, {"triggers", triggers}, {"follow", follows}, {"rules", rules}, {"relations", relations}, {"ends", ends}, {"again", again}, {"measured", measured}, {"tapes", tapes}, {"repairs", repairs}};
    for (auto& t : all) if (argc < 2 || !std::strcmp(argv[1], t.n)) { auto a = std::chrono::steady_clock::now(); std::puts(t.n); t.f(); std::printf("  [%s took %.1f s]\n", t.n, std::chrono::duration<double>(std::chrono::steady_clock::now() - a).count()); }
    std::printf("%d checks, %d failed\n", checks, fails); return fails != 0;
}
