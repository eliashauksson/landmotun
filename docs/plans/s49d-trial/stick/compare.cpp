// Compares the three ways of the trial with the real flight code. ./real taps|all
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <deque>
#include <functional>
#include <optional>
#include <random>
#include <vector>
#include "core/flight.hpp"
using namespace lm; constexpr double D = 57.29577951, DT = 1.0 / 60;
const TrueGround none = [](WorldPoint) { return std::optional<double>{}; };
double nose(const Flight& f) { return std::asin(std::clamp(drawn_attitude(f, 1).forward.z, -1., 1.)) * D; }
double pic(const Flight& f) { return std::asin(std::clamp(f.eye_way.z, -1., 1.)) * D; }
Flight fresh() { return start_flight({0, 0, 3000}, 0); }
HeldKeys K(int r, int p = 0, int y = 0, int m = 0) { return {.left = r < 0, .right = r > 0, .down = p < 0, .up = p > 0, .more = m > 0, .less = m < 0, .nose_left = y < 0, .nose_right = y > 0}; }
void go(Flight& f, HeldKeys k, double s) { for (int i = 0; i < std::lround(s / DT); ++i) fly(f, k, DT, none); }
void taps() { struct W { const char* n; HeldKeys k; double s; bool roll; }; const double at[] = {.25, .5, .75, 1, 1.5, 2, 3, 5, 10};
  for (W w : {W{"S 0.1 s", K(0, 1), .1, 0}, W{"S 0.3 s", K(0, 1), .3, 0}, W{"S 1 s", K(0, 1), 1, 0}, W{"W 0.3 s", K(0, -1), .3, 0}, W{"D 0.1 s", K(1), .1, 1}, W{"D 0.3 s", K(1), .3, 1}, W{"D 0.7 s", K(1), .7, 1}, W{"D 1 s", K(1), 1, 1}}) {
    Flight f = fresh(); std::vector<double> a, b, c, d; double rel = 0, peak = -99, low = 99; int i = 0;
    for (int s = 1; s <= 600; ++s) { const double t = s * DT; fly(f, t - DT < w.s - 1e-9 ? w.k : HeldKeys{}, DT, none); if (std::abs(t - w.s) < DT / 2) rel = pic(f); if (t >= w.s) { peak = std::max(peak, pic(f)); if (t > w.s + 1) low = std::min(low, pic(f)); }
      if (i < 9 && t >= at[i] - 1e-9) { a.push_back(climb_rad(f) * D); b.push_back(nose(f)); c.push_back(pic(f)); d.push_back(bank_rad(f) * D); ++i; } }
    auto row = [&](const char* q, std::vector<double>& x) { printf("  %-8s %-8s", w.n, q); for (double y : x) printf(" %6.1f", y); };
    if (!w.roll) { row("path", a); puts(""); row("nose", b); puts(""); row("picture", c); printf("   at release %.1f, highest %.1f, then lowest %.1f\n", rel, peak, low); } else { row("bank", d); printf("   height %+.0f, path %.1f\n", f.at.z - 3000, a.back()); } } }
