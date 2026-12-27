#pragma once
#include "session.hpp"
// Frame windows measured by the real game. The level is played as fast as the phone can, without drawing it, from a
// checkpoint a little before each input; core/measure.hpp says what to try, this lets the game play it and reports back.
// Fast stepping, skipping the death and keeping attempts out of the statistics follow Auto Frame Window (MIT, see LICENSES.md).
class Real {
public:
    enum class Phase { Off, Replay, Wait, Measure }; // the run once with everything noted, the simulation's first guess, the measuring
    static Real& get();
    bool on() const { return m_phase != Phase::Off; } bool measuring() const { return m_phase == Phase::Measure; } bool on(GJBaseGameLayer* l) const { return on() && l == m_layer; }
    void begin(PlayLayer* l, bool replay);          // replay: the run has to be played once first
    void frame(std::function<void(float)> const& step); // instead of the game's own update
    bool replayed(bool died, int ticks);            // the run has been played; true: play it again, its inputs were moved a little
    void stop(bool keep);                           // the player paused, or it is done: hands over to `finished`
    void abort();                                   // the level goes away
    bool died = false, over = false, placing = false; // set by the hooks: the player would have died, the level's end was reached, our own checkpoint
    std::function<void()> prepare, finished;        // prepare: get the level ready for measuring; finished: give it back
    std::string status() const;
private:
    void measure(); bool turn(std::function<void(float)> const& step); void launch(); void land(bool lived); void quiet(bool on); void show();
    Phase m_phase = Phase::Off; PlayLayer* m_layer = nullptr; std::unique_ptr<measure::Measurer> m_run; ReportPtr m_report; std::unique_ptr<analysis::Analyzer> m_guess; std::shared_ptr<std::vector<sim::State>> m_trace;
    bool m_flying = false, m_muted = false, m_wasVisible = true, m_wasPractice = false; int m_more = 0, m_stuck = 0, m_last = -1, m_attempts = 0, m_try = 0, m_bestTry = 0, m_bestTicks = -1; double m_off = 0; std::vector<sim::Event> m_events;
    std::chrono::steady_clock::time_point m_from{}; geode::Ref<cocos2d::CCLabelBMFont> m_label;
};
