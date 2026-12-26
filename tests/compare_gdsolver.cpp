// Steps core/sim.cpp and gdsolver's copy of the game's player step (MIT, github.com/gdsolver/gdsolver, SelfShadow) side by
// side through the same random levels with the same inputs, and reports where they part. Developer tool: needs a checkout.
//   g++ -std=c++20 -O2 -w -I <gdsolver>/dp/src tests/compare_gdsolver.cpp core/sim.cpp -o cmp
//   cmp <scenario|all> <from seed> <to seed> [verbose]
#include <memory>
#include "dp/constants.hpp"
#include "dp/speed.hpp"
#include "dp/selfshadow.hpp"
#include "dp/shadow_layer.hpp"
#include "../core/sim.hpp"
#include <cstdio>
#include <cstring>
#include <map>
#include <random>
#include <string>
using namespace sim; namespace gc = dp::gdcol; namespace po = dp::gdcol::po;

static int typeOf(Obj const& o) {
    static int const modes[] = {6, 5, 16, 19, 26, 27, 33, 41}, orbs[] = {11, 12, 35, 13, 29, 32, 43, 37, 38, 46}, pads[] = {8, 9, 34, 10, 0, 0, 44};
    switch (o.kind) {
        case Kind::Solid: return o.flags & kBreaks ? 21 : 0; case Kind::Hazard: return 2; case Kind::Slope: return 25; case Kind::Orb: return orbs[o.sub]; case Kind::Pad: return pads[o.sub]; case Kind::ModePortal: return modes[o.sub];
        case Kind::Gravity: return o.sub == 0 ? 4 : o.sub == 1 ? 3 : 42; case Kind::Size: return o.sub ? 18 : 17; case Kind::Speed: return 20; case Kind::Teleport: return 28; default: return 7;
    }
}
static gc::GObj convert(Obj const& o, World const& w) {
    gc::GObj g; g.uid = int(o.id); g.type = typeOf(o); g.cx = g.cx0 = g.prevCx = o.x; g.cy = g.cy0 = g.prevCy = o.y; g.rx = o.x - o.hw; g.ry = o.y - o.hh; g.rw = o.hw * 2; g.rh = o.hh * 2; g.radius = o.radius; g.w0 = g.rw; g.h0 = g.rh; g.bw = g.rw; g.bh = g.rh;
    g.passable = o.flags & kPassable; g.multiAct = o.flags & kMulti; g.flipY = o.flags & kDown; g.extCol = o.flags & kExtended; g.slopeHazard = o.flags & kSharp; g.claim = o.flags & kClaims; g.reverse = o.flags & kReverse; g.objectId = 1;
    if (o.kind == Kind::Slope) { static int const dir[] = {0, 2, 3, 1}; g.slopeDir = dir[o.sub]; g.slopeUphill = o.sub % 2 == 0; g.slopeAngle = std::atan(o.hh / o.hw); g.sy0 = g.slopeUphill ? g.ry : g.ry + g.rh; g.sy1 = g.slopeUphill ? g.ry + g.rh : g.ry; }
    if (o.kind == Kind::Speed) { static int const id[] = {200, 201, 202, 203, 1334}; g.objectId = id[o.sub]; }
    if (o.kind == Kind::Orb && (Boost(o.sub) == Boost::Dash || Boost(o.sub) == Boost::DashFlip)) g.rot = -o.arg;
    if (o.kind == Kind::Teleport) { g.objectId = 2902; g.tpGrav = o.sub; if (o.extra >= 0) { auto& e = w.extras[o.extra]; g.tpEx = e.x; g.tpEy = e.y; g.tpRX = o.x; g.tpRY = o.y; g.tpKeepX = e.flags & Extra::kKeepX; g.tpKeepY = e.flags & Extra::kKeepY; } }
    return g;
}
struct Other { // the reference, driven from button edges alone
    gc::SelfShadow sh; gc::ShadowLayer own; std::vector<gc::GObj> objs; long long t = 0; bool dead = false; int why = 0, by = 0; std::map<int, int> skipped; std::map<int, Obj const*> src;
    Other(World const& w, Player const& p) {
        for (auto& o : w.objs) { objs.push_back(convert(o, w)); src[int(o.id)] = &o; } sh.world = &objs; sh.index(); sh.setMovers({}, true);
        auto& P = sh.img; auto hex = [](char c) { return c <= '9' ? c - '0' : c - 'a' + 10; }; P.b.assign(gc::tmpl::kImageBytes, 0); for (size_t i = 0; i < gc::tmpl::kImageBytes; i++) P.b[i] = uint8_t(hex(gc::tmpl::kImageHex[2 * i]) * 16 + hex(gc::tmpl::kImageHex[2 * i + 1]));
        for (size_t o : {0x5d0, 0x5d4, 0x5d8, 0x5dc, 0x5e0, 0x5e4}) P.i32(o, -1); for (size_t o : {0x5e8, 0x5f0, 0x600, 0x608, 0x610, 0x618, 0x678, 0x680, 0x890}) P.put<int64_t>(o, 0);
        for (size_t o : {size_t(po::PosX), size_t(po::PrevX), size_t(0xa98), size_t(0xa00)}) P.f32(o, float(p.x)); for (size_t o : {size_t(po::PosY), size_t(po::PrevY), size_t(0xa9c), size_t(0xa04), size_t(0xc44)}) P.f32(o, float(p.y));
        for (int off : {0x9c1, 0x9c2, 0x9c3, 0x9c4, 0x9c5, 0x9c6, 0x9cc}) P.u8(size_t(off), 0);
        P.f64(po::Vy, 0); P.u8(po::G, 1); P.u8(po::G2, 1); P.u8(po::Boost, 0); P.u8(po::OnSlope, 0); P.u8(po::WasOnSlope, 0); P.u8(0x561, w.fixGravity); P.u8(0x98d, 0); P.u8(0x98e, 0); P.u8(0x368, 1); P.u8(0x369, 1); P.u8(0x9c8, 0); P.u8(0xbb8, w.fixRobot); P.u8(0xc48, !w.squeeze);
        gc::upd::updateTimeMod(P, .9f); sh.layerTime = 10; P.f64(po::Time, 10); for (size_t o : {0x808, 0x7e0, 0x7e8, 0x7f0}) if (o != 0x7e8) P.f64(o, 0);
        auto& L = sh.L; L.speedA = L.speedB = 1; L.w764 = 90; L.scaleX = gc::tmpl::kScaleX; L.scaleY = gc::tmpl::kScaleY; L.ceilWord = float(w.top); L.maxPortalY = L.minPortalY = 90; L.f1cf = w.fixRadius; own.w764 = 90; own.w764Known = true; sh.seedMemory();
    }
    void step(int edge) {
        gc::SelfIn in; in.tick = t++; in.press1 = edge == 1; in.release1 = edge == 2; sh.L.freeMode = own.freeMode; float mn, mx; if (own.band(1, 0, false, mn, mx)) { sh.L.minPortalY = mn; sh.L.maxPortalY = mx; }
        auto out = sh.step(in); dead = out.died; why = out.why; by = out.whyUid; for (auto& [k, n] : out.unsupportedBy) skipped[k] += n;
        for (auto& f : out.fired) if (int ty = f.first - 1000; ty == 5 || ty == 6 || ty == 16 || ty == 19 || ty == 26 || ty == 27 || ty == 33 || ty == 41) { auto o = src[f.second]; own.modePortal(ty, f.second, o->y, o->flags & kFree, false); }
        float a, b; if (own.band(1, 0, false, a, b)) sh.L.w764 = b;
    }
    double x() const { return sh.img.f32(po::PosX); } double y() const { return sh.img.f32(po::PosY); } double vy() const { return sh.img.f64(po::Vy); } bool flip() const { return sh.img.u8(po::Upside); }
    int mode() const { auto& P = sh.img; return P.u8(0x9c1) ? 1 : P.u8(0x9c3) ? 2 : P.u8(0x9c2) ? 3 : P.u8(0x9c4) ? 4 : P.u8(0x9c5) ? 5 : P.u8(0x9c6) ? 6 : P.u8(0x9cc) ? 7 : 0; } bool mini() const { return sh.img.f32(0x9f8) != 1; }
};
static char const* names[] = {"cube", "ship", "ball", "ufo", "wave", "robot", "spider", "swing"};
static char const* kinds[] = {"solid", "hazard", "slope", "orb", "pad", "mode portal", "gravity portal", "size portal", "speed portal", "dual", "teleport", "special"};
struct Lvl { World w; uint32_t id = 1; Obj& add(Kind k, int sub, float x, float y, float hw = 15, float hh = 15) { Obj o; o.id = id++; o.kind = k; o.sub = uint8_t(sub); o.x = x; o.y = y; o.hw = hw; o.hh = hh; w.objs.push_back(o); return w.objs.back(); } };
static char const* scen[] = {"open", "blocks", "hazards", "saws", "slopes", "corridor", "orbs", "pads", "portals", "mixed"};
static Lvl make(int sc, int mode, bool mini, int seed) {
    std::mt19937 g(seed * 7919 + sc * 101 + mode * 13 + mini); auto R = [&](int n) { return int(g() % n); }; Lvl l; l.w.ground = 90; l.w.top = 2790; l.w.fixGravity = seed % 4 == 3; l.w.fixRobot = seed % 3 == 1; l.w.squeeze = seed % 5 == 2; l.w.fixRadius = seed % 6 == 4; std::string s = scen[sc];
    if (mode) l.add(Kind::ModePortal, mode, 90, 105, 17, 43); if (mini) l.add(Kind::Size, 1, 60, 105, 15, 45); if (int sp = seed % 5; sp != 1) l.add(Kind::Speed, sp, 45, 105, 15, 30); if (seed % 7 == 6) l.add(Kind::Gravity, 1, 120, 105, 12, 38);
    auto slope = [&](int sub, float x, float y, float hw, float hh) -> Obj& { return l.add(Kind::Slope, sub, x, y, hw, hh); };
    if (s == "corridor") { // two saw-tooth walls of slopes around the path, as in wave parts
        float y = 240, gap = 45 + 15 * R(5); bool steep = R(3) == 0; int k = R(4); for (float x = 260; x < 3000; k++) { bool up = k & 1; int len = 1 + R(3); for (int i = 0; i < len; i++) { float hh = steep ? 30 : 15; slope(up ? 0 : 1, x, y + (up ? hh : -hh) - gap, 15, hh); slope(up ? 2 : 3, x, y + (up ? hh : -hh) + gap, 15, hh); y += up ? hh * 2 : -hh * 2; x += 30; if (y < 150 && !up) break; if (y > 330 && up) break; } }
        return l;
    }
    for (int x = 210; x < 3000; x += 30) {
        int k = R(6); float X = float(x), Y = 105 + 30.f * R(9); bool mixed = s == "mixed"; int what = mixed ? R(7) + 1 : sc;
        if (s == "open") break;
        if (what == 1 && k < 3) { auto& o = l.add(Kind::Solid, 0, X, Y); if (R(12) == 0) o.flags |= kPassable; if (R(15) == 0) o.flags |= kBreaks; if (R(8) == 0) o.hh = 7, o.y += 8; }
        if (what == 2 && k < 2) l.add(Kind::Hazard, 0, X, Y - 3, 3, 6);
        if (what == 3 && k < 1) { auto& o = l.add(Kind::Hazard, 0, X, Y, 20, 20); o.radius = 20; }
        if (what == 4 && k < 3) { int q = R(4); float W = 15.f * (1 + R(2)), H = 15; slope(q, X + (W - 15), Y, W, H); if (R(3) == 0) l.add(Kind::Solid, 0, X, Y + (q < 2 ? -30 : 30)); }
        if (what == 4 && k == 5) l.add(Kind::Solid, 0, X, Y);
        if (what == 6 && k < 2) { int q = R(9); auto& o = l.add(Kind::Orb, q, X, Y, 18, 18); if (R(5) == 0) o.flags |= kMulti; if (q == 7 || q == 8) o.arg = float(R(90) - 45); }
        if (what == 7 && k < 2) { int q[] = {0, 1, 2, 3, 6}; auto& o = l.add(Kind::Pad, q[R(5)], X, Y - 12, 12, 3); if (R(3) == 0) o.flags |= kDown; }
        if (s == "portals" && k < 2 || mixed && what == 5 && k == 0) { int q = R(4); if (q == 0) l.add(Kind::ModePortal, R(8), X, Y, 17, 43); else if (q == 1) l.add(Kind::Gravity, R(3), X, Y, 12, 38); else if (q == 2) l.add(Kind::Size, R(2), X, Y, 15, 45); else l.add(Kind::Speed, R(5), X, Y, 15, 30); }
    }
    return l;
}
int main(int c, char** v) {
    std::string want = c > 1 ? v[1] : "all"; int from = c > 2 ? atoi(v[2]) : 0, to = c > 3 ? atoi(v[3]) : 50, say = c > 4 ? atoi(v[4]) : 0, only = c > 5 ? atoi(v[5]) : -1; long all = 0; int parts = 0;
    for (int sc = 0; sc < 10; sc++) if (want == "all" || want == scen[sc]) for (int mode = 0; mode < 8; mode++) if (only < 0 || only == mode) for (int mini = 0; mini < 2; mini++) {
        long ticks = 0; int apart = 0, deaths = 0, shown = 0; std::map<std::string, int> what; std::map<int, int> skipped;
        for (int seed = from; seed < to; seed++) {
            Lvl l = make(sc, mode, mini, seed); World w = l.w; w.build(); State s; s.p[0].y = 105; Other o(w, s.p[0]); std::mt19937 g(seed + 1); bool down = false; int every = 6 + int(g() % 30); State old = s;
            for (int t = 0; t < 2200; t++) {
                int edge = 0; if (int(g() % every) == 0) { down = !down; edge = down ? 1 : 2; press(s, w, down, false, false); } old = s; step(s, w); double oy = o.y(), ovy = o.vy(); bool og = o.sh.img.u8(po::G); o.step(edge); ticks++; auto& p = s.p[0]; std::string d; 
                if (p.dead != o.dead) d = p.dead ? "only mine dies" : "only theirs dies"; else if (p.dead) { deaths++; break; }
                else if (int(p.mode) != o.mode()) d = "mode"; else if (p.mini != o.mini()) d = "size"; else if (p.flip != o.flip()) d = "gravity"; else if (std::abs(p.x - o.x()) > .02) d = "x"; else if (std::abs(p.y - o.y()) > .02) d = "y"; else if (std::abs(p.vy - o.vy()) > .01) d = "speed";
                if (d.empty()) continue; apart++; Obj const* n = p.dead ? w.find(p.killer) : o.dead ? w.find(uint32_t(o.by)) : nullptr; double best = 1e9; if (!n) for (auto& q : w.objs) { double e = std::max(std::abs(q.x - p.x) - q.hw, std::abs(q.y - p.y) - q.hh); if (e < best) { best = e; n = &q; } }
                what[d + " / " + names[int(old.p[0].mode)] + (old.p[0].mini ? " mini" : "") + " / " + (n ? kinds[std::min(int(n->kind), 11)] : "nothing")]++;
                if (shown++ < say) std::printf("   seed %d tick %d %s: mine %.4f %.4f v %.4f g%d f%d d%d sl%d  theirs %.4f %.4f v %.4f g%d f%d d%d why %d by %d  before %.4f %.4f v %.4f hold%d sl%d | %.4f v %.4f g%d killer %u near #%u %s sub %d at %.1f %.1f (%.1f %.1f) flags %u\n", seed, t, d.c_str(), p.x, p.y, p.vy, p.ground, p.flip, p.dead, p.onSlope, o.x(), o.y(), o.vy(), o.sh.img.u8(po::G), o.flip(), o.dead, o.why, o.by, old.p[0].x, old.p[0].y, old.p[0].vy, old.p[0].hold, old.p[0].onSlope, oy, ovy, og, p.killer, n ? n->id : 0, n ? kinds[std::min(int(n->kind), 11)] : "-", n ? n->sub : 0, n ? n->x : 0, n ? n->y : 0, n ? n->hw : 0, n ? n->hh : 0, n ? n->flags : 0);
                break;
            }
            for (auto& [k, n] : o.skipped) skipped[k] += n;
        }
        all += ticks; parts += apart; std::printf("%-9s %-6s %-4s %7ld ticks, %3d of %d runs part, %d deaths agree", scen[sc], names[mode], mini ? "mini" : "", ticks, apart, to - from, deaths); std::vector<std::pair<int, std::string>> top; for (auto& [k, n] : what) top.push_back({-n, k}); std::sort(top.begin(), top.end()); for (size_t i = 0; i < top.size() && i < 4; i++) std::printf("%s %d x %s", i ? "," : ":", -top[i].first, top[i].second.c_str()); if (!skipped.empty()) { std::printf("  [reference lacks"); for (auto& [k, n] : skipped) std::printf(" %d", k); std::printf("]"); } std::puts("");
    }
    std::printf("%ld ticks, %d runs part\n", all, parts);
}
