#pragma once
// Shots from every preset that have certain tags, for a step of a practice plan.
// Nothing is copied: the list only remembers where each shot is.
#include "Practice.h"
#include "ShotTags.h"
#include <algorithm>
#include <cstdint>
#include <string>
#include <vector>

namespace TagShots {
inline bool IsDifficulty(const std::string& tag) {
    for (const char* d : ShotTags::Difficulty) if (ShotTags::Same(d, tag)) return true;
    return false;
}

// Easy, Medium and Hard narrow down the others: "Hard, Flick, Wall" are the hard
// shots with Flick or Wall. With all, they need Flick and Wall.
inline bool Match(const ShotTags::List& shot, const ShotTags::List& wanted, bool all) {
    bool level = true, levelOk = false, other = true, anyOther = false;
    for (const auto& tag : wanted) {
        const bool has = ShotTags::Has(shot, tag);
        if (IsDifficulty(tag)) {
            level = false;
            levelOk = levelOk || has;
        } else {
            other = all ? other && has : anyOther || has;
            anyOther = anyOther || has;
        }
    }
    return !wanted.empty() && (level || levelOk) && other;
}

// "Hard: Flick or Wall"
inline std::string Text(const std::string& tags, bool all) {
    std::string level, other;
    for (const auto& tag : ShotTags::Split(tags)) {
        std::string& text = IsDifficulty(tag) ? level : other;
        text += (text.empty() ? "" : IsDifficulty(tag) || !all ? " or " : " + ") + tag;
    }
    return level.empty() ? other : other.empty() ? level + " shots" : level + ": " + other;
}

// 0 for easy, 1 for medium and 2 for hard: from the tag, or else from the name of the shot pack.
inline int Level(const std::string& tags, const std::string& preset) {
    const auto list = ShotTags::Split(tags);
    for (int i = 0; i < 3; ++i) if (ShotTags::Has(list, ShotTags::Difficulty[i])) return i;
    std::string name;
    for (unsigned char c : preset) name += static_cast<char>(std::tolower(c));
    for (const char* word : {"easy", "basic", "beginner"}) if (name.find(word) != std::string::npos) return 0;
    for (const char* word : {"hard", "expert", "advanced"}) if (name.find(word) != std::string::npos) return 2;
    return 1;
}

struct Shot {
    std::string preset;
    std::uint64_t key = 0;  // Fingerprint.
    std::size_t index = 0;  // Where it was in the preset. Checked before it is used.
    bool both = false;      // For a skill that needs both sides.
};

struct List {
    std::vector<Shot> shots; // One preset after another, each in its own order.
    std::vector<ShotInfo> info; // Scores, for picking.
    std::size_t at = 0;
    bool fresh = true; // Nothing played yet.
    bool empty() const { return shots.empty(); }
    void add(const Shot& shot, const ShotInfo& scores) {
        shots.push_back(shot);
        info.push_back(scores);
    }
    void remove(std::size_t i) {
        shots.erase(shots.begin() + static_cast<std::ptrdiff_t>(i));
        info.erase(info.begin() + static_cast<std::ptrdiff_t>(i));
        if (at > i) --at;
        if (at >= shots.size()) at = 0;
    }
    static constexpr std::size_t WarmUp = 10; // Few enough to get the hang of them.

