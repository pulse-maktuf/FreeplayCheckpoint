#undef NDEBUG
#include "../RoundTracker.h"
#include <cassert>
#include <iostream>

int main() {
    using A = RoundTracker::Action;
    // Goal, then the button: the round restarts once and the shot stays.
    for (bool rightAway : {true, false}) {
        RoundTracker r;
        assert(r.started(1) && !r.over());
        assert(r.ended(false, true, false) == A::None && r.over());
        r.beginReset(5);
        assert(r.ended(false, true, true) == A::None); // Cleaning up isn't another goal.
        if (rightAway) assert(!r.started(5));
        r.endReset();
        assert(!r.over() && r.justReset(5.3) && !r.justReset(6.1));
        if (!rightAway) assert(!r.started(5.01));
        assert(r.started(rightAway ? 5.2 : 5.6)); // The player's own reset lets go.
    }
    // No button: the game starts the next round.
    { RoundTracker r; r.ended(false, true, false); assert(r.started(8) && !r.over()); }
    // Loading by itself after a goal.
    { RoundTracker r; assert(r.ended(false, true, true) == A::LoadNext); }
    // The shot was already loaded when the explosion came.
    { RoundTracker r; assert(r.ended(true, false, true) == A::ResetShot); }
    // Frozen on a moment with the ball in the goal: resetting would loop.
    { RoundTracker r; assert(r.ended(true, true, true) == A::None); }
    // A normal load doesn't block the button.
    { RoundTracker r; r.beginReset(5); r.started(5); r.endReset(); assert(!r.justReset(5.1) && r.started(5.1)); }
    // Hopping between shots.
    { RoundTracker r; assert(!r.changedShot(3) && !r.changedShot(3) && r.changedShot(4) && !r.changedShot(4) && r.changedShot(0));
      r.leave(); assert(!r.changedShot(7)); }
    // Waiting for the round to start.
    { RoundTracker r; assert(!r.waitForStart(true, 1) && !r.takeWaited());
      assert(r.waitForStart(false, 2) && r.waitForStart(false, 2.1) && !r.waitForStart(true, 2.12) && r.takeWaited() && !r.takeWaited());
      assert(r.waitForStart(false, 2.2) && r.waitForStart(false, 2.4) && !r.waitForStart(false, 2.5)); // Never stuck.
      r.takeWaited(); assert(r.waitForStart(false, 90)); }
    std::cout << "PASS: rounds, goal resets and training shots\n";
}
