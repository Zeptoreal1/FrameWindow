#include "overlay.hpp"
#include "panel.hpp"
#include "recorder.hpp"
#include <Geode/modify/EditorPauseLayer.hpp>
#include <Geode/modify/EditorUI.hpp>
#include <Geode/modify/LevelEditorLayer.hpp>
using namespace geode::prelude;

// Quick / Precise / Max / Set Goal drop-down under the crosshair button
class ModeMenu : public CCMenu {
public:
    static ModeMenu* create(Function<void(int)> pick) {
        auto m = new ModeMenu; if (!m->init()) { delete m; return nullptr; } m->autorelease(); m->m_pick = std::move(pick); m->ignoreAnchorPointForPosition(false); m->setAnchorPoint({.5f, 1}); m->setContentSize({86, 92}); m->setID("mode-menu"_spr);
        auto bg = NineSlice::create("square02b_001.png"); bg->setColor({44, 45, 92}); bg->setScale(0.35f); bg->setContentSize(m->getContentSize() / 0.35f); bg->setPosition(m->getContentSize() / 2); m->addChild(bg, -2);
        char const* names[] = {"Quick", "Precise", "Max", "Set Goal"}; char const* icons[] = {"np_bolt.png"_spr, "np_cross.png"_spr, "np_target.png"_spr, "np_flag.png"_spr};
        for (int i = 0; i < 4; i++) {
            auto row = CCNode::create(); row->setContentSize({80, 20}); auto hi = CCLayerColor::create({92, 96, 170, 255}, 80, 20); hi->setVisible(i == (Session::get().goalOn ? 3 : int(Session::get().mode))); row->addChild(hi);
            if (auto s = CCSprite::create(icons[i])) { s->setScale(11 / s->getContentHeight()); s->setPosition({12, 10}); row->addChild(s); }
            auto t = CCLabelBMFont::create(names[i], "chatFont.fnt"); t->setScale(0.6f); t->setAnchorPoint({0, .5f}); t->setPosition({23, 10}); row->addChild(t);
            auto b = CCMenuItemSpriteExtra::create(row, m, menu_selector(ModeMenu::onPick)); b->m_scaleMultiplier = 1.03f; b->setTag(i); b->setPosition({43, 79.f - i * 22}); m->addChild(b);
        }
        m->scheduleUpdate(); return m;
    }
    // The menu is still handling the touch that got here, so it is only taken away on the next frame.
    void onPick(CCObject* o) { if (m_done) return; m_done = true; this->setVisible(false); Loader::get()->queueInMainThread([self = Ref(this), t = o->getTag()] { auto f = std::move(self->m_pick); if (self->getParent()) self->removeFromParent(); if (f) f(t); }); }
    void update(float dt) override { if (auto b = longPress(this, m_held, dt)) explain(ui::kMenuHelp[std::clamp(b->getTag(), 0, 3)]); }
    bool m_done = false; float m_held = 0;
    Function<void(int)> m_pick;
};