    // The easy ones, or the easiest third if there are hardly any. Of those
    // some that belong together: next to each other in their packs. Which ones depends on
    // random, so it isn't the same warm-up every day.
    void keepEasy(double random, std::size_t most = WarmUp) {
        std::vector<std::size_t> order(shots.size());
        std::vector<std::pair<int, double>> hard;
        for (std::size_t i = 0; i < shots.size(); ++i) {
            order[i] = i;
            hard.push_back({Level(info[i].tags, shots[i].preset), Practice::Weight(info[i])});
        }
        std::stable_sort(order.begin(), order.end(), [&hard](std::size_t a, std::size_t b) { return hard[a] < hard[b]; });
        const auto easy = static_cast<std::size_t>(std::count_if(hard.begin(), hard.end(), [](const std::pair<int, double>& h) { return h.first == 0; }));
        order.resize(easy > 2 ? easy : std::min(order.size(), std::max<std::size_t>(5, order.size() / 3)));
        std::sort(order.begin(), order.end());
        const std::size_t count = std::min(order.size(), most);
        const std::size_t first = static_cast<std::size_t>(random * static_cast<double>(order.size() - count + 1));
        List kept;
        for (std::size_t i = first; i < first + count; ++i) kept.add(shots[order[i]], info[order[i]]);
        *this = kept;
    }
    // The medium ones, with a few hard ones in between.
    void keepMedium(double random) {
        std::vector<std::size_t> medium, hard;
        for (std::size_t i = 0; i < shots.size(); ++i) {
            const int level = Level(info[i].tags, shots[i].preset);
            if (level > 0) (level == 1 ? medium : hard).push_back(i);
        }
        if (medium.size() + hard.size() < 3) return; // Too few, so everything stays.
        const std::size_t extra = medium.size() < 3 ? hard.size() : std::min(hard.size(), (medium.size() + 2) / 4);
        const std::size_t first = static_cast<std::size_t>(random * static_cast<double>(hard.size() - extra + 1));
        medium.insert(medium.end(), hard.begin() + static_cast<std::ptrdiff_t>(first), hard.begin() + static_cast<std::ptrdiff_t>(first + extra));
        List kept;
        for (std::size_t i : medium) kept.add(shots[i], info[i]);
        *this = kept;
    }
    // New shots come from easy to hard.
    void easyFirst() {
        List sorted;
        for (int level = 0; level < 3; ++level)
            for (std::size_t i = 0; i < shots.size(); ++i)
                if (Level(info[i].tags, shots[i].preset) == level) sorted.add(shots[i], info[i]);
        *this = sorted;
    }
    // Leaves only the shots a step is about. Without new shots, the ones trained least.
    // Without any of the others, every shot stays, so a step is never empty.
    // random is from 0 up to but not including 1.
    void keep(Practice::Which which, double random, std::size_t most = WarmUp) {
        if (which == Practice::EveryShot || shots.empty()) return;
        if (which == Practice::EasyShots) { keepEasy(random, most); return; }
        if (which == Practice::MediumShots) { keepMedium(random); return; }
        std::vector<bool> on(shots.size());
        bool any = false;
        for (std::size_t i = 0; i < shots.size(); ++i) {
            on[i] = which == Practice::RestedShots ? Practice::Rested(info[i]) : which == Practice::JustTrained ? Practice::StartedToday(info[i]) : Practice::KindOf(info[i].tries, info[i].recentGoals()) == which;
            any = any || on[i];
        }
        if (!any && (which == Practice::NewShots || which == Practice::JustTrained)) {
            std::vector<int> tries;
            for (const auto& i : info) tries.push_back(i.tries);
            std::sort(tries.begin(), tries.end());
            const int most = tries[std::min(tries.size() - 1, std::max<std::size_t>(5, tries.size() / 3) - 1)];
            for (std::size_t i = 0; i < shots.size(); ++i) on[i] = info[i].tries <= most;
            any = true;
        }
        if (!any) return;
        List kept;
        for (std::size_t i = 0; i < shots.size(); ++i) if (on[i]) kept.add(shots[i], info[i]);
        *this = kept;
        if (which == Practice::NewShots) easyFirst();
    }
    // random is from 0 up to but not including 1.
    void next(Practice::Mode mode, double random, int mastery) {
        if (shots.size() < 2) { at = 0; return; }
        if (fresh && mode <= Practice::InOrder) at = Practice::Pick(Practice::InOrder, shots.size() - 1, info, 0, mastery);
        else at = Practice::Pick(mode, fresh ? shots.size() : at, info, random, mastery);
        if (at >= shots.size()) at = 0;
    }
    void played(const std::string& preset, std::uint64_t key, bool success) {
        for (std::size_t i = 0; i < shots.size(); ++i)
            if (shots[i].key == key && shots[i].preset == preset) { info[i].add(success); return; }
    }
    int learned(int mastery) const {
        int count = 0;
        for (const auto& i : info) count += Practice::Learned(i, mastery) ? 1 : 0;
        return count;
    }
};
} // namespace TagShots
