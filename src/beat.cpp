#include "beat.hpp"
#include "deep.hpp"
#include "library.hpp"
#include "panel.hpp"
#include <Geode/modify/MenuLayer.hpp>
#include <Geode/ui/OverlayManager.hpp>
using namespace geode::prelude;
using Is = ui::Beat::Is;
static constexpr char const* kSeparate = "gdsolver.solver"; // the mod of its own that this used to need
static constexpr double kOffer = 20;                        // seconds the card stays when it is done
static void note(std::string const& t, NotificationIcon i = NotificationIcon::Info) { Notification::create(t, i)->show(); }
// The separate mod is not needed any more. Only ever removed when the player says so; its solutions stay on the phone.
static bool offerRemoval(std::string const& more) {
    auto mod = Loader::get()->getInstalledMod(kSeparate); if (!mod || !mod->shouldLoad()) return false;
    createQuickPopup("Remove GD Solver?", "The separate <cy>GD Solver</c> mod is still installed. It is part of Hairline now." + more, "Not now", "Remove", 380.f, [mod](FLAlertLayer*, bool yes) {
        if (!yes) return; if (auto r = mod->uninstall(); r.isErr()) return note("It could not be removed: " + r.unwrapErr(), NotificationIcon::Error);
        createQuickPopup("GD Solver removed", "It is gone after a <cg>restart</c> of the game.", "Later", "Restart", [](FLAlertLayer*, bool now) { if (now) game::restart(true); });
    });
    return true;
}
static void say(char const* text) { FLAlertLayer::create(nullptr, "Auto beat", text, "OK", nullptr, 380.f)->show(); }

AutoBeat& AutoBeat::get() {
    static auto a = [] {
        auto a = new AutoBeat; auto& l = solverhost::listener();
        l.solved = [a](std::string file) { a->m_told = true; bool ok = a->m_level && a->add(file, a->m_level); a->m_beat.is = Is::Beaten; a->m_beat.done = 1; a->m_beat.note = ok ? "It is in your macros" : "It could not be saved"; a->m_left = kOffer; if (!solverhost::hidden()) note(ok ? "Beaten! The run is in your macros" : "Beaten, but the run could not be saved", ok ? NotificationIcon::Success : NotificationIcon::Error); };
        l.failed = [a](double percent) { a->m_told = true; a->m_beat.is = Is::Stuck; a->m_beat.done = float(percent / 100); a->m_beat.note = a->m_beat.keeps ? "Its best run is kept" : "No way through yet"; a->m_left = kOffer; };
        l.dropped = [a] { if (!a->m_told) note(a->m_beat.keeps ? "Auto beat stopped. It can go on from where it was" : "Auto beat stopped"); };
        return a;
    }();
    return *a;
}

// ---- the macro library
static bool existing(std::vector<sim::Event> const& ev, int id, std::string const& level) { // already there, under whatever name
    auto& lib = Library::get(); for (auto& e : lib.list()) if (e.head.levelId == id && (id > 0 || e.head.level == level) && e.head.inputs == ev.size()) { macro::Macro m; if (lib.load(e.file, m) && m.events == ev) return true; } return false;
}
int AutoBeat::look(GJGameLevel* level) { // 0: nothing found, 1: added, 2: everything found is in the library already
    int id = level ? level->m_levelID.value() : 0; if (id <= 0) return 0; int found = 0; std::vector<std::filesystem::path> where; // levels of your own have no number, so a file could belong to any of them
    if (solverhost::available()) where.push_back(solverhost::folder()); if (auto mod = Loader::get()->getInstalledMod(kSeparate)) where.push_back(mod->getSaveDir().string());
    for (auto& dir : where) for (char const* end : {"_dp.txt", "_coins.txt"}) {
        macro::Macro m; std::string error, file; auto path = dir / fmt::format("solution_lv{}{}", id, end); std::error_code none; if (!std::filesystem::exists(path, none)) continue; if (!Library::get().import(path.string(), m, error)) { log::warn("{}", error); continue; }
        if (existing(m.events, id, level->m_levelName)) { found = std::max(found, 2); continue; } if (this->add(path.string(), level)) return 1;
    }
    return found;
}
bool AutoBeat::add(std::string const& path, GJGameLevel* level) {
    macro::Macro m; std::string error, file; if (!Library::get().import(path, m, error)) { log::warn("{}", error); return false; } int id = level->m_levelID.value();
    if (existing(m.events, id, level->m_levelName)) { for (auto& e : Library::get().list()) if (e.head.levelId == id && e.head.inputs == m.events.size()) { macro::Macro o; if (Library::get().load(e.file, o) && o.events == m.events) { m_file = e.file; return true; } } }
    m.name = fmt::format("{} auto beat{}", std::string(level->m_levelName), path.ends_with("_coins.txt") ? " coins" : ""); m.level = level->m_levelName; m.levelId = id; m.twoPlayer = level->m_twoPlayerMode; m.complete = true; m.percent = 100; m.created = 0;
    if (!Library::get().add(m, file)) return false; m_file = file; return true;
}
bool AutoBeat::fetch(GJGameLevel* level) { return this->look(level) == 1; }
std::string AutoBeat::toPlay(GJGameLevel* level) { if (m_play.empty() || !level || level != m_level.data()) return ""; return std::exchange(m_play, ""); }

