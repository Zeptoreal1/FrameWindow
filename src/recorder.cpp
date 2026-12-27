#include "recorder.hpp"
#include <Geode/modify/GJBaseGameLayer.hpp>
#include <Geode/modify/PlayerObject.hpp>
using namespace geode::prelude;
Recorder& Recorder::get() { static Recorder r; return r; }
static bool holds(PlayerObject* p, int button = sim::kJump) { if (!p) return false; auto h = p->m_holdingButtons.find(button + 1); return h != p->m_holdingButtons.end() && h->second; }
static constexpr size_t kTraceBytes = 72u << 20; // recorded states kept for the analysis; a longer run is simulated instead
static constexpr size_t kTraceTicks = kTraceBytes / sizeof(sim::State);

// What the game still remembers of a press, which is not the same as the button being down.
static uint8_t pressed(PlayerObject* a, PlayerObject* b) { return uint8_t(a->m_jumpBuffered | a->m_stateRingJump << 1 | (b ? b->m_jumpBuffered << 2 | b->m_stateRingJump << 3 : 0)); }

void Recorder::begin(GJBaseGameLayer* l, RunPlan p) {
    m_layer = l; m_plan = std::move(p); m_best.clear(); m_run.clear(); m_movable.clear(); done = tookOver = false; drift = {}; m_scan = 0;
    m_run.take.events.reserve(8192); m_press.clear();
    float ticks = std::clamp(l->m_levelLength / 300.f * 240 * 1.1f, 240.f * 20, 240.f * 600); // sized once from the level's length, so nothing has to grow in the middle of a run
    m_run.take.fixes.reserve(size_t(ticks) / macro::kSampleEvery * (l->m_levelSettings && l->m_levelSettings->m_twoPlayerMode ? 2 : 1) + 8192); m_press.reserve(size_t(ticks));
    if (m_plan.trace) {
        if (!m_run.trace || m_run.trace.use_count() > 1) m_run.trace = std::make_shared<std::vector<sim::State>>();
        m_run.trace->reserve(std::min(size_t(ticks), kTraceTicks));
        auto& s = Session::get(); for (size_t i = 0; i < s.source.size(); i++) if (s.source[i]->m_groupCount > 0) m_movable.push_back({s.base.world.objs[i].x, uint32_t(i)}); std::sort(m_movable.begin(), m_movable.end());
    } else m_run.trace.reset();
    m_count = 0; m_next = m_nextFix = 0; m_halfOpen = m_dead = m_fixNext = m_between = m_wasPaused = false; m_owed = {}; m_given = 0; m_sync = true; m_early.reset(); m_dx = 0; m_loose = false; m_scale = 1; m_raw = 0; m_run.take.seed = m_seed;
}
void Recorder::reseeded() { if (wantSeed) GameToolbox::fast_srand(wantSeed); m_seed = GameToolbox::getfast_srand(); }
void Recorder::paused() { early(); if (m_layer) m_wasPaused = m_between = true; }
sim::State Recorder::state(GJBaseGameLayer* l, int k) const {
    sim::State st; st.tick = k; st.warp = std::clamp(l->m_gameState.m_timeWarp, 0.1f, 1.f); st.dual = l->m_gameState.m_isDualMode; st.p[0] = readPlayer(l->m_player1, l, k); if (st.dual && l->m_player2) st.p[1] = readPlayer(l->m_player2, l, k); return st;
}
void Recorder::early() { if (m_layer && m_plan.trace && m_run.trace && !m_early && !m_dead && !done && m_layer->m_player1 && !m_layer->m_player1->m_isDead) m_early = state(m_layer, m_count); }
macro::Fix Recorder::fix(PlayerObject* p, bool p2, int tick) const {
    auto s = readPlayer(p, m_layer, tick); macro::Fix f; f.tick = tick; f.p2 = p2; f.x = p->m_position.x; f.y = p->m_position.y; f.vy = p->m_yVelocity; f.rot = p->getRotation(); f.xv = float(s.xv); f.state = macro::stateOf(int(s.mode), s.speed, s.flip, s.mini, s.left, s.side, s.dash); return f;
}
void Recorder::restarted() {
    if (!m_layer) return;
    if (m_plan.record && m_run.take.length > m_best.take.length) std::swap(m_run, m_best); // the longest attempt survives a death
    if (m_plan.trace && !m_run.trace) { m_run.trace = std::make_shared<std::vector<sim::State>>(); if (m_best.trace) m_run.trace->reserve(m_best.trace->capacity()); }
    m_press.clear(); m_run.clear(); m_count = 0; m_next = m_nextFix = 0; m_halfOpen = m_dead = m_fixNext = m_between = m_wasPaused = done = false; m_owed = {}; m_given = 0; m_sync = true; m_early.reset(); m_dx = 0; drift = {}; m_run.take.seed = m_seed;
}
void Recorder::restored(int t) {
    if (!m_layer) return;
    m_run.take.rewind(t); if (m_run.trace && m_run.trace->size() > size_t(t)) m_run.trace->resize(t);
    std::erase_if(m_run.exits, [t](auto& e) { return e.tick >= t; }); std::erase_if(m_run.timed, [t](auto& e) { return e.tick >= t; });
    for (auto& tr : m_run.tracks) { while (!tr.turns.empty() && tr.turns.back().tick >= t) tr.turns.pop_back(); if (t <= tr.start) { tr.start = t; tr.off.clear(); } else if (tr.off.size() > size_t(t - tr.start)) tr.off.resize(t - tr.start); }
    m_count = t; m_next = macro::firstAt(m_plan.events, t); m_nextFix = std::lower_bound(m_plan.fixes.begin(), m_plan.fixes.end(), t, [](auto& f, int v) { return f.tick < v; }) - m_plan.fixes.begin();
    m_halfOpen = m_dead = m_fixNext = m_between = m_wasPaused = done = false; m_owed = {}; m_given = 0; m_sync = true; m_early.reset(); m_dx = 0;
}
size_t Recorder::memory() const {
    size_t n = 0; for (auto r : {&m_run, &m_best}) { n += r->take.events.capacity() * sizeof(sim::Event) + r->take.fixes.capacity() * sizeof(macro::Fix); if (r->trace) n += r->trace->size() * sizeof(sim::State); for (auto& t : r->tracks) n += t.off.capacity() * 8 + t.turns.capacity() * sizeof(sim::Turn); } return n;
}
void Recorder::send(GJBaseGameLayer* l, bool down, bool p2, double frac, int button) { m_call = true; m_callFrac = frac; l->handleButton(down, button + 1, !p2); m_call = false; }
void Recorder::letGo(GJBaseGameLayer* l) { for (int q = 0; q < 2; q++) for (int b = 0; b < 3; b++) if (auto p = q ? l->m_player2 : l->m_player1; p && macro::held(m_plan.events, m_next, q, b) && holds(p, b)) send(l, false, q, 0, b); }
void Recorder::ended(GJBaseGameLayer* l) { letGo(l); done = true; }
// Compares the player with the recording. Small differences are drift and are cancelled before they can add up. Anything
// larger is a different run: that is reported with its place, never forced back, so a macro that fails is seen to fail.
void Recorder::correct(int k) {
    for (; m_nextFix < m_plan.fixes.size() && m_plan.fixes[m_nextFix].tick <= k; m_nextFix++) {
        auto& f = m_plan.fixes[m_nextFix]; auto p = f.p2 ? m_layer->m_player2 : m_layer->m_player1; if (f.tick != k || !p) continue;
        auto now = fix(p, f.p2, k); float d = std::max(std::abs(now.x - f.x), std::abs(now.y - f.y)); auto state = macro::stateDiff(now.state, f.state); bool dense = f.state & 1;
        if (d > (dense ? 4.f : 15.f) || !state.empty()) { if (!drift.lost()) { drift.tick = k; drift.off = d; drift.state = state; drift.percent = m_plan.percent ? m_plan.percent() : 0; } continue; }
        bool x = d > 1e-4f, v = std::abs(p->m_yVelocity - f.vy) > 1e-6, h = dense && std::abs(now.xv - f.xv) > 1e-5f; if (!x && !v && !h) continue; // already exact: nothing is touched
        drift.corrected++; drift.worst = std::max(drift.worst, d);
        if (x) { p->setPosition(CCPoint{f.x, f.y}); p->m_position = CCPoint{f.x, f.y}; } if (v) p->m_yVelocity = f.vy; if (h) p->m_platformerXVelocity = f.xv;
    }
}

