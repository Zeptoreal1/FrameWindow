#pragma once
#include "session.hpp"
// Child of the game's object layer, so markers stay on the level at any zoom or scroll.
class Overlay : public cocos2d::CCNode {
public:
    static Overlay* create(GJBaseGameLayer* l);
    void update(float) override;
    int hitMarker(cocos2d::CCPoint p) const;
    int maxTick = 1 << 30;  // nothing later than this is drawn (spoiler protection)
    bool editor = false, hide = false; int selected = -1;
private:
    struct Mark { cocos2d::CCSprite *ring, *edge; cocos2d::CCLabelBMFont* text; };
    void draw(float x0, float x1, float zoom);
    void line(int from, int to, float w); // trajectory between two path positions
    int due() const;                      // inputs already passed
    GJBaseGameLayer* m_layer = nullptr; cocos2d::CCDrawNode* m_path = nullptr; cocos2d::CCNode* m_marks = nullptr; cocos2d::CCSprite *m_death = nullptr, *m_flag = nullptr;
    std::vector<Mark> m_pool; std::vector<std::array<float, 3>> m_hits; float m_x0 = 0, m_x1 = -1, m_zoom = 0; int m_version = -1, m_due = -1, m_sel = -1, m_drawn = 0; bool m_fine = false; float m_pop = 0, m_newScale = 1; int m_newest = -1;
};
