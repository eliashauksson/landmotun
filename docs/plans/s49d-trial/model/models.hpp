// S49d trial, throwaway: three models of flight behind the same keys. True metres, radians.
// Axes: x east, y north, z up. The plane: right, nose, up. Rates p roll right, q nose up, r nose right.
#pragma once
#include <algorithm>
#include <cmath>
struct V { double x = 0, y = 0, z = 0; };
inline V operator+(V a, V b) { return {a.x + b.x, a.y + b.y, a.z + b.z}; }
inline V operator-(V a, V b) { return {a.x - b.x, a.y - b.y, a.z - b.z}; }
inline V operator*(double s, V a) { return {s * a.x, s * a.y, s * a.z}; }
inline double dot(V a, V b) { return a.x * b.x + a.y * b.y + a.z * b.z; }
inline V cross(V a, V b) { return {a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x}; }
inline double len(V a) { return std::sqrt(dot(a, a)); }
inline V unit(V a) { return (1.0 / len(a)) * a; }
constexpr double deg = M_PI / 180.0;
// Cessna 172: FlightGear/UIUC linear.html (c172_aero.c, c172_init.c); mass as S49c.
constexpr double G = 9.81, M = 1100, S = 16.2, RHO = 1.225, SPAN = 10.9, CHORD = 1.49, POWER = 107000;
constexpr double IXX = 1285, IYY = 1825, IZZ = 2667;
constexpr double CD0 = 0.031, CDK = 0.054;
constexpr double STALL = 0.28;
// Lift against angle of attack: JSBSim c172x CLwbh without hysteresis; past 0.36 a flat plate and
// below -0.09 the mirror image about zero lift (no source).
inline double lift_curve(double a) {
    static const double A[] = {-0.09, 0, 0.09, 0.10, 0.12, 0.14, 0.16, 0.17, 0.19, 0.21, 0.24, 0.26, 0.28, 0.30, 0.32, 0.34, 0.36};
    static const double C[] = {-0.22, 0.25, 0.73, 0.83, 0.92, 1.02, 1.08, 1.13, 1.19, 1.25, 1.35, 1.44, 1.47, 1.43, 1.38, 1.30, 1.15};
    constexpr double zero = -0.048;
    if (a < -0.09) return a > -M_PI / 2 ? -std::min(lift_curve(2 * zero - a), 1.1) : 2 * std::sin(a) * std::cos(a);
    if (a > 0.36) { double f = std::clamp((a - 0.36) / 0.2, 0.0, 1.0); return (1 - f) * 1.15 + f * 2 * std::sin(a) * std::cos(a); }
    int k = 1; while (A[k] < a) ++k;
    return C[k - 1] + (C[k] - C[k - 1]) * (a - A[k - 1]) / (A[k] - A[k - 1]);
}
inline double alpha_for(double cl) {  // below the stall
    double lo = -0.25, hi = STALL; for (int k = 0; k < 30; ++k) { double m = (lo + hi) / 2; (lift_curve(m) < cl ? lo : hi) = m; } return lo;
}
inline double drag_curve(double a, double cl) {
    const double past = std::max(0.0, std::abs(a) - STALL);
    return CD0 + CDK * cl * cl + (past > 0 ? 1.8 * (std::pow(std::sin(a), 2) - std::pow(std::sin(STALL), 2)) : 0);
}
struct Keys { int roll = 0, pitch = 0, yaw = 0, motor = 0; };  // right, nose up, nose right, more
struct Plane {
    V at, v{0, 61, 0};
    V right{1, 0, 0}, nose{0, 1, 0}, up{0, 0, 1};
    double p = 0, q = 0, r = 0, motor = 0.75;
    double el = 0, ai = 0, ru = 0, trim = 0;  // model 3: controls, -1 to 1, and the trimmed elevator in radians
    double load = 1, alpha = 0, beta = 0;
    double speed() const { return len(v); }
    double climb() const { return std::asin(std::clamp(v.z / speed(), -1.0, 1.0)); }
    double bank() const { return std::atan2(-right.z, up.z); }
    double nose_pitch() const { return std::asin(std::clamp(nose.z, -1.0, 1.0)); }
    double heading() const { return std::atan2(v.x, v.y); }
};
inline void turn(Plane& f, double dt) {
    const V w = dt * (f.q * f.right + f.p * f.nose - f.r * f.up);
    auto rot = [&](V a) { return a + cross(w, a) + 0.5 * cross(w, cross(w, a)); };
    f.nose = unit(rot(f.nose)); f.right = rot(f.right); f.right = unit(f.right - dot(f.right, f.nose) * f.nose);
    f.up = cross(f.right, f.nose);
}
struct Air { double qS, alpha, beta, cl; V force; };  // force without weight
inline Air air(const Plane& f, double cl_extra = 0, double cy_extra = 0) {
    const double v = std::max(f.speed(), 1.0); const V way = (1 / v) * f.v;
    Air a; a.qS = 0.5 * RHO * v * v * S;
    a.alpha = std::atan2(-dot(way, f.up), dot(way, f.nose)); a.beta = std::asin(std::clamp(dot(way, f.right), -1.0, 1.0));
    a.cl = lift_curve(a.alpha) + cl_extra;
    V lift = cross(f.right, way); lift = len(lift) > 1e-6 ? unit(lift) : f.up;
    const double thrust = f.motor * std::min(POWER / v, 3200.0);  // static thrust held
    a.force = a.qS * (a.cl * lift + (-0.31 * a.beta + cy_extra) * f.right - (drag_curve(a.alpha, a.cl) + 0.17 * std::abs(a.beta)) * way) + thrust * f.nose;
    return a;
}
inline void motor(Plane& f, Keys k, double dt) { f.motor = std::clamp(f.motor + 0.25 * dt * k.motor, 0.0, 1.0); }

