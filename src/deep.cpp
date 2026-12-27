#include "deep.hpp"
#include "panel.hpp"
#include "recorder.hpp"
#include <Geode/ui/OverlayManager.hpp>
using namespace geode::prelude;
static constexpr double kOffer = 20; // seconds the card stays
static constexpr float kCardW = 176, kCardH = 54;
static void note(std::string const& t, NotificationIcon i = NotificationIcon::Info) { Notification::create(t, i)->show(); }

Deep& Deep::get() { static auto d = new Deep; return *d; }
void Deep::start(Job j, Session const& s, GJGameLevel* level) {
    hideCard(); m_ready = false; m_out = {}; m_level = level; m_name = s.levelName;
    // everything about the run, nothing about the objects of the level that is open: those go away with it
    m_kept = s; m_kept.base = {}; m_kept.base.world.exits = s.base.world.exits; m_kept.base.world.timed = s.base.world.timed; m_kept.source.clear(); m_kept.index.clear(); m_kept.result = {}; m_kept.trace.reset(); m_kept.tracks.clear(); m_kept.trackOf.clear();
    m_running = true; m_gen = Worker::deep().submit(std::move(j));
    if (!m_driven) { m_driven = true; CCDirector::get()->getScheduler()->scheduleUpdateForTarget(this, 0, false); }
}
void Deep::stop() { Worker::deep().cancel(); hideCard(); m_running = m_ready = false; m_out = {}; }
bool Deep::sameLevel(GJGameLevel* l) const { if (!l || !m_level) return false; if (l == m_level.data()) return true; int a = l->m_levelID.value(), b = m_level->m_levelID.value(); return a == b && l->m_levelType == m_level->m_levelType && l->m_levelName == m_level->m_levelName; }
bool Deep::adopt(Session& s, GJGameLevel* l) {
    if (!m_ready || !sameLevel(l)) return false; auto& k = m_kept;
    if (!s.events.empty() && s.events != k.events) return false; // another macro is loaded here now
    if (s.goalOn) return false;
    bool fresh = s.events.empty(), edited = !fresh && s.edits != k.edits;
    if (fresh) { // the level was opened again: its objects have new numbers, so the recorded path is not carried over
        s.events = k.events; s.fixes = k.fixes; s.picks = k.picks; s.seed = k.seed; s.length = k.length; s.complete = k.complete; s.notes = k.notes; s.macroName = k.macroName; s.macroFile = k.macroFile; s.setFrac(); s.like(k); s.mode = Kind::Max;
    }
    Worker::get().cancel(); s.take(m_out); if (edited) s.analyse(); // only what the edits touched
    return true;
}
void Deep::finished() {
    m_running = false; if (!m_out.report || !m_out.numbers) return; m_ready = true;
    auto pl = PlayLayer::get(); auto ed = LevelEditorLayer::get(); auto l = pl ? pl->m_level : ed ? ed->m_level : nullptr; if (l) adopt(Session::get(), l);
    if (m_running) return; // these numbers asked for finer rows, so it is measuring once more
    m_left = kOffer; m_peek = 5; m_last = std::chrono::steady_clock::now(); showCard();
}
void Deep::showCard() {
    hideCard(); auto win = CCDirector::get()->getWinSize(); auto card = CCNode::create(); card->setID("max-done"_spr); card->setContentSize({kCardW, kCardH}); card->setAnchorPoint({0, 1}); card->setPosition({4, win.height - 4}); card->setZOrder(100);
    auto bg = NineSlice::create("square02b_001.png"); bg->setColor({22, 26, 58}); bg->setOpacity(240); bg->setScale(0.35f); bg->setContentSize(card->getContentSize() / 0.35f); bg->setPosition(card->getContentSize() / 2); card->addChild(bg);
    auto text = [&](std::string const& t, char const* font, float x, float y, float k, float w, ccColor3B c) { auto n = CCLabelBMFont::create(t.c_str(), font); n->setScale(k); n->limitLabelWidth(w, k, 0.1f); n->setAnchorPoint({0, .5f}); n->setPosition({x, y}); n->setColor(c); card->addChild(n); return n; };
    text("MAX is done", "goldFont.fnt", 8, 43, 0.5f, 90, {255, 255, 255}); text(m_name, "bigFont.fnt", 8, 28, 0.32f, 94, {205, 215, 240});
    int bad = 0, hard = -1; auto& r = *m_out.report; for (int i = 0; i < int(r.windows.size()); i++) { auto& w = r.windows[i]; bad += layout::impossible(w); if (w.analysed && w.main >= 0 && !w.open() && (hard < 0 || w.width() < r.windows[hard].width())) hard = i; }
    text(bad ? fmt::format("{} impossible", bad) : m_out.numbers->sol.ok ? fmt::format("Precision {:.2f}", m_out.numbers->sol.L) : hard >= 0 ? fmt::format("Hardest {}", layout::num(layout::frames(r.windows[hard].width()))) : "Nothing hard here", "bigFont.fnt", 8, 16, 0.28f, 94, {160, 175, 210});
    m_menu = CCMenu::create(); m_menu->setPosition({0, 0}); m_menu->setContentSize(card->getContentSize()); card->addChild(m_menu, 2);
    auto go = ButtonSprite::create("Play?", "bigFont.fnt", "GJ_button_01.png", .8f); go->setScale(26 / std::max(1.f, go->getContentHeight())); auto b = CCMenuItemSpriteExtra::create(go, this, menu_selector(Deep::play)); b->setPosition({130, 33}); b->setID("play-button"_spr); m_menu->addChild(b);
    auto xs = CCSprite::createWithSpriteFrameName("GJ_deleteIcon_001.png"); if (xs) { xs->setScale(11 / std::max(1.f, xs->getContentHeight())); auto x = CCMenuItemSpriteExtra::create(xs, this, menu_selector(Deep::close)); x->setPosition({kCardW - 8, kCardH - 8}); x->setID("close-button"_spr); m_menu->addChild(x); }
    auto track = CCLayerColor::create({255, 255, 255, 45}, kCardW - 34, 4); track->setPosition({8, 5}); card->addChild(track); auto bar = CCLayerColor::create({110, 230, 120, 255}, kCardW - 34, 4); bar->ignoreAnchorPointForPosition(false); bar->setAnchorPoint({0, 0}); bar->setPosition({8, 5}); card->addChild(bar); m_bar = bar;
    m_count = CCLabelBMFont::create("20", "bigFont.fnt"); m_count->setScale(0.3f); m_count->setPosition({kCardW - 13, 8}); card->addChild(m_count); m_shown = -1;
    m_card = card; OverlayManager::get()->addChild(card); m_menu->setTouchPriority(-1000); // ahead of anything underneath
}
void Deep::hideCard() { if (m_card) m_card->removeFromParent(); m_card = nullptr; m_menu = nullptr; m_bar = nullptr; m_count = nullptr; m_left = 0; }
void Deep::update(float) {
    if (m_running) {
        Outcome o; if (Worker::deep().poll(o) && o.gen == m_gen) { if (!o.numbers) o.numbers = m_out.numbers; m_out = std::move(o); if (m_out.final) return finished(); }
        if (!Worker::deep().busy()) { if (Outcome q; Worker::deep().poll(q) && q.gen == m_gen) { m_out = std::move(q); return finished(); } m_running = false; }
    }
    if (!m_card) return; auto now = std::chrono::steady_clock::now(); double dt = std::min(.25, std::chrono::duration<double>(now - m_last).count()); m_last = now;
    // Nobody can answer in the middle of an attempt, and a jump must never press the button by accident: the clock waits.
    auto pl = PlayLayer::get(); bool live = pl && !pl->m_isPaused && !pl->m_hasCompletedLevel; m_menu->setEnabled(!live); if (live) m_peek -= dt; m_card->setVisible(!live || m_peek > 0); // and after a look it gets out of the way of the counter
    if (auto over = OverlayManager::get(); m_card->getParent() != over) { m_card->removeFromParent(); over->addChild(m_card); m_menu->setTouchPriority(-1000); } // textures were loaded again
    if (!live) m_left -= dt; if (m_left <= 0) return hideCard();
    m_bar->setScaleX(float(m_left / kOffer)); int n = int(std::ceil(m_left)); if (n != m_shown) { m_shown = n; m_count->setString(std::to_string(n).c_str()); }
}
void Deep::close(CCObject*) { Loader::get()->queueInMainThread([this] { hideCard(); }); }
void Deep::play(CCObject*) {
    Loader::get()->queueInMainThread([this] { // the button is gone by then
        if (!m_card || !m_ready) return; auto pl = PlayLayer::get(); auto ed = LevelEditorLayer::get(); auto scene = CCDirector::get()->getRunningScene(); if (!scene || typeinfo_cast<CCTransitionScene*>(scene)) return;
        if (ed) { bool here = sameLevel(ed->m_level); hideCard(); return note(here ? "The MAX numbers are on screen now" : "Leave the editor first. The result opens with the level"); }
        if (pl) {
            if (!sameLevel(pl->m_level)) { hideCard(); return note("Leave this level first. The result opens with the other one"); }
            adopt(Session::get(), pl->m_level); hideCard(); if (auto p = scene->getChildByType<Panel>(0)) p->removeFromParent(); auto pause = scene->getChildByType<PauseLayer>(0); if (!pause && pl->getParent()) pause = pl->getParent()->getChildByType<PauseLayer>(0); if (pause) pause->onRestart(nullptr); else note("The MAX numbers are in. Restart the level to see them"); return;
        }
        auto level = m_level; hideCard(); if (!level || level->m_levelString.empty()) return note("Open the level yourself, the result is waiting there"); FMODAudioEngine::sharedEngine()->playEffect("playSound_01.ogg"); CCDirector::get()->replaceScene(CCTransitionFade::create(0.5f, PlayLayer::scene(level, false)));
    });
}
