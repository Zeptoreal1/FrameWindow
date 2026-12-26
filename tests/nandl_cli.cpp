// stdin: target windowFps respawn kt ku kc n, then n x (input time window|-1). stdout: L lnP attemptTime total
#include "../core/nandl.hpp"
#include <cstdio>
int main() { nandl::Settings s; int n; while (std::scanf("%lf %lf %lf %lf %lf %lf %d", &s.target, &s.windowFps, &s.respawn, &s.kt, &s.ku, &s.kc, &n) == 7) { std::vector<nandl::Row> r(n); for (auto& x : r) { double w; if (std::scanf("%d %lf %lf", &x.input, &x.time, &w) != 3) return 1; if (w >= 0) x.window = w; } auto a = nandl::solve(r, s); std::printf("%.17g %.17g %.17g %.17g\n", a.ok ? a.L : -1, a.stats.logP, a.stats.attemptTime, a.stats.total()); } }
