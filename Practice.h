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
    Result finish(double now) {
        if (!active()) return Result::None;
        shot = 0;
        if (scored()) return Result::Goal;
        return now - started >= MIN_SECONDS ? Result::Miss : Result::None;
    }

private:
    std::uint64_t shot = 0;
    double started = 0.0;
    double ended = -1.0;
};

// How often a shot should come back: 1 if you never score it, down to a tenth.
// Looks at the last 10 tries, so it follows your progress.
inline double Weight(const ShotInfo& info) {
    const int count = info.tries < 10 ? info.tries : 10;
    int goals = 0;
    for (int i = 0; i < count; ++i) goals += (info.recent >> i) & 1u;
    const double missed = (count - goals + 1.0) / (count + 2.0); // Untried counts as half.
    return missed < 0.1 ? 0.1 : missed;
}

// random is from 0 up to but not including 1. Never repeats the current shot if there is another.
inline std::size_t Pick(Mode mode, std::size_t current, const std::vector<ShotInfo>& shots, double random) {
    const std::size_t count = shots.size();
    if (count < 2 || mode == SameShot) return current;
    if (mode == InOrder) return current + 1 >= count ? 0 : current + 1;
    double total = 0.0;
    for (std::size_t i = 0; i < count; ++i)
        if (i != current) total += mode == WeakShots ? Weight(shots[i]) : 1.0;
    double left = random * total;
    std::size_t last = current;
    for (std::size_t i = 0; i < count; ++i) {
        if (i == current) continue;
        last = i;
        left -= mode == WeakShots ? Weight(shots[i]) : 1.0;
        if (left < 0.0) break;
    }
    return last;
}
} // namespace Practice
