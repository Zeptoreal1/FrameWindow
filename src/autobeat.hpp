#pragma once
#include <Geode/Geode.hpp>
// Runs found by GD Solver (github.com/gdsolver/gdsolver, MIT), a mod of its own that beats levels by itself inside the game.
// It writes what it found to a file; this brings that into the macro library.
namespace autobeat {
bool fetch(GJGameLevel* level);   // a run that is not in the library yet; true: added, as the newest macro
bool ask(GJGameLevel* level);     // the button: the same, and says what to do when there is nothing
}