// ---- the button
bool AutoBeat::ask(GJGameLevel* level) {
    int r = this->look(level); if (r == 1) { note("Auto beat run added", NotificationIcon::Success); return true; }
    if (offerRemoval(" Auto beat only works without it.")) return false;
    if (!solverhost::available()) { say("Auto beat needs the <cy>64-bit</c> version of the game. Everything else in Hairline works here."); return false; }
    auto f = solverhost::facts(level); if (!f.read) { say("The level's data could not be read."); return false; } if (f.platformer) { say("Platformer levels are not supported by Auto beat."); return false; }
    std::string t = r == 2 ? "This level has an auto beat run already, it is in the list. Look for <cy>another</c>?" : "Finds a run through this level by itself, on your phone. Easy levels take a minute, hard ones can take <cy>hours</c>, and some it cannot beat.";
    t += "\nYou can put it in the <cg>background</c> and use the menus while it works."; if (f.twoPlayer) t += "\n<co>Two-player levels often do not work out.</c>"; else if (f.random) t += "\n<co>This level has random parts, so the run may not work every time.</c>";
    createQuickPopup("Auto beat", t, "Cancel", "Start", 380.f, [this, keep = Ref(level), f](FLAlertLayer*, bool yes) {
        if (!yes) return; if (!f.partial) return this->begin(keep, f, false);
        createQuickPopup("Auto beat", "It has worked on this level before. <cg>Go on</c> from its best run so far, or start over?", "Go on", "Start over", [this, keep, f](FLAlertLayer*, bool over) { this->begin(keep, f, !over); });
    });
    return false;
}
void AutoBeat::begin(GJGameLevel* level, solverhost::Facts const& f, bool carryOn) {
    this->remove(); m_level = level; m_file.clear(); m_play.clear(); m_told = false; m_beat = {}; m_beat.level = level->m_levelName; m_beat.keeps = level->m_levelID.value() > 0; m_left = 0; if (!m_driven) { m_driven = true; CCDirector::get()->getScheduler()->scheduleUpdateForTarget(this, 0, false); }
    if (auto s = CCDirector::get()->getRunningScene()) if (auto p = s->getChildByType<Panel>(0)) p->removeFromParent();
    solverhost::start(level, f, carryOn);
}

