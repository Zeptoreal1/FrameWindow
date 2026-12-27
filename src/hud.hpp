#pragma once
#include "session.hpp"
// Frame-window counter on the left, comments on the right, and a small "recording" line.
class Hud : public cocos2d::CCNode {
public:
    static Hud* create();
    void set(PlayLayer* pl, int tick); // tick: how far the player is
    void status(std::string const& s, cocos2d::ccColor3B c); // "" hides it
private:
    void build(layout::Style s); void say(std::vector<layout::Line> const& l);
    struct Row { cocos2d::CCLabelBMFont* count; cocos2d::ccColor3B c; float pulse = 0; int n = -1; };
    std::vector<Row> m_rows; cocos2d::CCNode *m_left = nullptr, *m_right = nullptr; cocos2d::CCLabelBMFont *m_share = nullptr, *m_l = nullptr, *m_pct = nullptr, *m_ms = nullptr, *m_hz = nullptr, *m_swift = nullptr, *m_name = nullptr, *m_status = nullptr;
    int m_style = -1, m_version = -1; size_t m_done = size_t(-1), m_seen = 0; float m_say = 0, m_flash = 0; size_t m_heard = size_t(-1); void hear(int tick); std::string m_statusText;
};
