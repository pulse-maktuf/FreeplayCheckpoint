#pragma once
// Quick training: a few choices become a plan that isn't saved. Also how steps are named,
// so the menu, the panel and the messages say the same.
#include "Practice.h"
#include "TagShots.h"
#include "Trainer.h"
#include <string>

namespace QuickTraining {
enum Type { New = 0, Inconsistent = 1, Mix = 2, Full = 3 };
constexpr int TYPES = 4;
constexpr int MINUTES[] = {10, 15, 25, 40};

inline const char* Name(int type) {
    constexpr const char* names[TYPES] = {"New shots", "Inconsistent shots", "Mix", "Full session"};
    return names[type < 0 || type >= TYPES ? Full : type];
}
inline const char* About(int type) {
    constexpr const char* texts[TYPES] = {"Shots you have never trained", "Shots you often miss",
        "Random shots from everything you pick", "From easy to hard, with more variation at the end"};
    return texts[type < 0 || type >= TYPES ? Full : type];
}
inline const char* WhichName(int which) {
    constexpr const char* names[] = {"Every shot", "New shots", "Inconsistent shots", "Shots you know", "Easiest shots", "Not played lately"};
    return names[which < 0 || which > 5 ? 0 : which];
}

// How a step goes through its shots: all of them, or only some.
inline const char* ModeName(int mode) {
    constexpr const char* names[] = {"Same shot again", "In order", "Random", "All, missed ones more"};
    return names[mode < 0 || mode > 3 ? 1 : mode];
}
inline const char* OnlyName(int which) {
    constexpr const char* names[] = {"Every shot", "Only new", "Only inconsistent", "Only ones I know", "Only easiest", "Not played lately"};
    return names[which < 0 || which > 5 ? 0 : which];
}
inline const char* HowName(const Trainer::Step& step) { return step.which != 0 ? OnlyName(step.which) : ModeName(step.mode); }

struct Counts {
    int fresh = 0, inconsistent = 0, known = 0;
    int rested = 0; // Not played lately. Those are in one of the others too.
    int all() const { return fresh + inconsistent + known; }
    void add(Practice::Which kind) {
        ++(kind == Practice::NewShots ? fresh : kind == Practice::KnownShots ? known : inconsistent);
    }
};

// What to start with if the player never chose.
inline int Suggested(const Counts& shots) { return shots.inconsistent + shots.known == 0 ? New : Full; }

inline bool CanStart(int type, const Counts& shots) { return type == Inconsistent ? shots.inconsistent > 0 : shots.all() > 0; }

// A full session starts easy and without any variation, then brings different shots, then a
// little variation, and ends with a lot of it. The minutes always add up.
inline Trainer::Plan Make(const Trainer::Quick& quick, const Counts& shots) {
    struct Part { int share; Practice::Which which; Practice::Mode mode; int vary = -1; int mirror = -1; };
    std::vector<Part> parts;
    if (quick.type == New) parts = {{1, Practice::NewShots, Practice::InOrder}};
    else if (quick.type == Inconsistent) parts = {{1, Practice::InconsistentShots, Practice::WeakShots}};
    else if (quick.type == Mix) parts = {{1, Practice::EveryShot, Practice::Random}};
    else parts = {{2, Practice::EasyShots, Practice::InOrder, 0, 0}, {3, Practice::NewShots, Practice::InOrder, 0, 0},
        // New ones you just missed join in. If there is nothing you miss, the ones you know.
        {3, shots.inconsistent + shots.fresh > 0 ? Practice::InconsistentShots : Practice::KnownShots, Practice::WeakShots, 1},
        {2, Practice::EveryShot, Practice::Random, 2, 1}};
    int total = 0;
    for (const auto& part : parts) total += part.share;
    Trainer::Plan plan;
    plan.name = Name(quick.type);
    int before = 0, share = 0;
    for (const auto& part : parts) {
        share += part.share;
        const int until = (quick.minutes * share * 2 + total) / (total * 2); // Rounded.
        Trainer::Step step;
        step.mode = part.mode;
        step.minutes = std::max(until - before, 1);
        step.which = part.which;
        const bool full = parts.size() > 1;
        step.vary = quick.vary == 0 ? 0 : full ? part.vary : quick.vary;
        step.mirror = quick.mirror == 0 ? 0 : full ? part.mirror : quick.mirror;
        step.cap = quick.cap;
        step.packs = quick.packs;
        step.tags = quick.tags;
        step.tidy();
        plan.steps.push_back(step);
        before = until;
    }
    return plan;
}

inline std::string PackName(const std::string& file) {
    const auto dot = file.rfind(".data");
    return dot == std::string::npos ? file : file.substr(0, dot);
}

inline const char* CapName(int cap) { return cap <= 0 ? "easy only" : cap == 1 ? "up to medium" : "up to hard"; }

// Where the shots of a step come from: "Air dribbles", "3 shot packs (Wall), up to medium".
inline std::string Source(const Trainer::Step& step) {
    if (step.pack()) return step.title;
    if (step.finisher()) return "Shots you missed";
    std::string text = step.packs.size() == 1 ? PackName(step.packs.front()) : !step.packs.empty() ?
        std::to_string(step.packs.size()) + " shot packs" : PackName(step.preset);
    if (step.tagged()) text += text.empty() ? TagShots::Text(step.tags, step.all) : " (" + TagShots::Text(step.tags, step.all) + ")";
    if (step.cap < 2) text += std::string(", ") + CapName(step.cap);
    return text;
}

inline std::string StepName(const Trainer::Step& step) {
    if (!step.packs.empty() && step.which == 0 && step.mode == Practice::Random) return "Random shots: " + Source(step);
    return step.listed() && step.which != 0 ? WhichName(step.which) + std::string(": ") + Source(step) : Source(step);
}
} // namespace QuickTraining
