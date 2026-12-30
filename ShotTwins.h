#pragma once
#include <algorithm>
#include <array>
#include <cmath>
#include <vector>

// Finds shots that are in a shot pack twice, also when one of them is mirrored. Only how the
// shot starts counts: boost, flip, tags, name and whether it is a save can all be different.
namespace ShotTwins {
using Three = std::array<float, 3>;

constexpr float Place = 10.0f;     // Game units, so 10 cm.
constexpr float Speed = 20.0f;     // Less than 1 km/h.
constexpr float Direction = 0.02f; // About one degree.

struct Setup {
    Three ball{}, ballSpeed{}, car{}, carSpeed{};
    Three front{}, up{}; // Where the car points.
};

enum Match { Different, Similar, Same };

struct Twin {
    int other = -1; // The first one that is like it, or for that one the next.
    Match match = Different;
    bool extra = false; // The same one comes earlier in the list.
};

template<class State>
Setup Of(const State& state) {
    const auto three = [](const auto& v) { return Three{ v.X, v.Y, v.Z }; };
    const auto& car = state.car.actorState;
    constexpr double Radians = 3.14159265358979 / 32768;
    const double p = car.rotation.Pitch * Radians, y = car.rotation.Yaw * Radians, r = car.rotation.Roll * Radians;
    const double cp = std::cos(p), sp = std::sin(p), cy = std::cos(y), sy = std::sin(y), cr = std::cos(r), sr = std::sin(r);
    Setup s;
    s.ball = three(state.ball.location);
    s.ballSpeed = three(state.ball.velocity);
    s.car = three(car.location);
    s.carSpeed = three(car.velocity);
    s.front = { static_cast<float>(cp * cy), static_cast<float>(cp * sy), static_cast<float>(sp) };
    s.up = { static_cast<float>(-cr * sp * cy - sr * sy), static_cast<float>(cy * sr - cr * sp * sy), static_cast<float>(cr * cp) };
    return s;
}

inline Setup Mirrored(Setup s) {
    for (Three* v : { &s.ball, &s.ballSpeed, &s.car, &s.carSpeed, &s.front, &s.up }) (*v)[0] *= -1;
    return s;
}

inline bool Near(const Three& a, const Three& b, float limit) {
    const float x = a[0] - b[0], y = a[1] - b[1], z = a[2] - b[2];
    return x * x + y * y + z * z <= limit * limit;
}

// Similar: the ball and the car are in the same places, and at least one other thing is the same too.
inline Match CompareOneWay(const Setup& a, const Setup& b) {
    if (!Near(a.ball, b.ball, Place) || !Near(a.car, b.car, Place)) return Different;
    const int same = Near(a.ballSpeed, b.ballSpeed, Speed) + Near(a.carSpeed, b.carSpeed, Speed) +
        (Near(a.front, b.front, Direction) && Near(a.up, b.up, Direction));
    return same == 3 ? Same : same > 0 ? Similar : Different;
}

inline Match Compare(const Setup& a, const Setup& b) {
    return std::max(CompareOneWay(a, b), CompareOneWay(a, Mirrored(b)));
}

// skip: varied copies, which are meant to be the same.
inline std::vector<Twin> Find(const std::vector<Setup>& shots, const std::vector<bool>& skip = {}) {
    std::vector<Twin> twins(shots.size());
    std::vector<std::size_t> order; // By distance from the middle line, which a mirrored shot has too.
    for (std::size_t i = 0; i < shots.size(); ++i)
        if (i >= skip.size() || !skip[i]) order.push_back(i);
    const auto side = [&](std::size_t i) { return std::fabs(shots[i].ball[0]); };
    std::sort(order.begin(), order.end(), [&](std::size_t a, std::size_t b) { return side(a) < side(b); });
    const auto better = [&](std::size_t me, std::size_t other, Match match) {
        Twin& t = twins[me];
        t.extra = t.extra || (match == Same && other < me);
        if (match > t.match || (match == t.match && static_cast<int>(other) < t.other)) {
            t.match = match;
            t.other = static_cast<int>(other);
        }
    };
    for (std::size_t a = 0; a < order.size(); ++a) {
        for (std::size_t b = a + 1; b < order.size() && side(order[b]) - side(order[a]) <= Place; ++b) {
            const Match match = Compare(shots[order[a]], shots[order[b]]);
            if (match == Different) continue;
            better(order[a], order[b], match);
            better(order[b], order[a], match);
        }
    }
    return twins;
}

// The first shot that is the same as this one, or -1.
template<class State>
int FindSame(const std::vector<State>& shots, const State& shot) {
    const Setup mine = Of(shot);
    for (std::size_t i = 0; i < shots.size(); ++i)
        if (Compare(Of(shots[i]), mine) == Same) return static_cast<int>(i);
    return -1;
}
}
