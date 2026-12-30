#include <cassert>
#include <cmath>

struct Vector { float X=0, Y=0, Z=0; };
#include "DodgeHistory.h"

struct MockComponentData {
    bool exists = true;
    unsigned long active = 0;
    float time = 0.0f;
    Vector direction{0,0,0};
    Vector torque{0,0,0};
    float airDisableTime = 0.0f;
};
struct MockComponent {
    MockComponentData* data;
    explicit operator bool() const { return data != nullptr && data->exists; }
    unsigned long GetbActive() { return data->active; }
    void SetbActive(unsigned long value) { data->active=value; }
    float GetActivityTime() { return data->time; }
    void SetActivityTime(float t) { data->time=t; }
    Vector GetDodgeDirection() { return data->direction; }
    void SetDodgeDirection(Vector v) { data->direction=v; }
    Vector GetDodgeTorque() { return data->torque; }
    void SetDodgeTorque(Vector v) { data->torque=v; }
    float GetDodgeDisableTimeRemaining() { return data->airDisableTime; }
    void SetDodgeDisableTimeRemaining(float t) { data->airDisableTime=t; }
    // Deliberately no SetActive/Activate2 method: the production helper must
    // never invoke gameplay activation APIs that could reapply an impulse.
};
struct MockCar {
    MockComponentData *dodge, *air, *flip;
    explicit operator bool() const { return dodge!=nullptr; }
    MockComponent GetDodgeComponent() { return {dodge}; }
    MockComponent GetAirControlComponent() { return {air}; }
    MockComponent GetFlipComponent() { return {flip}; }
};
int main() {
    const auto empty = DodgeHistory::Capture(MockCar{nullptr,nullptr,nullptr});
    assert(!empty.valid && !empty.active);
    assert(!DodgeHistory::Restore(MockCar{nullptr,nullptr,nullptr}, empty));
    MockComponentData d, air, flip;
    d.active=1; d.time=0.27f; d.direction={-1,0.4f,0}; d.torque={0,1,1};
    air.airDisableTime=0.34f;
    flip.active=1; flip.time=0.09f;
    MockCar car{&d,&air,&flip};
    auto saved = DodgeHistory::Capture(car);
    assert(saved.valid && saved.active && saved.airControlValid && saved.flipComponentValid);
    assert(std::abs(saved.activityTime-0.27f)<1e-5f);
    d.active=0; d.time=10.0f; d.direction={0,0,0}; d.torque={0,0,0};
    air.airDisableTime=0; flip.active=0; flip.time=4.0f;
    assert(DodgeHistory::Restore(car,saved));
    assert(d.active==1 && d.time==0.27f && d.direction.X==-1 && d.torque.Z==1);
    assert(air.airDisableTime==0.34f && flip.active==1 && flip.time==0.09f);
    // Missing optional components may not be fabricated or dereferenced.
    MockCar noOptional{&d,nullptr,nullptr};
    auto basic = DodgeHistory::Capture(noOptional);
    assert(basic.valid && !basic.airControlValid && !basic.flipComponentValid);
    assert(DodgeHistory::Restore(noOptional,saved));
    // Real flips, as the game gave them: forward and right, and forward and left.
    DodgeHistoryState right{}, left{};
    right.valid = left.valid = right.active = left.active = true;
    right.activityTime = left.activityTime = 0.3f;
    right.direction = {0.70710677f, 0.70710677f, 0}; right.torque = {-184, 158, 0};
    left.direction = {0.70710677f, -0.70710677f, 0}; left.torque = {184, 158, 0};
    const auto same = [](const DodgeHistoryState& a, const DodgeHistoryState& b) {
        return a.valid==b.valid && a.active==b.active && a.activityTime==b.activityTime &&
            a.direction.X==b.direction.X && a.direction.Y==b.direction.Y && a.direction.Z==b.direction.Z &&
            a.torque.X==b.torque.X && a.torque.Y==b.torque.Y && a.torque.Z==b.torque.Z;
    };
    assert(same(DodgeHistory::Mirror(right), left) && same(DodgeHistory::Mirror(left), right));
    // Straight ahead is the same on both sides, and nothing stays nothing.
    DodgeHistoryState ahead{}; ahead.valid = true; ahead.direction = {1,0,0}; ahead.torque = {0,224,0};
    assert(same(DodgeHistory::Mirror(ahead), ahead) && !std::signbit(DodgeHistory::Mirror(ahead).torque.X));
    assert(!DodgeHistory::Mirror(DodgeHistoryState{}).valid);
    // Missing dodge component must not be 'restored' from stale history.
    d.exists=false;
    assert(!DodgeHistory::Capture(car).valid);
    assert(!DodgeHistory::Restore(car,saved));
}