class $modify(NPEditorUI, EditorUI) {
    struct Fields { CCMenuItemSpriteExtra* button = nullptr; float held = 0; int placed = 0; CCPoint grab{}; bool goalDirty = false; Overlay* overlay = nullptr; size_t objects = 0; bool drag = false, moved = false; CCPoint from{}; float hold = 0, poll = 0; bool pending = false; CCNode* bubble = nullptr; };
    bool init(LevelEditorLayer* l) {
        if (!EditorUI::init(l)) return false;
        auto b = CCMenuItemSpriteExtra::create(roundIcon(30), this, menu_selector(NPEditorUI::onTool)); b->setID("tool-button"_spr); auto n = CCMenu::create(); n->setPosition({0, 0}); n->setID("tool-menu"_spr); n->addChild(b); this->addChild(n, 10); m_fields->button = b; b->setPosition(CCDirector::get()->getWinSize() - CCSize{120, 22});
        this->schedule(schedule_selector(NPEditorUI::npUpdate)); return true;
    }
    // Beside the settings button, wherever this screen and the other installed mods leave room for it.
    void place() {
        auto f = m_fields.self(); if (!f->button) return; auto win = CCDirector::get()->getWinSize(); CCPoint want{win.width - 120, win.height - 22}; if (auto m = this->getChildByID("settings-menu")) { float left = win.width, y = win.height - 22; for (auto& r : buttonsIn(m, nullptr)) if (r.x - r.w / 2 < left) { left = r.x - r.w / 2; y = r.y; } want = CCPoint{left - 21, y}; }
        auto r = ui::freeSpot(want.x, want.y, 32, 32, win.width, win.height, 4, buttonsIn(this, f->button)); f->button->setPosition(this->convertToNodeSpace({r.x, r.y}));
    }
    void showUI(bool show) { EditorUI::showUI(show); if (auto m = this->getChildByID("tool-menu"_spr)) m->setVisible(show); if (!show) this->closeMenu(); }
    bool closeMenu() { auto old = this->getChildByID("mode-menu"_spr); if (old) old->removeFromParent(); return old; }
    void onTool(CCObject* o) {
        if (this->closeMenu()) return;
        auto m = ModeMenu::create([ref = WeakRef<EditorUI>(this)](int i) { if (auto self = ref.lock(); self && self->getParent()) static_cast<NPEditorUI*>(self.data())->pick(i); }); // weak: the menu must not keep a closed editor alive
        if (!m) return; auto b = static_cast<CCNode*>(o); auto p = this->convertToNodeSpace(b->getParent()->convertToWorldSpace(b->getPosition())); auto w = CCDirector::get()->getWinSize(); bool down = p.y - 112 > 0; m->setPosition({std::clamp(p.x, 47.f, w.width - 47), down ? p.y - 18 : p.y + 110}); // always whole
        m->setTouchPriority(-600); // ahead of the editor itself and its other buttons
        this->addChild(m, 200);
    }
    Host host() { return {[l = m_editorLayer](Command c, std::shared_ptr<macro::Macro>, int, int) { if (c != Command::Analyse) return; auto& s = Session::get(); s.snapshot(l); s.analyse(0, 0, true); }}; }
    void pick(int i) {
        auto& s = Session::get(); this->sync(true);
        if (i == 3) { Panel::create(m_editorLayer, this->host(), ui::Page::Goal)->show(); return; }
        s.mode = ::Kind(i);
        if (s.events.empty() && !s.goalOn) { Panel::create(m_editorLayer, this->host())->show(); return; }
        s.analyse(0, 0, true);
    }
    // brings the snapshot up to date; returns whether any hitbox changed
    bool sync(bool full) {
        auto& s = Session::get(); auto f = m_fields.self(); size_t n = m_editorLayer->m_objects ? m_editorLayer->m_objects->count() : 0;
        if (full || n != f->objects || s.base.world.objs.empty()) { f->objects = n; s.snapshot(m_editorLayer); return true; }
        bool ch = false; if (m_selectedObject) ch = s.refresh(m_selectedObject, m_editorLayer); else if (m_selectedObjects) for (auto o : CCArrayExt<GameObject*>(m_selectedObjects)) ch |= s.refresh(o, m_editorLayer);
        return ch;
    }
    void npUpdate(float dt) {
        auto& s = Session::get(); auto f = m_fields.self();
        if (!f->overlay) { f->overlay = Overlay::create(m_editorLayer); if (!f->overlay) return; f->overlay->editor = true; m_editorLayer->m_objectLayer->addChild(f->overlay, 9000); }
        if (auto b = longPress(typeinfo_cast<CCMenu*>(this->getChildByID("tool-menu"_spr)), f->held, dt)) { (void)b; explain(ui::kButtonHelp); }
        Frames::get().push(); if (f->placed < 3) { f->placed++; this->place(); } // the first frames, while other mods are still adding buttons
        bool playing = m_editorLayer->m_playbackMode != PlaybackMode::Not; if (playing || (!s.goalOn && s.events.empty())) return;
        // Watching the selection covers every way of moving things, including other mods' tools. Twelve times a second is enough to feel live.
        if ((f->poll += dt) < 0.08f) return; f->poll = 0;
        if (f->goalDirty && !Worker::get().busy()) { f->goalDirty = false; s.analyse(350); return; } // the flag moved while the last route was being worked out
        if (this->sync(false)) s.analyse(350); // quick numbers now, the precise pass once things settle
    }
    void undoLastAction(CCObject* o) { EditorUI::undoLastAction(o); if (this->live()) { this->sync(true); Session::get().analyse(350); } }
    void redoLastAction(CCObject* o) { EditorUI::redoLastAction(o); if (this->live()) { this->sync(true); Session::get().analyse(350); } }
    bool live() { return Session::get().goalOn || !Session::get().events.empty(); }

