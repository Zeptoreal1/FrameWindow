#pragma once
#include "nandl.hpp"
#include "sim.hpp"
#include <atomic>
#include <functional>
#include <string>

namespace analysis {
using sim::Event; using sim::State; using sim::World;

struct Params {
    int maxShift = 24;       // ticks searched each side of the recorded input
    int lookahead = 3;       // following inputs that may be re-timed
    int adjust = 5;          // +- ticks each of those may move
    int tail = 60;           // ticks to survive after the last of them
    int refine = 8;          // bisection steps per boundary; 0 = integer only
    int budget = 60000;      // simulated ticks per candidate timing
    int checkpointEvery = 8;
    bool settle = true;      // modes that must land: keep watching until 30 ticks after touchdown
    int reach = 0;           // > maxShift: a window that is still open there is followed this far, so wide ones get a real number
    int fine = 0;            // > 0: inputs may land inside a tick (CBF); extra timings tested per tick around each edge
    static Params quick() { return {24, 2, 5, 60, 3, 12000, 8, true}; }
    static Params precise() { return {}; }
    static Params max() { return {24, 4, 6, 90, 14, 600000, 8, true, 60}; }
};
struct Interval {
    int lo, hi; double rlo, rhi; bool fine = false; // fine: measured in continuous time, lo/hi only bracket it
    int ticks() const { return fine ? std::max(0, int(std::floor(rhi + 1e-6)) - int(std::ceil(rlo - 1e-6)) + 1) : hi - lo + 1; }
    // Whole-tick mode: n good ticks mean a true width between n-1 and n+1. An estimate at the bottom of that range means
    // splitting the tick itself killed the player, so there is no usable estimate and the measured count stands.
    double width() const { double w = rhi - rlo; return !fine && w < ticks() - 0.9 ? ticks() : w; }
};
struct Window {
    std::vector<Interval> parts;     // every disconnected successful interval, as offsets from the recorded tick
    int main = -1;                   // the one holding offset 0
    bool capLo = false, capHi = false; // interval reaches the search limit
    bool incomplete = false;         // budget ran out: value is a lower bound
    bool analysed = false, precise = false, suspect = false; // suspect: simulation disagreed with the game's recorded path
    int parted = 0;                  // with suspect: the tick where the game did something else, 0: not known
    bool real = false;               // measured by the game itself, see measure.hpp
    bool ended = false;              // the run died before its next input: nothing says which timing would have worked
    uint32_t killLo = 0, killHi = 0; // object that ends the window on each side
    int from = 0, to = 0;            // tick span this result depends on
    float xl = 0, xh = 0;            // where the timings tried have been
    int ticks() const { return main < 0 ? 0 : parts[main].ticks(); }
    double width() const { return main < 0 ? 0 : parts[main].width(); }
    bool open() const { return capLo && capHi; }
};
// One tick in which the game did something else than the simulation, starting from the very same state.
struct Slip { int tick = 0; float dx[2] = {}, dy[2] = {}; double dvy[2] = {}; bool real = false, input = false, ghost = false; uint32_t by = 0; uint16_t was[2] = {}; std::string what; }; // real: more than rounding or a cancelled drift
struct Check { int first = 0, ticks = 0, real = 0; std::vector<Slip> slips; std::vector<uint32_t> at; Slip const* find(int tick) const { size_t q = size_t(tick - first); return tick >= first && q < at.size() && at[q] ? &slips[at[q] - 1] : nullptr; } };
struct Level { World world; State start; bool twoPlayer = false; int endTick = 0; int finish = 0; }; // finish: the tick the run completed the level, 0 if it did not; what stands behind the finish line kills nobody
// How wide a window becomes when the input before it is made earlier or later, tried across that input's own window.
struct Vary { std::vector<std::array<float, 2>> at; float across = 0; bool more = false, split = false; }; // {place in the earlier input's window, width here}; more: that window reached the search limit, split: it has other parts
struct Report {
    std::vector<Vary> vary;                       // one per input where it was worked out, else empty
    std::vector<Event> events;
    std::vector<State> checkpoints;               // every Params::checkpointEvery ticks
    std::vector<std::array<float, 4>> path;       // x1,y1,x2,y2 per tick; y2 = NAN without dual
    std::vector<Window> windows;
    int deathTick = -1; float deathX = 0, deathY = 0; uint32_t killer = 0;
    int reused = 0; long simulated = 0;
};
using Cancel = std::function<bool()>;

class Analyzer {
public:
    Analyzer(std::shared_ptr<Level const> lv, Params p, Cancel c = {}) : lv(std::move(lv)), P(p), cancelled(std::move(c)) {}
    // `trace`: per-tick states recorded from the running game. When present each window
    // starts from the game's own state, so simulation error cannot build up over a level.
    void setTrace(std::shared_ptr<std::vector<State> const> t, std::shared_ptr<Check const> c = {}) { trace = std::move(t); check = std::move(c); }
    Report baseline(std::vector<Event> ev, Report const* prev = nullptr, int dirtyFrom = 0, int dirtyTo = 1 << 30);
    bool windowsFor(Report& r, int from = 0, int to = 1 << 30, Report const* prev = nullptr, int dirtyFrom = 0, int dirtyTo = 1 << 30,
                    std::function<void(int)> done = {});
    Window window(Report const& r, int i);
    bool varyFor(Report& r, double upTo = 6, int most = 120, int samples = 7); // for the smallest windows; false: cancelled
    void setEdit(std::pair<float, float> range) { editL = range.first; editH = range.second; } // what changed since `prev`, for levels where time says nothing about place
    long simulated = 0;
    std::vector<Event> plan(Report const& r, int i, double off); // the re-timed inputs with which input i survives being moved; empty: none found
private:
    std::shared_ptr<Level const> lv; Params P; Cancel cancelled; std::shared_ptr<std::vector<State> const> trace; std::shared_ptr<Check const> check;
    float editL = -1e30f, editH = 1e30f, seenL = 0, seenH = 0;
    bool alone = false; // the run differs from the recorded one, whose states are then no starting points
    std::vector<Event>* won = nullptr; // where to note the inputs that worked
    double shift = 0; // how far the input under test is moved
    int cap = 1 << 30; // as far as the unchanged run is known to live: a timing that gets there has passed
    State at(Report const& r, int tick);
    void learn(State& s, bool clicked) const; void band(State& s) const; Slip const* ghosted(int from, int to) const; mutable int doubt = 0; // doubt: the last tick where this timing met a difference that could not be carried over to it, 0: none
    State advance(State s, std::vector<Event> const& ev, size_t& k, int to, int* left);
    enum Verdict { Dies, Lives, Unknown };
    Verdict viable(Report const& r, int i, double off, uint32_t& killer, int& reach);
    Verdict search(Report const& r, State const& s, std::vector<Event>& ev, size_t k, int depth, int end, int& left, uint32_t& killer, int& reach);
};
// Tick range whose results may change when any of `ids`' old/new boxes changed.
std::pair<float, float> dirtyRange(World const& a, World const& b); // x
std::pair<int, int> dirtyTicks(Report const& r, World const& a, World const& b);

// Goes through a recorded run one tick at a time, each from the game's own state. Fills in what the game's flags do not say
// (which portals and orbs are used up) and notes every tick where the rules in sim.cpp gave something else than the game.
Check follow(World& w, std::vector<State>& trace, std::vector<Event> const& ev, bool twoPlayer);
// Gets a level and its recorded run ready for another analysis: the recording is cut where the level was edited since `old`
// (from tick d0 on it is no longer true), and what earlier passes learned about objects that did not change is kept.
Check settle(World& w, std::vector<State>& trace, std::vector<Event> const& ev, bool twoPlayer, World const* old, int d0);

struct Goal { double x, y; double tolerance = 30; };
bool winding(Level const& l);                                      // x does not simply grow: platformer, reversed or sideways parts
int goalTick(Report const& r, Goal const& g, bool wind);           // index into path, -1: never
int longestTo(Level const& lv, State const& from, Goal const& g);  // tick to stop looking
struct Route { bool found = false; std::vector<Event> events; double miss = 1e9; long simulated = 0; int missed = 0; }; // missed: portals on the way that it goes past
int portalsMissed(Level const& lv, std::vector<Event> const& ev, double toX); // by a whole run, up to toX
Route findRoute(Level const& lv, State const& from, Goal const& g, int grain, int beam, Cancel const& c);
std::vector<Event> centre(std::shared_ptr<Level const> lv, std::vector<Event> ev, Params p, Cancel const& c);

struct Advice { int input = -1; int before = 0, after = 0; uint32_t object = 0; float dx = 0, dy = 0; bool relax = true; std::string text; };
// Each suggestion was simulated on a copy of the level; nothing is applied.
std::vector<Advice> advise(std::shared_ptr<Level const> lv, Report const& r, int target, Params p, double x0, double x1, Cancel const& c);

// Windows -> NaNDL rows. Fully open releases carry no difficulty and are left out.
struct Rows { std::vector<nandl::Row> rows; std::vector<int> event; };
Rows toRows(Report const& r, bool refined);
int bucket(int ticks); // 0..7: 1,2,3,4,5-6,7-8,9-12,>12
}
