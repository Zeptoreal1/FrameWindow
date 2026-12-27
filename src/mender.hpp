#pragma once
#include "session.hpp"
#include "../core/mend.hpp"
// A macro from another bot or a simulator that dies here: core/mend.cpp re-times it on a thread of its own, and the result is
// saved beside the original. The original is never changed.
class Mender : public cocos2d::CCObject {
public:
    static Mender& get();
    void offer(PlayLayer* l, std::shared_ptr<macro::Macro> m, float died); // asks first
    bool running() const { return m_running; } float progress() const { return m_far; }
    void update(float) override;
private:
    void start(); struct Shared { std::atomic<bool> stop{false}, done{false}; std::atomic<float> far{0}; mend::Result out; };
    std::shared_ptr<Shared> m_job; macro::Macro m_macro; analysis::Level m_level; float m_end = 0, m_far = 0; bool m_running = false, m_driven = false;
};
