#include "deep.hpp"
#include "hud.hpp"
#include "library.hpp"
#include "overlay.hpp"
#include "panel.hpp"
#include "beat.hpp"
#include "mender.hpp"
#include "real.hpp"
#include "recorder.hpp"
#include <Geode/modify/GJGameLevel.hpp>
#include <Geode/modify/PauseLayer.hpp>
#include <Geode/modify/PlayLayer.hpp>
#include <Geode/modify/UILayer.hpp>
using namespace geode::prelude;

static void note(std::string const& t, NotificationIcon i = NotificationIcon::Info) { Notification::create(t, i)->show(); }
static void setSpeed(float s) { CCDirector::get()->getScheduler()->setTimeScale(s); }
CheckpointStats& CheckpointStats::get() { static CheckpointStats s; return s; }

// What the game does not keep with a checkpoint: how many ticks were played, and the player's exact position.
struct CheckpointExtra : public CCObject { uint64_t rng = 0; int tick = 0; bool dual = false; macro::Fix p[2]; struct Buttons { decltype(PlayerObject::m_holdingButtons) held; bool jump = false, ring = false, wasJump = false, stateJump = false, sincePress = false, touched = false; } b[2]; };
static void readButtons(PlayerObject* p, CheckpointExtra::Buttons& b) { b = {p->m_holdingButtons, p->m_jumpBuffered, p->m_stateRingJump, p->m_wasJumpBuffered, p->m_stateJumpBuffered, p->m_ringJumpedSincePress, p->m_touchedRing}; }
static void writeButtons(PlayerObject* p, CheckpointExtra::Buttons const& b) { p->m_holdingButtons = b.held; p->m_jumpBuffered = b.jump; p->m_stateRingJump = b.ring; p->m_wasJumpBuffered = b.wasJump; p->m_stateJumpBuffered = b.stateJump; p->m_ringJumpedSincePress = b.sincePress; p->m_touchedRing = b.touched; }
static bool s_tainted = false; // a macro has played in this attempt, so nothing about it may be saved
static bool s_resetting = false;
static bool s_bot = false; // this level belongs to the built-in solver: nothing of ours may touch it
enum class Doing { Nothing, Record, Play, Analyse, Section, Measure };

class $modify(NPPlayLayer, PlayLayer) {
    struct Fields { Overlay* overlay = nullptr; Hud* hud = nullptr; Doing doing = Doing::Nothing; bool wasTest = false, restore = false, over = false, asked = false, told = false, starting = false; std::shared_ptr<macro::Macro> autoplay; unsigned drawn = ~0u; std::shared_ptr<macro::Macro> source; int from = 0, to = 0; };
    static void onModify(auto& self) { (void)self.setHookPriorityPost("PlayLayer::createCheckpoint", Priority::Late); }
    bool init(GJGameLevel* l, bool a) { Real::get().abort(); Recorder::get().stop(); Recorder::get().wantSeed = 0; s_tainted = s_resetting = false; Frames::get().pause(); s_bot = solverhost::claims(l); return PlayLayer::init(l, a); }
    void setupHasCompleted() {
        PlayLayer::setupHasCompleted(); if (s_bot) return; Session::get().open(this); CheckpointStats::get() = {}; auto f = m_fields.self();
        f->overlay = Overlay::create(this); if (f->overlay) m_objectLayer->addChild(f->overlay, 9000); f->hud = Hud::create(); if (f->hud && m_uiLayer) m_uiLayer->addChild(f->hud, 50);
        if (AutoBeat::get().fetch(m_level)) note("Auto beat run added to your macros", NotificationIcon::Success);
        if (auto file = AutoBeat::get().toPlay(m_level); !file.empty()) { auto m = std::make_shared<macro::Macro>(); if (Library::get().load(file, *m)) { Session::get().use(*m, file); f->autoplay = m; } }
    }

