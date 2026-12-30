#pragma once
#include "ShotInfo.h"
#include <cstddef>
#include <cstdint>
#include <vector>

namespace Practice {
enum Mode { SameShot = 0, InOrder = 1, Random = 2, WeakShots = 3 };

// One try at a saved shot, from the moment it starts until something else loads.
class Attempt {
public:
    enum class Result { None, Miss, Goal };
    static constexpr double MIN_SECONDS = 1.0; // Shorter misses are loads by accident.

    void start(std::uint64_t id, double now) {
        shot = id;
        started = now;
        ended = -1.0;
    }
    bool active() const { return shot != 0; }
    std::uint64_t id() const { return shot; }
    bool scored() const { return ended >= 0.0; }
    void goal(double now) {
        if (active() && !scored()) ended = now;
    }
    double elapsed(double now) const { return (scored() ? ended : now) - started; }
    void cancel() { shot = 0; }
    void paused(double seconds) { // Doesn't count for the time of the try.
        if (active() && !scored()) started += seconds;
    }
    Result finish(double now, double min = MIN_SECONDS) {
        if (!active()) return Result::None;
        shot = 0;
        if (scored()) return Result::Goal;
        return now - started >= min ? Result::Miss : Result::None;
    }

private:
    std::uint64_t shot = 0;
    double started = 0.0;
    double ended = -1.0;
};

// A save is over a moment after the first touch. Uses game time, so pausing is fine.
class SaveTimer {
public:
    static constexpr float SECONDS = 2.0f;
    void touch(float now) {
        if (!touched) at = now;
        touched = true;
    }
    void clear() { touched = false; }
    bool done(float now) const { return touched && now - at >= SECONDS; }

private:
    bool touched = false;
    float at = 0.0f;
};

// Which shots a step of a plan is about. Every shot is new, inconsistent or known.
enum Which { EveryShot = 0, NewShots = 1, InconsistentShots = 2, KnownShots = 3, EasyShots = 4, RestedShots = 5,
    MediumShots = 6, JustTrained = 7 };
constexpr int LastWhich = JustTrained;

// Trained before, but not for two weeks or more.
inline constexpr int RestedAfter = 14;
inline bool Rested(const ShotInfo& info, int today = ShotInfo::Today()) {
    return info.tries > 0 && info.played > 0 && today - info.played >= RestedAfter;
}

// Hardly trained, and played today: new shots that were just shown for the first time.
inline bool StartedToday(const ShotInfo& info, int today = ShotInfo::Today()) {
    return info.tries > 0 && info.tries <= 10 && info.played == today;
}

// Known: at least 6 of the last 10 tries went well, or as many of the first ones.
inline Which KindOf(int tries, int recentGoals) {
    const int count = tries < 10 ? tries : 10;
    return tries == 0 ? NewShots : recentGoals * 10 >= count * 6 ? KnownShots : InconsistentShots;
}

// How often a shot should come back: 1 if you never score it, down to a tenth.
// Looks at the last 10 tries, so it follows your progress.
inline double Weight(const ShotInfo& info) {
    const int count = info.tries < 10 ? info.tries : 10;
    const double missed = (count - info.recentGoals() + 1.0) / (count + 2.0); // Untried counts as half.
    return missed < 0.1 ? 0.1 : missed;
}

// mastery is how many of the last 10 tries must be goals, 0 for off.
inline bool Learned(const ShotInfo& info, int mastery) {
    return mastery > 0 && info.recentGoals() >= mastery;
}

// Which shots can come up: not skipped and not learned yet. If that leaves
// none, learned shots come back, and in the end every shot does.
inline std::vector<bool> Eligible(const std::vector<ShotInfo>& shots, int mastery) {
    std::vector<bool> result(shots.size());
    for (int level = 0; level < 2; ++level) {
        bool any = false;
        for (std::size_t i = 0; i < shots.size(); ++i) {
            result[i] = !shots[i].skip && (level > 0 || !Learned(shots[i], mastery));
            any = any || result[i];
        }
        if (any) return result;
    }
    return std::vector<bool>(shots.size(), true);
}

// random is from 0 up to but not including 1. Never repeats the current shot if another can come up.
inline std::size_t Pick(Mode mode, std::size_t current, const std::vector<ShotInfo>& shots, double random, int mastery = 0) {
    const std::size_t count = shots.size();
    if (count < 2 || mode == SameShot) return current;
    const auto eligible = Eligible(shots, mastery);
    if (mode == InOrder) {
        for (std::size_t step = 1; step < count; ++step)
            if (eligible[(current + step) % count]) return (current + step) % count;
        return current;
    }
    double total = 0.0;
    for (std::size_t i = 0; i < count; ++i)
        if (i != current && eligible[i]) total += mode == WeakShots ? Weight(shots[i]) : 1.0;
    double left = random * total;
    std::size_t last = current;
    for (std::size_t i = 0; i < count; ++i) {
        if (i == current || !eligible[i]) continue;
        last = i;
        left -= mode == WeakShots ? Weight(shots[i]) : 1.0;
        if (left < 0.0) break;
    }
    return last;
}
} // namespace Practice