    CCPoint world(CCTouch* t) { return m_editorLayer->m_objectLayer->convertToNodeSpace(t->getLocation()); }
    bool ccTouchBegan(CCTouch* t, CCEvent* e) override {
        auto& s = Session::get(); auto f = m_fields.self(); auto p = this->world(t); float z = m_editorLayer->m_objectLayer->getScale();
        f->from = t->getLocation(); f->moved = false;
        this->closeMenu(); // touches on the menu itself never get here
        // finger-sized target whatever the zoom
        if (s.goalOn && m_editorLayer->m_playbackMode == PlaybackMode::Not && std::abs(p.x - float(s.goal.x) - 8) * z < 28 && p.y > s.goal.y - 14 / z && p.y < s.goal.y + 34 * std::max(1.f, .7f / z) + 14 / z) { f->drag = true; f->grab = CCPoint{float(s.goal.x), float(s.goal.y)} - p; return true; }
        return EditorUI::ccTouchBegan(t, e);
    }
    void ccTouchMoved(CCTouch* t, CCEvent* e) override {
        auto f = m_fields.self(); if (ccpDistance(f->from, t->getLocation()) > 6) f->moved = true;
        if (!f->drag) return EditorUI::ccTouchMoved(t, e);
        auto& s = Session::get(); auto p = this->world(t); if (!f->moved) return; // a tap stays a tap
        s.goal.x = p.x + f->grab.x; if (!s.base.world.platformer && !s.base.start.p[0].left) s.goal.x = std::max<double>(s.goal.x, s.base.start.p[0].x + 60); s.goal.y = std::max<double>(p.y + f->grab.y, 105); f->goalDirty = true; // keeps the spot under the finger
    }
    void ccTouchEnded(CCTouch* t, CCEvent* e) override {
        auto f = m_fields.self();
        if (f->drag) { f->drag = false; if (f->moved) { f->goalDirty = false; Session::get().analyse(); } else Panel::create(m_editorLayer, this->host(), ui::Page::Goal)->show(); return; }
        EditorUI::ccTouchEnded(t, e);
        if (!f->moved && f->overlay && f->overlay->isVisible()) this->inspect(f->overlay->hitMarker(this->world(t)));
    }
    void ccTouchCancelled(CCTouch* t, CCEvent* e) override { auto f = m_fields.self(); if (f->drag) { f->drag = false; f->goalDirty = true; return; } EditorUI::ccTouchCancelled(t, e); }
    // details of one input, beside its marker
    void inspect(int i) {
        auto f = m_fields.self(); if (f->bubble) { f->bubble->removeFromParent(); f->bubble = nullptr; } f->overlay->selected = i; auto& r = Session::get().result.report; if (i < 0 || !r || i >= int(r->events.size())) return;
        auto& ev = r->events[i]; auto& w = r->windows[i]; int base = r->checkpoints[0].tick; std::string t = fmt::format("{} {}{}\nt = {:.4f} s, tick {}\n", ev.down ? "Press" : "Release", i + 1, ev.p2 ? " (P2)" : "", (ev.tick - base) / 240.0, ev.tick - base);
        if (!w.analysed) t += "Not analysed"; else if (w.ended) t += "The run ended here, before its next input\n"; else { if (layout::unknown(w)) t += "Could not work this one out\n"; else if (w.main < 0) t += "IMPOSSIBLE at this timing\n"; else { double hz = Frames::get().hz(); auto on = layout::onScreen(w.width(), hz); t += fmt::format("{:.2f} physics frames = {:.2f} ms ({:.0f} Hz)\n{} whole frames at 240\n{:.2f} refreshes of your {:.0f} Hz screen\n", w.width(), layout::ms(w.width()), 1000 / std::max(1e-3, layout::ms(w.width())), w.ticks(), on.frames, hz); } for (auto& q : w.parts) if (w.parts.size() > 1 || w.main < 0) t += fmt::format("works from {:+.2f} to {:+.2f}\n", q.rlo, q.rhi); if (w.capLo || w.capHi) t += "Reaches search limit\n"; if (w.suspect) t += "Simulation differs here\n"; }
        auto l = CCLabelBMFont::create(t.c_str(), "chatFont.fnt"); l->setScale(0.55f); auto bg = NineSlice::create("square02b_001.png"); bg->setColor({0, 0, 0}); bg->setOpacity(170); bg->setScale(0.35f); auto sz = l->getScaledContentSize() + CCSize{12, 8}; bg->setContentSize(sz / 0.35f);
        auto n = CCNode::create(); n->addChild(bg); n->addChild(l); auto win = CCDirector::get()->getWinSize(); n->setPosition({win.width * .5f, win.height - 40 - sz.height / 2}); this->addChild(n, 150); f->bubble = n;
    }
};

