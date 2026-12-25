#undef NDEBUG
#include "../BallNudge.h"
#include "../ShotTags.h"
#include <cassert>

struct V { float X, Y, Z; };

int main() {
    using namespace BallNudge;
    // Back and forth in every direction ends where it began, from any place a shot can start:
    // dribbles, touching the car, inside it, on the ground, at walls, in corners and in a goal.
    for (const V start : { V{0, 0, 150}, V{10, 0, 125}, V{0, 60, 93.15f}, V{0, 0, 40}, V{0, 500, 91.25f}, V{4004.75f, 0, 700}, V{-4004.75f, 5028, 93.15f},
            V{0, 0, 1952}, V{0, 5300, 120}, V{3930, 4000, 120} }) {
        for (float yaw = 0; yaw < 6.3f; yaw += 0.3f) {
            for (const Steps by : { Steps{1, 0, 0}, Steps{-1, 0, 0}, Steps{0, 1, 0}, Steps{0, -1, 0}, Steps{0, 0, 1}, Steps{0, 0, -1} }) {
                const Steps back{ -by.right, -by.away, -by.up };
                V ball = start; Steps steps;
                int moved = 0;
                while (moved < 5 && Move(start, ball, steps, std::cos(yaw), std::sin(yaw), by)) moved++;
                for (int i = 0; i < moved; i++) assert(Move(start, ball, steps, std::cos(yaw), std::sin(yaw), back));
                assert(ball.X == start.X && ball.Y == start.Y && ball.Z == start.Z && steps.right == 0 && steps.away == 0 && steps.up == 0);
            }
        }
    }
    const auto can = [](V start, Steps by) { V ball = start; Steps steps; return Move(start, ball, steps, 0, 1, by); };
    assert(can({0, 60, 150}, {1, 0, 0}) && can({0, 60, 150}, {-1, 0, 0}) && can({0, 60, 150}, {0, -1, 0}) && can({0, 60, 150}, {0, 0, -1})); // Next to a car.
    assert(!can({0, 500, 93.15f}, {0, 0, -1}));  // Under the ground.
    assert(!can({-3990, 0, 93}, {1, 0, 0}));      // Through a wall.
    assert(!can({0, 0, 1940}, {0, 0, 1}));       // Through the ceiling.
    assert(!can({-3950, 3950, 93}, {1, 0, 0}));  // Through a corner.
    assert(can({0, 5300, 93}, {0, 1, 0}));       // In a goal it can move.
    { V start{0, 0, 120}, ball = start; Steps steps; assert(Move(start, ball, steps, 0, 1, {0, 0, -1}) && ball.Z == GroundZ); } // Onto the ground.
    const V car{0, 0, 17};
    assert(InsideCar(V{0, 0, 100}, car, 0, 0, 0) && !InsideCar(V{0, 0, 150}, car, 0, 0, 0) && InsideCar(V{140, 0, 40}, car, 0, 0, 0) && !InsideCar(V{0, 140, 40}, car, 0, 0, 0));
    assert(InsideCar(V{0, 140, 40}, car, 0, 1.5708f, 0) && !InsideCar(V{140, 0, 40}, car, 0, 1.5708f, 0)); // The car turned.
    assert(InsideCar(V{0, 0, 150}, car, 1.5708f, 0, 0) && !InsideCar(V{0, 0, 140}, car, 0, 0, 3.1416f) && InsideCar(V{0, 0, -80}, car, 0, 0, 3.1416f)); // Nose up, upside down.
    assert(Speed(V{0, 6000, 0}) == MaxSpeed && Speed(V{0, 0, 0}) == 0);
    assert(Offset(0, "left", "right") == "Not moved" && Offset(-3, "left", "right") == "1.5 m left" && Offset(2, "left", "right") == "1.0 m right");

    using namespace ShotTags;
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
