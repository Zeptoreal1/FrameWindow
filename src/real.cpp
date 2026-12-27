#include "real.hpp"
#include "recorder.hpp"
#include <Geode/fmod/fmod.hpp>
#include <Geode/modify/GameStatsManager.hpp>
#include <Geode/modify/GJBaseGameLayer.hpp>
#include <Geode/modify/PlayerObject.hpp>
#include <Geode/modify/PlayLayer.hpp>
using namespace geode::prelude;
using Clock = std::chrono::steady_clock;
static constexpr int kShifts[] = {0, -1, 1, -2, 2}; // bots do not all count their frames from the same moment

Real& Real::get() { static Real r; return r; }
void Real::quiet(bool on) { // sound off without touching the player's volume settings
    if (on == m_muted) return; auto e = FMODAudioEngine::sharedEngine(); FMOD::ChannelGroup* g = nullptr; if (!e || !e->m_system || e->m_system->getMasterChannelGroup(&g) != FMOD_OK || !g) return; g->setMute(on); m_muted = on;
}
void Real::begin(PlayLayer* l, bool replay) {
    m_layer = l; m_phase = replay ? Phase::Replay : Phase::Wait; m_try = m_bestTry = 0; m_bestTicks = -1; m_events = Session::get().events; m_run.reset(); m_guess.reset(); m_report.reset(); m_flying = false; m_from = Clock::now();
    m_wasPractice = l->m_isPracticeMode; m_attempts = l->m_attempts; if (l->m_objectLayer) { m_wasVisible = l->m_objectLayer->isVisible(); l->m_objectLayer->setVisible(false); } quiet(true); show();
}
bool Real::replayed(bool died, int ticks) {
    auto& s = Session::get(); bool own = !s.fixes.empty(); if (m_phase != Phase::Replay) return false;
    if (died && !own && !m_events.empty() && ticks <= m_events.back().tick && m_try >= 0) { // a file from another bot that dies: maybe it is only counted differently
        if (ticks > m_bestTicks) { m_bestTicks = ticks; m_bestTry = m_try; }
        if (++m_try < int(std::size(kShifts)) || m_bestTry != m_try - 1) {
            int by = kShifts[m_try < int(std::size(kShifts)) ? m_try : m_bestTry]; if (m_try >= int(std::size(kShifts))) m_try = -1000; // the best one once more, to have its path
            s.events = m_events; for (auto& e : s.events) e.tick = std::max(0, e.tick + by); return true;
        }
    }
    m_phase = Phase::Wait; return false;
}
void Real::measure() {
    auto& s = Session::get(); m_report = s.result.report; m_trace = s.trace; auto i = [](char const* k) { return int(Mod::get()->getSettingValue<int64_t>(k)); };
    if (!m_report || !m_trace || m_trace->size() < 10 || !s.result.level) { Notification::create("The run could not be read, nothing was measured", NotificationIcon::Error)->show(); return stop(false); }
    auto p = analysis::Params::precise(); p.maxShift = i("max-shift"); p.lookahead = std::max(2, i("lookahead")); p.adjust = i("adjust"); p.budget = std::min(20000, i("budget")); p.refine = 0;
    m_guess = std::make_unique<analysis::Analyzer>(s.result.level, p); m_guess->setTrace(s.result.trace ? s.result.trace : m_trace, s.result.check);
    measure::Settings q; q.maxShift = p.maxShift; q.adjust = p.adjust; q.follow = p.lookahead - 1; q.two = s.base.twoPlayer; q.split = s.fine() ? 4 : 0; q.enough = s.easy ? 0 : 20;
    int first = m_trace->front().tick, end = m_trace->back().tick - (m_trace->back().dead() ? 1 : 0); auto tr = m_trace; auto rep = m_report; auto g = m_guess.get();
    auto awkward = [tr, first](int t) { size_t k = size_t(t - first); if (t < first || k >= tr->size()) return false; auto& a = (*tr)[k]; return a.dead() || a.p[0].dash || (a.dual && a.p[1].dash); }; // a checkpoint does not keep a dash
    m_run = std::make_unique<measure::Measurer>(m_report->events, m_report->windows, end, q, [g, rep](int i, int d) { return g->plan(*rep, i, d); }, awkward);
    m_phase = Phase::Measure; m_from = Clock::now(); m_flying = false; if (prepare) prepare(); // practice mode on, the recorder ready
}
void Real::launch() {
    auto& f = m_run->flight(); auto& rec = Recorder::get(); m_flying = true; m_off = 0; m_more = 30; m_stuck = 0; m_last = -1; rec.refeed(*f.events, f.keep); // on the way to a checkpoint the recording may correct drift, in an attempt nothing may
    if (f.start) { placing = true; m_layer->removeAllCheckpoints(); placing = false; m_layer->resetLevelFromStart(); } else m_layer->resetLevel(); died = over = false;
}
void Real::land(bool lived) {
    auto& f = m_run->flight(); int t = Recorder::get().ticks(); m_flying = false;
    if (lived && f.keep && !over) { placing = true; m_layer->removeAllCheckpoints(); if (auto c = m_layer->createCheckpoint()) m_layer->storeCheckpoint(c); placing = false; if (!m_layer->m_checkpointArray || !m_layer->m_checkpointArray->count()) lived = false; }
    m_run->report({lived, t, m_off}); if (m_run->finished()) stop(true);
}
bool Real::turn(std::function<void(float)> const& step) { // false: nothing more to do in this frame
    if (m_phase == Phase::Replay) { if (!Recorder::get().active() || Recorder::get().done || (m_layer->m_player1 && m_layer->m_player1->m_isDead)) { step(1 / 240.f); return false; } step(4 / 240.f); return m_phase == Phase::Replay; }
    if (m_phase == Phase::Wait) {
        auto& s = Session::get(); s.tick(); if (Worker::get().busy()) return false; if (s.result.final && s.result.report) { measure(); return on(); }
        if (std::chrono::duration<double>(Clock::now() - m_from).count() > 5 && !s.stale) { Notification::create("There was nothing to measure", NotificationIcon::Warning)->show(); stop(false); } return false;
    }
    if (!m_flying) launch(); auto& rec = Recorder::get(); auto& f = m_run->flight(); int left = f.stop - rec.ticks(); step(std::clamp(left, 1, 4) / 240.f); if (m_phase != Phase::Measure || !m_run) return false;
    int t = rec.ticks(); auto p = m_layer->m_player1; if (size_t k = size_t(t - m_trace->front().tick); !died && p && k < m_trace->size()) m_off = std::max<double>(m_off, std::abs(p->m_position.y - (*m_trace)[k].p[0].y));
    if (died) { land(false); return on(); } if (over) { land(true); return on(); }
    if (t == m_last) { if (++m_stuck > 5000) { Notification::create("The level stopped moving. Turn other bots and speedhacks off", NotificationIcon::Error)->show(); stop(true); return false; } } else { m_stuck = 0; m_last = t; }
    if (t < f.stop) return true;
    if (f.settle && t < f.stop + 400) { // an airborne cube has not passed anything yet: a late jump dies on the way down
        auto air = [](PlayerObject* q) { return q && !q->m_isOnGround && !q->m_isShip && !q->m_isBird && !q->m_isDart && !q->m_isSwing; }; if (air(p) || (m_layer->m_gameState.m_isDualMode && air(m_layer->m_player2))) { m_more = t + 30; return true; } if (t < m_more) return true;
    }
    land(true); return on();
}
void Real::frame(std::function<void(float)> const& step) { auto t0 = Clock::now(); while (turn(step) && Clock::now() - t0 < std::chrono::milliseconds(40)) {} if (on()) show(); }
std::string Real::status() const {
    if (m_phase == Phase::Replay) return "Real game: playing the run once"; if (m_phase == Phase::Wait) return fmt::format("Real game: first guess {:.0f}%", Session::get().result.progress * 100); if (!m_run) return "";
    double gone = std::chrono::duration<double>(Clock::now() - m_from).count(); int n = m_run->done(), all = std::max(1, m_run->total()); std::string left = "--"; if (n > 3) { int s = int(gone / n * (all - n)); left = s >= 3600 ? fmt::format("{}h {:02}m", s / 3600, s / 60 % 60) : fmt::format("{}:{:02}", s / 60, s % 60); }
    return fmt::format("Real game: input {} of {}, about {} left\nPause to stop. Finished inputs are kept", std::min(n + 1, all), all, left);
}
void Real::show() {
    if (!m_label) { auto w = CCDirector::get()->getWinSize(); m_label = CCLabelBMFont::create("", "bigFont.fnt"); m_label->setID("real-status"_spr); m_label->setAlignment(kCCTextAlignmentCenter); m_label->setPosition({w.width / 2, w.height / 2}); m_layer->addChild(m_label, 9999); }
    m_label->setString(status().c_str()); m_label->limitLabelWidth(CCDirector::get()->getWinSize().width * .8f, .5f, .1f);
}
void Real::stop(bool keep) {
    if (!on()) return; auto run = std::move(m_run); auto was = m_phase; m_phase = Phase::Off; m_flying = false; quiet(false); if (m_label) { m_label->removeFromParent(); m_label = nullptr; }
    m_layer->m_attempts = m_attempts; if (m_layer->m_objectLayer) m_layer->m_objectLayer->setVisible(m_wasVisible); auto& s = Session::get();
    if (was == Phase::Measure && keep && run) { s.keep(run->windows()); log::info("measured {} of {} inputs in {} attempts, {} could not be repeated", run->measured, run->total(), run->attempts, run->unsteady); }
    if (was == Phase::Measure) { placing = true; m_layer->removeAllCheckpoints(); placing = false; if (m_layer->m_isPracticeMode != m_wasPractice) m_layer->togglePracticeMode(m_wasPractice); }
    if (finished) finished(); if (was == Phase::Measure && keep && run) { s.analyse(); Notification::create(run->measured ? fmt::format("{} of {} inputs measured in the real game", run->measured, run->total()) : "The game did not repeat this run, nothing was measured", run->measured ? NotificationIcon::Success : NotificationIcon::Warning)->show(); }
}
void Real::abort() { if (!on()) return; if (m_run && measuring()) Session::get().keep(m_run->windows()); m_phase = Phase::Off; m_run.reset(); m_guess.reset(); quiet(false); m_label = nullptr; m_layer = nullptr; }

