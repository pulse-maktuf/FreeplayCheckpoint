#pragma once
// Shots from every preset that have certain tags, for a step of a practice plan.
// Nothing is copied: the list only remembers where each shot is.
#include "Practice.h"
#include "ShotTags.h"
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

struct Shot {
    std::string preset;
    std::uint64_t key = 0;  // Fingerprint.
    std::size_t index = 0;  // Where it was in the preset. Checked before it is used.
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
    // random is from 0 up to but not including 1.
    void next(Practice::Mode mode, double random, int mastery) {
        if (shots.size() < 2) { at = 0; return; }
        if (fresh && mode <= Practice::InOrder) at = Practice::Pick(Practice::InOrder, shots.size() - 1, info, 0, mastery);
        else at = Practice::Pick(mode, fresh ? shots.size() : at, info, random, mastery);
        if (at >= shots.size()) at = 0;
    }
    void step(int by) {
        if (!shots.empty()) at = (at + shots.size() + static_cast<std::size_t>(by < 0 ? shots.size() - 1 : 1)) % shots.size();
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
