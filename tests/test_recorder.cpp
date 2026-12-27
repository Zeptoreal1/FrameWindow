// Runs the mod's real recorder (src/recorder.cpp) inside a small stand-in game that ticks, queues touches, kills, respawns
// at checkpoints and moves objects. The stand-in's physics is core/sim.cpp; the real game is not involved.
#include "../core/measure.hpp"
#include <map>
#include <memory>
#include <random>
namespace stand { // before the mod's own names, some of which are the same
#include "levels.hpp"
#include "measured.hpp"
}
#include "../src/recorder.cpp"
#include <cstdio>
#include <random>
using sim::World; using sim::State; using sim::Event; using sim::Obj; using sim::step; using sim::press;
static int fails = 0, checks = 0;
#define CHECK(c, ...) do { checks++; if (!(c)) { if (fails++ < 20) { std::printf("FAIL line %d %s  ", __LINE__, #c); std::printf(__VA_ARGS__); std::puts(""); } } } while (0)
Session& Session::get() { static Session s; return s; }
struct Game;
static Game* game;
struct Game : Hooked_GJBaseGameLayer {
    World w; State s, first; NPPlayer a, b; std::vector<std::pair<bool, int>> queue; bool halves = false; struct Cp { State s; int tick; }; std::vector<Cp> cps; std::vector<double> ys; bool finger = false; int blocked = 0; std::vector<GameObject> things;
    Game(World const& x, State const& f) : w(x), s(f), first(f) { game = this; m_player1 = &a; m_player2 = &b; onInput = [this](bool d, int b) { presses++; if (hold && b == 1) { held.push_back({d, ticksRun + hold}); return; } d ? a.pushButton(PlayerButton(b)) : a.releaseButton(PlayerButton(b)); }; a.onPush = [this](bool d, int b) { apply(d, b); }; a.onLift = [this](int b) { apply(false, b); }; a.onUpdate = [this](float dt) { if (!s.dead()) { pull(); int t = s.tick; double part = dt / .25; if (part > .9999) part = 1; step(s, w, part); s.tick = t; } sync(); }; sync(); }
    void sync() { a.m_position = {float(s.p[0].x), float(s.p[0].y)}; a.m_yVelocity = s.p[0].vy; a.m_platformerXVelocity = s.p[0].xv; a.m_isDead = s.dead(); a.m_jumpBuffered = s.p[0].hold; a.m_stateRingJump = s.p[0].buffered; m_gameState.m_isDualMode = s.dual; m_gameState.m_levelTime = s.tick / 240.; }
    void pull() { if (std::abs(s.p[0].y - a.m_position.y) > 1e-3) { s.p[0].y = a.m_position.y; } s.p[0].vy = a.m_yVelocity; s.p[0].xv = a.m_platformerXVelocity; if (std::abs(s.p[0].x - a.m_position.x) > 1e-3) s.p[0].x = a.m_position.x; }
    void touch(bool d, int b = 1) { if (b == 1) finger = d; queue.push_back({d, b}); } // reaches handleButton at the next tick, as in the game
    void apply(bool d, int b) { pull(); a.m_holdingButtons[b] = d; press(s, w, d, false, false, b - 1); sync(); }
    void still() { this->processCommands(0, false, true); pull(); flush(); sync(); } // a step in which nothing moves, as after a pause or a respawn
    void flush() { auto q = std::move(queue); queue.clear(); for (auto [d, b] : q) { int was = presses; this->handleButton(d, b, true); blocked += was == presses; } }
    void pause() { Recorder::get().paused(); flush(); a.releaseAllButtons(); finger = false; sync(); a.releaseAllButtons(); for (int i = 0; i < 2; i++) still(); } // PlayLayer::pauseGame, then resume
    void half(bool h, double part) { this->processCommands(float(part / 240 * unit), h, false); pull(); flush(); if (!s.dead()) { // clicks between frames, as such a mod makes them: the player's step is split and the input falls in the middle
            double done = 0; for (auto [f, b] : inside) { if (f > done) { a.update(float(part * .25 * (f - done))); done = f; } int was = presses; this->handleButton(finger = !finger, b, true); blocked += was == presses; } inside.clear();
            while (!held.empty() && held[0].second <= ticksRun) { bool d = held[0].first; held.erase(held.begin()); d ? a.pushButton(PlayerButton::Jump) : a.releaseButton(PlayerButton::Jump); } a.update(float(part * .25 * (1 - done))); if (!h) s.tick++; } sync(); }
    std::vector<std::pair<double, int>> inside; int hold = 0, ticksRun = 0; std::vector<std::pair<bool, int>> held; // hold: another mod keeps every input back for so many ticks and then presses the player itself
    double unit = 1; int presses = 0; bool between = false;
    void tick() { ticksRun++; if (halves) { half(true, .5); if (between) { between = false; touch(!finger); } half(false, .5); } else half(false, 1); }
    void restart() { s = first; a.m_holdingButtons.clear(); if (finger) queue.push_back({true, 1}); sync(); GameToolbox::fast_srand(++clock); Recorder::get().reseeded(); Recorder::get().restarted(); } uint64_t clock = 1000;
    void checkpoint() { cps.push_back({s, Recorder::get().ticks()}); }
    void respawn() { if (cps.empty()) return restart(); bool ring = s.p[0].buffered; s = cps.back().s; auto& p = s.p[0]; a.m_holdingButtons[1] = p.finger = p.hold = finger; p.buffered = ring && finger; sync(); /* as PlayLayer::loadFromCheckpoint: the finger decides, whatever the checkpoint held */ Recorder::get().restored(cps.back().tick); }
};
sim::Shape readShape(GameObject* o, sim::Kind, float& x, float& y) { x = o->r.getMidX(); y = o->r.getMidY(); return {o->r.w / 2, o->r.h / 2, o->turn, 0, 0}; }
sim::Player readPlayer(PlayerObject*, GJBaseGameLayer*, int) { return game->s.p[0]; }