    // ---- starting and ending a run
    void npStart(Doing d, std::shared_ptr<macro::Macro> m = nullptr, int from = 1 << 30, int to = 1 << 30) {
        auto f = m_fields.self(); auto& s = Session::get(); this->npRestoreMode(); f->wasTest = m_isTestMode;
        Recorder::get().stop(); f->over = f->told = false; this->stopActionByTag(16); // the game's own restart after a death must not follow ours
        Recorder::get().wantSeed = d == Doing::Record ? 0 : m ? m->seed : s.seed; if (m_isPracticeMode) this->removeAllCheckpoints(); // older checkpoints belong to another run
        this->resetLevelFromStart(); f->doing = d; f->source = m; f->from = from; f->to = to; f->asked = false;
        RunPlan p; p.feed = d != Doing::Record; p.record = d == Doing::Record || d == Doing::Section; p.length = m ? m->length : s.length; p.complete = m ? m->complete : s.complete; p.seed = m ? m->seed : s.seed; p.percent = [this] { return double(this->getCurrentPercent()); }; p.trace = d == Doing::Analyse || (p.record && Mod::get()->getSettingValue<bool>("auto-send"));
        if (p.feed) { p.events = m ? m->events : s.events; if (Mod::get()->getSettingValue<bool>("drift-fix")) p.fixes = m ? m->fixes : s.fixes; p.picks = m ? m->picks : s.picks; }
        if (d == Doing::Section) { p.from = from; p.to = to; }
        if (d == Doing::Measure) p.length = 0;
        if (p.trace || (d == Doing::Play && m && m->fixes.empty())) s.snapshot(this); // objects are at their starting places right after a reset
        s_tainted = p.feed; if (p.feed) m_isTestMode = true; // a run a macro has played in must never count as progress or a completion
        Recorder::get().begin(this, std::move(p)); if (d == Doing::Analyse && !Real::get().on()) setSpeed(float(Mod::get()->getSettingValue<double>("replay-speed")));
    }
    void npRestoreMode() { auto f = m_fields.self(); if (f->doing == Doing::Analyse) setSpeed(1); if (f->doing != Doing::Nothing || f->restore) m_isTestMode = f->wasTest; f->wasTest = f->restore = s_tainted = false; f->doing = Doing::Nothing; }
    // The macro is out, the attempt goes on. Test mode stays until that attempt ends, so it cannot be saved.
    void npHandOver() { auto f = m_fields.self(); if (f->doing == Doing::Analyse) setSpeed(1); f->doing = Doing::Nothing; f->restore = true; Recorder::get().wantSeed = 0; }
    // Recording finished: into the library, and on to the analysis if that is switched on.
    bool npSave(bool complete) {
        auto f = m_fields.self(); auto& rec = Recorder::get(); if (!rec.recording()) return false; auto plan = rec.plan(); Run r; if (!rec.finish(r)) { note("Nothing was recorded"); return false; }
        macro::Macro m; std::string file; bool part = plan.feed && !complete; if (part && r.take.length <= f->from) { note("Stopped before your part began, nothing changed"); return false; }
        if (part) m = macro::splice(*f->source, r.take, f->from, f->to); else { m.events = r.take.events; m.fixes = r.take.fixes; m.picks = r.take.picks; m.length = r.take.length; }
        if (plan.feed) { m.name = f->source->name; m.notes = f->source->notes; } else m.name = fmt::format("{} {:.0f}%", std::string(m_level->m_levelName), complete ? 100.0 : double(this->getCurrentPercent()));
        m.level = m_level->m_levelName; m.levelId = m_level->m_levelID.value(); m.seed = r.take.seed; m.percent = complete ? 100 : float(this->getCurrentPercent()); m.complete = complete; m.twoPlayer = Session::get().base.twoPlayer; m.created = 0;
        if (!Library::get().add(m, file)) { note("Could not save the macro", NotificationIcon::Error); return false; }
        if (Mod::get()->getSettingValue<bool>("auto-send")) {
            auto& s = Session::get(); s.use(m, file);
            if (r.trace && r.trace->size() > 10 && !part) { s.trace = std::move(r.trace); s.tracks = std::move(r.tracks); s.saw(r.exits, r.timed); s.traceEnd = s.trace->back().tick; for (auto [i, t] : r.trackOf) s.trackOf[s.base.world.objs[i].id] = t; s.analyse(0, 0, true); note("Saved. Working out frame windows...", NotificationIcon::Success); }
            else note("Saved. Press Analyse to replay it", NotificationIcon::Success);
        } else note("Macro saved", NotificationIcon::Success);
        return true;
    }
    // Every timing tried by the game itself. The run is played once first, unless that has just been done.
    void npReal(std::shared_ptr<macro::Macro> m) {
        auto& s = Session::get(); auto& r = Real::get(); bool replay = !s.trace || s.trace->empty() || !s.result.final || s.stale || Worker::get().busy();
        r.prepare = [this] { this->npStart(Doing::Measure); if (!m_isPracticeMode) this->togglePracticeMode(true); };
        r.finished = [this] { m_fields->asked = false; Recorder::get().stop(); this->npHandOver(); this->stopActionByTag(16); this->resetLevelFromStart(); if (!m_isPaused) Loader::get()->queueInMainThread([self = Ref(this)] { auto pl = static_cast<NPPlayLayer*>(self.data()); if (!pl->getParent()) return; if (!pl->m_isPaused) pl->pauseGame(false); pl->npPanel(); }); };
        r.begin(this, replay); if (replay) this->npStart(Doing::Analyse, m);
    }
    void npStop() { // from the panel
        auto f = m_fields.self(); bool rec = Recorder::get().recording(), helped = Recorder::get().assisted(); if (rec) this->npSave(false); Recorder::get().stop(); if (helped) this->npHandOver(); else this->npRestoreMode();
    }
    void npTell(Drift const& d) {
        std::string why = d.state.empty() ? fmt::format("{:.1f} units off", d.off) : fmt::format("different {}", d.state); log::warn("playback left the recording at {:.3f}%, tick {} ({}), {} small corrections before", d.percent, d.tick, why, d.corrected);
        note(fmt::format("Left the recording at {:.2f}%, tick {}: {}", d.percent, d.tick, why), NotificationIcon::Warning);
    }
    // a run that was fed by a macro has reached its end, or died
    void npDone() {
        auto f = m_fields.self(); f->asked = false; auto d = f->doing; auto& real = Real::get(); bool checking = real.on(this) && d == Doing::Analyse; if (checking && real.replayed(m_player1 && m_player1->m_isDead, Recorder::get().ticks())) return this->npStart(Doing::Analyse); if (d == Doing::Nothing || d == Doing::Record) return; bool analyse = d == Doing::Analyse, died = m_player1 && m_player1->m_isDead; auto drift = Recorder::get().drift;
        if (d == Doing::Section) this->npSave(f->over);
        else {
            Run r; bool ok = Recorder::get().finish(r);
            if (analyse && ok && r.trace && !r.trace->empty()) { auto& s = Session::get(); s.trace = std::move(r.trace); s.tracks = std::move(r.tracks); s.saw(r.exits, r.timed); s.trackOf.clear(); for (auto [i, t] : r.trackOf) s.trackOf[s.base.world.objs[i].id] = t; s.traceEnd = s.trace->back().tick; s.goalOn = false; s.result = {}; s.version++; s.analyse(0, 0, true); }
            else if (!analyse) note(died ? fmt::format("The macro died at {:.2f}%", this->getCurrentPercent()) : "Macro finished", died ? NotificationIcon::Warning : NotificationIcon::Success);
            if (drift.lost()) this->npTell(drift);
        }
        auto played = f->source; float percent = this->getCurrentPercent(); this->npHandOver(); if (checking) { this->stopActionByTag(16); return; } // on to the measuring, see Real::turn
        if (!m_isPaused) this->pauseGame(false); if (analyse || d == Doing::Section) this->npPanel();
        if (died && d != Doing::Section && !drift.lost()) Mender::get().offer(this, played, percent);
    }
    void npPanel() { if (s_bot) return note("The panel is back when you open the level yourself"); if (CCScene::get()->getChildByType<Panel>(0)) return; if (auto p = Panel::create(this, this->npHost())) p->show(); }
    Host npHost() {
        return {[self = Ref(this)](Command c, std::shared_ptr<macro::Macro> m, int from, int to) {
            auto pl = static_cast<NPPlayLayer*>(self.data()); if (c == Command::Stop) return pl->npStop();
            if (auto p = CCScene::get()->getChildByType<Panel>(0)) p->removeFromParent();
            pl->m_fields->starting = true; // the new run does the reset itself
            // unpause the way the button does, so the music and the other mods stay in step
            if (auto p = CCScene::get()->getChildByType<PauseLayer>(0)) p->onResume(nullptr); else if (auto q = pl->getParent() ? pl->getParent()->getChildByType<PauseLayer>(0) : nullptr) q->onResume(nullptr);
            if (c == Command::Real) pl->npReal(m); else pl->npStart(c == Command::Record ? Doing::Record : c == Command::Play ? Doing::Play : c == Command::Analyse ? Doing::Analyse : Doing::Section, m, from, to); pl->m_fields->starting = false;
        }};
    }
    void pauseGame(bool u) { if (s_bot) { if (solverhost::state().solving) return; return PlayLayer::pauseGame(u); } if (auto& r = Real::get(); r.on(this)) { if (u) return; r.stop(true); if (m_isPaused) return; } /* leaving the app does not end a long measurement, the pause button does */ if (!m_isPaused) Recorder::get().paused(); PlayLayer::pauseGame(u); }
    // Resuming after a macro simply goes on. Only a finished level or a dead player has nowhere to go on from.
    void resume() { if (s_bot) return PlayLayer::resume(); Frames::get().pause(); PlayLayer::resume(); auto f = m_fields.self(); if (f->restore && !f->starting && (f->over || (m_player1 && m_player1->m_isDead))) { this->stopActionByTag(16); this->resetLevelFromStart(); } }

