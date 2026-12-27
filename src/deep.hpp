#pragma once
#include "session.hpp"
// The MAX analysis. It has a thread of its own that leaving the level, playing or opening another level does not stop.
// When it is done a card comes up top left, over whatever is on screen, and offers to play for 20 seconds.
class Deep : public cocos2d::CCObject {
public:
    static Deep& get();
    void start(Job j, Session const& s, GJGameLevel* level);
    void stop();
    bool running() const { return m_running; }
    bool cardUp() const { return m_card && m_card->isVisible(); }
    float progress() const { return m_out.progress; }
    std::string const& name() const { return m_name; }
    bool working(Session const& s, GJGameLevel* l) const { return m_running && sameLevel(l) && m_kept.events == s.events && m_kept.edits == s.edits; } // on this very run
    bool sameLevel(GJGameLevel* l) const;
    bool adopt(Session& s, GJGameLevel* l); // hands a finished analysis to the level that is open now; false: not for it
    void update(float) override;
private:
    void finished(); void showCard(); void hideCard(); void play(cocos2d::CCObject*); void close(cocos2d::CCObject*);
    Session m_kept; Outcome m_out; uint64_t m_gen = 0; geode::Ref<GJGameLevel> m_level; std::string m_name; bool m_running = false, m_ready = false, m_driven = false;
    geode::Ref<cocos2d::CCNode> m_card; cocos2d::CCMenu* m_menu = nullptr; cocos2d::CCNode* m_bar = nullptr; cocos2d::CCLabelBMFont* m_count = nullptr; double m_left = 0, m_peek = 0; int m_shown = -1; std::chrono::steady_clock::time_point m_last{};
};
