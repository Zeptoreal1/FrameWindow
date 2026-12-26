// The movement and collision rules of Geometry Dash 2.2091, written for speed on plain structs.
// Sources (both MIT, see LICENSES.md): StarryDawn72/open-source-gd-project and gdsolver/gdsolver, which
// reconstruct the player update, button and collision code of that version. This file was checked against them
// by reading, and its numbers by the arithmetic in tests/test_core.cpp. Float and double are mixed on purpose: the game does, and a landing
// or a frame-perfect gap can hang on it.
// Platformer movement, its walls and carrying platforms follow the published 2.2081 decompile (Ishanarunarjpriya/gd-slopes),
// the rest of sideways gameplay, reversing, teleports and forces the 2.2091 sources above.
// Time warp shortens a step (never lengthens it: above 1 the game runs more steps a second instead).
// Not here: the channels of the Rotate trigger, spawn triggers that remap groups, and how a ball's icon lags on ice. What sets
// off a trigger in ways not modelled (counts, collisions, events) and where random or moving exits lead is taken from the recorded run.
#include "sim.hpp"
#include <bit>
namespace sim {
struct Pace { float s; double mult, jump, grav; double vx() const { return double(s) * mult; } };
static constexpr double bits(uint64_t b) { return std::bit_cast<double>(b); }
static constexpr Pace kPace[5] = { // updateTimeMod, constants bit for bit
    {0.7f, bits(0x4017eb85a4f00ef1), bits(0x40253d74d594f26b), bits(0x3fee161c36976bc2)},
    {0.9f, bits(0x4017147b60000000), bits(0x40265c2d20000000), bits(0x3feea99100000000)},
    {1.1f, bits(0x40177ae1cde5d181), bits(0x4026d70e6f2e8c05), bits(0x3feea15fcc1871e7)},
    {1.3f, bits(0x401800008637bd06), bits(0x402675c6c11a1123), bits(0x3feec22467be553b)},
    {1.6f, bits(0x401800008637bd06), bits(0x402675c6c11a1123), bits(0x3feec22467be553b)}};
static Pace const& pace(int i) { return kPace[std::clamp(i, 0, 4)]; }
double speedOf(int i) { return pace(i).vx() * 60; }

void World::bounds(Obj const& o, float& l, float& r, float* b, float* t) const {
    float ex = 0, ey = 0; auto reach = [&](Shape const& s) { float a = s.radius > 0 ? s.radius : s.angle != 0 ? std::hypot(s.hw, s.hh) : s.hw; ex = std::max(ex, a); ey = std::max(ey, s.radius > 0 || s.angle != 0 ? a : s.hh); };
    reach(o.shape()); if (o.track >= 0) for (auto& t : tracks[o.track].turns) reach(t.to);
    if (o.kind == Kind::Slope) { ex *= 2; ey *= 2; } // slopes are tested with a box twice their size
    float x0 = 0, x1 = 0, y0 = 0, y1 = 0;
    if (o.track >= 0) for (auto& p : tracks[o.track].off) if (std::abs(p[1]) < kGone) { x0 = std::min(x0, p[0]); x1 = std::max(x1, p[0]); y0 = std::min(y0, p[1]); y1 = std::max(y1, p[1]); }
    l = o.x - ex + x0; r = o.x + ex + x1;
    if (b) *b = o.y - ey + y0;
    if (t) *t = o.y + ey + y1;
}
Obj const* World::find(uint32_t id) const {
    if (!id) return nullptr;
    if (!lut.empty()) { uint32_t k = id - idBase; return k < lut.size() && lut[k] ? &objs[lut[k] - 1] : nullptr; }
    auto i = std::lower_bound(ids.begin(), ids.end(), std::pair{id, 0u});
    return i != ids.end() && i->first == id ? &objs[i->second] : nullptr;
}
void World::build() {
    start.clear(); items.clear(); lut.clear(); ids.clear(); lines.clear(); cols = rows = 0; turned = false;
    std::stable_sort(links.begin(), links.end(), [](Link const& a, Link const& b) { return a.from < b.from; }); std::stable_sort(timed.begin(), timed.end(), [](Timed const& a, Timed const& b) { return a.tick < b.tick; });
    std::stable_sort(exits.begin(), exits.end(), [](Exit const& a, Exit const& b) { return a.id != b.id ? a.id < b.id : a.tick < b.tick; });
    if (objs.empty()) return;
    std::vector<std::array<float, 4>> bb(objs.size());
    float x0 = 1e30f, x1 = -1e30f, y0 = 1e30f, y1 = -1e30f; uint32_t lo = ~0u, hi = 0;
    for (size_t i = 0; i < objs.size(); i++) {
        auto& e = bb[i]; bounds(objs[i], e[0], e[1], &e[2], &e[3]); turned |= objs[i].angle != 0; if (objs[i].track >= 0) for (auto& t : tracks[objs[i].track].turns) turned |= t.to.angle != 0; lo = std::min(lo, objs[i].id); hi = std::max(hi, objs[i].id);
        x0 = std::min(x0, e[0]); x1 = std::max(x1, e[1]); y0 = std::min(y0, e[2]); y1 = std::max(y1, e[3]);
    }
    for (size_t i = 0; i < objs.size(); i++) if (sim::byLine(objs[i])) lines.push_back(uint32_t(i));
    std::sort(lines.begin(), lines.end(), [this](uint32_t a, uint32_t b) { return objs[a].x != objs[b].x ? objs[a].x < objs[b].x : objs[a].id < objs[b].id; });
    if (hi - lo < objs.size() * 4 + 4096) { idBase = lo; lut.assign(hi - lo + 1, 0); for (size_t i = 0; i < objs.size(); i++) lut[objs[i].id - lo] = uint32_t(i + 1); }
    else { for (size_t i = 0; i < objs.size(); i++) ids.push_back({objs[i].id, uint32_t(i)}); std::sort(ids.begin(), ids.end()); }
    minX = x0; minY = y0; cols = std::min(65000, int((x1 - x0) / cellW) + 1);
    cellH = std::max(60.f, (y1 - y0) / 48); rows = int((y1 - y0) / cellH) + 1;
    auto col = [&](float v) { return std::clamp(int((v - minX) / cellW), 0, cols - 1); };
    auto row = [&](float v) { return std::clamp(int((v - minY) / cellH), 0, rows - 1); };
    std::vector<uint32_t> n(size_t(cols) * rows + 1);
    auto cells = [&](auto const& e, auto&& f) { for (int c = col(e[0]); c <= col(e[1]); c++) for (int q = row(e[2]); q <= row(e[3]); q++) f(size_t(c) * rows + q); };
    for (auto& e : bb) cells(e, [&](size_t k) { n[k + 1]++; });
    for (size_t k = 1; k < n.size(); k++) n[k] += n[k - 1];
    start = n; items.resize(n.back());
    for (size_t i = 0; i < objs.size(); i++) { auto& e = bb[i]; Item it{uint32_t(i), uint16_t(col(e[0])), uint16_t(row(e[2])), e[2], e[3]}; cells(e, [&](size_t k) { items[n[k]++] = it; }); }
}

static bool vehicle(Mode m) { return m == Mode::Ship || m == Mode::Ufo || m == Mode::Swing || m == Mode::Wave; }
static bool runs(Mode m) { return m == Mode::Cube || m == Mode::Robot; }
static float bandOf(Mode m) { return vehicle(m) ? 300 : m == Mode::Ball ? 240 : 270; }

struct Rect {
    float x, y, w, h; // corner and size, as cocos keeps them: which sums are rounded matters
    float r() const { return x + w; } float t() const { return y + h; }
    bool meets(Rect const& o) const { return !(r() < o.x || o.r() < x || t() < o.y || o.t() < y); } // touching counts
    static Rect at(float cx, float cy, float w, float h) { return {cx - w * 0.5f, cy - h * 0.5f, w, h}; }
};
struct Quad { // OBB2D
    float x[4], y[4], ax[2], ay[2]; double org[2];
    Quad(float px, float py, float w, float h, float a) {
        float s = std::sin(a), c = std::cos(a), xx = c * (w * .5f), xy = s * (w * .5f), yx = -s * (h * .5f), yy = c * (h * .5f);
        x[0] = px - xx - yx; y[0] = py - xy - yy; x[1] = px + xx - yx; y[1] = py + xy - yy; x[2] = px + xx + yx; y[2] = py + xy + yy; x[3] = px - xx + yx; y[3] = py - xy + yy;
        for (int k = 0; k < 2; k++) { int j = k ? 3 : 1; ax[k] = x[j] - x[0]; ay[k] = y[j] - y[0]; float i = 1.f / (ay[k] * ay[k] + ax[k] * ax[k]); ax[k] *= i; ay[k] *= i; org[k] = double(ax[k] * x[0] + ay[k] * y[0]); }
    }
    bool covers(Quad const& o) const {
        for (int k = 0; k < 2; k++) {
            double lo = 1e300, hi = -1e300; for (int j = 0; j < 4; j++) { double d = double(ay[k] * o.y[j] + ax[k] * o.x[j]); lo = std::min(lo, d); hi = std::max(hi, d); }
            if (org[k] + 1.0 < lo || hi < org[k]) return false;
        }
        return true;
    }
    bool meets(Quad const& o) const { return covers(o) && o.covers(*this); }
};
struct Near { Obj const* o; float cx, cy, px, py; Rect r; int cell; uint8_t sub; float hw, hh, angle, radius; bool still() const { return cx == px && cy == py; } }; // px, py: one step earlier

static bool offset(World const& w, Obj const& o, int tick, float& x, float& y) {
    x = o.x; y = o.y; if (o.track < 0) return true;
    auto const& t = w.tracks[o.track]; if (t.off.empty() || tick < t.start) return true;
    auto const& p = t.off[std::min<size_t>(tick - t.start, t.off.size() - 1)]; x += p[0]; y += p[1]; return std::abs(p[1]) < World::kGone;
}
bool whereIs(World const& w, Obj const& o, int tick, float& x, float& y) { return offset(w, o, tick, x, y); }
static bool place(World const& w, Obj const& o, int tick, Near& n) {
    n.o = &o; n.sub = o.sub; if (!offset(w, o, tick, n.cx, n.cy)) return false;
    if (o.track < 0 || !offset(w, o, tick - 1, n.px, n.py)) { n.px = n.cx; n.py = n.cy; }
    n.hw = o.hw; n.hh = o.hh; n.angle = o.angle; n.radius = o.radius;
    if (o.track >= 0) if (auto& v = w.tracks[o.track].turns; !v.empty() && tick >= v[0].tick) { auto& t = (std::upper_bound(v.begin(), v.end(), tick, [](int k, Turn const& q) { return k < q.tick; }) - 1)->to; n.hw = t.hw; n.hh = t.hh; n.angle = t.angle; n.radius = t.radius; if (o.kind == Kind::Slope) n.sub = t.sub; }
    float hw = n.hw, hh = n.hh; if (n.angle != 0) { float c = std::abs(std::cos(n.angle)), s = std::abs(std::sin(n.angle)); hw = n.hw * c + n.hh * s; hh = n.hw * s + n.hh * c; }
    n.r = Rect::at(n.cx, n.cy, hw * 2, hh * 2); n.cell = n.cx > 0 ? int(double(n.cx) * double(0.01f)) : 0; /* in double, as the game files its objects: x = 1200 is in column 11 */ return true;
}
static double slopeAt(Near const& s, float x) { // the surface under or over x, continued past both ends
    bool up = s.sub % 2 == 0; double lo = s.r.x, d = x, k = double(s.r.h / s.r.w), r;
    if (lo < d) { d = (d - double(s.r.r())) * k; r = up ? d + double(s.r.t()) : double(s.r.y) - d; }
    else { d = (lo - d) * k; r = up ? double(s.r.y) - d : d + double(s.r.t()); }
    return s.o->flags & kSharp ? r + (s.sub >= 2 ? -4.0 : 4.0) : r;
}
struct Few { // a handful of ids touched during one step
    uint32_t v[12]; int n = 0;
    void add(uint32_t i) { if (!has(i) && n < 12) v[n++] = i; }
    bool has(uint32_t i) const { for (int k = 0; k < n; k++) if (v[k] == i) return true; return false; }
};

struct Run { // one player during one step or one press
    State& s; Player& p; World const& w; int now, at; float dt = 0.25f; // now: the step being played; at: the tick objects are placed at
    float size = 0;                       // the cached hitbox: a size portal only shows after the next move
    float prevX = 0, prevY = 0, platV = 0;
    double headY = 0, footY = 0;          // surfaces touched this step, 0 for none (as in the game)
    Few heads, feet, slopes, lefts, rights, pushers;
    double leftX = 0, rightX = 0; float wallNow = 0, deltaNow = 0; bool broke = false; // platformer: walls, carrying platform
    bool plat, frame = false; float ax = 0, ay = 0; // frame: working in the turned picture of sideways gameplay, about (ax, ay)
    uint32_t topWas = 0, botWas = 0;      // last touched one step earlier
    Run(State& s, int i, World const& w, int at) : s(s), p(s.p[i]), w(w), now(s.tick), at(at), plat(w.platformer) { fresh(); }
    Player& other() { return &p == s.p ? s.p[1] : s.p[0]; }

