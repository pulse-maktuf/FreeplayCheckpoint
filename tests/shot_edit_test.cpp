#undef NDEBUG
#include "../BallNudge.h"
#include "../ShotTags.h"
#include <cassert>

struct V { float X, Y, Z; };

int main() {
    using namespace BallNudge;
    const V car{0, 0, 17}, ball{0, 500, 93.15f};
    assert(Allowed(ball, V{50, 500, 93.15f}, car));
    assert(!Allowed(ball, V{0, 500, 43}, car));                 // Under the ground.
    assert(!Allowed(V{3990, 0, 93}, V{4040, 0, 93}, car));      // Through a wall.
    assert(!Allowed(V{0, 0, 1940}, V{0, 0, 1990}, car));        // Through the ceiling.
    assert(!Allowed(V{3950, 3950, 93}, V{4000, 3950, 93}, car)); // Through a corner.
    assert(Allowed(V{0, 5300, 93}, V{0, 5350, 93}, car));       // In a goal it can move.
    assert(!Allowed(V{0, 150, 93}, V{0, 90, 93}, car));         // Into the car.
    assert(Allowed(V{0, 60, 93}, V{0, 100, 93}, car));          // Back out of the car.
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
