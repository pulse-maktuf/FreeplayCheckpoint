#undef NDEBUG
#include "../HoldStill.h"
#include <cassert>

struct V { float X, Y, Z; };
struct Actor { V location, velocity, angVelocity; };
struct Car { Actor actorState; float boostAmount; bool hasDodge; };
struct State { Actor ball; Car car; };

static bool same(const V& a, const V& b) { return a.X == b.X && a.Y == b.Y && a.Z == b.Z; }
static bool same(const Actor& a, const Actor& b) { return same(a.location, b.location) && same(a.velocity, b.velocity) && same(a.angVelocity, b.angVelocity); }
static bool same(const State& a, const State& b) { return same(a.ball, b.ball) && same(a.car.actorState, b.car.actorState); }
static void step(Actor& a) {
    a.velocity.Z -= 650.0f / 120;
    a.location.X += a.velocity.X / 120; a.location.Y += a.velocity.Y / 120; a.location.Z += a.velocity.Z / 120;
}
static void step(State& s) { step(s.ball); step(s.car.actorState); }
static float apart(const V& a, const V& b) { return std::sqrt((a.X - b.X) * (a.X - b.X) + (a.Y - b.Y) * (a.Y - b.Y) + (a.Z - b.Z) * (a.Z - b.Z)); }

int main() {
    const State shot{ {{0, 1000, 800}, {900, 2600, 700}, {1, 2, 3}}, {{{0, 0, 600}, {300, 1900, 400}, {4, -2, 1}}, 0.4f, true} };
    for (int perFrame : {1, 2, 4}) { // Physics steps in a frame at 120, 60 and 30 frames per second.
        State old = shot, game = shot;
        float before = 0, now = 0;
        for (int frame = 0; frame < 50; frame++) {
            old = shot;
            game = HoldStill::Held(shot);
            assert(same(game.ball.location, shot.ball.location) && same(game.car.actorState.location, shot.car.actorState.location) && game.car.hasDodge);
            for (int i = 0; i < perFrame; i++) { step(old); step(game); }
            before = std::max({before, apart(old.ball.location, shot.ball.location), apart(old.car.actorState.location, shot.car.actorState.location)});
            now = std::max({now, apart(game.ball.location, shot.ball.location), apart(game.car.actorState.location, shot.car.actorState.location)});
        }
        assert(before > 20 * perFrame && now < 0.1f * perFrame * perFrame + 0.1f); // From 20 cm to a millimeter per step.
        // Played: it was already a frame on its way, and now starts where it was saved. The same flight, just from its first moment.
        game = shot;
        for (int i = 0; i < perFrame; i++) step(game);
        for (int i = 0; i < 240; i++) { assert(same(old, game)); step(old); step(game); }
    }
    const V still{0, 0, 0}, slow{3, 4, 0};
    assert(same(HoldStill::Slowed(still), still) && same(HoldStill::Slowed(slow), slow));
    const V fast = HoldStill::Slowed(V{0, -2300, 0});
    assert(fast.X == 0 && std::fabs(fast.Y + HoldStill::Slow) < 0.001f && fast.Z == 0);
}