// ---- 1: a point; it flies where its nose points -------------------------------------------
struct One { static constexpr const char* name = "1 point"; double rate = 45 * deg;
  void step(Plane& f, Keys k, double dt) {
    motor(f, k, dt); const double v = f.speed();
    const double most = std::min(40 * deg, 3.5 * G / v);
    f.p += dt * (k.roll * 90 * deg - f.p) / 0.15; f.q += dt * (k.pitch * most - f.q) / 0.15; f.r += dt * (k.yaw * 15 * deg - f.r) / 0.15;
    turn(f, dt);
    // a banked plane turns about the vertical, as today; too slow, the nose drops
    const double b = std::clamp(f.bank(), -80 * deg, 80 * deg);
    const double cosb = f.up.z > 0 ? std::tan(b) : 0;
    double yaw = -dt * G * std::clamp(cosb, -2.0, 2.0) / v;
    auto z = [&](V a) { return V{a.x * std::cos(yaw) - a.y * std::sin(yaw), a.x * std::sin(yaw) + a.y * std::cos(yaw), a.z}; };
    f.nose = z(f.nose); f.right = z(f.right); f.up = z(f.up);
    if (v < 30) { V down{0, 0, -1}; V n = unit(f.nose + dt * (30 - v) * 0.1 * down); f.nose = n; f.right = unit(f.right - dot(f.right, n) * n); f.up = cross(f.right, n); }
    const double load = std::hypot(1 / std::max(std::cos(b), 0.3), f.q * v / G); f.load = load;
    const double qS = 0.5 * RHO * v * v * S, cl = load * M * G / qS;
    const double a = f.motor * POWER / (M * v) - qS * (CD0 + CDK * cl * cl) / M - G * f.nose.z;
    f.v = std::max(v + dt * a, 5.0) * f.nose; f.at = f.at + dt * f.v;
  } };

