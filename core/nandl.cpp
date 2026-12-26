#include "nandl.hpp"
#include <algorithm>
namespace nandl {
static double logAdd(double a, double b) {
    if (a < b) std::swap(a, b);
    return std::isinf(b) && b < 0 ? a : a + std::log1p(std::exp(b - a));
}
static constexpr double NINF = -std::numeric_limits<double>::infinity();

static Stats computeN(std::vector<Row> const& rows, size_t n, Settings const& s, double L, bool keep) {
    Stats out;
    if (keep) out.logp.reserve(n);
    double maxN = 0;
    if (s.kc > 0) for (size_t i = 0; i < n; i++) if (rows[i].window) maxN = std::max(maxN, *rows[i].window == 0 ? 1. : *rows[i].window);
    double logr = 0, logSum = NINF, prevT = 0; int prevI = 0;
    for (size_t i = 0; i < n; i++) {
        auto const& r = rows[i];
        double t = s.respawn + (s.timeInSeconds ? r.time : r.time / s.gameFps);
        double mult = std::exp(-s.kt * t) * std::exp(-s.ku * r.input);
        double dt = 1;
        if (r.input != prevI) { dt = (t - prevT) / (r.input - prevI); if (dt == 0 || std::isnan(dt)) dt = 1; }
        if (s.kc != 0) mult *= std::pow(4.0 / std::max(1.0, 2.0 / dt), s.kc);
        double logp = 0, logq = NINF;
        if (r.window || s.kc > 0) {
            double N = r.window ? (*r.window == 0 ? 1 : *r.window) : maxN + 1;
            double k = std::max(0.5 * (N / s.windowFps) * L, 0.0) * mult / std::sqrt(2.0);
            double q = std::erfc(k);
            logq = std::log(q);
            logp = q < 0.5 ? std::log1p(-q) : std::log(std::erf(k));
        }
        if (t > 0) logSum = logAdd(logSum, std::log(t) + logr + logq);
        logr += logp;
        if (keep) out.logp.push_back(logp);
        prevT = t; prevI = r.input;
        if (i + 1 == n && t > 0) logSum = logAdd(logSum, std::log(t) + logr);
    }
    out.logP = logr;
    out.attemptTime = std::exp(logSum);
    out.logTotal = std::isinf(logr) ? std::numeric_limits<double>::infinity() : logSum - logr;
    return out;
}
Stats compute(std::vector<Row> const& rows, Settings const& s, double L) { return computeN(rows, rows.size(), s, L, true); }

static Solution solveN(std::vector<Row> const& rows, size_t n, Settings const& s, double hint, bool keep) {
    Solution r;
    if (!n) { r.error = "No inputs"; return r; }
    bool any = false;
    for (size_t i = 0; i < n; i++) any |= rows[i].window.has_value();
    if (!any && s.kc <= 0) { r.error = "Every window is ignored"; return r; }
    double tn = s.respawn + (s.timeInSeconds ? rows[n - 1].time : rows[n - 1].time / s.gameFps);
    if (s.target <= tn) { r.error = "Target time must exceed the final input time"; return r; }
    double goal = std::log(s.target), lo = 0, hi = hint > 0 ? hint * 1.02 : 100;
    int g = 0;
    while (!(computeN(rows, n, s, hi, false).logTotal <= goal)) { lo = hi; hi *= 2; if (++g > 140) { r.error = "No solution"; return r; } }
    for (int i = 0; i < 200 && hi - lo > 1e-13 * hi; i++) {
        double m = 0.5 * (lo + hi);
        if (computeN(rows, n, s, m, false).logTotal > goal) lo = m; else hi = m;
    }
    r.ok = true; r.L = hi; r.stats = computeN(rows, n, s, hi, keep);
    return r;
}
Solution solve(std::vector<Row> const& rows, Settings const& s) { return solveN(rows, rows.size(), s, 0, true); }
std::vector<double> cumulative(std::vector<Row> const& rows, Settings const& s) {
    std::vector<double> out; out.reserve(rows.size()); double h = 0;
    for (size_t i = 1; i <= rows.size(); i++) { auto r = solveN(rows, i, s, h, false); out.push_back(r.ok ? h = r.L : h); }
    return out;
}
}
