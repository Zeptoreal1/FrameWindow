#pragma once
// Frame windows measured by the game itself: one input is moved a frame at a time, the game plays it, and either the player
// lives or not. No physics in here, only what to try next. The way of measuring (move one input earlier until it dies, then
// later; how many frames of living on count as a pass) is that of Auto Frame Window by Declan, MIT, see LICENSES.md.
// What is added: attempts begin at a checkpoint close by, an unmoved control attempt has to reproduce the run first, the
// inputs after the moved one may be re-timed the way a player would, and known windows only have their ends checked.
#include "analyzer.hpp"
#include <coroutine>
#include <cstring>
#include <exception>
#include <optional>
#include <set>
#include <utility>
namespace measure {
using analysis::Interval; using analysis::Window; using sim::Event;

// One attempt for the game to play.
struct Flight {
    bool start = false;             // from the start of the level, else from the checkpoint
    std::vector<Event> const* events = nullptr; int stop = 0; // alive before this tick is played: passed
    bool keep = false;              // put the checkpoint where it stops, in place of the old one
    bool settle = false;            // still in the air at the end: go on until it has landed
};
struct Landing { bool lived = false; int tick = 0; double off = 0; }; // tick: where it ended, off: furthest from the recorded path

// Small coroutines, so that the search reads from top to bottom while the game plays one attempt after the other.
struct Pilot { Flight flight; Landing landing; std::coroutine_handle<> waiting{}; };
struct Fly { Pilot& p; Flight f; bool await_ready() const noexcept { return false; } void await_suspend(std::coroutine_handle<> h) { p.flight = f; p.waiting = h; } Landing await_resume() const { return p.landing; } };
template <class T> struct [[nodiscard]] Task {
    struct promise_type {
        T value{}; std::coroutine_handle<> next{};
        Task get_return_object() { return Task(std::coroutine_handle<promise_type>::from_promise(*this)); } std::suspend_always initial_suspend() noexcept { return {}; }
        struct Final { bool await_ready() noexcept { return false; } std::coroutine_handle<> await_suspend(std::coroutine_handle<promise_type> h) noexcept { auto n = h.promise().next; return n ? n : std::noop_coroutine(); } void await_resume() noexcept {} };
        Final final_suspend() noexcept { return {}; } void return_value(T v) { value = std::move(v); } void unhandled_exception() { std::terminate(); }
    };
    std::coroutine_handle<promise_type> h; explicit Task(std::coroutine_handle<promise_type> x) : h(x) {} Task(Task&& o) noexcept : h(std::exchange(o.h, {})) {} Task(Task const&) = delete; ~Task() { if (h) h.destroy(); }
    bool await_ready() const noexcept { return false; } std::coroutine_handle<> await_suspend(std::coroutine_handle<> c) noexcept { h.promise().next = c; return h; } T await_resume() { return std::move(h.promise().value); }
};

struct Settings {
    int maxShift = 24, tail = 60, follow = 2; // follow: inputs after the moved one that have to be got through too
    int least = 90, most = 480;               // ticks to live on, at least and at most
    int adjust = 5, tries = 24, quick = 8;    // re-timed attempts per timing: if it is expected to work, and if not
    int enough = 20;                          // a window this wide is not followed any further, unless it was expected to be wider; 0: always
    int split = 0;                            // > 0: ends measured inside a frame, by halving so many times
    bool two = false;                         // a two player level
};
// Works out, without the game, how to go on after input i was moved by d. Empty: no idea.
using Planner = std::function<std::vector<Event>(int i, int d)>;

class Measurer {
public:
    // `known`: windows worked out before, one per input or none at all. `end`: the last tick the run is alive. `dashes`: ticks where a checkpoint would lose something.
    Measurer(std::vector<Event> ev, std::vector<Window> known, int end, Settings s, Planner plan = {}, std::function<bool(int)> awkward = {})
        : E(std::move(ev)), W(std::move(known)), S(s), m_end(end), m_plan(std::move(plan)), m_awkward(std::move(awkward)), m_root(all()) { W.resize(E.size()); m_root.h.resume(); }
    Measurer(Measurer const&) = delete;
    bool finished() const { return m_root.h.done(); }
    Flight const& flight() const { return P.flight; }
    void report(Landing l) { attempts++; P.landing = l; std::exchange(P.waiting, {}).resume(); }
    std::vector<Event> const& events() const { return E; }
    std::vector<Window> const& windows() const { return W; } // measured ones have `real` set
    int done() const { return m_at; } int total() const { return int(E.size()); }
    int attempts = 0, measured = 0, unsteady = 0; // unsteady: inputs whose control attempt did not play out like the run
private:
    std::vector<Event> E; std::vector<Window> W; Settings S; int m_end; Planner m_plan; std::function<bool(int)> m_awkward; Pilot P; int m_at = 0, m_cp = -1, m_checked = -1;
    std::vector<Event> m_events, m_best; // the attempt being played, and the last re-timing that worked
    int m_bestShift = 0;
    static double when(Event const& e) { return e.tick + e.frac; }
    bool same(Event const& a, Event const& b) const { return a.button == b.button && (!S.two || a.p2 == b.p2); }
    int limit(int i, double d) const {
        int last = std::min(int(E.size()) - 1, i + S.follow), t = E[i].tick + std::max(0, int(std::ceil(d)));
        return std::min(m_end, std::clamp(E[last].tick + S.tail, t + S.least, t + S.most));
    }
    // Input i at another time; later ones of its button make room.
    std::vector<Event> moved(std::vector<Event> v, int i, double d) const {
        double t = when(v[i]) + d; v[i].tick = int(std::floor(t + 1e-9)); v[i].frac = std::max(0.0, t - v[i].tick); if (v[i].frac < 1e-6) v[i].frac = 0;
        double last = when(v[i]); for (size_t j = size_t(i) + 1; j < v.size(); j++) if (same(v[j], v[i])) { if (when(v[j]) > last + 1e-9) break; v[j].tick = int(std::floor(last)) + 1; v[j].frac = 0; last = v[j].tick; }
        return v;
    }
    bool valid(std::vector<Event> const& v, int i) const { // the inputs after i keep their order and stay behind what has been played
        double last[2][8]; for (auto& q : last) for (double& x : q) x = -1e9;
        for (int j = std::max(0, i - 8); j < int(v.size()) && j <= i + 8; j++) { if (v[j].tick <= m_cp) { if (j >= i) return false; } double& l = last[S.two && v[j].p2][v[j].button & 7]; if (when(v[j]) <= l + 1e-9) return false; l = when(v[j]); }
        return true;
    }
    static std::vector<Event> sorted(std::vector<Event> v) { std::stable_sort(v.begin(), v.end(), [](Event const& a, Event const& b) { return when(a) < when(b); }); return v; }
    Fly play(std::vector<Event> const& v, int stop, bool settle = true) { m_events = sorted(v); return {P, {m_cp < 0, &m_events, stop, false, settle}}; }

