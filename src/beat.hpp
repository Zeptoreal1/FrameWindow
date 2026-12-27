#pragma once
#include "../core/ui.hpp"
#include "solver.hpp"
#include "watch.hpp"
// Auto beat: the built-in GD Solver finds a run through a level. This is everything around it: asking, the page it works
// behind, the card over the menus while it is hidden, and bringing what it found into the macro library.
class AutoBeat : public cocos2d::CCObject {
public:
    static AutoBeat& get();
    bool fetch(GJGameLevel* level);         // a run that is not in the library yet; true: added, as the newest macro
    bool ask(GJGameLevel* level);           // the button. True when a run was added right away
    std::string toPlay(GJGameLevel* level); // the macro to start with when this level opens, once
    void update(float) override; void onPress(cocos2d::CCObject*);
private:
    enum class Shown { Nothing, Page, Watch, Strip, Card };
    int look(GJGameLevel* level); bool add(std::string const& file, GJGameLevel* level); void begin(GJGameLevel* level, solverhost::Facts const& f, bool carryOn);
    void place(Shown s, cocos2d::CCNode* parent); void remove(); void fill(ui::Beat const& b); void play(); void again();
    geode::Ref<GJGameLevel> m_level; std::string m_file, m_play, m_seen; bool m_driven = false, m_told = false; ui::Beat m_beat; Watch* m_watch = nullptr; double m_left = 0; std::chrono::steady_clock::time_point m_last{}, m_drawn{};
    Shown m_shown = Shown::Nothing; geode::Ref<cocos2d::CCNode> m_root; cocos2d::CCNode *m_body = nullptr, *m_front = nullptr; cocos2d::CCMenu* m_menu = nullptr; std::vector<std::pair<cocos2d::CCNode*, float>> m_bars; std::vector<ui::Item> m_items;
};