void Recorder::onTick(GJBaseGameLayer* l, float dt, bool half) {
    if (l != m_layer || done || !l->m_player1) return;
    if (dt <= 0) { m_between = true; return; } // nothing moves in this one (after a pause or a respawn), so it is not part of the run
    auto p1 = l->m_player1, p2 = l->m_player2; bool two = Session::get().base.twoPlayer;
    if (p1->m_isDead) { // ticks keep coming while the death effect plays; they are not part of the run
        if (!m_dead) { m_dead = true; if (m_run.trace && !m_run.trace->empty() && !m_run.trace->back().dead()) { auto d = m_run.trace->back(); d.tick++; d.p[0].x = p1->getPositionX(); d.p[0].y = p1->getPositionY(); d.p[0].dead = true; m_run.trace->push_back(d); } if (feedingOnly()) done = true; }
        return;
    }
    if (m_halfOpen) { m_halfOpen = false; return; } // second half of a tick ("click between steps")
    if (!m_sync && m_raw > 1e-3 && m_raw < 1e3 && std::abs(m_raw - 1) > 0.02) m_scale = std::clamp(m_scale * m_raw, 1e-3, 1e3);
    m_given = 0; m_halfOpen = half; m_full = float(dt * 60 * (half ? 2 : 1) * m_scale); m_prog = m_raw = 0; m_moved2 = false;
    m_between = false; if (m_plan.length && feeding(m_count) && m_count >= m_plan.length + (m_plan.complete ? 480 : 0)) return ended(l); // the recording is over; a completed one gets time to reach the game's own ending
    int k = m_count++; bool feed = feeding(k);
    double x = p1->m_position.x; m_dx = k && !m_sync ? x - m_x0 : 0; m_x0 = x;
    if (feed && !m_loose) correct(k);
    m_now[0] = fix(p1, false, k); if (two && p2) m_now[1] = fix(p2, true, k);
    if (m_plan.record && (m_fixNext || k % macro::kSampleEvery == 0)) { m_fixNext = false; m_run.take.fixes.push_back(m_now[0]); if (two && p2) m_run.take.fixes.push_back(m_now[1]); }
    uint8_t press = pressed(p1, p2), before = m_sync && size_t(k) < m_press.size() ? m_press[k] : press;
    if (!m_sync || size_t(k) >= m_press.size()) { m_press.resize(k); m_press.push_back(press); }
    if (m_plan.trace && m_run.trace) capture(l, k, before);
    if (m_plan.feed && m_plan.record && k == m_plan.from) { tookOver = true; for (int q = 0; q < (two ? 2 : 1); q++) for (int b = 0; b < 3; b++) if (holds(q ? p2 : p1, b)) send(l, false, q, 0, b); }
    if (m_wasPaused) { // pausing lifts the buttons without the game reporting it as an input
        m_wasPaused = false; if (m_plan.record && !feed) for (int q = 0; q < (two && p2 ? 2 : 1); q++) for (int b = 0; b < 3; b++) if (m_run.take.held(q, b) && !holds(q ? p2 : p1, b)) { m_run.take.input(k, false, q, 0, b); m_fixNext = true; }
    }
    if (m_sync || (m_plan.record && k == m_plan.to)) { // after a respawn, or when the macro takes the controls back
        if (feed) {
            m_next = macro::firstAt(m_plan.events, k); for (int q = 0; q < (two && p2 ? 2 : 1); q++) for (int b = 0; b < 3; b++) if (bool want = macro::held(m_plan.events, m_next, q, b); want != holds(q ? p2 : p1, b)) send(l, want, q, 0, b);
        } else if (m_plan.record) {
            // A respawn arms the jump again if the button is down, even when that press was already used up. A replay only
            // has presses, so the button is pressed again here and the run and its macro go on from the same state.
            for (int q = 0; q < (two && p2 ? 2 : 1); q++) {
                bool now = holds(q ? p2 : p1), was = m_run.take.held(q), changed = (press ^ before) >> (q * 2) & 3;
                if (was && (!now || changed)) send(l, false, q);
                if (now && (!was || changed)) send(l, true, q);
                for (int b = 1; b < 3; b++) if (bool have = holds(q ? p2 : p1, b); have != m_run.take.held(q, b)) send(l, have, q, 0, b);
            }
        }
        m_sync = false;
    }
    if (feed) while (m_next < m_plan.events.size() && (m_plan.events[m_next].tick < k || (m_plan.events[m_next].tick == k && m_plan.events[m_next].frac <= 0))) { auto e = m_plan.events[m_next++]; send(l, e.down, e.p2, e.frac, e.button); }
    m_run.take.length = m_count;
}
// The state as it was before this tick's inputs. Which buttons are down comes from the inputs themselves.
void Recorder::capture(GJBaseGameLayer* l, int k, uint8_t press) {
    auto& tr = *m_run.trace; if (tr.size() >= kTraceTicks || tr.size() != size_t(k)) { m_run.trace.reset(); m_run.tracks.clear(); m_run.trackOf.clear(); return; } // too long: Analyse simulates it instead
    auto& s = Session::get(); sim::State st = m_early ? *m_early : state(l, k); m_early.reset();
    auto& ev = m_plan.record ? m_run.take.events : m_plan.events; size_t n = m_plan.record ? ev.size() : m_next; bool have[2] = {};
    st.p[0].finger = st.p[1].finger = false; st.dualY = (st.p[0].floorY + st.p[0].ceilY) / 2;
    for (size_t i = n; i--;) { auto& e = ev[i]; if (e.tick >= k || e.button != sim::kJump || have[e.p2]) continue; have[e.p2] = true; if (!s.base.twoPlayer) { st.p[0].finger = st.p[1].finger = e.down; break; } st.p[e.p2].finger = e.down; if (have[0] && have[1]) break; }
    if (m_sync) for (int q = 0; q < 2; q++) { st.p[q].hold = press >> (q * 2) & 1; st.p[q].buffered = press >> (q * 2 + 1) & 1; } // from before the respawn
    for (auto& p : st.p) if (!p.finger) p.hold = p.buffered = false;
    tr.push_back(st); if (!m_movable.empty()) movers(k, float(st.p[0].x));
}
static bool alike(sim::Shape const& a, sim::Shape const& b) { return a.sub == b.sub && std::abs(a.hw - b.hw) < 0.01f && std::abs(a.hh - b.hh) < 0.01f && std::abs(a.angle - b.angle) < 1e-4f && std::abs(a.radius - b.radius) < 0.01f; }
void Recorder::movers(int k, float px) {
    auto& s = Session::get(); auto& R = m_run;
    auto look = [&](size_t i) {
        auto o = s.source[i]; auto it = R.trackOf.find(i); float x = float(o->getPositionX()); bool near = std::abs(x - px) <= 800; if (!near && it == R.trackOf.end()) return;
        auto& b = s.base.world.objs[i]; float dx = 0, dy = 0; auto shape = b.shape(); if (o->m_isGroupDisabled) dy = 1e5f; else { float cx, cy; shape = readShape(o, b.kind, cx, cy); dx = cx - b.x; dy = cy - b.y; }
        if (it == R.trackOf.end()) { if (std::abs(dx) < 0.01f && std::abs(dy) < 0.01f && alike(shape, b.shape())) return; it = R.trackOf.emplace(i, int(R.tracks.size())).first; R.tracks.push_back({k, {}}); }
        auto& t = R.tracks[it->second]; int want = k - t.start; if (int(t.off.size()) > want) return; if (!near && dy < 5e4f) return;
        if (dy < 5e4f && !alike(shape, t.turns.empty() ? b.shape() : t.turns.back().to)) t.turns.push_back({k, shape});
        while (int(t.off.size()) < want) t.off.push_back(t.off.empty() ? std::array<float, 2>{dx, dy} : t.off.back()); t.off.push_back({dx, dy});
    };
    // Everything placed near the player is checked every tick; the rest of the level, which might be flying in, a slice at a time.
    auto a = std::lower_bound(m_movable.begin(), m_movable.end(), std::pair{px - 800, 0u}), b = std::upper_bound(a, m_movable.end(), std::pair{px + 800, ~0u}); for (auto i = a; i != b; ++i) look(i->second);
    for (auto& [i, t] : R.trackOf) look(i); // already known, so nothing is inserted here
    for (size_t n = std::min(m_movable.size(), m_movable.size() / 16 + 1); n--;) { if (m_scan >= m_movable.size()) m_scan = 0; look(m_movable[m_scan++].second); }
}
// The tick an input that arrives now belongs to, and how far into it.
std::pair<int, double> Recorder::moment(GJBaseGameLayer* l) const {
    if (m_between) return {m_count, m_call ? m_callFrac : 0}; // between two ticks it counts for the next one
    // with click-between-frames the player is already part of the way through the tick: that distance is the exact time
    double frac = m_call ? m_callFrac : 0; if (!m_call && m_prog > 0.002 && m_prog < 0.998) frac = m_prog; else if (!m_call && m_dx > 0.01 && l->m_player1) frac = std::clamp((l->m_player1->m_position.x - m_x0) / m_dx, 0.0, 0.999);
    return {m_count - 1, frac < 0.002 ? 0 : frac};
}
void Recorder::note(int k, double frac, bool down, bool p2, int button) {
    if (!m_run.take.input(k, down, p2, frac, button - 1)) return;
    auto& f = m_run.take.fixes; if (k < m_count) { bool two = Session::get().base.twoPlayer; if (f.empty() || f.back().tick != k) { f.push_back(m_now[0]); if (two) f.push_back(m_now[1]); } } m_fixNext = true;
}
void Recorder::onButton(GJBaseGameLayer* l, bool down, int button, bool p1, std::function<void()> const& game) {
    if (l != m_layer || button < 1 || button > 3 || done) return game();
    auto [k, frac] = moment(l); bool feed = k >= 0 && feeding(k);
    if (!m_call && feed) return; // the macro has the controls
    bool keep = m_plan.record && k >= 0 && !m_dead; if (keep && m_between) early();
    bool in = m_inside; m_got = false; m_inside = true; game(); m_inside = in; if (l != m_layer) return;
    int at = slot(down, !p1, button); uint16_t it = uint16_t(1 << at); if (m_got) { m_given |= it; m_owed[at] = 0; }
    if (!m_got && m_hears) {
        if (m_given & it) return; // the game takes the same press or release only once in a step
        if (!m_call) { m_owed[at]++; return; } // held back by another mod: it counts when the player gets it, if ever
        auto p = !p1 && Session::get().base.twoPlayer ? l->m_player2 : l->m_player1; if (!p || p->m_isDead) return; m_owed[at]++; m_given |= it;
        m_inside = true; for (auto q : {p, !Session::get().base.twoPlayer && l->m_gameState.m_isDualMode ? l->m_player2 : nullptr}) if (q) down ? q->pushButton(PlayerButton(button)) : q->releaseButton(PlayerButton(button)); m_inside = in; // the macro's inputs are exact already: no other mod may move them
    }
    if (keep) note(k, frac, down, !p1, button);
}
bool Recorder::onPlayer(PlayerObject* p, bool down, int button) {
    auto l = m_layer; if (!l || done || button < 1 || button > 3 || (p != l->m_player1 && p != l->m_player2)) return true;
    if (m_inside) { m_got = m_hears = true; return true; }
    bool p2 = p == l->m_player2 && Session::get().base.twoPlayer; if (p == l->m_player2 && !p2) return true; // follows the first player
    int at = slot(down, p2, button); if (!m_owed[at]) return true; // the game's own doing, not an input
    m_owed[at]--; auto [k, frac] = moment(l); if (k < 0 || m_dead) return true;
    if (feeding(k)) return false; // the macro has made this input already, at its own time
    if (m_plan.record) { if (m_between) early(); note(k, frac, down, p2, button); }
    return true;
}
void Recorder::onMove(PlayerObject* p, float dt, Mover const& move) {
    auto l = m_layer; if (!l || done || m_dead || m_between || m_full <= 0 || m_count < 1 || (p != l->m_player1 && p != l->m_player2)) return move(p, dt);
    if (p == l->m_player2) { if (m_moved2) m_moved2 = false; else move(p, dt); return; } // already went along with the first player
    double w = dt / m_full; m_raw += w; if (w < 1e-4 || w > 1.02) w = 1; double to = m_prog + w; int k = m_count - 1;
    auto due = [&] { return feeding(k) && m_next < m_plan.events.size() && m_plan.events[m_next].tick == k && m_plan.events[m_next].frac < to - 1e-4; };
    if (!due()) { move(p, dt); m_prog = to; return; }
    auto q = l->m_gameState.m_isDualMode ? l->m_player2 : nullptr;
    while (due()) {
        double f = std::max(m_prog, m_plan.events[m_next].frac);
        if (f - m_prog > 1e-4) {
            float part = float(dt * (f - m_prog) / w); m_prog = f;
            for (auto o : {p, q}) if (o && !o->m_isDead) { move(o, part); if (o == q) m_moved2 = true; l->checkCollisions(o, 0.f, true); o->updateRotation(part); o->resetCollisionLog(false); }
        }
        auto e = m_plan.events[m_next++]; send(l, e.down, e.p2, e.frac, e.button);
    }
    if (float rest = float(dt * (to - m_prog) / w); rest > 0) for (auto o : {p, q}) if (o && !o->m_isDead && (o == p || m_moved2)) move(o, rest);
    m_prog = to;
}
void Recorder::onTeleport(GJBaseGameLayer* l, TeleportPortalObject* o, PlayerObject* p, CCPoint was) {
    if (l != m_layer || done || m_dead || !o || !p || m_count < 1 || !(o->m_orangePortal || o->m_targetGroupID > 0)) return;
    auto at = p->getPosition(); int k = m_count - 1; bool p2 = p == l->m_player2; auto g = o->m_orangePortal ? nullptr : l->getGroup(o->m_targetGroupID);
    if (g && g->count() > 1) { // one of several exits, drawn at random
        if (feeding(k)) { for (auto& c : m_plan.picks) if (std::abs(c.tick - k) <= 1 && c.p2 == p2) { if (std::abs(c.x - at.x) > 0.01f || std::abs(c.y - at.y) > 0.01f) { at = CCPoint{c.x, c.y}; p->setPosition(at); p->m_position = at; } break; } }
        if (m_plan.record) m_run.take.picks.push_back({k, p2, at.x, at.y});
    }
    if (!m_run.trace) return;
    sim::Exit e{uint32_t(o->m_uniqueID), k, at.x, at.y}; if (o->m_saveOffset) { auto c = o->getRealPosition(); e.x += c.x - was.x; e.y += c.y - was.y; } m_run.exits.push_back(e);
}
void Recorder::onSpawn(GJBaseGameLayer* l, GameObject* o) {
    if (l != m_layer || done || m_dead || m_count < 1 || !m_run.trace || !o || o->m_isGroupDisabled) return;
    switch (o->m_objectID) { case 2066: case 1917: case 2900: case 3022: case 1935: m_run.timed.push_back({m_prog > 0 ? m_count : m_count - 1, uint32_t(o->m_uniqueID)}); default: break; }
}
bool Recorder::finish(Run& out) {
    if (!m_layer) return false; bool rec = m_plan.record; m_layer = nullptr;
    if (rec && m_best.take.length > m_run.take.length) std::swap(m_run, m_best);
    if (!rec) m_run.take.events = m_plan.events;
    bool ok = m_run.take.length >= 10 && !m_run.take.events.empty(); out = std::move(m_run); m_run = {}; m_best = {}; return ok;
}
class $modify(NPPlayer, PlayerObject) {
    // The game lets go of everything when it pauses and again when it resumes. While a macro plays, it holds the buttons.
    void releaseAllButtons() { if (!Recorder::get().drives(this)) PlayerObject::releaseAllButtons(); }
    bool pushButton(PlayerButton b) { return Recorder::get().onPlayer(this, true, int(b)) && PlayerObject::pushButton(b); }
    bool releaseButton(PlayerButton b) { return Recorder::get().onPlayer(this, false, int(b)) && PlayerObject::releaseButton(b); }
    // Closest to the game's own function, so that a mod that splits steps for clicks between frames is seen doing it.
    static void onModify(auto& self) { (void)self.setHookPriorityPre("PlayerObject::update", Priority::Last); }
    void update(float dt) { if (!Recorder::get().active()) return PlayerObject::update(dt); Recorder::get().onMove(this, dt, [](PlayerObject* p, float d) { static_cast<NPPlayer*>(p)->PlayerObject::update(d); }); }
};
class $modify(GJBaseGameLayer) {
    void processCommands(float dt, bool half, bool last) { Recorder::get().onTick(this, dt, half); GJBaseGameLayer::processCommands(dt, half, last); }
    // Before every other mod, so that an input one of them holds back is known about.
    static void onModify(auto& self) { (void)self.setHookPriorityPre("GJBaseGameLayer::handleButton", Priority::First); }
    void handleButton(bool down, int button, bool p1) { Recorder::get().onButton(this, down, button, p1, [&] { GJBaseGameLayer::handleButton(down, button, p1); }); }
    void teleportPlayer(TeleportPortalObject* o, PlayerObject* p) {
        if (!Recorder::get().active()) return GJBaseGameLayer::teleportPlayer(o, p);
        auto q = p ? p : m_player1; CCPoint was = q->getPosition(); GJBaseGameLayer::teleportPlayer(o, p); Recorder::get().onTeleport(this, o, q, was);
    }
    void spawnObject(GameObject* o, double delay, std::vector<int> const& keys) { if (Recorder::get().active()) Recorder::get().onSpawn(this, o); GJBaseGameLayer::spawnObject(o, delay, keys); }
};