    // Does input i survive being moved by d? `hope`: it is expected to.
    Task<bool> works(int i, double d, bool hope) {
        auto raw = moved(E, i, d); if (!valid(raw, i)) co_return false; int stop = limit(i, d);
        std::set<std::vector<double>> seen; auto fresh = [&](std::vector<Event> const& v) { std::vector<double> k; for (int j = i; j < int(v.size()) && j <= i + 8; j++) k.push_back(when(v[j])); return seen.insert(k).second; };
        fresh(raw); auto l = co_await play(raw, stop); if (l.lived) { m_best = raw; m_bestShift = int(d); co_return true; }
        std::vector<Event> base = raw; int far = l.tick, left = hope ? S.tries : S.quick; int first = i + 1; while (first < int(E.size()) && E[first].tick <= E[i].tick) first++;
        if (first >= int(E.size()) || l.tick <= std::max(raw[i].tick, E[i].tick) + 1) co_return false; // dead before anything else could be done
        // First what is most likely to save it: what saved the timing before, the next input moved along (a hold keeps its length), and what the simulation says.
        std::vector<std::vector<Event>> ideas; double const far0 = std::max<double>(S.adjust, std::abs(d)); auto fair = [&](std::vector<Event> const& v) { for (int j = first; j < int(v.size()) && j <= i + 8; j++) if (std::abs(when(v[j]) - when(raw[j])) > far0 + 1e-6 && std::abs(when(v[j]) - when(E[j])) > far0 + 1e-6) return false; return true; }; // nobody re-times by more than this
        if (m_best.size() == E.size() && m_bestShift * d > 0) { auto v = m_best; v[i] = raw[i]; ideas.push_back(v); }
        { auto v = raw; for (size_t j = size_t(first); j < E.size() && j < size_t(first) + 1; j++) v[j] = moved(E, int(j), d)[j]; ideas.push_back(v); }
        if (m_plan && d == std::floor(d) && left > 0) if (auto v = m_plan(i, int(d)); v.size() == E.size() && std::equal(v.begin(), v.end(), E.begin(), [&](Event const& x, Event const& y) { return x.down == y.down && same(x, y); })) ideas.push_back(v);
        for (auto& v : ideas) { if (left <= 0 || !valid(v, i) || !fair(v) || !fresh(v)) continue; left--; l = co_await play(v, stop); if (l.lived) { m_best = v; m_bestShift = int(d); co_return true; } if (l.tick > far + 2) far = l.tick, base = v; }
        // Then the inputs before the place where it dies, the latest first, a little each way. Whatever gets further is kept and built on.
        for (bool on = true; on && left > 0;) {
            on = false;
            for (int a = 1; a <= S.adjust && !on && left > 0; a++) for (int j = std::min(int(E.size()) - 1, i + 3); j >= first && !on && left > 0; j--) if (base[j].tick <= far) for (int by : {a, -a}) {
                auto v = base; v[j].tick += by; v[j].frac = 0; if (!valid(v, i) || !fair(v) || !fresh(v)) continue;
                left--; l = co_await play(v, stop); if (l.lived) { m_best = v; m_bestShift = int(d); co_return true; } if (l.tick > far + 2) { far = l.tick; base = v; on = true; break; } if (left <= 0) break;
            }
        }
        co_return false;
    }
    // The furthest timing on one side (way: -1 or 1) that still works. `guess`: where the end is thought to be.
    Task<int> side(int i, int way, int most, std::optional<int> guess, int wide) { // wide: far enough
        m_best.clear(); int good = 0;
        if (guess && *guess > 0) {
            int g = std::min(*guess, most); // the known end first, with some of what lies before it
            bool ok = true; int step = g <= 4 ? 1 : 3; for (int d = step; ok && d < g; d += step) { if (!co_await works(i, way * d, true)) ok = false; else good = d; }
            if (ok && co_await works(i, way * g, true)) good = g;
        }
        if (guess && good < std::min(*guess, most)) { int from = good; good = 0; for (int d = 1; d <= from; d++) { if (!co_await works(i, way * d, true)) co_return good; good = d; } } // it is not like that: one by one
        while (good < most && good < wide) { if (!co_await works(i, way * (good + 1), !guess || good + 1 <= *guess)) break; good++; }
        co_return good;
    }
    Task<bool> approach(int want) { // gets the checkpoint to tick `want`
        while (m_awkward && want > 0 && m_awkward(want)) want--; if (want <= 0) { m_cp = -1; m_checked = -1; co_return true; }
        if (m_cp >= 0 && want <= m_cp) co_return true;
        for (int go = 0; go < 2; go++) { bool start = go || m_cp < 0; m_events = E; auto l = co_await Fly{P, {start, &m_events, want, true, false}}; if (l.lived) { m_cp = l.tick; m_checked = -1; co_return true; } if (start) break; }
        m_cp = -1; m_checked = -1; co_return false;
    }
    Task<bool> steady(int i) { // the run, unmoved, from the checkpoint: has to go the way it went
        int stop = limit(i, S.maxShift); if (m_checked >= stop) co_return true; auto l = co_await play(E, stop, false); if (!l.lived || l.off > 0.5) co_return false; m_checked = stop; co_return true;
    }
    Task<int> all() {
        int lost = 0; for (int i = 0; i < int(E.size()); m_at = ++i) {
            auto& e = E[i]; if (e.tick >= m_end || lost >= 8) break; Window known = W[i]; if (known.ended || (i + 1 < int(E.size()) && m_end <= E[i + 1].tick)) { W[i].ended = W[i].analysed = true; continue; } // the run stops before its next input: nothing says which timing would have worked
            int want = e.tick - S.maxShift - 3;
            bool ok = false; if (want - m_cp > 40 || m_cp < 0) { if (!co_await approach(want)) { unsteady++; lost++; continue; } }
            ok = co_await steady(i);
            for (int back : {30, 120}) { if (ok) break; m_cp = -1; if (!co_await approach(want - back)) break; ok = co_await steady(i); }
            if (!ok) { m_cp = -1; m_checked = -1; unsteady++; lost++; continue; } // the game itself does not repeat this part: the earlier number stays
            lost = 0; int lo = S.maxShift, hi = S.maxShift; for (int j = i - 1; j >= 0; j--) if (same(E[j], e)) { lo = std::min(lo, e.tick - E[j].tick - 1); break; }
            lo = std::max(0, std::min(lo, e.tick - std::max(0, m_cp + 1)));
            std::optional<int> a, b; if (known.analysed && known.main >= 0 && !known.suspect) { auto& m = known.parts[known.main]; a = std::max(0, -int(std::ceil(m.rlo - (m.fine ? 1e-6 : 0) + (m.fine ? 0 : 0.5) - 1e-9))); b = std::max(0, int(std::floor(m.rhi + (m.fine ? 1e-6 : 0) - (m.fine ? 0 : 0.5) + 1e-9))); if (!m.fine) a = -m.lo, b = m.hi; }
            int wide = S.enough > 0 ? S.enough : 1 << 20; int down = co_await side(i, -1, lo, a, wide); auto saved = m_best; int savedShift = m_bestShift; int up = co_await side(i, 1, hi, b, std::max(3, wide - 1 - down));
            Interval in{-down, up, -down - .5, up + .5};
            if (S.split > 0) { // inside the frame on either side of each end
                double g[2] = {double(up), double(-down)}; for (int k = 0; k < 2; k++) { int way = k ? -1 : 1; if (k) m_best = saved, m_bestShift = savedShift; if ((k ? down >= std::min(lo, wide) : up >= std::min(hi, std::max(3, wide - 1 - down)))) continue; double good = g[k], bad = good + way; for (int q = 0; q < S.split; q++) { double m = (good + bad) / 2; ((co_await works(i, m, false)) ? good : bad) = m; } g[k] = (good + bad) / 2; }
                in.rlo = g[1]; in.rhi = g[0]; in.fine = true;
            } else if (a && *a == down && !known.parts[known.main].fine) in.rlo = known.parts[known.main].rlo;
            if (S.split <= 0 && b && *b == up && !known.parts[known.main].fine) in.rhi = known.parts[known.main].rhi;
            Window w = known; w.parts.clear(); w.main = 0; bool agrees = a && b && *a == down && *b == up;
            if (agrees) { w.parts = known.parts; w.main = known.main; w.parts[w.main] = in; } else { w.parts.push_back(in); w.killLo = w.killHi = 0; }
            w.capLo = down >= std::min(lo, wide); w.capHi = up >= std::min(hi, std::max(3, wide - 1 - down)); w.incomplete = w.suspect = w.ended = false; w.parted = 0; w.analysed = w.precise = w.real = true; W[i] = w; measured++;
        }
        m_at = int(E.size()); co_return 0;
    }
    Task<int> m_root; // last: it begins to run once everything above is there
};

// Measuring takes minutes, so what comes out is kept in a file. `keyOf` says which run on which level it belongs to.
inline uint64_t keyOf(std::vector<Event> const& ev, sim::World const& w) {
    uint64_t h = 1469598103934665603ull; auto put = [&](uint64_t v) { for (int i = 0; i < 8; i++) h = (h ^ (v >> i * 8 & 255)) * 1099511628211ull; }; auto num = [&](double v) { put(uint64_t(int64_t(std::llround(v * 100)))); };
    for (auto& e : ev) { put(uint64_t(e.tick) << 8 | e.down | e.p2 << 1 | e.button << 2); num(e.frac); } put(w.objs.size()); for (auto& o : w.objs) { put(uint64_t(o.kind) << 8 | o.sub); num(o.x); num(o.y); num(o.hw); num(o.hh); } return h; // not the ids: they change every time the level is opened
}
inline std::vector<uint8_t> save(uint64_t key, std::vector<Window> const& w) {
    std::vector<uint8_t> o{'H', 'L', 'W', '1'}; auto raw = [&](auto v) { auto p = reinterpret_cast<uint8_t const*>(&v); o.insert(o.end(), p, p + sizeof v); }; raw(key); raw(uint32_t(w.size()));
    for (auto& x : w) { bool ok = x.real && x.main >= 0; auto in = ok ? x.parts[x.main] : Interval{}; raw(uint8_t(ok | x.capLo << 1 | x.capHi << 2 | in.fine << 3)); raw(int16_t(in.lo)); raw(int16_t(in.hi)); raw(float(in.rlo)); raw(float(in.rhi)); } return o;
}
inline bool load(std::vector<uint8_t> const& d, uint64_t key, size_t inputs, std::vector<Window>& w) {
    size_t at = 4; if (d.size() != 16 + inputs * 13 || std::memcmp(d.data(), "HLW1", 4)) return false; auto raw = [&](auto& v) { std::memcpy(&v, d.data() + at, sizeof v); at += sizeof v; }; uint64_t k; uint32_t n; raw(k); raw(n); if (k != key || n != inputs) return false; w.assign(n, {});
    for (auto& x : w) { uint8_t f; int16_t lo, hi; float a, b; raw(f); raw(lo); raw(hi); raw(a); raw(b); if (!(f & 1)) continue; if (lo > 0 || hi < 0 || !(a <= b) || b - a > 1000) return w.clear(), false; x.parts = {{lo, hi, a, b, bool(f & 8)}}; x.main = 0; x.capLo = f & 2; x.capHi = f & 4; x.real = x.analysed = x.precise = true; } return true;
}
// Puts what the game said in the place of what was worked out.
inline void apply(std::vector<Window>& to, std::vector<Window> const& from) {
    if (to.size() != from.size()) return; for (size_t i = 0; i < to.size(); i++) if (auto& r = from[i]; r.real && r.main >= 0) { auto& w = to[i]; bool same = w.main >= 0 && w.parts[w.main].lo == r.parts[r.main].lo && w.parts[w.main].hi == r.parts[r.main].hi; auto keep = w; w = r; w.from = keep.from; w.to = keep.to; w.xl = keep.xl; w.xh = keep.xh; if (same) { w.killLo = keep.killLo; w.killHi = keep.killHi; if (r.parts.size() == 1 && keep.parts.size() > 1) { w.parts = keep.parts; w.main = keep.main; w.parts[w.main] = r.parts[r.main]; } } }
}
}
