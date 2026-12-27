#pragma once
// Development tool: builds levels around a run, so that every press has a chosen room to either side, in parts of a frame.
// The run comes first (forge a path through the modes), then the ground and ceiling around it, on the grid, then for every input
// two spikes: one that is hit when it comes too late, one when too early. Heights here are the simulation's (the game's + 90).
#include "../../core/analyzer.hpp"
#include "../../core/formats.hpp"
#include "../../core/layout.hpp"
#include "../../core/macro.hpp"
#include <cstdio>
#include <fstream>
#include <functional>
#include <map>
#include <random>
#include <set>
#include <thread>
#include <mutex>
namespace forge {
using namespace sim; using namespace analysis;
inline std::string num(double v) { char b[32]; std::snprintf(b, sizeof b, "%.3f", v); std::string s = b; while (s.back() == '0') s.pop_back(); if (s.back() == '.') s.pop_back(); return s == "-0" ? "0" : s; }
struct Spike { int gd; float hw, hh, base, tall, wide; }; // hitbox halves, its centre above the foot, height and half width of the picture
inline constexpr Spike kSpikes[] = {{8, 3, 6, 15, 30, 15}, {103, 2, 3.8f, 9.5f, 19, 10}, {39, 3, 2.8f, 6.75f, 13.5f, 15}, {392, 1.3f, 2.4f, 6, 12, 6.25f}};
struct Out { std::string s; std::vector<Obj> objs; uint32_t id = 1;
    void put(int gd, double x, double y, std::string const& more = "") { s += "1," + std::to_string(gd) + ",2," + num(x) + ",3," + num(y - 90) + more + ";"; }
    static float back(double v) { return std::stof(num(v)); } // what the game reads
    Obj& add(Kind k, int sub, double x, double y, float hw, float hh) { Obj o; o.id = id++; o.kind = k; o.sub = uint8_t(sub); o.x = back(x); o.y = back(y - 90) + 90; o.hw = hw; o.hh = hh; objs.push_back(o); return objs.back(); }
    // turn: quarter turns clockwise. The foot of the spike is at (x, y), it points up, right, down or left.
    void spike(Spike const& k, double x, double y, int turn, std::string const& more = "") { double dx[] = {0, 1, 0, -1}, dy[] = {1, 0, -1, 0}; double cx = x + dx[turn] * k.base, cy = y + dy[turn] * k.base; bool side = turn & 1; add(Kind::Hazard, 0, cx, cy, side ? k.hh : k.hw, side ? k.hw : k.hh); put(k.gd, cx, cy, (turn ? ",6," + std::to_string(turn * 90) : "") + ",64,1" + more); }
};
// Plays with inputs that may fall inside a tick; one state per tick.
inline std::vector<State> play(World const& w, State s, std::vector<Event> const& ev, size_t k, int to) {
    std::vector<State> out{s}; while (s.tick < to && !s.dead()) { double done = 0; for (; k < ev.size() && ev[k].tick <= s.tick; k++) { double f = ev[k].tick < s.tick ? 0 : std::clamp(ev[k].frac, 0., .999); if (f > done) { step(s, w, f - done); done = f; } press(s, w, ev[k], false); } if (done < 1) step(s, w, 1 - done); out.push_back(s); } return out;
}
inline Event moved(Event e, double d) { double t = e.tick + e.frac + d; e.tick = int(std::floor(t + 1e-9)); e.frac = std::max(0., t - e.tick); if (e.frac < 1e-6) e.frac = 0; return e; }
}
