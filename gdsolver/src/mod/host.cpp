// Added for Hairline (not part of the original GD Solver). It replaces the play menu, the main menu hook and the overlay:
// Hairline starts a solve, asks how it is going, and can take the level off the screen while it is being solved.
//
// OFF SCREEN. The solver needs a live PlayLayer that is updated every frame, but not one that anybody sees: it draws nothing
// while it works anyway. So the scene stays "running" in cocos' sense, with its updates and actions, and only the director
// gets another scene to show. The one difficulty is that the director says onExit (and cleanup) to a scene it puts away and
// onEnter to one it brings back. Both walk the scene's children, so the children are taken out of the scene's list for that
// moment; they never notice. The level's own buttons and touches live in the UILayer, which does have to go to sleep.
#include "mod/playlayer_helpers.hpp"
#include "../../../src/solver.hpp"
#include <Geode/modify/LevelEditorLayer.hpp>
#include <Geode/modify/MenuLayer.hpp>

using namespace p1;
namespace hairline {
void cleanUp(char const* why);
static tape::Recorder s_tape; static long long s_tapeAt = -1; static std::chrono::steady_clock::time_point s_tapeTime;
void died(GameObject* by) { auto pl = PlayLayer::get(); if (pl && by != pl->m_anticheatSpike && !secsolve::g_active && !g_cfg.noDeathCode && !g_cfg.noDeath) s_tape.died(); }
void ticked(GJBaseGameLayer* l) { // reads the players after a tick of a try. A section search jumps about between branches, and a look around with deaths off is not a try
    if (l != PlayLayer::get() || !g_cfg.dpSolve || g_dpShowSolution || g_sessionOver || secsolve::g_active || g_cfg.noDeathCode || g_cfg.noDeath) return; auto p = l->m_player1, q = l->m_player2; if (!p) return;
    auto mode = [](PlayerObject* p) { return uint8_t(p->m_isShip ? 1 : p->m_isBall ? 2 : p->m_isBird ? 3 : p->m_isDart ? 4 : p->m_isRobot ? 5 : p->m_isSpider ? 6 : p->m_isSwing ? 7 : 0); };
    if (p->m_isDead) return; tape::Step s; s.x = p->getPositionX(); s.y = p->getPositionY(); s.turn = p->getRotation(); s.mode = mode(p); s.flip = p->m_isUpsideDown; s.held = p->m_jumpBuffered; s.mini = p->m_vehicleSize < 1;
    if (l->m_gameState.m_isDualMode && q) { s.dual = true; s.y2 = q->getPositionY(); s.turn2 = q->getRotation(); s.mode2 = mode(q); s.flip2 = q->m_isUpsideDown; }
    s_tape.add(g_tick, s); s_tapeAt = g_tick; s_tapeTime = std::chrono::steady_clock::now();
}
enum class Place { Front, Leaving, Off, Coming };
static Place s_place = Place::Front;
static geode::Ref<cocos2d::CCScene> s_scene; static geode::Ref<cocos2d::CCArray> s_kids; static bool s_taken = false;
static bool s_waking = false; static geode::Ref<GJGameLevel> s_level;

static void sleepUI(PlayLayer* pl) { if (pl && pl->m_uiLayer && pl->m_uiLayer->isRunning()) pl->m_uiLayer->onExit(); }
static void wakeUI(PlayLayer* pl) { if (pl && pl->m_uiLayer && !pl->m_uiLayer->isRunning()) { pl->m_uiLayer->onEnter(); pl->m_uiLayer->onEnterTransitionDidFinish(); } }
static void takeKids() { if (s_taken) return; s_kids = s_scene->m_pChildren; if (s_scene->m_pChildren) s_scene->m_pChildren->release(); s_scene->m_pChildren = nullptr; s_taken = true; }
static void giveKids() {
    if (!s_taken) return; auto late = s_scene->m_pChildren; // something was added in between: keep it
    if (late && s_kids) { for (auto n : geode::cocos::CCArrayExt<cocos2d::CCNode*>(late)) s_kids->addObject(n); late->release(); s_scene->m_pChildren = nullptr; }
    if (s_kids) { s_scene->m_pChildren = s_kids.data(); s_kids->retain(); } s_kids = nullptr; s_taken = false;
}
// Ends an off-screen scene for good, the way the director would have.
static void end(cocos2d::CCScene* sc) { if (!sc) return; if (sc->isRunning()) sc->onExit(); sc->cleanup(); }
static void forgetLayer(PlayLayer* pl) { auto gm = GameManager::get(); if (gm->m_playLayer == pl) gm->m_playLayer = nullptr; if (gm->m_gameLayer == pl) gm->m_gameLayer = nullptr; }
static void pace() { // a frame of the menus has to stay smooth, so does one of the live view
    if (!g_started || g_sessionOver || !g_cfg.dpSolve || g_dpShowSolution) return; g_cfg.frameBudgetMs = g_hidden ? 7.0 : 16.0; secsolve::g_sliceMs = g_hidden ? 7 : 14;
}
static void drop(bool music) {
    if (!g_hidden) return; giveKids(); auto pl = PlayLayer::get(); geode::Ref<cocos2d::CCScene> old = s_scene; bool ours = pl && pl->getParent() == old.data();
    if (ours) { cleanUp("level_exit"); sleepUI(pl); pl->stopAllActions(); }
    g_hidden = false; s_place = Place::Front; s_scene = nullptr; s_level = nullptr; end(old); old = nullptr; if (ours) forgetLayer(pl); // only compared, not used
    if (auto d = cocos2d::CCDirector::get()) d->getScheduler()->setTimeScale(1); if (music) GameManager::get()->fadeInMenuMusic();
    if (auto& f = solverhost::listener().dropped) f();
}
void swapLevel(GJGameLevel* level) {
    g_own = true; auto next = PlayLayer::scene(level, false); g_own = false;
    if (!g_hidden) { cocos2d::CCDirector::get()->replaceScene(next); return; }
    geode::Ref<cocos2d::CCScene> old = s_scene; s_scene = next; next->onEnter(); next->onEnterTransitionDidFinish(); sleepUI(PlayLayer::get()); end(old);
}
char const* sceneBusy() { return s_place == Place::Off ? nullptr : "the level is on its way off the screen"; }
void entering() { if (g_hidden && !g_own) drop(false); }
void solved(std::string const& file) { if (auto& f = solverhost::listener().solved) f(file); }
void failed(double percent) { if (auto& f = solverhost::listener().failed) f(percent); }

static bool onMenus(cocos2d::CCNode* n) { // false: part of the level that is off screen
    while (n && n->getParent()) n = n->getParent(); return n != s_scene.data();
}
HoldMenus::HoldMenus() {
    if (!g_hidden) return; auto am = cocos2d::CCDirector::get()->getActionManager(); m_set = am->pauseAllRunningActions(); if (!m_set) return; m_set->retain();
    std::vector<cocos2d::CCObject*> level; for (auto it = m_set->begin(); it != m_set->end() && *it; ++it) if (auto n = static_cast<cocos2d::CCNode*>(*it); !onMenus(n)) level.push_back(n);
    for (auto n : level) { am->resumeTarget(n); m_set->removeObject(n); }
}
HoldMenus::~HoldMenus() { if (!m_set) return; cocos2d::CCDirector::get()->getActionManager()->resumeTargets(m_set); m_set->release(); }

// Follows the scene changes. On the director's own scheduler, so neither scene can put it to sleep.
struct Watch : cocos2d::CCObject {
    static void begin() { static bool on = false; if (on) return; on = true; cocos2d::CCDirector::get()->getScheduler()->scheduleUpdateForTarget(new Watch, 10, false); }
    void update(float) override {
        auto run = cocos2d::CCDirector::get()->getRunningScene(); bool moving = geode::cast::typeinfo_cast<cocos2d::CCTransitionScene*>(run) != nullptr;
        if (s_place == Place::Leaving && run != s_scene.data() && !moving) { giveKids(); s_scene->m_bRunning = true; s_place = Place::Off; }
        if (s_place == Place::Coming && run == s_scene.data()) { giveKids(); g_hidden = false; s_place = Place::Front; wakeUI(PlayLayer::get()); s_scene = nullptr; }
        pace();
        if (g_hidden && s_place == Place::Off) {
            auto pl = PlayLayer::get();
            if (g_dpShowSolution || !g_started || g_sessionOver || !pl) drop(true); // beaten, given up, or gone
        }
    }
};
static void boot() {
    static bool done = false; if (done) return; done = true; resolveDataDir(); loadConfig(); g_switchOverlay = 0; Watch::begin();
}
}