class $modify(LevelEditorLayer) {
    bool init(GJGameLevel* l, bool noUI) { Recorder::get().stop(); if (!LevelEditorLayer::init(l, noUI)) return false; Session::get().open(this); return true; }
    void onPlaytest() {
        auto& s = Session::get(); s.snapshot(this); LevelEditorLayer::onPlaytest(); RunPlan p; p.trace = true; s.small = false; if (!s.macroName.empty()) { p.feed = true; p.events = s.events; p.fixes = s.fixes; } else p.record = true; Recorder::get().begin(this, std::move(p));
    }
    void onStopPlaytest() {
        auto& rec = Recorder::get(); bool on = rec.active(), own = rec.recording(); LevelEditorLayer::onStopPlaytest(); Run r; if (!on || !rec.finish(r) || !r.trace || r.trace->empty()) return;
        auto& s = Session::get(); if (own) { macro::Macro m; m.events = r.take.events; m.fixes = r.take.fixes; s.use(m, ""); } s.trace = std::move(r.trace); s.tracks = std::move(r.tracks); s.saw(r.exits, r.timed); s.trackOf.clear(); for (auto [i, t] : r.trackOf) s.trackOf[s.base.world.objs[i].id] = t; s.traceEnd = s.trace->back().tick; s.goalOn = false; s.result = {}; s.version++; s.analyse();
    }
};
class $modify(NPEditorPause, EditorPauseLayer) {
    void customSetup() override {
        EditorPauseLayer::customSetup(); auto b = CCMenuItemSpriteExtra::create(roundIcon(34), this, menu_selector(NPEditorPause::onPanel)); b->setID("panel-button"_spr); auto w = CCDirector::get()->getWinSize(); auto n = CCMenu::create(); n->setPosition({0, 0}); n->addChild(b); b->setPosition({w.width - 30, w.height / 2}); this->addChild(n, 5);
        Loader::get()->queueInMainThread([self = Ref(this), b = Ref(b)] { if (self->getParent()) settle(self, b); });
    }
    void onPanel(CCObject*) { Panel::create(m_editorLayer, static_cast<NPEditorUI*>(m_editorLayer->m_editorUI)->host())->show(); }
};