    // ---- respawning
    void resetLevel() override {
        if (s_bot) return PlayLayer::resetLevel();
        auto f = m_fields.self(); auto& rec = Recorder::get(); f->over = f->told = false; bool points = m_checkpointArray && m_checkpointArray->count();
        if (f->restore && !points) { m_isTestMode = f->wasTest; f->wasTest = f->restore = s_tainted = false; } // checkpoints from the macro's attempt still belong to it
        s_resetting = true; PlayLayer::resetLevel(); s_resetting = false; if (!rec.active()) return; if (rec.done) { rec.stop(); return this->npRestoreMode(); } // reset by hand in the very frame the macro ended: that wins
        auto cp = (m_isPracticeMode || m_isPlatformer) && m_checkpointArray && m_checkpointArray->count() ? static_cast<CheckpointObject*>(m_checkpointArray->lastObject()) : nullptr;
        auto x = cp ? static_cast<CheckpointExtra*>(cp->getUserObject("extra"_spr)) : nullptr;
        if (!x || !m_player1) return rec.restarted(); // started over instead
        // the game restores its own state; make sure the player is exactly where the recording says
        for (int i = 0; i < (x->dual ? 2 : 1); i++) if (auto p = i ? m_player2 : m_player1) { auto& a = x->p[i]; if (std::abs(p->m_position.x - a.x) > 1e-5f || std::abs(p->m_position.y - a.y) > 1e-5f) { p->setPosition(CCPoint{a.x, a.y}); p->m_position = CCPoint{a.x, a.y}; } p->m_yVelocity = a.vy; if (m_isPlatformer) p->m_platformerXVelocity = a.xv; }
        GameToolbox::fast_srand(x->rng); // the game starts its random numbers over at every respawn; a run without deaths would not
        if (Real::get().measuring()) for (int i = 0; i < (x->dual ? 2 : 1); i++) if (auto p = i ? m_player2 : m_player1) writeButtons(p, x->b[i]); // the game lets go of everything at a respawn; an attempt goes on as if there had been none
        rec.restored(x->tick);
    }

