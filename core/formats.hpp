#pragma once
#include "analyzer.hpp"
namespace formats {
struct Macro { std::string error, format; double fps = 240; std::vector<sim::Event> events; bool platformer = false; };
// .gdr2 (binary), .gdr (msgpack or JSON), TASBot-style JSON, and "frame down [p2]" text.
Macro readMacro(std::vector<uint8_t> const& data);
std::vector<uint8_t> writeGdr2(std::vector<sim::Event> const& ev, std::string const& levelName, int levelId, int gameVersion);
// Opens directly in the calculator at nandl.pages.dev ("Import JSON"); our extra data sits beside it.
std::string exportJson(analysis::Report const& r, nandl::Settings const& s, bool refined, std::string const& levelName, std::string const& check = "");
// The ticks where the game did something else than the simulation, with the object involved: what is needed to correct a rule.
std::string checkJson(analysis::Check const& c, sim::World const& w, std::vector<sim::State> const* trace, std::string const& run, std::function<int(uint32_t)> const& gameId);
std::string exportCsv(analysis::Report const& r);
std::string levelStringFromGmd(std::string const& plist, std::string& name); // "" on failure
}