class $modify(GJBaseGameLayer) {
    void update(float dt) { auto& r = Real::get(); if (!r.on(this)) return GJBaseGameLayer::update(dt); r.frame([this](float d) { GJBaseGameLayer::update(d); }); }
};
class $modify(PlayLayer) {
    void destroyPlayer(PlayerObject* p, GameObject* o) { auto& r = Real::get(); if (!r.measuring() || !r.on(this) || o == m_anticheatSpike) return PlayLayer::destroyPlayer(p, o); r.died = true; } // the game also "kills" the player with a spike of its own at the start, to catch cheats
    void playEndAnimationToPos(CCPoint at) { auto& r = Real::get(); if (r.measuring() && r.on(this)) { r.over = true; return; } PlayLayer::playEndAnimationToPos(at); }
    void updateAttempts() { if (!Real::get().on(this)) PlayLayer::updateAttempts(); }
    void storeCheckpoint(CheckpointObject* c) { auto& r = Real::get(); if (r.on(this) && !r.placing) return; PlayLayer::storeCheckpoint(c); } // no automatic ones in between
};
class $modify(PlayerObject) { void incrementJumps() { if (!Real::get().on()) PlayerObject::incrementJumps(); } };
class $modify(GameStatsManager) { void incrementStat(char const* k, int n) { if (!Real::get().on()) GameStatsManager::incrementStat(k, n); } };
