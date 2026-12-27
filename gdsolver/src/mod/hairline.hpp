#pragma once
// Added for Hairline (not part of the original GD Solver): what the solver's hooks ask of the mod it is built into.
// Everything else about the merge is in host.cpp.
#include <Geode/Geode.hpp>
#include <string>
namespace hairline {
inline bool g_hidden = false;      // the level being solved runs without being on screen, the menus are on top
inline bool g_own = false;         // the PlayLayer being made is the solver's own
void swapLevel(GJGameLevel* level); // takes the place of replaceScene(PlayLayer::scene(level)) in the middle of a solve
char const* sceneBusy();           // why the level cannot be swapped right now while it is off screen, or null
void ticked(GJBaseGameLayer* l); void died(GameObject* by); // for the live view: a tick of a try, and its end
void entering();                   // somebody else's level or the editor is about to open
void solved(std::string const& file); void failed(double percent);
// The actions of whatever is on screen stand still while the solver runs hundreds of updates in one frame.
class HoldMenus { cocos2d::CCSet* m_set = nullptr; public: HoldMenus(); ~HoldMenus(); };
}
