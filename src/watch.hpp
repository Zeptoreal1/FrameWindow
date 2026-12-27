#pragma once
#include "../core/tape.hpp"
#include <Geode/Geode.hpp>
#include <map>
// The level with its own sprites, every hitbox and the player's icon, showing the solver's last try. Made of plain sprites beside
// the real level, which is only read: nothing here can change what the solver works out.
class Watch : public cocos2d::CCNode {
public:
    static Watch* create();
    void run(PlayLayer* l, double dt, tape::TryPtr const& newest);
private:
    struct Thing { cocos2d::CCPoint at; float turnX, turnY, sx, sy, w, h, radius; cocos2d::ccColor3B c; int id; short z; char box; bool fx, fy; }; // box: 0 none, 1 solid, 2 deadly, 3 anything else, +4 a slope
    bool init() override; void read(PlayLayer* l); cocos2d::CCNode* chunk(int n); void icons(); void place(cocos2d::CCNode* n, SimplePlayer* const* set, float x, float y, float turn, int mode, bool flip, bool mini); void boxes(tape::Step const& s);
    void* m_of = nullptr; std::map<int, std::vector<Thing>> m_things; std::map<int, cocos2d::CCNode*> m_chunks; tape::Player m_play;
    cocos2d::CCNode *m_world = nullptr, *m_one = nullptr, *m_two = nullptr; cocos2d::CCDrawNode *m_boxes = nullptr, *m_line = nullptr; cocos2d::CCSprite *m_sky = nullptr, *m_dead = nullptr; cocos2d::CCLayerColor *m_ground = nullptr, *m_edge = nullptr; cocos2d::CCLabelBMFont* m_label = nullptr; SimplePlayer *m_set1[8]{}, *m_set2[8]{}; int m_shownTry = -1;
};
