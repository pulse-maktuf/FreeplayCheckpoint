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
constexpr int Every = 4;              // Steps between two points.
constexpr int DotEvery = 3;           // Points between two dots: a tenth of a second.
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

// The game's picture is finished when a plugin draws on it, so the parts of a line that are
// behind the ball or the car are found here, to draw them fainter.
struct Box {
    Point center, half; // From the middle of the car: forward, side and up.
};
struct Solid {
    Point ball, car, forward, side, up;
    std::array<Box, 2> boxes; // The body and the cabin.
};
inline bool Hides(const Solid& solid, const Point& eye, const Point& at) {
    Point d{at.x - eye.x, at.y - eye.y, at.z - eye.z};
    const float distance = Length(d);
    if (distance < 1) return false;
    d = {d.x / distance, d.y / distance, d.z / distance};
    const Point b{eye.x - solid.ball.x, eye.y - solid.ball.y, eye.z - solid.ball.z};
    const float along = Dot(b, d), inside = along * along - Dot(b, b) + BallRadius * BallRadius;
    if (inside > 0 && -along - std::sqrt(inside) < distance - 1 && -along + std::sqrt(inside) > 0) return true;
    const Point e{eye.x - solid.car.x, eye.y - solid.car.y, eye.z - solid.car.z};
    const float from[3] = {Dot(e, solid.forward), Dot(e, solid.side), Dot(e, solid.up)};
    const float to[3] = {Dot(d, solid.forward), Dot(d, solid.side), Dot(d, solid.up)};
    for (const Box& box : solid.boxes) {
        const float center[3] = {box.center.x, box.center.y, box.center.z}, half[3] = {box.half.x, box.half.y, box.half.z};
        float in = 0, out = distance;
        for (int i = 0; i < 3; ++i) {
            const float start = from[i] - center[i];
            if (std::fabs(to[i]) < 0.00001f) {
                if (std::fabs(start) > half[i]) out = -1;
                continue;
            }
            const float one = (-half[i] - start) / to[i], two = (half[i] - start) / to[i];
            in = std::max(in, std::min(one, two));
            out = std::min(out, std::max(one, two));
        }
        if (in < out) return true;
    }
    return false;
}

enum class Sight { Clear, Behind, None }; // None can't be drawn at all, like what is behind the camera.
// A point of the line. "joined": there is a piece from the one before it, which is behind something or not.
struct Seen {
    Point at;
    float done = 0; // 0 at the start of the path, 1 at the end.
    bool joined = false, behind = false, dot = false;
    bool dash = false; // Every other piece, for the part that is behind something.
};
struct Line {
    std::array<Seen, 96> points;
    int count = 0;
    bool whole = false; // It can be drawn to the end, so it gets its arrowhead.
};
// Starts at "first" and has a point exactly where the line goes behind something.
template<class Look>
Line Visible(const Path& path, std::size_t first, const Point& shift, const Look& look) {
    Line line;
    const auto add = [&](const Seen& seen) {
        if (line.count < static_cast<int>(line.points.size())) line.points[line.count++] = seen;
    };
    if (path.size() < first + 2) return line;
    const float all = static_cast<float>(path.size() - 1 - first);
    Point before;
    Sight was = Sight::None;
    for (std::size_t i = first; i < path.size(); ++i) {
        const Point p{path[i].x + shift.x, path[i].y + shift.y, path[i].z + shift.z};
        const Sight now = look(p);
        const float done = (i - first) / all;
        const bool dash = i % 2 == 0;
        if (i > first && now != was) {
            float a = 0, b = 1;
            const auto between = [&](float t) {
                return Point{before.x + (p.x - before.x) * t, before.y + (p.y - before.y) * t, before.z + (p.z - before.z) * t};
            };
            for (int step = 0; step < 6; ++step) {
                const float middle = (a + b) * 0.5f;
                (look(between(middle)) == was ? a : b) = middle;
            }
            const float t = was == Sight::None ? b : a;
            add({between(t), done - (1 - t) / all, was != Sight::None, was == Sight::Behind, false, dash});
        }
        if (now != Sight::None) add({p, done, i > first, now == Sight::Behind, i > first && i % DotEvery == 0 && i + 1 < path.size(), dash});
        was = now;
        before = p;
    }
    line.whole = was != Sight::None;
    return line;
}
} // namespace FuturePath
