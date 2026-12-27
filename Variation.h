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

// A different start each time, for single shots: the car stands a bit to the side,
// points a bit another way and drives a bit faster or slower. The ball stays the same.
struct StartChange { float degrees, side, speed; }; // The most, side in game units.
constexpr StartChange START[3] = {{3, 40, 0.03f}, {6, 90, 0.05f}, {10, 160, 0.08f}};

// Where a car can stand without touching a wall or a goal.
inline bool OpenField(float x, float y) {
    return std::fabs(x) < 3700 && std::fabs(y) < 4700 && std::fabs(x) + std::fabs(y) < 7200;
}

// The random numbers go from -1 to 1.
template<class Actor>
void VaryStart(Actor& car, int amount, float turn, float side, float speed) {
    if (amount < Small || amount > Large) return;
    const StartChange& most = START[amount - Small];
    // Never almost nothing, so it always feels different from the saved shot.
    const auto enough = [](float r) { return r < 0 ? -0.4f + 0.6f * r : 0.4f + 0.6f * r; };
    const float faster = 1 + most.speed * speed;
    car.velocity.X *= faster;
    car.velocity.Y *= faster;
    car.velocity.Z *= faster;
    const auto flat = [](float angle) { return std::fabs(angle) < 3000; }; // 65536 is a full turn.
    const bool level = flat(static_cast<float>(car.rotation.Pitch)) && flat(static_cast<float>(car.rotation.Roll));
    const bool open = OpenField(car.location.X, car.location.Y);
    if (!level && (!open || car.location.Z < 300 || car.location.Z > 1700)) return; // It may be on a wall.
    constexpr float FullTurn = 65536, Radians = 6.2831853f / FullTurn;
    if (open) {
        const float yaw = car.rotation.Yaw * Radians;
        float move = most.side * enough(side);
        const auto fits = [&] { return OpenField(car.location.X - std::sin(yaw) * move, car.location.Y + std::cos(yaw) * move); };
        if (!fits()) move = -move;
        if (fits()) {
            car.location.X -= std::sin(yaw) * move;
            car.location.Y += std::cos(yaw) * move;
        }
    }
    const float angle = most.degrees / 360 * FullTurn * enough(turn);
    const float c = std::cos(angle * Radians), s = std::sin(angle * Radians);
    const float x = car.velocity.X, y = car.velocity.Y;
    car.velocity.X = x * c - y * s;
    car.velocity.Y = x * s + y * c;
    float now = car.rotation.Yaw + angle;
    if (now > FullTurn / 2) now -= FullTurn;
    if (now < -FullTurn / 2) now += FullTurn;
    car.rotation.Yaw = static_cast<decltype(car.rotation.Yaw)>(now);
}
}
