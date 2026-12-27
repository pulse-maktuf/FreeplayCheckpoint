#pragma once
#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdlib>
#include <string>

// How much each try changes. Shared by the settings menu and the quick menu.
namespace Variation {
enum Amount { Off, Small, Medium, Large, Custom };

// Zero in the last one turns everything off, and it limits the sum of all the changes.
constexpr std::array<const char*, 7> NAMES = {"cpt_variance_ball_dir", "cpt_variance_ball_spd", "cpt_variance_car_dir",
    "cpt_variance_car_spd", "cpt_variance_ball_rot", "cpt_variance_car_rot", "cpt_variance_tot"};
using Settings = std::array<std::string, 7>;

// Small, Medium and Large. They have no spin.
constexpr int LEVELS[3][4] = {{2, 4, 1, 3}, {4, 8, 2, 6}, {8, 15, 4, 10}};

inline Settings Of(Amount amount) {
    const int* level = LEVELS[amount - Small];
    return {std::to_string(level[0]), std::to_string(level[1]), std::to_string(level[2]), std::to_string(level[3]), "0", "0", "50"};
}

inline bool Spins(const Settings& now) {
    return (now[4] + now[5]).find_first_of("123456789") != std::string::npos;
}

inline Amount Find(const Settings& now) {
    auto number = [&now](size_t i) { return static_cast<int>(std::strtof(now[i].c_str(), nullptr)); };
    if (number(6) == 0) return Off;
    if (number(6) != 50 || Spins(now)) return Custom;
    for (int i = 0; i < 3; i++) {
        bool same = true;
        for (size_t j = 0; j < 4; j++) same &= number(j) == LEVELS[i][j];
        if (same) return static_cast<Amount>(Small + i);
    }
    return Custom;
}

// A different start each time, for single shots, like in Maktuf's training packs: the car
// is turned, stands to the other side of that turn and often a bit back. The ball never
// changes. Small is like "4 pillars of control", Medium and Large are like the medium and
// rookie air roll packs.
struct StartChange { float leastTurn, mostTurn, leastSide, mostSide, mostBack; }; // Degrees and game units.
constexpr StartChange START[3] = {{5, 13, 0, 40, 20}, {12, 28, 30, 140, 45}, {25, 45, 60, 300, 120}};

// Where a car can stand without touching a wall or a goal.
inline bool OpenField(float x, float y) {
    return std::fabs(x) < 3700 && std::fabs(y) < 4700 && std::fabs(x) + std::fabs(y) < 7200;
}

// Whether two shots start the same: car and ball in the same place, moving the same way.
template<class State>
bool SameStart(const State& a, const State& b) {
    const auto same = [](const auto& p, const auto& q) { return p.X == q.X && p.Y == q.Y && p.Z == q.Z; };
    const auto &c = a.car.actorState, &d = b.car.actorState;
    return same(a.ball.location, b.ball.location) && same(a.ball.velocity, b.ball.velocity) &&
        same(c.location, d.location) && same(c.velocity, d.velocity) &&
        c.rotation.Pitch == d.rotation.Pitch && c.rotation.Yaw == d.rotation.Yaw && c.rotation.Roll == d.rotation.Roll;
}

// Whether the ball lies on the car or is right at its nose, and goes along with it.
template<class Car, class Ball>
bool Carries(const Car& car, const Ball& ball) {
    const auto size = [](float x, float y, float z) { return std::sqrt(x * x + y * y + z * z); };
    return size(ball.location.X - car.location.X, ball.location.Y - car.location.Y, ball.location.Z - car.location.Z) < 200 &&
        size(ball.velocity.X - car.velocity.X, ball.velocity.Y - car.velocity.Y, ball.velocity.Z - car.velocity.Z) < 300;
}

// The random numbers go from -1 to 1. A car that carries the ball only turns a little, or it would drop it.
template<class Car>
void VaryStart(Car& car, int amount, float turn, float side, float back, bool carries = false) {
    if (amount < Small || amount > Large) return;
    const StartChange& change = START[amount - Small];
    constexpr float Radians = 6.2831853f / 65536;
    const auto& r = car.rotation;
    const float cp = std::cos(r.Pitch * Radians), sp = std::sin(r.Pitch * Radians), cy = std::cos(r.Yaw * Radians), sy = std::sin(r.Yaw * Radians),
        cr = std::cos(r.Roll * Radians), sr = std::sin(r.Roll * Radians);
    using Axis = std::array<float, 3>;
    const Axis front{cp * cy, cp * sy, sp}, across{sr * sp * cy - cr * sy, sr * sp * sy + cr * cy, -sr * cp},
        up{-cr * sp * cy - sr * sy, -cr * sp * sy + sr * cy, cr * cp};
    auto& v = car.velocity;
    const float speed = std::sqrt(v.X * v.X + v.Y * v.Y + v.Z * v.Z);
    // A car that is already driving can't turn back as easily, and it has to be on time for the ball.
    const float share = carries ? 0.2f : speed < 300 ? 1.0f : 0.35f;

    const float sign = turn < 0 ? -1.0f : 1.0f;
    const float sideways = -sign * share * (change.leastSide + (change.mostSide - change.leastSide) * std::fabs(side));
    const float behind = speed < 300 ? change.mostBack * std::fabs(back) : 0;
    const auto place = [&](float s, float b) {
        auto p = car.location;
        p.X += across[0] * s - front[0] * b;
        p.Y += across[1] * s - front[1] * b;
        p.Z += across[2] * s - front[2] * b;
        return p;
    };
    // On the ground or in the air, or flat on a side wall. Not in a curve.
    const bool wall = std::fabs(up[0]) > 0.98f && std::fabs(car.location.X) > 3900;
    const auto fits = [&](const auto& p) {
        return wall ? std::fabs(p.Y) < 2800 && p.Z > 400 && p.Z < 1600 : OpenField(p.X, p.Y) && (up[2] > 0.95f || (p.Z > 300 && p.Z < 1700));
    };
    for (const auto& p : {place(sideways, behind), place(sideways, 0), place(0, 0)}) {
        if (!carries && fits(p)) {
            car.location = p;
            break;
        }
    }

    // Turned around its own up, so the wheels stay on the ground or on the wall.
    const float angle = sign * share * (change.leastTurn + (change.mostTurn - change.leastTurn) * std::fabs(turn)) / 360 * 6.2831853f;
    const float c = std::cos(angle), s = std::sin(angle);
    const auto turned = [&](const Axis& a) { // Its parts along front, across and up.
        const float f = a[0] * front[0] + a[1] * front[1] + a[2] * front[2], l = a[0] * across[0] + a[1] * across[1] + a[2] * across[2],
            u = a[0] * up[0] + a[1] * up[1] + a[2] * up[2];
        Axis out;
        for (std::size_t i = 0; i < 3; i++) out[i] = front[i] * (f * c - l * s) + across[i] * (f * s + l * c) + up[i] * u;
        return out;
    };
    const Axis moves = turned({v.X, v.Y, v.Z}), f = turned(front), l = turned(across);
    v.X = moves[0];
    v.Y = moves[1];
    v.Z = moves[2];
    const float flat = std::sqrt(f[0] * f[0] + f[1] * f[1]);
    const bool vertical = flat < 0.001f; // Straight up, where only one of yaw and roll counts.
    using Number = decltype(car.rotation.Yaw);
    car.rotation.Pitch = static_cast<Number>(std::atan2(f[2], flat) / Radians);
    car.rotation.Yaw = static_cast<Number>((vertical ? std::atan2(-l[0], l[1]) : std::atan2(f[1], f[0])) / Radians);
    car.rotation.Roll = static_cast<Number>(vertical ? 0 : std::atan2(-l[2], up[2]) / Radians);
}
}
