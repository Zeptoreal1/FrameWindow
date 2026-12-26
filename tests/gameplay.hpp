// Reversed and sideways gameplay, teleports, forces and platformer: against hand arithmetic, and against the
// same level mirrored or laid on its side. Included by test_core.cpp.
#pragma once
#include "levels.hpp"
#include <functional>

enum class Way { Left, Side, Plat };
// Random levels walked twice: as they are, and mirrored (Left, Plat) or turned on their side. Coordinates are chosen so
// that mirroring is exact in floating point. Left out are the places where the game itself is one-sided: the spider's
// search, the staircase snap, a slope's upright side, and the upright cube's gravity test that "fix gravity" repairs.
struct Twins { int levels = 0, apart = 0, slopes = 0; long ticks = 0; };
inline Twins twins(Way way, int from, int to, int say = 0) {
    Twins out; bool side = way == Way::Side, plat = way == Way::Plat;
    for (int seed = from; seed < to; seed++) {
        std::mt19937 g(seed); auto R = [&](int n) { return int(g() % n); }; B a; auto& w = a.l.world; int set = seed % 5; float ox = side ? 1000 : plat ? -1200 : -2500, oy = 600; w.top = 1e6; w.west = -1e6; w.fixGravity = side; w.platformer = plat;
        for (int x = plat ? -600 : -90; x < 200; x += 30) a.block(x + ox, oy);
        for (int x = plat ? -600 : 200; x < (plat ? 600 : 2400); x += 30) {
            int k = R(12); float X = x + ox, Y = oy + 30 * (R(9) - 3); if (plat && std::abs(x) < 60) Y += 120;
            if (k < 5) { auto& o = a.block(X, Y); if (R(12) == 0) o.flags |= kPassable; if (R(15) == 0) o.flags |= kBreaks; if (plat && R(8) == 0) o.flags |= kIce;
                if (plat && R(8) == 0) { Track t; float s = 20 + R(50), q = .01f + .01f * R(5); bool v = R(2); for (int i = 0; i < 2100; i++) { float d = std::round(s * std::sin(i * q) * 64) / 64; t.off.push_back({v ? 0 : d, v ? d : 0}); } o.track = int(w.tracks.size()); w.tracks.push_back(t); } }
            else if (k == 5) a.add(Kind::Hazard, 0, X, Y, 4, 4);
            else if (k == 6) { if (plat && set) { auto& o = a.add(Kind::Slope, R(4), X, Y, 15 * (1 + R(2)), 15 * (1 + R(2))); if (R(6) == 0) o.flags |= kIce; if (R(6) == 0) o.flags |= kGrip; } }
            else if (k == 7) { int b = R(8); auto& o = a.add(Kind::Orb, b < 6 ? b : b + 1, X, Y, 18, 18); o.arg = R(120) - 60; if (R(3) == 0) o.flags |= kDown; if (b > 5) { Extra e; e.force = 1; o.extra = int(w.extras.size()); w.extras.push_back(e); } }
            else if (k == 8) { auto& o = a.add(Kind::Pad, R(6), X, Y, 12, 3); if (R(3) == 0) o.flags |= kDown; }
            else if (k == 9 && set > 1) { int m = R(7); a.portal(Mode(m < 6 ? m : 7), X, Y).flags |= kFree; }
            else if (k == 10) a.add(R(2) ? Kind::Gravity : Kind::Size, R(2), X, Y, 12, 40);
            else if (k == 11 && set > 2) { int q = R(3); if (q == 0) a.add(Kind::Speed, R(5), X, Y, 15, 30); else if (q == 1) a.add(Kind::SlideBlock, R(5), X, Y); else { Extra e; e.force = .2f + R(5) * .1f; e.angle = 45 * R(8); if (R(2)) { e.flags = Extra::kRanged; e.lo = .1f; e.hi = .8f; } auto& o = a.add(Kind::Force, 0, X, Y, 30, 30); o.extra = int(w.extras.size()); w.extras.push_back(e); } }
        }
        if (!side) { // objects act column by column, from the left: number them so that both walks meet them in one order
            std::vector<Obj*> v; for (auto& o : w.objs) v.push_back(&o); std::stable_sort(v.begin(), v.end(), [](Obj* a, Obj* b) { return a->x > b->x; }); uint32_t id = 1; for (auto o : v) o->id = id++;
        }
        auto& p = a.l.start.p[0]; p.y = 30 + oy; p.x = ox; if (plat) p.holdL = p.holdR = false; B b = a; auto& q = b.l.start.p[0]; auto turn = [&](float d) { return side ? 90 - d : 180 - d; };
        for (auto& o : b.l.world.objs) {
            if (side) { std::swap(o.x, o.y); std::swap(o.hw, o.hh); if (o.kind == Kind::Slope) o.sub = uint8_t("\2\1\0\3"[o.sub]); if (o.flags & kDown) o.flags = (o.flags & ~kDown) | kLeft; } else { o.x = -o.x; if (o.kind == Kind::Slope) o.sub ^= 1; }
            if (o.kind == Kind::Orb) o.arg = turn(o.arg);
        }
        for (auto& e : b.l.world.extras) e.angle = turn(e.angle);
        for (auto& t : b.l.world.tracks) for (auto& d : t.off) d[0] = -d[0];
        if (side) { q.x = p.y; q.y = p.x; q.side = true; } else { q.x = -p.x; if (!plat) q.left = true; }
        w.build(); b.l.world.build(); State s = a.l.start, u = b.l.start; if (plat) u.p[0].left = true; bool h[3] = {}; out.levels++;
        for (int i = 0; i < 2000; i++) {
            if (R(20) == 0) { h[0] = !h[0]; press(s, w, h[0], false, false); press(u, b.l.world, h[0], false, false); }
            if (plat && R(40) == 0) { int k = 1 + R(2); h[k] = !h[k]; press(s, w, h[k], false, false, k); press(u, b.l.world, h[k], false, false, 3 - k); }
            s.p[0].snapId = u.p[0].snapId = 0; State before = s; step(s, w); step(u, b.l.world); out.ticks++;
            auto &P = s.p[0], &Q = u.p[0]; double x = side ? Q.y : -Q.x, y = side ? Q.x : Q.y;
            if (P.dead != Q.dead || std::abs(P.x - x) > .002 || std::abs(P.y - y) > .002 || std::abs(P.vy - Q.vy) > .002 || std::abs(P.xv + Q.xv) > .002 || P.flip != Q.flip || P.ground != Q.ground || P.mode != Q.mode || P.onSlope != Q.onSlope) {
                out.apart++; bool sl = P.onSlope || Q.onSlope || before.p[0].onSlope; out.slopes += sl; if (say && (say > 1) == sl && out.apart < 12) { std::printf("seed %d tick %d mode %d set %d: %.4f %.4f v %.4f xv %.4f d%d g%d s%d f%d mini%d dash%d | %.4f %.4f v %.4f xv %.4f d%d g%d s%d  before %.4f %.4f v %.4f xv %.4f s%d keys %d%d%d\n", seed, i, int(P.mode), set, P.x, P.y, P.vy, P.xv, P.dead, P.ground, P.onSlope, P.flip, P.mini, P.dash, x, y, Q.vy, -Q.xv, Q.dead, Q.ground, Q.onSlope, before.p[0].x, before.p[0].y, before.p[0].vy, before.p[0].xv, before.p[0].onSlope, h[0], h[1], h[2]);
                    for (auto& o : w.objs) if (std::abs(o.x - P.x) < 70 && std::abs(o.y - P.y) < 80) std::printf("     obj %u kind %d sub %d at %.0f %.0f  %.0f %.0f flags %u arg %.0f track %d\n", o.id, int(o.kind), o.sub, o.x, o.y, o.hw, o.hh, o.flags, o.arg, o.track); }
                break;
            }
            P.dead = Q.dead = false; if (P.y < 100 || P.y > 1400) break;
        }
    }
    return out;
}
