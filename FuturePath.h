#pragma once
// Where the car, its nose and the ball go from a frozen shot if nobody touches anything.
// Worked out once per shot, so drawing it costs next to nothing.
#include <algorithm>
#include <array>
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

// The arrowhead is a small cone, so it shows whether it points at you or away from you.
struct Side {
    Point a, b, c;
    float light = 1;
};
struct Head {
    std::array<Side, 18> sides; // Only the ones you can see, so they never cover each other.
    int count = 0;
};
inline Head Cone(const Point& at, const Point& direction, float length, const Point& eye) {
    constexpr int Corners = 10;
    Head head;
    const float size = Length(direction);
    if (size < 0.0001f) return head;
    const Point d{direction.x / size, direction.y / size, direction.z / size};
    Point u = Cross(d, std::fabs(d.z) < 0.9f ? Point{0, 0, 1} : Point{1, 0, 0});
    const float wide = Length(u);
    u = {u.x / wide, u.y / wide, u.z / wide};
    const Point v = Cross(d, u);
    std::array<Point, Corners> ring;
    for (int i = 0; i < Corners; ++i) {
        const float turn = 6.2831853f * i / Corners;
        const float c = std::cos(turn) * length * 0.42f, s = std::sin(turn) * length * 0.42f;
        ring[i] = {at.x + u.x * c + v.x * s, at.y + u.y * c + v.y * s, at.z + u.z * c + v.z * s};
    }
    const Point tip{at.x + d.x * length, at.y + d.y * length, at.z + d.z * length};
    const auto facing = [&](const Point& normal, const Point& on) {
        return Dot(normal, {eye.x - on.x, eye.y - on.y, eye.z - on.z}) > 0;
    };
    if (facing({-d.x, -d.y, -d.z}, at))
        for (int i = 1; i + 1 < Corners; ++i) head.sides[head.count++] = {ring[0], ring[i], ring[i + 1], 0.6f};
    for (int i = 0; i < Corners; ++i) {
        const Point &p = ring[i], &q = ring[(i + 1) % Corners];
        const Point n = Cross({q.x - p.x, q.y - p.y, q.z - p.z}, {tip.x - p.x, tip.y - p.y, tip.z - p.z});
        if (facing(n, p)) head.sides[head.count++] = {p, q, tip, 0.72f + 0.28f * n.z / std::max(Length(n), 0.0001f)};
    }
    return head;
}
} // namespace FuturePath
