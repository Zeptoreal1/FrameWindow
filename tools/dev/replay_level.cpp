// Development tool: plays inputs that are known to beat a level in the real game and reports where the simulation dies.
// Level files are made locally from the player's own data and are not part of the project.
// usage: replay_level <file.lv> [tick offset] [trace from] [trace to]
//        replay_level <file.lv> windows <quick|precise|max> <die at tick, 0: never> <first tick> <last tick>
// The second form measures every input of the run. All of them worked in the real game, so none may come out as impossible.
#include "../../core/analyzer.hpp"
#include <algorithm>
#include <chrono>
#include <memory>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <iostream>
#include <map>
#include <sstream>
using namespace sim;
// Curves of the move trigger, measured by the gdsolver project (MIT, see LICENSES.md).
static double ease(int kind, double p, double u) {
    u = std::clamp(u, 0., 1.); if (p <= 0) p = 2; const double pi = 3.14159265358979;
    auto bounce = [](double x) { if (x < 1 / 2.75) return 7.5625 * x * x; if (x < 2 / 2.75) { x -= 1.5 / 2.75; return 7.5625 * x * x + .75; } if (x < 2.5 / 2.75) { x -= 2.25 / 2.75; return 7.5625 * x * x + .9375; } x -= 2.625 / 2.75; return 7.5625 * x * x + .984375; };
    auto out = [&](double x) { return x <= 0 || x >= 1 ? x : std::pow(2., -10 * x) * std::sin((x - p / 4) * pi * 2 / p) + 1; };
    auto in = [&](double x) { return x <= 0 || x >= 1 ? x : -std::pow(2., 10 * (x - 1)) * std::sin((x - 1 - p / 4) * pi * 2 / p); };
    switch (kind) {
        case 1: return 2 * u < 1 ? .5 * std::pow(2 * u, p) : 1 - .5 * std::pow(2 - 2 * u, p); case 2: return std::pow(u, p); case 3: return std::pow(u, 1 / p);
        case 4: return u < .5 ? in(2 * u) * .5 : out(2 * u - 1) * .5 + .5; case 5: return in(u); case 6: return out(u);
        case 7: return u < .5 ? (1 - bounce(1 - 2 * u)) * .5 : bounce(2 * u - 1) * .5 + .5; case 8: return 1 - bounce(1 - u); case 9: return bounce(u);
        case 13: return -.5 * (std::cos(pi * u) - 1); case 14: return 1 - std::cos(u * pi / 2); case 15: return std::sin(u * pi / 2); default: return u;
    }
}
struct Trig { uint32_t id; int gd; float x, y; bool touch, spawn; std::vector<int> groups; int target; double dx, dy, dur; int curve; double rate; bool lock, on; double extra; int centre; int fired = -1; double vx = 0; int stop = 1 << 30; };
struct Centre { float x, y; std::vector<int> groups; };
static std::vector<int> split(std::string const& g) { std::vector<int> v; std::istringstream i(g); std::string t; if (g != "-") while (std::getline(i, t, '.')) v.push_back(atoi(t.c_str())); return v; }
// Where every object of a triggered group is, tick by tick, given what has gone off so far.
static void place(World& w, std::map<uint32_t, std::vector<int>> const& grp, std::vector<Trig> const& trigs, std::map<int, Centre> const& centres, int length) {
    std::vector<Trig const*> f; std::map<int, bool> hit; for (auto& t : trigs) if (t.fired >= 0) { f.push_back(&t); hit[t.target] = true; } std::sort(f.begin(), f.end(), [](auto a, auto b) { return a->fired < b->fired; });
    w.tracks.clear(); std::map<std::vector<int>, int> made;
    // how far the moves have carried something in these groups by tick k
    auto moved = [&](std::vector<int> const& v, int k) { std::array<double, 2> r{0, 0}; for (auto* q : f) { if (q->gd != 901 || k < q->fired || std::find(v.begin(), v.end(), q->target) == v.end()) continue; double n = std::max(1., q->dur * 240); int at = std::min(k, q->stop); double e = ease(q->curve, q->rate, std::min(1., (at - q->fired) / n)); r[0] += q->dx * e + (q->lock ? q->vx * std::min<double>(at - q->fired, n) : 0); r[1] += q->dy * e; } return r; };
    std::map<int, std::vector<std::array<double, 2>>> pivots; // where a centre is, tick by tick
    int first = 1 << 30, last = 0; for (auto* q : f) if (q->gd == 901 || q->gd == 1346) { first = std::min(first, q->fired); last = std::max(last, q->fired + int(std::ceil(std::max(1., q->dur * 240))) + 1); }
    auto pivot = [&](int g) -> std::vector<std::array<double, 2>> const& { auto& p = pivots[g]; if (p.empty()) { auto& c = centres.at(g); for (int k = first; k <= last; k++) { auto m = moved(c.groups, k); p.push_back({c.x + m[0], c.y + m[1]}); } } return p; };
    for (auto& o : w.objs) {
        auto g = grp.find(o.id); if (g == grp.end()) continue; std::vector<int> v; for (int k : g->second) if (hit.count(k)) v.push_back(k); if (v.empty()) continue;
        std::vector<Trig const*> turn; for (auto* q : f) if (q->gd == 1346 && std::find(v.begin(), v.end(), q->target) != v.end()) turn.push_back(q);
        if (!turn.empty()) { // turned about a centre: every object goes its own way. The rule (one tick of turn about the centre, then the object's own move) was measured by gdsolver.
            Track t; t.start = first; double x = o.x, y = o.y, a = 0, was = 0; auto before = moved(v, first - 1);
            for (int k = first; k <= last; k++) {
                for (auto* q : turn) if (k > q->fired && k <= q->stop) { double n = std::max(1., q->dur * 240), d = -(ease(q->curve, q->rate, std::min(1., (k - q->fired) / n)) - ease(q->curve, q->rate, std::min(1., (k - 1 - q->fired) / n))) * q->extra * 3.14159265358979 / 180; if (d == 0) continue;
                    if (centres.count(q->centre)) { auto& c = pivot(q->centre)[size_t(k - 1 - first)]; double rx = x - c[0], ry = y - c[1]; x = c[0] + rx * std::cos(d) - ry * std::sin(d); y = c[1] + rx * std::sin(d) + ry * std::cos(d); } if (!q->on) a += d; }
                auto now = moved(v, k); x += now[0] - before[0]; y += now[1] - before[1]; before = now; bool off = false;
                for (int one : v) { bool gone = false; for (auto* q : f) if (q->gd == 1049 && q->target == one && q->fired <= k) gone = !q->on; off |= gone; }
                t.off.push_back({float(x - o.x), off ? 1e5f : float(y - o.y)}); if (a != was && o.kind != Kind::Slope) { t.turns.push_back({k, {o.hw, o.hh, float(o.angle + a), o.radius, o.sub}}); was = a; }
            }
            o.track = int(w.tracks.size()); w.tracks.push_back(std::move(t)); continue;
        }
        if (auto m = made.find(v); m != made.end()) { o.track = m->second; continue; }
        Track t; t.start = 0; t.off.resize(size_t(length));
        for (auto* q : f) { if (std::find(v.begin(), v.end(), q->target) == v.end() || q->gd != 901) continue; double n = std::max(1., q->dur * 240);
            for (int k = q->fired; k < length; k++) { int at = std::min(k, q->stop); double u = std::min(1., (at - q->fired) / n), e = ease(q->curve, q->rate, u); t.off[size_t(k)][0] += float(q->dx * e + (q->lock ? q->vx * std::min<double>(at - q->fired, n) : 0)); t.off[size_t(k)][1] += float(q->dy * e); } }
        for (int one : v) { int from = -1; for (auto* q : f) if (q->gd == 1049 && q->target == one) { if (!q->on && from < 0) from = q->fired; else if (q->on && from >= 0) { for (int k = from; k < q->fired; k++) t.off[size_t(k)][1] = 1e5f; from = -1; } } if (from >= 0) for (int k = from; k < length; k++) t.off[size_t(k)][1] = 1e5f; }
        o.track = made[v] = int(w.tracks.size()); w.tracks.push_back(std::move(t));
    }
    w.build();
}
struct In { int tick; bool down; };
int main(int c, char** v) {
    std::ifstream f(v[1]); std::string l; World w; w.ground = 90; State s0; std::vector<In> in; std::map<uint32_t, int> gd; std::map<uint32_t, std::string> grp; float end = 0;
    std::map<std::string, Kind> K{{"Solid", Kind::Solid}, {"Hazard", Kind::Hazard}, {"Slope", Kind::Slope}, {"Orb", Kind::Orb}, {"Pad", Kind::Pad}, {"ModePortal", Kind::ModePortal}, {"Gravity", Kind::Gravity}, {"Size", Kind::Size}, {"Speed", Kind::Speed}, {"Dual", Kind::Dual}, {"Teleport", Kind::Teleport}};
    std::vector<Trig> trigs; std::map<uint32_t, std::vector<int>> groups; std::map<int, Centre> centres;
    while (std::getline(f, l)) {
        std::istringstream i(l); char t; i >> t;
        if (t == 'S') { int m, sp, mini, dual, flip; i >> m >> sp >> mini >> dual >> flip; static const int8_t map[] = {1, 0, 2, 3, 4}; auto& p = s0.p[0]; p.x = 0; p.y = 105; p.floorY = 90; p.mode = Mode(m); p.speed = map[sp]; p.mini = mini; p.flip = flip; p.ground = p.standing = true; }
        if (t == 'O') { Obj o; int sub, id; std::string k, g; i >> o.id >> k >> sub >> o.flags >> o.x >> o.y >> o.hw >> o.hh >> o.angle >> o.radius >> o.arg >> id >> g; o.kind = K.at(k); o.sub = uint8_t(sub);
            if (o.kind == Kind::Teleport) { Extra e; e.y = o.arg; e.flags = Extra::kTarget | Extra::kPair | Extra::kKeepX; o.extra = int(w.extras.size()); w.extras.push_back(e); o.sub = 0; }
            gd[o.id] = id; grp[o.id] = g; if (g != "-") groups[o.id] = split(g); w.objs.push_back(o); }
        if (t == 'T') { Trig q; std::string g; i >> q.id >> q.gd >> q.x >> q.y >> q.touch >> q.spawn >> g >> q.target >> q.dx >> q.dy >> q.dur >> q.curve >> q.rate >> q.lock >> q.on >> q.extra >> q.centre; q.groups = split(g); trigs.push_back(q); }
        if (t == 'C') { Centre q; std::string g; i >> q.x >> q.y >> g; q.groups = split(g); for (int k : q.groups) centres.try_emplace(k, q); }
        if (t == 'E') i >> end; if (t == 'I') { In e; int d; i >> e.tick >> d; e.down = d; in.push_back(e); }
    }
    w.build(); bool measure = c > 2 && std::string(v[2]) == "windows"; std::vector<State> seen; State begin = s0;
    if (measure) { static char zero[] = "0"; v[2] = zero; }
    int only = c > 2 ? atoi(v[2]) : 99, a = c > 3 && !measure ? atoi(v[3]) : 0, b = c > 4 && !measure ? atoi(v[4]) : 0;
    for (int off = -4; off <= 4; off++) {
        if (only != 99 && off != only) continue; State s = s0; size_t k = 0; auto T = trigs; std::map<int, int> gone; std::vector<std::pair<int, size_t>> later; for (auto& o : w.objs) o.track = -1; w.tracks.clear(); w.build(); int length = in.empty() ? 60000 : in.back().tick + 6000;
        while (!s.dead() && s.p[0].x < end + 300 && s.tick < 60000) {
            while (k < in.size() && in[k].tick + off <= s.tick) press(s, w, in[k++].down, false, false); step(s, w); auto& p = s.p[0]; bool any = false;
            auto fire = [&](size_t j) { auto& q = T[j]; if (q.fired >= 0) return; for (int g : q.groups) if (gone[g]) return; q.fired = s.tick; q.vx = speedOf(p.speed) / 240; any = true; if (q.gd == 1049) gone[q.target] = !q.on; if (q.gd == 1616) for (auto& n : T) if (n.fired >= 0 && n.fired < s.tick && (n.gd == 901 || n.gd == 1346) && std::find(n.groups.begin(), n.groups.end(), q.target) != n.groups.end()) n.stop = std::min(n.stop, s.tick); if (q.gd == 1268) for (size_t n = 0; n < T.size(); n++) if (T[n].spawn && std::find(T[n].groups.begin(), T[n].groups.end(), q.target) != T[n].groups.end()) later.push_back({s.tick + int(std::lround(q.extra * 240)), n}); };
            for (size_t j = 0; j < T.size(); j++) { auto& q = T[j]; if (q.fired >= 0 || q.spawn) continue; if (q.touch) { for (int n = 0; n < (s.dual ? 2 : 1); n++) if (std::abs(s.p[n].x - q.x) <= 15 + s.p[n].half() && std::abs(s.p[n].y - q.y) <= 15 + s.p[n].half()) { fire(j); break; } } else if (p.x >= q.x) fire(j); }
            for (size_t j = 0; j < later.size(); j++) if (later[j].first == s.tick) fire(later[j].second); if (any) place(w, groups, T, centres, length);
            if (measure) seen.push_back(s);
            if (s.tick >= a && s.tick <= b) { printf("t%d x%.3f y%.3f vy%.3f m%d g%d f%d mini%d hold%d floor%.0f slope%d", s.tick, p.x, p.y, p.vy, int(p.mode), p.ground, p.flip, p.mini, p.hold, p.floorY, p.onSlope); if (s.dual) printf(" | y%.3f vy%.3f m%d g%d", s.p[1].y, s.p[1].vy, int(s.p[1].mode), s.p[1].ground); puts(""); }
        }
        if (measure) {
            using namespace analysis; bool crash = v[4][0] == 'c'; int die = atoi(v[4] + crash), from = c > 5 ? atoi(v[5]) : 0, to = c > 6 ? atoi(v[6]) : 1 << 30; std::string how = v[3];
            Level l; l.world = w; l.start = begin; seen.insert(seen.begin(), begin); if (seen.back().dead() && !die) die = seen.back().tick;
            std::vector<Event> ev; for (auto& e : in) if (!die || e.tick < die) ev.push_back({e.tick, e.down});
            if (crash) { State q = begin; size_t k = 0; seen.assign(1, q); while (!q.dead() && q.tick < die + 2000) { while (k < ev.size() && ev[k].tick <= q.tick) press(q, w, ev[k++], false); step(q, w); seen.push_back(q); } die = 0; } // no more inputs from there: it runs into something by itself
            if (die) { while (seen.back().tick > die) seen.pop_back(); seen.back().p[0].dead = true; }
            l.endTick = seen.back().tick; auto tr = std::make_shared<std::vector<State>>(seen); auto lv = std::make_shared<Level>(l);
            Params P = how == "quick" ? Params::quick() : how == "max" ? Params::max() : Params::precise(); Analyzer an(lv, P); an.setTrace(tr); auto r = an.baseline(ev); auto t0 = std::chrono::steady_clock::now(); an.windowsFor(r, from, to);
            int n = 0, bad = 0, unsure = 0, shown = 0, open = 0, ended = 0; std::map<int, int> h; for (size_t k = 0; k < ev.size(); k++) { auto& x = r.windows[k]; if (!x.analysed) continue; n++; if (x.main < 0 && x.ended) { ended++; continue; } if (x.main < 0) { (x.suspect ? unsure : bad)++; if (shown++ < 12) printf("  tick %d %s x %.0f mode %d: %s\n", ev[k].tick, ev[k].down ? "press" : "release", seen[size_t(ev[k].tick)].p[0].x, int(seen[size_t(ev[k].tick)].p[0].mode), x.suspect ? "?" : "x"); } else if (x.open()) open++; else { unsure += x.suspect; h[std::min(x.ticks(), 13)]++; } }
            printf("%s: %d inputs, x %d, ? %d, last before the end %d, open %d |", how.c_str(), n, bad, unsure, ended, open); for (auto [k, m] : h) printf(" %d%s:%d", k, k == 13 ? "+" : "", m); printf(" | %.1f s\n", std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count()); return 0;
        }
        auto& p = s.p[s.p[0].dead ? 0 : 1]; if (!s.dead()) { printf("off %+d: CLEARED, %zu of %zu inputs, x %.0f of %.0f\n", off, k, in.size(), s.p[0].x, end); continue; }
        auto* o = w.find(p.killer); printf("off %+d: died tick %d x %.1f (%.1f%%) y %.1f mode %d mini %d speed %d%s, input %zu/%zu, by %u", off, s.tick, p.x, 100 * p.x / end, p.y, int(p.mode), p.mini, p.speed, s.dual ? " dual" : "", k, in.size(), p.killer);
        if (o) printf(" gd%d kind %d sub %d at %.1f,%.1f half %.1f,%.1f angle %.2f r %.1f groups %s", gd[o->id], int(o->kind), o->sub, o->x, o->y, o->hw, o->hh, o->angle, o->radius, grp[o->id].c_str()); puts("");
    }
}
