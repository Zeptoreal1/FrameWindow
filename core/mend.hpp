#pragma once
// A macro made for slightly different physics (another simulator, another bot, another game version) dies here although its
// idea of the level is right. This looks for the same inputs, each moved by as few ticks as possible, that do get through. Only where that is not enough is a tap added or left out.
#include "analyzer.hpp"
namespace mend {
struct Result {
    std::vector<sim::Event> events; bool whole = false; // whole: gets as far as asked
    int tick = 0; float x = 0; uint32_t killer = 0;      // where the best attempt ended
    int moved = 0, most = 0, reach = 0, added = 0, dropped = 0; long simulated = 0; // inputs moved, the largest move, how far moves were allowed, taps added and left out
};
// Plays `ev` as it is.
Result play(analysis::Level const& l, std::vector<sim::Event> const& ev, float toX, int toTick);
// Until x passes toX (or tick toTick). `wide` is the furthest an input may be moved, `beam` how many attempts are followed side by side.
Result repair(analysis::Level const& l, std::vector<sim::Event> const& ev, float toX, int toTick, int wide = 12, int beam = 1500, analysis::Cancel const& c = {}, std::function<void(float)> const& progress = {});
}
