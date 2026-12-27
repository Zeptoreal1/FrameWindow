#pragma once
#include "../core/analyzer.hpp"
#include "../core/formats.hpp"
#include "../core/layout.hpp"
#include "../core/macro.hpp"
#include "../core/measure.hpp"
#include <Geode/Geode.hpp>
#include <condition_variable>
#include <mutex>
#include <thread>

using ReportPtr = std::shared_ptr<analysis::Report const>;
using LevelPtr = std::shared_ptr<analysis::Level const>;
enum class Kind { Quick, Precise, Max, Real }; // Real: Precise first, then the game checks every timing (real.hpp)
using Windows = std::shared_ptr<std::vector<analysis::Window> const>;

struct Job {
    LevelPtr level;
    std::vector<sim::Event> events;
    std::shared_ptr<std::vector<sim::State> const> trace;
    LevelPtr prevLevel; ReportPtr prev;              // for incremental work
    analysis::Params quick, precise; Kind mode = Kind::Precise;
    bool relate = false;                             // also how each hard window depends on the input before it
    int delayMs = 0;                                 // idle time before the precise pass
    double x0 = -1e9, x1 = 1e9;                      // selected section
    std::optional<analysis::Goal> goal;
    bool fresh = false;                              // recompute everything
    int adviseTarget = 0;                            // > 0: produce suggestions
    nandl::Settings calc; bool calcRefined = false; Windows measured;  // measured: what the game itself said, instead of the numbers worked out here
};
struct Numbers { analysis::Rows rows; nandl::Solution sol; std::vector<double> cumulative, share; };
struct Outcome {
    uint64_t gen = 0; LevelPtr level; ReportPtr report; std::shared_ptr<Numbers const> numbers;
    std::vector<analysis::Advice> advice; std::shared_ptr<std::vector<sim::State>> trace; std::shared_ptr<analysis::Check const> check; bool adviceReady = false, final = false, noRoute = false; float progress = 0;
};

// One background thread each. Submitting a job cancels the one before it. deep() is for MAX: slow, at low priority, and not stopped by leaving the level.
class Worker {
public:
    static Worker& get(); static Worker& deep();
    uint64_t submit(Job j);
    void cancel();
    bool poll(Outcome& out); // main thread
    bool busy() const { return m_busy; }
private:
    explicit Worker(bool slow);
    void run();
    void work(Job& j, uint64_t gen);
    std::mutex m_lock; std::condition_variable m_wake; std::optional<Job> m_job; std::optional<Outcome> m_out;
    std::atomic<uint64_t> m_gen{0}; std::atomic<bool> m_busy{false}; bool m_slow = false;
};

// Everything known about the level that is open. Main thread only.
struct Session {
    static Session& get();
    int levelKey = 0; std::string levelName;
    // snapshot of the game's objects
    analysis::Level base; std::vector<GameObject*> source; std::unordered_map<int, size_t> index;
    std::vector<sim::Event> events; std::vector<macro::Fix> fixes; std::vector<macro::Pick> picks; uint64_t seed = 0; int length = 0; bool complete = false; std::map<int, std::string> notes; std::string macroName, macroFile; bool hasFrac = false, lastFine = false, small = false, easy = false, half = false, least = false; // least: none is over half a frame, half: some window is half a frame or less, small: every window is under two frames, easy: none is under nine
    std::shared_ptr<std::vector<sim::State>> trace; int traceEnd = 0; std::vector<sim::Track> tracks; std::unordered_map<uint32_t, int> trackOf; // by object id
    Outcome result; Kind mode = Kind::Precise; bool goalOn = false; analysis::Goal goal{}; int goalTicks = 6;
    double x0 = -1e9, x1 = 1e9; uint64_t gen = 0; int version = 0; bool stale = false;

    void open(GJBaseGameLayer* l);
    void snapshot(GJBaseGameLayer* l); void chains(GJBaseGameLayer* l, std::vector<SpawnTriggerGameObject*> const& spawns);
    bool refresh(GameObject* o, GJBaseGameLayer* l); // true if anything the player can feel changed
    void analyse(int delayMs = 0, int advise = 0, bool fresh = false);
    void saw(std::vector<sim::Exit> exits, std::vector<sim::Timed> timed); // what a recorded run met: teleport exits and triggers set off by others
    void tick(); // collects worker output
    void judge(); static void units(); void take(Outcome r); void setFrac(); void like(Session const& o) { small = o.small; easy = o.easy; half = o.half; least = o.least; lastFine = o.lastFine; } Windows measured; uint64_t measuredKey = 0; void keep(std::vector<analysis::Window> const& w); void findMeasured(std::vector<sim::Event> const& ev); int edits = 0; // edits: how often the level has changed under these results
    layout::Style wanted() const; // the style before looking at the numbers
    void use(macro::Macro const& m, std::string const& file); // inputs only; a recorded path can be attached afterwards
    layout::Style style() const;                              // whole 240 FPS frames, or sub-frame for click-between-frames
    bool fine() const; bool refined() const; void removeGoal(); // fine: inputs may land inside a frame
    nandl::Settings calc() const; std::string checkNotes() const; // JSON: where the simulation and the game differed
    std::vector<sim::Event> const& shown() const { return result.report ? result.report->events : events; }
};
// Real frame times, not touched by speed changes: the screen's refresh rate and how smooth the game runs.
struct Frames {
    static Frames& get(); void push(); void pause() { m_last = {}; }
    double hz(); double slowest1() const; // refresh rate (or the setting), 99th percentile frame in ms
private: std::array<float, 1024> m_dt{}; size_t m_n = 0; std::chrono::steady_clock::time_point m_last{}; double m_hz = 60; int m_age = 0;
};
sim::Shape readShape(GameObject* o, sim::Kind kind, float& x, float& y);
sim::Player readPlayer(PlayerObject* p, GJBaseGameLayer* l, int tick);
bool readObject(GameObject* o, sim::Obj& out, GJBaseGameLayer* l, sim::Extra* extra, bool* hasExtra); // extra: settings only some objects have
