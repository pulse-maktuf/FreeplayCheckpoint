#include <fstream>
#include <filesystem>
#undef NDEBUG
#include "../BallNudge.h"
#include "../ShotTags.h"
#include <cassert>

struct V { float X, Y, Z; };

int main() {
    using namespace BallNudge;
    // Back and forth in every direction ends where it began, from any place a shot can start:
    // dribbles, touching the car, inside it, on the ground, at walls, in corners and in a goal.
    const V cars[] = { V{0, 0, 17}, V{0, 40, 700}, V{4079, 1000, 600}, V{0, 5300, 17} };
    for (const V start : { V{0, 0, 150}, V{10, 0, 125}, V{0, 60, 93.15f}, V{0, 0, 40}, V{0, 500, 91.25f}, V{4004.75f, 0, 700}, V{-4004.75f, 5028, 93.15f},
            V{0, 0, 1952}, V{0, 5300, 120}, V{3930, 4000, 120} }) for (const V& startCar : cars) for (const What what : { Ball, Car, Both }) {
        for (float yaw = 0; yaw < 6.3f; yaw += 0.3f) {
            for (const Steps by : { Steps{1, 0, 0}, Steps{-1, 0, 0}, Steps{0, 1, 0}, Steps{0, -1, 0}, Steps{0, 0, 1}, Steps{0, 0, -1} }) {
                const Steps back{ -by.right, -by.away, -by.up };
                V ball = start, car = startCar; Moves moves;
                const auto go = [&](const Steps& s) { return Move(start, startCar, CarGroundZ, ball, car, moves, std::cos(yaw), std::sin(yaw), what, s); };
                int moved = 0;
                while (moved < 5 && go(by)) {
                    moved++;
                    const float gapZ = ball.Z - car.Z - (start.Z - startCar.Z), gapX = ball.X - car.X - (start.X - startCar.X);
                    assert(what != Both || (std::fabs(gapZ) < 0.01f && std::fabs(gapX) < 0.01f)); // Attached.
                    assert(what != Ball || (car.X == startCar.X && car.Y == startCar.Y && car.Z == startCar.Z));
                    assert(what != Car || (ball.X == start.X && ball.Y == start.Y && ball.Z == start.Z));
                }
                for (int i = 0; i < moved; i++) assert(go(back));
                assert(ball.X == start.X && ball.Y == start.Y && ball.Z == start.Z && car.X == startCar.X && car.Y == startCar.Y && car.Z == startCar.Z);
                assert(Size(moves.of[what]) == 0);
            }
        }
    }
    const V away{0, -2000, 17};
    const auto can = [&](V start, Steps by) { V ball = start, car = away; Moves moves; return Move(start, away, CarGroundZ, ball, car, moves, 0, 1, Ball, by); };
    assert(can({0, 60, 150}, {1, 0, 0}) && can({0, 60, 150}, {-1, 0, 0}) && can({0, 60, 150}, {0, -1, 0}) && can({0, 60, 150}, {0, 0, -1})); // Next to a car.
    assert(!can({0, 500, 93.15f}, {0, 0, -1}));  // Under the ground.
    assert(!can({-3990, 0, 93}, {1, 0, 0}));      // Through a wall.
    assert(!can({0, 0, 1940}, {0, 0, 1}));       // Through the ceiling.
    assert(!can({-3950, 3950, 93}, {1, 0, 0}));  // Through a corner.
    assert(can({0, 5300, 93}, {0, 1, 0}));       // In a goal it can move.
    {
        const V start{0, 0, 120}, startCar{0, -500, 300}; V ball = start, car = startCar; Moves moves;
        const auto go = [&](What what, float up) { return Move(start, startCar, CarGroundZ, ball, car, moves, 0, 1, what, {0, 0, up}); };
        assert(go(Both, -1) && std::fabs(ball.Z - GroundZ) < 0.01f && std::fabs(car.Z - 273.15f) < 0.01f); // Onto the ground, attached.
        assert(!go(Both, -1) && !go(Ball, -1) && go(Car, -1) && std::fabs(car.Z - 223.15f) < 0.01f);
        assert(go(Car, 1) && go(Both, 1) && ball.Z == 120 && car.Z == 300);
        for (int i = 0; i < 20; i++) go(Car, -1);
        assert(std::fabs(car.Z - CarGroundZ) < 0.01f && ball.Z == 120);
    }
    assert(CarGround(0, 0) == CarGroundZ && CarGround(-1.5708f, 0) > 70 && CarGround(1.5708f, 0) > 44 && CarGround(0, 3.1416f) > 38); // Nose down, up, on the roof.
    const V car{0, 0, 17};
    assert(InsideCar(V{0, 0, 100}, car, 0, 0, 0) && !InsideCar(V{0, 0, 150}, car, 0, 0, 0) && InsideCar(V{140, 0, 40}, car, 0, 0, 0) && !InsideCar(V{0, 140, 40}, car, 0, 0, 0));
    assert(InsideCar(V{0, 140, 40}, car, 0, 1.5708f, 0) && !InsideCar(V{140, 0, 40}, car, 0, 1.5708f, 0)); // The car turned.
    assert(InsideCar(V{0, 0, 150}, car, 1.5708f, 0, 0) && !InsideCar(V{0, 0, 140}, car, 0, 0, 3.1416f) && InsideCar(V{0, 0, -80}, car, 0, 0, 3.1416f)); // Nose up, upside down.
    assert(Speed(V{0, 6000, 0}) == MaxSpeed && Speed(V{0, 0, 0}) == 0);
    assert(Offset(0, "left", "right") == "Not moved" && Offset(-3, "left", "right") == "1.5 m left" && Offset(2, "left", "right") == "1.0 m right" && Offset(-0.54f, "down", "up") == "0.3 m down");

    // Turning. Seen from above with X ahead, Y is to the right.
    struct Rot { int Pitch, Yaw, Roll; };
    struct Actor { V velocity, angVelocity; Rot rotation; };
    const Actor start{ V{1000, 0, 300}, V{0, 2, 1}, Rot{5000, 32000, -700} };
    Actor a = start;
    TurnInPlace(a, start, 9);
    assert(std::fabs(a.velocity.X) < 0.01f && std::fabs(a.velocity.Y - 1000) < 0.01f && a.velocity.Z == 300 && std::fabs(a.angVelocity.X + 2) < 0.001f && a.angVelocity.Z == 1);
    assert(a.rotation.Yaw == 32000 + 16384 - 65536 && a.rotation.Pitch == 5000 && a.rotation.Roll == -700);
    for (int steps : { 0, FullTurn, -FullTurn }) {
        TurnInPlace(a, start, steps);
        assert(a.velocity.X == 1000 && a.velocity.Y == 0 && a.rotation.Yaw == 32000);
    }
    const V around = TurnedAround(V{100, 0, 50}, V{0, 0, 0}, 9), same = TurnedAround(V{123.4f, 5, 6}, V{7, 8, 0}, 0);
    assert(std::fabs(around.X) < 0.01f && std::fabs(around.Y - 100) < 0.01f && around.Z == 50 && same.X == 123.4f && same.Y == 5);
    assert(Wrapped(18) == 18 && Wrapped(19) == -17 && Wrapped(-18) == 18 && Wrapped(36) == 0 && Wrapped(-5) == -5);
    assert(Angle(0) == "Not turned" && Angle(-2) == "20 degrees left" && Angle(18) == "180 degrees right");

    using namespace ShotTags;
    {
        const auto folder = std::filesystem::temp_directory_path() / "known_tags_test";
        std::filesystem::remove_all(folder);
        std::filesystem::create_directories(folder);
        const auto file = folder / "tags.txt";
        List k = ReadKnown(file);
        assert(k.size() == 34 && k.front() == "Fast aerial" && k.back() == "Finish");
        for (const auto& tag : k) assert(Clean(tag) == tag && Find(k, tag) == static_cast<std::size_t>(&tag - k.data())); // None twice.
        PlaceKnown(k, "clear", "Fast aerial");
        assert(k.size() == 34 && k[0] == "Clear" && k[1] == "Fast aerial");
        PlaceKnown(k, "Clear", "Clear");
        PlaceKnown(k, "Clear", "gone");
        assert(k.back() == "Clear");
        PlaceKnown(k, "Mine", "Stall");
        assert(k.size() == 35 && Find(k, "Mine") + 1 == Find(k, "Stall"));
        assert(WriteKnown(file, k) && ReadKnown(file) == k && WriteKnown(file, {}) && ReadKnown(file).empty()); // All deleted stays that way.
        assert(Clean("  a, b ") == "a  b" && Clean("easy").empty() && Clean(" ").empty() && Clean(std::string(50, 'x')).size() == MaxTag);
        assert(Clean(std::string(29, 'x') + "\xC3\xA9") == std::string(29, 'x'));
        std::filesystem::remove_all(folder);
    }
    assert(Join(Split(" flick ,, Easy,FLICK ")) == "flick, Easy");
    List tags = Split("flick, easy");
    assert(DifficultyOf(tags) == 0);
    Add(tags, "Hard");
    assert(Join(tags) == "Hard, flick" && DifficultyOf(tags) == 2);
    Add(tags, "Flick");
    assert(tags.size() == 2);
    Remove(tags, "HARD");
    assert(Join(tags) == "flick" && DifficultyOf(tags) == -1);
    // A group shares "a". Swapping it for "Medium" leaves "mine" alone and replaces the old difficulty.
    assert(Join(Change(Split("Easy, a, mine"), Split("a"), Split("Medium"))) == "Medium, mine");
    assert(Join(Change(Split("a, mine"), Split("a"), Split("a"))) == "a, mine");
    std::string all;
    for (const char* tag : Common) { assert(!Has(Split(all), tag)); all += std::string(tag) + ","; }
    auto none = [](const std::string&) { return false; };
    assert(NextName("Flick", none) == "Flick 2" && NextName("Flick 2", [](const std::string& s) { return s == "Flick 2"; }) == "Flick 3");
    assert(NextName("Goal 2024", none) == "Goal 2024 2");
}