class $modify(HairlineSolverMenu, MenuLayer) {
    GDSOLVER_HOOK_GUARD()
    bool init() { if (!MenuLayer::init()) return false; hairline::boot(); return true; }
};
class $modify(HairlineSolverEditor, LevelEditorLayer) {
    GDSOLVER_HOOK_GUARD()
    bool init(GJGameLevel* level, bool noUI) { hairline::entering(); return LevelEditorLayer::init(level, noUI); }
};

namespace solverhost {
using namespace hairline;
Listener& listener() { static Listener l; return l; }
bool available() { return gdsolver::exeguard::allowed(); }
std::string folder() { boot(); return DATA_DIR; }
static std::string_view valueOf(std::string_view kv, std::string_view key) {
    for (size_t p = 0; p < kv.size();) { size_t a = kv.find(',', p); if (a == kv.npos) break; size_t b = kv.find(',', a + 1), e = b == kv.npos ? kv.size() : b; if (kv.substr(p, a - p) == key) return kv.substr(a + 1, e - a - 1); if (b == kv.npos) break; p = b + 1; } return {};
}
static std::string text(GJGameLevel* level) {
    std::string s = level->m_levelString; if (s.empty() && level->m_levelType == GJLevelType::Main) s = LocalLevelManager::sharedState()->getMainLevelString(level->m_levelID.value());
    size_t a = s.find_first_not_of(" \t\r\n"), b = s.find_last_not_of(" \t\r\n"); return a == s.npos ? "" : s.substr(a, b - a + 1);
}
static void choose(uint64_t hash) { g_uiCoins = false; g_uiGlitchMode = UI_GLITCH_OFF; g_uiGlitch = false; g_uiSecSolve = true; g_uiReplayStep = false; g_uiSearch = UI_SEARCH_DP; resumestore::g_uiLevelHash = hash; }
Facts facts(GJGameLevel* level) {
    Facts f; if (!level || !available()) return f; boot(); std::string s = text(level); if (s.empty()) return f; f.hash = resumestore::hashText(s); s = gdcompat::rawLevelString(std::move(s)); if (s.empty()) return f; f.read = true;
    std::string_view all(s); size_t head = all.find(';'); f.platformer = valueOf(all.substr(0, head), "kA22") == "1"; f.twoPlayer = valueOf(all.substr(0, head), "kA10") == "1";
    for (size_t p = head; p != all.npos;) { size_t e = all.find(';', p + 1); auto id = valueOf(all.substr(p + 1, e == all.npos ? all.npos : e - p - 1), "1"); f.coins += id == "142" || id == "1329"; f.random |= id == "1912" || id == "2068"; p = e; }
    int id = level->m_levelID.value(); choose(f.hash); long long died = -1; std::string why; auto r = resumestore::find(id, resumeKeyFor(id), died, why); f.partial = r == resumestore::Found::Usable && died > 0; if (r == resumestore::Found::Stale) resumestore::discard(id); return f;
}
void start(GJGameLevel* level, Facts const& f, bool carryOn) {
    s_tape.clear(); s_tapeAt = -1; boot(); choose(f.hash); resumestore::g_uiContinue = carryOn && f.partial; g_uiMode = UI_MODE_SOLVE; g_uiArmedLevel = level; s_level = level;
    geode::Loader::get()->queueInMainThread([keep = geode::Ref(level)] {
        if (g_uiArmedLevel != keep.data()) return; if (auto pl = PlayLayer::get()) { pl->pauseSchedulerAndActions(); FMODAudioEngine::sharedEngine()->stopAllMusic(true); }
        cocos2d::CCDirector::get()->getScheduler()->setTimeScale(1); cocos2d::CCDirector::get()->replaceScene(cocos2d::CCTransitionFade::create(0.4f, PlayLayer::scene(keep.data(), false)));
    });
}
bool claims(GJGameLevel* level) { return available() && (!g_hidden || g_own) && ((g_started && !g_sessionOver) || (level && g_uiMode == UI_MODE_SOLVE && g_uiArmedLevel == level)); }
tape::TryPtr lastTry() { if (g_started && s_tapeAt >= 0 && std::chrono::steady_clock::now() - s_tapeTime > std::chrono::milliseconds(300)) { s_tape.close(); s_tapeAt = -1; } return s_tape.last(); }
State state() {
    State s; s.alive = g_started; if (!g_started) return s; s.showing = g_dpShowSolution; s.solving = g_cfg.dpSolve && !g_dpShowSolution && !g_sessionOver; auto pl = PlayLayer::get(); float len = pl ? levelslice::displayLength(pl) : 0;
    s.level = len > 1 ? std::clamp(float(g_hudVerifiedX) / len, 0.f, 1.f) : 0; auto p = dpbridge::progress(); s.running = p.running; s.section = secsolve::inFlight();
    if (s.section && secsolve::g_horizon > 0) s.search = std::clamp(float(switchoverlay::g_layer.load()) / float(secsolve::g_horizon), 0.f, 1.f); else if (p.running && p.horizon > p.from) s.search = std::clamp(float(double(p.tick - p.from) / double(p.horizon - p.from)), 0.f, 1.f);
    s.round = dpsolve::g_iter; s.phase = g_hudPhase; s.seconds = std::chrono::duration<double>(std::chrono::steady_clock::now() - solver::g_solveStart).count(); return s;
}
bool hidden() { return g_hidden; }
bool settled() { return s_place == Place::Front ? levelslice::sceneBusy() == nullptr : s_place == Place::Off; }
void hide() {
    if (g_hidden || !g_started || g_sessionOver || g_dpShowSolution || levelslice::sceneBusy()) return; auto pl = PlayLayer::get();
    s_scene = cocos2d::CCDirector::get()->getRunningScene(); sleepUI(pl); takeKids(); g_hidden = true; s_place = Place::Leaving; pace();
    cocos2d::CCDirector::get()->replaceScene(cocos2d::CCTransitionFade::create(0.4f, MenuLayer::scene(false)));
}
void show() {
    auto d = cocos2d::CCDirector::get(); if (!g_hidden || s_place != Place::Off || geode::cast::typeinfo_cast<cocos2d::CCTransitionScene*>(d->getRunningScene()) || d->getNextScene()) return;
    takeKids(); s_scene->m_bRunning = false; s_place = Place::Coming; d->replaceScene(s_scene);
}
void quit() { if (g_hidden) { if (s_place == Place::Off) drop(true); return; } if (!g_started) return; if (!g_sessionOver) return endSession("user_quit_hotkey"); geode::Loader::get()->queueInMainThread([] { if (auto pl = PlayLayer::get()) pl->onQuit(); }); }
}
