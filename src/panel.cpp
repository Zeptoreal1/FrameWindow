#include "panel.hpp"
#include "deep.hpp"
#include "recorder.hpp"
#include <Geode/ui/GeodeUI.hpp>
#include <Geode/ui/TextInput.hpp>
#include <Geode/utils/async.hpp>
#include "beat.hpp"
#include "mender.hpp"
using namespace geode::prelude;
using ui::Id; using ui::Look; using ui::Page;

static void note(std::string const& t, NotificationIcon i = NotificationIcon::None) { Notification::create(t, i)->show(); }
static bool flag(char const* k) { return Mod::get()->getSettingValue<bool>(k); }
static std::string clock(double s) { return fmt::format("{}:{:02}", int(s) / 60, int(s) % 60); }

CCNode* roundIcon(float size) {
    CCNode* s = CircleButtonSprite::createWithSprite("np_target.png"_spr, 1.f, CircleBaseColor::Green, CircleBaseSize::Small); if (!s) s = ButtonSprite::create("H"); s->setScale(size / std::max(1.f, s->getContentHeight())); return s;
}
ui::Rect worldRect(CCNode* n) { auto s = n->getContentSize(); auto a = n->convertToWorldSpace({0, 0}), b = n->convertToWorldSpace({s.width, s.height}); return {(a.x + b.x) / 2, (a.y + b.y) / 2, std::abs(a.x - b.x), std::abs(a.y - b.y)}; }
static void collect(CCNode* n, CCNode* except, std::vector<ui::Rect>& out) {
    if (n == except || !n->isVisible()) return;
    if (typeinfo_cast<CCMenuItem*>(n)) { auto r = worldRect(n); if (r.w > 2 && r.h > 2 && r.w < 260 && r.h < 160) out.push_back(r); return; }
    if (typeinfo_cast<Slider*>(n)) { auto p = n->convertToWorldSpace({0, 0}); out.push_back({p.x, p.y, 220, 22}); return; }
    if (auto k = n->getChildren()) for (auto c : CCArrayExt<CCNode*>(k)) collect(c, except, out);
}
std::vector<ui::Rect> buttonsIn(CCNode* root, CCNode* except) { std::vector<ui::Rect> r; collect(root, except, r); return r; }
void settle(CCNode* root, CCMenuItemSpriteExtra* b) {
    auto win = CCDirector::get()->getWinSize(); auto r = worldRect(b); auto taken = buttonsIn(root, b); bool bad = r.x - r.w / 2 < 2 || r.y - r.h / 2 < 2 || r.x + r.w / 2 > win.width - 2 || r.y + r.h / 2 > win.height - 2;
    auto tight = r; tight.w -= 4; tight.h -= 4; for (auto& t : taken) bad |= ui::overlap(tight, t); if (!bad) return;
    auto spot = ui::freeSpot(r.x, r.y, 34, 34, win.width, win.height, 6, taken); auto old = b->getParent(); Ref<CCMenuItemSpriteExtra> keep(b); b->removeFromParentAndCleanup(false); if (old) old->updateLayout();
    auto m = CCMenu::create(); m->setPosition({0, 0}); m->setID("panel-menu"_spr); b->setScale(1); b->setPosition(root->convertToNodeSpace({spot.x, spot.y})); m->addChild(b); root->addChild(m, 20);
}

// one line of text
class Ask : public Popup {
public:
    static void show(char const* title, std::string const& now, int max, Function<void(std::string)> done) { auto a = new Ask; if (a->init(title, now, max, std::move(done))) { a->autorelease(); static_cast<FLAlertLayer*>(a)->show(); } else delete a; }
    bool init(char const* title, std::string const& now, int max, Function<void(std::string)> done) {
        if (!Popup::init(290.f, 130.f, "GJ_square02.png")) return false; m_done = std::move(done); this->setTitle(title); m_text = TextInput::create(240, ""); m_text->setCommonFilter(CommonFilter::Any); m_text->setMaxCharCount(max); m_text->setString(now); m_text->setPosition({145, 72}); m_mainLayer->addChild(m_text);
        auto b = CCMenuItemSpriteExtra::create(ButtonSprite::create("OK", "bigFont.fnt", "GJ_button_01.png"), this, menu_selector(Ask::onOk)); b->setPosition({145, 28}); m_buttonMenu->addChild(b); return true;
    }
    void onOk(CCObject*) { auto f = std::move(m_done); std::string t = m_text->getString(); this->onClose(nullptr); if (f) f(t); }
    TextInput* m_text = nullptr; Function<void(std::string)> m_done;
};