static State replay(World const& w, State s, std::vector<Event> const& ev, int until, std::vector<std::array<double, 2>>* path = nullptr, bool halves = false) {
    if (halves) { size_t k = 0; while (s.tick < until && !s.dead()) { if (path) path->push_back({s.p[0].x, s.p[0].y}); int t = s.tick; for (int h = 0; h < 2 && !s.dead(); h++) { while (k < ev.size() && ev[k].tick <= t && ev[k].frac < (h + 1) * .5 - .01) press(s, w, ev[k++].down, false, false); step(s, w, .5); } s.tick = t + 1; } return s; }
    size_t k = 0; while (s.tick < until && !s.dead()) { if (path) path->push_back({s.p[0].x, s.p[0].y}); double done = 0; int t = s.tick; while (k < ev.size() && ev[k].tick <= t) { double f = ev[k].frac; if (f > done) { step(s, w, f - done); done = f; } press(s, w, ev[k].down, false, false); k++; } if (done > 0) { step(s, w, 1 - done); s.tick = t + 1; } else step(s, w); } return s;
}
int main() {
    std::mt19937 g(11); auto& rec = Recorder::get(); World w; for (int k = 0; k < 60; k++) { Obj o; o.id = k + 1; o.kind = sim::Kind::Hazard; o.x = 400 + 170 * k; o.y = 12; o.hw = 3; o.hh = 6; w.objs.push_back(o); } w.build(); State first; first.p[0].y = 15;
    int finished = 0, between = 0, deaths = 0, placed = 0, runs = 0, pauses = 0; Run last; State lastEnd;
    for (int round = 0; round < 60; round++) { // practice: random play, rapid checkpoints and removals, many deaths
        Game G(w, first); bool sub = round % 3 == 2; G.halves = sub; G.clock = 5000 + round; G.restart(); RunPlan p; p.record = true; rec.begin(&G, p); int guard = 0; if (round % 5 == 4) G.touch(true);
        while (G.s.tick < 3000 && guard++ < 200000) {
            if (g() % 15 == 0) G.touch(!G.finger); if (sub && g() % 25 == 0) G.between = true; if (!G.s.dead() && (g() % 9 == 0 || (G.s.tick > 500 && G.s.tick < 540))) { G.checkpoint(); placed++; } if (g() % 40 == 0 && G.cps.size() > 1) G.cps.pop_back();
            if (round % 2 && g() % 60 == 0 && !G.s.dead()) { G.pause(); pauses++; } if (g() % 50 == 0) G.still();
            G.tick(); if (G.s.dead()) { deaths++; for (int i = g() % 5; i--;) G.tick(); for (int i = g() % 8; i-- && G.cps.size() > 1;) G.cps.pop_back(); G.respawn(); G.still(); }
        }
        Run r; int end = G.s.tick; bool ok = rec.finish(r); CHECK(ok && r.take.length == end, "round %d length %d of %d", round, r.take.length, end); std::vector<std::array<double, 2>> path; auto q = replay(w, first, r.take.events, end, &path, sub); if (sub) for (auto& e : r.take.events) { CHECK(e.frac == 0 || std::abs(e.frac - .5) < .02, "time inside the tick %.3f", e.frac); between += e.frac > 0; }
        CHECK(!q.dead() && std::abs(q.p[0].y - G.s.p[0].y) < 0.01, "round %d: replay %s at %d, y %.3f vs %.3f", round, q.dead() ? "died" : "differs", q.tick, q.p[0].y, G.s.p[0].y); runs++;
        CHECK(r.trace && int(r.trace->size()) == end, "round %d trace %zu of %d", round, r.trace ? r.trace->size() : 0, end); if (r.trace) for (size_t i = 0; i < std::min(path.size(), r.trace->size()); i++) { auto& t = (*r.trace)[i]; CHECK(t.tick == int(i) && std::abs(t.p[0].y - path[i][1]) < 0.01, "round %d trace tick %zu", round, i); if (std::abs(t.p[0].y - path[i][1]) > 0.01) break; }
        finished += end >= 3000; if (!sub && end >= 3000) { last = std::move(r); lastEnd = G.s; } // some get stuck behind a checkpoint nothing survives
    }
    CHECK(finished >= 10 && last.take.length >= 3000, "only %d runs reached the end", finished);
    std::printf("practice: %d runs, %d to the end, %d checkpoints, %d deaths, %d pauses, %d inputs caught mid-tick; %d problems\n", runs, finished, placed, deaths, pauses, between, fails);
    { // playback: the macro drives, the finger is ignored, drift is cancelled
        for (bool nudge : {false, true}) { Game G(w, first); RunPlan p; p.feed = true; p.events = last.take.events; p.fixes = last.take.fixes; rec.begin(&G, p); int until = last.take.events.back().tick + 1; double worst = 0; while (G.s.tick < until && !G.s.dead()) { if (g() % 10 == 0) G.touch(!G.finger); if (nudge && G.s.tick % 200 == 100 && !G.s.p[0].ground) G.s.p[0].y += 0.4, G.sync(); G.tick(); } worst = std::abs(G.s.p[0].y - replay(w, first, last.take.events, until).p[0].y); CHECK(!G.s.dead() && worst < 0.05, "playback%s ends %.3f off%s", nudge ? " with drift" : "", worst, G.s.dead() ? ", dead" : ""); rec.stop(); }
    }
    { // clicks at any moment inside a tick, recorded with such a mod and played back without it: ship, wave and cube
        long ticks = 0; int runs = 0, inputs = 0; double worst = 0, early = 0; int lostEarly = 0;
        for (int round = 0; round < 60; round++) {
            World e; for (int k = 0; k < 40; k++) { Obj o; o.id = k + 1; o.kind = sim::Kind::Orb; o.sub = k % 6; o.x = 300 + 110 * k; o.y = 60 + 25 * int(g() % 9); o.hw = o.hh = 18; e.objs.push_back(o); } e.build(); State f0 = first; auto& p0 = f0.p[0]; p0.mode = round % 3 == 0 ? sim::Mode::Ship : round % 3 == 1 ? sim::Mode::Wave : sim::Mode::Cube; if (round % 3 < 2) { p0.y = 165; p0.floorY = 0; p0.ceilY = 330; }
            Game G(e, f0); G.halves = round % 2; G.unit = round % 5 == 4 ? 4 : 1; RunPlan p; p.record = true; rec.begin(&G, p); std::vector<State> was; while (G.s.tick < 1500 && !G.s.dead()) { was.push_back(G.s); if (G.s.tick > 5 && g() % 9 == 0) { double f = (1 + g() % 98) / 100.; G.inside.push_back({f, 1}); if (g() % 4 == 0 && f < .7) G.inside.push_back({f + .2, 1}); } G.tick(); } int end = G.s.tick; Run r; rec.finish(r); inputs += int(r.take.events.size()); int in = 0; for (auto& v : r.take.events) in += v.frac > 0; CHECK(in == int(r.take.events.size()), "%d of %zu inside a tick", in, r.take.events.size());
            RunPlan q; q.feed = true; q.trace = false; q.events = r.take.events; q.length = r.take.length; // no position notes: the inputs alone have to do it
            Game H(e, f0); H.halves = G.halves; H.unit = G.unit; rec.begin(&H, q); while (!rec.done && !H.s.dead() && H.s.tick < end) { double d = std::max(std::abs(H.s.p[0].y - was[H.s.tick].p[0].y), std::abs(H.s.p[0].x - was[H.s.tick].p[0].x)); worst = std::max(worst, d); ticks++; H.tick(); } rec.stop();
            auto old = q; for (auto& v : old.events) v.frac = 0; Game O(e, f0); O.halves = G.halves; O.unit = G.unit; rec.begin(&O, old); double off = 0; while (!rec.done && !O.s.dead() && O.s.tick < end) { off = std::max(off, std::abs(O.s.p[0].y - was[O.s.tick].p[0].y)); O.tick(); } rec.stop(); early = std::max(early, off); lostEarly += off > 1; runs++;
        }
        CHECK(worst < .05, "worst %.4f", worst); std::printf("clicks inside a tick: %d runs, %d inputs, %ld ticks played back from the inputs alone, worst %.4f units off; pressing at the start of the tick instead, as before: %d runs leave the recording by over a unit, worst %.0f\n", runs, inputs, ticks, worst, lostEarly, early);
    }
    { // a teleport with several exits: the recording notes the one that was taken, and playback goes there whatever the game draws
        World e; e.build(); GameObject x1, x2; TeleportPortalObject o; o.m_uniqueID = 7; o.m_targetGroupID = 3; std::vector<std::array<double, 2>> path[2]; macro::Take take; bool one = false;
        for (int run = 0; run < 4; run++) {
            Game G(e, first); G.groups[3].v = {&x1, &x2}; if (run == 3) G.groups[3].v = {&x1}; G.onTeleport = [&](TeleportPortalObject*, PlayerObject* p) { G.pull(); G.s.p[0].x += 100; G.s.p[0].y = (run + one) % 2 ? 300 : 200; G.s.p[0].ground = G.s.p[0].standing = false; G.sync(); };
            RunPlan p; if (run == 0 || run == 3) p.record = true; else { p.feed = true; p.length = take.length; p.picks = take.picks; } rec.begin(&G, p); one = false;
            for (int t = 0; t < 400; t++) { if (t == 100 || t == 200) { G.half(false, .5); G.teleportPlayer(&o, &G.a); G.pull(); one = !one; G.s.tick = t + 1; continue; } if (run == 0) path[0].push_back({G.s.p[0].x, G.s.p[0].y}); if (run == 1 || run == 2) path[1].push_back({G.s.p[0].x, G.s.p[0].y}); G.tick(); }
            Run r; if (run == 0) { rec.finish(r); take = r.take; CHECK(take.picks.size() == 2 && take.picks[0].tick == 100 && r.exits.size() == 2 && r.exits[0].id == 7, "%zu exits noted", take.picks.size()); } else if (run == 3) { rec.finish(r); CHECK(r.take.picks.empty() && r.exits.size() == 2, "a single exit needs no note"); } else { double d = 0; for (size_t i = 0; i < path[1].size(); i++) d = std::max(d, std::abs(path[1][i][1] - path[0][i][1])); CHECK(d < .01, "run %d took another exit: %.1f off", run, d); path[1].clear(); rec.stop(); }
        }
    }
    { // the same macro twenty times in a row in one level, with pauses, still steps, touches, manual resets and different frame rates
        // Every tick's full state is compared with the state recorded at that tick; the first difference would be named.
        auto same = [&](State const& x, State const& y) { return x.p[0].x == y.p[0].x && x.p[0].y == y.p[0].y && x.p[0].vy == y.p[0].vy && x.p[0].mode == y.p[0].mode && x.p[0].flip == y.p[0].flip && x.p[0].speed == y.p[0].speed && x.p[0].hold == y.p[0].hold && x.p[0].ground == y.p[0].ground; };
        auto keep = last.trace; Game G(w, first); RunPlan p; p.feed = true; p.trace = false; p.events = last.take.events; p.fixes = last.take.fixes; p.length = last.take.length; p.seed = last.take.seed; rec.wantSeed = p.seed; long ticks = 0; int stopped = 0;
        for (int n = 0; n < 20; n++) {
            G.queue.clear(); G.finger = false; G.restart(); rec.begin(&G, p); int differs = -1, resets = n % 4 == 3 ? 2 : 0; double fps = n % 3 == 0 ? 90 : n % 3 == 1 ? 37 : 240, owed = 0;
            for (int frame = 0; frame < 100000 && !rec.done; frame++) {
                owed += 240 / fps * (g() % 40 == 0 ? 6 : 1); if (g() % 6 == 0) G.touch(!G.finger); if (g() % 50 == 0) G.pause(); if (g() % 30 == 0) G.still();
                if (resets && G.s.tick > 700) { resets--; G.queue.clear(); G.finger = false; G.restart(); }
                for (; owed >= 1 && !rec.done; owed--) { int t = G.s.tick; if (differs < 0 && t < int(keep->size()) && !same(G.s, (*keep)[t])) differs = t; G.tick(); ticks++; if (G.s.dead()) break; } if (G.s.dead()) break;
            }
            CHECK(differs < 0, "playback %d leaves the recording at tick %d", n, differs); CHECK(rec.done && !G.s.dead(), "playback %d did not end", n); CHECK(!rec.drift.lost() && rec.drift.corrected == 0, "playback %d: %d corrections although nothing drifted", n, rec.drift.corrected); CHECK(!G.a.m_holdingButtons[1] , "playback %d ends with the button held", n); CHECK(GameToolbox::seed == last.take.seed, "random seed"); stopped += rec.done;
            bool was = G.presses; int before = G.presses; (void)was; G.touch(true); G.tick(); CHECK(G.presses == before + 1, "after the end the player has the controls"); rec.stop();
        }
        rec.wantSeed = 0; std::printf("20 playbacks in a row at 90, 37 and 240 frames a second with lag spikes, pauses and resets: %ld ticks compared, %d ended by themselves\n", ticks, stopped);
    }
    { // something in the level changed: reported once with its place, and not forced back
        Game G(w, first); RunPlan p; p.feed = true; p.trace = false; p.events = last.take.events; p.fixes = last.take.fixes; p.length = last.take.length; p.percent = [&] { return G.s.p[0].x / 100; }; rec.begin(&G, p); int at = -1; while (!rec.done && !G.s.dead()) { if (at < 0 && G.s.tick >= 801) { at = G.s.tick; G.s.p[0].y += 30; G.s.p[0].ground = G.s.p[0].standing = false; G.sync(); } G.tick(); }
        CHECK(rec.drift.lost() && rec.drift.tick >= at && rec.drift.tick <= at + 4 && rec.drift.off > 20 && rec.drift.percent > 0, "divergence at %d reported as %d, %.1f off", at, rec.drift.tick, rec.drift.off); rec.stop();
        Game H(w, first); rec.begin(&H, p); while (!rec.done && !H.s.dead()) { if (H.s.tick == 801) { H.s.p[0].speed = 3; } H.tick(); } CHECK(rec.drift.lost() && rec.drift.state == "speed" && rec.drift.tick <= 804, "speed change reported as '%s' at %d", rec.drift.state.c_str(), rec.drift.tick); rec.stop();
    }
    { // another mod holds inputs back and presses the player later: the recording has the moment the player got them, and playback is not disturbed by such a mod
        int n = 0; double worst = 0; for (int round = 0; round < 40; round++) {
            Game G(w, first); G.hold = round % 7; G.halves = false; RunPlan p; p.record = true; rec.begin(&G, p); G.a.pushButton(PlayerButton::Jump); G.a.releaseButton(PlayerButton::Jump); G.s = first; G.sync(); std::vector<double> ys; while (G.s.tick < 900 && !G.s.dead()) { if (G.s.tick > 5 && g() % 14 == 0) G.touch(!G.finger); ys.push_back(G.s.p[0].y); G.tick(); } int end = G.s.tick; Run r; rec.finish(r); std::vector<std::array<double, 2>> path; if (G.hold && round > 7) { replay(w, first, r.take.events, end, &path); for (size_t i = 0; i < std::min(ys.size(), path.size()); i++) worst = std::max(worst, std::abs(ys[i] - path[i][1])); }
            Game H(w, first); H.hold = (round + 3) % 7; RunPlan q; q.feed = true; q.trace = false; q.events = r.take.events; q.length = r.take.length; rec.begin(&H, q); while (!rec.done && !H.s.dead() && H.s.tick < int(ys.size())) { if (round > 7) worst = std::max(worst, std::abs(H.s.p[0].y - ys[H.s.tick])); H.tick(); } rec.stop(); n += int(r.take.events.size());
        }
        CHECK(n > 300 && worst < .01, "%d inputs, %.3f off", n, worst); std::printf("behind an input buffer: %d inputs, worst %.4f units off\n", n, worst);
    }
    { // a pause in the middle of a hold ends the hold in the recording too
        World e; e.build(); Game G(e, first); RunPlan p; p.record = true; rec.begin(&G, p); for (int t = 0; t < 300; t++) { if (t == 100) G.touch(true); if (t == 150) G.pause(); G.tick(); } Run r; rec.finish(r); std::vector<Event> want{{100, true}, {150, false}}; CHECK(r.take.events == want && r.take.length == 300, "%zu inputs, length %d", r.take.events.size(), r.take.length); auto q = replay(e, first, r.take.events, 300); CHECK(q.p[0].y == G.s.p[0].y, "pause mid-hold: %f vs %f", q.p[0].y, G.s.p[0].y);
    }
    { // platformer: left, right and jump, recorded in practice with deaths and played back
        World e; e.platformer = true; for (int k = 0; k < 14; k++) { Obj o; o.id = k + 1; o.kind = k % 3 == 2 ? sim::Kind::Hazard : sim::Kind::Solid; o.x = 260 + 150 * k; o.y = k % 3 == 2 ? 12 : 15; o.hw = k % 3 == 2 ? 3 : 15; o.hh = k % 3 == 2 ? 6 : 15; e.objs.push_back(o); } e.build(); int dead = 0, buttons[3] = {}; long n = 0;
        for (int round = 0; round < 20; round++) {
            Game G(e, first); bool d[4] = {}; RunPlan p; p.record = true; rec.begin(&G, p); int guard = 0; while (G.s.tick < 2400 && guard++ < 60000) {
                if (g() % 40 == 0) { int b = 1 + g() % 3; if (b == 3 && !d[3] && d[2]) G.touch(d[2] = false, 2); G.touch(d[b] = !d[b], b); } if (g() % 30 == 0 && !G.s.dead()) G.checkpoint(); if (g() % 300 == 0 && !G.s.dead()) { G.pause(); d[1] = d[2] = d[3] = false; } G.tick();
                if (G.s.dead()) { dead++; if (G.cps.size() > 1) G.cps.pop_back(); G.queue.clear(); auto was = G.a.m_holdingButtons; G.respawn(); for (int b : {2, 3}) press(G.s, e, false, false, false, b - 1); for (int b : {2, 3}) if (was[b]) press(G.s, e, true, false, false, b - 1); G.sync(); }
            }
            Run r; rec.finish(r); for (auto& v : r.take.events) buttons[v.button]++; RunPlan q; q.feed = true; q.trace = false; q.events = r.take.events; q.fixes = r.take.fixes; q.length = r.take.length; Game H(e, first); rec.begin(&H, q); while (!rec.done && !H.s.dead()) { H.tick(); n++; } CHECK(rec.done && !rec.drift.lost(), "platformer %d: lost at %d (%.2f off) of %d", round, rec.drift.tick, rec.drift.off, r.take.length); CHECK(!H.a.m_holdingButtons[1] && !H.a.m_holdingButtons[2] && !H.a.m_holdingButtons[3], "buttons left held"); rec.stop();
        }
        CHECK(buttons[0] && buttons[1] && buttons[2], "every button used"); std::printf("platformer: 20 runs with %d deaths, %d jump / %d left / %d right inputs, %ld ticks played back\n", dead, buttons[0], buttons[1], buttons[2], n);
    }
    { // re-recording a section: macro, then the player, then the macro again
        Game G(w, first); int from = 900, to = 1500; RunPlan p; p.feed = p.record = true; p.events = last.take.events; p.from = from; p.to = to; rec.begin(&G, p); int guard = 0; bool took = false;
        while (G.s.tick < to + 1 && guard++ < 400000) { if (rec.tookOver) { rec.tookOver = false; took = true; G.checkpoint(); } if (G.s.tick >= from && g() % 15 == 0) G.touch(!G.finger); if (took && g() % 12 == 0 && !G.s.dead() && G.s.tick < to) G.checkpoint(); G.tick(); if (G.s.dead()) { if (G.cps.size() > 1) G.cps.pop_back(); G.respawn(); } }
        Run r; rec.finish(r); auto q = replay(w, first, r.take.events, r.take.length); CHECK(took && !q.dead() && std::abs(q.p[0].y - G.s.p[0].y) < 0.01, "section replay"); size_t n = macro::firstAt(last.take.events, from), m = macro::firstAt(r.take.events, from); CHECK(n == m && std::equal(r.take.events.begin(), r.take.events.begin() + m, last.take.events.begin()), "the part before the section changed: %zu vs %zu", m, n);
    }
    { // normal mode: every death starts over, the longest attempt is the one that is kept
        Game G(w, first); RunPlan p; p.record = true; rec.begin(&G, p); int best = 0, n = 0; for (int t = 0; t < 40000; t++) { if (g() % 15 == 0) G.touch(!G.finger); G.tick(); if (G.s.dead()) { best = std::max(best, rec.ticks()); n++; G.restart(); } } best = std::max(best, rec.ticks()); Run r; rec.finish(r); CHECK(r.take.length == best, "kept %d, best was %d", r.take.length, best); std::printf("normal mode: %d attempts, kept the longest (%.2f s)\n", n + 1, best / 240.);
    }
    { // moving objects, and what a tick costs in a level with 30,000 of them
        Game G(w, first); auto& s = Session::get(); G.things.resize(30000); for (size_t i = 0; i < G.things.size(); i++) { auto& o = G.things[i]; o.m_groupCount = 1; o.r = {float(i % 3000) * 30, float(i / 3000) * 30 + 400, 30, 30}; Obj b; b.id = uint32_t(i + 1); b.x = o.r.getMidX(); b.y = o.r.getMidY(); s.base.world.objs.push_back(b); s.source.push_back(&o); }
        G.w = {}; G.w.build(); G.m_levelLength = 90000; RunPlan p; p.record = true; rec.begin(&G, p); double worst = 0, sum = 0; int n = 240 * 120; std::vector<float> want; auto& mv = G.things[100]; float y0 = mv.r.y; auto& tn = G.things[20]; auto& sc = G.things[25];
        for (int t = 0; t < n; t++) { mv.r.y = y0 + 20 * std::sin(t / 30.f); if (t > 300 && t <= 420) tn.turn = (t - 300) * .01f; if (t == 500) sc.r.w = 60, sc.r.x -= 15; want.push_back(mv.r.y - y0); if (t % 20 == 0) G.touch(!G.finger); auto a = std::chrono::steady_clock::now(); G.tick(); double us = std::chrono::duration<double, std::micro>(std::chrono::steady_clock::now() - a).count(); sum += us; worst = std::max(worst, us); }
        double mb = rec.memory() / 1048576.; Run r; rec.finish(r); auto it = r.trackOf.find(100); CHECK(it != r.trackOf.end(), "moving object missed"); { auto a = r.trackOf.find(20), b = r.trackOf.find(25); CHECK(a != r.trackOf.end() && r.tracks[a->second].turns.size() == 120 && std::abs(r.tracks[a->second].turns.back().to.angle - 1.2f) < 1e-3, "turning object"); CHECK(b != r.trackOf.end() && r.tracks[b->second].turns.size() == 1 && r.tracks[b->second].turns[0].to.hw == 30 && r.tracks[b->second].turns[0].tick == 500, "scaled object"); } if (it != r.trackOf.end()) { auto& t = r.tracks[it->second]; int bad = 0; for (size_t i = 0; i < t.off.size(); i++) bad += std::abs(t.off[i][1] - want[t.start + i]) > 0.01; CHECK(bad == 0 && t.off.size() > 500, "%d of %zu positions wrong", bad, t.off.size()); } CHECK(r.trackOf.size() == 3, "still objects tracked: %zu", r.trackOf.size());
        std::printf("two minutes with 30000 movable objects: %.1f us per tick on average, worst %.0f us, %.1f MB\n", sum / n, worst, mb);
    }
    { // measuring through the mod's own recorder: attempts from a checkpoint, inputs changed between them, against the same thing played directly
        int inputs = 0, same = 0, none = 0, runs = 0; long attempts = 0; for (int seed = 0; seed < 9; seed++) {
            using sim::Mode; stand::B x, y; std::vector<Event> ev; if (!stand::twoLevels(seed * 5 + 2, seed % 3 == 0 ? Mode::Cube : seed % 3 == 1 ? Mode::Ship : Mode::Wave, x, y, ev, 700)) continue; auto lv = x.done(700); std::vector<State> run{lv->start}; stand::Playing p{lv->world, lv->start, run}; { size_t k = 0; State q = lv->start; while (q.tick < 700 && !q.dead()) run.push_back(q = p.step1(q, ev, k)); } if (run.back().dead()) continue; runs++;
            measure::Settings st; st.maxShift = 12; int end = run.back().tick; measure::Measurer want(ev, {}, end, st); while (!want.finished()) want.report(p.play(want.flight()));
            Game G(lv->world, lv->start); RunPlan plan; plan.feed = true; plan.trace = false; plan.events = ev; rec.begin(&G, plan); measure::Measurer got(ev, {}, end, st);
            while (!got.finished()) {
                auto& f = got.flight(); rec.refeed(*f.events, f.keep); if (f.start || G.cps.empty()) { G.cps.clear(); G.restart(); } else { G.s = G.cps.back().s; G.sync(); G.a.m_holdingButtons[1] = G.s.p[0].finger; rec.restored(G.cps.back().tick); } G.still(); // Real::launch and resetLevel, with the buttons put back
                auto air = [](State const& s) { auto m = s.p[0].mode; return !s.p[0].ground && (m == Mode::Cube || m == Mode::Robot || m == Mode::Ball || m == Mode::Spider); }; int more = 0; measure::Landing l;
                while (!G.s.dead() && (rec.ticks() < f.stop || (f.settle && rec.ticks() < f.stop + 400 && (air(G.s) ? (more = 30) : more-- > 0)))) { G.tick(); if (!G.s.dead() && rec.ticks() < int(run.size())) l.off = std::max(l.off, std::abs(G.s.p[0].y - run[rec.ticks()].p[0].y)); }
                l.lived = !G.s.dead(); l.tick = rec.ticks(); if (f.keep && l.lived) { G.cps.clear(); G.checkpoint(); } got.report(l);
            }
            rec.stop(); attempts += got.attempts; for (size_t i = 0; i < ev.size(); i++) { auto &a = want.windows()[i], &b = got.windows()[i]; inputs++; none += a.real != b.real; same += a.real == b.real && (!a.real || (a.parts[0].lo == b.parts[0].lo && a.parts[0].hi == b.parts[0].hi)); }
        }
        CHECK(runs >= 6 && inputs > 100 && same * 100 >= inputs * 99, "%d of %d inputs, %d measured in only one, %d runs", same, inputs, none, runs); std::printf("measured through the recorder: %d runs, %ld attempts, %d of %d windows as when played directly\n", runs, attempts, same, inputs);
    }
    std::printf("%d checks, %d failed\n", checks, fails); return fails != 0;
}
