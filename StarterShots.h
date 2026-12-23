#pragma once
// Shots for new players. They attack the orange goal (+Y), and saves are at the blue one.
// Seen from behind the car, +X is to the left.
#include <vector>

namespace StarterShots {
struct Shot {
    const char* name;
    const char* note;
    float ball[3];
    float ballSpeed[3];
    float car[2];
    float carSpeed;
    float aim[2]; // The car starts facing this point.
};
struct Preset {
    const char* name;
    std::vector<Shot> shots;
    bool saves = false;
};

inline const std::vector<Preset>& All() {
    static const std::vector<Preset> presets = {
        {"Starter 1 - Ground shots", {
            {"Rolling to the goal", "Hit the middle of the ball.", {0, 1500, 93}, {0, 500, 0}, {0, 0}, 900, {0, 1500}},
            {"From the left", "Aim for where the ball will be, not where it is.", {1500, 2500, 93}, {-500, 250, 0}, {200, 300}, 900, {900, 2800}},
            {"From the right", "Aim for where the ball will be, not where it is.", {-1500, 2500, 93}, {500, 250, 0}, {-200, 300}, 900, {-900, 2800}},
            {"Bouncing ball", "Slow down and hit it just after it bounces.", {0, 2000, 800}, {0, 300, 0}, {0, 0}, 700, {0, 2500}},
            {"Long shot", "Use boost, then dodge into the ball.", {0, 0, 93}, {0, 200, 0}, {0, -2600}, 1000, {0, 0}},
        }},
        {"Starter 2 - First aerials", {
            {"Floating ball", "Jump, tilt back and boost. Take your time.", {0, 2600, 400}, {0, 100, 900}, {0, 600}, 900, {0, 2600}},
            {"Floating from the left", "Turn toward the ball before you jump.", {2200, 2900, 300}, {-650, 150, 950}, {300, 800}, 900, {1100, 3100}},
            {"Floating from the right", "Turn toward the ball before you jump.", {-2200, 2900, 300}, {650, 150, 950}, {-300, 800}, 900, {-1100, 3100}},
            {"High ball", "Jump twice to get up faster.", {0, 3000, 900}, {0, 100, 750}, {0, 700}, 1000, {0, 3000}},
            {"Off the backboard", "Wait for the rebound, then go up.", {0, 2500, 500}, {0, 1600, 900}, {0, 900}, 700, {0, 3500}},
        }},
        {"Starter 3 - Dribbles", {
            {"Ball on your car", "Match its speed. Then jump and flip to flick it.", {0, -1490, 150}, {0, 900, 0}, {0, -1500}, 900, {0, 2000}},
            {"Catch it", "Get under the ball and let it land softly.", {0, 0, 900}, {0, 600, 0}, {0, -900}, 800, {0, 2000}},
            {"Pick it up", "Nudge the rolling ball so it bounces, then get under it.", {0, -600, 93}, {0, 700, 0}, {0, -1300}, 900, {0, 2000}},
        }},
        {"Starter 4 - Saves", {
            {"Rolling to your goal", "Hit it to the side, not back to the middle.", {0, -2000, 93}, {0, -1400, 0}, {0, -4700}, 0, {0, 0}},
            {"From the left", "Move toward the ball early.", {1800, -2000, 200}, {-700, -1500, 300}, {-300, -4700}, 0, {900, -3000}},
            {"High shot", "Get in its way and jump.", {0, -1500, 300}, {0, -1700, 700}, {0, -4600}, 0, {0, 0}},
        }, true},
    };
    return presets;
}
} // namespace StarterShots