    // --- small rules -----------------------------------------------------------------------------
    int dir() const { return p.flip ? -1 : 1; }
    float full() const { return p.mode == Mode::Wave ? 10.f : p.mode == Mode::Spider ? 27.f : 30.f; }
    float span() const { return full() * (p.mini ? 0.6f : 1.f); }
    void fresh() { size = span(); }
    void move(float x, float y) { p.x = x; p.y = y; fresh(); }
    Rect box() const { return Rect::at(float(p.x), float(p.y), size, size); }
    Rect core() const { return Rect::at(float(p.x), float(p.y), full() * 0.3f, full() * 0.3f); } // the box that decides deaths; mini does not shrink it
    static double thousandth(double v) { double i = double(int(v)); return v != i ? std::round((v - i) * 1000.0) / 1000.0 + i : v; }
    void vel(double v) { p.vy = thousandth(v); }
    bool within(int since, int ticks) const { return now - since <= ticks; } // 24 ticks are the game's 0.1 s
    double pacing() const { return pace(p.speed).vx(); }
    bool goL() const { return p.holdL && (!p.holdR || p.leftFirst); } // with both held the later one counts
    bool goR() const { return p.holdR && (!p.holdL || !p.leftFirst); }
    bool down(Obj const& o) const { return o.flags & (p.side ? kLeft : kDown); }
    Extra const* extra(Obj const& o) const { return o.extra >= 0 && size_t(o.extra) < w.extras.size() ? &w.extras[o.extra] : nullptr; }
    // Sideways gameplay runs the upright collision code: every object is turned a quarter about the player first, and
    // what the player moved is turned back afterwards. Distances an object moved keep their own two axes swapped.
    Near turn(Near n) const {
        float dx = n.cx - ax, dy = n.cy - ay, mx = n.cx - n.px, my = n.cy - n.py; n.cx = ax - dy; n.cy = ay + dx; n.px = n.cx - my; n.py = n.cy - mx;
        n.r = Rect::at(n.cx, n.cy, n.r.h, n.r.w); if (n.o->kind == Kind::Slope) n.sub = uint8_t((n.sub + 3) % 4); return n;
    }
    bool put(Obj const& o, Near& n) const { if (!place(w, o, at, n)) return false; if (frame) n = turn(n); return true; }
    template <class F> void inFrame(F&& f) {
        if (!p.side) return f();
        float x0 = float(p.x), y0 = float(p.y), k = prevY; ax = x0; ay = y0; frame = true; prevY = y0 - (x0 - prevX); f(); frame = false; prevY = k;
        float x1 = float(p.x), y1 = float(p.y); if (x1 != x0 || y1 != y0) move(x0 + (y1 - y0), y0 - (x1 - x0));
    }
    void hitSolid(Near const& n, float d, bool sticky = false) { inFrame([&] { solid(frame ? turn(n) : n, nullptr, d, sticky); }); }
    void hitSlope(Near const& n, bool forced = false) { inFrame([&] { slope(frame ? turn(n) : n, forced); }); }
    void kill(uint32_t by) { if (p.dead) return; if (auto o = by ? w.find(by) : nullptr; o && o->flags & kGhost) return; p.dead = true; p.killer = by; }
    // "Falling" starts below twice the gravity. Upside down the original check forgets to change sign, and
    // in a dual it changes the wrong one; levels can opt out of the first.
    bool falling() const {
        double g = pace(p.speed).grav;
        if (p.mode == Mode::Swing || w.fixGravity || plat || p.side) { float t = float(g + g); return p.flip ? double(-t) < p.vy : p.vy < double(t); }
        double d = s.dual ? -g : g; return p.flip ? g + g < p.vy : p.vy < double(float(d) + float(d));
    }
    bool seen(uint32_t id) const { for (auto u : p.used) if (u == id) return true; return false; }
    void mark(uint32_t id) { p.used[p.usedAt] = id; p.usedAt = uint8_t((p.usedAt + 1) % p.used.size()); }

    // --- the icon's angle, only when some hitbox is turned -----------------------------------------
    void setRot(float r) { if (p.turns) p.rot = r; }
    void still() { p.spinning = p.spinBall = p.spinSlope = false; p.spin = 0; }
    int roundWay() const { return (p.left ? -1 : 1) * (p.side ? -1 : 1); }
    void rollCube() {
        if (vehicle(p.mode) || p.mode == Mode::Robot || p.mode == Mode::Spider || p.dash) return; p.spinning = true; p.spin = float(180 * dir() * roundWay()) * p.gravMod / (p.mini ? 0.33333334f : 0.43333334f);
    }
    float rollPace() const { static constexpr float k[5] = {1.2405638f, 1, 0.80424345f, 0.6657693f, 0.5409375f}; return k[std::clamp<int>(p.speed, 0, 4)]; }
    void rollBall(float f = 1) { if (p.dash) return; p.spinSlope = f != 1; p.spinK = f; p.spin = float(120 * dir() * roundWay()) / ((p.mini ? .8f : 1.f) * 0.2f * rollPace()); p.spinning = true; }
    void roll() { if (p.dash) return; still(); if (p.mode == Mode::Ball) rollBall(); else rollCube(); }
    void airBall() { if (p.dash) return; p.spinBall = true; p.spin = float(double(float(-340 * dir() * (p.left ? -1 : 1)) * p.gravMod) / (double(p.mini ? .8f : 1.f) * 0.8 * double(rollPace()))); }
    static float blend(float a, float b, float t) {
        float c1 = std::cos(a * .5f), s1 = std::sin(a * .5f), c2 = std::cos(b * .5f), s2 = std::sin(b * .5f), d = s2 * s1 + c2 * c1; if (d < 0) { d = -d; s2 = -s2; c2 = -c2; }
        float u = 1 - t, v = t; if (1 - d > 9.99999975e-05f) { float th = std::acos(d), sn = std::sin(th); u = std::sin(th * (1 - t)) / sn; v = std::sin(th * t) / sn; }
        double r = std::atan2(double(s1 * u + v * s2), double(c1 * u + v * c2)); return float(r + r);
    }
    float nearest(float a) const { // the quarter turn of `a` closest to the present angle
        if ((!runs(p.mode) && p.mode != Mode::Ball) || p.mode == Mode::Robot || p.dash) return a;
        float r = float(int(p.rot) % 360), last = a, cur = a; if (a == r) return a;
        if (a > r) do { last = cur; cur -= 90; } while (cur > r); else do { last = cur; cur += 90; } while (r > cur);
        return std::abs(r - last) > std::abs(r - cur) ? cur : last;
    }
    void lean(float d, float to) {
        if (p.dash) return;
        float f = pace(p.speed).s * 0.174999997f; if (p.mode == Mode::Ship) f *= .5f; else if (!vehicle(p.mode) && p.mode != Mode::Ball && p.standing && !p.onSlope && !p.wasOnSlope) f *= 3;
        p.rot = blend(p.rot * 0.0174532924f, to * 0.0174532924f, std::min(d, f * d)) * 57.2957802f;
    }
    void leanSlope() { if (p.turns) lean(dt, nearest(float(double(p.slopeRot) * 57.295780181884766))); }
    void rotate() {
        if (!p.turns || p.dash) return;
        if (p.mode != Mode::Ball) {
            if (p.onSlope) leanSlope();
            else if (vehicle(p.mode)) {
                float X = float(p.x) - prevX, Y = -(float(p.y) - prevY);
                if (Y * Y + X * X >= dt * 1.20000005f) {
                    float a = std::atan2(Y, X), k = 0.150000006f; if (p.mode == Mode::Ufo) a *= -0.400000006f; if (p.riding) a = 0;
                    if (p.mode == Mode::Ufo) { k = 0.07f; a = p.flip ? std::min(a, 0.1f) : std::max(a, -0.1f); } else if (p.mode == Mode::Wave) k = p.mini ? .4f : .25f;
                    if (p.riding) k *= .25f;
                    p.rot = blend(p.rot * 0.0174532924f, a, std::min(dt, k * dt)) * 57.2957802f;
                }
            } else if (p.standing && !(p.flip ? p.vy > .25 : p.vy < -.25) && !p.wasOnSlope) { still(); lean(dt, nearest(0)); }
            else if (p.mode != Mode::Cube && !p.wasOnSlope) lean(dt * .5f, 0);
        }
        if (p.spin != 0) p.rot += dt / 60.f * p.spin * (p.spinSlope && p.mode == Mode::Ball ? p.spinK : 1.f);
    }