// ---- 2: the wing's forces; the keys ask for a load, a roll rate and a slip --------------------
struct Two { static constexpr const char* name = "2 wing"; bool can_stall = false;
  static constexpr double pull = 3.5, push = -1.0;
  void step(Plane& f, Keys k, double dt) {
    motor(f, k, dt);
    Air a = air(f); const double v = std::max(f.speed(), 1.0); const V way = unit(f.v);
    // load that keeps the climb as it is: cos(climb) / cos(bank), held where no wing could
    const V lift = unit(cross(f.right, way)); const double flat = std::sqrt(std::max(0.0, 1 - way.z * way.z));
    double hold = flat > 1e-3 ? flat * flat / (std::abs(lift.z) > 0.05 ? lift.z : std::copysign(0.05, lift.z)) : 0; 
    hold = std::clamp(hold, -1.0, 2.0);
    const double want_load = k.pitch > 0 ? pull : k.pitch < 0 ? push : hold;
    double want_alpha = alpha_for(std::clamp(want_load * M * G / a.qS, -0.9, 1.40));
    if (can_stall && k.pitch > 0 && want_load * M * G / a.qS > 1.47) want_alpha = 0.40;
    // how fast the path turns in the plane's axes, which the nose has to follow
    const V acc = (1 / M) * a.force + V{0, 0, -G}; const V path = (1 / v) * cross(way, acc);  // rotation of the path
    const double qp = dot(path, f.right), rp = -dot(path, f.up);
    const double air_share = std::clamp(v / 61, 0.15, 1.3);
    const double want_p = k.roll * 75 * deg * air_share;
    const double want_q = std::clamp(qp + (want_alpha - a.alpha) / 0.25, -1.5, 1.5);
    const double want_r = std::clamp(rp + (a.beta + k.yaw * 12 * deg) / 0.35, -1.0, 1.0);
    f.p += dt * (want_p - f.p) / 0.15; f.q += dt * (want_q - f.q) / 0.12; f.r += dt * (want_r - f.r) / 0.12;
    turn(f, dt); a = air(f);
    const V old = f.v; f.v = f.v + dt * ((1 / M) * a.force + V{0, 0, -G}); f.at = f.at + 0.5 * dt * (old + f.v);
    f.load = a.qS * a.cl / (M * G); f.alpha = a.alpha; f.beta = a.beta;
  } };

// ---- 3: six degrees of freedom with the Cessna's derivatives; the keys move the surfaces ------
struct Three { static constexpr const char* name = "3 full"; bool coordinate = true; double pull_deg = 23;
  static double moment0(double alpha) { return -0.015 - 0.89 * alpha; }
  void start(Plane& f) { f.trim = -moment0(alpha_for(M * G / (0.5 * RHO * 61 * 61 * S))) / 1.28; }
  void step(Plane& f, Keys k, double dt) {
    motor(f, k, dt);
    auto go = [&](double& c, int key) { const double rate = key ? 2.0 : 4.0; c += std::clamp(key - c, -rate * dt, rate * dt); };
    go(f.el, k.pitch); go(f.ai, k.roll); go(f.ru, k.yaw);
    const double v = std::max(f.speed(), 5.0); const double b2 = SPAN / (2 * v), c2 = CHORD / (2 * v);
    Air a = air(f); const double de = f.trim + f.el * (f.el > 0 ? pull_deg : std::min(pull_deg, 18.0)) * deg, da = f.ai * 17 * deg;
    double dr = f.ru * 16 * deg; if (coordinate && !k.yaw) dr = std::clamp(0.053 * da / 0.0657 * 0.0 + a.beta * 1.0, -16 * deg, 16 * deg);
    a = air(f, 3.9 * f.q * c2 - 0.43 * de * 0.0, 0.21 * f.r * b2 - 0.037 * f.p * b2 - 0.187 * dr);
    const double stalled = std::clamp((std::abs(a.alpha) - STALL) / 0.08, 0.0, 1.0);
    const double cl = -0.089 * a.beta - 0.47 * (1 - 1.4 * stalled) * f.p * b2 + 0.096 * (1 + 2 * stalled) * f.r * b2 + 0.178 * (1 - 0.7 * stalled) * da - 0.0147 * dr;
    const double cm = moment0(a.alpha) - (12.4 + 5.2) * f.q * c2 + 1.28 * de;
    const double cn = 0.065 * a.beta - 0.03 * f.p * b2 - 0.099 * f.r * b2 - 0.0053 * da + 0.0657 * dr;
    f.p += dt * (a.qS * SPAN * cl + (IYY - IZZ) * f.q * f.r) / IXX;
    f.q += dt * (a.qS * CHORD * cm + (IZZ - IXX) * f.p * f.r) / IYY;
    f.r += dt * (a.qS * SPAN * cn + (IXX - IYY) * f.p * f.q) / IZZ;
    turn(f, dt);
    const V old = f.v; f.v = f.v + dt * ((1 / M) * a.force + V{0, 0, -G}); f.at = f.at + 0.5 * dt * (old + f.v);
    f.load = a.qS * a.cl / (M * G); f.alpha = a.alpha; f.beta = a.beta;
  } };
