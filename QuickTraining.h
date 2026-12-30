#pragma once
// Quick training: a few choices become a plan that isn't saved. Also how steps are named,
// so the menu, the panel and the messages say the same.
#include "Practice.h"
#include "Skills.h"
#include "TagShots.h"
#include "Trainer.h"
#include <string>

namespace QuickTraining {
enum Type { New = 0, Inconsistent = 1, Mix = 2, Full = 3, WarmUp = 4, Focus = 5 };
constexpr int TYPES = 6;
constexpr int MINUTES[] = {10, 15, 25, 40};
constexpr int ORDER[TYPES] = {WarmUp, Full, Focus, Inconsistent, Mix, New}; // As they are listed. The numbers above are saved.
constexpr int NEEDS[TYPES] = {3, 2, 1, 10, 10, 5}; // Minutes, for all of its steps.
constexpr const char* PackCode = "5C28-1573-38E6-C10C"; // A training pack of the game, with all kinds of hard shots.
constexpr const char* PackTitle = "Maktuf's warmup";

// Everything that was picked, in the order it's played.
inline std::vector<int> Types(const Trainer::Quick& quick) {
    std::vector<int> types{quick.type};
    types.insert(types.end(), quick.then.begin(), quick.then.end());
    return types;
}
inline bool Has(const std::vector<int>& types, int type) { return std::find(types.begin(), types.end(), type) != types.end(); }
inline int Need(int type) { return type < 0 || type >= TYPES ? 1 : NEEDS[type]; }
inline bool Fits(const std::vector<int>& types, int minutes) {
    int need = 0;
    for (const int type : types) need += Need(type);
    return types.size() < 2 || need <= minutes;
}
// These minutes, or the next choice that is long enough.
inline int AtLeast(const std::vector<int>& types, int minutes) {
    for (const int more : MINUTES) if (more >= minutes && Fits(types, more)) return more;
    return Fits(types, minutes) ? minutes : MINUTES[3];
}

// The same minutes for each, but never less than one needs.
inline std::vector<int> Share(const std::vector<int>& types, int minutes) {
    if (types.size() == 1) return {minutes};
    std::vector<int> shares(types.size(), 0);
    int left = minutes, others = static_cast<int>(types.size());
    for (bool again = true; again;) {
        again = false;
        for (std::size_t i = 0; i < types.size() && others > 1; ++i) {
            if (shares[i] == 0 && Need(types[i]) * others > left) {
                shares[i] = Need(types[i]);
                left -= shares[i];
                --others;
                again = true;
            }
        }
    }
    for (int& share : shares) {
        if (share != 0) continue;
        share = std::max((left + others - 1) / others, 1);
        left -= share;
        --others;
    }
    return shares;
}

inline const char* Name(int type) {
    constexpr const char* names[TYPES] = {"New shots", "Inconsistent shots", "Mix", "Full session", "Warm-up", "Focus"};
    return names[type < 0 || type >= TYPES ? Full : type];
}
inline const char* About(int type) {
    constexpr const char* texts[TYPES] = {"Shots you have never trained", "Shots you often miss",
        "Random shots from everything you pick", "From easy to hard, with more variation at the end", "Easy shots first, then harder ones", "One skill only"};
    return texts[type < 0 || type >= TYPES ? Full : type];
}
inline const char* WhichName(int which) {
    constexpr const char* names[] = {"Every shot", "New shots", "Inconsistent shots", "Shots you know", "Easiest shots", "Not played lately",
        "Medium shots", "New shots again"};
    return names[which < 0 || which > Practice::LastWhich ? 0 : which];
}

// How a step goes through its shots: all of them, or only some.
inline const char* ModeName(int mode) {
    constexpr const char* names[] = {"Same shot again", "In order", "Random", "All, missed ones more"};
    return names[mode < 0 || mode > 3 ? 1 : mode];
}
inline const char* OnlyName(int which) {
    constexpr const char* names[] = {"Every shot", "Only new", "Only inconsistent", "Only ones I know", "Only easiest", "Not played lately",
        "Mostly medium", "Just trained"};
    return names[which < 0 || which > Practice::LastWhich ? 0 : which];
}
inline const char* HowName(const Trainer::Step& step) { return step.which != 0 ? OnlyName(step.which) : ModeName(step.mode); }

struct Counts {
    int fresh = 0, inconsistent = 0, known = 0;
    int all() const { return fresh + inconsistent + known; }
    void add(Practice::Which kind) {
        ++(kind == Practice::NewShots ? fresh : kind == Practice::KnownShots ? known : inconsistent);
    }
    int skill[Skills::Count] = {};  // Shots for each skill. One shot can be for several.
    int basic[Skills::Count] = {};  // Those that are easy or medium,
    int harder[Skills::Count] = {}; // and those that are medium or hard.
    int turn = 0; // Changes every day, for the skills of the warm-up.
    void add(Practice::Which kind, int skills, int level) {
        add(kind);
        for (int i = 1; i < Skills::Count; ++i) {
            if (!(skills & Skills::Bit(i))) continue;
            ++skill[i];
            if (level < 2) ++basic[i];
            if (level > 0) ++harder[i];
        }
    }
};

// What to start with if the player never chose. It fits everybody.
inline int Suggested() { return Full; }

// The skill to focus on: the chosen one, or the first one that has shots.
inline int FocusOn(const Trainer::Quick& quick, const Counts& shots) {
    if (quick.skill > 0 && quick.skill < Skills::Count && shots.skill[quick.skill] > 0) return quick.skill;
    for (int i = 1; i < Skills::Count; ++i) if (shots.skill[i] > 0) return i;
    return Skills::None;
}

// Inconsistent shots can also come from what is trained before them.
inline bool CanStart(const Trainer::Quick& quick, const Counts& shots) {
    const auto types = Types(quick);
    return shots.all() > 0 && (quick.type != Inconsistent || shots.inconsistent > 0) &&
        (!Has(types, Focus) || FocusOn(quick, shots) != Skills::None) && Fits(types, quick.minutes);
}

// The minutes for each part. They add up, and every part gets at least one.
inline std::vector<int> Split(int minutes, const std::vector<int>& shares) {
    int total = 0, share = 0, before = 0;
    for (const int part : shares) total += part;
    std::vector<int> split;
    for (const int part : shares) {
        share += part;
        const int until = (minutes * share * 2 + total) / (total * 2); // Rounded.
        split.push_back(std::max(until - before, 1));
        before = until;
    }
    return split;
}

// Which skills to begin with: aerials first, then resets to neutral or finishes, not the same
// every day. Others only if there are none of those.
inline std::vector<int> BasicSkills(const Counts& shots, std::size_t most) {
    std::vector<int> found;
    const bool swap = shots.turn % 2 != 0;
    for (const int skill : {int(Skills::Aerials), int(swap ? Skills::Finishes : Skills::ToNeutral), int(swap ? Skills::ToNeutral : Skills::Finishes)})
        if (shots.basic[skill] > 1 && found.size() < most) found.push_back(skill);
    for (int skill = Skills::Ceiling; found.empty() && skill < Skills::Count; ++skill)
        if (shots.basic[skill] > 1) found.push_back(skill);
    return found;
}

// How a coach warms up: a few easy shots, each more than once and always the same, to fix small
// mistakes. Then harder ones in random order, then everything, and variation only at the end.
inline Trainer::Plan MakeOne(const Trainer::Quick& quick, const Counts& shots) {
    Trainer::Plan plan;
    plan.name = Name(quick.type);
    const int minutes = quick.minutes;
    // vary and mirror: -1 for the choice of the player.
    const auto add = [&](int time, Practice::Which which, Practice::Mode mode, int vary, int mirror, int skills = 0, int tries = 0) {
        Trainer::Step step;
        step.mode = mode;
        step.minutes = time;
        step.which = which;
        step.vary = quick.vary == 0 ? 0 : vary < 0 ? quick.vary : vary;
        step.mirror = quick.mirror == 0 ? 0 : mirror < 0 ? quick.mirror : mirror;
        step.cap = quick.cap;
        step.packs = quick.packs;
        step.tags = quick.tags;
        step.skills = skills;
        step.tries = tries;
        step.tidy();
        plan.steps.push_back(step);
    };
    int warm = 0; // The skills of the basics.
    const auto basics = [&](int time) { // At least 2 minutes for each skill.
        const auto skills = BasicSkills(shots, static_cast<std::size_t>(std::min(std::max(time / 2, 1), 3)));
        if (skills.empty()) add(time, Practice::EasyShots, Practice::InOrder, 0, 0, 0, 2);
        const int count = static_cast<int>(skills.size());
        for (int i = 0; i < count; ++i) {
            add(time / count + (i < time % count ? 1 : 0), Practice::EasyShots, Practice::InOrder, 0, 0, Skills::Bit(skills[i]), 2);
            warm |= Skills::Bit(skills[i]);
        }
    };
    const auto build = [&](int time) {
        int skills = 0, harder = 0;
        for (const int skill : {int(Skills::Aerials), int(Skills::ToNeutral), int(Skills::Finishes), int(Skills::Ceiling), Skills::Single(warm)}) {
            if (shots.skill[skill] == 0 || (skills & Skills::Bit(skill))) continue;
            skills |= Skills::Bit(skill);
            harder += shots.harder[skill];
        }
        add(time, quick.cap > 0 ? Practice::MediumShots : Practice::EveryShot, Practice::Random, 0, 0, harder < 3 || quick.cap == 0 ? 0 : skills);
    };
    const auto everything = [&](int time) { add(time, Practice::EveryShot, Practice::WeakShots, 0, 0); };
    constexpr int Longest = 5; // Minutes for the basics. After that they get boring.
    if (quick.type == New) {
        const auto part = Split(minutes, {65, 35});
        add(part[0], Practice::NewShots, Practice::InOrder, 0, 0, 0, 2);
        add(part[1], Practice::JustTrained, Practice::Random, -1, -1);
    } else if (quick.type == Inconsistent) {
        const auto part = Split(minutes, {1, 1});
        add(part[0], Practice::InconsistentShots, Practice::InOrder, 0, 0, 0, 2);
        add(part[1], Practice::InconsistentShots, Practice::WeakShots, 1, -1);
    } else if (quick.type == Mix) {
        add(minutes, Practice::EveryShot, Practice::Random, -1, -1);
    } else if (quick.type == Focus) {
        const int skill = Skills::Bit(FocusOn(quick, shots));
        const auto part = Split(minutes, {25, 40, 35});
        plan.name += std::string(": ") + Skills::Name(FocusOn(quick, shots));
        add(part[0], Practice::EasyShots, Practice::InOrder, 0, 0, skill, 2);
        add(part[1], Practice::EveryShot, Practice::WeakShots, 0, 0, skill);
        add(part[2], Practice::EveryShot, Practice::Random, 2, 1, skill);
    } else if (quick.type == WarmUp) {
        const int last = std::max(5, (minutes * 3 + 5) / 10);
        const int first = std::max(minutes - last, 2);
        const int easy = std::min((first + 1) / 2, Longest);
        basics(easy);
        build(first - easy);
        if (quick.cap >= 2) { // It has hard shots only.
            Trainer::Step pack;
            pack.preset.clear();
            pack.code = PackCode;
            pack.title = PackTitle;
            pack.minutes = last;
            plan.steps.push_back(pack);
        } else {
            everything(last);
        }
    } else {
        auto part = Split(minutes, {20, 25, 30, 25});
        if (part[0] > Longest) {
            part = Split(minutes - Longest, {25, 30, 25});
            part.insert(part.begin(), Longest);
        }
        basics(part[0]);
        build(part[1]);
        everything(part[2]);
        add(part[3], Practice::EveryShot, Practice::Random, 2, 1);
    }
    return plan;
}

// Every part of a training that was picked, in order.
inline std::vector<Trainer::Plan> Parts(const Trainer::Quick& quick, const Counts& shots) {
    const auto types = Types(quick);
    const auto minutes = Share(types, quick.minutes);
    std::vector<Trainer::Plan> parts;
    for (std::size_t i = 0; i < types.size(); ++i) {
        auto one = quick;
        one.type = types[i];
        one.minutes = minutes[i];
        parts.push_back(MakeOne(one, shots));
    }
    return parts;
}

inline Trainer::Plan Make(const Trainer::Quick& quick, const Counts& shots) {
    Trainer::Plan plan;
    const auto parts = Parts(quick, shots);
    for (const auto& part : parts) {
        plan.steps.insert(plan.steps.end(), part.steps.begin(), part.steps.end());
        plan.name += (plan.name.empty() ? "" : " + ") + part.name;
    }
    if (parts.size() > 2 || plan.name.size() > Trainer::MaxPlanName) plan.name = "Quick training";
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
    if (step.skills != 0) {
        const int skill = Skills::Single(step.skills);
        if (skill == Skills::None) return step.which != 0 ? WhichName(step.which) : Source(step);
        return (step.which == Practice::EasyShots ? "Basics: " : step.which != 0 ? WhichName(step.which) + std::string(": ") :
            step.mode == Practice::Random ? "Random shots: " : "") + std::string(Skills::Name(skill));
    }
    if (!step.packs.empty() && step.which == 0 && step.mode == Practice::Random) return "Random shots: " + Source(step);
    return step.listed() && step.which != 0 ? WhichName(step.which) + std::string(": ") + Source(step) : Source(step);
}
} // namespace QuickTraining
