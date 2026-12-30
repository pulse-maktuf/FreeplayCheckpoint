#undef NDEBUG
#include "../ShotTwins.h"
#include <cassert>
#include <iostream>

struct V { float X = 0, Y = 0, Z = 0; };
struct R { int Pitch = 0, Yaw = 0, Roll = 0; };
struct A { V location, velocity; R rotation; };
struct C { A actorState; float boostAmount = 0; bool hasDodge = false; };
struct S { A ball; C car; };

static S Mirror(S s) { // Like GameState::mirror().
    for (A* a : { &s.ball, &s.car.actorState }) {
        a->location.X *= -1;
        a->velocity.X *= -1;
        a->rotation.Yaw = ((65536 - a->rotation.Yaw) & 65535) - 32768;
        a->rotation.Roll *= -1;
    }
    return s;
}

int main() {
    using namespace ShotTwins;
    S shot;
    shot.ball = { {1000, 2000, 500}, {300, -400, 900}, {} };
    shot.car.actorState = { {700, 1500, 200}, {100, 1200, 400}, {5000, 12000, -7000} };
    const auto with = [&](auto change) { S s = shot; change(s); return Compare(Of(shot), Of(s)); };
    assert(with([](S&) {}) == Same && Compare(Of(shot), Of(Mirror(shot))) == Same && Compare(Of(Mirror(Mirror(shot))), Of(shot)) == Same);
    assert(with([](S& s) { s.car.boostAmount = 1; s.car.hasDodge = true; s.ball.rotation.Yaw = 9000; }) == Same);
    assert(with([](S& s) { s.ball.location.X += 3; s.car.actorState.velocity.Y -= 5; s.car.actorState.rotation.Yaw += 40; }) == Same);
    assert(with([](S& s) { s.ball.velocity.Z += 200; }) == Similar && with([](S& s) { s.car.actorState.rotation.Yaw += 2000; }) == Similar);
    assert(with([](S& s) { s.car.actorState.rotation.Roll += 2000; }) == Similar && with([](S& s) { s.car.actorState.velocity.X *= -1; }) == Similar);
    assert(with([](S& s) { s.ball.location.Z += 50; }) == Different && with([](S& s) { s.car.actorState.location.Y -= 50; }) == Different);
    assert(with([](S& s) { s.ball.location.X *= -1; }) == Different); // Only half mirrored.
    assert(with([](S& s) { s.ball.velocity = {}; s.car.actorState.velocity = {}; s.car.actorState.rotation = {}; }) == Different);
    S full = shot; // Once around is the same way.
    full.car.actorState.rotation.Yaw += 65536;
    assert(Compare(Of(shot), Of(full)) == Same);

    S other = shot, faster = shot;
    other.ball.location.Y = -2000;
    faster.ball.velocity.Z += 200;
    const std::vector<S> list{ other, shot, faster, Mirror(shot), shot };
    std::vector<Setup> setups;
    for (const auto& s : list) setups.push_back(Of(s));
    auto t = Find(setups);
    assert(t[0].match == Different && t[0].other == -1 && !t[0].extra);
    assert(t[1].match == Same && t[1].other == 3 && !t[1].extra);
    assert(t[2].match == Similar && t[2].other == 1 && !t[2].extra);
    assert(t[3].match == Same && t[3].other == 1 && t[3].extra && t[4].other == 1 && t[4].extra);
    t = Find(setups, { false, false, false, true, true }); // Varied copies.
    assert(t[1].match == Similar && t[1].other == 2 && t[3].match == Different && t[4].match == Different);
    assert(Find({}).empty() && FindSame(list, shot) == 1 && FindSame(list, Mirror(other)) == 0 && FindSame(std::vector<S>{ faster }, shot) == -1);

    // The quick way finds the same as comparing all of them.
    std::vector<Setup> many;
    unsigned seed = 7;
    const auto next = [&](int n) { seed = seed * 1103515245u + 12345u; return static_cast<int>((seed >> 16) % n); };
    for (int i = 0; i < 1500; ++i) {
        S s = shot;
        s.ball.location.X = 30.0f * (next(9) - 4);
        s.ball.location.Y = 40.0f * next(4);
        s.car.actorState.location.X = 40.0f * (next(5) - 2);
        s.ball.velocity.X = 100.0f * (next(3) - 1);
        many.push_back(Of(next(2) ? Mirror(s) : s));
    }
    const auto found = Find(many);
    for (int i = 0; i < static_cast<int>(many.size()); ++i) {
        Twin slow;
        for (int k = 0; k < static_cast<int>(many.size()); ++k) {
            const Match m = k == i ? Different : Compare(many[i], many[k]);
            if (m > slow.match) { slow.match = m; slow.other = k; }
            slow.extra = slow.extra || (m == Same && k < i);
        }
        assert(slow.match == found[i].match && slow.other == found[i].other && slow.extra == found[i].extra);
    }
    std::cout << "shot twins ok\n";
}
