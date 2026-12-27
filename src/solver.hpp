#pragma once
#include <Geode/Geode.hpp>
#include "../core/tape.hpp"
// The built-in GD Solver (gdsolver/, MIT) as the rest of Hairline sees it. 64-bit only: solver_none.cpp stands in elsewhere.
namespace solverhost {
struct Facts { bool read = false, platformer = false, twoPlayer = false, random = false; int coins = 0; uint64_t hash = 0; bool partial = false; };
struct State {
    bool alive = false;    // a level of the solver's is up, whatever it is doing
    bool solving = false;  // still working on it
    bool showing = false;  // beaten, playing the finished run
    bool running = false, section = false; // a search runs right now, and it is one done by the game itself
    float level = 0, search = 0; int round = 0; double seconds = 0; std::string phase;
};
bool available();
Facts facts(GJGameLevel* level);
void start(GJGameLevel* level, Facts const& f, bool carryOn); // opens the level again, with the solver at the controls
bool claims(GJGameLevel* level);   // the PlayLayer being made for this level is, or is about to be, the solver's
State state();
tape::TryPtr lastTry();              // what the game did in the solver's latest try, for watching
bool hidden(); bool settled();     // off screen, and no scene change on its way
void hide(); void show();
void quit();                       // on screen: leave the level; off screen: just end it
std::string folder();
// what the interface wants to hear about
struct Listener { std::function<void(std::string)> solved; std::function<void(double)> failed; std::function<void()> dropped; };
Listener& listener();
}