    // --- gravity, orbs, pads, portals --------------------------------------------------------------
    void flipTo(bool up) {
        if (p.flip == up) return;
        p.flip = up; p.flipAt = now; headY = footY = 0; heads.n = feet.n = 0; p.topId = p.botId = topWas = botWas = 0;
        if (p.wasOnSlope || p.onSlope) p.slopeDown = !p.slopeDown;
        p.vy *= 0.5; p.ground = false; if (p.mode == Mode::Ball) { still(); airBall(); }
    }
    bool twins() const { auto c = [](Mode m) { return m == Mode::Wave ? Mode::Cube : m; }; return c(s.p[0].mode) == c(s.p[1].mode); }
    void flipBoth(bool up) { // a dual's players keep opposite gravity while they share a mode
        if (p.flip == up) return;
        flipTo(up);
        if (s.dual && !w.twoPlayer && twins()) { Run o(s, &p == s.p, w, at); o.flipTo(!up); }
    }
    void setLeft(bool v) { if (p.left == v) return; p.left = v; if (p.mode == Mode::Ball && !p.dash) { still(); rollBall(); } }
    void reverse(Obj const& o) { // "reverse sync" slides the player over until both ways meet at the object
        if (plat) return;
        if (Near n; w.reverseSync && place(w, o, at, n)) { float me = float(p.side ? p.y : p.x); p.pend += 2 * ((p.side ? n.cy : n.cx) - (me + p.pend)); }
        setLeft(!p.left);
    }
    void push(double x, double y, bool add) { // updatePlayerForce
        p.uncapped = true; p.vy = add ? y + p.vy : y;
        if (plat) { p.xv = add ? x + p.xv : x; p.affected = true; }
    }
    void propel(float k) {
        p.rising = true; p.standing = p.ground = p.onSlope = p.wasOnSlope = false;
        vel(double(float(dir()) * k * 16.0f * (p.mini ? .8f : 1.f)));
        if (p.mode == Mode::Ball || p.mode == Mode::Spider || p.mode == Mode::Swing) p.vy *= 0.6000000238418579;
        roll();
    }
    void pad(Obj const& o) {
        bool up = !down(o); auto b = Boost(o.sub); if (o.flags & kReverse) reverse(o);
        if (b == Boost::Blue) { propel(0.8f); flipBoth(up); p.ringSince = true; return; }
        if (plat || !w.fixRobot) p.letGo = true;
        if (b == Boost::Spider) { if (p.flip == up) flipTo(!p.flip); spider(); return; }
        float k = 1; auto m = p.mode;
        if (b == Boost::Pink) k = m == Mode::Ship ? .35f : m == Mode::Ufo ? .4f : m == Mode::Ball || m == Mode::Spider ? .7f : .65f;
        if (b == Boost::Red) k = m == Mode::Ship ? (p.mini ? .95f : .63f) : m == Mode::Ufo ? (p.mini ? .98f : .6f) : 1.25f;
        propel(k); p.uncapped = b == Boost::Red;
    }
    static float norm(float v) { return v > 180 ? v - 360 : v < -180 ? v + 360 : v; }
    void dashRot() { setRot((p.side ? 90.f : 0.f) - p.dashAngle + (p.left ? 180.f : 0.f)); }
    void startDash(Obj const& o) {
        if (p.dash) return;
        p.dash = true; still(); p.landAt = -9999; p.dashAt = now; p.dashId = o.id; float a = norm(std::fmod(o.arg, 360.f));
        if (plat) {
            auto e = extra(o); float r = a * 0.01745329238474369f, k = (e ? e->force : 1) * 5.770002f, x = std::cos(r) * k, y = std::sin(r) * k; if (p.side) std::swap(x, y);
            p.dashX = x; p.dashY = y; if (x < 0) setLeft(true);
        } else {
            float off = (p.side ? -90.f : 0.f) + (p.left ? 180.f : 0.f); if (off != 0) a = norm(a + off);
            if (std::abs(a) > 90) a = norm((a > 0 ? 180.f : -180.f) - a);
            a = std::clamp(a, -70.f, 70.f); if (off != 0) a = norm(a - off);
            float r = a * 0.01745329238474369f, x = std::cos(r), y = std::sin(r); if (p.side) std::swap(x, y); p.dashY = y / std::abs(x); p.dashX = std::abs(p.dashY);
        }
        p.dashAngle = a; dashRot();
    }
    void stopDash() {
        if (!p.dash) return;
        p.dash = false; p.landAt = -9999;
        if (plat) if (auto o = w.find(p.dashId)) if (auto e = extra(*o)) { push(p.dashX * e->mod, p.dashY * e->mod, false); if (e->flags & Extra::kStopSlide) p.uncapped = p.affected = false; }
        p.dashId = 0; if (p.mode == Mode::Cube || p.mode == Mode::Ball) setRot(0);
        if (p.mode == Mode::Ball) rollBall();
    }
    bool ring(Obj const& o) {
        if (p.dead || seen(o.id) || p.multiId == o.id || !p.bufferedWas || !p.holdWas || p.dash || (Boost(o.sub) == Boost::Teleport ? p.telNow : p.ringNow)) return false;
        if (o.flags & kMulti) p.multiId = o.id; else mark(o.id);
        (Boost(o.sub) == Boost::Teleport ? p.telNow : p.ringNow) = true; p.ringSince = true; for (int k = 0; k < p.touchN; k++) if (p.touch[k] == o.id) p.touch[k] = 0; // out of the list
        auto b = Boost(o.sub); auto m = p.mode; bool spin = m == Mode::Ball || m == Mode::Swing;
        if (o.flags & kReverse) reverse(o);
        if (b == Boost::Teleport) { if (Near n; place(w, o, at, n)) teleport(n); p.buffered = false; return true; }
        if (b == Boost::Spider) { flipTo(down(o)); spider(); p.hold = false; return true; }
        if (b == Boost::Dash || b == Boost::DashFlip) { if (b == Boost::DashFlip) flipBoth(!p.flip); startDash(o); return true; }
        p.buffered = false;
        if (b == Boost::Black) {
            float v = float(dir()) * -15.f; if (vehicle(m)) { v = float(dir()) * -14.f; if (m == Mode::Ufo) v *= .8f; } else if (m == Mode::Spider) v *= 1.1f;
            vel(double(v)); if (m == Mode::Ball) airBall(); else { still(); rollCube(); } p.uncapped = true; if (spin) p.hold = false; return true;
        }
        p.rising = true; p.standing = p.ground = false; float k = float(pace(p.speed).jump);
        switch (b) {
            case Boost::Blue: k *= .8f; break;
            case Boost::Green: if (m == Mode::Ship) k *= .7f; flipBoth(!p.flip); break;
            case Boost::Pink: k *= m == Mode::Ship ? .37f : m == Mode::Ufo ? .42f : m == Mode::Ball ? .77f : .72f; break;
            case Boost::Red: if (m == Mode::Ship) { if (p.mini) k *= 1.4f; } else k *= m == Mode::Ufo ? (p.mini ? 1.36f : 1.02f) : m == Mode::Ball || m == Mode::Spider ? 1.34f : m == Mode::Robot ? 1.28f : 1.38f; break;
            default: if (m == Mode::Robot) k *= .9f;
        }
        vel(double(float(dir()) * k * (p.mini ? .8f : 1.f)));
        if (m == Mode::Ball) airBall(); else { still(); rollCube(); }
        if (m == Mode::Swing) { p.vy *= 0.6000000238418579; p.hold = false; } else if (m == Mode::Ball || m == Mode::Spider) { p.vy *= 0.699999988079071; p.hold = false; }
        if (b == Boost::Blue) flipBoth(!p.flip);
        if (b == Boost::Red) p.uncapped = true;
        return true;
    }
    void toMode(Mode m) {
        if (p.mode == m) return;
        if (s.dual && !w.twoPlayer && m != Mode::Wave && other().mode == m) flipTo(!other().flip);
        p.modeAt = now;
        for (Mode k : {p.mode, m}) if (vehicle(k)) { p.vy *= 0.5; p.standing = p.ground = false; } // leaving counts as well as entering
        if (m == Mode::Robot || m == Mode::Spider) p.robot = 1.5;
        Mode old = p.mode; bool was = vehicle(old) || vehicle(m); p.mode = m;
        if (was || m == Mode::Robot || m == Mode::Spider || old == Mode::Ball) setRot((old == Mode::Ball || old == Mode::Swing) && p.flip && (m == Mode::Cube || m == Mode::Ball) ? 180.f : 0.f);
        if (p.dash) dashRot();
        if (was && old != Mode::Spider) fresh(); // the hitbox left by a spider lasts until the next move
        still(); if (m == Mode::Cube && vehicle(old)) rollCube();
    }
    void band(float y, Mode m) {
        float h = s.dual ? (vehicle(p.mode) && p.mode != Mode::Swing) || (vehicle(other().mode) && other().mode != Mode::Swing) ? 300.f : 270.f : bandOf(m);
        float lo = std::max(float(w.ground), std::floor((y - h / 2) / 30) * 30);
        for (auto& q : s.p) { q.floorY = lo; q.ceilY = lo + h; }
    }
    void unband() { for (auto& q : s.p) { q.floorY = float(w.ground); q.ceilY = 1e9f; } } // free mode
    bool banded() const { return (!runs(p.mode) || s.dual) && p.ceilY < 1e8f; }
    void dual(bool on, float y) {
        if (on == s.dual) return;
        if (on) {
            Player& q = other(); q = p; s.dual = true; s.dualY = y; band(y, p.mode); q = p;
            q.flip = !p.flip; q.vy = thousandth(-p.vy); q.flipAt = q.modeAt = now; q.spiderAt = -9999; q.robot = 1.5; q.used = {}; q.touch = {}; q.touchN = q.touchNow = 0; q.leftId = q.rightId = q.preId = q.dashId = q.topId = q.botId = q.onId = q.slopeId = q.nextSlope = q.rideSlope = q.slopeSeen = q.snapId = q.multiId = 0;
            q.ground = q.standing = q.rising = q.uncapped = q.riding = q.dash = q.holdWas = q.bufferedWas = q.ringNow = q.ringSince = q.letGo = q.out = q.onSlope = q.wasOnSlope = q.slopeTop = q.slopeDown = false; q.slopeV = q.slopeRot = q.slopeRatio = q.platV = 0;
            if (w.twoPlayer) q.finger = q.hold = q.buffered = false, q.letGo = true;
        } else { // whoever took the portal goes on alone
            s.dual = false; if (&p != s.p) { bool f = s.p[0].finger; s.p[0] = p; s.p[0].finger = f; }
            if (!runs(s.p[0].mode)) band(s.dualY, s.p[0].mode);
        }
    }
    static float nearestTurn(float a) { // convertToClosestDirection
        constexpr float half = 3.1415927f; float k = std::ceil(std::floor(std::abs(a) / half) * 0.5f) * (half + half);
        return a < -half ? k + a : half < a ? a - k : a;
    }
    static void spinBy(float& x, float& y, float d) { if (d != 0) { float c = std::cos(d), n = std::sin(d), u = c * x - n * y; y = c * y + n * x; x = u; } }
    Exit const* leads(uint32_t id) const { // the recorded exit closest in time
        auto i = std::lower_bound(w.exits.begin(), w.exits.end(), id, [](Exit const& e, uint32_t v) { return e.id < v; }); Exit const* best = nullptr;
        for (; i != w.exits.end() && i->id == id; ++i) if (!best || std::abs(i->tick - now) < std::abs(best->tick - now)) best = &*i;
        return best;
    }
    void teleport(Near const& n) { // GJBaseGameLayer::teleportPlayer
        auto e = extra(*n.o); using E = Extra; bool to = !e || e->flags & E::kTarget;
        if (to) {
            float px = float(p.x), py = float(p.y), tx = px, ty = n.o->arg + (n.cy - n.o->y);
            if (e) { tx = e->x; ty = e->y; if (auto q = leads(n.o->id)) { tx = q->x; ty = q->y; } else if (e->flags & E::kPair) ty += n.cy - n.o->y; if (e->flags & E::kSave) { tx -= n.cx - px; ty -= n.cy - py; } if (e->flags & E::kKeepX) tx = px; if (e->flags & E::kKeepY) ty = py; }
            if (!plat && tx < px) p.far = std::max(p.far, px);
            p.teleported = true; move(tx, ty);
        }
        int turn = n.o->kind == Kind::Orb ? (e ? e->ground : 0) : n.o->sub; // an orb's `sub` says that it teleports
        if (turn == 1) flipTo(false); else if (turn == 2) flipTo(true); else if (turn == 3) flipTo(!p.flip);
        if (to) p.standing = false;
        if (!e) return;
        float a = e->angle * 0.017453292f;
        if (e->flags & E::kRedirect) { // turn the present speed towards the exit
            float x = float(p.xv), y = float(p.vy); spinBy(x, y, nearestTurn(a - std::atan2(y, x))); x *= e->mod; y *= e->mod; float len = std::sqrt(y * y + x * x);
            if (e->hi > 0 && len > e->hi) { x *= e->hi / len; y *= e->hi / len; }
            else if (e->lo > 0 && len < e->lo) { if (len != 0) { x *= e->lo / len; y *= e->lo / len; } else { x = std::cos(a) * e->lo; y = std::sin(a) * e->lo; } }
            if (p.side) std::swap(x, y);
            push(x, y, false);
        } else if (e->flags & E::kStatic) {
            if (e->force == 0 && !(e->flags & E::kAdd)) { p.uncapped = false; p.vy = 0; if (plat) { p.xv = 0; p.affected = false; } }
            else { float x = std::cos(a), y = std::sin(a), k = e->force / std::sqrt(y * y + x * x); x *= k; y *= k; if (p.side) std::swap(x, y); push(x, y, e->flags & E::kAdd); }
        }
        if (e->flags & E::kTurnDash && p.dash) {
            float x = float(p.dashX), y = float(p.dashY); spinBy(x, y, nearestTurn(a - std::atan2(y, x)));
            int q = (int(-(std::atan2(y, x) * 57.29578f)) - (p.side ? 90 : 0)) % 360; p.dashAngle = float(-(q < 0 ? q + 360 : q)); if (p.side) std::swap(x, y);
            p.dashX = x; p.dashY = y; if (x < 0) setLeft(!p.side); else if (x > 0) setLeft(p.side);
            dashRot();
        }
    }
    void turnWorld(Obj const& o) { // PlayerObject::rotateGameplay
        auto e = extra(o); if (!e) return;
        double vy = p.vy, go = plat ? p.xv : pacing(); bool f = p.flip, sd = p.side, l = p.left; p.side = e->move == 3 || e->move == 4; flipTo(e->move == 1 || e->move == 4);
        if (!plat) setLeft(e->ground == 2 || e->ground == 3);
        if (sd == p.side && f == p.flip && l == p.left) return;
        if (sd != p.side) { // what was falling is now travelling, and the other way round
            heads.n = feet.n = lefts.n = rights.n = 0; p.topId = p.botId = topWas = botWas = 0; float x = float(vy), y = float(go);
            if (e->flags & Extra::kEdit) { x = e->flags & Extra::kOverride ? e->x : x * e->x; y = e->flags & Extra::kOverride ? e->y : y * e->y; }
            p.vy = double(y); p.uncapped = p.rising = true; p.standing = false; if (plat) { p.xv = double(x); p.affected = true; }
            if (e->flags & Extra::kNoSlide) p.uncapped = p.affected = false;
            if (p.mode == Mode::Cube && !p.spinning && !p.dash) { still(); rollCube(); }
        }
        if (p.dash) {
            if (sd != p.side) { float x = float(p.dashX); p.dashX = p.dashY; p.dashY = x; }
            double a = p.dashAngle; if (l != p.left) { if (sd != p.side) a += 180; a = (a > 0 ? 180 : -180) - a; }
            p.dashAngle = float(a > 180 ? a - 360 : a < -180 ? a + 360 : a); dashRot();
        }
    }
    void spawn(uint32_t id, int depth) { // by another trigger: once, unless it is a multi trigger
        Near n; auto o = w.find(id); if (!o || !place(w, *o, at, n)) return;
        if (!(o->flags & kMulti)) { if (seen(id)) return; mark(id); }
        fire(*o, depth + 1);
    }
    void fire(Obj const& o, int depth = 0) { // triggers act on both players of a dual unless told otherwise
        if (o.kind == Kind::TimeWarp) { s.nextWarp = std::clamp(o.arg, 0.1f, 1.f); return; }
        if (o.kind == Kind::TeleportTrigger) { Near n; if (s.p[0].dead || !place(w, o, at, n)) return; if (&p == s.p) teleport(n); else { Run q(s, 0, w, at); q.now = now; q.teleport(n); } return; } // the first player, whoever set it off
        if (o.kind == Kind::Spawn) {
            if (depth > 8) return;
            for (auto i = std::lower_bound(w.links.begin(), w.links.end(), o.id, [](Link const& l, uint32_t v) { return l.from < v; }); i != w.links.end() && i->from == o.id; ++i) {
                if (i->delay <= 0) { spawn(i->to, depth); continue; }
                for (auto& q : s.pend) if (!q.id) { q = {i->delay, i->to}; break; }
            }
            return;
        }
        for (int i = 0; i < (s.dual ? 2 : 1); i++) {
            if (o.kind == Kind::GravityTrigger) { if (!o.sub || o.sub == i + 1) s.p[i].gravMod = o.arg; }
            else if (&s.p[i] == &p) o.kind == Kind::Reverse ? reverse(o) : turnWorld(o);
            else { Run q(s, i, w, at); q.now = now; o.kind == Kind::Reverse ? q.reverse(o) : q.turnWorld(o); }
        }
    }
    void passLines() { // triggers without "touch" fire when the player gets past them
        float a = p.side ? prevY : prevX, b = float(p.side ? p.y : p.x); bool back = b < a; if (back && !p.left && !plat) return; if (!back && !p.side && !p.left && !plat) a = std::max(a, p.far);
        auto test = [&](Obj const& o) {
            Near n; if (!place(w, o, at, n)) return; float c = p.side ? n.cy : n.cx; if (back ? !(b <= c && c < a) : !(a < c && c <= b)) return;
            if (!(o.flags & kMulti)) { if (seen(o.id)) return; mark(o.id); }
            fire(o);
        };
        if (p.side || !w.tracks.empty()) { for (auto i : w.lines) test(w.objs[i]); return; }
        for (auto i = std::lower_bound(w.lines.begin(), w.lines.end(), std::min(a, b), [&](uint32_t k, float v) { return w.objs[k].x < v; }); i != w.lines.end() && w.objs[*i].x <= std::max(a, b); ++i) test(w.objs[*i]);
    }
    void shove(Near const& n) { // a force block: adds to what the next step will push with
        auto e = extra(*n.o); if (!e) return; p.forceT = 2; if (e->id > 0) { if (pushers.has(uint32_t(e->id))) return; pushers.add(uint32_t(e->id)); }
        float r = std::max(1.f, n.radius > 0 ? n.radius : std::max(n.r.w, n.r.h) * .5f), dx = float(p.x) - n.cx, dy = float(p.y) - n.cy, a, k = e->force; bool rel = e->flags & Extra::kRelative;
        a = rel ? std::atan2(dy, dx) + e->angle * 0.017453292f : e->angle * 0.017453292f;
        if (e->flags & Extra::kRanged) {
            float d = std::sqrt(dx * dx + dy * dy), q = rel ? (d < r ? 1 - d / r : 0) : (r - std::sin(a) * dy - std::cos(a) * dx) / r * .5f; k = e->lo + (e->hi - e->lo) * std::clamp(q, 0.f, 1.f);
        }
        p.fx += std::cos(a) * k; p.fy += std::sin(a) * k; float len = std::sqrt(p.fx * p.fx + p.fy * p.fy); if (len > 9999) { p.fx *= 9999 / len; p.fy *= 9999 / len; }
    }

