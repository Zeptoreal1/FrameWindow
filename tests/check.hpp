// Triggers set off by other triggers, teleport triggers, recorded exits, time warp, and the comparison of a recorded
// run with the simulation (follow). The "game" here is core/sim.cpp itself, run on a level that may hold things the
// analysis is not told about. Included by test_core.cpp.
#pragma once
#include "levels.hpp"
#include <random>

struct Shot { std::shared_ptr<std::vector<State>> trace; State end; };
// What the mod can read from the running game: everything but the simulator's own bookkeeping.
inline State readable(State s) { for (auto& p : s.p) { p.used = {}; p.usedAt = 0; p.touch = {}; p.touchN = p.touchNow = 0; p.multiId = 0; p.nextSpeed = -1; p.far = -1e30f; } s.pend = {}; s.nextWarp = -1; s.fired = -1; return s; }
inline Shot shoot(World const& w, State s, std::vector<Event> const& ev, int until, std::function<void(State&)> meddle = {}) {
    Shot o; o.trace = std::make_shared<std::vector<State>>(); size_t k = 0; o.trace->push_back(readable(s));
    while (s.tick < until && !s.dead()) {
        int t = s.tick; double done = 0; for (; k < ev.size() && ev[k].tick <= t; k++) { if (ev[k].frac > done) { step(s, w, ev[k].frac - done); done = ev[k].frac; } press(s, w, ev[k], false); }
        if (done > 0) { step(s, w, 1 - done); s.tick = t + 1; } else step(s, w);
        if (meddle) meddle(s); o.trace->push_back(readable(s));
    }
    o.end = s; return o;
}
// A flight through gates, with everything a level like that has: portals where a teleport comes out, speed changes, orbs.
inline B flight(int seed, std::vector<Event>& ev, int length = 1600) {
    for (int tries = 0;; tries++) {
        std::mt19937 g(seed * 1000 + tries); auto R = [&](int n) { return int(g() % n); }; B b; ev.clear(); auto& w = b.l.world; auto& p = b.l.start.p[0]; Mode m = seed % 3 == 0 ? Mode::Ship : seed % 3 == 1 ? Mode::Wave : Mode::Ufo;
        p.mode = m; p.y = 165; p.floorY = 15; p.ceilY = 315; p.ground = p.standing = false; p.speed = 1; auto more = [&](Obj& o, Extra e) { o.extra = int(w.extras.size()); w.extras.push_back(e); };
        for (int i = 0; i < 4; i++) { // each part ends in a teleport, and something stands right where it comes out
            float x0 = 700.f * i, y1 = 105 + 30.f * R(5); Extra e; e.flags = Extra::kTarget; e.x = x0 + 700; e.y = y1; more(b.add(Kind::Teleport, R(3) ? 0 : 3, x0 + 560, 165, 15, 160), e); int k = R(4);
            if (k == 0) b.add(Kind::Gravity, 2, x0 + 703, y1, 12, 40); else if (k == 1) b.add(Kind::Speed, R(4), x0 + 700, y1, 15, 30); else if (k == 2) b.add(Kind::Size, 1 - i % 2, x0 + 702, y1, 15, 45); else b.portal(seed % 2 ? Mode::Ship : Mode::Wave, x0 + 704, y1);
            for (int q = 0; q < 3; q++) b.spike(x0 + 150 + 120 * q, 40.f + 30 * R(9)); if (R(2)) b.add(Kind::Orb, R(6), x0 + 300, 60.f + 30 * R(7), 18, 18);
        }
        w.build(); bool down = false; for (int t = 5 + R(20); t < length; t += 4 + R(20)) ev.push_back({t, down = !down, false, seed % 4 == 3 ? R(4) * .25 : 0});
        auto s = shoot(w, b.l.start, ev, length); if (s.end.dead() || s.end.p[0].x < 2100) { if (tries < 3000) continue; } b.l.endTick = length; return b;
    }
}
