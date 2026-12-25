#pragma once
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <string>

// Moving the ball of a frozen shot in small steps.
namespace BallNudge {
constexpr float Step = 50.0f;       // Half a meter.
constexpr float KmhToUnits = 100.0f / 3.6f;
constexpr int SpeedStep = 5;        // km/h
constexpr int MaxSpeed = 216;       // The game's limit in km/h.
constexpr float Radius = 90.0f;     // A little less than the ball, so one that touches a wall is inside the field.
constexpr float GroundZ = 93.15f;   // A ball lying on the ground.

template<class V>
bool Inside(const V& p) {
    const float x = std::fabs(p.X), y = std::fabs(p.Y);
    return x <= 4096 - Radius && y <= 5120 - Radius && x + y <= 8064 - Radius * 1.42f && p.Z >= Radius && p.Z <= 2044 - Radius;
}

struct Steps { int right = 0, away = 0, up = 0; };

// Where the ball goes from where it started. Always counted from the start, so
// going back ends up in exactly the same place. Returns false if it can't move.
// Going back is always possible, however close the shot is to the car or a wall.
template<class V>
bool Move(const V& start, V& ball, Steps& steps, float forwardX, float forwardY, const Steps& by) {
    const float ground = std::min(start.Z, GroundZ);
    if (by.up < 0 && ball.Z <= ground + 1.0f) return false;
    const Steps next{ steps.right + by.right, steps.away + by.away, steps.up + by.up };
    V to = start;
    to.X += (next.away * forwardX - next.right * forwardY) * Step;
    to.Y += (next.away * forwardY + next.right * forwardX) * Step;
    to.Z = std::max(start.Z + next.up * Step, ground);
    const auto size = [](const Steps& s) { return std::abs(s.right) + std::abs(s.away) + std::abs(s.up); };
    // A ball that is already in an odd place, like a goal or a custom map, can always move.
    if (size(next) >= size(steps) && Inside(ball) && !Inside(to)) return false;
    ball = to;
    steps = next;
    return true;
}

// Whether the ball is inside the car, so they would push each other away. Uses the size of an Octane.
template<class V>
bool InsideCar(const V& ball, const V& car, float pitch, float yaw, float roll) {
    const float cp = std::cos(pitch), sp = std::sin(pitch), cy = std::cos(yaw), sy = std::sin(yaw), cr = std::cos(roll), sr = std::sin(roll);
    const float x = ball.X - car.X, y = ball.Y - car.Y, z = ball.Z - car.Z;
    const float forward = std::fabs(x * cp * cy + y * cp * sy + z * sp - 13.9f);
    const float side = std::fabs(x * (sr * sp * cy - cr * sy) + y * (sr * sp * sy + cr * cy) - z * sr * cp);
    const float up = std::fabs(-x * (cr * sp * cy + sr * sy) + y * (cy * sr - cr * sp * sy) + z * cr * cp - 20.8f);
    const float a = std::max(forward - 59.0f, 0.0f), b = std::max(side - 42.1f, 0.0f), c = std::max(up - 18.1f, 0.0f);
    return a * a + b * b + c * c < 80.0f * 80.0f; // A little less than the ball, which may touch.
}

template<class V>
int Speed(const V& velocity) {
    return static_cast<int>(std::lround(std::sqrt(velocity.X * velocity.X + velocity.Y * velocity.Y + velocity.Z * velocity.Z) / KmhToUnits));
}

inline std::string Offset(int steps, const char* less, const char* more) {
    if (steps == 0) return "Not moved";
    char text[32];
    std::snprintf(text, sizeof(text), "%.1f m ", std::abs(steps) * Step / 100.0f);
    return std::string(text) + (steps < 0 ? less : more);
}
}
