#include <cassert>
#include <iostream>
#include "../PlanTrip.h"
#include "../Trainer.h"
#include "../SharedKeys.h"
int main() {
    using P = PlanTrip::Place;
    using R = PlanTrip::Result;
    { PlanTrip t; assert(!t.active()); t.start(P::Pack, false, 0);
      assert(t.check(false, true, 1) == R::Waiting);            // Still in Freeplay.
      t.left(); assert(t.check(false, true, 2) == R::Waiting);  // Last frame of the old place.
      t.left(); assert(t.check(true, false, 9) == R::Waiting && t.check(true, false, 10.1) == R::Arrived); }
    { PlanTrip t; t.start(P::Pack, false, 0); assert(t.check(false, true, 26) == R::Failed); }
    { PlanTrip t; t.start(P::Pack, true, 0); assert(t.check(false, false, 300) == R::Waiting); } // Slow computer.
    { PlanTrip t; t.start(P::Freeplay, false, 0); t.left(); t.check(true, false, 5);
      assert(t.check(true, false, 9) == R::Elsewhere); }
    { PlanTrip t; t.start(P::Pack, false, 0); t.left(); t.check(true, false, 1); t.left(); // From pack to pack.
      assert(t.check(true, false, 8) == R::Waiting && t.check(true, false, 9) == R::Arrived); }

    using namespace Trainer;
    assert(PackCode("ea84-ED56-a847-4B8E") == "EA84-ED56-A847-4B8E");
    assert(PackCode(" Code: EA84-ED56-A847-4B8E !") == "EA84-ED56-A847-4B8E");
    assert(PackCode("EA84ED56A8474B8E") == "EA84-ED56-A847-4B8E");
    for (const char* bad : {"", "EA84-ED56-A847", "EA84-ED56-A847-4B8G", "EA84-ED56-A847-4B8E1", "quit; EA84"}) assert(PackCode(bad).empty());

    Data d;
    d.plans.push_back({"Mix", {{"a.data", 2, 5}, {"", 1, 7, "EA84-ED56-A847-4B8E", "Air dribbles; quit"}, {"", 1, 3}}});
    const auto back = Decode(Encode(d)).plans.at(0).steps;
    assert(back.size() == 3 && back[1].pack() && !back[1].finisher() && back[1].minutes == 7 && back[1].title == "Air dribbles; quit");
    assert(back[2].finisher() && !back[2].pack() && !back[0].pack() && back[0].preset == "a.data");
    // Only a real code may get to the game.
    assert(Decode("FPCTRAIN1\nplan x\npack 5 a;quit b\nstep 1 5 b.data\n").plans.at(0).steps.size() == 1);

    { Data x; x.plans.push_back({"L", {{"a.data", 1, 5}, {"b.data", 1, 5}, {"c.data", 1, 5}}});
      x.plans[0].steps[1].learn = 4; x.plans[0].steps[2].learn = 0;
      const auto y = Decode(Encode(x)).plans.at(0).steps;
      assert(y[0].learn == -1 && y[1].learn == 4 && y[2].learn == 0);
      const auto z = Decode("FPCTRAIN1\nplan x\nstep 1 5 a.data\nstep 9 5 bad\nlearn 3\nplan y\nlearn 3\nstep 1 5 b.data\nlearn 99\n").plans;
      assert(z[0].steps[0].learn == -1 && z[1].steps[0].learn == 10); }
    { // Randomly mirroring only some steps.
      Data x; x.plans.push_back({"m", {{"a.data", 1, 5}, {"b.data", 2, 5}, {"c.data", 2, 5}}});
      x.plans[0].steps[1].learn = 4; x.plans[0].steps[1].mirror = 1; x.plans[0].steps[2].mirror = 0;
      const auto y = Decode(Encode(x)).plans[0].steps;
      assert(y[0].mirror == -1 && y[1].mirror == 1 && y[1].learn == 4 && y[2].mirror == 0);
      assert(Decode("FPCTRAIN1\nplan x\nmirror 1\nstep 1 5 a.data\n").plans[0].steps[0].mirror == -1); }
    { Run r; r.begin(0, 100); assert(r.playedAt(110) == 10 && r.playedAt(500) == 60 && r.played() == 0); r.pause(); assert(r.playedAt(200) == 0); }
    { Run r; r.begin(1, 0); assert(r.next(30, 1) == Run::Time::Left && r.next(70, 1) == Run::Time::LastTry && r.next(75, 1) == Run::Time::Up);
      r.begin(2, 80); assert(r.next(81, 1) == Run::Time::Left); }
    { // The pause menu of the game.
      Run r; r.begin(0, 0); r.freeze(10); assert(r.playedAt(500) == 10 && r.running()); r.thaw(500); assert(r.playedAt(505) == 15);
      r.freeze(505); assert(!r.finished(900, 1)); r.begin(1, 950); assert(r.playedAt(990) == 0); r.thaw(1000); assert(r.playedAt(1007) == 7);
      r.freeze(1010); r.pause(); r.thaw(1100); r.resume(1200); assert(r.playedAt(1201) == 11);
      Run idle; idle.freeze(5); idle.thaw(9); idle.begin(0, 20); assert(idle.playedAt(25) == 5); }
    { Run r; r.begin(1, 0); r.next(30, 5); r.pause(); assert(!r.running() && r.paused() && r.step() == 1 && r.next(60, 5) == Run::Time::Left);
      r.resume(1000); r.next(1010, 5); assert(r.running() && r.played() == 40); r.pause(); r.stop(); assert(!r.paused()); r.pause(); assert(!r.paused()); }

    assert(SharedKeys::Free("") && SharedKeys::Free("default_left") && SharedKeys::Free("default_up; cpt_mirror_state"));
    assert(!SharedKeys::Free("toggle jump 1 0") && !SharedKeys::Free("default_left;other"));
    std::cout << "PASS: plan trip\n";
}
