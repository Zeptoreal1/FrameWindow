#pragma once
// NaNDL difficulty model - https://nandl.pages.dev/#formula
// Same behaviour as the site's calculator.js, evaluated in log space so that
// completion probabilities far below DBL_MIN do not underflow.
#include <cmath>
#include <limits>
#include <optional>
#include <string>
#include <vector>

namespace nandl {
inline constexpr double kDefaultKt = 0.0016520833717346;
inline constexpr double kDefaultKu = 0.0002727763242154;
inline constexpr double kDefaultKc = 0.2784421686721826; // experimental

struct Row { int input; double time; std::optional<double> window; }; // nullopt = "-"
struct Settings {
    double gameFps = 240, windowFps = 240, respawn = 0, target = 86400;
    double kt = 0, ku = 0, kc = 0;
    bool timeInSeconds = true;
};
struct Stats {
    double logP = 0;            // ln P(C)
    double attemptTime = 0;     // E[T_A]
    double logTotal = 0;        // ln E[T_C]
    std::vector<double> logp;   // ln p_i
    double success() const { return std::exp(logP); }
    double attempts() const { return std::exp(-logP); }
    double total() const { return std::exp(logTotal); }
};
struct Solution { bool ok = false; double L = 0; Stats stats; std::string error; };

Stats compute(std::vector<Row> const& rows, Settings const& s, double L);
Solution solve(std::vector<Row> const& rows, Settings const& s);
// Required L of every prefix rows[0..k]; drives the live counter.
std::vector<double> cumulative(std::vector<Row> const& rows, Settings const& s);
}
