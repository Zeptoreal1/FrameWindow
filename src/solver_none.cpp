#include "solver.hpp"
#ifndef HAIRLINE_SOLVER
namespace solverhost {
bool available() { return false; } Facts facts(GJGameLevel*) { return {}; } void start(GJGameLevel*, Facts const&, bool) {} bool claims(GJGameLevel*) { return false; }
State state() { return {}; } tape::TryPtr lastTry() { return nullptr; } bool hidden() { return false; } bool settled() { return false; } void hide() {} void show() {} void quit() {} std::string folder() { return ""; } Listener& listener() { static Listener l; return l; }
}
#endif
