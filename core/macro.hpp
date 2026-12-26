#pragma once
// A recorded run: gameplay inputs only, safe to cut back to any tick, and its file format.
#include "sim.hpp"
#include <map>
#include <string>
namespace macro {
// the player exactly as the game had it before a tick; lets playback cancel drift
// `state` packs what a position alone cannot tell (0 in files from before v0.3): see stateOf.
struct Fix { int tick = 0; bool p2 = false; uint16_t state = 0; float x = 0, y = 0, rot = 0, xv = 0; double vy = 0; bool operator==(Fix const&) const = default; };
inline constexpr int kSampleEvery = 4; // ticks between samples, besides the ones at every input
inline uint16_t stateOf(int mode, int speed, bool flip, bool mini, bool left, bool side, bool dash) { return uint16_t(1 | mode << 1 | speed << 4 | flip << 7 | mini << 8 | left << 9 | side << 10 | dash << 11); }
std::string stateDiff(uint16_t now, uint16_t want); // "gravity, speed", or "" when they agree or one is unknown

inline bool held(std::vector<sim::Event> const& e, size_t n, bool p2, int button) { while (n--) if (e[n].p2 == p2 && e[n].button == button) return e[n].down; return false; }

struct Pick { int tick = 0; bool p2 = false; float x = 0, y = 0; bool operator==(Pick const&) const = default; }; // where a teleport with several possible exits led
struct Take {
    std::vector<sim::Event> events; std::vector<Fix> fixes; std::vector<Pick> picks; int length = 0; uint64_t seed = 0; // length: ticks played so far; seed: of the game's random numbers when the attempt began
    void clear() { events.clear(); fixes.clear(); picks.clear(); length = 0; }              // keeps the memory for the next attempt
    bool held(bool p2, int button = sim::kJump) const { return macro::held(events, events.size(), p2, button); }
    // false: a release with nothing held (the game sends those when it resets), not recorded
    bool input(int tick, bool down, bool p2, double frac = 0, int button = sim::kJump);
    void rewind(int tick);                                                  // respawn: forget everything from this tick on
    void reconcile(int tick, std::vector<sim::Event> const& like, size_t n); // hold exactly what the first n of `like` hold
};
struct Macro {
    std::string name, level; int levelId = 0; int64_t created = 0; int length = 0; float percent = 0; bool complete = false, twoPlayer = false;
    std::vector<sim::Event> events; std::vector<Fix> fixes; std::vector<Pick> picks; std::map<int, std::string> notes; uint64_t seed = 0;
    double seconds() const { return length / double(sim::kTps); }
};
struct Header { std::string name, level; int levelId = 0; int64_t created = 0; int length = 0; uint32_t inputs = 0; float percent = 0; bool complete = false; };

std::vector<uint8_t> save(Macro const& m);
bool load(std::vector<uint8_t> const& d, Macro& m);
bool header(std::vector<uint8_t> const& d, Header& h);                      // needs only the first bytes of a file
inline constexpr size_t kHeaderBytes = 1024;

// Single-tick editing. Each keeps the order valid, drops corrections that no longer apply, and returns the new index.
int move(Macro& m, int i, int by);
int insert(Macro& m, int tick, bool down, bool p2, int button = sim::kJump);
int erase(Macro& m, int i);
int flip(Macro& m, int i);
// the part in [from, to) replaced by what a take holds there; everything outside comes from `m`
Macro splice(Macro const& m, Take const& t, int from, int to);
size_t firstAt(std::vector<sim::Event> const& e, int tick);
std::string safeName(std::string s);                                        // usable as a file name everywhere
}