// ---- 2b: as 2, but the angle of attack and the slip are states that follow what is wanted, and the
// attitude is the direction of flight turned by them: nothing can swing over or tumble.
struct TwoB { static constexpr const char* name = "2b wing, by angles"; bool can_stall = false; double pull = 3.5, push = -1.5, roll = 75 * deg;
  V right{1, 0, 0}, up{0, 0, 1}; double a = 0, b = 0, fastest = 0;
  static V spin(V x, V axis, double t) { return std::cos(t) * x + std::sin(t) * cross(axis, x) + ((1 - std::cos(t)) * dot(axis, x)) * axis; }
  void step(Plane& f, Keys k, double dt) {
    motor(f, k, dt); const double v = std::max(f.speed(), 1.0); V way = unit(f.v); const double qS = 0.5 * RHO * v * v * S, w = M * G;
    const double flat2 = std::max(0.0, 1 - way.z * way.z), climb = std::asin(std::clamp(way.z, -1.0, 1.0));
    double hold = std::abs(up.z) > 0.03 ? flat2 / up.z : std::copysign(9.0, up.z); hold = std::clamp(hold, -1.0, 2.0);
    const double want = k.pitch > 0 ? pull : k.pitch < 0 ? push : hold;
    double wa = alpha_for(std::clamp(want * w / qS, -0.9, 1.40)); if (can_stall && k.pitch > 0 && want * w / qS > 1.47) wa = 0.40;
    a += dt * (wa - a) / 0.25; b += dt * (-k.yaw * 12 * deg - b) / 0.35;
    const double cl = lift_curve(a);
    const V drag = (-qS * (drag_curve(a, cl) + 0.17 * std::abs(b))) * way, nose0 = f.nose;
    const V force = (qS * cl) * up + (qS * -0.31 * b) * right + drag + (f.motor * std::min(POWER / v, 3200.0)) * nose0;
    const V acc = (1 / M) * force + V{0, 0, -G};
    const V old = f.v; f.v = f.v + dt * acc; f.at = f.at + 0.5 * dt * (old + f.v);
    const V now = unit(f.v); V axis = cross(way, now); const double sn = len(axis), t = std::atan2(sn, dot(way, now));
    fastest = std::max(fastest, t / dt);
    if (sn > 1e-12) { axis = (1 / sn) * axis; right = spin(right, axis, t); }
    // without a key the bank stays: the part of a climbing turn that would roll the plane is taken out
    const double turnz = flat2 > 0.03 ? cross(old, acc).z / (v * v * flat2) : 0;
    f.p += dt * (k.roll * roll * std::clamp(v / 61, 0.25, 1.3) - f.p) / 0.15;
    right = spin(right, now, dt * (f.p - (k.roll ? 0 : turnz * std::sin(climb))));
    right = unit(right - dot(right, now) * now); up = cross(right, now);
    f.nose = std::cos(a) * now + std::sin(a) * up; f.up = std::cos(a) * up - std::sin(a) * now; f.right = right;
    const V n0 = f.nose; f.nose = std::cos(b) * n0 - std::sin(b) * right; f.right = std::cos(b) * right + std::sin(b) * n0;
    f.q = std::acos(std::clamp(dot(nose0, f.nose), -1.0, 1.0)) / dt; f.r = 0;
    f.load = qS * cl / w; f.alpha = a; f.beta = b;
  } };
inline void start(TwoB& m, Plane&) { double s = 61; m.a = alpha_for(M * G / (0.5 * RHO * s * s * S)); }
inline void start(One&, Plane&) {} inline void start(Two&, Plane&) {} inline void start(Three& m, Plane& f) { m.start(f); }