    // --- the spider's jump ---------------------------------------------------------------------------
    bool circle(Near const& n, Rect const& r) const { float x = std::clamp(n.cx, r.x, r.r()) - n.cx, y = std::clamp(n.cy, r.y, r.t()) - n.cy; return std::sqrt(x * x + y * y) < n.radius || (x == 0 && y == 0); }
    void look(Rect const& r, bool solid, std::vector<Near>& v) const { // sorted by the side facing the spider
        v.clear(); int a = std::max(0, int(r.x > 0 ? r.x * .01f : 0) - 1), b = int((r.r() > 0 ? r.r() * .01f : 0) + 1);
        w.query(r.x, r.r(), r.y, r.t(), [&](Obj const& o) {
            if (solid ? o.kind != Kind::Solid && o.kind != Kind::Slope : o.kind != Kind::Hazard) return;
            Near n; if (o.flags & kExtended || !place(w, o, at, n) || n.cell < a || n.cell > b) return;
            if (n.radius > 0 ? !circle(n, r) : !r.meets(n.r)) return;
            if (!solid && n.angle != 0 && !Quad(n.cx, n.cy, n.hw * 2, n.hh * 2, n.angle).meets(Quad(r.x + r.w * .5f, r.y + r.h * .5f, r.w, r.h, 0))) return;
            v.push_back(n);
        });
        order(v);
    }
    void order(std::vector<Near>& v) const {
        bool up = p.flip; std::sort(v.begin(), v.end(), [up](Near const& a, Near const& b) { int k = up ? int(b.r.t() * 10) - int(a.r.t() * 10) : int(a.r.y * 10) - int(b.r.y * 10); return k ? k < 0 : a.cell != b.cell ? a.cell < b.cell : a.o->id < b.o->id; });
    }
    void spider() { // worked out along u (travel) and v (the jump), so sideways gameplay only swaps the two
        bool sd = p.side, free = runs(p.mode) || sd || p.ceilY > 1e8f; float u = float(sd ? p.y : p.x), v = float(sd ? p.x : p.y), k = (p.mini ? .6f : 1.f) * 8, half = size * .5f, lo = p.floorY, hi = p.ceilY; Rect me = Rect::at(u, v, size, size);
        if (free) { lo = std::max(sd ? 0.f : float(w.ground), v - 3000); hi = v + 3000; }
        auto see = [&](Rect r, bool solids, std::vector<Near>& out) {
            look(sd ? Rect{r.y, r.x, r.h, r.w} : r, solids, out); if (!sd) return;
            for (auto& n : out) { std::swap(n.cx, n.cy); std::swap(n.px, n.py); n.r = {n.r.y, n.r.x, n.r.h, n.r.w}; }
            order(out);
        };
        auto surface = [&](Near const& o, float& to) { // the slanted side of a slope, if it faces the spider
            if (o.o->kind != Kind::Slope) return false;
            Near n = o; if (sd) { Run q(s, &p == s.p ? 0 : 1, w, at); q.ax = float(p.x); q.ay = float(p.y); place(w, *o.o, at, n); n = q.turn(n); }
            if ((n.sub >= 2) == p.flip) return false;
            to = o.cy + float(slopeAt(n, float(p.x)) - double(n.cy)) - (p.flip ? -half : half); return true;
        };
        Rect ray = me; if (!p.flip) { ray.y += ray.h - 2; ray.h = hi - ray.y; } else { float d = ray.y - lo; ray.y = lo; ray.h = d + 2; }
        Rect front{me.w * .5f + me.x, ray.y, me.w * .5f + 1, ray.h}, thin{ray.x + (ray.w - k) * .5f, ray.y, k, ray.h}, wide{ray.x, ray.y, ray.w + 4, ray.h};
        if (plat) { front.x = me.x + 1; front.w = me.w - 2; } else if (p.left) front.x = me.x - me.w * .5f - 1;
        std::vector<Near> st, hz; see(front, true, st); see(thin, false, hz);
        bool widened = false; float to = 0;
        for (int round = 0; round < 2; round++) {
            if (round || (st.empty() && !hz.empty())) { widened = true; see(wide, true, st); }
            to = 0; bool toHazard = false, found = false; float prev = 0;
            if (st.empty()) { if (!hz.empty()) { toHazard = true; to = hz[0].cy; } }
            else for (size_t i = 0; i < st.size() && !found; i++) {
                auto& o = st[i]; to = p.flip ? half + o.r.t() : o.r.y - half; bool sl = surface(o, to);
                if (p.flip ? !(to <= v + 10) : !(to >= v - 10)) continue;
                if (plat ? !sl : p.left ? !(o.r.r() < u) : !(o.r.x > u)) { found = true; break; }
                bool blocked = false; Rect spot = me; spot.y = to - me.h * .5f;
                for (size_t j = 0; j < st.size() && !blocked; j++) if (j != i) { Rect q = st[j].r; if (!sl) { q.h -= 4; q.y += 2; } blocked = q.meets(spot); }
                if (!blocked) { found = true; break; }
                if (!sl) to = prev; else if (prev != 0) to = p.flip ? std::max(to, prev) : std::min(to, prev);
                prev = to;
            }
            if (!toHazard && !found) to = 0;
            if (!plat || prev == 0) { if (to == 0) to = p.flip ? half + lo : hi - half; }
            else if (to == 0 || (p.flip ? prev > to : prev < to)) to = prev;
            if (toHazard || hz.empty()) break;
            float h = hz[0].cy; if (p.flip ? !(h > to) : !(to > h)) break;
            if (widened) { to = h; break; }
        }
        if (sd) move(to, float(p.y)); else move(float(p.x), to);
        flipTo(!p.flip); vel(p.flip ? 1.0 : -1.0); p.hold = false; p.spiderAt = now; if (runs(p.mode)) setRot(sd ? (p.flip ? 90.f : 270.f) : p.flip ? 180.f : 0.f);
    }

    // --- velocity: PlayerObject::updateJump -------------------------------------------------------------
    void jump(float t) {
        Mode m = p.mode; bool up = p.flip; int d = dir(); float g = float(pace(p.speed).grav); if (!runs(m)) g = 0.958199f;
        float G = p.gravMod != 1 ? g * p.gravMod : g;
        if (plat && p.onSlope) { float a = std::abs(p.slopeAng * 57.29578f); auto o = a >= 40 && a < 80 ? w.find(p.slopeId) : nullptr; if (a >= 80 || (o && o->flags & kIce)) p.ground = false; }
        if (plat && m == Mode::Ship) { g *= .8f; G *= .8f; }
        if (vehicle(m)) {
            float z = p.mini ? .85f : 1.f, low = .8f; double v = p.vy, hi = double(8.f / z), dn = double(-6.4f / z);
            if (up ? (v <= 0 && -hi < v) || (0 <= v && v < -dn) : (0 <= v && v < hi) || (v <= 0 && dn < v)) p.uncapped = false;
            if (m == Mode::Wave) { int h = p.hold ? 1 : -1; vel(pace(p.speed).vx() * double(d) * double(h)); }
            else if (m == Mode::Ship) {
                float k = .8f; bool h = p.hold;
                if (p.uncapped) { if (up ? 0 < v : v < 0) k = -1; if (!h && !falling()) k = 1.2f; }
                else if (h) k = -1; else if (!falling()) k = 1.2f;
                vel(double(-((float(d) * t * (0 <= k ? G : g) * k * (h && falling() ? .5f : .4f)) / z)) + v);
                if (h) p.standing = false;
            } else {
                if (p.buffered && p.hold) {
                    p.buffered = false;
                    if (m == Mode::Swing) { flipTo(!up); vel(double(float(v) * .8f)); }
                    else if (double to = double((p.mini ? 8.f : 7.f) * float(d) * z); up ? to < v : to > v) {
                        vel(to);
                        if ((p.wasOnSlope || p.onSlope) && 0 < p.slopeV) { double a = p.vy; vel(double(p.slopeV * .5f) + a); vel(std::min(p.vy, double(float(a * 1.399999976158142)))); }
                    }
                }
                float q = float(dir()) * (t * G);
                if (m == Mode::Ufo) q = q * (falling() ? .8f : 1.2f) * .5f / z; else { q *= p.mini ? .6f : .4f; z = low = 1; }
                vel(double(-q) + p.vy); if (p.hold) p.standing = false;
            }
            if (!p.uncapped && m != Mode::Wave) {
                bool f = p.flip; vel(std::max(p.vy, double(f ? -8.f / z : low * -8.f / z))); vel(std::min(p.vy, double(f ? low * 8.f / z : 8.f / z)));
            }
            if (falling()) p.rising = false;
            return;
        }
        float k = m == Mode::Cube ? 1.f : m == Mode::Robot ? .9f : .6f; bool H = p.hold && (m != Mode::Robot || p.buffered);
        // climbing a slope that is too steep to stand on only works a few times
        bool against = (p.forcedL && !goL()) || (p.forcedR && !goR()); if (against && p.lastL != p.forcedL && !p.uphill) p.slopeJumps = 0;
        bool can = !plat || !against || p.slopeJumps < 2;
        if (H && p.ground && !p.dash && (can || m == Mode::Spider)) {
            if (m == Mode::Spider) { spider(); return; }
            p.rising = true; p.standing = p.ground = p.buffered = p.letGo = false; p.robot = 0;
            float j = float(pace(p.speed).jump); if (m == Mode::Robot) j *= .5f;
            if (!p.forcedL && !p.forcedR && p.slopeJumps > 0) { p.slopeJumps = 0; p.slideAt = now; }
            if (plat && against) { if (p.slick && std::abs(p.xv) > pacing()) j = float(std::abs(p.xv) / pacing() + double(j)); else if (p.slopeJumps > 0) j *= float(p.slopeJumps) * -.3f + 1; p.slopeJumps++; }
            vel(double(float(d) * j * (p.mini ? .8f : 1.f)));
            if ((p.wasOnSlope || p.onSlope) && 0 < float(d) * p.slopeV && (!plat || 4 < std::abs(p.xv))) {
                double a = p.vy, q = std::min(1.0, std::max(0.4000000059604645, (now - p.slopeAt) / 24.0)); float b = m == Mode::Ball ? p.slopeV : float(double(p.slopeV) * q);
                vel(double(b * .25f) + a); double cap = double(float(a * 1.399999976158142)); vel(up ? std::max(p.vy, cap) : std::min(p.vy, cap));
            }
            if (m == Mode::Ball) { flipTo(!up); p.vy *= 0.6000000238418579; p.hold = false; } else if (m == Mode::Cube) { still(); rollCube(); }
            return;
        }
        double step = double(float(d) * t * G * k);
        if (p.rising) {
            if (m == Mode::Robot && p.hold && !p.letGo && p.robot < 1.5) { p.robot += double(t * .1f); vel(step + p.vy); } // the boost cancels gravity
            vel(p.vy - step); if (falling() || (plat && (up ? p.vy >= 0 : p.vy <= 0))) p.rising = p.standing = false; return;
        }
        if (falling() && !(plat && now - p.landAt < 12 && can)) p.ground = false; // so a jump still works for a few steps after an edge
        vel(p.vy - step); vel(up ? std::min(p.vy, 15.0) : std::max(p.vy, -15.0));
        if (m == Mode::Cube && !p.spinning && !p.onSlope && !p.riding && !(plat && p.standing) && (up ? .25 < p.vy : p.vy < -.25)) { still(); rollCube(); }
        if (falling() && (up ? 4.0 < p.vy : p.vy < -4.0)) p.standing = false;
    }
    void run(float t) { // platformer: PlayerObject::updateMove
        double most = pacing(), v = p.xv, v0 = v, dt = double(t); if (p.onSlope && !p.slopeDown && !p.slopeUnder) most *= double(std::cos(p.rideAng));
        bool L = goL(), R = goR(), fl = p.forcedL, fr = p.forcedR, any = L || R || fl || fr, slow, along = ((fl && L) || (fr && R)) && std::abs(v) >= most * 0.949999988079071 && p.onSlope && !p.slopeUnder; double k = 1;
        if (p.ice) k = 0.20000000298023224;
        else if (!p.standing && p.lastL != L) { double q = (now - p.slideAt) / 240.0; if (p.slopeJumps > 0) k = 0.20000000298023224; else if (q < 0.5) k = double(float((q + q) * 0.800000011920929 + 0.20000000298023224)); }
        if (p.sliding || along) {
            double q = p.vyBefore < 0 ? p.vyBefore / -15.0 * 0.30000001192092896 + 1.0 : 1.0; if (along) p.slideForce += q * double(t * 0.25f);
            most += p.slideForce; p.sliding = true;
        }
        double a = dt * 0.5 * k, f; if ((L && v > 0) || (R && v < 0)) a *= 1.5;
        if (L || R) { p.drag = 0; if ((L && -most < v) || (R && v < most)) v += L ? -a : a; f = 0.05000000074505806; slow = false; }
        else {
            slow = true;
            if (p.ice) f = 0.20000000298023224;
            else { f = double(float(std::min(p.drag + 0.2, 1.0))); auto m = p.mode; p.drag += (p.standing ? .2f : m == Mode::Ship || m == Mode::Ball || m == Mode::Ufo ? .02f : m == Mode::Robot || m == Mode::Spider ? .1f : .05f) * t; }
        }
        if (std::abs(v) < 0.5) p.affected = false;
        if (p.affected || p.slick) slow = true;
        if ((p.affected || p.slick || p.coasting) && !p.ice) f = w.easySlide || any ? 0.05000000074505806 : 0.20000000298023224;
        else if (p.slideOn && !p.ice) f = 0.10000000149011612;
        if (fl || fr) { // a slope over 40 degrees pulls down
            p.lastL = fl;
            if (!(fl && L) && !(fr && R)) {
                double deg = p.slopeId ? double(std::abs(p.slopeAng * 57.29578f)) : 0.0, q = (std::clamp(deg, 40.0, 80.0) - 40.0) / 40.0, g = dt * 0.5 * (q * 0.5 + 0.5) * 0.4000000059604645, add; if (p.mode == Mode::Ship) g *= 0.699999988079071;
                if ((fl && 0 < v) || (fr && v < 0)) {
                    double m = q * 0.699999988079071 + 1.350000023841858 - (p.mode == Mode::Ship ? 0.25 : p.mode == Mode::Ball ? 0.2800000011920929 : p.mode == Mode::Spider ? 0.20000000298023224 : 0.0);
                    if (p.ice) m *= 4; if ((fl && !R) || (fr && !L)) m *= 0.800000011920929;
                    add = a * m; if (std::abs(add) <= std::abs(g)) add = g;
                } else add = (fl && R) || (fr && L) ? a + g : g;
                if (p.onSlope && !p.wasStanding && p.slopeJumps > 0 && !p.slopeUnder) v *= 0.800000011920929;
                slow = false; v += fl ? -add : add;
            }
        }
        if (p.slideOn && !p.ice && !fl && !fr && (p.lastL ? 0 < v : v < 0)) p.slideOn = false;
        double c = p.ice || p.slick ? 0.15000000596046448 : 1.0; auto over = [&] { return std::abs(v) < 0.009999999776482582 || (0 < v0 && v < 0) || (v0 < 0 && 0 < v); };
        if (slow || most < std::abs(v)) { v += c * -(f * v) * dt; if (over()) { v = 0; p.coasting = p.affected = p.slideOn = p.slick = false; } }
        else if (over()) p.coasting = p.affected = p.slideOn = p.slick = false;
        if (p.coasting) { p.momentum += (p.ice || p.slick ? 0.15000000596046448 : 1.0) * -(f * p.momentum) * dt; if (std::abs(p.momentum) < 1) p.coasting = false; }
        p.xv = v;
        if (p.dash) p.xv = most; else { if (L && !p.left) setLeft(true); if (R && p.left) setLeft(false); }
    }
    void advance() {
        float t = dt * 0.9f; p.vy = std::clamp(p.vy, -1000.0, 1000.0); if (plat) p.xv = std::clamp(p.xv, -1000.0, 1000.0); prevX = float(p.x); prevY = float(p.y);
        jump(t);
        if (p.forceT > 0) {
            float k = 1; auto m = p.mode; if (m == Mode::Ship) k = .47f; else if (m == Mode::Ufo) k = .58f; else if (m == Mode::Swing) k = .4f; else if (m == Mode::Ball || m == Mode::Spider) k = .6f; else if (m == Mode::Robot) k = .9f;
            if (p.mini) { if (m == Mode::Ship) k = .5875f; else if (m == Mode::Ufo) k = .72499996f; else if (m == Mode::Swing) k = .61538464f; }
            double dv = double(t * p.fy * k); vel(dv + p.vy); if (dv != 0) p.uncapped = true;
            if (p.flip ? dv < 0 : 0 < dv) p.robot += dv / 12.9399995803833 * 1.5;
            if (plat) { p.xv += double(p.fx * t); if (p.fx != 0) p.affected = true; }
        }
        if (p.dash) p.vy = 0;
        if (plat) run(t);
        double go = (plat ? p.xv : pacing()) * double(dt), dx = go, dy = double(t) * p.vy;
        if (p.dash) { if (plat) { dx = p.dashX * double(t); dy = p.dashY * double(t); p.xv = p.dashX; p.vy = p.dashY; } else dy = p.dashY * dx; }
        else if (p.mode == Mode::Wave) { dy = std::abs(dx) * dir() * (p.hold ? 1 : -1); if (p.mini) dy += dy; }
        if (p.left && !plat) dx = -dx;
        float along = float(dx + double(p.pendStep)), up = float(dy); if (p.side) std::swap(along, up);
        move(float(p.x) + along, float(p.y) + up);
        p.pendStep = 0; if (p.pend != 0) { float q = std::min(std::abs(p.pend), float(go * 0.02)); if (p.pend < 0) q = -q; p.pendStep = q; p.pend -= q; }
        p.holdWas = p.hold; p.bufferedWas = p.buffered; p.ringNow = p.telNow = false; p.fx = p.fy = 0; pushers.n = 0;
        for (auto b : {&p.blockD, &p.blockH, &p.blockJ, &p.blockF, &p.forceT, &p.noBoostX, &p.noBoostY}) if (*b > 0) --*b;
        if (plat && p.dash) if (auto o = w.find(p.dashId)) if (auto e = extra(*o); e && e->hi > 0 && float(now - p.dashAt) / 240 > e->hi) { stopDash(); p.hold = false; }
    }

