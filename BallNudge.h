#pragma once
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <string>

// Moving the ball, the car, or both together in small steps, while frozen on a shot.
namespace BallNudge {
constexpr float Step = 50.0f;       // Half a meter.
constexpr float KmhToUnits = 100.0f / 3.6f;
constexpr int SpeedStep = 5;        // km/h
constexpr int MaxSpeed = 216;       // The game's limit in km/h.
constexpr float Radius = 90.0f;     // A little less than the ball, so one that touches a wall is inside the field.
constexpr float GroundZ = 93.15f;   // A ball lying on the ground.
constexpr float CarGroundZ = 17.0f; // A car on its wheels.
constexpr float CarRadius = 16.0f;  // The same for a car that drives on a wall.

enum What { Ball, Car, Both };

template<class V>
bool Inside(const V& p, float radius) {
    const float x = std::fabs(p.X), y = std::fabs(p.Y);
    return x <= 4096 - radius && y <= 5120 - radius && x + y <= 8064 - radius * 1.42f && p.Z >= radius && p.Z <= 2044 - radius;
}

struct Steps {
    int right = 0, away = 0;
    float up = 0; // In steps. Not a whole number if the ground was in the way.
};
struct Moves { Steps of[3]; }; // For each "What". Moving both together is counted on its own, so they stay attached.

inline float Size(const Steps& s) { return std::abs(s.right) + std::abs(s.away) + std::fabs(s.up); }

// How low a car can be, however it is turned. Uses the size of an Octane.
inline float CarGround(float pitch, float roll) {
    const float forward = std::sin(pitch), side = std::sin(roll) * std::cos(pitch), up = std::cos(roll) * std::cos(pitch);
    const float lowest = 13.9f * forward + 20.8f * up - 59.0f * std::fabs(forward) - 42.1f * std::fabs(side) - 18.1f * std::fabs(up);
    return std::max(CarGroundZ, -lowest);
}

template<class V>
V Place(V start, const Moves& moves, What what, float forwardX, float forwardY) {
    const Steps &own = moves.of[what], &both = moves.of[Both];
    const int right = own.right + both.right, away = own.away + both.away;
    start.X += (away * forwardX - right * forwardY) * Step;
    start.Y += (away * forwardY + right * forwardX) * Step;
    start.Z += (own.up + both.up) * Step;
    return start;
}

// Moves them from where they started. Always counted from the start, so going back ends up in
// exactly the same place. Returns false if they can't move. Going back is always possible,
// however close the shot is to the car or a wall.
template<class V>
bool Move(const V& startBall, const V& startCar, float carGround, V& ball, V& car, Moves& moves, float forwardX, float forwardY, What what, const Steps& by) {
    Moves next = moves;
    Steps& steps = next.of[what];
    steps.right += by.right;
    steps.away += by.away;
    if (by.up > 0) {
        steps.up = std::floor(steps.up + 0.001f) + 1;
    } else if (by.up < 0) {
        float room = 1e6f; // Down to the ground, both by the same.
        if (what != Car) room = std::min(room, ball.Z - std::min(startBall.Z, GroundZ));
        if (what != Ball) room = std::min(room, car.Z - std::min(startCar.Z, carGround));
        if (room <= 1.0f) return false;
        steps.up = std::max(std::ceil(steps.up - 0.001f) - 1, steps.up - room / Step);
        if (std::fabs(steps.up - std::round(steps.up)) < 0.001f) steps.up = std::round(steps.up); // Exactly back.
    }
    const V toBall = Place(startBall, next, Ball, forwardX, forwardY), toCar = Place(startCar, next, Car, forwardX, forwardY);
    // Something that is already in an odd place, like a goal or a custom map, can always move.
    if (Size(steps) >= Size(moves.of[what]) &&
        ((what != Car && Inside(ball, Radius) && !Inside(toBall, Radius)) || (what != Ball && Inside(car, CarRadius) && !Inside(toCar, CarRadius)))) {
        return false;
    }
    if (what != Car) ball = toBall;
    if (what != Ball) car = toCar;
    moves = next;
    return true;
}

constexpr int TurnStep = 10;        // Degrees.
constexpr int FullTurn = 360 / TurnStep;

// Seen from above, more is to the right. Nothing goes up or down.
template<class V>
V Turned(V v, int steps) {
    if (steps % FullTurn == 0) return v; // Exactly as it was.
    const double angle = steps * TurnStep * 3.14159265358979 / 180, c = std::cos(angle), s = std::sin(angle);
    const double x = v.X * c - v.Y * s, y = v.X * s + v.Y * c;
    v.X = static_cast<float>(x);
    v.Y = static_cast<float>(y);
    return v;
}

template<class V>
V TurnedAround(V v, const V& middle, int steps) {
    if (steps % FullTurn == 0) return v;
    v.X -= middle.X;
    v.Y -= middle.Y;
    v = Turned(v, steps);
    v.X += middle.X;
    v.Y += middle.Y;
    return v;
}

// Points it another way, with its speed and spin. It stays in its place.
template<class A>
void TurnInPlace(A& to, const A& start, int steps) {
    to.velocity = Turned(start.velocity, steps);
    to.angVelocity = Turned(start.angVelocity, steps);
    to.rotation = start.rotation;
    if (steps % FullTurn != 0) {
        const int yaw = static_cast<int>(start.rotation.Yaw) + static_cast<int>(std::lround((steps % FullTurn) * TurnStep * 65536.0 / 360));
        to.rotation.Yaw = ((yaw + 32768) & 65535) - 32768;
    }
}

struct Turns { int of[3]; }; // For each "What", in steps.

inline int Wrapped(int steps) { // The short way around.
    steps %= FullTurn;
    return steps > FullTurn / 2 ? steps - FullTurn : steps <= -FullTurn / 2 ? steps + FullTurn : steps;
}

inline std::string Angle(int steps) {
    return steps == 0 ? "Not turned" : std::to_string(std::abs(steps) * TurnStep) + (steps < 0 ? " degrees left" : " degrees right");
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

inline std::string Offset(float steps, const char* less, const char* more) {
    if (std::fabs(steps) < 0.01f) return "Not moved";
    char text[32];
    std::snprintf(text, sizeof(text), "%.1f m ", std::max(std::fabs(steps) * Step, 10.0f) / 100.0f);
    return std::string(text) + (steps < 0 ? less : more);
}
}
