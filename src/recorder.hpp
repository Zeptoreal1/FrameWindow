#pragma once
#include "session.hpp"
#include <optional>
// Follows a run tick by tick. It can feed a macro into the game, record what is played, or do one and then the other
// (re-recording a section). Inputs are taken where the game applies them to the player, so pausing, menus, the practice
// buttons and any other touch never reach it. A tick here is one step of the game's physics, never a frame: a slow
// phone plays several per frame, a fast screen sometimes none, and the numbering is the same.
struct Run {
    macro::Take take; std::shared_ptr<std::vector<sim::State>> trace; std::vector<sim::Track> tracks; std::unordered_map<size_t, int> trackOf; std::vector<sim::Exit> exits; std::vector<sim::Timed> timed;
    void clear() { take.clear(); exits.clear(); timed.clear(); if (trace) trace->clear(); tracks.clear(); trackOf.clear(); }
};
struct RunPlan {
    bool feed = false, record = false, trace = true; std::vector<sim::Event> events; std::vector<macro::Fix> fixes; std::vector<macro::Pick> picks; int from = 1 << 30, to = 1 << 30; // recording takes over in [from, to)
    int length = 0; bool complete = false; uint64_t seed = 0; // of the macro being fed; length 0: unknown (an imported file)
    std::function<double()> percent;
};
// Where a playback first stopped being the recorded run.
struct Drift { int tick = -1, corrected = 0; double percent = 0; float off = 0, worst = 0; std::string state; bool lost() const { return tick >= 0; } };
class Recorder {
public:
    static Recorder& get();
    void begin(GJBaseGameLayer* l, RunPlan p);
    bool finish(Run& out);                                  // the current attempt, or a longer earlier one
    void stop() { m_layer = nullptr; }
    bool active() const { return m_layer; }
    bool recording() const { return m_layer && m_plan.record; }
    bool feedingOnly() const { return m_layer && m_plan.feed && !m_plan.record; }
    bool assisted() const { return m_layer && m_plan.feed; } // a macro has played part of this run
    bool drives(PlayerObject* p) const { return m_layer && !done && !m_dead && p && (p == m_layer->m_player1 || p == m_layer->m_player2) && feeding(m_count); } // the macro, not the finger, holds the buttons
    void onTick(GJBaseGameLayer* l, float dt, bool half);
    // What counts is when the player gets an input, not when the game's layer hears of it: another mod may hold it back
    // (an input buffer) and hand it to the player later. `game` is the game's own handling.
    void onButton(GJBaseGameLayer* l, bool down, int button, bool p1, std::function<void()> const& game);
    bool onPlayer(PlayerObject* p, bool down, int button);  // the player itself is pressed or released; false: swallow it
    // One player's movement of (part of) a tick. Inputs that fell inside the tick are played at that very point of it.
    using Mover = std::function<void(PlayerObject*, float)>;
    void onMove(PlayerObject* p, float dt, Mover const& move);
    void onTeleport(GJBaseGameLayer* l, TeleportPortalObject* o, PlayerObject* p, cocos2d::CCPoint was);
    void onSpawn(GJBaseGameLayer* l, GameObject* o);         // a trigger that waits for another one is set off
    void paused();                                          // the game is about to let go of every button
    void refeed(std::vector<sim::Event> const& ev, bool exact) { m_plan.events = ev; m_plan.length = 0; if (!exact) m_nextFix = m_plan.fixes.size(); m_loose = !exact; done = false; } // plays these inputs after the next reset; exact: they are the recorded ones
    void restarted();                                       // back to the start of the level
    void restored(int tick);                                // back to a checkpoint
    // The game draws a new random seed from the clock on every reset; called right after it did.
    void reseeded(); uint64_t wantSeed = 0;
    int ticks() const { return m_count; }
    macro::Fix fix(PlayerObject* p, bool p2, int tick) const;
    RunPlan const& plan() const { return m_plan; }
    size_t inputs() const { return m_plan.record ? m_run.take.events.size() : m_plan.events.size(); }
    size_t memory() const;                                  // bytes held for the current run
    bool done = false, tookOver = false; Drift drift;
private:
    bool feeding(int k) const { return m_plan.feed && (k < m_plan.from || k >= m_plan.to); }
    void send(GJBaseGameLayer* l, bool down, bool p2, double frac = 0, int button = sim::kJump);
    std::pair<int, double> moment(GJBaseGameLayer* l) const; void note(int k, double frac, bool down, bool p2, int button);
    bool m_got = false, m_inside = false, m_hears = false; std::array<uint8_t, 16> m_owed{}; uint16_t m_given = 0; // m_hears: the player's own functions are seen being called, m_owed: inputs held back by another mod, m_given: what the players got in this tick
    static int slot(bool down, bool p2, int button) { return (button - 1) * 4 + down * 2 + p2; }
    void letGo(GJBaseGameLayer* l); void correct(int k); void ended(GJBaseGameLayer* l);
    void capture(GJBaseGameLayer* l, int k, uint8_t press); void movers(int k, float px); void early(); sim::State state(GJBaseGameLayer* l, int k) const;
    std::optional<sim::State> m_early; // the state before the first input that came in between two ticks
    GJBaseGameLayer* m_layer = nullptr; RunPlan m_plan; Run m_run, m_best; int m_count = 0; bool m_halfOpen = false, m_sync = false, m_dead = false, m_call = false, m_fixNext = false, m_between = false, m_wasPaused = false, m_loose = false; bool m_moved2 = false; float m_full = 0; double m_prog = 0, m_raw = 0, m_scale = 1; // m_full: a whole tick in the player's time unit, m_prog: how much of it has passed, m_raw and m_scale: corrects m_full if the game's two units ever differ
    double m_callFrac = 0, m_x0 = 0, m_dx = 0;
    size_t m_next = 0, m_nextFix = 0, m_scan = 0; uint64_t m_seed = 0; macro::Fix m_now[2]; std::vector<uint8_t> m_press; std::vector<std::pair<float, uint32_t>> m_movable;
};