    // --- landing ---------------------------------------------------------------------------------------
    void land() { // hitGround
        double v = p.vy; p.vy = 0; p.sliding = p.ice = false; p.landAt = now; p.standing = true; if (double(dir()) * v <= 5) p.ground = true;
        if (p.mode != Mode::Ball) { if (p.spinning || p.wasOnSlope) still(); }
        else { if (p.spinSlope && !p.onSlope) still(); if (p.spinBall) still(); if (!p.spinning && !p.dash) { still(); rollBall(); } }
    }
    void bump() { bool g = p.ground, q = p.standing; int a = p.landAt; land(); p.ground = g; p.standing = q; p.landAt = a; } // hitGroundNoJump
    void foot(double v) { if (footY == 0 || (p.flip ? v <= footY : v >= footY)) footY = v; }
    void head(double v) { if (headY == 0 || (p.flip ? v >= headY : v <= headY)) headY = v; }
    void footAt(uint32_t id) { if (id && id != p.botId) { p.botId = id; feet.add(id); } }
    void headAt(uint32_t id) { if (id && id != p.topId) { p.topId = id; heads.add(id); } }
    void contact(bool below, uint32_t id) { float h = size * .5f, y = float(p.y); if (below) { foot(double(y - float(dir()) * h)); footAt(id); } else { head(double(y + float(dir()) * h)); headAt(id); } }
    void hitHead() { if (p.blockF > 0) { flipTo(!p.flip); p.vy = p.flip ? 2 : -2; p.rising = true; p.standing = false; if (p.blockJ > 0) p.ground = p.hold = p.buffered = false; } }
    // Running up a staircase in rhythm puts the cube on the same spot of every step.
    void stairs(Near const& n) {
        Obj const* o = p.snapId != n.o->id && !p.side ? w.find(p.snapId) : nullptr; Near q;
        if (o && o->kind == Kind::Solid && !(o->flags & kBreaks) && place(w, *o, at, q)) {
            static constexpr float up[5] = {90, 120, 150, 180, 120}, down[5] = {120, 150, 195, 225, 150}, two[5] = {60, 90, 120, 135, 90}, tol[5] = {1, 1, 2, 2, 1};
            int i = std::clamp<int>(p.speed, 0, 4); float a = p.mini && i && i < 4 ? 90.f : up[i], e = tol[i], d = float(dir()), dx = n.cx, dy = n.cy;
            auto is = [&](float x, float y) { return std::abs(dx - (q.cx + x)) <= e && std::abs(dy - (q.cy + y)) <= e; };
            if (is(a, d * 30) || is(down[i], -d * 30) || is(two[i], d * 60)) { double to = double(n.cx) + double(p.snapDx), x = p.x; if (double(e) < std::abs(to - x)) to = to <= x ? x - double(e) : double(e) + x; move(float(to), float(p.y)); }
        }
        p.snapId = n.o->id; p.snapDx = float(p.x) - n.cx;
    }

    // --- blocks: PlayerObject::collidedWithObjectInternal -------------------------------------------------
    // `part`: one side of a slope instead of the whole object. Surfaces count when the player's edge, moved
    // inwards by a margin, is on the right side of them now or was a step ago; the small inner box decides deaths.
    bool solid(Near const& n, Rect const* part, float d, bool sticky = false) {
        bool up = p.flip, fly = vehicle(p.mode), flyBall = fly || p.mode == Mode::Ball, whole = !part; Rect r = part ? *part : n.r; Rect me = box(); float ph = size; int g = dir();
        uint32_t id = whole ? n.o->id : 0; bool oneWay = whole && n.o->flags & kPassable, breaks = whole && n.o->flags & kBreaks;
        double depth = plat && !p.wasOnSlope && !p.onSlope ? 5 : 10, margin = double(g) * depth; if (fly && !plat) margin = double(float(g) * 6.f); if (p.wasOnSlope) margin += double(g) * double(p.slopeOff);
        bool towards = false, away = false, fast = false; float pv = 0;
        if (d > 0 && !n.still()) {
            if (up ? n.cy < n.py : n.cy > n.py) { pv = (n.cy - n.py) / d; fast = 5.0 < double(std::abs(pv)); margin += double(g) * double(std::abs(pv)); if (!plat) platV = pv; towards = true; }
            else away = n.cy != n.py;
        }
        bool headOk = (p.blockH > 0 || p.blockF > 0 || plat) && !oneWay, crack = false; float y = float(p.y), moved = y - prevY;
        double footNow = double(y - ph * .5f * float(g)) + margin, footWas = footNow - double(moved), headNow = double(y + float(g) * ph * .5f) - margin, headWas = headNow - double(moved);
        double top = r.t(), bot = r.y; bool simple = p.mode == Mode::Cube, onTop = false, onBottom = false, bySlope = false, open = true;
        auto setY = [&](float v) { move(float(p.x), v); };
        auto remember = [&] { if (!whole) return; p.onId = id; if (n.o->flags & kNoBoostY) p.noBoostY = 2; if (n.o->flags & kNoBoostX) p.noBoostX = 2; };
        auto done = [&](bool isHead) { if (simple && p.blockJ > 0 && p.ringSince) p.hold = false; if (isHead) { if (fly && towards) vel(platV); hitHead(); if (crack) { broke = true; mark(id); } } return true; };
        auto touch = [&](bool isHead, bool plain) {
            if (simple && whole) stairs(n);
            if (!headOk || plain) { if (isHead) bump(); else land(); } else p.vy = 0;
            double e = up ? (isHead ? top : bot) : (isHead ? bot : top);
            if (isHead) { if (!breaks && !oneWay) { head(e); headAt(id); } } else { foot(e); footAt(id); remember(); platV = pv; }
        };
        auto inner = [&] { return r.meets(core()); };
        auto shatter = [&] { mark(id); return true; };
        bool isHead = false;
        if (p.mode != Mode::Wave || p.blockD > 0) {
            if (p.onSlope || p.wasOnSlope || slopes.n) { // a slope next to the block hides its edge
                bool any = p.onSlope || p.wasOnSlope || part;
                for (int i = 0; i < slopes.n && !(onTop && onBottom); i++) {
                    Obj const* o = w.find(slopes.v[i]); Near q; if (!o || !put(*o, q)) continue;
                    if (!any && o->id != p.slopeId && !(q.r.x < n.cx && n.cx < q.r.r())) continue;
                    Rect z = Rect::at(q.r.x + q.r.w * .5f, q.r.y + q.r.h * .5f, q.r.w * 1.2f, q.r.h * 1.1f); if (!z.meets(r) || !z.meets(me)) continue;
                    bySlope = true; bool t = q.sub >= 2, rises = q.sub % 2 == 0, cur = o->id == p.slopeId; double e = slopeAt(q, rises == t ? r.r() : r.x);
                    if (top <= e + 2 && (!t || cur)) onTop = true;
                    if (e - 2 <= bot && (t || cur)) onBottom = true;
                }
            }
            bool low = !up || (flyBall && !oneWay); // may stand on or bump against the upper side
            isHead = up ? top <= footNow || top <= footWas : bot >= footNow || bot >= footWas;
            if (plat) { // blocks are walls unless the narrower box is over or under them
                if ((p.onSlope || p.wasOnSlope) && isHead != p.slopeUnder) bySlope = false;
                crack = isHead && breaks && !broke && (up ? moved < 0 : 0 < moved); open = sticky || r.meets({2.5f + me.x, me.y, me.w - 5, me.h});
            }
            if (open && (low || headOk)) {
                double a = up ? headNow : footNow, b = up ? headWas : footWas;
                if (a >= top || b >= top) {
                    if (up && p.mode == Mode::Ufo && breaks && !plat) { if (inner()) return shatter(); open = false; }
                    else if ((0 < p.vy && !p.wasOnSlope && !fast) || (bySlope && onTop)) {
                        double v = p.vy;
                        if (!up) { if (!isHead && towards) { setY(float(double(ph * .5f) + top)); land(); foot(top); footAt(id); remember(); platV = pv; vel(v); vel(std::max(p.vy, double(platV))); } }
                        else if (isHead && away) { setY(float(double(ph * .5f) + top)); bump(); if (!breaks && !oneWay) { head(top); headAt(id); } vel(double(float(v))); vel(std::max(p.vy, double(platV) + 1)); hitHead(); if (crack) { broke = true; mark(id); return true; } }
                        open = false;
                    } else { setY(float(double(ph * .5f) + top)); touch(isHead, low); return done(isHead); }
                }
            }
            if (open) {
                bool plain = !(!up && (!flyBall || oneWay));
                if (plain || headOk) {
                    double a = up ? footNow : headNow, b = up ? footWas : headWas;
                    if (a <= bot || b <= bot || (id && id == (up ? botWas : topWas))) {
                        bool skip = false;
                        if (!up && p.mode == Mode::Ufo && breaks && !plat) { if (inner()) return shatter(); skip = true; open = false; }
                        if (!skip) {
                            double v = p.vy;
                            if ((0 <= v || p.wasOnSlope || fast || (plat && 0 < p.platV)) && !(bySlope && onBottom)) { setY(float(bot - double(ph * .5f))); touch(isHead, plain); return done(isHead); }
                            if (!up) { if (isHead && away) { setY(float(bot - double(ph * .5f))); bump(); if (!breaks && !oneWay) { head(bot); headAt(id); } vel(v); vel(std::min(p.vy, double(platV) - 1)); hitHead(); if (crack) { broke = true; mark(id); return true; } } }
                            else if (!isHead && towards) { setY(float(bot - double(ph * .5f))); land(); foot(bot); footAt(id); remember(); platV = pv; vel(v); vel(std::min(p.vy, double(platV))); }
                            open = false;
                        }
                    }
                }
            }
        }
        if (plat) { if (!oneWay) wall(n, r, me, id, d, depth); return false; } // nothing to crash into
        if (!open || oneWay || !inner()) return false;
        if (isHead && within(p.flipAt, 24)) { setY(up ? float(double(ph * .5f) + top) : float(bot - double(ph * .5f))); land(); p.standing = false; return true; }
        if (p.mode == Mode::Spider && r.r() < core().r() && within(p.spiderAt, 9)) return true;
        if (breaks) return shatter();
        kill(n.o->id); return true;
    }

