#pragma once
// Look of the markers, counter rows, top-right comments and placement of the numbers.
// Shared by the in-game overlay and the test renderer.
#include "analyzer.hpp"
#include <cstdio>
#include <string>
namespace layout {
struct Rgb { uint8_t r, g, b; bool operator==(Rgb const&) const = default; };
inline constexpr Rgb kGrey{150, 150, 150}, kPink{255, 0, 145}, kWhite{255, 255, 255};

// Whole: 240 FPS frames, "1, 2, 3, 4, 5-6, 7-8, 9-12". Sub: click-between-frames, "0-1, 1-2 ... 10-12".
// Tight: chosen by itself for levels where nothing is wider than two frames; half-frame rows.
// Wide: chosen by itself for levels where nothing is under nine frames; each row counts from its number up to the next.
// Fine: Sub with the first row in two, chosen by itself once a level has a window of half a frame or less.
// Tiny: chosen by itself for levels where nothing is wider than half a frame; tenths of a frame.
enum class Style { Whole, Sub, Tight, Wide, Fine, Tiny };
// Sizes are given in frames of this many a second. 240 is one step of the physics and what NaNDL counts in; the formula always does.
inline double& rate() { static double r = sim::kTps; return r; }
inline bool rated() { return std::abs(rate() - sim::kTps) > 1e-6; }
inline double frames(double ticks) { return ticks * rate() / sim::kTps; }
inline bool sub(Style s) { return s == Style::Sub || s == Style::Tight || s == Style::Fine || s == Style::Tiny; }
struct Row { char const* name; double max; Rgb c; }; // max is inclusive
inline constexpr Row kWhole[] = {{"1:", 1, {255, 97, 80}}, {"2:", 2, {255, 180, 75}}, {"3:", 3, {255, 247, 115}}, {"4:", 4, {255, 255, 255}}, {"5-6:", 6, {134, 236, 138}}, {"7-8:", 8, {115, 190, 255}}, {"9-12:", 12, {118, 126, 255}}};
inline constexpr Row kSub[] = {{"0-1:", 1, {255, 98, 140}}, {"1-2:", 2, {255, 97, 80}}, {"2-3:", 3, {255, 180, 75}}, {"3-4:", 4, {255, 247, 135}}, {"4-5:", 5, {134, 236, 136}}, {"5-6:", 6, {128, 242, 255}}, {"6-8:", 8, {115, 188, 255}}, {"8-10:", 10, {116, 126, 255}}, {"10-12:", 12, {182, 133, 255}}};
inline constexpr Row kFine[] = {{"0-0.5:", 0.5, {255, 0, 145}}, {"0.5-1:", 1, {255, 60, 170}}, kSub[1], kSub[2], kSub[3], kSub[4], kSub[5], kSub[6], kSub[7], kSub[8]};
inline constexpr Row kTight[] = {{"0-0.5:", 0.5, {255, 0, 145}}, {"0.5-1:", 1, {255, 97, 80}}, {"1-1.5:", 1.5, {255, 180, 75}}, {"1.5-2:", 2, {255, 247, 115}}};
inline constexpr Row kTiny[] = {{"0-0.1:", 0.1, {255, 0, 145}}, {"0.1-0.2:", 0.2, {255, 97, 80}}, {"0.2-0.3:", 0.3, {255, 180, 75}}, {"0.3-0.4:", 0.4, {255, 247, 115}}, {"0.4-0.5:", 0.5, {134, 236, 138}}};
inline constexpr Row kEasy[] = {{"9+:", 10, {30, 150, 255}}, {"11+:", 12, {60, 110, 240}}, {"13+:", 14, {100, 82, 235}}, {"15+:", 16, {132, 80, 205}}, {"17+:", 20, {190, 50, 220}}, {"21+:", 29, {220, 122, 190}}, {"30+:", 39, {220, 152, 152}}, {"40+:", 49, {220, 184, 148}}, {"50+:", 1e9, {234, 234, 162}}};
inline constexpr int kEasyReach = 60; // ticks each way, so that the last rows can be told apart
inline constexpr Rgb kWide{168, 92, 246}; // more than 12
inline int rows(Style s) { return s == Style::Whole ? 7 : s == Style::Tight ? 4 : s == Style::Tiny ? 5 : s == Style::Fine ? 10 : 9; }
inline int listed(Style s) { return rows(s) + (s != Style::Wide); } // with a last row for everything wider
inline char const* wider(Style s) { return s == Style::Tight ? "2+:" : s == Style::Tiny ? "0.5+:" : "13+:"; }
inline Row const& row(Style s, int i) { return s == Style::Whole ? kWhole[i] : s == Style::Sub ? kSub[i] : s == Style::Tight ? kTight[i] : s == Style::Tiny ? kTiny[i] : s == Style::Fine ? kFine[i] : kEasy[i]; }
inline double size(analysis::Window const& w, Style s) { return sub(s) || rated() ? frames(w.width()) : w.ticks(); }
// Every input that counts is a 0 or 1 frame timing (under two frames wide), and there are enough of them to say so.
inline bool tight(std::vector<analysis::Window> const& all) {
    int n = 0; for (auto& w : all) { if (!w.analysed || w.main < 0 || w.open()) continue; if (w.capLo || w.capHi || (rated() ? frames(w.width()) > 2 : w.ticks() > 2 || w.width() > 2)) return false; n++; } return n >= 3;
}
inline bool halves(std::vector<analysis::Window> const& all) { for (auto& w : all) if (w.analysed && w.main >= 0 && !w.open() && frames(w.width()) <= 0.5) return true; return false; }
// Every input that counts is half a frame or less.
inline bool tiny(std::vector<analysis::Window> const& all) { int n = 0, small = 0; for (auto& w : all) { if (!w.analysed || w.main < 0 || w.open()) continue; double d = frames(w.width()); if (d > 1) return false; n++; small += d <= 0.5; } return n >= 3 && small * 10 >= n * 9; } // nothing over a frame, and nearly everything under half of one
// Nothing that counts is under nine frames.
inline bool easy(std::vector<analysis::Window> const& all) { int n = 0; for (auto& w : all) { if (!w.analysed || w.main < 0) continue; if ((rated() ? frames(w.width()) : w.ticks()) < 9 && !w.open()) return false; n++; } return n >= 3; } // those open at both ends may only look free until they are followed further
// index of the counter row, or rows(s) for anything wider than 12
inline int rowOf(analysis::Window const& w, Style s) { double v = size(w, s); int i = 0; while (i < rows(s) && v > row(s, i).max + 1e-9) i++; return i; }
// No timing works, not even the recorded one. If the game itself got through (`suspect`), the simulation is what is wrong,
// and nothing is known about the window: that is unknown(), never "impossible".
inline bool impossible(analysis::Window const& w) { return w.analysed && w.main < 0 && !w.suspect && !w.ended; }
inline bool unknown(analysis::Window const& w) { return w.analysed && w.main < 0 && w.suspect; }
inline Rgb colour(analysis::Window const& w, Style s, bool refined) {
    if (!w.analysed || w.main < 0) return kGrey;
    if (s != Style::Tight && s != Style::Fine && s != Style::Tiny && (s == Style::Sub || refined) && frames(w.width()) < 1) return kPink;
    int i = rowOf(w, s); return i < rows(s) ? row(s, i).c : kWide;
}
// "1432" -> "1,432"
inline std::string group(std::string s) { size_t e = s.find('.'); if (e == s.npos) e = s.size(); for (; e > 3; ) { e -= 3; if (s[e - 1] != '-') s.insert(e, ","); } return s; }
inline double ms(double ticks) { return ticks * 1000 / sim::kTps; }
inline std::string num(double v) { char b[24]; std::snprintf(b, sizeof b, v < 1 ? "%.2f" : v < 100 ? "%.1f" : "%.0f", v); return b; }
// "?" alone: the game got through here but the simulation did not, so there is no number.
// "5" measured frames, "5.3" / "0.42" sub-frame width, "x" no timing works. Then: "+" reached the search limit,
// "-" right behind the number: a release, otherwise it is a click. "~" other separate windows exist, "^" budget ran out (lower bound), "?" simulation disagrees with the game.
inline std::string text(analysis::Window const& w, Style st, bool refined, bool release = false) {
    if (!w.analysed) return "";
    if (w.ended) return ""; // the run stopped here, before its next input: there is nothing to measure against
    if (unknown(w)) return release ? "?-" : "?";
    std::string s = w.main < 0 ? "x" : sub(st) || refined || rated() ? num(frames(w.width())) : std::to_string(w.ticks());
    if (release) s += "-";
    if (w.main >= 0 && (w.capLo || w.capHi)) s += "+";
    if (w.main >= 0 && w.parts.size() > 1) s += "~";
    if (w.incomplete) s += "^";
    if (w.suspect) s += "?";
    return s;
}

// Text for the top right corner: lines of coloured pieces. Empty when there is nothing special to say.
struct Piece { std::string s; Rgb c; };
using Line = std::vector<Piece>;
inline constexpr Rgb kSay{205, 205, 205};
// What moving the input before does to this window: "Ranges (2.3) to (1.9) across (10.8)", with the earlier input's window last.
inline std::vector<Line> relation(analysis::Vary const& v, Style st, bool refined) {
    if (v.at.size() < 3) return {}; auto paint = [&](double x) { analysis::Window w; w.analysed = true; w.main = 0; w.parts = {{0, std::max(0, int(x) - 1), 0, x, true}}; return colour(w, st, refined); };
    auto val = [&](double x, bool about = false) { return Piece{std::string("(") + (about ? "~" : "") + num(frames(x)) + ")", paint(x)}; };
    float a = v.at.front()[1], b = v.at.back()[1], hi = a, lo = a, drop = 0, need = 0; size_t top = 0, cut = 0; int up = 0, down = 0;
    for (size_t i = 0; i < v.at.size(); i++) { float y = v.at[i][1]; if (y > hi) hi = y, top = i; lo = std::min(lo, y); if (i) { float d = y - v.at[i - 1][1]; if (std::abs(d) > .06f * std::max(1.f, hi)) (d > 0 ? up : down)++; if (std::abs(d) > std::abs(drop)) drop = d, cut = i; } }
    need = std::max(.15f, .12f * hi); if (hi - lo < need) return {}; // the same wherever the other one is
    Piece across{std::string("(") + (v.more ? ">" : "") + num(frames(v.across)) + (v.split ? "~)" : ")"), kSay}; auto w = [](char const* t) { return Piece{t, kSay}; };
    if (std::abs(drop) > .55f * hi && v.at.size() > 3) { // one step makes most of the difference
        float x = (v.at[cut - 1][0] + v.at[cut][0]) / 2; return drop < 0 ? std::vector<Line>{{w("Falls sharply to "), val(v.at[cut][1]), w(" @ "), {"(" + num(frames(x)) + ")", kSay}}} : std::vector<Line>{{w("Jumps to "), val(v.at[cut][1]), w(" @ "), {"(" + num(frames(x)) + ")", kSay}}};
    }
    if (hi - std::max(a, b) >= need) return {{w("Maximum around "), val(v.at[top][1])}};
    if (std::min(a, b) - lo >= need) return {{w("Minimum "), val(lo)}, {w("up to "), val(hi)}};
    if (up && down) return {{w("Maximum "), val(hi, true)}};
    return {{w("Ranges "), val(a), w(" to "), val(b)}, {w("across "), across}};
}
inline std::vector<Line> comment(analysis::Window const& w, Style st, bool refined, int maxShift, analysis::Vary const* v = nullptr) {
    std::vector<Line> out; if (!w.analysed || w.ended) return out;
    char b[96]; auto f = [&](char const* t, auto... a) { std::snprintf(b, sizeof b, t, a...); return std::string(b); };
    if (unknown(w)) return {{{"Could not work this one out", kSay}}, {{w.parted ? f("(game differs at frame %d)", w.parted) : std::string("(the game did something else)"), kGrey}}};
    if (w.main < 0) {
        if (w.incomplete) return {{{"Too complex to be sure", kSay}}};
        if (w.parts.empty()) return {{{"This input", kSay}}, {{"is ", kSay}, {"IMPOSSIBLE", kGrey}}, {{f("(%d frames each way tested)", maxShift), kGrey}}};
        auto& p = w.parts[0]; double at = std::abs(p.rlo) < std::abs(p.rhi) ? p.rlo : p.rhi;
        return {{{"This timing is ", kSay}, {"IMPOSSIBLE", kGrey}}, {{"Works ", kSay}, {num(frames(std::abs(at))), kPink}, {at < 0 ? " frames earlier" : " frames later", kSay}}};
    }
    double apart = 1e9; for (int i = 0; i < int(w.parts.size()); i++) if (i != w.main) apart = std::min(apart, i < w.main ? w.parts[w.main].rlo - w.parts[i].rhi : w.parts[i].rlo - w.parts[w.main].rhi);
    if (apart <= 8) { // the main one and the nearest other, measured from the start of the earlier of the two
        int o = -1; double d = 1e9; auto& m = w.parts[w.main];
        for (int i = 0; i < int(w.parts.size()); i++) if (i != w.main) { auto& q = w.parts[i]; double g = i < w.main ? m.rlo - q.rhi : q.rlo - m.rhi; if (g < d) { d = g; o = i; } }
        auto &x = w.parts[std::min(o, w.main)], &y = w.parts[std::max(o, w.main)]; double z = x.rlo; auto k = colour(w, st, refined);
        out.push_back({{"Has a disconnected ", kSay}, {f("(%.2f)", frames(w.parts[o].width())), k}});
        out.push_back({{f("(%.2f, %.2f)", 0.0, frames(x.rhi - z)), k}, {" U ", kSay}, {f("(%.2f, %.2f)", frames(y.rlo - z), frames(y.rhi - z)), k}});
        if (v) for (auto& l : relation(*v, st, refined)) out.push_back(l); return out;
    }
    if ((sub(st) || refined) && frames(w.width()) < 1) out = {{{num(frames(w.width())), kPink}, {" frame window", kSay}}, {{f("%.2fms", ms(w.width())), kPink}, {f(" (%.0fHz)", 1000 / std::max(1e-3, ms(w.width()))), kSay}}};
    if (v) for (auto& l : relation(*v, st, refined)) out.push_back(l);
    return out;
}
// Everything there is to say about input i, with its place in the level: the hardest one, or the first of a hard streak.
inline std::vector<Line> notes(analysis::Report const& r, size_t i, Style st, bool refined, int maxShift) {
    auto& w = r.windows[i]; if (w.open()) return {}; auto out = comment(w, st, refined, maxShift, i < r.vary.size() ? &r.vary[i] : nullptr); if (!w.analysed || w.main < 0) return out;
    auto counts = [&](size_t k) { auto& q = r.windows[k]; return q.analysed && q.main >= 0 && !q.open(); }; auto val = [&](size_t k) { return Piece{"(" + num(size(r.windows[k], refined ? Style::Sub : st)) + ")", colour(r.windows[k], st, refined)}; };
    size_t n = 0; bool hardest = true; for (size_t k = 0; k < r.windows.size(); k++) if (counts(k)) { n++; if (r.windows[k].width() < w.width() - 1e-6 || (k < i && r.windows[k].width() < w.width() + 1e-6)) hardest = false; }
    if (hardest && n >= 5) out.insert(out.begin(), {{"Hardest input ", kSay}, val(i)});
    auto hard = [&](size_t k) { return counts(k) && r.windows[k].width() <= 3 && (k == i || r.events[k].tick - r.events[k - 1].tick <= 120); }; // under half a second apart
    if (w.width() <= 3 && !(i && counts(i - 1) && r.windows[i - 1].width() <= 3 && r.events[i].tick - r.events[i - 1].tick <= 120)) {
        size_t e = i, lo = i, hi = i; while (e < r.windows.size() && hard(e)) { if (r.windows[e].width() < r.windows[lo].width()) lo = e; if (r.windows[e].width() > r.windows[hi].width()) hi = e; e++; }
        if (e - i >= 4) { double secs = (r.events[e - 1].tick - r.events[i].tick) / double(sim::kTps); char b[48]; std::snprintf(b, sizeof b, "%zu hard inputs in %.1fs", e - i, secs); out.push_back({{b, kSay}}); out.push_back({val(lo), {" to ", kSay}, val(hi)}); }
    }
    if (out.size() > 4) out.resize(4); return out;
}
// How a window relates to a screen that only reads touches once per refresh.
struct OnScreen { double frames, hitChance; };
inline OnScreen onScreen(double ticks, double hz) { double f = ticks / sim::kTps * hz; return {f, std::min(1.0, f)}; }

// What a whole run asks of a screen or game that only takes inputs once per frame: how many inputs a frame may miss
// altogether, and the chance that none is missed when each falls at a random moment between frames.
struct AtRate { int count = 0, miss = 0; double worst = 1e9, all = 1; };
inline AtRate atRate(std::vector<analysis::Window> const& all, double hz) {
    AtRate r; for (auto& w : all) { if (!w.analysed || w.main < 0 || w.open()) continue; auto o = onScreen(w.width(), hz); r.count++; r.miss += o.frames < 1 - 1e-9; r.worst = std::min(r.worst, o.frames); r.all *= o.hitChance; } return r;
}
// A swift click: pressed and let go within one frame, so that both land in the same one. Counted for the first `n` inputs.
inline int swifts(std::vector<sim::Event> const& ev, size_t n = size_t(-1)) {
    int c = 0; n = std::min(n, ev.size()); for (size_t i = 1; i < n; i++) if (!ev[i].down) for (size_t k = i; k--;) if (ev[k].button == ev[i].button && ev[k].p2 == ev[i].p2) { c += ev[k].down && frames(ev[i].tick + ev[i].frac - ev[k].tick - ev[k].frac) < 1 - 1e-9; break; } return c;
}
inline constexpr int kRates[] = {30, 60, 75, 90, 120, 144, 165, 180, 240, 360, 480, 1000};
inline int nextRate(int now, int way) { // from any number to the next listed one
    int n = int(std::size(kRates)); if (way > 0) { for (int r : kRates) if (r > now) return r; return kRates[0]; } for (int i = n; i--;) if (kRates[i] < now) return kRates[i]; return kRates[n - 1];
}
inline constexpr float kRing = 26, kText = 12; // object units
struct Label { float x, y, w, scale; bool leader; }; // centre, width, scale, far enough to need a leader line
struct Mark { float x, y, textW; std::vector<std::array<float, 2>> line = {}; }; // textW at scale 1; line: points of the path near by
// Left of the ring as in the reference; moves above, below, right or further out only if that would overlap.
inline std::vector<Label> place(std::vector<Mark> const& m, float s) {
    struct R { float x, y, hw, hh; };
    std::vector<R> taken; std::vector<Label> out; float ring = kRing * s / 2;
    for (auto& k : m) taken.push_back({k.x, k.y, ring * 0.9f, ring * 0.9f});
    for (size_t i = 0; i < m.size(); i++) {
        auto& k = m[i]; Label best{}; float bestCost = 1e9;
        for (float z : {1.f, 0.8f}) {
            float hw = k.textW * s * z / 2, hh = kText * s * z / 2, gx = ring + hw + 1 * s, gy = ring + hh + 0.5f * s;
            float c[][2] = {{-gx, 0}, {0, gy}, {0, -gy}, {gx, 0}, {-gx * .8f, gy}, {gx * .8f, gy}, {-gx * .8f, -gy}, {gx * .8f, -gy}, {0, gy + 2.1f * hh}, {0, -gy - 2.1f * hh}, {0, gy + 4.2f * hh}, {0, -gy - 4.2f * hh}, {0, gy + 6.3f * hh}, {0, -gy - 6.3f * hh}};
            int n = 0;
            for (auto& o : c) {
                R r{k.x + o[0], k.y + o[1], hw, hh}; float over = 0;
                for (size_t j = 0; j < taken.size(); j++) {
                    float a = std::min(r.x + r.hw, taken[j].x + taken[j].hw) - std::max(r.x - r.hw, taken[j].x - taken[j].hw), b = std::min(r.y + r.hh, taken[j].y + taken[j].hh) - std::max(r.y - r.hh, taken[j].y - taken[j].hh);
                    if (a > 0 && b > 0) over += a * b;
                }
                float in = 0; for (auto& q : k.line) in += std::abs(q[0] - r.x) < r.hw && std::abs(q[1] - r.y) < r.hh; // the path running through the number makes it hard to read
                float cost = over * 100 + std::min(in, 6.f) * .6f + n * 0.5f + (z < 1 ? 4 : 0);
                if (cost < bestCost) { bestCost = cost; best = {r.x, r.y, hw * 2, z, n >= 8}; }
                n++;
            }
        }
        taken.push_back({best.x, best.y, best.w / 2, kText * s * best.scale / 2}); out.push_back(best);
    }
    return out;
}
}