    // ---- checkpoints
    CheckpointObject* createCheckpoint() {
        auto c = PlayLayer::createCheckpoint(); if (s_bot) return c; auto& rec = Recorder::get();
        if (c && rec.active() && m_player1) { auto x = new CheckpointExtra; x->autorelease(); x->rng = GameToolbox::getfast_srand(); x->tick = rec.ticks(); x->dual = m_gameState.m_isDualMode && m_player2; x->p[0] = rec.fix(m_player1, false, x->tick); readButtons(m_player1, x->b[0]); if (x->dual) { x->p[1] = rec.fix(m_player2, true, x->tick); readButtons(m_player2, x->b[1]); } c->setUserObject("extra"_spr, x); } // freed together with the checkpoint
        return c;
    }
    void npPlace() {
        if (!m_player1 || m_player1->m_isDead || m_hasCompletedLevel || !m_checkpointArray) return; auto t0 = std::chrono::steady_clock::now(); auto n = m_checkpointArray->count();
        for (auto p : {m_player1, m_player2}) if (p) { p->m_checkpointTimeout = false; p->m_lastCheckpointTime = 0; }
        this->markCheckpoint(); // the game's own way, so triggers and moving objects are saved as usual
        if (m_checkpointArray->count() == n) if (auto c = this->createCheckpoint()) if (m_checkpointArray->count() == n) this->storeCheckpoint(c); // it refused: place it directly
        for (auto p : {m_player1, m_player2}) if (p) { p->m_checkpointTimeout = false; p->m_lastCheckpointTime = 0; }
        CheckpointStats::get().add(std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count(), m_checkpointArray->count() > n);
    }