// ---- what is on screen
void AutoBeat::remove() { if (m_root) m_root->removeFromParent(); m_root = nullptr; m_body = m_front = nullptr; m_menu = nullptr; m_watch = nullptr; m_bars.clear(); m_items.clear(); m_seen.clear(); m_shown = Shown::Nothing; }
void AutoBeat::place(Shown s, CCNode* parent) {
    if (m_shown == s && m_root && m_root->getParent() == parent) return; this->remove(); auto win = CCDirector::get()->getWinSize(); m_shown = s; m_root = CCNode::create(); m_root->setID("auto-beat"_spr); CCSize size = s == Shown::Page ? CCSize{ui::kW, ui::kH} : s == Shown::Watch ? CCSize{ui::kWatchW, ui::kWatchH} : s == Shown::Strip ? CCSize{ui::kStripW, ui::kStripH} : CCSize{ui::kBeatW, ui::kBeatH};
    auto holder = CCNode::create(); holder->setContentSize(size); holder->setAnchorPoint({0, 0}); m_root->addChild(holder);
    if (s == Shown::Page) {
        if (auto sky = CCSprite::create("game_bg_01_001.png")) { sky->setAnchorPoint({0, 0}); auto c = sky->getContentSize(); sky->setScaleX(win.width / std::max(1.f, c.width)); sky->setScaleY(win.height / std::max(1.f, c.height)); sky->setColor({20, 70, 190}); m_root->addChild(sky, -1); }
        auto bg = NineSlice::create("GJ_square02.png"); bg->setContentSize(size); bg->setPosition(size / 2); holder->addChild(bg); auto title = CCLabelBMFont::create("Auto beat", "goldFont.fnt"); title->setScale(0.7f); title->setPosition({size.width / 2, size.height - 20}); holder->addChild(title);
        float k = std::min(1.f, (win.height - 8) / size.height); holder->setScale(k); holder->setPosition({(win.width - size.width * k) / 2, (win.height - size.height * k) / 2});
    } else if (s == Shown::Watch) {
        if ((m_watch = Watch::create())) m_root->addChild(m_watch, -1); float k = std::min(1.f, (win.width - 12) / size.width); holder->setScale(k); holder->setPosition({(win.width - size.width * k) / 2, 5});
    } else if (s == Shown::Strip) holder->setPosition({(win.width - size.width) / 2, 6});
    else { auto bg = NineSlice::create("square02b_001.png"); bg->setColor({22, 26, 58}); bg->setOpacity(240); bg->setScale(0.35f); bg->setContentSize(size / 0.35f); bg->setPosition(size / 2); holder->addChild(bg); holder->setPosition({4, win.height - 4 - size.height}); }
    m_body = CCNode::create(); holder->addChild(m_body, 1); m_menu = CCMenu::create(); m_menu->setPosition({0, 0}); holder->addChild(m_menu, 2); m_front = CCNode::create(); holder->addChild(m_front, 3); m_root->setZOrder(s == Shown::Card ? 100 : 90); parent->addChild(m_root); m_menu->setTouchPriority(s == Shown::Card ? -1000 : -130); // the page: just ahead of the level's own buttons
}
void AutoBeat::fill(ui::Beat const& b) {
    if (!m_root || (m_menu && m_menu->m_eState == kCCMenuStateTrackingTouch)) return; // never take a button away from under a finger
    auto key = fmt::format("{} {} {} {} {} {} {} {}", int(b.is), int(b.done * 1000), m_shown == Shown::Page || m_shown == Shown::Watch ? int(b.step * 100) : 0, m_shown == Shown::Page || m_shown == Shown::Watch ? int(b.seconds) : 0, b.round, ui::beatStep(b), int(std::ceil(b.left)), int(m_shown)); if (key == m_seen) return; m_seen = key;
    m_items = m_shown == Shown::Page ? ui::beatPage(b) : m_shown == Shown::Watch ? ui::beatWatch(b) : m_shown == Shown::Strip ? ui::beatStrip(b) : ui::beatCard(b); paint(m_items, m_body, m_front, m_menu, m_bars, this, menu_selector(AutoBeat::onPress));
    if (m_shown == Shown::Card) m_menu->setTouchPriority(-1000);
}
void AutoBeat::update(float) {
    auto now = std::chrono::steady_clock::now(); double dt = std::min(.25, std::chrono::duration<double>(now - m_last).count()); m_last = now; auto st = solverhost::state(); auto pl = PlayLayer::get(); auto& b = m_beat;
    if (st.solving && b.is == Is::Working) { b.done = std::max(st.level, 0.f); b.step = st.search; b.round = st.round; b.seconds = st.seconds; b.searching = st.running; b.section = st.section; b.phase = st.phase; }
    if (st.alive && !solverhost::hidden()) { // it has the screen
        auto scene = pl ? pl->getParent() : nullptr; if (!scene) return this->remove(); bool stuck = b.is == Is::Stuck && !st.solving && !st.showing;
        auto seen = st.solving ? solverhost::lastTry() : nullptr; if (st.solving && seen) { this->place(Shown::Watch, scene); if (m_watch) m_watch->run(pl, dt, seen); } else if (st.solving || stuck) this->place(Shown::Page, scene); else if (st.showing) this->place(Shown::Strip, scene); else return this->remove(); return this->fill(b);
    }
    bool offer = b.is != Is::Working && m_left > 0; if (!solverhost::hidden() && !offer) return this->remove();
    if (offer && pl && !pl->m_isPaused) { if (m_shown == Shown::Card) m_root->setVisible(false); return; } // nobody can answer in the middle of an attempt: the clock waits
    this->place(Shown::Card, OverlayManager::get()); m_root->setVisible(true); m_root->setPosition({0, Deep::get().cardUp() ? -58.f : 0}); if (offer) { m_left -= dt; b.left = std::max(0., m_left); b.offer = kOffer; if (m_left <= 0) return this->remove(); }
    this->fill(b); if (offer && !m_bars.empty()) m_bars[0].first->setScaleX(float(b.left / b.offer) * m_bars[0].second);
}
void AutoBeat::onPress(CCObject* o) {
    size_t i = size_t(o->getTag()); if (i >= m_items.size()) return; auto id = m_items[i].id;
    Loader::get()->queueInMainThread([this, id] { // the button is done with by then
        auto stop = [this] { createQuickPopup("Auto beat", m_beat.keeps ? "Stop looking for a run? The best one so far is kept, so it can go on later." : "Stop looking for a run? This is a level of your own, so it would start over next time.", "Keep going", "Stop", [this](FLAlertLayer*, bool yes) { if (yes && solverhost::state().solving) { m_told = true; bool off = solverhost::hidden(); if (!off) this->remove(); solverhost::quit(); note(!m_beat.keeps ? "Auto beat stopped" : "Stopped. The best run is kept"); } }); };
        switch (id) {
        case ui::BeatHide: if (!solverhost::settled()) return note("One moment, it is switching the level"); this->remove(); solverhost::hide(); if (!solverhost::hidden()) note("Not possible at this moment, try again"); break;
        case ui::BeatStop: stop(); break;
        case ui::BeatLeave: this->remove(); m_left = 0; solverhost::quit(); break;
        case ui::BeatOpen: if (solverhost::hidden()) solverhost::show(); else this->again(); break;
        case ui::BeatPlay: this->play(); break;
        case ui::BeatClose: if (solverhost::hidden()) stop(); else { m_left = 0; this->remove(); } break;
        default: break;
        }
    });
}
static bool free() { auto s = CCDirector::get()->getRunningScene(); if (!s || typeinfo_cast<CCTransitionScene*>(s)) return false; if (PlayLayer::get() || LevelEditorLayer::get()) { note("Leave this level first"); return false; } return true; }
void AutoBeat::play() { // opens the level and plays the run it found
    if (!m_level || m_file.empty() || !free()) return; m_play = m_file; m_left = 0; this->remove(); FMODAudioEngine::sharedEngine()->playEffect("playSound_01.ogg"); CCDirector::get()->replaceScene(CCTransitionFade::create(0.5f, PlayLayer::scene(m_level, false)));
}
void AutoBeat::again() { if (!m_level || !free()) return; auto f = solverhost::facts(m_level); auto l = m_level; if (f.read) this->begin(l, f, true); }
class $modify(NPMenuLayer, MenuLayer) {
    bool init() { // once per start of the game, when the menu is up
        if (!MenuLayer::init()) return false; static bool asked = false; if (asked) return true; asked = true;
        this->runAction(CCSequence::create(CCDelayTime::create(1), CCCallFunc::create(this, callfunc_selector(NPMenuLayer::npAsk)), nullptr)); return true;
    }
    void npAsk() { offerRemoval(""); }
};
