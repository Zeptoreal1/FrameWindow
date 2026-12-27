// Windows measured by "the game" (core/measure.hpp). The game is played here by core/sim.cpp on the true level, while the
// numbers worked out beforehand come from a level whose hitboxes are wrong, the way a simulation can be wrong about the game.
// Included by test_core.cpp.
#pragma once
#include "../core/measure.hpp"
#include "levels.hpp"
#include <map>
struct Playing { // the game's side: what src/real.cpp does, with a simulated player
    World const& w; State first; std::vector<State> const& run; bool two = false; State kept{}; long ticks = 0; int starts = 0, wobble = 0;
    State step1(State s, std::vector<sim::Event> const& ev, size_t& k) { int t = s.tick; double done = 0; while (k < ev.size() && ev[k].tick <= t) { double f = ev[k].frac; if (f > done) { step(s, w, f - done); done = f; } press(s, w, ev[k++], two); } if (done > 0) { step(s, w, 1 - done); s.tick = t + 1; } else step(s, w); ticks++; return s; }
    measure::Landing play(measure::Flight const& f) {
        State s = f.start ? first : kept; starts += f.start; auto& ev = *f.events; size_t k = 0; while (k < ev.size() && ev[k].tick < s.tick) k++; measure::Landing l; if (wobble && !f.start && kept.tick % 97 < wobble) s.p[0].y += 2; // a checkpoint the game does not bring back exactly
        auto air = [](State const& s) { auto m = s.p[0].mode; return !s.p[0].ground && (m == Mode::Cube || m == Mode::Robot || m == Mode::Ball || m == Mode::Spider); }; int more = 0;
        while (!s.dead() && (s.tick < f.stop || (f.settle && s.tick < f.stop + 400 && (air(s) ? (more = 30) : more-- > 0)))) { s = step1(s, ev, k); if (s.tick < int(run.size())) l.off = std::max(l.off, std::abs(s.p[0].y - run[s.tick].p[0].y)); }
        l.lived = !s.dead(); l.tick = s.tick; if (f.keep && l.lived) kept = s; return l;
    }
};
struct Measured { int inputs = 0, same = 0, known = 0, open = 0, none = 0; long flights = 0, blind = 0, ticks = 0; int tight = 0, tightSame = 0, tightNear = 0, tightKnown = 0; int apart = 0, below = 0, over = 0, marks = 0; };
// Plays `ev` on the true level and measures every input, once knowing the wrong numbers and once knowing none.
inline void measureRun(std::shared_ptr<analysis::Level> truth, std::shared_ptr<analysis::Level> belief, std::vector<sim::Event> const& ev, Measured& m, int say = 0, int wobble = 0) {
    std::vector<State> run{truth->start}; Playing g{truth->world, truth->start, run}; { size_t k = 0; State s = truth->start; while (s.tick < truth->endTick && !s.dead()) { s = g.step1(s, ev, k); run.push_back(s); } } if (run.back().dead()) return; int end = run.back().tick; g.wobble = wobble;
    analysis::Params p = analysis::Params::quick(), full = analysis::Params::precise(); p.maxShift = full.maxShift = 16; p.refine = full.refine = 0; analysis::Analyzer T(truth, full), A(belief, p); auto t = T.baseline(ev), a = A.baseline(ev); T.windowsFor(t); auto tr = std::make_shared<std::vector<State>>(run); A.setTrace(tr); A.windowsFor(a);
    measure::Settings s; s.maxShift = 16; analysis::Analyzer P(belief, full); P.setTrace(tr);
    std::vector<analysis::Window> r[2]; for (int blind = 0; blind < 2; blind++) { measure::Measurer M(a.events, blind ? std::vector<analysis::Window>{} : a.windows, end, s, blind ? measure::Planner{} : [&](int i, int d) { return P.plan(a, i, d); }); g.ticks = 0; while (!M.finished()) M.report(g.play(M.flight())); r[blind] = M.windows(); (blind ? m.blind : m.flights) += M.attempts; if (!blind) { m.ticks += g.ticks; m.apart += M.unsteady; } }
    for (size_t i = 0; i < ev.size(); i++) {
        auto &x = t.windows[i], &k = a.windows[i], &q = r[0][i], &z = r[1][i]; if (ev[i].tick > end - 200) continue; m.inputs++; if (!q.real) { m.none++; continue; } m.marks += q.main < 0 || q.suspect; bool eq = x.main >= 0 && (x.parts[x.main].lo == q.parts[q.main].lo || (q.capLo && x.parts[x.main].lo < q.parts[q.main].lo)) && (x.parts[x.main].hi == q.parts[q.main].hi || (q.capHi && x.parts[x.main].hi > q.parts[q.main].hi)); m.same += eq; m.known += x.main >= 0 && k.main >= 0 && !k.suspect && k.parts[k.main].lo == x.parts[x.main].lo && k.parts[k.main].hi == x.parts[x.main].hi;
        if (x.main >= 0 && x.ticks() <= 8) { m.tight++; m.tightSame += q.ticks() == x.ticks(); m.tightNear += std::abs(q.ticks() - x.ticks()) <= 1; m.tightKnown += !k.suspect && k.ticks() == x.ticks(); }
        m.below += !eq && q.ticks() < x.ticks(); m.over += !eq && q.ticks() > x.ticks(); m.open += z.real && (z.parts[z.main].lo != q.parts[q.main].lo || z.parts[z.main].hi != q.parts[q.main].hi);
        if (say && !eq) std::printf("   input %zu tick %d %s: true %d..%d (%zu parts), believed %d..%d, measured %d..%d, blind %d..%d\n", i, ev[i].tick, ev[i].down ? "press" : "release", x.main < 0 ? 0 : x.parts[x.main].lo, x.main < 0 ? 0 : x.parts[x.main].hi, x.parts.size(), k.main < 0 ? 99 : k.parts[k.main].lo, k.main < 0 ? 99 : k.parts[k.main].hi, q.parts[q.main].lo, q.parts[q.main].hi, z.main < 0 ? 99 : z.parts[z.main].lo, z.main < 0 ? 99 : z.parts[z.main].hi);
    }
}
// A cube over spikes, or a ship or wave between them; the second level has every hitbox off by a little.
inline bool twoLevels(int seed, Mode mode, B& truth, B& belief, std::vector<sim::Event>& ev, int length) {
    std::mt19937 g(seed); auto R = [&](int n) { return int(g() % n); }; auto wrong = [&](Obj o) { float by = (R(2) ? 1 : -1) * (1.5f + R(20) * .1f); o.hw = std::max(1.f, o.hw + by); o.hh = std::max(1.f, o.hh + by); return o; };
    if (mode == Mode::Cube) {
        double x = 500; std::vector<double> at; while (x < length * speedOf(1) / 240 - 200) { int n = 1 + R(3); for (int i = 0; i < n; i++) { auto& o = truth.spike(float(x + 30 * i), 105); o.hh = 5 + R(4); } at.push_back(x + 15 * (n - 1)); x += 250 + R(160); }
        belief = truth; for (auto& o : belief.l.world.objs) o = wrong(o); double v = speedOf(1) / 240; double jump = 45; for (double c : at) { int t = int((c - jump * v * 1.15) / v) + R(3) - 1; ev.push_back({t, true}); ev.push_back({t + 4 + R(20), false}); } return true;
    }
    auto& p = truth.l.start.p[0]; p.mode = mode; p.y = 240; p.ground = p.standing = false; p.floorY = 0; p.ceilY = 480; State s = truth.l.start; World none; none.top = 1e6; bool down = false; std::vector<State> tr; int next = 20; double aim = 240;
    while (s.tick < length) { if (s.tick >= next) { if (R(3) == 0) aim = 160 + R(160); bool want = s.p[0].y + s.p[0].vy * 6 < aim; if (want != down) { down = want; ev.push_back({s.tick, down}); press(s, none, down, false, false); next = s.tick + 8 + R(14); } } step(s, none); tr.push_back(s); if (s.dead()) return false; }
    double h = tr[0].p[0].half(); for (size_t i = 60; i + 60 < tr.size(); i += 24 + R(20)) { bool up = R(2); double far = up ? -1e9 : 1e9; for (auto& z : tr) if (std::abs(z.p[0].x - tr[i].p[0].x) < h + 5) far = up ? std::max(far, z.p[0].y) : std::min(far, z.p[0].y); double room = 1 + R(80) * .1, off = h + 8 + room; truth.add(Kind::Hazard, 0, float(tr[i].p[0].x), float(far + (up ? off : -off)), 4, 8); }
    belief = truth; for (auto& o : belief.l.world.objs) { float room = 0; auto n = wrong(o); (void)room; o.hh = n.hh; o.hw = n.hw; } return true;
}