Panel* Panel::create(GJBaseGameLayer* l, Host h, Page page) { auto p = new Panel; if (p->init(l, std::move(h), page)) { p->autorelease(); return p; } delete p; return nullptr; }
bool Panel::init(GJBaseGameLayer* l, Host h, Page page) {
    if (!Popup::init(ui::kW, ui::kH, "GJ_square02.png")) return false; m_layer = l; m_host = std::move(h); m_page = page; this->setID("panel"_spr); this->setTitle("Hairline", "goldFont.fnt", .7f, 18.f);
    if (Recorder::get().recording()) m_page = Page::Results; m_file = Session::get().macroFile;
    m_body = CCNode::create(); m_mainLayer->addChild(m_body, 1); m_menu = CCMenu::create(); m_menu->setPosition({0, 0}); m_mainLayer->addChild(m_menu, 2); m_front = CCNode::create(); m_mainLayer->addChild(m_front, 3); rebuild(); this->scheduleUpdate(); return true;
}
CCMenuItemSpriteExtra* longPress(CCMenu* m, float& held, float dt) {
    auto i = m ? typeinfo_cast<CCMenuItemSpriteExtra*>(m->m_pSelectedItem) : nullptr; if (!i || m->m_eState != kCCMenuStateTrackingTouch) { held = 0; return nullptr; }
    if (held < 0 || (held += dt) < 0.5f) return nullptr;
    held = -1; i->unselected(); m->m_pSelectedItem = nullptr; return i;
}
void explain(ui::Help const& h) { if (*h.title) FLAlertLayer::create(nullptr, h.title, h.text, "OK", nullptr, 380.f)->show(); }
void Panel::update(float dt) {
    if (auto b = longPress(m_menu, m_held, dt)) if (size_t i = size_t(b->getTag()); i < m_items.size()) explain(ui::help(m_items[i].id, m_page, m_items[i].arg));
    if (m_menu->m_eState == kCCMenuStateTrackingTouch) return; // never take a button away from under a finger
    auto& s = Session::get(); s.tick(); auto& deep = Deep::get(); float at = deep.running() && !Worker::get().busy() ? deep.progress() : s.result.progress; for (auto& [n, w] : m_bars) n->setScaleX(std::max(0.01f, at) * w);
    // presses only mark the page as changed; it is rebuilt here, never while one of its own buttons is still running
    auto key = fmt::format("{} {} {} {}", s.version, Worker::get().busy(), Recorder::get().active(), Deep::get().running() ? int(Deep::get().progress() * 100) : Mender::get().running() ? 1000 + int(Mender::get().progress() * 100) : -1); if (key != m_seen || m_changed) rebuild();
}