    void wall(Near const& n, Rect const& r, Rect const& me, uint32_t id, float d, double depth) { // platformer: pushed out sideways
        float ph = me.h, y = float(p.y), x = float(p.x); bool held = p.onSlope || p.wasOnSlope || now - p.slopeEnd < 48, isL = p.leftId == n.o->id, isR = p.rightId == n.o->id; float gone = d > 0 ? n.cx - n.px : 0;
        double a = held ? double(y + float(dir()) * ph * .5f) : double(y + ph * .5f) - depth, b = held ? double(y) : depth + double(y - ph * .5f), top = r.t(), bot = r.y;
        if (!(isL || isR || r.meets({me.x, 2.5f + me.y, me.w, me.h - 5})) || !((bot < a && a < top) || (bot < b && b < top))) return;
        wallNow = d > 0 ? gone / d : 0;
        bool left = isL || (r.x + r.w * .5f < x && !isR), into = left ? p.xv < 0 && (!goL() || 0 <= gone) : 0 < p.xv && (!goR() || gone <= 0);
        if (left) { if (leftX == 0 || leftX < double(r.r())) leftX = r.r(); if (id) { lefts.add(id); p.leftId = id; p.rightId = 0; } move(r.r() + me.w * .5f, y); }
        else { if (rightX == 0 || double(r.x) < rightX) rightX = r.x; if (id) { rights.add(id); p.rightId = id; p.leftId = 0; } move(r.x + me.w * -.5f, y); }
        if (into) p.xv = 0;
        if (p.dash) { auto o = w.find(p.dashId); auto e = o ? extra(*o) : nullptr; if (!e || !(e->flags & Extra::kThrough)) { stopDash(); p.hold = false; } }
        if (left ? p.forcedL : p.forcedR) p.slopeJumps = 0;
    }

    // --- slopes: preSlopeCollision, collidedWithSlopeInternal ------------------------------------------------
    bool besideSlope(Near const& n) {
        if (n.o->id == p.slopeSeen) return false;
        Rect me = box(), r = n.r; float x = float(p.x), y = float(p.y), in = 0, pad = plat && (p.onSlope || p.wasOnSlope) ? 5 : 0, ahead = n.cx - n.px, mine = float(pacing() * double(dt)); bool wallLeft = n.sub == 1 || n.sub == 2, top = n.sub >= 2, hit = false;
        auto side = [&](Rect q) { hit = true; if (me.meets(q)) solid(n, &q, dt); };
        auto strip = [&](float at) { float q = pad + in; side({at, q + r.y, 1, r.h - (q + q)}); };
        if (wallLeft) { if ((!p.left || plat || ahead < mine) && x < r.x) { in = p.left && !plat; strip(r.x); } }
        else if ((p.left || plat || mine < ahead) && r.r() < x) { in = !p.left && !plat; strip(r.w + r.x - 1); }
        Rect flat{r.x + in, top ? r.t() - 1 : r.y, r.w - (in + in), 1};
        if (top ? flat.t() <= y : y <= flat.t()) side(flat);
        else if (!hit) {
            p.sawSlope = true;
            if (!p.onSlope) {
                slopes.add(n.o->id); Obj const* c = w.find(p.nextSlope); Near q; bool set = true;
                if (c && put(*c, q)) { bool a = q.sub % 2 || q.sub >= 2, b = n.sub % 2 || n.sub >= 2; set = a ? b && n.cx < q.cx : n.cx > q.cx; }
                if (set) p.nextSlope = n.o->id;
            }
        }
        return hit || !r.meets(me);
    }
    void slope(Near const& n, bool forced = false) {
        if (!forced && besideSlope(n)) return;
        if (p.dead) return;
        bool up = p.flip, fly = vehicle(p.mode), rises = n.sub % 2 == 0, top = n.sub >= 2, back = false, over = false, mirror = plat ? p.xv < 0 : p.left; Rect me = box(), r = n.r; float ph = size, x = float(p.x), y = float(p.y); int g = dir();
        bool down = !rises != mirror; float across = n.py - n.cy; double vx = pacing();
        if (vx * double(dt) < double(n.cx - n.px)) { back = up ? !down : down; over = true; down = !down; } // the slope outruns the player
        if (up != p.side) down = !down;
        if (p.wasOnSlope && 0 < float(g) * p.slopeV && down && p.slopeTop == top && p.slopeTop == up) return;
        float ratio = r.h / float(double(r.w) / vx); if (p.wasOnSlope && 0 < float(g) * p.slopeV && double(ratio) < double(p.slopeRatio)) return;
        float stick = down ? p.wasOnSlope ? 4.f : 1.f : 0.f; bool sinks = up ? across < 0 : across > 0;
        if (forced || sinks) stick += std::min(std::abs(across), (plat ? 10.f : 5.f) * dt);
        float reach = ph * .5f / std::cos(p.slopeRot), edge = up ? reach + y + stick : y - reach - stick;
        if (!p.wasOnSlope) { if (!me.meets({r.x, r.y + 1, r.w, r.h - 2})) return; } else if (up ? edge < r.y : r.t() < edge) return;
        float ang = std::atan(r.h / r.w), off = ph / std::cos(ang) * .5f, lo = r.y, hi = r.t(), slack = 0;
        bool cross = p.wasOnSlope && p.slopeSeen != n.o->id && p.slopeTop != top; if (cross && !plat) slack = (p.mini ? .6f : 1.f) * 20;
        float line = float(slopeAt(n, x)), to; bool far, near_;
        if (!top) { hi = ph * .5f + hi - slack; to = line + off - slack; far = hi <= to; if (far) to = hi; near_ = to <= lo; if (near_) to = lo; }
        else { lo = lo - ph * .5f + slack; to = line - off + slack; far = to <= lo; if (far) to = lo; near_ = hi <= to; if (near_) to = hi; }
        bool under = false, lift = false, press = false, quiet = false, on, check = false;
        if (up == top) { // the player's floor
            bool pull; if (cross || !down || p.onSlope || (p.mode == Mode::Ship ? p.hold : p.rising && !fly)) pull = !down && (forced || sinks); else pull = true;
            bool calm = p.mode != Mode::Ufo || (up ? !(p.vy < 0) : !(0 < p.vy));
            on = up ? y > to || (pull && y > to - stick && calm) : y < to || (pull && y < to + stick && calm);
            lift = p.hold && fly && (!down || plat); quiet = lift && !(plat && cross);
            check = on;
        } else { // its underside
            under = true; if (down) stick = 0; else if (fly && p.hold) stick = p.wasOnSlope ? 2.f : 1.f;
            bool gate = !(cross || (fly && down && !plat) || p.onSlope);
            on = up ? y < to || (gate && y < to + stick) : y > to || (gate && y > to - stick);
            quiet = !p.hold && !plat && flyBall() && down && p.wasOnSlope; press = !p.hold && fly && down;
            if (on) {
                if (!flyBall() && !plat && p.blockH < 1) {
                    if (within(p.modeAt, 23) || within(p.flipAt, 23)) { move(x, to); vel(up ? std::max(p.vy, 2.0) : std::min(p.vy, -2.0)); p.ground = p.standing = false; return; }
                    if (up ? to <= y + 2 : y - 2 <= to) { p.ground = p.standing = false; return; }
                    kill(n.o->id); return;
                }
                check = true;
            }
        }
        if (check && !(!(n.o->flags & kSharp) && ((!cross && (p.mode != Mode::Wave || p.blockD > 0)) || plat || p.blockH > 0))) { kill(n.o->id); return; }
        float level = frame ? to - (n.cy - (ay + ax - n.cx)) : to; bool moving = !plat || std::abs(p.xv) >= 0.10000000149011612;
        if (p.wasOnSlope && moving) { if (p.slopeY == to || (frame && p.slopeSide == level)) on = false; else if (across != 0 && ((far && p.slopeFar) || (near_ && p.slopeNear)) && !p.dash) on = false; }
        if (plat && on && !r.meets({me.x - 2, me.y - 10, me.w + 4, me.h + 20})) on = false;
        if ((down && p.mode == Mode::Wave && p.hold && top == up) || !on) return;
        p.slopeId = p.nextSlope = n.o->id; slopes.add(n.o->id); p.slopeOff = off - ph * .5f; p.slopeTop = top; p.slopeY = to; p.slopeSide = level; p.slopeAng = ang; p.slopeSeen = n.o->id; p.slopeDown = down; p.slopeFar = far; p.slopeNear = near_;
        float was = p.slopeRot; int t = g; if (!down) t = -t; if (over) t = -t; if (mirror) t = -t; if (p.side) t = -t; p.slopeRot = float(t) * ang * 57.29578f * 0.017453292f;
        move(x, to); p.onSlope = true; if (!p.wasOnSlope) { p.slopeAt = now; p.vyBefore = p.vy; }
        p.slopeUnder = under;
        if (!quiet) {
            if (!under) { float v = float(p.vy); land(); if (up ? v < -5 : 5 < v) vel(double(v)); if (plat && ang * 57.29578f > 40 && v < -5 && 0 < p.xv) p.xv *= 0.5; contact(true, n.o->id); p.rideSlope = n.o->id; p.rideAng = ang; p.uphill = rises != p.side; if (p.uphill && ang >= 1) p.slopeJumps = 3; if (up ? n.cx > n.px : n.cy > n.py) platV = float(double(((up ? n.cx : n.cy) - (up ? n.px : n.py)) / dt)); }
            else { vel(up ? std::max(p.vy, 0.0) : std::min(p.vy, 0.0)); p.ground = p.standing = false; contact(false, n.o->id); }
        }
        if (press) { if (up ? p.vy < 2 : -2 < p.vy) vel(up ? 2.0 : -2.0); }
        if (lift) { if (up ? !(p.vy <= -2) : !(2 <= p.vy)) vel(up ? -2.0 : 2.0); }
        p.slopeRatio = ratio; float q = 0.800000011920929f / ang, v = std::min(1.100000023841858f, q) * (ratio * 1.399999976158142f); if (down && !back) v = -v;
        p.slopeV = float(g) * v;
        if (flyBall()) p.slopeV *= .75f;
        if (plat && under && p.mode == Mode::Ufo) p.hold = false;
        if (p.mode != Mode::Ball) leanSlope(); else if (was != p.slopeRot) { float f = 1 / std::cos(p.slopeRot); if (2 < f) f = (f - 1) * .7f + 1; still(); rollBall(f); }
    }
    bool flyBall() const { return vehicle(p.mode) || p.mode == Mode::Ball; }