void all() {
  { Flight f = fresh(); go(f, {}, 60); printf("no key 60 s: speed %.1f, height %+.1f, climb %.2f\n", f.speed_m_s, f.at.z - 3000, climb_rad(f) * D); }
  for (double t : {.5, .7}) { Flight f = fresh(); go(f, K(1), t); go(f, {}, 1); const double b = bank_rad(f) * D, h = f.at.z; go(f, {}, 40); printf("D %.1f s, then 40 s: bank %.1f, at the end %.1f; height %+.0f, speed %.1f, climb %.1f\n", t, b, bank_rad(f) * D, f.at.z - h, f.speed_m_s, climb_rad(f) * D); }
  { Flight f = fresh(); go(f, K(1), 1); go(f, {}, 8); const double c = climb_rad(f) * D; while (bank_rad(f) * D > 11.5) fly(f, K(-1), DT, none); go(f, {}, 1); const double c1 = climb_rad(f) * D; go(f, {}, 10); printf("D 1 s, 8 s, levelled: climb %.1f, then %.1f, %.1f\n", c, c1, climb_rad(f) * D); }
  for (double v : {50., 55., 61., 68., 75., 85.}) { Flight f = fresh(); f.speed_m_s = v; f.motor = 1; double round = 0, top = 0, slow = v, most = 0, t = 0; vec3 w = f.way; while (round < 6.2832 && t < 40) { fly(f, K(0, 1), DT, none); t += DT; round += std::atan2(dot(cross(w, f.way), f.right), dot(w, f.way)); w = f.way; top = std::max(top, f.at.z - 3000); slow = std::min(slow, f.speed_m_s); most = std::max(most, load_g(f)); }
    printf("loop from %.0f m/s: %s %.1f s, top %+.0f, end %+.0f, slowest %.0f, most %.1f g\n", v, t < 40 ? "round in" : "NOT ROUND", t, top, f.at.z - 3000, slow, most); }
  { Flight f = fresh(); f.motor = 1; double r = 0, t = 0, b = 0; while (r < 6.2832 && t < 30) { fly(f, K(1), DT, none); r += std::remainder(bank_rad(f) - b, 6.28318530718); b = bank_rad(f); t += DT; } printf("roll: %.1f s, height %+.0f, climb %.0f\n", t, f.at.z - 3000, climb_rad(f) * D); go(f, {}, 5); printf("  5 s later: bank %.0f, climb %.0f, height %+.0f\n", bank_rad(f) * D, climb_rad(f) * D, f.at.z - 3000); }
  { Flight f = fresh(); go(f, K(1), 2.45); go(f, {}, 1); const double b = bank_rad(f) * D, h = f.at.z; go(f, {}, 10); printf("upside down 10 s without a key: bank %.0f to %.0f, height %+.0f, climb %.0f\n", b, bank_rad(f) * D, f.at.z - h, climb_rad(f) * D); }
  { Flight f = fresh(); f.motor = 0; double when = -1, t = 0; while (t < 25) { fly(f, K(0, 1), DT, none); t += DT; if (stalled(f) && when < 0) when = t; } const double h = f.at.z, s = f.speed_m_s; go(f, {}, .5); const bool still = stalled(f); go(f, {}, 9.5); printf("motor off, S held 25 s: stalls after %.1f s, height %+.0f, speed %.0f; let go: stalled after 0.5 s %d, 10 s later height %+.0f, speed %.0f, climb %.0f\n", when, h - 3000, s, still, f.at.z - h, f.speed_m_s, climb_rad(f) * D); }
  { Flight f = fresh(); go(f, K(0, 1), 1.6); double t = 0; bool st = false; for (; t < 30; t += DT) { fly(f, {}, DT, none); st |= stalled(f); } printf("S 1.6 s, then 30 s without a key: stalled %d, climb %.0f, speed %.0f, height %+.0f\n", st, climb_rad(f) * D, f.speed_m_s, f.at.z - 3000); }
  { double sb = 0, sc = 0; int n = 0, presses = 0; Flight f = fresh(); std::deque<Flight> seen; int kr = 0, kp = 0, wr = 0, wp = 0; double lb = 0, lp = 0; f.motor = .85;
    for (int i = 0; i < 120 * 60; ++i) { const double t = i * DT; seen.push_back(f); if (seen.size() > 12) seen.pop_front(); const double wb = int(t / 20) % 2 ? -30 : 30, wc = int(t / 30) % 2 ? -8 : 5;
      if (i % 6 == 0) { const Flight& s = seen.front(); const double nb = bank_rad(s) * D, np = climb_rad(s) * D, rb = (nb - lb) / .1, rp = (np - lp) / .1; lb = nb; lp = np; const double eb = wb - nb - .3 * rb, ec = wc - np - .3 * rp; kr = std::abs(eb) > 4 ? (eb > 0 ? 1 : -1) : 0; kp = std::abs(ec) > 2 ? (ec > 0 ? 1 : -1) : 0; presses += (kr != wr && kr) + (kp != wp && kp); wr = kr; wp = kp; }
      fly(f, K(kr, kp), DT, none); if (std::fmod(t, 20) > 5 && std::fmod(t, 30) > 5) { sb += std::pow(wb - bank_rad(f) * D, 2); sc += std::pow(wc - climb_rad(f) * D, 2); ++n; } }
    printf("pilot by keys: off by bank %.1f, climb %.1f deg (rms), %d presses a minute\n", std::sqrt(sb / n), std::sqrt(sc / n), presses / 2); }
  { std::mt19937 rng(1); double most = 0, least = 0, slow = 99, fast = 0, am = 0, al = 0; int bad = 0; for (int n = 0; n < 300; ++n) { Flight f = fresh(); HeldKeys k; int left = 0; for (int i = 0; i < 3600; ++i) { if (left-- <= 0) { k = K(int(rng() % 3) - 1, int(rng() % 3) - 1, rng() % 4 ? 0 : int(rng() % 3) - 1, int(rng() % 3) - 1); left = 6 + rng() % 174; } fly(f, k, DT, none); most = std::max(most, load_g(f)); least = std::min(least, load_g(f)); slow = std::min(slow, f.speed_m_s); fast = std::max(fast, f.speed_m_s); am = std::max(am, f.alpha_rad); al = std::min(al, f.alpha_rad); bad += !std::isfinite(f.at.z); } }
    printf("300 random pilots, 60 s: load %.1f to %.1f g, speed %.0f to %.0f, angle of attack %.2f to %.2f, not finite %d\n", least, most, slow, fast, al, am, bad); } }
int main(int, char** a) { for (int w = 1; w <= 3; ++w) { trial_way = w; printf("\n=== way %d\n", w); if (!strcmp(a[1], "taps")) taps(); else all(); } }
