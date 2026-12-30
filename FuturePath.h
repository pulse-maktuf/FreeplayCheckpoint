#pragma once
// Where the car, its nose and the ball go from a frozen shot if nobody touches anything.
// Worked out once per shot, so drawing it costs next to nothing.
#include <algorithm>
#include <cmath>
#include <vector>

namespace FuturePath {
struct Point {
    float x = 0, y = 0, z = 0;
    bool operator==(const Point& o) const { return x == o.x && y == o.y && z == o.z; }
};
using Path = std::vector<Point>;

constexpr float Step = 1.0f / 120.0f;
constexpr int Every = 5;              // Steps between two points.
constexpr float Gravity = 650.0f;
constexpr float BallRadius = 92.75f, BallDrag = 0.03f, BallSpeed = 6000.0f;
constexpr float CarRadius = 17.0f, CarSpeed = 2300.0f;

inline Point Cross(const Point& a, const Point& b) {
    return {a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x};
}
inline float Dot(const Point& a, const Point& b) { return a.x * b.x + a.y * b.y + a.z * b.z; }
inline float Length(const Point& a) { return std::sqrt(Dot(a, a)); }

// The arena, without its rounded edges.
inline bool Outside(const Point& p, float radius) {
    const float x = std::fabs(p.x), y = std::fabs(p.y);
    if (p.z < radius || p.z > 2044.0f - radius || x > 4096.0f - radius || x + y > 8064.0f - radius) return true;
    const bool goal = x < 893.0f - radius && p.z < 643.0f - radius;
    return y > (goal ? 6000.0f : 5120.0f) - radius;
}

// Flies until it hits something, or rolls on if it lies on the ground.
inline Path Flight(Point at, Point speed, float radius, float drag, float most, float seconds) {
    Path path{at};
    const bool rolls = at.z < radius + 5.0f && speed.z < 50.0f;
    if (rolls) speed.z = 0;
    const int steps = static_cast<int>(seconds / Step + 0.5f);
    for (int i = 1; i <= steps; ++i) {
        if (!rolls) speed.z -= Gravity * Step;
        const float fast = Length(speed);
        const float keep = (1.0f - drag * Step) * (fast > most ? most / fast : 1.0f);
        speed = {speed.x * keep, speed.y * keep, speed.z * keep};
        const Point next{at.x + speed.x * Step, at.y + speed.y * Step, at.z + speed.z * Step};
        if (Outside({next.x, next.y, rolls ? radius : next.z}, radius)) {
            path.push_back(at);
            break;
        }
        at = next;
        if (i % Every == 0) path.push_back(at);
    }
    return path;
}

// The tip of the nose as seen from the middle of the car, so only the rotation counts.
// In the air a car slows its spin down by itself: rolling the most and turning the least.
inline Path Nose(Point spin, Point forward, Point up, float ahead, float above, float seconds) {
    const auto tip = [&] {
        return Point{forward.x * ahead + up.x * above, forward.y * ahead + up.y * above, forward.z * ahead + up.z * above};
    };
    Path path{tip()};
    const int steps = static_cast<int>(seconds / Step + 0.5f);
    for (int i = 1; i <= steps; ++i) {
        const Point side = Cross(up, forward);
        const float roll = Dot(spin, forward) * (1.0f - 4.47f * Step);
        const float pitch = Dot(spin, side) * (1.0f - 2.80f * Step);
        const float yaw = Dot(spin, up) * (1.0f - 1.89f * Step);
        spin = {forward.x * roll + side.x * pitch + up.x * yaw, forward.y * roll + side.y * pitch + up.y * yaw,
            forward.z * roll + side.z * pitch + up.z * yaw};
        const float rate = Length(spin);
        if (rate > 0.0001f) {
            const Point axis{spin.x / rate, spin.y / rate, spin.z / rate};
            const float c = std::cos(rate * Step), s = std::sin(rate * Step);
            const auto turn = [&](const Point& v) {
                const Point k = Cross(axis, v);
                const float d = Dot(axis, v) * (1.0f - c);
                return Point{v.x * c + k.x * s + axis.x * d, v.y * c + k.y * s + axis.y * d, v.z * c + k.z * s + axis.z * d};
            };
            forward = turn(forward);
            up = turn(up);
        }
        if (i % Every == 0) path.push_back(tip());
    }
    return path;
}
} // namespace FuturePath