    // --- one collision pass: GJBaseGameLayer::checkCollisions ---------------------------------------------------
    void launch(float v) { p.rising = p.uncapped = true; p.standing = p.ground = false; vel(double(v)); if (!p.dash && p.mode == Mode::Cube) { p.spinBall = p.spinSlope = false; p.spin = float(-180 * dir() * roundWay()) / (p.mini ? 0.6666667f : 0.8666667f); p.spinning = true; } }
    bool limits() { // the level's floor and the band; true: the step ends here
        float full = p.mode == Mode::Wave ? 20.f : p.mode == Mode::Spider ? 27.f : 30.f, small = p.mini ? (1 - .6f) * full * .5f : 0.f, half = full * .5f, low = half + float(w.ground) - small; bool up = p.flip, out = false, banded = this->banded(), was = p.teleported, wasOut = p.out;
        p.teleported = p.out = false; float y = float(p.y);
        if (p.x < w.west) { if (plat) { p.xv = 0; move(float(w.west), y); } else if (p.left) out = true; }
        if (low <= y || banded) { if (small + float(w.top) < y) out = true; }
        else if (!up) { if (!p.rising) { move(float(p.x), low); land(); contact(true, 0); } }
        else if (within(p.flipAt, 24)) { move(float(p.x), low); land(); contact(false, 0); p.standing = false; return true; }
        else out = true;
        if (banded && !was) {
            float ceil = p.ceilY - half + small, floor = half + p.floorY - small; y = float(p.y); bool runner = runs(p.mode) && p.blockH < 1, saved = within(p.flipAt, 47) || within(p.modeAt, 47);
            auto stop = [&](float to, bool lower) {
                bool isHead = runner && up == lower; if (isHead && !saved) { out = true; return; }
                move(float(p.x), to); if (isHead) { p.vy = 0; p.standing = p.ground = false; }
                else if (lower ? (p.mode != Mode::Ship && p.mode != Mode::Swing) || p.vy < 0 : 0 < p.vy) land();
                contact(lower != up, 0); p.wasOnSlope = false;
            };
            if (y > ceil) { if (!p.wasOnSlope || y <= half + p.ceilY) stop(ceil, false); else out = true; }
            else if (y < floor) { if (!p.wasOnSlope || floor - full * .5f <= y) stop(floor, true); else out = true; }
        }
        if (wasOut && out) { kill(0); return true; }
        p.out = out; return false;
    }
    bool touches(Near const& n, Rect const& me) const {
        Obj const& o = *n.o;
        if (n.radius > 0) {
            if (w.fixRadius) { float dx = float(p.x) - n.cx, dy = float(p.y) - n.cy; return std::sqrt(dx * dx + dy * dy) <= me.w * .5f + n.radius; }
            // the original test only looks at the centre of the circle and the corners of the player
            if (n.cx >= me.x && n.cx <= me.r() && n.cy >= me.y && n.cy <= me.t()) return true;
            for (float x : {me.r(), me.x}) for (float y : {me.t(), me.y}) { float dx = x - n.cx, dy = y - n.cy; if (std::sqrt(dx * dx + dy * dy) < n.radius) return true; }
            return false;
        }
        if (!me.meets(n.r)) return false;
        return n.angle == 0 || Quad(n.cx, n.cy, n.hw * 2, n.hh * 2, n.angle).meets(Quad(float(p.x), float(p.y), size, size, -p.rot * 0.017453292f));
    }
    void trigger(Near const& n) {
        Obj const& o = *n.o;
        if (o.kind == Kind::SlideBlock) { switch (o.sub) { case 0: p.blockD = 2; break; case 1: p.blockH = 2; break; case 2: p.blockJ = 2; break; case 3: p.blockF = 2; break; default: if (p.dash) { stopDash(); p.hold = false; } } return; }
        if (o.kind == Kind::Force) { shove(n); return; }
        if (o.kind == Kind::Orb) {
            int k = 0; while (k < p.touchN && p.touch[k] != o.id) k++;
            if (k == p.touchN && k < int(p.touch.size()) && !seen(o.id)) p.touch[p.touchN++] = o.id;
            if (k < int(p.touch.size())) p.touchNow |= uint8_t(1 << k);
            if (!vehicle(p.mode) && !(o.flags & kClaims)) ring(o);
            return;
        }
        if (o.kind == Kind::Pad && Boost(o.sub) == Boost::Blue && p.flip == !down(o)) return; // would not turn anything
        if (seen(o.id)) return;
        mark(o.id);
        switch (o.kind) {
            case Kind::Pad: pad(o); break;
            case Kind::ModePortal: { Mode m = Mode(o.sub); if (w.platformer && (m == Mode::Wave || m == Mode::Swing)) break; /* these do nothing in a platformer */ toMode(m); if (s.dual) band(s.dualY, m); else if (!runs(m)) band(n.cy, m); if (o.flags & kFree) unband(); break; }
            case Kind::Gravity: flipBoth(o.sub == 2 ? !p.flip : o.sub == 1); break;
            case Kind::Size: p.mini = o.sub; if (p.mode == Mode::Ball && p.spinning && !p.dash) { still(); rollBall(); } break;
            case Kind::Speed: p.nextSpeed = int8_t(o.sub); break;
            case Kind::Teleport: teleport(n); break;
            case Kind::Dual: dual(o.sub, n.cy); if (o.flags & kFree) unband(); break;
            case Kind::GravityTrigger: case Kind::Reverse: case Kind::Rotate: case Kind::TimeWarp: case Kind::TeleportTrigger: case Kind::Spawn: fire(o); break;
            default: break;
        }
    }
    bool sinks(Near const& n) const { float a = p.side ? n.cx - n.px : n.cy - n.py; return p.flip ? 0 < a : a < 0; } // moves away from under the player
    Rect below(Rect e, float d) const { (p.side ? e.w : e.h) += d; if (p.flip) (p.side ? e.x : e.y) -= d; return e; }
    void collide(std::vector<Near>& near, std::vector<Near>& hard) {
        headY = footY = leftX = rightX = 0; platV = wallNow = deltaNow = 0; lefts.n = rights.n = 0; broke = false; p.wasStanding = p.standing;
        if (p.standing && !p.forcedL && !p.forcedR && p.slopeJumps > 0) { p.slopeJumps = 0; p.slideAt = now; }
        heads.n = feet.n = slopes.n = 0; p.wasOnSlope = p.onSlope; p.onSlope = false; topWas = p.topId; botWas = p.botId; p.topId = p.botId = 0;
        if (!p.sawSlope) p.nextSlope = 0;
        p.sawSlope = false; if (p.nextSlope) slopes.add(p.nextSlope); if (p.slopeId) slopes.add(p.slopeId);
        if (limits() || p.dead) return;
        near.clear(); hard.clear(); int cell = p.x > 0 ? int(float(p.x) * 0.01f) : 0; float h = std::max(size, 30.f) * .5f, x = float(p.x), y0 = float(p.y); Near n;
        auto gather = [&](bool all) { w.query(float(p.x) - h - 8, float(p.x) + h + 8, float(p.y) - h - 40, float(p.y) + h + 40, [&](Obj const& o) {
            bool first = o.kind != Kind::Solid && o.kind != Kind::Hazard; if ((first && !all) || sim::byLine(o) || o.flags & kWait) return;
            if (!place(w, o, at, n) || (!(o.flags & kExtended) && std::abs(n.cell - cell) > 1)) return;
            (first ? near : hard).push_back(n);
        }); };
        gather(true);
        auto order = [](Near const& a, Near const& b) { bool x = a.o->flags & kExtended, y = b.o->flags & kExtended; return x != y ? y : a.cell != b.cell ? a.cell < b.cell : a.o->id < b.o->id; };
        if (near.size() > 1) std::sort(near.begin(), near.end(), order);
        // portals, pads, orbs and slopes act in the order they were placed; the hitbox is only looked up again for slopes, teleports and new columns
        Rect me = box(); int col = -1; bool stale = false;
        uint32_t keep[8]; int kept = 0;
        float gotX = x, gotY = y0;
        for (size_t i = 0; i < near.size(); i++) {
            if (std::abs(float(p.y) - gotY) > 20 || std::abs(float(p.x) - gotX) > 4) { // put somewhere else in the middle of the step: what stands there and comes later in the order still counts
                Near last = near[i - 1]; gotX = float(p.x); gotY = float(p.y); near.clear(); gather(true); std::erase_if(near, [&](Near const& a) { return !order(last, a); }); std::sort(near.begin(), near.end(), order); i = 0; if (near.empty()) break;
            }
            auto& q = near[i];
            if (stale && q.cell != col) { me = box(); stale = false; }
            if (q.o->kind == Kind::Slope) { if (!me.meets({q.cx - q.r.w, q.cy - q.r.h, q.r.w * 2, q.r.h * 2})) continue; }
            else if (!touches(q, me)) continue;
            if (!stale) { col = q.cell; stale = true; }
            if (q.o->flags & kMulti && kept < 8) keep[kept++] = q.o->id;
            if (q.o->kind == Kind::Slope) { hitSlope(q); me = box(); } else { trigger(q); if (q.o->kind == Kind::Teleport || q.o->kind == Kind::TeleportTrigger || q.o->kind == Kind::Spawn || (q.o->kind == Kind::Orb && Boost(q.o->sub) == Boost::Teleport)) me = box(); }
            if (p.dead) return;
        }
        for (auto& u : p.used) if (u) if (auto o = w.find(u); o && o->flags & kMulti) { bool in = false; for (int k = 0; k < kept; k++) in |= keep[k] == u; if (!in) u = 0; } // may fire again once left
        if (std::abs(float(p.y) - y0) > 20 || std::abs(float(p.x) - x) > 4) { hard.clear(); gather(false); }
        if (hard.size() > 1) std::sort(hard.begin(), hard.end(), order);
        bool ride = p.onId && p.riding; uint32_t held = 0;
        for (size_t k = hard.size(); k--;) {
            auto& q = hard[k]; if (q.o->kind != Kind::Solid || (q.o->flags & kBreaks && seen(q.o->id))) continue;
            if (ride && q.o->track >= 0 && sinks(q)) { if (box().meets(below(q.r, dt * 5))) { held = q.o->id; ride = false; } }
            if (box().meets(q.r)) hitSolid(q, dt);
            if (p.dead) return;
        }
        me = box();
        for (auto& q : hard) if (q.o->kind == Kind::Hazard && touches(q, me)) { kill(q.o->id); return; }
        settle(held);
    }
    bool wriggle(bool sideways) { // platformer: tries up to 12 units either way before a squeeze kills
        Rect me = box(), q = sideways ? Rect{me.x + 1, me.y - 1, me.w - 2, me.h + 2} : Rect{me.x - 1, me.y + 1, me.w + 2, me.h - 2}; float x = float(p.x), y = float(p.y);
        for (int i = 1; i < 9; i++) {
            float off = float(i / 2) * (i % 2 ? 3.f : -3.f); Rect e = q; (sideways ? e.x : e.y) += off; bool one = false, two = false;
            w.query(e.x, e.r(), e.y, e.t(), [&](Obj const& o) {
                Near n; if ((o.kind != Kind::Solid && o.kind != Kind::Slope) || !place(w, o, at, n) || !e.meets(n.r)) return;
                if (sideways) { one |= y <= n.cy; two |= n.cy <= y; } else if (x <= n.cx) { one = true; two |= n.cy <= x; } else two = true; // (compares y with x, as the game does)
            });
            if (!one || !two) { sideways ? move(x + off, y) : move(x, y + off); return true; }
        }
        return false;
    }
    bool carry() { // a platform takes the player along; a slope over 40 degrees starts to pull
        if (p.rideSlope) p.preId = p.rideSlope;
        bool with = false; Near n;
        if ((p.onId || p.preId) && (p.standing || p.preId)) if (auto o = w.find(p.preId ? p.preId : p.onId); o && !(o->flags & kSlipX) && place(w, *o, at, n)) {
            deltaNow = p.side ? n.cy - n.py : n.cx - n.px; if (deltaNow != 0) p.side ? move(float(p.x), float(p.y) + deltaNow) : move(float(p.x) + deltaNow, float(p.y));
            p.rideTime += dt / 60; with = true;
        }
        auto g = p.rideSlope && (p.onSlope || p.wasOnSlope) && !p.slopeUnder && std::abs(p.rideAng * 57.29578f) > 40 ? w.find(p.rideSlope) : nullptr;
        if (g && !(g->flags & kGrip)) { p.forcedL = p.uphill != p.flip; p.forcedR = !p.forcedL; p.slideOn = true; } else p.forcedL = p.forcedR = false;
        if (!p.standing) p.preId = 0;
        return with;
    }
    void letGo(bool carried) { // platformer: speed kept from what was carrying or pushing
        if (p.delta != 0 && !p.standing && !carried && p.noBoostX < 1 && 0.05 < double(p.rideTime) && .5f < std::abs(p.delta - deltaNow)) {
            float add = float(double(p.delta) * 0.8999999761581421 / double(dt)); p.xv += double(add); if (2 <= std::abs(add)) { p.coasting = true; p.momentum = float(p.xv); } p.deltaAt = -9999;
        }
        if (float v = p.wallV; v != 0 && .5f < std::abs(v - wallNow)) {
            bool l = 5 < v && p.leftId && wallNow < v, q = v < -5 && p.rightId && v < wallNow;
            if (l || q) { double k = std::clamp(double(v), -50.0, 50.0); if (l ? p.xv <= k : k <= p.xv) { p.xv = k; p.affected = p.uncapped = true; } p.leftId = p.rightId = 0; }
        }
        if (!lefts.n) p.leftId = 0; if (!rights.n) p.rightId = 0;
        if (deltaNow != 0) { p.delta = deltaNow; p.deltaAt = now; } else if (now - p.deltaAt >= 8) p.delta = 0;
        p.wallV = wallNow; if (!carried) p.rideTime = 0; if (p.standing) p.coasting = false;
    }
    void settle(uint32_t held) { // postCollision
        bool up = p.flip, carried = false;
        if (plat) {
            if (auto o = w.find(p.onId)) p.ice = o->flags & kIce;
            if (p.onSlope && !p.slopeUnder) if (auto o = w.find(p.slopeId)) p.ice = o->flags & kIce;
        }
        if (p.wasOnSlope && !p.onSlope) { // left a slope: it throws the player if that beats the present speed
            float v = p.slopeV; double vy = p.vy; bool top = p.slopeTop, was = p.slopeDown; p.slopeEnd = now;
            bool go = up ? (v < 0 && double(v) < vy && top) || (0 < v && vy < double(v) && !top) : (v < 0 && double(v) < vy && top) || (0 < v && vy < double(v) && !top);
            if ((!p.rising || flyBall()) && go) {
                float a = float(double(v) * std::min(1.0, std::max(0.4000000059604645, (now - p.slopeAt) / 24.0)));
                if (plat) { double q = std::abs(p.xv * double(std::tan(p.rideAng))) * 1.100000023841858; a = float(0 <= a ? q : -q); }
                double b = double(a); bool less = !up ? (!top || !was ? b > vy : vy > b) : (top || !was ? vy > b : b > vy);
                if (less && (!plat || ((p.holdL || p.holdR) && double(std::cos(p.rideAng) * 5 + -1) <= std::abs(p.xv)))) launch(a);
            } else if ((up ? 0 < v : v < 0) && !p.rising && !p.hold && !p.buffered && top == up) { p.standing = p.ground = false; vel(double(dir()) * -double(p.slopeRatio)); roll(); }
            if (0 < p.slideForce && ((goL() && p.lastL) || (goR() && !p.lastL))) { p.sliding = false; p.slideForce = 0; p.slick = true; }
            p.slopeRatio = p.slopeV = p.slopeRot = 0; p.slopeId = 0;
        }
        if ((w.squeeze || plat) && headY != 0 && footY != 0) { // squeezed
            float gap = float(std::abs(headY - footY)), much = plat ? .8f : .7f; double y = double(float(p.y)), q = double(prevY); bool fine = gap == 0 || (up ? y < headY && q < headY : headY < y && headY < q);
            Near n; Obj const* o = plat && gap <= size && size * much <= gap ? w.find(p.slopeId) : nullptr;
            if (o && place(w, *o, at, n) && box().meets(n.r)) { p.xv = 0; move(prevX + dt * ((n.sub % 2 == 0) == (n.sub >= 2) ? 1.f : -1.f), float(p.y)); } // wedged under a slope: slides back out
            else if (!fine && size * much > gap && !(plat && wriggle(true))) { kill(p.botId ? p.botId : p.topId); return; }
        }
        for (int k = 0; k < heads.n; k++) if (feet.has(heads.v[k])) { kill(heads.v[k]); return; }
        if (plat) {
            if (leftX != 0 && rightX != 0) {
                float gap = float(rightX - leftX); double x = double(float(p.x)), q = double(prevX);
                if (gap != 0 && (0 <= p.xv ? x <= rightX || q <= rightX : leftX <= x || leftX <= q) && std::abs(gap) < size + (p.mini ? .6f : 1.f) * -5 && !wriggle(false)) { kill(p.leftId ? p.leftId : p.rightId); return; }
            }
            for (int k = 0; k < lefts.n; k++) if (rights.has(lefts.v[k])) { kill(lefts.v[k]); return; }
            carried = carry();
        }
        Near n; Obj const* g = w.tracks.empty() ? nullptr : w.find(p.onId); bool gone = g && !place(w, *g, at, n), sink = g && !gone && !p.rideSlope && !(g->flags & kSlipY) && !n.still() && sinks(n);
        if (feet.n == 0 || sink) {
            p.riding = false; p.onId = 0;
            if (sink) { // stay on a platform that moves away below
                float lim = (g->flags & kTacky ? 20.f : plat ? 10.f : 5.f) * dt; Rect me = box(); bool close = (p.side ? up ? n.r.x - me.r() : me.x - n.r.r() : up ? n.r.y - me.t() : me.y - n.r.t()) < lim, in = me.meets(below(n.r, lim)); Near q = n;
                if (!in && held) { in = true; if (auto o = w.find(held)) place(w, *o, at, q); }
                if (close && in) { p.riding = true; hitSolid(q, 0, true); }
            }
        }
        Obj const* rs = w.tracks.empty() ? nullptr : w.find(p.rideSlope); bool slides = rs && !(rs->flags & kSlipY) && place(w, *rs, at, n) && !n.still() && (up ? n.py < n.cy : n.cy < n.py);
        if (feet.n == 0 || slides) { p.riding = false; p.rideSlope = 0; if (slides) { p.riding = true; bool a = p.wasOnSlope; p.wasOnSlope = true; hitSlope(n, true); p.wasOnSlope = a; } }
        if (double v = p.platV; v != 0 && p.noBoostY < 1 && .5f < float(std::abs(v - double(platV)))) { // a platform that slows down lets go
            if (up ? v < -5 && v < platV : 5 < v && platV < v) { v = std::clamp(v, -20.0, 20.0); if (up ? v <= p.vy : p.vy <= v) launch(float(v)); p.rideSlope = p.onId = 0; }
        }
        if (plat) letGo(carried);
        p.platV = platV; if (!p.onSlope && !p.wasOnSlope) p.slopeSeen = 0;
    }
};

static void steer(Player& p, bool down, bool left) { // the platformer's two other buttons
    (left ? p.holdL : p.holdR) = down;
    if (down) { p.leftFirst = left; if (p.sliding && p.lastL != left) { p.sliding = false; p.slideForce = 0; } if (left ? 0 < p.xv : p.xv < 0) p.slick = false; }
    else if (left ? p.xv < 0 : 0 < p.xv) p.slick = false;
}
static void pressOne(State& s, int i, World const& w, bool down, int button) {
    if (button != kJump) { if (w.platformer) steer(s.p[i], down, button == kGoLeft); return; }
    Run r(s, i, w, s.tick); Player& p = r.p; p.finger = down; if (p.boxed > 0) r.size = p.boxed;
    if (!down) { p.hold = p.buffered = false; p.letGo = true; r.stopDash(); return; }
    p.hold = p.buffered = p.holdWas = p.bufferedWas = true; p.ringNow = p.ringSince = false; p.multiId = 0;
    uint32_t t[4]; int n = 0; for (int k = 0; k < p.touchN; k++) if (p.touch[k]) t[n++] = p.touch[k];
    for (int k = 0; k < n; k++) if (auto o = w.find(t[k]); o && o->flags & kClaims) { r.ring(*o); p.hold = false; return; }
    if (n) { for (int k = 0; k < n; k++) if (auto o = w.find(t[k])) r.ring(*o); }
    else if (!vehicle(p.mode) && p.ground) r.jump(0);
}
void press(State& s, World const& w, bool down, bool p2, bool twoPlayer, int button) {
    if (twoPlayer && s.dual) { pressOne(s, p2, w, down, button); return; }
    if (p2 && s.dual) return; // single-player dual: one button drives both
    pressOne(s, 0, w, down, button);
    if (s.dual) pressOne(s, 1, w, down, button);
}
void step(State& s, World const& w, double part) {
    static thread_local std::vector<Near> near, hard;
    if (!s.p[0].dead) {
        for (size_t k = 0; k < s.pend.size(); k++) if (auto& q = s.pend[k]; q.id && (q.left -= float(part) * s.warp) <= 1e-3f) { uint32_t id = q.id; q = {}; Run(s, 0, w, s.tick).spawn(id, 0); }
        if (!w.timed.empty() && s.fired != s.tick) for (auto i = std::lower_bound(w.timed.begin(), w.timed.end(), s.tick, [](Timed const& t, int v) { return t.tick < v; }); i != w.timed.end() && i->tick == s.tick; ++i) if (auto o = w.find(i->id)) Run(s, 0, w, s.tick).fire(*o);
    }
    s.fired = s.tick;
    bool dual = s.dual;
    for (int i = 0; i < (dual ? 2 : 1); i++) {
        if (i && !s.dual) break; // the first player just left the dual
        Player& p = s.p[i]; if (p.dead) continue;
        uint8_t n = 0; for (int k = 0; k < p.touchN; k++) if (p.touch[k] && p.touchNow >> k & 1) p.touch[n++] = p.touch[k]; // an orb stays clickable for one step after it was touched
        for (int k = n; k < 4; k++) p.touch[k] = 0;
        p.touchN = n; p.touchNow = 0; p.turns = w.turned;
        Run r(s, i, w, s.tick + 1); r.dt = float(0.25 * part) * s.warp;
        r.advance(); r.collide(near, hard);
        if (!i && !w.lines.empty() && !p.dead) r.passLines();
        if (!s.p[0].dead) r.rotate();
        p.boxed = r.size != r.span() && p.ground ? r.size : 0; // turning, as in the air, renews it too
    }
    if (s.dual && dual && !w.twoPlayer && s.p[0].mode == Mode::Ball && s.p[1].mode == Mode::Ball && s.p[0].flip == s.p[1].flip) { // two balls push each other apart
        auto z = [](Player& p) { return p.mini ? .6f : 1.f; };
        if (std::abs(float(s.p[0].y) - float(s.p[1].y)) < z(s.p[0]) * 15 + z(s.p[1]) * 15 + 5) for (int i = 0; i < 2; i++) if (s.p[i].standing) { Run r(s, 1 - i, w, s.tick + 1); r.flipTo(!r.p.flip); r.vel(r.p.flip ? 2 : -2); break; }
    }
    int8_t next = s.p[0].nextSpeed >= 0 ? s.p[0].nextSpeed : s.dual ? s.p[1].nextSpeed : int8_t(-1);
    if (next >= 0) for (auto& p : s.p) { p.speed = next; p.nextSpeed = -1; }
    if (s.nextWarp > 0) { s.warp = s.nextWarp; s.nextWarp = -1; }
    if (part == 1.0) s.tick++;
}
static bool sameP(Player const& a, Player const& b, int now) {
    auto near = [](double x, double y, double e) { return std::abs(x - y) < e; };
    auto age = [&](int x, int y) { return x == y || (now - x > 60 && now - y > 60); };
    return near(a.x, b.x, 1e-6) && near(a.y, b.y, 1e-3) && near(a.vy, b.vy, 2e-4) && a.mode == b.mode && a.speed == b.speed
        && a.flip == b.flip && a.mini == b.mini && a.ground == b.ground && a.finger == b.finger && a.hold == b.hold && a.buffered == b.buffered && a.dash == b.dash
        && a.standing == b.standing && a.rising == b.rising && a.uncapped == b.uncapped && a.onSlope == b.onSlope && a.out == b.out && a.touchN == b.touchN && a.riding == b.riding
        && (a.mode != Mode::Robot || (near(a.robot, b.robot, 1e-6) && a.letGo == b.letGo)) && near(a.platV, b.platV, 1e-3) && near(a.slopeV, b.slopeV, 1e-4) && a.slopeId == b.slopeId && a.nextSlope == b.nextSlope && (!a.dash || (near(a.dashX, b.dashX, 1e-6) && near(a.dashY, b.dashY, 1e-6)))
        && age(a.flipAt, b.flipAt) && age(a.modeAt, b.modeAt) && age(a.spiderAt, b.spiderAt) && (!a.onSlope || a.slopeAt == b.slopeAt || (now - a.slopeAt > 24 && now - b.slopeAt > 24))
        && (!a.turns || !b.turns || (near(std::remainder(a.rot - b.rot, 360.f), 0, 1e-2) && near(a.spin, b.spin, 1e-2)))
        && a.left == b.left && a.side == b.side && a.gravMod == b.gravMod && near(a.pend + a.pendStep, b.pend + b.pendStep, 1e-3) && a.forceT == b.forceT && near(a.fx, b.fx, 1e-3) && near(a.fy, b.fy, 1e-3)
        && near(a.xv, b.xv, 1e-5) && a.holdL == b.holdL && a.holdR == b.holdR && a.leftFirst == b.leftFirst && a.ice == b.ice && a.sliding == b.sliding && a.slick == b.slick && a.slideOn == b.slideOn && a.lastL == b.lastL
        && a.forcedL == b.forcedL && a.forcedR == b.forcedR && a.affected == b.affected && a.coasting == b.coasting && a.slopeJumps == b.slopeJumps && a.leftId == b.leftId && a.rightId == b.rightId
        && near(a.drag, b.drag, 1e-4) && near(a.slideForce, b.slideForce, 1e-5) && near(a.momentum, b.momentum, 1e-4) && near(a.delta, b.delta, 1e-4) && near(a.wallV, b.wallV, 1e-3)
        && (a.slideAt == b.slideAt || (now - a.slideAt > 120 && now - b.slideAt > 120)) && (a.slopeEnd == b.slopeEnd || (now - a.slopeEnd > 48 && now - b.slopeEnd > 48)) && (a.landAt == b.landAt || (now - a.landAt > 12 && now - b.landAt > 12))
        && a.boxed == b.boxed && a.floorY == b.floorY && a.ceilY == b.ceilY && a.dead == b.dead && a.snapId == b.snapId && a.blockD == b.blockD && a.blockH == b.blockH && a.blockJ == b.blockJ && a.blockF == b.blockF;
}
bool same(State const& a, State const& b) {
    for (size_t i = 0; i < a.pend.size(); i++) if (a.pend[i].id != b.pend[i].id || std::abs(a.pend[i].left - b.pend[i].left) > 1e-3f) return false;
    return a.tick == b.tick && a.dual == b.dual && a.warp == b.warp && a.nextWarp == b.nextWarp && a.p[0].far == b.p[0].far && sameP(a.p[0], b.p[0], a.tick) && (!a.dual || sameP(a.p[1], b.p[1], a.tick));
}
}
