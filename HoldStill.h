#pragma once
#include <algorithm>
#include <cmath>

// While frozen, the shot is put back in place every frame, and then the game moves it on until
// it gets drawn. At full speed that is far enough to see it shake. So it is held almost without
// speed, and gets its exact speed back the moment it is played.
namespace HoldStill {
constexpr float Slow = 10.0f; // Less than a millimeter per physics step. The direction stays, for the camera.

template<class V>
V Slowed(V v) {
    const float speed = std::sqrt(v.X * v.X + v.Y * v.Y + v.Z * v.Z);
    if (speed > Slow) {
        v.X *= Slow / speed;
        v.Y *= Slow / speed;
        v.Z *= Slow / speed;
    }
    return v;
}

// Only for on screen. The shot itself never changes.
template<class State>
State Held(State shot) {
    shot.ball.velocity = Slowed(shot.ball.velocity);
    shot.car.actorState.velocity = Slowed(shot.car.actorState.velocity);
    shot.ball.angVelocity.X = shot.ball.angVelocity.Y = shot.ball.angVelocity.Z = 0;
    auto& spin = shot.car.actorState.angVelocity;
    spin.X = spin.Y = spin.Z = 0;
    return shot;
}
}
