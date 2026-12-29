#include "models.hpp"
#include <cstdio>
#include <deque>
#include <random>
#include <string>
constexpr double DT = 1.0 / 240;
template <class T> void fly(T& m, Plane& f, Keys k, double s) { for (int i = 0; i < std::lround(s / DT); ++i) m.step(f, k, DT); }
double wrap(double a) { return std::remainder(a, 2 * M_PI); }

template <class T> void all(T fresh) { T m = fresh;
    printf("\n== %s\n", T::name);
    { T m = fresh; Plane f; start(m, f); fly(m, f, {}, 60); printf("no key 60 s:      speed %.1f, height %+.0f, bank %.1f, climb %.1f\n", f.speed(), f.at.z, f.bank() / deg, f.climb() / deg); }
    { T m = fresh; Plane f; start(m, f); fly(m, f, {1}, 0.5); double b0 = f.bank(); fly(m, f, {}, 1); double b1 = f.bank(), h0 = f.at.z; double head = f.heading(), turned = 0; for (int i = 0; i < 40 * 240; ++i) { m.step(f, {}, DT); turned += wrap(f.heading() - head); head = f.heading(); }
      printf("D 0.5 s, then 40 s: bank %.0f, %.0f, at the end %.0f; turned %.0f deg, height %+.0f, speed %.1f, climb %.1f\n", b0 / deg, b1 / deg, f.bank() / deg, turned / deg, f.at.z - h0, f.speed(), f.climb() / deg); }
    for (double v0 : {50.0, 55.0, 61.0, 68.0, 75.0, 85.0}) {
        T m = fresh; Plane f; f.v = {0, v0, 0}; f.motor = 1; start(m, f); double round = 0, top = 0, slow = v0, most = 0, t = 0, hs = 0; V old = f.nose;
        while (round < 2 * M_PI && t < 40) { m.step(f, {0, 1}, DT); t += DT; round += std::atan2(dot(cross(old, f.nose), f.right), dot(old, f.nose)); old = f.nose; top = std::max(top, f.at.z); slow = std::min(slow, f.speed()); most = std::max(most, f.load); hs = std::max(hs, std::abs(f.alpha)); }
        printf("loop from %.0f m/s: %s %.1f s, top %+.0f m, end %+.0f m, slowest %.0f, most load %.1f g, most alpha %.0f, bank at end %.0f, end speed %.0f\n", v0, t < 40 ? "round in" : "NOT ROUND", t, top, f.at.z, slow, most, hs / deg, f.bank() / deg, f.speed());
    }
    { T m = fresh; Plane f; start(m, f); double round = 0, t = 0; while (round < 2 * M_PI && t < 30) { m.step(f, {1}, DT); round += f.p * DT; t += DT; } printf("roll, D held:     %.1f s, height %+.0f m, climb %.0f, heading %.0f, bank %.0f\n", t, f.at.z, f.climb() / deg, f.heading() / deg, f.bank() / deg);
      fly(m, f, {}, 5); printf("   5 s later:     bank %.0f, climb %.0f, speed %.0f, height %+.0f\n", f.bank() / deg, f.climb() / deg, f.speed(), f.at.z); }
    { T m = fresh; Plane f; f.motor = 0; start(m, f); double slow = 99, ha = 0; for (int i = 0; i < 25 * 240; ++i) { m.step(f, {0, 1}, DT); slow = std::min(slow, f.speed()); ha = std::max(ha, f.alpha); } double h = f.at.z, r = f.r, b = f.bank(); fly(m, f, {}, 10);
      printf("motor off, S held 25 s: slowest %.0f m/s, most alpha %.0f, then bank %.0f, yaw %.0f deg/s; 10 s without keys: height %+.0f, speed %.0f, bank %.0f, climb %.0f\n", slow, ha / deg, b / deg, r / deg, f.at.z - h, f.speed(), f.bank() / deg, f.climb() / deg); }
    { T m = fresh; Plane f; start(m, f); fly(m, f, {0, 0, 1}, 2); double b = f.beta, bk = f.bank(); fly(m, f, {}, 3); printf("rudder 2 s:       slip %.0f deg, bank %.0f; 3 s later slip %.1f, bank %.0f, heading %.0f\n", b / deg, bk / deg, f.beta / deg, f.bank() / deg, f.heading() / deg); }
    // A pilot by keys: sees the plane 0.2 s late, decides every 0.1 s, looks 0.3 s ahead.
    { double sb = 0, sc = 0; int n = 0, presses = 0; T m = fresh; Plane f; start(m, f); std::deque<Plane> seen; Keys k, was; 
      for (int i = 0; i < 120 * 240; ++i) { const double t = i * DT; seen.push_back(f); if (seen.size() > 48) seen.pop_front();
        const double wb = (int(t / 20) % 2 ? -30 : 30) * deg, wc = (int(t / 30) % 2 ? -8 : 5) * deg;
        if (i % 24 == 0) { const Plane& s = seen.front(); const double eb = wrap(wb - s.bank() - 0.3 * s.p), ec = wc - s.climb() - 0.3 * s.q * std::cos(s.bank());
          k.roll = std::abs(eb) > 4 * deg ? (eb > 0 ? 1 : -1) : 0; k.pitch = std::abs(ec) > 2 * deg ? (ec > 0 ? 1 : -1) : 0; f.motor = 0.85; presses += (k.roll != was.roll && k.roll) + (k.pitch != was.pitch && k.pitch); was = k; }
        m.step(f, k, DT); if (std::fmod(t, 20) > 5 && std::fmod(t, 30) > 5) { sb += std::pow(wrap(wb - f.bank()), 2); sc += std::pow(wc - f.climb(), 2); ++n; } }
      printf("pilot by keys, 120 s: off by bank %.1f, climb %.1f deg (rms), %d presses a minute, height %+.0f\n", std::sqrt(sb / n) / deg, std::sqrt(sc / n) / deg, presses / 2, f.at.z); }
    // Random pilots
    { std::mt19937 rng(1); int spun = 0, bad = 0; double most = 0, least = 0, slow = 99, fast = 0, turnrate = 0; const int N = 60;
      for (int n = 0; n < N; ++n) { T m = fresh; Plane f; start(m, f); Keys k; double out = 0; bool sp = false; for (int i = 0; i < 60 * 240; ++i) { if (i % 120 == 0 && rng() % 3 == 0) k = {int(rng() % 3) - 1, int(rng() % 3) - 1, rng() % 4 ? 0 : int(rng() % 3) - 1, int(rng() % 3) - 1}; m.step(f, k, DT);
          out = std::abs(f.alpha) > 0.33 ? out + DT : 0; sp |= out > 4; most = std::max(most, f.load); least = std::min(least, f.load); slow = std::min(slow, f.speed()); fast = std::max(fast, f.speed()); turnrate = std::max(turnrate, std::sqrt(f.q * f.q + f.r * f.r)); if (!std::isfinite(f.speed())) { ++bad; break; } } spun += sp; }
      printf("%d random pilots, 60 s: stalled over 4 s %d, not finite %d, load %.1f to %.1f g, speed %.0f to %.0f, nose at most %.0f deg/s\n", N, spun, bad, least, most, slow, fast, turnrate / deg); }
}
int main(int n, char** arg) {
  const std::string w = arg[1]; const double x = n > 2 ? atof(arg[2]) : 0;
  if (w == "2b") all(TwoB{}); if (w == "2bs") { TwoB m; m.can_stall = true; all(m); }
  if (w == "3") { Three m; m.pull_deg = x; printf("elevator %.0f deg", x); all(m); }
}
