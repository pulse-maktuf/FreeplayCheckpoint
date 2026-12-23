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
constexpr float Radius = 92.0f;
constexpr float CarDistance = 125.0f; // Closer than this, the ball would be inside the car.

template<class V>
bool Inside(const V& p) {
    const float x = std::fabs(p.X), y = std::fabs(p.Y);
    return x <= 4096 - Radius && y <= 5120 - Radius && x + y <= 8064 - Radius * 1.42f && p.Z >= Radius && p.Z <= 2044 - Radius;
}

template<class V>
float Distance(const V& a, const V& b) {
    return std::sqrt((a.X - b.X) * (a.X - b.X) + (a.Y - b.Y) * (a.Y - b.Y) + (a.Z - b.Z) * (a.Z - b.Z));
}

// A ball that is already in an odd place, like a goal or a custom map, can always move.
template<class V>
bool Allowed(const V& from, const V& to, const V& car) {
    if (Inside(from) && !Inside(to)) return false;
    return Distance(to, car) >= CarDistance || Distance(to, car) >= Distance(from, car);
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