    void postUpdate(float dt) override {
        PlayLayer::postUpdate(dt); if (s_bot) return; if (Real::get().measuring()) return; auto f = m_fields.self(); auto& rec = Recorder::get(); if (f->autoplay && m_started && !m_isPaused) { Loader::get()->queueInMainThread([self = Ref(this), m = std::exchange(f->autoplay, nullptr)] { if (self->getParent()) static_cast<NPPlayLayer*>(self.data())->npStart(Doing::Play, m); }); }
        if (rec.tookOver) { // the macro has handed over: a checkpoint here, and a pause so nobody is caught out
            rec.tookOver = false; if (!m_isPracticeMode) this->togglePracticeMode(true); this->npPlace(); note("Your turn. Resume when ready"); if (!m_isPaused) Loader::get()->queueInMainThread([self = Ref(this)] { if (!self->m_isPaused) self->pauseGame(false); });
        }
        if (rec.assisted() && !f->asked && (rec.done || (rec.feedingOnly() && m_player1 && m_player1->m_isDead))) { rec.done = f->asked = true; Loader::get()->queueInMainThread([self = Ref(this)] { static_cast<NPPlayLayer*>(self.data())->npDone(); }); return; }
        unsigned now = CCDirector::get()->getTotalFrames(); if (now == f->drawn) return; f->drawn = now; Frames::get().push(); // once per frame on screen, however often a solver or a bot steps the level in between
        if (rec.assisted() && rec.drift.lost() && !f->told) { f->told = true; this->npTell(rec.drift); }
        int t = rec.active() ? rec.ticks() : int(std::lround(m_gameState.m_levelTime * 240)); bool replay = f->doing == Doing::Analyse; bool rerecord = rec.recording();
        if (f->overlay) { f->overlay->maxTick = Mod::get()->getSettingValue<bool>("show-future") ? 1 << 30 : t; f->overlay->hide = replay || rerecord; }
        if (f->hud) { if (!replay && !rerecord) f->hud->set(this, t); bool blink = rec.recording(); f->hud->status(blink ? fmt::format("REC {:.1f}s  {} inputs", t / 240.0, rec.inputs()) : replay ? "Analysing..." : f->doing == Doing::Play ? "Playing macro" : Deep::get().running() ? fmt::format("MAX {:.0f}%", Deep::get().progress() * 100) : "", blink ? ccColor3B{255, 90, 90} : ccColor3B{255, 255, 255}); }
    }
    void levelComplete() {
        if (s_bot) return PlayLayer::levelComplete();
        if (auto& r = Real::get(); r.measuring() && r.on(this)) { r.over = true; return; }
        auto f = m_fields.self(); auto& rec = Recorder::get(); if (rec.assisted()) {
            f->over = true; if (f->doing != Doing::Play) { rec.done = true; return; } // results and the panel instead of the end screen
            rec.stop(); this->npHandOver(); note("Macro finished", NotificationIcon::Success); // the game ends the level its own way, in test mode: nothing is saved
        }
        if (rec.recording()) { this->npSave(true); f->doing = Doing::Nothing; } PlayLayer::levelComplete();
    }
    void showNewBest(bool a, int b, int c, bool d, bool e, bool g) { if (s_tainted) return; PlayLayer::showNewBest(a, b, c, d, e, g); }
    void onQuit() {
        if (s_bot) return PlayLayer::onQuit();
        Real::get().abort(); auto& rec = Recorder::get(); if (m_fields->doing == Doing::Analyse) setSpeed(1);
        if (rec.recording() && !rec.assisted() && rec.ticks() > 240) this->npSave(false); // leaving never loses a recording
        rec.stop(); rec.wantSeed = 0; Worker::get().cancel(); PlayLayer::onQuit(); s_tainted = false;
    }
};
class $modify(GJGameLevel) {
    void savePercentage(int p, bool pr, int c, int a, bool v) { if (s_tainted) return; GJGameLevel::savePercentage(p, pr, c, a, v); }
};
class $modify(UILayer) {
    // resetLevel calls this right after it has drawn a new random seed and before any trigger fires
    void toggleMenuVisibility(bool v) { if (s_resetting) { s_resetting = false; Recorder::get().reseeded(); } UILayer::toggleMenuVisibility(v); }
    void onCheck(CCObject* o) {
        auto pl = PlayLayer::get(); if (!pl || !pl->m_isPracticeMode || pl->m_isPaused || !Mod::get()->getSettingValue<bool>("instant-checkpoints")) return UILayer::onCheck(o);
        static_cast<NPPlayLayer*>(pl)->npPlace(); // every press, no timer
    }
};
class $modify(NPPause, PauseLayer) {
    struct Fields { CCMenuItemSpriteExtra* button = nullptr; float held = 0; };
    void npHold(float dt) { auto f = m_fields.self(); if (!f->button) return; auto m = typeinfo_cast<CCMenu*>(f->button->getParent()); if (m && m->m_pSelectedItem == f->button && longPress(m, f->held, dt)) explain(ui::kButtonHelp); else if (m && !m->m_pSelectedItem) f->held = 0; }
    void customSetup() override {
        PauseLayer::customSetup(); auto b = CCMenuItemSpriteExtra::create(roundIcon(34), this, menu_selector(NPPause::onPanel)); b->setID("panel-button"_spr); m_fields->button = b; this->schedule(schedule_selector(NPPause::npHold));
        if (auto m = this->getChildByID("right-button-menu")) { m->addChild(b); m->updateLayout(); } else { auto n = CCMenu::createWithItem(b); auto w = CCDirector::get()->getWinSize(); n->setPosition({w.width - 40, w.height / 2}); this->addChild(n, 5); }
        // other mods add their buttons too; once they are all there, make sure ours is on screen and not under one of them
        Loader::get()->queueInMainThread([self = Ref(this), b = Ref(b)] { if (self->getParent()) settle(self, b); });
    }
    void onPanel(CCObject*) { if (auto pl = PlayLayer::get()) static_cast<NPPlayLayer*>(pl)->npPanel(); }
};
