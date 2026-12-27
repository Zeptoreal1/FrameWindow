#include "mend.hpp"
#include <algorithm>
#include <cmath>
#include <unordered_map>
namespace mend {
using namespace sim;
static bool there(State const& s, float toX, int toTick) { return s.tick >= toTick || s.p[0].x >= toX; }
Result play(analysis::Level const& l, std::vector<Event> const& ev, float toX, int toTick) {
    Result r; r.events = ev; State s = l.start; size_t k = 0;
    while (!s.dead() && !there(s, toX, toTick)) { double at = 0; while (k < ev.size() && ev[k].tick <= s.tick) { if (ev[k].tick == s.tick && ev[k].frac > at) { step(s, l.world, ev[k].frac - at); at = ev[k].frac; } press(s, l.world, ev[k++], l.twoPlayer); } if (at > 0) { step(s, l.world, 1 - at); } else step(s, l.world); r.simulated++; }
    r.tick = s.tick; r.x = float(s.p[0].x); r.whole = !s.dead(); r.killer = s.p[0].dead ? s.p[0].killer : s.p[1].killer; return r;
}
namespace {
struct Note { int parent, tick, ev; };           // one input placed: event `ev` of the macro, or an added tap's press (-1) or release (-2)
struct Run { State s; int note = -1; int k = 0; float cost = 0; int lift = -1; }; // lift: when an added tap is let go
uint64_t key(Run const& r) { // attempts this alike have the same future as far as anybody could tell
    auto one = [](Player const& p) { uint64_t h = uint64_t(int64_t(std::floor(p.y * 2))) * 1000003u; h ^= uint64_t(int64_t(std::floor(p.vy * 4))) * 7919u << 7; h ^= uint64_t(p.mode) << 50 ^ uint64_t(p.flip) << 55 ^ uint64_t(p.hold) << 56 ^ uint64_t(p.buffered) << 57 ^ uint64_t(p.ground) << 58 ^ uint64_t(p.dash) << 59 ^ uint64_t(p.mini) << 60 ^ uint64_t(uint8_t(p.speed)) << 61; return h * 0x9e3779b97f4a7c15ull; };
    uint64_t h = one(r.s.p[0]) ^ uint64_t(r.k * 2 + (r.lift >= 0)) * 0xd6e8feb86659fd93ull; if (r.s.dual) h ^= one(r.s.p[1]) * 31 + 1; return h ^ h >> 29;
}
}
static Result search(analysis::Level const& l, std::vector<Event> const& ev, float toX, int toTick, int wide, bool loose, size_t beam, analysis::Cancel const& c) {
    constexpr float kTap = 12; constexpr int kHeld = 5; // what an added or missing tap costs, and how long an added one is held
    std::vector<Note> notes; std::vector<Run> now(1), next; now[0].s = l.start; Result best; best.reach = wide; best.tick = l.start.tick; Run far = now[0]; std::unordered_map<uint64_t, uint32_t> seen; int const n = int(ev.size());
    while (!now.empty()) {
        if (c && (now[0].s.tick & 63) == 0 && c()) break;
        next.clear(); seen.clear(); int const t = now[0].s.tick; Run fallen = now[0];
        auto keep = [&](Run&& r) {
            step(r.s, l.world); best.simulated++; if (r.s.dead()) { fallen = std::move(r); return; }
            auto [at, fresh] = seen.try_emplace(key(r), uint32_t(next.size())); if (fresh) next.push_back(std::move(r)); else if (r.cost < next[at->second].cost) next[at->second] = std::move(r);
        };
        for (auto& r : now) {
            Run q = r; if (q.lift == t) { press(q.s, l.world, false, false, l.twoPlayer); notes.push_back({q.note, t, -2}); q.note = int(notes.size()) - 1; q.lift = -1; }
            bool const idle = q.lift < 0 && (q.k == 0 || !ev[size_t(q.k - 1)].down || ev[size_t(q.k - 1)].p2) && (q.k >= n || (ev[size_t(q.k)].down && !ev[size_t(q.k)].p2));
            if (loose && idle && t % 3 == 0 && (q.k >= n || t + kHeld < ev[size_t(q.k)].tick + wide)) { Run add = q; press(add.s, l.world, true, false, l.twoPlayer); notes.push_back({q.note, t, -1}); add.note = int(notes.size()) - 1; add.lift = t + kHeld; add.cost += kTap; keep(std::move(add)); }
            if (loose && idle && q.k + 1 < n && t == ev[size_t(q.k)].tick && !ev[size_t(q.k + 1)].down && ev[size_t(q.k)].p2 == ev[size_t(q.k + 1)].p2 && ev[size_t(q.k)].button == ev[size_t(q.k + 1)].button) { Run skip = q; skip.k += 2; skip.cost += kTap; keep(std::move(skip)); }
            if (q.lift >= 0) { keep(std::move(q)); continue; }
            while (true) { // every number of inputs that may be placed at this tick; the player's two buttons may change together, one button only once
                bool must = q.k < n && t >= ev[size_t(q.k)].tick + wide; if (!must) keep(Run(q)); if (q.k >= n || t < ev[size_t(q.k)].tick - wide) break;
                auto& e = ev[size_t(q.k)]; bool twice = false; for (int m = q.note; m >= 0 && notes[size_t(m)].tick == t; m = notes[size_t(m)].parent) { int j = notes[size_t(m)].ev; twice |= j < 0 ? !e.p2 && e.button == kJump : ev[size_t(j)].p2 == e.p2 && ev[size_t(j)].button == e.button; } if (twice) { if (must) keep(Run(q)); break; }
                press(q.s, l.world, e.down, e.p2, l.twoPlayer, e.button); int off = std::abs(t - e.tick); q.cost += off ? 1 + 0.5f * off : 0; notes.push_back({q.note, t, q.k}); q.note = int(notes.size()) - 1; q.k++;
            }
        }
        if (next.empty()) { far = fallen; break; }
        if (next.size() > beam) { std::nth_element(next.begin(), next.begin() + long(beam), next.end(), [](auto& a, auto& b) { return a.cost < b.cost; }); next.resize(beam); }
        std::swap(now, next);
        if (there(now[0].s, toX, toTick)) { far = *std::min_element(now.begin(), now.end(), [](auto& a, auto& b) { return a.cost < b.cost; }); best.whole = true; break; }
        far = now[0];
    }
    best.tick = far.s.tick; best.x = float(far.s.p[0].x); best.killer = far.s.p[0].dead ? far.s.p[0].killer : far.s.p[1].killer;
    std::vector<Event> out; std::vector<char> kept(ev.size()); if (far.lift >= 0) out.push_back({std::min(far.lift, far.s.tick), false});
    for (int m = far.note; m >= 0; m = notes[size_t(m)].parent) { auto& q = notes[size_t(m)]; Event e{q.tick, q.ev == -1}; if (q.ev >= 0) { auto& o = ev[size_t(q.ev)]; kept[size_t(q.ev)] = 1; int off = std::abs(q.tick - o.tick); best.moved += off > 0; best.most = std::max(best.most, off); e = o; if (off) e.frac = 0; e.tick = q.tick; } else best.added += q.ev == -1; out.push_back(e); }
    std::reverse(out.begin(), out.end()); for (int i = 0; i < far.k; i++) best.dropped += !kept[size_t(i)] && ev[size_t(i)].down; if (!best.whole) for (size_t i = size_t(far.k); i < ev.size(); i++) out.push_back(ev[i]); best.events = std::move(out); return best;
}
// Takes back every change that turns out not to be needed: added taps first, then moves, a whole one or half of it.
static void tidy(analysis::Level const& l, std::vector<Event> const& ev, Result& r, float toX, int toTick, analysis::Cancel const& c) {
    // the state before each input, so that a trial only plays from there on
    std::vector<State> at; auto states = [&](std::vector<Event> const& e, size_t from) { State s = from ? at[from] : l.start; at.resize(from); for (size_t k = from; k < e.size(); k++) { while (s.tick < e[k].tick && !s.dead()) step(s, l.world); at.push_back(s); press(s, l.world, e[k], l.twoPlayer); } };
    auto lives = [&](std::vector<Event> const& e, size_t from) { State s = at[from].tick > e[from].tick ? l.start : at[from]; size_t k = from; while (!s.dead() && !there(s, toX, toTick)) { while (k < e.size() && e[k].tick <= s.tick) press(s, l.world, e[k++], l.twoPlayer); step(s, l.world); r.simulated++; } return !s.dead(); };
    auto const before = r; states(r.events, 0); auto valid = [](std::vector<Event> const& e, size_t i) { return (i == 0 || e[i - 1].tick <= e[i].tick) && (i + 1 >= e.size() || e[i].tick < e[i + 1].tick) && (i == 0 || e[i - 1].tick < e[i].tick || e[i - 1].p2 != e[i].p2); };
    if (r.added) for (size_t i = r.events.size(); i-- > 0 && !(c && c());) { // pairs with nothing of the macro's near them
        if (i + 1 >= r.events.size() || !r.events[i].down || r.events[i + 1].down || r.events[i].p2 != r.events[i + 1].p2) continue; if (r.events.size() <= ev.size()) break; auto e = r.events; e.erase(e.begin() + long(i), e.begin() + long(i) + 2); if (i < e.size() && lives(e, i)) { r.events = std::move(e); r.added--; states(r.events, i); }
    }
    auto near = [&](Event const& e) { int best = 1 << 30; for (auto& o : ev) if (o.down == e.down && o.p2 == e.p2 && o.button == e.button && std::abs(o.tick - e.tick) < std::abs(best)) best = o.tick - e.tick; return best; };
    for (int round = 0; round < 3; round++) { bool any = false; for (size_t i = 0; i < r.events.size() && !(c && c()); i++) { int d = near(r.events[i]); if (!d || std::abs(d) > r.most) continue; for (int m : {d, d / 2}) if (m) { auto e = r.events; e[i].tick += m; if (!valid(e, i)) continue; size_t from = m < 0 && i ? i - 1 : i; if (from == i && m < 0) continue; if (lives(e, from)) { r.events = std::move(e); states(r.events, from); any = true; break; } } } if (!any) break; }
    // The smallest change that survives survives barely. The real game is allowed to be a hair different, so an input at the
    // very edge of its room (the others staying put) goes to the middle of it.
    auto lasts = [&](std::vector<Event> const& e, size_t from) { State s = at[from].tick > e[from].tick ? l.start : at[from]; size_t k = from; int stop = e[std::min(from + 6, e.size() - 1)].tick + 240; while (!s.dead() && !there(s, toX, toTick) && s.tick < stop) { while (k < e.size() && e[k].tick <= s.tick) press(s, l.world, e[k++], l.twoPlayer); step(s, l.world); r.simulated++; } return !s.dead(); };
    for (int round = 0; round < 2; round++) for (size_t i = 0; i < r.events.size() && !(c && c()); i++) {
        auto fits = [&](int d, bool whole) { auto e = r.events; e[i].tick += d; size_t from = i; while (from && at[from].tick > e[i].tick) from--; return valid(e, i) && (whole ? lives(e, from) : lasts(e, from)); };
        int lo = 0, hi = 0; while (hi < 10 && fits(hi + 1, false)) hi++; while (lo < 10 && fits(-lo - 1, false)) lo++;
        if (std::min(lo, hi) >= 2 || hi - lo == 0) continue; for (int d = (hi - lo) / 2; d; d += d > 0 ? -1 : 1) if (fits(d, true)) { r.events[i].tick += d; states(r.events, i ? i - 1 : 0); break; }
    }
    r.moved = 0; int most = 0; for (auto& e : r.events) { int d = std::abs(near(e)); if (d > r.most + 10) continue; r.moved += d > 0; most = std::max(most, d); } r.most = most;
    if (!play(l, r.events, toX, toTick).whole) r = before; // the last word: from the start, in one go
}
Result repair(analysis::Level const& l, std::vector<Event> const& ev, float toX, int toTick, int wide, int beam, analysis::Cancel const& c, std::function<void(float)> const& progress) {
    Result best = play(l, ev, toX, toTick); if (best.whole) return best; long all = 0;
    // An attempt that needed a crowd of extra taps is only the answer when nothing calmer turns up.
    std::vector<Event> const asked = ev; auto wild = [&](Result const& q) { return size_t(q.added + q.dropped) * 12 > asked.size(); }; Result spare;
    auto stop = [&] { return best.whole || (c && c()); };
    auto go = [&](int w, bool loose) { auto r = search(l, ev, toX, toTick, w, loose, size_t(beam), c); all += r.simulated; if (r.whole && wild(r)) { if (!spare.whole || r.added + r.dropped < spare.added + spare.dropped) spare = std::move(r); } else if (r.whole || r.x > best.x) best = std::move(r); if (progress) progress(best.x); };
    for (int w = 1; w <= wide && !stop(); w = w < 4 ? w + 1 : w * 3 / 2) go(w, false);
    for (int w = 4; w <= wide && !stop(); w = w * 3 / 2) go(w, true);
    if (!best.whole && spare.whole) best = std::move(spare); best.simulated = all; if (best.whole) tidy(l, ev, best, toX, toTick, c); return best;
}
}
