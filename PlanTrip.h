#pragma once
// The way to the place of a plan step: a training pack, or back to Freeplay.
// Only looked at while on the way.
class PlanTrip {
public:
    enum class Place { None, Pack, Freeplay };
    enum class Result { Waiting, Arrived, Failed, Elsewhere };
    static constexpr double GiveUp = 25.0;  // The game didn't even start loading.
    static constexpr double Settle = 1.0;   // Lets the game finish its own start first.
    static constexpr double OtherPlace = 3.0;

    bool active() const { return place != Place::None; }
    Place to() const { return place; }
    int number() const { return trips; }

    // nowhere: in the main menu, so there is nothing to leave first.
    void start(Place target, bool nowhere, double now) {
        place = target;
        gone = nowhere;
        since = now;
        there = other = -1;
        ++trips;
    }
    void cancel() { place = Place::None; }
    // The game left a match, or entered another one.
    void left() {
        gone = true;
        there = other = -1;
    }

    Result check(bool inPack, bool inFreeplay, double now) {
        if (!active()) return Result::Waiting;
        if (!gone) return now - since > GiveUp ? Result::Failed : Result::Waiting;
        const bool here = place == Place::Pack ? inPack : inFreeplay;
        if (here) {
            other = -1;
            if (there < 0) there = now;
            return now - there >= Settle ? Result::Arrived : Result::Waiting;
        }
        there = -1;
        if (!inPack && !inFreeplay) return Result::Waiting; // Still loading.
        if (other < 0) other = now;
        return now - other >= OtherPlace ? Result::Elsewhere : Result::Waiting;
    }

private:
    Place place = Place::None;
    bool gone = false;
    int trips = 0;
    double since = 0, there = -1, other = -1;
};
