#pragma once
#include "../core/analyzer.hpp"
#include <memory>
using namespace sim;
struct B {
    analysis::Level l; uint32_t id = 1;
    Obj& add(Kind k, int sub, float x, float y, float hw = 15, float hh = 15) { Obj o; o.id = id++; o.kind = k; o.sub = uint8_t(sub); o.x = x; o.y = y; o.hw = hw; o.hh = hh; l.world.objs.push_back(o); return l.world.objs.back(); }
    Obj& block(float x, float y) { return add(Kind::Solid, 0, x, y); }
    Obj& spike(float x, float y) { return add(Kind::Hazard, 0, x, y - 3, 3, 6); } // GD's regular spike box: 6 x 12
    Obj& portal(Mode m, float x, float y) { return add(Kind::ModePortal, int(m), x, y, 17, 43); }
    std::shared_ptr<analysis::Level> done(int end) { l.endTick = end; l.world.build(); return std::make_shared<analysis::Level>(l); }
};

// A wave section whose turns have chosen windows: two spikes behind every turn leave exactly that much time.
struct Gate { uint32_t top, bottom; };
inline std::vector<Gate> wave(B& b, std::vector<int> const& turns, std::vector<double> const& want, std::vector<sim::Event>& ev, State& s, double low = 0.5) {
    std::vector<Gate> out; World none; double per = 2 * speedOf(s.p[0].speed) / 240; bool hold = false; auto tip = [&](double x, double y, bool top) { return b.add(Kind::Hazard, 0, float(x), float(top ? y + 9 : y - 9), 1.5f, 9).id; };
    for (size_t k = 0; k < turns.size(); k++) {
        if (k) { hold = !hold; ev.push_back({s.tick, hold}); press(s, none, hold, false, false); }
        std::vector<Player> P; for (int i = 0; i < turns[k]; i++) { P.push_back(s.p[0]); step(s, none); }
        auto pair = [&](int at, double up, double down) { double ox = P[at].x, hi = -1e9, lo = 1e9, h = P[at].half(); for (auto& p : P) if (std::abs(p.x - ox) < h + 1.5) { hi = std::max(hi, p.y); lo = std::min(lo, p.y); } return Gate{tip(ox, hi + h + up, true), tip(ox, lo - h - down, false)}; };
        int g = std::min(turns[k] - 6, turns[k] * 6 / 10); if (k) out.push_back(pair(g, per * want[k] * (hold ? low : 1 - low), per * want[k] * (hold ? 1 - low : low)));
        for (int i = 6; i < turns[k] - 4; i += 9) if (!k || std::abs(i - g) > 6) pair(i, 26, 26);
    }
    return out;
}
