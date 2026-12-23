#pragma once
#include <array>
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
}
