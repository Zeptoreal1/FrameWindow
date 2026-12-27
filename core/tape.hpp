#pragma once
// Auto beat's live view: every try the solver makes in the game is written down tick by tick, and the last one worth seeing is
// played back at normal speed. The solver itself runs far too fast to look at, with the game's own picture switched off.
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <memory>
#include <vector>
namespace tape {
struct Step { float x = 0, y = 0, y2 = 0, turn = 0, turn2 = 0; uint8_t mode = 0, mode2 = 0; bool flip = false, flip2 = false, dual = false, held = false, mini = false; };
struct Try { std::vector<Step> steps; int number = 0; bool died = false; float reached() const { return steps.empty() ? 0 : steps.back().x; } };
using TryPtr = std::shared_ptr<Try const>;
class Recorder {
public:
    void clear() { *this = {}; }
    // `t` counts from the start of the level. Going back to an earlier tick (a checkpoint, a new attempt) begins another try that shares what came before.
    void add(long long t, Step const& s) {
        if (t < 0 || t > 240 * 3600) return; size_t i = size_t(t); auto& v = m_now.steps; if (i < m_first + v.size()) { close(); m_now.died = false; v.resize(i > m_first ? i - m_first : 0); }
        if (v.empty() || i > m_first + v.size() + 8) { v.clear(); m_first = i; } // begun in the middle: nothing before it is known
        while (m_first + v.size() <= i) v.push_back(s); m_fresh = true;
    }
    void died() { if (m_fresh) { m_now.died = true; close(); } }
    void close() { // short looks around near the start are not worth showing once something got further
        if (!m_fresh) return; m_fresh = false; if (m_now.steps.size() < 60 || m_now.reached() < m_best * .5f) return; m_best = std::max(m_best, m_now.reached()); m_now.number++; m_last = std::make_shared<Try>(m_now);
    }
    TryPtr last() const { return m_last; }
private:
    Try m_now; TryPtr m_last; size_t m_first = 0; float m_best = 0; bool m_fresh = false;
};
// Plays the end of a try, again and again, and goes to a newer one between two rounds.
class Player {
public:
    static constexpr double kShow = 8, kHold = .8; // seconds shown before the end, and how long the end stays
    void clear() { *this = {}; }
    void run(double dt, TryPtr const& newest) {
        if (!m_try) { if (!newest) return; begin(newest); } else m_at += std::clamp(dt, 0., .25) * 240;
        if (m_at >= double(m_try->steps.size() - 1) + kHold * 240) begin(newest ? newest : m_try);
        auto& s = now(); if (m_cut) { m_camY = s.y; m_cut = false; } double y = s.dual ? (s.y + s.y2) / 2 : s.y; m_camY += float((y - m_camY) * (1 - std::exp(-3 * std::clamp(dt, 0., .25)))); m_camY = std::clamp(m_camY, s.y - 90, s.y + 90);
    }
    bool ready() const { return m_try != nullptr; } bool ended() const { return m_try && m_at >= double(m_try->steps.size() - 1); } bool cut() const { return m_cut; }
    Step const& now() const { return m_try->steps[std::min(m_try->steps.size() - 1, size_t(m_at))]; }
    size_t index() const { return std::min(m_try->steps.size() - 1, size_t(m_at)); } TryPtr const& playing() const { return m_try; }
    float camY(float height) const { return std::max(height / 2 + 20, m_camY); } // the ground stays at the bottom of the screen
private:
    void begin(TryPtr t) { m_try = std::move(t); m_at = std::max(0., double(m_try->steps.size() - 1) - kShow * 240); m_cut = true; }
    TryPtr m_try; double m_at = 0; float m_camY = 0; bool m_cut = false;
};
}
