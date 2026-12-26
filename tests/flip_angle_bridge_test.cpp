#include <cassert>
#include <cmath>
#include <string>
struct Vector { float X = 0, Y = 0, Z = 0; };
#include "DodgeHistory.h"
#include "FlipAngleBridge.h"

int main() {
    using namespace FlipAngleBridge;
    Tracker tracker;
    DodgeHistoryState dodge;
    auto none = tracker.observe(dodge);
    assert(!none.valid);
    dodge.valid = true;
    dodge.active = true;
    dodge.direction = {1, 0, 0};
    auto straight = tracker.observe(dodge);
    assert(straight.valid && straight.active && std::abs(straight.degrees) < 0.001f);
    // Direction changes during a single active dodge do NOT create a new flip.
    dodge.direction = {0, 1, 0};
    auto sameFlip = tracker.observe(dodge);
    assert(std::abs(sameFlip.degrees) < 0.001f);
    dodge.active = false;
    auto ended = tracker.observe(dodge);
    assert(ended.valid && !ended.active && std::abs(ended.degrees) < 0.001f);
    dodge.active = true;
    auto nextFlip = tracker.observe(dodge);
    assert(nextFlip.valid && nextFlip.active && std::abs(nextFlip.degrees - 90.0f) < 0.001f);
    dodge.active = false; tracker.observe(dodge);
    dodge.active = true; dodge.direction = {-1, -1, 0};
    auto diagonal = tracker.observe(dodge);
    assert(std::abs(diagonal.degrees + 135.0f) < 0.001f);
    Sample decoded;
    assert(Decode(Encode(diagonal), decoded));
    assert(decoded.valid && decoded.active && std::abs(decoded.degrees - diagonal.degrees) < 0.00011f);
    assert(!Decode("FA1,0,90,0,1,0", decoded));
    assert(!Decode("FA1,1,nan,0,0,1", decoded));
    assert(!Decode("FA1,1,90,0,1,1,extra", decoded));
    assert(!Decode("FA1,1,90,0,1,2", decoded));
    assert(!Decode("FA2,1,90,0,1,1", decoded));
    dodge.direction = {0,0,0};
    tracker.reset();
    assert(!tracker.observe(dodge).valid); // Wait for actual direction.
    dodge.direction = {-1,0,0};
    assert(std::abs(tracker.observe(dodge).degrees - 180.0f) < 0.001f);
    // The stick is kept from the tick that started the flip, not from later ones.
    tracker.reset(); dodge.active = true; dodge.direction = {0.6f, 0.8f, 0};
    const auto soft = tracker.observe(dodge, true, 0.4f, -0.3f, 0.0f);
    assert(EncodeStick(soft) == "FS1,1,0.4000,-0.3000,0.0000");
    assert(EncodeStick(tracker.observe(dodge, true, -1, 1, 1)) == EncodeStick(soft));
    dodge.active = false;
    assert(EncodeStick(tracker.observe(dodge, true, 0, 0, 0)) == EncodeStick(soft));
    dodge.active = true; // Same direction, stronger stick: still something new to show.
    const auto hard = tracker.observe(dodge, true, 0.8f, -0.6f, 0.0f);
    assert(hard.degrees == soft.degrees && !(hard == soft) && EncodeStick(hard) == "FS1,1,0.8000,-0.6000,0.0000");
    tracker.reset(); assert(EncodeStick(tracker.last()) == "FS1,0,0,0,0");
    assert(EncodeStick(tracker.observe(dodge)) == "FS1,0,0,0,0" && tracker.last().valid);
    tracker.adopt(soft); assert(EncodeStick(tracker.last()) == EncodeStick(soft));
    tracker.adopt(ended);
    assert(tracker.last().valid && !tracker.last().active);
    assert(!tracker.observe(DodgeHistoryState{}).active);
}
