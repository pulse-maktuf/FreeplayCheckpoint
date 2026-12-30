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
    // The wait after a goal.
    { NextTryTimer t; assert(!t.waiting() && !t.due(100));
      t.wait(10, 2); assert(t.waiting() && !t.due(11.9) && t.due(12) && !t.waiting() && !t.due(13)); // Loads once.
      t.wait(10, 2); t.wait(10.2, 2); assert(!t.due(12.1) && t.due(12.3)); // Counts from the explosion.
      t.wait(10, 2); t.paused(60); assert(!t.due(71) && t.due(72)); // The pause menu doesn't use it up.
      t.wait(10, 4); t.cancel(); assert(!t.waiting() && !t.due(20)); // The player loaded something first.
      RoundTracker r; r.ended(false, true, true); t.wait(10, 4);
      const bool waiting = t.waiting() && r.over(); // The game starts over before the 4 seconds are up.
      assert(waiting && r.started(13)); t.wait(13, 0.05); assert(t.due(13.1)); }
    std::cout << "PASS: rounds, goal resets and training shots\n";
}
