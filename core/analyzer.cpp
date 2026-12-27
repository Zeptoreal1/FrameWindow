#include "analyzer.hpp"
#include <algorithm>
#include <cstdio>
#include <unordered_map>
namespace analysis {
int bucket(int n) { return n <= 1 ? 0 : n == 2 ? 1 : n == 3 ? 2 : n == 4 ? 3 : n <= 6 ? 4 : n <= 8 ? 5 : n <= 12 ? 6 : 7; }

static uint16_t traits(sim::Player const& p) { return uint16_t(int(p.mode) | p.speed << 3 | p.flip << 6 | p.mini << 7 | p.left << 8 | p.side << 9 | p.dash << 10 | p.dead << 11); }
// The game changes its speed at the end of a drawn frame. The recording knows when that was.
static void warp(State& s, std::vector<State> const& tr) { size_t q = size_t(s.tick - tr.front().tick); if (s.tick >= tr.front().tick && q < tr.size() && tr[q].warp != s.warp && std::abs(s.p[0].x - tr[q].p[0].x) < 12) { s.warp = tr[q].warp; s.nextWarp = -1; } }
// Where the flying modes' floor and ceiling are is the level's affair (portals, camera), the same for every timing: taken from the recording.
void Analyzer::band(State& s) const {
    size_t q = size_t(s.tick - trace->front().tick); if (s.dead() || s.tick < trace->front().tick || q >= trace->size()) return; auto& g = (*trace)[q]; if (g.dual != s.dual) return;
    for (int i = 0; i < (s.dual ? 2 : 1); i++) if (auto& p = s.p[i]; !g.p[i].dead && p.mode == g.p[i].mode && std::abs(p.x - g.p[i].x) < 12) { p.floorY = g.p[i].floorY; p.ceilY = g.p[i].ceilY; }
}
// Where the game is known to differ from the rules, a timing that comes by the same place gets what the game did there. `clicked`: the button changed in this step.
void Analyzer::learn(State& s, bool clicked) const {
    auto e = check->find(s.tick); if (!e || s.dead() || size_t(s.tick - trace->front().tick) >= trace->size()) return; auto& g = (*trace)[s.tick - trace->front().tick]; if (g.dead()) return;
    for (int i = 0; i < (s.dual && g.dual ? 2 : 1); i++) {
        auto& p = s.p[i]; auto& q = g.p[i]; if (std::abs(p.x + e->dx[i] - q.x) > 12 || std::abs(p.y + e->dy[i] - q.y) > 60) continue; // not there at that moment
        if (traits(p) == traits(q) && e->was[i] != traits(q)) continue; // it has happened to this one already
        if (traits(p) != e->was[i] || (e->input && e->real && !clicked)) { if (e->real) doubt = s.tick; continue; } // the answer to a click is not known for one that does not click here
        double was = q.vy - e->dvy[i], part = was != 0 ? q.vy / was : 0; // turning gravity over takes a share of the speed, not a fixed amount
        p.x += e->dx[i]; p.y += e->dy[i]; if (p.flip != q.flip && part > 0 && part < 1) p.vy *= part; else p.vy += e->dvy[i]; if (e->was[i] == traits(q)) continue;
        p.mode = q.mode; p.speed = q.speed; p.flip = q.flip; p.flipAt = q.flipAt; p.modeAt = q.modeAt; p.mini = q.mini; p.left = q.left; p.side = q.side; p.floorY = q.floorY; p.ceilY = q.ceilY; p.gravMod = q.gravMod;
        if (!q.dash) p.dash = false;
    }
}
Slip const* Analyzer::ghosted(int from, int to) const { // something that should kill and did not: what ends a window there is not known
    auto i = std::lower_bound(check->slips.begin(), check->slips.end(), from, [](Slip const& s, int t) { return s.tick <= t; });
    for (; i != check->slips.end() && i->tick <= to; ++i) if (i->ghost) return &*i;
    return nullptr;
}
// Runs up to (not through) tick `to`, applying events ev[k..] as they come due.
State Analyzer::advance(State s, std::vector<Event> const& ev, size_t& k, int to, int* left) {
    while (s.tick < to && !s.dead()) {
        if (left && --*left < 0) break;
        simulated++; if (trace) warp(s, *trace);
        int t = s.tick; double done = 0; size_t k0 = k;
        while (k < ev.size() && ev[k].tick <= t) {
            double f = std::clamp(ev[k].frac, 0.0, 0.999);
            if (f > done) { sim::step(s, lv->world, f - done); done = f; }
            sim::press(s, lv->world, ev[k], lv->twoPlayer); k++;
        }
        if (done > 0) { sim::step(s, lv->world, 1 - done); s.tick = t + 1; }
        else sim::step(s, lv->world);
        if (check) band(s), learn(s, k > k0);
        for (int i = 0; i < (s.dual ? 2 : 1); i++) { seenL = std::min(seenL, float(s.p[i].x)); seenH = std::max(seenH, float(s.p[i].x)); }
    }
    return s;
}
// Inputs of one button never swap places or share a tick; different buttons and players do not hold each other back.
static bool sameKey(Event const& a, Event const& b, bool two) { return a.button == b.button && (!two || a.p2 == b.p2); }
static void inOrder(std::vector<Event>& ev, size_t k, bool two) { // ev[k] was moved: pushes the later inputs of its button on
    if (k >= ev.size()) return;
    int last[6]; std::fill(last, last + 6, -(1 << 30)); auto key = [two](Event const& e) { return e.button + (two && e.p2 ? 3 : 0); };
    int least = k + 1 < ev.size() ? std::min(ev[k].tick, ev[k + 1].tick) : ev[k].tick; for (size_t q = k; q-- && ev[q].tick >= least;) last[key(ev[q])] = std::max(last[key(ev[q])], ev[q].tick);
    for (int moved = ev[k].tick; k < ev.size(); k++) {
        int& l = last[key(ev[k])]; if (ev[k].tick <= l) moved = std::max(moved, ev[k].tick = l + 1); else if (ev[k].tick > moved) break;
        l = ev[k].tick;
    }
}
static void byTime(std::vector<Event>& ev, size_t k) {
    auto less = [](Event const& a, Event const& b) { return a.tick < b.tick || (a.tick == b.tick && a.frac < b.frac); };
    if (!std::is_sorted(ev.begin() + k, ev.end(), less)) std::stable_sort(ev.begin() + k, ev.end(), less);
}
static size_t firstAt(std::vector<Event> const& ev, int tick) { return std::lower_bound(ev.begin(), ev.end(), tick, [](Event const& e, int t) { return e.tick < t; }) - ev.begin(); }

State Analyzer::at(Report const& r, int tick) {
    if (trace && !alone && tick >= trace->front().tick && size_t(tick - trace->front().tick) < trace->size()) return (*trace)[tick - trace->front().tick];
    int base = lv->start.tick;
    int c = std::clamp((tick - base) / P.checkpointEvery, 0, int(r.checkpoints.size()) - 1);
    State s = r.checkpoints[c]; size_t k = firstAt(r.events, s.tick);
    return advance(s, r.events, k, tick, nullptr);
}

Report Analyzer::baseline(std::vector<Event> ev, Report const* prev, int from, int to) {
    std::stable_sort(ev.begin(), ev.end(), [](Event const& a, Event const& b) { return a.tick < b.tick || (a.tick == b.tick && a.frac < b.frac); });
    Report r; r.events = std::move(ev);
    int base = lv->start.tick, end = std::max(lv->endTick, r.events.empty() ? base : r.events.back().tick + 60), n = P.checkpointEvery;
    State s = lv->start; size_t k = 0;
    if (prev && !prev->checkpoints.empty() && prev->events == r.events) {
        int c = std::clamp((from - base) / n, 0, int(prev->checkpoints.size()) - 1);
        r.checkpoints.assign(prev->checkpoints.begin(), prev->checkpoints.begin() + c);
        r.path.assign(prev->path.begin(), prev->path.begin() + std::min<size_t>(size_t(c) * n, prev->path.size()));
        s = prev->checkpoints[c]; k = firstAt(r.events, s.tick);
    } else prev = nullptr;
    auto point = [](State const& s) { return std::array<float, 4>{float(s.p[0].x), float(s.p[0].y), float(s.p[1].x), s.dual ? float(s.p[1].y) : NAN}; };
    while (true) {
        int i = s.tick - base;
        if (i % n == 0) {
            if (cancelled && cancelled()) return r;
            // rejoined the previous run beyond the edited region: the rest is unchanged
            if (prev && s.tick > to && size_t(i / n) < prev->checkpoints.size() && sim::same(s, prev->checkpoints[i / n])) {
                r.checkpoints.insert(r.checkpoints.end(), prev->checkpoints.begin() + i / n, prev->checkpoints.end());
                r.path.insert(r.path.end(), prev->path.begin() + i, prev->path.end());
                r.deathTick = prev->deathTick; r.deathX = prev->deathX; r.deathY = prev->deathY; r.killer = prev->killer;
                break;
            }
            r.checkpoints.push_back(s);
        }
        r.path.push_back(point(s));
        if (s.dead()) {
            auto& d = s.p[s.p[0].dead ? 0 : 1];
            r.deathTick = s.tick; r.deathX = float(d.x); r.deathY = float(d.y); r.killer = d.killer; break;
        }
        if (s.tick >= end) break;
        s = advance(s, r.events, k, s.tick + 1, nullptr);
        // while the game's own recording covers this tick, it is the truth
        if (trace) if (size_t q = s.tick - trace->front().tick; q < trace->size()) s = (*trace)[q];
    }
    r.windows.resize(r.events.size()); r.simulated = simulated;
    return r;
}

Analyzer::Verdict Analyzer::search(Report const& r, State const& s0, std::vector<Event>& ev, size_t k, int depth, int end, int& left, uint32_t& killer, int& reach) {
    int base = lv->start.tick;
    auto lives = [&] { if (won) *won = ev; return Lives; }; State s = s0; if (s.tick >= cap) return lives();
    int early = std::max(P.adjust, int(std::ceil(-shift))); // room to move the next input as far forward as the tested one
    int stop = (k < ev.size() && depth > 0) ? ev[k].tick - early : end;
    size_t kk = k;
    // walk to the next decision, testing for a rejoin with the recorded run
    while (s.tick < stop) {
        int next = std::min({stop, cap, (s.tick - base) / P.checkpointEvery * P.checkpointEvery + P.checkpointEvery + base});
        s = advance(s, ev, kk, next, &left);
        reach = std::max(reach, s.tick);
        if (s.dead()) { killer = s.p[s.p[0].dead ? 0 : 1].killer; return Dies; }
        if (left < 0) return Unknown;
        if (s.tick >= cap) return lives();
        size_t c = (s.tick - base) / P.checkpointEvery;
        if (!trace && r.deathTick < 0 && (s.tick - base) % P.checkpointEvery == 0 && c < r.checkpoints.size() && kk == k && sim::same(s, r.checkpoints[c])) {
            bool untouched = true;
            for (size_t j = k; j < ev.size(); j++) if (!(ev[j] == r.events[j])) { untouched = false; break; }
            if (untouched) return lives();
        }
    }
    if (stop == end) {
        // An airborne cube has not passed anything yet: a late jump dies on the way down.
        auto airborne = [](State const& s) { for (int i = 0; i < (s.dual ? 2 : 1); i++) { auto m = s.p[i].mode; if (!s.p[i].ground && (m == sim::Mode::Cube || m == sim::Mode::Robot || m == sim::Mode::Ball || m == sim::Mode::Spider)) return true; } return false; };
        int limit = std::min(s.tick + 400, cap), more = P.settle && airborne(s) ? -1 : 0; // -1: in the air, n: ticks left on the ground
        while (more && s.tick < limit) {
            s = advance(s, ev, kk, s.tick + 1, &left); reach = std::max(reach, s.tick);
            if (s.dead()) { killer = s.p[s.p[0].dead ? 0 : 1].killer; return Dies; }
            if (left < 0) return Unknown;
            more = airborne(s) ? -1 : more < 0 ? 30 : more - 1;
        }
        return lives();
    }
    Event orig = ev[k]; bool unk = false; uint32_t firstKill = 0;
    // Re-timings to try, nearest first. With sub-tick input a shifted press is usually made good by shifting the next one
    // equally, fraction included; whole ticks alone would make a tight gate later on shrink every window before it.
    std::vector<double> tries{0, shift};
    if (P.fine > 0) { if (P.lookahead > 1) for (double q : {.25, -.25, .5, -.5}) tries.push_back(q); }
    for (int a = 1; a <= P.adjust; a++) { tries.push_back(a); tries.push_back(-a); if (P.fine > 0 && shift != std::floor(shift)) { tries.push_back(shift + a); tries.push_back(shift - a); } }
    for (size_t a = 0; a < tries.size(); a++) {
        double d = tries[a], T = orig.tick + orig.frac + d; if (a > 1 && (std::abs(d) > std::max<double>(P.adjust, std::abs(shift)) || d == shift)) continue;
        int t = P.fine > 0 ? int(std::floor(T + 1e-9)) : orig.tick + int(d);
        if (t < s.tick) continue;
        bool asWas = d == 0 && k && ev[k] == r.events[k] && ev[k - 1] == r.events[k - 1]; // let go and pressed again within one tick, as recorded
        bool late = false; for (size_t q = k; !asWas && q-- && ev[q].tick >= t && !late;) late = sameKey(ev[q], ev[k], lv->twoPlayer);
        if (late) continue;
        std::vector<Event> tail(ev.begin() + k, ev.end());
        ev[k].tick = t; if (P.fine > 0) { ev[k].frac = std::max(0.0, T - t); if (ev[k].frac < 1e-6) ev[k].frac = 0; } else if (d != 0) ev[k].frac = 0;
        if (d != 0 || shift != 0) { inOrder(ev, k, lv->twoPlayer); byTime(ev, k); }
        size_t q = k; int held = doubt; // a way that was given up says nothing about the one that works
        State n = advance(s, ev, q, t + 1, &left);
        Verdict v = left < 0 ? Unknown : n.dead() ? (killer = n.p[n.p[0].dead ? 0 : 1].killer, Dies) : search(r, n, ev, q, depth - 1, std::max(end, t + P.tail), left, killer, reach);
        std::copy(tail.begin(), tail.end(), ev.begin() + k);
        if (v == Lives) return Lives;
        if (v == Dies && a) doubt = held;
        if (a == 0) firstKill = killer;
        if (v == Unknown) { unk = true; break; }
        if (cancelled && cancelled()) return Unknown;
    }
    killer = firstKill;
    return unk ? Unknown : Dies;
}

Analyzer::Verdict Analyzer::viable(Report const& r, int i, double off, uint32_t& killer, int& reach) {
    shift = off; doubt = 0; double t = r.events[i].tick + r.events[i].frac + off; int ti = int(std::floor(t + 1e-9));
    int begin = std::max(lv->start.tick, std::min(ti, r.events[i].tick));
    State s = at(r, begin);
    int left = P.budget;
    std::vector<Event> ev(r.events);
    ev[i].tick = ti; ev[i].frac = std::max(0.0, t - ti); if (ev[i].frac < 1e-6) ev[i].frac = 0;
    size_t k = firstAt(r.events, begin); if (off != 0) { inOrder(ev, i, lv->twoPlayer); byTime(ev, k); }
    s = advance(s, ev, k, ti + 1, &left);
    reach = std::max(reach, s.tick);
    if (s.dead()) { killer = s.p[s.p[0].dead ? 0 : 1].killer; return Dies; }
    int last = std::min(int(ev.size()), int(k) + P.lookahead) - 1;
    return search(r, s, ev, k, P.lookahead, std::max({ti, r.events[i].tick, ev[last].tick}) + P.tail, left, killer, reach);
}

std::vector<Event> Analyzer::plan(Report const& r, int i, double off) {
    std::vector<Event> out; uint32_t k = 0; int reach = 0; cap = 1 << 30; won = &out; bool ok = viable(r, i, off, k, reach) == Lives; won = nullptr; if (!ok) out.clear(); return out;
}
Window Analyzer::window(Report const& r, int i) {
    seenL = 1e30f; seenH = -1e30f; Window w; w.analysed = true; w.precise = P.lookahead > 1;
    auto const& e = r.events[i];
    int lo = -P.maxShift, hi = P.maxShift, base = lv->start.tick;
    for (int j = i - 1; j >= 0; j--) if (sameKey(r.events[j], e, lv->twoPlayer)) { lo = std::max(lo, r.events[j].tick + 1 - e.tick); break; }
    lo = std::min(0, std::max(lo, base - e.tick));
    // The run itself, unchanged: where it stops, every timing stops, so that says nothing about this input. Reaching the next
    // input alive and getting as far as the run did is what counts, the way windows are counted by hand.
    cap = 1 << 30; bool unsteady = false; int lastSeen = trace && !alone ? trace->back().tick - (trace->back().dead() ? 1 : 0) : 0; // the last tick the game shows the player alive
    {
        State s = at(r, e.tick); size_t k = firstAt(r.events, e.tick), last = size_t(std::min(int(r.events.size()) - 1, i + P.lookahead)); int stop = r.events[last].tick + P.maxShift + P.tail + 460;
        s = advance(s, r.events, k, stop, nullptr); bool went = trace && !alone && !trace->back().dead() && trace->back().tick >= s.tick; if (trace && !alone && trace->back().dead() && trace->back().tick > s.tick) went = true;
        if (s.dead()) { bool next = false; for (size_t q = size_t(i) + 1; q < r.events.size() && r.events[q].tick < s.tick; q++) next |= r.events[q].tick > e.tick; if (next) cap = std::max(e.tick + 1, s.tick - 1); else if (went) unsteady = true, cap = std::max(e.tick + 1, s.tick - 1); else w.ended = trace && !alone && trace->back().dead(); }
        if (trace && !alone && trace->back().dead() && lastSeen > e.tick) { bool next = false; for (size_t q = size_t(i) + 1; q < r.events.size() && r.events[q].tick <= lastSeen; q++) next |= r.events[q].tick > e.tick; if (next) cap = std::min(cap, lastSeen); else w.ended = true; }
    }
    if (lv->finish > e.tick) cap = std::min(cap, lv->finish), w.ended = false;
    w.from = e.tick + lo - 1; w.to = e.tick;
    // whole ticks first; with sub-tick input also the space between, but only where the answer could change
    struct Try { double off; Verdict v; uint32_t kill; int doubt = 0; };
    std::vector<Try> T;
    for (int d = lo; d <= hi; d++) {
        if (cancelled && cancelled()) { w.analysed = false; return w; }
        Try t{double(d), Dies, 0}; t.v = viable(r, i, d, t.kill, w.to); t.doubt = doubt; T.push_back(t);
    }
    if (P.reach > P.maxShift) { // still open at the end of the range: follow it until it closes
        int stop = lo > -P.maxShift ? lo : -P.reach; for (int j = i - 1; j >= 0; j--) if (sameKey(r.events[j], e, lv->twoPlayer)) { stop = std::max(stop, r.events[j].tick + 1 - e.tick); break; }
        stop = std::max(stop, base - e.tick); auto more = [&](int d) { Try t{double(d), Dies, 0}; t.v = viable(r, i, d, t.kill, w.to); t.doubt = doubt; return t; };
        bool whole = true; for (auto& t : T) if (t.off <= 0 && t.v != Lives) whole = false;
        while (whole && !T.empty() && T.front().v == Lives && lo > stop) { if (cancelled && cancelled()) { w.analysed = false; return w; } T.insert(T.begin(), more(--lo)); }
        whole = true; for (auto& t : T) if (t.off >= 0 && t.v != Lives) whole = false;
        while (whole && !T.empty() && T.back().v == Lives && hi < P.reach) { if (cancelled && cancelled()) { w.analysed = false; return w; } T.push_back(more(++hi)); }
        w.from = e.tick + lo - 1;
    }
    if (P.fine > 0) {
        std::vector<Try> all;
        for (size_t q = 0; q < T.size(); q++) {
            all.push_back(T[q]);
            if (q + 1 == T.size() || std::abs(T[q].off + 0.5) > 4.5 || (T[q].v == Lives && T[q + 1].v == Lives)) continue;
            for (int f = 1; f < P.fine; f++) {
                if (cancelled && cancelled()) { w.analysed = false; return w; }
                Try t{T[q].off + double(f) / P.fine, Dies, 0}; t.v = viable(r, i, t.off, t.kill, w.to); t.doubt = doubt; all.push_back(t);
            }
        }
        T = std::move(all);
    }
    for (auto& t : T) if (t.v == Unknown) w.incomplete = true;
    size_t n = T.size();
    for (size_t a = 0; a < n;) {
        if (T[a].v != Lives) { a++; continue; }
        size_t b = a; while (b + 1 < n && T[b + 1].v == Lives) b++;
        Interval in{int(std::ceil(T[a].off)), int(std::floor(T[b].off)), T[a].off, T[b].off, P.fine > 0};
        // Bisect each edge between the last good and first bad timing.
        auto edge = [&](double good, double bad) {
            for (int q = 0; q < P.refine; q++) { double m = (good + bad) / 2; uint32_t kk; int rr = 0; (viable(r, i, m, kk, rr) == Lives ? good : bad) = m; }
            return (good + bad) / 2;
        };
        double out = P.fine > 0 ? 0 : 0.5;
        in.rlo = a > 0 && P.refine > 0 ? edge(T[a].off, T[a - 1].off) : T[a].off - out;
        in.rhi = b + 1 < n && P.refine > 0 ? edge(T[b].off, T[b + 1].off) : T[b].off + out;
        if (T[a].off <= 0 && T[b].off >= 0) {
            w.main = int(w.parts.size()); for (size_t q = a ? a - 1 : a; q < n && q <= b + 1; q++) if (T[q].doubt && !w.parted) w.parted = T[q].doubt; // one of the timings this rests on
            w.capLo = a == 0; w.capHi = b == n - 1;
            // Letting go any time up to the next press of the same button: that press is what ends it, nothing in the level does.
            if (!e.down && !w.capHi) for (size_t j = size_t(i) + 1; j < r.events.size(); j++) if (sameKey(r.events[j], e, lv->twoPlayer)) { double gap = r.events[j].tick + r.events[j].frac - e.tick - e.frac; if (in.rhi >= gap - 1 - 1e-6 && in.rhi <= gap + P.adjust + 1) w.capHi = true; break; }
            if (a > 0) w.killLo = T[a - 1].kill;
            if (b + 1 < n) w.killHi = T[b + 1].kill;
        }
        w.parts.push_back(in); a = b + 1;
    }
    int horizon = r.events[std::min(int(r.events.size()) - 1, i + P.lookahead)].tick + std::max(P.maxShift, P.reach) + P.tail + 60 - base;
    for (int t = std::max(0, w.from - base); t <= horizon && t < int(r.path.size()); t++) { seenL = std::min(seenL, r.path[t][0]); seenH = std::max(seenH, r.path[t][0]); }
    w.xl = seenL; w.xh = seenH;
    // The simulation parts from the game here and also finds no end to the window: something that ends it is missing, so that number would mean nothing.
    auto vague = [&](Window& v) { v.suspect |= unsteady; if (v.main >= 0 || v.suspect) v.ended = false; if (v.suspect && (v.capLo || v.capHi)) v.main = -1; };
    if (trace && !alone && w.from < trace->back().tick) { // does the simulator reproduce the game's own path here?
        bool beyond = trace->back().tick >= w.to && !trace->back().dead(); // the game got past this input, so its timing does work
        if (check) { if (auto* e = ghosted(w.from, std::min(w.to, lastSeen))) w.parted = e->tick; w.suspect = w.parted || (w.main < 0 && !w.incomplete && beyond); if (w.suspect && !w.parted) for (auto& e : check->slips) if (e.real && e.tick > w.from && e.tick <= w.to) { w.parted = e.tick; break; } return vague(w), w; }
        State s = at(r, w.from); size_t k = firstAt(r.events, s.tick);
        int stop = std::max(w.from, std::min(w.to, lastSeen));
        s = advance(s, r.events, k, stop, nullptr);
        auto const& g = (*trace)[stop - trace->front().tick];
        w.suspect = s.dead() != g.dead() || std::abs(s.p[0].y - g.p[0].y) > 2 || std::abs(s.p[0].x - g.p[0].x) > 2 || (g.dual && std::abs(s.p[1].y - g.p[1].y) > 2);
    }
    vague(w);
    return w;
}

bool Analyzer::varyFor(Report& r, double upTo, int most, int samples) {
    r.vary.assign(r.windows.size(), {}); std::vector<int> todo;
    for (int i = 1; i < int(r.windows.size()); i++) { auto &w = r.windows[i], &b = r.windows[i - 1]; if (w.analysed && w.main >= 0 && !w.open() && w.width() <= upTo && !w.suspect && b.analysed && b.main >= 0 && !b.open() && !b.suspect && b.width() > .2 && sameKey(r.events[i - 1], r.events[i], lv->twoPlayer)) todo.push_back(i); }
    std::stable_sort(todo.begin(), todo.end(), [&](int a, int b) { return r.windows[a].width() < r.windows[b].width(); }); if (int(todo.size()) > most) todo.resize(size_t(most));
    for (int i : todo) {
        auto& b = r.windows[i - 1]; auto& in = b.parts[b.main]; auto const& e = r.events[i - 1]; double T = e.tick + e.frac; int from = std::max(lv->start.tick, int(std::floor(T + in.rlo)) - 1);
        Report q; q.checkpoints.push_back(at(r, from)); size_t k = firstAt(r.events, from); int last = std::min(int(r.events.size()), i + P.lookahead + 2); Vary v; v.across = float(in.width()); v.more = b.capLo || b.capHi; v.split = b.parts.size() > 1;
        for (int s = 0; s < samples; s++) {
            double off = P.fine > 0 ? in.rlo + in.width() * (.03 + .94 * s / (samples - 1)) : 0; if (P.fine <= 0) { int n = in.ticks(), m = std::min(n, samples); if (s >= m) break; off = in.lo + (m > 1 ? (n - 1) * s / (m - 1) : 0); }
            q.events.assign(r.events.begin() + k, r.events.begin() + last); size_t j = i - k; double t = T + off; auto& p = q.events[j - 1]; p.tick = int(std::floor(t + 1e-9)); p.frac = P.fine > 0 ? std::max(0.0, t - p.tick) : e.frac; if (p.frac < 1e-6) p.frac = 0;
            if (p.tick >= q.events[j].tick) break; // the window of the later one is measured from where it stands
            alone = true; auto w = window(q, int(j)); alone = false; if (!w.analysed) return false; double best = w.main >= 0 ? w.width() : 0; if (w.main < 0) for (auto& x : w.parts) best = std::max(best, x.width()); // another place may work instead
            v.at.push_back({float(off - in.rlo), float(best)});
        }
        if (v.at.size() > 1) r.vary[i] = std::move(v);
    }
    return true;
}

bool Analyzer::windowsFor(Report& r, int from, int to, Report const* prev, int d0, int d1, std::function<void(int)> done) {
    bool reuse = prev && prev->events == r.events, wind = winding(*lv);
    for (int i = 0; i < int(r.events.size()); i++) {
        if (r.events[i].tick < from || r.events[i].tick > to) continue;
        if (r.deathTick >= 0 && r.events[i].tick >= r.deathTick) break;
        if (reuse && prev->windows[i].analysed && prev->windows[i].precise == (P.lookahead > 1) && !(P.reach > P.maxShift && (prev->windows[i].capLo || prev->windows[i].capHi)) && (wind ? prev->windows[i].xh + 60 < editL || prev->windows[i].xl - 60 > editH : prev->windows[i].to < d0 || prev->windows[i].from > d1)) {
            // beyond the edit the states must also match, which baseline() proved by rejoining
            bool before = !wind && prev->windows[i].to < d0;
            size_t c = (r.events[i].tick - lv->start.tick) / P.checkpointEvery;
            size_t c0 = std::max(0, prev->windows[i].from - lv->start.tick) / P.checkpointEvery;
            if (before || (c < r.checkpoints.size() && c < prev->checkpoints.size() && sim::same(r.checkpoints[c0], prev->checkpoints[c0]))) {
                r.windows[i] = prev->windows[i]; r.reused++; if (done) done(i); continue;
            }
        }
        Window w = window(r, i);
        if (!w.analysed) return false;
        r.windows[i] = std::move(w); r.simulated = simulated;
        if (done) done(i);
    }
    return true;
}

static void guess(World const& w, std::vector<State>& tr, size_t i, int q) { // from the positions alone, where the step itself could not tell
    auto& p = tr[i].p[q]; if (i) { auto const& b = tr[i - 1].p[q]; p.used = b.used; p.usedAt = b.usedAt; p.far = b.far; }
    p.touchN = p.touchNow = 0; p.touch = {}; double h = p.half(); bool fired = i && (p.ringNow || (p.ringSince && (!tr[i - 1].p[q].ringSince || (p.finger && !tr[i - 1].p[q].finger))));
    bool jumped = i && (std::abs(p.x - tr[i - 1].p[q].x) > 20 || std::abs(p.y - tr[i - 1].p[q].y) > 40); // came through a teleport: nothing here has been touched yet
    auto near = [&](sim::Player const& at, sim::Obj const& o) { float l, r, b, t; w.bounds(o, l, r, &b, &t); return at.x + h >= l && at.x - h <= r && at.y + h >= b && at.y - h <= t; };
    auto seen = [&](uint32_t id) { for (auto u : p.used) if (u == id) return true; return false; };
    auto mark = [&](uint32_t id) { p.used[p.usedAt] = id; p.usedAt = uint8_t((p.usedAt + 1) % p.used.size()); };
    if (!jumped) w.query(float(p.x - h - 8), float(p.x + h + 8), float(p.y - h - 40), float(p.y + h + 40), [&](sim::Obj const& o) {
        using K = sim::Kind; if (o.kind == K::Solid || o.kind == K::Hazard || o.kind == K::Slope || o.kind == K::SlideBlock || o.kind == K::Force || sim::byLine(o) || o.flags & sim::kWait) return;
        bool in = near(p, o), fires = o.kind == K::Orb ? fired && !(o.flags & sim::kMulti) && (in || near(tr[i - 1].p[q], o)) : in;
        if (fires && !seen(o.id)) { mark(o.id); if (o.kind == K::Orb) fired = false; }
        if (o.kind == K::Orb && in && !seen(o.id) && p.touchN < p.touch.size()) { p.touch[p.touchN] = o.id; p.touchNow |= uint8_t(1 << p.touchN++); }
    });
    else if (p.x < tr[i - 1].p[q].x) p.far = std::max(p.far, float(tr[i - 1].p[q].x));
    if (i && !q && !jumped) for (auto k : w.lines) { // triggers the player went past in this step
        auto& o = w.objs[k]; double c = p.side ? o.y : o.x, a = p.side ? tr[i - 1].p[q].y : tr[i - 1].p[q].x, b = p.side ? p.y : p.x;
        if (!(o.flags & sim::kMulti) && ((a < c && c <= b) || (b <= c && c < a && (p.left || w.platformer))) && !seen(o.id)) mark(o.id);
    }
}
static uint32_t closest(World const& w, sim::Player const& p) { // what the player was most likely dealing with
    uint32_t id = 0; double best = 60; w.query(float(p.x) - 60, float(p.x) + 60, float(p.y) - 60, float(p.y) + 60, [&](sim::Obj const& o) {
        double dx = std::max(0.0, std::abs(o.x - p.x) - o.hw - p.half()), dy = std::max(0.0, std::abs(o.y - p.y) - o.hh - p.half()), d = std::hypot(dx, dy) + (o.kind == sim::Kind::Solid || o.kind == sim::Kind::Hazard ? 2 : 0); if (d < best) { best = d; id = o.id; } });
    return id;
}
Check follow(World& w, std::vector<State>& tr, std::vector<Event> const& ev, bool two) {
    Check c; if (tr.empty()) return c; c.first = tr[0].tick; c.at.assign(tr.size(), 0);
    for (int q = 0; q < (tr[0].dual ? 2 : 1); q++) guess(w, tr, 0, q);
    size_t k = firstAt(ev, tr[0].tick);
    for (size_t i = 1; i < tr.size(); i++) {
        auto& g = tr[i]; auto const& from = tr[i - 1]; if (from.dead() || g.tick != from.tick + 1) { for (int q = 0; q < (g.dual ? 2 : 1); q++) guess(w, tr, i, q); while (k < ev.size() && ev[k].tick < g.tick) k++; continue; }
        State s; size_t n = k; Slip e; e.tick = g.tick;
        for (int tries = 0; tries < 8; tries++) {
            s = from; n = k; double done = 0;
            for (; n < ev.size() && ev[n].tick <= from.tick; n++) { double f = std::clamp(ev[n].frac, 0.0, 0.999); if (f > done) { sim::step(s, w, f - done); done = f; } sim::press(s, w, ev[n], two); }
            if (done > 0) { sim::step(s, w, 1 - done); s.tick = g.tick; } else sim::step(s, w);
            if (!s.dead() || g.dead()) break;
            // The game went through this alive, from this very position: it cannot be deadly here, whatever its hitbox says.
            auto o = const_cast<sim::Obj*>(w.find(s.p[s.p[0].dead ? 0 : 1].killer)); if (!o || o->flags & sim::kGhost) break;
            o->flags |= sim::kGhost; e.by = o->id; e.real = e.ghost = true; e.what = "went through an object that should kill";
        }
        e.input = n > k; k = n; c.ticks++; std::string why; bool jump = false, area = false;
        for (int q = 0; q < (g.dual && s.dual ? 2 : 1); q++) {
            auto &p = s.p[q], &r = g.p[q]; e.dx[q] = float(r.x - p.x); e.dy[q] = float(r.y - p.y); e.dvy[q] = r.vy - p.vy; e.was[q] = traits(p);
            jump |= std::abs(e.dx[q]) > 0.5 || std::abs(e.dy[q]) > 0.5 || std::abs(e.dvy[q]) > 0.5; auto say = [&](bool b, char const* t) { if (b) why += (why.empty() ? "" : ", ") + std::string(t); };
            say(p.dead != r.dead, r.dead ? "died only in the game" : "died only in the simulation"); if (p.dead || r.dead) continue;
            say(p.mode != r.mode, "gamemode"); say(p.speed != r.speed, "speed"); say(p.flip != r.flip, "gravity"); say(p.mini != r.mini, "size"); say(p.left != r.left, "direction"); say(p.side != r.side, "rotation"); say(p.dash != r.dash, "dash");
            area |= (!g.dual && !(r.mode == sim::Mode::Cube || r.mode == sim::Mode::Robot) && p.ceilY < 1e8f && r.ceilY < 1e8f && (std::abs(p.floorY - r.floorY) > 1 || std::abs(p.ceilY - r.ceilY) > 1));
        }
        if (s.dual != g.dual) why += (why.empty() ? "" : ", ") + std::string("dual");
        bool off = !why.empty() || area || std::abs(e.dx[0]) > 1e-3 || std::abs(e.dy[0]) > 1e-3 || std::abs(e.dvy[0]) > 1.5e-3 || (g.dual && (std::abs(e.dy[1]) > 1e-3 || std::abs(e.dvy[1]) > 1.5e-3));
        if (why.empty() && !jump) for (int q = 0; q < (g.dual ? 2 : 1); q++) { // the same step: what it used up is known exactly
            auto &p = s.p[q], &r = g.p[q]; r.used = p.used; r.usedAt = p.usedAt; r.touch = p.touch; r.touchN = p.touchN; r.touchNow = p.touchNow; r.multiId = p.multiId; r.nextSpeed = p.nextSpeed; r.far = p.far; r.boxed = p.boxed;
        } else for (int q = 0; q < (g.dual ? 2 : 1); q++) guess(w, tr, i, q);
        g.pend = s.pend; g.nextWarp = s.nextWarp > 0 && g.warp != s.nextWarp ? s.nextWarp : -1; g.fired = s.fired;
        if (!off && !e.real) continue;
        if (!why.empty() || jump) { e.real = true; if (!e.by) e.by = closest(w, from.p[0]); if (e.what.empty()) e.what = why.empty() ? std::abs(e.dx[0]) > 0.5 || std::abs(e.dy[0]) > 0.5 || std::abs(e.dy[1]) > 0.5 ? "position" : "vertical speed" : why; else if (!why.empty()) e.what += ", " + why; }
        if (area && e.what.empty()) e.what = "flight area"; // taken over by every timing, see band()
        c.real += e.real; c.slips.push_back(std::move(e)); c.at[i] = uint32_t(c.slips.size());
    }
    return c;
}

Check settle(World& w, std::vector<State>& tr, std::vector<Event> const& ev, bool two, World const* old, int d0) {
    if (old && d0 < (1 << 30) && !tr.empty()) tr.resize(size_t(std::clamp<int64_t>(int64_t(d0) - tr.front().tick, 1, int64_t(tr.size()))));
    Check c = follow(w, tr, ev, two); if (!old) return c;
    std::unordered_map<uint32_t, sim::Obj const*> ghosts; for (auto& o : old->objs) if (o.flags & sim::kGhost) ghosts[o.id] = &o;
    if (!ghosts.empty()) for (auto& o : w.objs) if (auto g = ghosts.find(o.id); g != ghosts.end() && g->second->x == o.x && g->second->y == o.y && g->second->hw == o.hw && g->second->hh == o.hh && g->second->angle == o.angle) o.flags |= sim::kGhost;
    return c;
}

static bool bends(World const& w, State const& s) { return s.p[0].left || s.p[0].side || w.platformer || std::any_of(w.objs.begin(), w.objs.end(), [](sim::Obj const& o) { return o.kind == sim::Kind::Reverse || o.kind == sim::Kind::Rotate || o.kind == sim::Kind::TeleportTrigger || o.flags & sim::kReverse; }); }
std::pair<float, float> dirtyRange(World const& a, World const& b) {
    float l = 1e30f, h = -1e30f;
    std::unordered_map<uint32_t, sim::Obj const*> old;
    for (auto& o : a.objs) old[o.id] = &o;
    auto add = [&](World const& w, sim::Obj const& o) { float x, y; w.bounds(o, x, y); l = std::min(l, x); h = std::max(h, y); if (sim::byLine(o)) { l = -1e30f; h = 1e30f; } }; // passed at any height, in either direction
    auto more = [](World const& w, sim::Obj const& o) { return o.extra >= 0 && size_t(o.extra) < w.extras.size() ? w.extras[o.extra] : sim::Extra{}; };
    if (a.links != b.links || a.timed != b.timed) { l = -1e30f; h = 1e30f; }
    for (auto& o : b.objs) {
        auto it = old.find(o.id);
        if (it == old.end()) add(b, o);
        else { sim::Obj p = *it->second, q = o; bool moved = (p.track < 0) != (q.track < 0) || (p.track >= 0 && (a.tracks[p.track].off != b.tracks[q.track].off || a.tracks[p.track].turns != b.tracks[q.track].turns)); moved |= !(more(a, p) == more(b, q)); p.track = q.track = p.extra = q.extra = -1; p.flags &= ~sim::kGhost; q.flags &= ~sim::kGhost; /* learned by follow(), not an edit */ if (moved || !(p == q)) { add(a, *it->second); add(b, o); } old.erase(it); }
    }
    for (auto& [id, o] : old) add(a, *o);
    return {l, h};
}
std::pair<int, int> dirtyTicks(Report const& r, World const& a, World const& b) {
    auto [l, h] = dirtyRange(a, b); bool wind = !r.checkpoints.empty() && (bends(a, r.checkpoints[0]) || bends(b, r.checkpoints[0]));
    if (l > h) return {1 << 30, -1};
    int base = r.checkpoints.empty() ? 0 : r.checkpoints[0].tick, t0 = 1 << 30, t1 = -1; float room = wind ? 90 : 18, far = -1e30f; for (auto& p : r.path) far = std::max(far, p[0]);
    for (size_t i = 0; i < r.path.size(); i++) if (r.path[i][0] + room >= l && r.path[i][0] - room <= h) { t0 = std::min(t0, int(i) + base); t1 = int(i) + base; }
    // re-timed inputs that cross a speed portal can arrive early or late
    return t1 < 0 ? std::pair{wind || l > (r.path.empty() ? 0 : far) ? base + int(r.path.size()) - 1 : 1 << 30, 1 << 30} : std::pair{t0 - 26, t1 + 26};
}

bool winding(Level const& l) { return bends(l.world, l.start); }
int goalTick(Report const& r, Goal const& g, bool wind) {
    if (!wind) { for (size_t i = 0; i < r.path.size(); i++) if (r.path[i][0] >= g.x) return int(i); return -1; }
    double best = g.tolerance; int at = -1; // the closest point of the first visit
    for (size_t i = 0; i < r.path.size(); i++) { double d = std::hypot(r.path[i][0] - g.x, r.path[i][1] - g.y); if (d < best) { best = d; at = int(i); } else if (at >= 0 && d > g.tolerance) break; }
    return at;
}
int longestTo(Level const& lv, State const& from, Goal const& g) {
    auto& p = from.p[0]; double way = g.x - p.x;
    if (winding(lv)) { double l = 1e9, h = -1e9; for (auto& o : lv.world.objs) { l = std::min<double>(l, o.x); h = std::max<double>(h, o.x); } way = 4 * (std::abs(g.x - p.x) + std::abs(g.y - p.y)) + 2 * std::clamp(h - l, 0.0, 30000.0) + 600; } // room to go to the end and back
    return from.tick + int(std::clamp(way / 251.16 * 240 + 2, 1.0, 240.0 * 600));
}
// Beam searches. Full states exist only for the places being extended; how each was reached is a chain of small steps.
struct Hop { int parent; int tick; uint8_t act; bool finger; };
struct Spot { State s; int hop; short flips; float score; short gate = 0, missed = 0; uint32_t took = 0; };
// The portals between here and the goal. A level is meant to be played through them: flying past one is a way round, not a route.
// Those standing at about the same x are one gate, and any one of them will do.
struct Gates {
    struct Gate { float x0, x1; std::vector<sim::Obj const*> o; }; std::vector<Gate> v; World const& w;
    Gates(World const& world, double from, double to) : w(world) {
        std::vector<sim::Obj const*> all; for (auto& o : w.objs) switch (o.kind) { case sim::Kind::ModePortal: case sim::Kind::Gravity: case sim::Kind::Size: case sim::Kind::Speed: case sim::Kind::Dual: case sim::Kind::Teleport: if (o.x - o.hw > from + 15 && o.x + o.hw + 15 < to) all.push_back(&o); default:; }
        std::sort(all.begin(), all.end(), [](auto a, auto b) { return a->x < b->x; });
        for (auto o : all) { if (v.empty() || o->x > v.back().o[0]->x + 45) v.push_back({o->x - o->hw, o->x + o->hw, {}}); auto& g = v.back(); g.x0 = std::min(g.x0, o->x - o->hw); g.x1 = std::max(g.x1, o->x + o->hw); g.o.push_back(o); }
    }
    bool touches(State const& s, Gate const& g) const {
        for (auto o : g.o) { float x, y; if (!sim::whereIs(w, *o, s.tick, x, y)) return true; // switched off: nobody can take it
            for (int i = 0; i < (s.dual ? 2 : 1); i++) { double dx = s.p[i].x - x, dy = s.p[i].y - y, h = s.p[i].half(); if (o->angle != 0) { double c = std::cos(o->angle), n = std::sin(o->angle), u = dx * c + dy * n; dy = dy * c - dx * n; dx = u; h *= .5; } if (std::abs(dx) < o->hw + h && std::abs(dy) < o->hh + h) return true; } }
        return false;
    }
    template <class T> void see(State const& s, double before, T& t) const { // after every step
        if (size_t(t.gate) >= v.size()) return; double x = s.p[0].x; bool jump = x > before + 60;
        for (size_t i = size_t(t.gate); i < v.size() && i < size_t(t.gate) + 32 && v[i].x0 < x + 15; i++) if (!(t.took >> (i - size_t(t.gate)) & 1) && touches(s, v[i])) t.took |= 1u << (i - size_t(t.gate));
        while (size_t(t.gate) < v.size() && v[size_t(t.gate)].x1 + 15 < x) { t.missed += !(t.took & 1) && !jump; t.took >>= 1; t.gate++; } // a teleport may jump over some
    }
};
int portalsMissed(Level const& lv, std::vector<Event> const& ev, double toX) {
    State s = lv.start; Gates gates(lv.world, s.p[0].x, toX); if (gates.v.empty()) return 0; Spot t{}; size_t k = 0; int stop = s.tick + int(std::clamp((toX - s.p[0].x) / 251.16 * 240 + 2, 1.0, 240.0 * 600));
    while (k < ev.size() && ev[k].tick < s.tick) k++;
    while (!s.dead() && s.tick < stop && s.p[0].x < toX) { double x = s.p[0].x; while (k < ev.size() && ev[k].tick <= s.tick) press(s, lv.world, ev[k++], lv.twoPlayer); sim::step(s, lv.world); gates.see(s, x, t); }
    return t.missed;
}
static uint64_t cell(double v, double by, int bits) { return uint64_t(int64_t(std::floor(v / by)) & ((1 << bits) - 1)); }
static void narrow(std::vector<Spot>& v, int beam) { // the best half, the other half spread over the rest so a corridor is never lost
    if (int(v.size()) <= beam) return;
    std::vector<int> o(v.size()); for (size_t i = 0; i < o.size(); i++) o[i] = int(i);
    std::stable_sort(o.begin(), o.end(), [&](int a, int b) { return v[a].score < v[b].score; });
    for (int i = beam / 2, j = beam / 2; i < beam && j < int(o.size()); i++, j += std::max(1, (int(o.size()) - beam / 2) / (beam / 2))) o[i] = o[j];
    std::vector<Spot> k; k.reserve(beam); for (int i = 0; i < beam; i++) k.push_back(v[o[i]]); v = std::move(k);
}
// Levels that turn back, climb or can be walked both ways: nearest to the goal first, keeping one state per small cell.
static Route windingRoute(Level const& lv, State const& from, Goal const& g, int grain, int beam, Cancel const& c) {
    Route out; std::vector<Hop> hops{{-1, from.tick, 0, false}}; std::vector<Spot> cur{{from, 0, 0, 0}}, nxt; std::unordered_map<uint64_t, int> seen;
    int best = -1, ways = lv.world.platformer ? 6 : 2, end = longestTo(lv, from, g); double bestMiss = g.tolerance;
    // act: bit 0 toggles the jump button, act / 2 is the direction held from here on (0 none, 1 left, 2 right)
    auto act = [&](State& s, int a, std::vector<Event>* log) {
        int n = 0; auto& p = s.p[0]; auto put = [&](bool d, int b) { Event e{s.tick, d, false, 0, uint8_t(b)}; sim::press(s, lv.world, e, false); if (log) log->push_back(e); n++; };
        if (ways == 6) { bool l = a / 2 == 1, q = a / 2 == 2; if (p.holdL && !l) put(false, sim::kGoLeft); if (p.holdR && !q) put(false, sim::kGoRight); if (l && !p.holdL) put(true, sim::kGoLeft); if (q && !p.holdR) put(true, sim::kGoRight); }
        if (a % 2) put(!p.finger, sim::kJump);
        return n;
    };
    while (!cur.empty() && best < 0) {
        if (c && c()) return out;
        nxt.clear();
        for (auto& f : cur) for (int a = 0; a < ways; a++) {
            Spot n{f.s, 0, f.flips, 0}; auto& p = n.s.p[0]; n.flips += short(act(n.s, a, nullptr)); double miss = 1e9;
            for (int t = 0; t < grain && !n.s.dead(); t++) { sim::step(n.s, lv.world); out.simulated++; if (!n.s.dead()) miss = std::min(miss, std::hypot(p.x - g.x, p.y - g.y)); }
            if (n.s.dead() || n.s.tick > end) continue;
            Hop hop{f.hop, f.s.tick, uint8_t(a), false};
            if (miss < bestMiss) { bestMiss = miss; best = int(hops.size()); hops.push_back(hop); continue; }
            uint64_t k = cell(p.x, 6, 16) | cell(p.y, 6, 12) << 16 | cell(p.vy, 1.5, 6) << 28 | cell(p.xv, 1.5, 5) << 34 | uint64_t(p.mode) << 39 | uint64_t(p.speed) << 42 | uint64_t(p.flip) << 45 | uint64_t(p.mini) << 46 | uint64_t(p.ground) << 47 | uint64_t(p.hold) << 48 | uint64_t(p.left) << 49 | uint64_t(p.side) << 50 | uint64_t(p.robot < 1.5) << 51;
            k = (k ^ uint64_t(n.s.tick / 120) << 52) * 0x9E3779B97F4A7C15ull; // later on, moving parts may make the same place worth another visit
            if (!seen.try_emplace(k, 0).second) continue;
            n.score = float(std::hypot(p.x - g.x, p.y - g.y) + n.flips * 3); n.hop = int(hops.size()); hops.push_back(hop); nxt.push_back(n);
        }
        narrow(nxt, beam); std::swap(cur, nxt); if (hops.size() > 1500000) break;
    }
    if (best < 0) return out;
    out.miss = bestMiss; out.found = true; std::vector<int> way; for (int i = best; i > 0; i = hops[i].parent) way.push_back(i);
    State s = from; for (size_t i = way.size(); i--;) { while (s.tick < hops[way[i]].tick) sim::step(s, lv.world); act(s, hops[way[i]].act, &out.events); }
    return out;
}
Route findRoute(Level const& lv, State const& from, Goal const& g, int grain, int beam, Cancel const& c) {
    if (winding(lv)) return windingRoute(lv, from, g, grain, beam, c);
    Route out; std::vector<Hop> hops{{-1, from.tick, 0, false}}; std::vector<Spot> cur{{from, 0, 0, 0}}, nxt; std::unordered_map<uint64_t, int> seen; int best = -1, bestSkip = 0; double bestMiss = 1e9; Gates const gates(lv.world, from.p[0].x, g.x);
    auto key = [](sim::Player const& p) {
        return cell(p.y, 3, 12) | cell(p.vy * 1.8, 1, 7) << 12 | uint64_t(p.mode) << 19 | uint64_t(p.speed) << 22 | uint64_t(p.flip) << 25 | uint64_t(p.mini) << 26 | uint64_t(p.ground) << 27 | uint64_t(p.hold) << 28 | uint64_t(p.buffered) << 29 | uint64_t(p.robot < 1.5) << 30;
    };
    double missAt = 1e9;
    while (!cur.empty()) {
        if (c && c()) return out;
        seen.clear(); nxt.clear();
        for (auto& f : cur) for (int a = 0; a < 2; a++) {
            Spot n{f.s, 0, short(f.flips + a), 0, f.gate, f.missed, f.took}; State& s = n.s; Hop hop{f.hop, f.s.tick, uint8_t(a), !f.s.p[0].finger};
            if (a) sim::press(s, lv.world, hop.finger, false, false);
            for (int t = 0; t < grain && !s.dead() && s.p[0].x < g.x; t++) { double x = s.p[0].x; sim::step(s, lv.world); out.simulated++; gates.see(s, x, n); }
            if (s.dead()) continue;
            if (s.p[0].x >= g.x) {
                double off = std::abs(s.p[0].y - g.y), miss = off + n.flips * 0.05 + n.missed * 1e4 + (off > g.tolerance ? 1e8 : 0);
                if (miss < bestMiss) { bestMiss = miss; missAt = off; bestSkip = n.missed; best = int(hops.size()); hops.push_back(hop); }
                continue;
            }
            uint64_t k = key(s.p[0]); if (s.dual) k = k * 0x9E3779B97F4A7C15ull ^ key(s.p[1]);
            n.score = float(n.missed * 1e4 + n.flips * 12 + std::abs(s.p[0].y - g.y) * 0.05); n.hop = int(hops.size()); // the simplest routes, and those nearest the goal's height
            auto [it, fresh] = seen.try_emplace(k, int(nxt.size()));
            if (fresh) { hops.push_back(hop); nxt.push_back(n); } else if (auto& m = nxt[size_t(it->second)]; n.missed < m.missed || (n.missed == m.missed && n.flips < m.flips)) { hops.push_back(hop); nxt[it->second] = n; }
        }
        narrow(nxt, beam); std::swap(cur, nxt); if (hops.size() > 8000000) break;
    }
    if (best < 0) return out;
    out.miss = missAt; out.found = out.miss <= g.tolerance; out.missed = bestSkip;
    for (int i = best; i > 0; i = hops[i].parent) if (hops[i].act) out.events.push_back({hops[i].tick, hops[i].finger});
    std::reverse(out.events.begin(), out.events.end());
    return out;
}
std::vector<Event> centre(std::shared_ptr<Level const> lv, std::vector<Event> ev, Params p, Cancel const& c) {
    double far = -1; int skipped = 0; // moving a timing must not take the route off a portal
    for (int pass = 0; pass < 2; pass++) for (size_t i = 0; i < ev.size(); i++) {
        Analyzer a(lv, p, c); auto r = a.baseline(ev); if (far < 0 && !r.path.empty() && !winding(*lv)) { far = r.path.back()[0]; skipped = portalsMissed(*lv, ev, far); }
        if (c && c()) return ev;
        if (r.deathTick >= 0) return ev;
        auto w = a.window(r, int(i));
        if (w.main < 0 || w.open()) continue;
        int d = (w.parts[w.main].lo + w.parts[w.main].hi) / 2;
        // the later inputs may need re-timing, so only keep a move that survives unchanged
        for (; d; d += d > 0 ? -1 : 1) {
            auto t = ev; t[i].tick += d;
            bool clash = false; for (size_t k = 0; k < t.size(); k++) clash |= k != i && sameKey(t[k], t[i], lv->twoPlayer) && (k < i ? t[k].tick >= t[i].tick : t[k].tick <= t[i].tick);
            if (clash) continue;
            byTime(t, 0);
            Analyzer b(lv, p, c); auto q = b.baseline(t);
            if (q.deathTick < 0 && std::abs(q.path.back()[1] - r.path.back()[1]) < 60 && std::abs(q.path.back()[0] - r.path.back()[0]) < 60 && (far < 0 || portalsMissed(*lv, t, far) <= skipped)) { ev = t; break; }
        }
    }
    return ev;
}

std::vector<Advice> advise(std::shared_ptr<Level const> lv, Report const& r, int target, Params p, double x0, double x1, Cancel const& c) {
    std::vector<Advice> out;
    for (int i = 0; i < int(r.events.size()); i++) {
        auto const& w = r.windows[i];
        if (!w.analysed || w.main < 0 || w.open()) continue;
        size_t pi = r.events[i].tick - lv->start.tick;
        if (pi >= r.path.size() || r.path[pi][0] < x0 || r.path[pi][0] > x1) continue;
        int have = w.ticks(); if (have == target) continue;
        bool relax = have < target; Advice best; double cost = 1e9;
        for (uint32_t id : {w.killLo, w.killHi}) {
            if (!id || (id == w.killHi && id == w.killLo && best.input >= 0)) continue;
            size_t oi = 0; while (oi < lv->world.objs.size() && lv->world.objs[oi].id != id) oi++;
            if (oi == lv->world.objs.size()) continue;
            static constexpr int dirs[4][2] = {{0, 1}, {0, -1}, {1, 0}, {-1, 0}};
            for (auto& d : dirs) for (float m : {1.f, 2.f, 3.f, 5.f, 7.5f, 10.f, 15.f, 20.f, 30.f}) {
                if (c && c()) return out;
                if (m >= cost) break;
                auto l2 = std::make_shared<Level>(*lv); auto& o = l2->world.objs[oi]; o.x += d[0] * m; o.y += d[1] * m; l2->world.build();
                Analyzer a(l2, p, c); auto q = a.baseline(r.events);
                if (q.deathTick >= 0) continue;
                int n = a.window(q, i).ticks();
                if (relax ? n >= target : (n <= target && n > 0)) { best = {i, have, n, id, d[0] * m, d[1] * m, relax, {}}; cost = m; break; }
            }
        }
        if (best.input < 0) { best = {i, have, have, 0, 0, 0, relax, {}}; }
        char b[200];
        if (best.object) std::snprintf(b, sizeof b, "Input %d: %d -> %d ticks. Move object %u by %+g, %+g units.", i + 1, have, best.after, best.object, best.dx, best.dy);
        else std::snprintf(b, sizeof b, "Input %d: %d ticks. No single move of up to 1 block reaches %d.", i + 1, have, target);
        best.text = b; out.push_back(best);
    }
    return out;
}
Rows toRows(Report const& r, bool refined) {
    Rows out; int base = r.checkpoints.empty() ? 0 : r.checkpoints[0].tick;
    for (int i = 0; i < int(r.events.size()); i++) {
        auto const& w = r.windows[i];
        if (!w.analysed || w.main < 0 || w.open()) continue;
        out.rows.push_back({int(out.rows.size()) + 1, (r.events[i].tick - base + r.events[i].frac) / double(sim::kTps), refined ? w.width() : double(w.ticks())});
        out.event.push_back(i);
    }
    return out;
}
}