ui::Model Panel::model() {
    auto& s = Session::get(); auto& rec = Recorder::get(); ui::Model m; m.page = m_page; m.editor = m_layer->m_isEditor; m.style = s.style();
    m.recording = rec.recording(); m.playing = rec.feedingOnly(); m.haveRun = !s.events.empty() || s.goalOn; m.busy = Worker::get().busy(); m.progress = s.result.progress; m.accuracy = int(s.mode); m.choose = m_choose; if (Deep::get().running()) { m.deep = true; if (!m.busy) m.progress = Deep::get().progress(); }
    m.instant = flag("instant-checkpoints"); m.autoSend = flag("auto-send");
    m.run = s.goalOn ? "Route to the flag" : s.macroName.empty() ? "Your playtest" : s.macroName; m.runInfo = m.recording || m.playing ? fmt::format("{} inputs, {}", rec.inputs(), clock(rec.ticks() / 240.0)) : fmt::format("{} inputs, {}", s.events.size(), clock(s.events.empty() ? 0 : s.events.back().tick / 240.0));
    auto& r = s.result.report; auto& q = s.result.numbers; auto st = m.style;
    if (r && q) {
        m.haveResults = true; m.counts.assign(layout::rows(st) + 1, 0); int bad = 0, dead = 0, hard = -1; for (int i = 0; i < int(r->windows.size()); i++) { auto& w = r->windows[i]; bad += w.suspect; m.checked += w.real; dead += layout::impossible(w); if (!w.analysed || w.main < 0 || w.open()) continue; m.counts[layout::rowOf(w, st)]++; if (hard < 0 || w.width() < r->windows[hard].width()) hard = i; }
        m.unit = "NaNDL precision"; auto& t = q->sol.stats; auto big = [](double v) { return v < 1e6 ? fmt::format("{:.0f}", v) : fmt::format("{:.2e}", v); };
        if (q->sol.ok) { m.value = fmt::format("{:.2f}", q->sol.L); double lg = t.logP / std::log(10.); m.facts = {{"Chance per try", lg > -6 ? fmt::format("{:.3g}%", t.success() * 100) : fmt::format("10^{:.0f}", lg)}, {"Average tries", big(t.attempts())}, {"Time per try", fmt::format("{:.2f}s", t.attemptTime)}}; } else { m.value = "-"; m.unit = q->sol.error; }
        if (hard >= 0) { auto& w = r->windows[hard]; auto v = layout::size(w, s.refined() ? layout::Style::Sub : st); m.facts.push_back({fmt::format("Hardest: #{}", hard + 1), fmt::format("{} fr, {:.2f} ms", layout::num(v), layout::ms(s.refined() ? w.width() : w.ticks()))}); m.facts.push_back({"Swift clicks", fmt::format("{}", layout::swifts(r->events))}); Session::units(); double hz = layout::rate(); auto at = layout::atRate(r->windows, hz); m.facts.push_back({fmt::format("Missable at {:.0f} FPS", hz), fmt::format("{} of {}", at.miss, at.count)}); }
        if (r->deathTick >= 0) m.warning = fmt::format("This run dies at {:.2f}s", (r->deathTick - r->checkpoints[0].tick) / 240.0); else if (s.result.noRoute) m.warning = "No route to the flag was found"; else if (dead) m.warning = bad ? fmt::format("{} impossible (x), {} differ from the game (?). Analyse with Real game settles them", dead, bad) : fmt::format("{} inputs are impossible now (x)", dead); else if (bad) m.warning = fmt::format("{} timings differ from the game (?). Analyse with Real game settles them", bad); else if (m.checked) m.warning = fmt::format("{} of {} inputs measured in the real game", m.checked, r->windows.size());
    }
    if (Mender::get().running()) m.warning = fmt::format("Fixing the macro: {:.0f}%. Play on or leave, it is saved when it is done", Mender::get().progress() * 100);
    if (m.deep) m.warning = fmt::format("MAX is at work{}: {:.0f}%. Play on or leave, it will tell you when it is done", Deep::get().sameLevel(m_layer->m_level) ? "" : " on " + Deep::get().name(), Deep::get().progress() * 100);
    m_rowFiles.clear(); auto cut = [&](int n) { m.pages = std::max(1, (n + ui::kRows - 1) / ui::kRows); m_listPage = std::clamp(m_listPage, 0, m.pages - 1); m.pageNo = m_listPage; return std::pair{m_listPage * ui::kRows, std::min(n, (m_listPage + 1) * ui::kRows)}; };
    if (m_page == Page::Macros) {
        auto& lib = Library::get(); auto& l = lib.list(); auto o = lib.order(s.levelKey, s.levelName); auto [a, b] = cut(int(o.size())); m.empty = m.editor ? "No macros yet. Import one, or record in the level." : "No macros yet. Press Record and play.";
        for (int i = a; i < b; i++) { auto& e = l[o[i]]; bool here = s.levelKey > 0 ? e.head.levelId == s.levelKey : e.head.level == s.levelName; m.rows.push_back({e.head.name, fmt::format("{} inputs  {}{}", e.head.inputs, clock(e.head.length / 240.0), e.head.complete ? "  100%" : e.head.percent > 0 ? fmt::format("  {:.0f}%", e.head.percent) : ""), e.file == m_file, !here}); m_rowFiles.push_back(e.file); if (e.file == m_file) m.selected = i - a; }
        if (m.selected < 0 && !chosen().empty()) m.selected = ui::kRows; // picked, but on another page
        auto& c = CheckpointStats::get(); double p99 = Frames::get().slowest1(); m.section = c.placed ? fmt::format("{} checkpoints, {:.1f} ms each, worst {:.1f}. Slow frames {:.0f} ms", c.placed, c.total / std::max(1, c.placed + c.failed), c.worst, p99) : m.selected >= 0 ? "Grey names are from other levels" : "";
    } else if (m_page == Page::Edit) {
        m.title = m_edit.name; m.dirty = m_dirty; auto [a, b] = cut(int(m_edit.events.size())); m.selected = m_input; m.empty = "No inputs";
        for (int i = a; i < b; i++) { auto& e = m_edit.events[i]; auto n = m_edit.notes.find(e.tick); m.rows.push_back({fmt::format("#{} {}{}{}", i + 1, (e.button == sim::kGoLeft ? "Left " : e.button == sim::kGoRight ? "Right " : "") + std::string(e.down ? e.button ? "press" : "Press" : e.button ? "release" : "Release"), e.p2 ? " P2" : "", n == m_edit.notes.end() ? "" : ": " + n->second), fmt::format("frame {}{}  {:.3f}s", e.tick, e.frac > 0 ? fmt::format("{:.2f}", e.frac).substr(1) : "", (e.tick + e.frac) / 240), i == m_input}); }
        int f = m_input >= 0 && m_input < int(m_edit.events.size()) ? m_edit.events[m_input].tick : 0; m.section = m_end < (1 << 30) ? fmt::format("Re-record {} to {}", f, m_end) : fmt::format("Re-record from {}", f);
    } else if (m_page == Page::Goal) {
        m.flag = s.goalOn; m.target = fmt::format("{} frame{}", s.goalTicks, s.goalTicks == 1 ? "" : "s"); m.section = s.x0 < -1e8 ? "Whole level" : fmt::format("Section {:.0f} to {:.0f}", s.x0, s.x1); auto& a = s.result.advice; auto [x, y] = cut(int(a.size()));
        m.empty = !m.haveRun ? "Place the flag, or playtest a run first." : s.result.adviceReady ? "Everything here already matches the target." : "Press Suggest to see what to move."; for (int i = x; i < y; i++) m.rows.push_back({a[i].text, "", false, false, a[i].object != 0});
    } else if (m_page == Page::Options) {
        m.markers = flag("overlay"); m.counter = flag("counter"); m.comments = flag("comments"); m.future = flag("show-future"); m.free = flag("show-open"); m.drift = flag("drift-fix"); auto f = Mod::get()->getSettingValue<std::string>("frame-style"); m.frames = f == "Auto" ? fmt::format("Auto: {}", st == layout::Style::Tight ? "half frames" : st == layout::Style::Wide ? "9+ frames" : layout::sub(st) ? "sub-frame" : "whole") : f;
        m.size = fmt::format("{:.0f}%", Mod::get()->getSettingValue<double>("marker-scale") * 100); { Session::units(); double hz = layout::rate(); m.screen = std::abs(hz - 240) > .01 ? fmt::format("{:.0f} FPS", hz) : std::string("240, physics"); m.rate = "Shown after an analysis"; if (r) { auto at = layout::atRate(r->windows, hz); m.rate = !at.count ? "No timed inputs" : at.miss ? fmt::format("{} of {} inputs under 1 frame", at.miss, at.count) : "Every window is 1 frame or more"; } }
    }
    return m;
}
void Panel::rebuild() {
    auto& s = Session::get(); m_seen = fmt::format("{} {} {} {}", s.version, Worker::get().busy(), Recorder::get().active(), Deep::get().running() ? int(Deep::get().progress() * 100) : Mender::get().running() ? 1000 + int(Mender::get().progress() * 100) : -1); m_changed = false; m_items = ui::build(model()); paint(m_items, m_body, m_front, m_menu, m_bars, this, menu_selector(Panel::onPress));
}
void paint(std::vector<ui::Item> const& items, CCNode* body, CCNode* front, CCMenu* menu, std::vector<std::pair<CCNode*, float>>& bars, CCObject* target, SEL_MenuHandler press) {
    body->removeAllChildren(); front->removeAllChildren(); menu->removeAllChildren(); bars.clear();
    auto text = [](std::string const& t, float x, float y, float w, float k, ui::Align a, ccColor3B c, char const* font) { auto l = CCLabelBMFont::create(t.c_str(), font); l->setScale(k); l->limitLabelWidth(w, k, 0.05f); l->setAnchorPoint({a == ui::Align::Left ? 0 : a == ui::Align::Right ? 1 : .5f, .5f}); l->setPosition({x, y + 0.5f}); l->setColor(c); return l; };
    auto slab = [](char const* img, float w, float h, float k) { auto b = NineSlice::create(img); b->setScale(k); b->setContentSize({w / k, h / k}); return b; };
    for (size_t i = 0; i < items.size(); i++) {
        auto& it = items[i]; CCNode* face = nullptr; ccColor3B white{255, 255, 255};
        switch (it.kind) {
        case ui::Kind::Box: { auto b = slab("square02b_001.png", it.w, it.h, 0.5f); b->setColor({0, 0, 0}); b->setOpacity(85); b->setPosition({it.x, it.y}); body->addChild(b); break; }
        case ui::Kind::Text: { bool gold = it.look == Look::Gold; ccColor3B c = it.look == Look::Soft ? ccColor3B{190, 205, 235} : it.look == Look::Custom ? ccColor3B{it.c.r, it.c.g, it.c.b} : white; front->addChild(text(it.s, it.x, it.y, it.w, it.scale, it.align, c, gold ? "goldFont.fnt" : "bigFont.fnt")); break; }
        case ui::Kind::Bar: {
            auto back = CCLayerColor::create({0, 0, 0, 90}, it.w, it.h); back->setPosition({it.x - it.w / 2, it.y - it.h / 2}); body->addChild(back, 1); auto f = CCLayerColor::create({it.c.r, it.c.g, it.c.b, 255}, 1, it.h); if (it.arg == 0) f->setColor({120, 255, 120}); f->ignoreAnchorPointForPosition(false); f->setAnchorPoint({0, 0}); f->setPosition(back->getPosition()); f->setScaleX(it.w * std::max(it.arg ? 0.f : .01f, it.scale)); body->addChild(f, 2); if (it.arg == 0) bars.push_back({f, it.w}); break; }
        case ui::Kind::Button: {
            char const* img = it.look == Look::Green ? "GJ_button_01.png" : it.look == Look::Blue ? "GJ_button_02.png" : it.look == Look::Red ? "GJ_button_06.png" : it.look == Look::Dark ? "GJ_button_05.png" : "GJ_button_04.png";
            face = CCNode::create(); face->setContentSize({it.w, it.h}); auto b = slab(img, it.w, it.h, 0.6f); b->setPosition({it.w / 2, it.h / 2}); face->addChild(b); face->addChild(text(it.s, it.w / 2, it.h / 2 + 0.5f, it.w - 8, it.scale, ui::Align::Centre, white, "bigFont.fnt"), 1); break; }
        case ui::Kind::Toggle: {
            face = CCNode::create(); face->setContentSize({it.w, it.h}); if (auto c = CCSprite::createWithSpriteFrameName(it.on ? "GJ_checkOn_001.png" : "GJ_checkOff_001.png")) { c->setScale(18 / c->getContentHeight()); c->setPosition({10, it.h / 2}); face->addChild(c); } face->addChild(text(it.s, 23, it.h / 2, it.w - 24, it.scale, ui::Align::Left, white, "bigFont.fnt")); break; }
        case ui::Kind::Row: { face = CCNode::create(); face->setContentSize({it.w, it.h}); auto c = CCLayerColor::create(it.on ? ccColor4B{70, 190, 90, 120} : ccColor4B{255, 255, 255, GLubyte(it.arg % 2 ? 16 : 28)}, it.w, it.h); face->addChild(c); break; }
        }
        if (face) { auto b = CCMenuItemSpriteExtra::create(face, target, press); b->m_scaleMultiplier = it.kind == ui::Kind::Row ? 1.f : 1.08f; b->setTag(int(i)); b->setPosition({it.x, it.y}); (it.kind == ui::Kind::Row ? menu->addChild(b, -1) : menu->addChild(b)); }
    }
}
void Panel::onPress(CCObject* o) { size_t i = size_t(o->getTag()); if (i < m_items.size()) { auto it = m_items[i]; m_changed = true; act(it.id, it.arg); } }
std::string Panel::chosen() { for (auto& e : Library::get().list()) if (e.file == m_file) return m_file; return ""; }
void Panel::act(Id id, int arg) {
    auto& s = Session::get(); auto m = Mod::get(); auto& lib = Library::get(); auto flip = [&](char const* k) { m->setSettingValue<bool>(k, !m->getSettingValue<bool>(k)); };
    auto go = [&](Page p) { m_page = p; m_listPage = 0; }; auto run = [&](Command c, std::shared_ptr<macro::Macro> x = nullptr, int a = 1 << 30, int b = 1 << 30) { Ref<Panel> keep(this); if (m_host.run) m_host.run(c, x, a, b); };
    auto open = [&]() -> std::shared_ptr<macro::Macro> { auto f = chosen(); auto x = std::make_shared<macro::Macro>(); if (f.empty()) { note("Pick a macro from the list first"); return nullptr; } if (!lib.load(f, *x)) { note("That macro could not be read", NotificationIcon::Error); return nullptr; } return x; };
    int choosing = std::exchange(m_choose, 0); // any other button closes the question
    if (m_page == Page::Edit && id != Id::PickRow && id != Id::PagePrev && id != Id::PageNext) return editPage(id);
    if (id == Id::Flag || id == Id::GoalMinus || id == Id::GoalPlus || id == Id::Section || id == Id::Suggest || id == Id::Apply || id == Id::ImportLevel) return goalPage(id, arg);
    switch (id) {
    case Id::TabResults: go(Page::Results); break; case Id::TabMacros: case Id::GoMacros: go(Page::Macros); break; case Id::TabGoal: go(Page::Goal); break; case Id::TabOptions: go(Page::Options); break;
    case Id::Record: run(Command::Record); break; case Id::Stop: run(Command::Stop); m_file = s.macroFile; break;
    case Id::Analyse: if (s.events.empty() && !s.goalOn) return note("Record a run or pick a macro first"); m_choose = 1; break;
    case Id::AnalyseRow: if (open()) m_choose = 2; break;
    case Id::PickMode: {
        if (!choosing) return; auto kind = ::Kind(std::clamp(arg, 0, 3)); auto& deep = Deep::get(); auto x = choosing == 2 ? open() : nullptr; if (choosing == 2 && !x) return;
        if (choosing == 1 && kind == ::Kind::Max && deep.working(s, m_layer->m_level)) return note("MAX is still working on this run");
        if (deep.running() && deep.sameLevel(m_layer->m_level)) deep.stop(); s.mode = kind; go(Page::Results);
        if (kind == ::Kind::Real) { if (m_layer->m_isEditor) return; if (x) s.use(*x, m_file); return run(Command::Real, x); }
        if (x) { s.use(*x, m_file); run(Command::Analyse, x); } else if (s.trace && !m_layer->m_isEditor) s.analyse(0, 0, true); else run(Command::Analyse);
        break; }
    case Id::CancelPick: break;
    case Id::AutoBeat: if (AutoBeat::get().ask(m_layer->m_level)) { m_file = lib.list().front().file; m_listPage = 0; } break;
    case Id::Instant: flip("instant-checkpoints"); break; case Id::AutoSend: flip("auto-send"); break;
    case Id::PagePrev: m_listPage--; break; case Id::PageNext: m_listPage++; break;
    case Id::PickRow: if (m_page == Page::Macros) { if (arg < int(m_rowFiles.size())) m_file = m_rowFiles[arg]; } else m_input = m_listPage * ui::kRows + arg; break;
    case Id::Play: if (m_layer->m_isEditor) return note("Playback runs in the level, not in the editor"); if (auto x = open()) run(Command::Play, x); break;
    case Id::Edit: if (auto x = open()) { m_edit = std::move(*x); m_editFile = m_file; m_dirty = false; m_input = m_edit.events.empty() ? -1 : 0; m_end = 1 << 30; go(Page::Edit); } break;
    case Id::Rename: if (auto x = open()) Ask::show("Rename", x->name, 48, [self = Ref(this), f = m_file](std::string t) { if (t.empty()) return; bool used = Session::get().macroFile == f; if (!Library::get().rename(f, t)) return note("Could not rename it", NotificationIcon::Error); self->m_file = Library::get().list().front().file; if (used) { Session::get().macroFile = self->m_file; Session::get().macroName = Library::get().list().front().head.name; } self->m_changed = true; }); break;
    case Id::Duplicate: if (auto f = chosen(); !f.empty()) { if (lib.duplicate(f)) { m_file = lib.list().front().file; m_listPage = 0; } else note("Could not copy it", NotificationIcon::Error); } break;
    case Id::Delete: if (auto x = open()) createQuickPopup("Delete macro", fmt::format("Delete <cy>{}</c>? This cannot be undone.", x->name), "Cancel", "Delete", [self = Ref(this), f = m_file](FLAlertLayer*, bool yes) { if (!yes) return; if (!Library::get().remove(f)) note("Could not delete it", NotificationIcon::Error); self->m_file.clear(); self->m_changed = true; }); break;
    case Id::Import: {
        file::FilePickOptions o; o.filters.push_back({"Macros", {"*.npm", "*.gdr", "*.gdr2", "*.json", "*.txt", "*.cml"}});
        async::spawn(file::pick(file::PickMode::OpenFile, o), [self = Ref(this)](file::PickResult r) {
            if (r.isErr()) return note(r.unwrapErr(), NotificationIcon::Error); auto p = r.unwrap(); if (!p) return; macro::Macro x; std::string e, f; if (!Library::get().import(*p, x, e)) return note(e, NotificationIcon::Error);
            auto& s = Session::get(); if (x.level.empty()) { x.level = s.levelName; x.levelId = s.levelKey; } if (!Library::get().add(x, f)) return note("Could not save it", NotificationIcon::Error); self->m_file = f; self->m_listPage = 0; self->m_page = Page::Macros; self->m_changed = true; note(fmt::format("Imported {} inputs", x.events.size()), NotificationIcon::Success);
        }); break; }
    case Id::ExportRow: if (auto x = open()) createQuickPopup("Export macro", "<cg>GDR2</c> opens in other bots.\n<cy>Full</c> also keeps comments and drift-proof data, for this mod.", "Full", "GDR2", [x](FLAlertLayer*, bool gdr) {
            file::FilePickOptions o; o.defaultPath = macro::safeName(x->name) + (gdr ? ".gdr2" : ".npm"); o.filters.push_back({"Macro", {gdr ? "*.gdr2" : "*.npm"}});
            async::spawn(file::pick(file::PickMode::SaveFile, o), [x, gdr](file::PickResult p) { if (p.isErr()) return note(p.unwrapErr(), NotificationIcon::Error); auto f = p.unwrap(); if (!f) return; auto r = file::writeBinary(*f, gdr ? formats::writeGdr2(x->events, x->level, x->levelId, GEODE_COMP_GD_VERSION) : macro::save(*x)); if (r.isErr()) note("Could not write the file", NotificationIcon::Error); else note("Exported", NotificationIcon::Success); });
        }); break;
    case Id::Export: {
        if (!s.result.report) return note("Nothing to export yet"); file::FilePickOptions o; o.defaultPath = "hairline.json"; o.filters.push_back({"JSON", {"*.json"}});
        async::spawn(file::pick(file::PickMode::SaveFile, o), [r = s.result.report, c = s.calc(), name = s.levelName, ref = s.fine() || flag("calc-refined"), extra = s.checkNotes()](file::PickResult p) { if (p.isErr()) return note(p.unwrapErr(), NotificationIcon::Error); auto f = p.unwrap(); if (!f) return; if (file::writeString(*f, formats::exportJson(*r, c, ref, name, extra)).isErr()) return note("Could not write the file", NotificationIcon::Error); (void)file::writeString(Mod::get()->getSaveDir() / "last-export.csv", formats::exportCsv(*r)); note("Exported", NotificationIcon::Success); }); break; }
    case Id::OptMarkers: flip("overlay"); break; case Id::OptCounter: flip("counter"); break; case Id::OptComments: flip("comments"); break; case Id::OptFuture: flip("show-future"); s.version++; break; case Id::OptFree: flip("show-open"); s.version++; break; case Id::OptDrift: flip("drift-fix"); break;
    case Id::OptFrames: { auto f = m->getSettingValue<std::string>("frame-style"); m->setSettingValue<std::string>("frame-style", f == "Auto" ? "Whole frames" : f == "Whole frames" ? "Sub-frame (CBF)" : "Auto"); s.version++; if (s.result.report) s.analyse(0, 0, true); break; }
    case Id::RateMinus: case Id::RatePlus: m->setSettingValue<int64_t>("screen-hz", layout::nextRate(int(m->getSettingValue<int64_t>("screen-hz")), id == Id::RatePlus ? 1 : -1)); s.version++; break;
    case Id::SizeMinus: case Id::SizePlus: m->setSettingValue<double>("marker-scale", std::clamp(m->getSettingValue<double>("marker-scale") + (id == Id::SizePlus ? .1 : -.1), .5, 2.5)); s.version++; break;
    case Id::More: openSettingsPopup(m); break;
    default: break;
    }
}
void Panel::save() {
    if (!Library::get().write(m_editFile, m_edit)) return note("Could not save it", NotificationIcon::Error); m_dirty = false; auto& s = Session::get(); if (s.macroFile == m_editFile) s.use(m_edit, m_editFile); note("Saved", NotificationIcon::Success); m_changed = true;
}
void Panel::editPage(Id id) {
    auto& e = m_edit; auto& i = m_input; bool any = i >= 0 && i < int(e.events.size()); auto turn = [&] { m_dirty = true; m_listPage = std::max(0, i) / ui::kRows; };
    switch (id) {
    case Id::Back: if (!m_dirty) { m_page = Page::Macros; m_listPage = 0; break; } createQuickPopup("Unsaved changes", "Save the changes to this macro?", "Discard", "Save", [self = Ref(this)](FLAlertLayer*, bool yes) { if (yes) self->save(); self->m_page = Page::Macros; self->m_listPage = 0; self->m_changed = true; }); break;
    case Id::Save: if (m_dirty) save(); break;
    case Id::Minus10: case Id::Minus1: case Id::Plus1: case Id::Plus10: if (any) { i = macro::move(e, i, id == Id::Minus10 ? -10 : id == Id::Minus1 ? -1 : id == Id::Plus1 ? 1 : 10); turn(); } break;
    case Id::Flip: if (any) { macro::flip(e, i); turn(); } break;
    case Id::Add: { int t = any ? e.events[i].tick + 5 : 0; if (any && i + 1 < int(e.events.size())) t = std::min(t, (e.events[i].tick + e.events[i + 1].tick + 1) / 2); i = macro::insert(e, t, !(any && e.events[i].down), any && e.events[i].p2, any ? e.events[i].button : 0); turn(); break; }
    case Id::DelInput: if (any) { i = macro::erase(e, i); turn(); } break;
    case Id::Note: if (any) { int t = e.events[i].tick; auto n = e.notes.find(t); Ask::show("Comment", n == e.notes.end() ? "" : n->second, 40, [self = Ref(this), t](std::string x) { if (x.empty()) self->m_edit.notes.erase(t); else self->m_edit.notes[t] = x; self->m_dirty = self->m_changed = true; }); } break;
    case Id::SetEnd: if (any) m_end = m_end == e.events[i].tick ? 1 << 30 : e.events[i].tick; break;
    case Id::Rerecord: {
        if (m_layer->m_isEditor) return note("Re-recording runs in the level, not in the editor"); if (!any) return; int from = e.events[i].tick; if (m_end <= from) return note("The end has to be after the selected input");
        createQuickPopup("Re-record", m_end < (1 << 30) ? fmt::format("The macro plays up to frame <cy>{}</c>, you play until <cy>{}</c>, then it carries on. The result is saved as a new macro.", from, m_end) : fmt::format("The macro plays up to frame <cy>{}</c>, then you take over. The result is saved as a new macro.", from), "Cancel", "Start", [self = Ref(this), from](FLAlertLayer*, bool yes) { if (yes && self->m_host.run) self->m_host.run(Command::Rerecord, std::make_shared<macro::Macro>(self->m_edit), from, self->m_end); }); break; }
    default: break;
    }
}
void Panel::goalPage(Id id, int arg) {
    auto& s = Session::get(); auto ed = m_layer->m_isEditor ? static_cast<LevelEditorLayer*>(m_layer) : nullptr; if (!ed) return;
    switch (id) {
    case Id::Flag:
        if (s.goalOn) { s.removeGoal(); break; } { auto win = CCDirector::get()->getWinSize(); auto p = m_layer->m_objectLayer->convertToNodeSpace({win.width * .6f, win.height * .55f}); s.snapshot(m_layer); bool any = s.base.world.platformer || s.base.start.p[0].left; s.goal = {any ? double(p.x) : std::max<double>(p.x, s.base.start.p[0].x + 60), std::max<double>(p.y, 105), 45}; s.goalOn = true; s.result = {}; s.version++; s.analyse(); note("Drag the flag to where the route should end"); } break;
    case Id::GoalMinus: case Id::GoalPlus: s.goalTicks = std::clamp(s.goalTicks + (id == Id::GoalPlus ? 1 : -1), 1, 20); break;
    case Id::Section: {
        auto sel = ed->m_editorUI->getSelectedObjects(); if (!sel || sel->count() < 2) { s.x0 = -1e9; s.x1 = 1e9; note("Whole level. Select 2 or more objects to use a section."); break; }
        s.x0 = 1e9; s.x1 = -1e9; for (auto o : CCArrayExt<GameObject*>(sel)) { s.x0 = std::min<double>(s.x0, o->getPositionX()); s.x1 = std::max<double>(s.x1, o->getPositionX()); } break; }
    case Id::Suggest: if (!s.result.report) return note("Place the flag or analyse a run first"); s.analyse(0, s.goalTicks); break;
    case Id::Apply: {
        auto& a = s.result.advice; size_t i = size_t(m_listPage * ui::kRows + arg); if (i >= a.size()) return; auto it = s.index.find(int(a[i].object)); if (it == s.index.end()) return; auto obj = Ref(s.source[it->second]); auto d = a[i];
        createQuickPopup("Apply suggestion", fmt::format("Move this object by <cy>{:+g}, {:+g}</c> units?", d.dx, d.dy), "Cancel", "Apply", [obj, ed, d, self = Ref(this)](FLAlertLayer*, bool yes) { if (!yes || !obj->getParent()) return; ed->addToUndoList(UndoObject::create(obj, UndoCommand::Transform), false); ed->m_editorUI->moveObject(obj, {d.dx, d.dy}); auto& s = Session::get(); s.refresh(obj, ed); s.analyse(); self->m_changed = true; }); break; }
    case Id::ImportLevel: {
        file::FilePickOptions o; o.filters.push_back({"Level", {"*.gmd", "*.gdlvl"}});
        async::spawn(file::pick(file::PickMode::OpenFile, o), [](file::PickResult p) { if (p.isErr()) return note(p.unwrapErr(), NotificationIcon::Error); auto f = p.unwrap(); if (!f) return; auto t = file::readString(*f); std::string name, l; if (t.isOk()) { std::string x = t.unwrap(); if (x.starts_with("H4sI")) x = ZipUtils::decompressString(x, false, 0); /* .gdlvl: the same, packed once more */ l = formats::levelStringFromGmd(x, name); } if (l.empty()) return note("Not a readable level file", NotificationIcon::Error); auto v = GameLevelManager::sharedState()->createNewLevel(); v->m_levelString = l; v->m_levelName = name.empty() ? "Imported" : name; note("Added to My Levels", NotificationIcon::Success); }); break; }
    default: break;
    }
}
