#include "watch.hpp"
using namespace geode::prelude;
static constexpr float kChunk = 300; static constexpr size_t kMost = 700; // sprites in one chunk: enough for any level that can be read, few enough for a slow phone
Watch* Watch::create() { auto w = new Watch; if (w->init()) { w->autorelease(); return w; } delete w; return nullptr; }
bool Watch::init() {
    if (!CCNode::init()) return false; auto win = CCDirector::get()->getWinSize();
    if ((m_sky = CCSprite::create("game_bg_01_001.png"))) { m_sky->setAnchorPoint({0, 0}); auto c = m_sky->getContentSize(); m_sky->setScaleX(win.width / std::max(1.f, c.width)); m_sky->setScaleY(win.height / std::max(1.f, c.height)); m_sky->setColor({40, 60, 160}); addChild(m_sky, 0); }
    m_ground = CCLayerColor::create({10, 14, 40, 255}, win.width, win.height); addChild(m_ground, 1); m_edge = CCLayerColor::create({255, 255, 255, 200}, win.width, 1); addChild(m_edge, 2);
    m_world = CCNode::create(); addChild(m_world, 3); m_line = CCDrawNode::create(); m_world->addChild(m_line, 5); m_two = CCNode::create(); m_world->addChild(m_two, 6); m_one = CCNode::create(); m_world->addChild(m_one, 7); m_boxes = CCDrawNode::create(); m_world->addChild(m_boxes, 9);
    m_dead = CCSprite::create("np_death.png"_spr); if (m_dead) { m_dead->setVisible(false); auto s = m_dead->getContentSize(); m_dead->setScale(26 / std::max(1.f, s.height)); m_world->addChild(m_dead, 10); }
    m_label = CCLabelBMFont::create("", "bigFont.fnt"); m_label->setScale(.35f); m_label->setPosition({win.width / 2, win.height - 12}); addChild(m_label, 20); icons(); return true;
}
void Watch::icons() {
    auto gm = GameManager::get(); auto a = gm->colorForIdx(gm->getPlayerColor()), b = gm->colorForIdx(gm->getPlayerColor2());
    static constexpr IconType types[] = {IconType::Cube, IconType::Ship, IconType::Ball, IconType::Ufo, IconType::Wave, IconType::Robot, IconType::Spider, IconType::Swing};
    for (int two = 0; two < 2; two++) for (int i = 0; i < 8; i++) {
        auto p = SimplePlayer::create(1); if (!p) continue; p->updatePlayerFrame(std::max(1, gm->activeIconForType(types[i])), types[i]); p->setColor(two ? b : a); p->setSecondColor(two ? a : b); if (gm->getPlayerGlow()) p->setGlowOutline(gm->colorForIdx(gm->getPlayerGlowColor())); p->setVisible(false);
        (two ? m_two : m_one)->addChild(p); (two ? m_set2 : m_set1)[i] = p;
    }
}
void Watch::read(PlayLayer* l) { // starting places: the solver may be anywhere in the level by now
    m_of = l; m_things.clear(); for (auto& [n, c] : m_chunks) c->removeFromParent(); m_chunks.clear(); if (l->m_background && m_sky) { auto c = l->m_background->getColor(); if (c.r + c.g + c.b > 40) m_sky->setColor(c); }
    for (auto o : CCArrayExt<GameObject*>(l->m_objects)) {
        if (!o || o->m_isTrigger || o->m_isHide || o->m_isInvisible || o->m_objectID == 31) continue; Thing t; t.at = o->m_startPosition; if (t.at.x < -300) continue; t.id = o->m_objectID; t.turnX = o->m_startRotationX; t.turnY = o->m_startRotationY; t.sx = o->m_startScaleX; t.sy = o->m_startScaleY; t.fx = o->m_startFlipX; t.fy = o->m_startFlipY; t.w = o->m_width; t.h = o->m_height; t.radius = o->m_objectRadius; t.c = o->getColor(); t.z = short(int(o->m_zLayer));
        auto k = o->m_objectType; using T = GameObjectType; t.box = o->m_isNoTouch || k == T::Decoration ? 0 : k == T::Solid || k == T::Breakable ? 1 : k == T::Hazard || k == T::AnimatedHazard ? 2 : k == T::Slope ? (o->m_slopeIsHazard ? 6 : 5) : 3; m_things[int(std::floor(t.at.x / kChunk))].push_back(t);
    }
    for (auto& [n, v] : m_things) { if (v.size() > kMost) std::stable_partition(v.begin(), v.end(), [](Thing const& t) { return t.box != 0; }), v.resize(kMost); std::stable_sort(v.begin(), v.end(), [](Thing const& a, Thing const& b) { return a.z < b.z; }); } // decoration goes first
}
CCNode* Watch::chunk(int n) {
    auto root = CCNode::create(); auto it = m_things.find(n); if (it == m_things.end()) return root; auto box = ObjectToolbox::sharedState(); auto frames = CCSpriteFrameCache::sharedSpriteFrameCache(); std::map<CCTexture2D*, CCSpriteBatchNode*> sheets; auto lines = CCDrawNode::create(); root->addChild(lines, 100);
    static ccColor4F const kLine[] = {{0, 0, 0, 0}, {.2f, .45f, 1, 1}, {1, .15f, .15f, 1}, {.2f, 1, .3f, 1}}; static ccColor4F const kFill[] = {{0, 0, 0, 0}, {.2f, .45f, 1, .12f}, {1, .15f, .15f, .2f}, {.2f, 1, .3f, .1f}};
    for (auto& t : it->second) {
        if (auto name = box->intKeyToFrame(t.id)) if (auto f = frames->spriteFrameByName(name)) if (auto s = CCSprite::createWithSpriteFrame(f)) {
            s->setPosition(t.at); s->setRotationX(t.turnX); s->setRotationY(t.turnY); s->setScaleX(t.sx); s->setScaleY(t.sy); s->setFlipX(t.fx); s->setFlipY(t.fy); s->setColor(t.c); if (!t.box) s->setOpacity(150);
            auto& b = sheets[s->getTexture()]; if (!b) { b = CCSpriteBatchNode::createWithTexture(s->getTexture(), 60); root->addChild(b); } b->addChild(s);
        }
        if (!t.box) continue; int k = t.box & 3; float w = t.w * std::abs(t.sx) / 2, h = t.h * std::abs(t.sy) / 2, a = -CC_DEGREES_TO_RADIANS(t.turnX), c = std::cos(a), d = std::sin(a); CCPoint p[24]; int m = 0;
        auto put = [&](float x, float y) { if (t.fx) x = -x; if (t.fy) y = -y; p[m++] = CCPoint(t.at.x + x * c - y * d, t.at.y + x * d + y * c); };
        if (t.radius > 0) for (int i = 0; i < 20; i++) { float r = t.radius * std::max(std::abs(t.sx), std::abs(t.sy)), q = i * float(M_PI) / 10; put(r * std::cos(q), r * std::sin(q)); } else if (t.box & 4) put(-w, -h), put(w, -h), put(w, h); else put(-w, -h), put(w, -h), put(w, h), put(-w, h);
        lines->drawPolygon(p, m, kFill[k], .5f, kLine[k]);
    }
    return root;
}
void Watch::place(CCNode* n, SimplePlayer* const* set, float x, float y, float turn, int mode, bool flip, bool mini) {
    n->setVisible(true); n->setPosition({x, y}); n->setRotation(turn); float k = mini ? .6f : 1; n->setScaleX(k); n->setScaleY(flip && mode != 0 && mode != 2 ? -k : k); bool rides = mode == 1 || mode == 3;
    for (int i = 0; i < 8; i++) if (auto p = set[i]) { bool cube = rides && i == 0; p->setVisible(i == mode || cube); p->setScale(cube ? .55f : 1); p->setPosition(cube ? CCPoint{0, mode == 1 ? 5.f : 7.f} : rides ? CCPoint{0, -5} : CCPoint{0, 0}); p->setZOrder(cube ? -1 : 0); }
}
void Watch::boxes(tape::Step const& s) {
    m_boxes->clear(); auto draw = [&](float y, int mode) { float k = s.mini ? .6f : 1, big = (mode == 4 ? 5 : 15) * k, small = 4.5f * k; auto one = [&](float h, ccColor4F c) { CCPoint p[] = {{s.x - h, y - h}, {s.x + h, y - h}, {s.x + h, y + h}, {s.x - h, y + h}}; m_boxes->drawPolygon(p, 4, {0, 0, 0, 0}, .6f, c); }; one(big, {1, .2f, .2f, 1}); if (mode != 4) one(small, {.25f, .5f, 1, 1}); }; draw(s.y, s.mode); if (s.dual) draw(s.y2, s.mode2);
}
void Watch::run(PlayLayer* l, double dt, tape::TryPtr const& newest) {
    if (m_of != l) read(l); m_play.run(dt, newest); if (!m_play.ready()) return; auto win = CCDirector::get()->getWinSize(); auto& s = m_play.now(); auto& t = *m_play.playing(); float left = s.x - win.width * .38f, bottom = m_play.camY(win.height) - win.height / 2 - 20;
    m_world->setPosition({-left, -bottom}); float g = 90 - bottom; m_ground->setPosition({0, g - win.height}); m_edge->setPosition({0, g});
    int a = int(std::floor((left - 60) / kChunk)), z = int(std::floor((left + win.width + 60) / kChunk)); for (auto it = m_chunks.begin(); it != m_chunks.end();) if (it->first < a || it->first > z) { it->second->removeFromParent(); it = m_chunks.erase(it); } else ++it;
    for (int n = a; n <= z; n++) if (!m_chunks.contains(n)) { auto c = chunk(n); m_world->addChild(c, 1); m_chunks[n] = c; }
    m_line->clear(); size_t to = m_play.index(), from = to > 240 ? to - 240 : 0; for (size_t i = from; i + 4 <= to; i += 4) { auto &p = t.steps[i], &q = t.steps[i + 4]; if (std::abs(q.x - p.x) > 60) continue; m_line->drawSegment({p.x, p.y}, {q.x, q.y}, .8f, q.held ? ccColor4F{.3f, 1, .3f, .9f} : ccColor4F{1, 1, 1, .7f}); if (p.dual && q.dual) m_line->drawSegment({p.x, p.y2}, {q.x, q.y2}, .8f, {.3f, .9f, 1, .7f}); }
    place(m_one, m_set1, s.x, s.y, s.turn, s.mode, s.flip, s.mini); if (s.dual) place(m_two, m_set2, s.x, s.y2, s.turn2, s.mode2, s.flip2, s.mini); else m_two->setVisible(false); boxes(s); if (m_dead) { m_dead->setVisible(t.died && m_play.ended()); m_dead->setPosition({s.x, s.y}); }
    if (m_shownTry != t.number) { m_shownTry = t.number; float len = l->m_levelLength; m_label->setString(fmt::format("Last try: {:.1f}%", len > 1 ? std::clamp(t.reached() / len * 100, 0.f, 100.f) : 0.f).c_str()); }
}
