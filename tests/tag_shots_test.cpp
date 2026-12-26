#include "TagShots.h"
#include <cassert>
#include <iostream>

int main() {
    using ShotTags::Split;
    auto match = [](const char* shot, const char* wanted, bool all = false) { return TagShots::Match(Split(shot), Split(wanted), all); };
    assert(match("Flick, Hard", "flick"));
    assert(!match("Flick", "") && !match("", "Flick"));
    assert(match("Hard, Wall", "Hard, Flick, Wall") && !match("Easy, Wall", "Hard, Flick, Wall"));
    assert(!match("Hard, Wall", "Hard, Flick, Wall", true) && match("Hard, Wall, Flick", "Hard, Flick, Wall", true));
    assert(match("Easy", "Easy, Medium") && match("Medium", "Easy, Medium", true) && !match("Hard", "Easy, Medium"));
    assert(TagShots::Text("Hard, Flick, Wall", false) == "Hard: Flick or Wall");
    assert(TagShots::Text("Flick, Wall", true) == "Flick + Wall" && TagShots::Text("Easy, Medium", true) == "Easy or Medium shots");

    TagShots::List list;
    list.next(Practice::Random, 0.5, 0); // Nothing to pick is fine.
    for (std::uint64_t i = 0; i < 4; ++i) list.add({i < 2 ? "a" : "b", i, 0}, {});
    list.next(Practice::InOrder, 0, 0);
    assert(list.at == 0);
    list.fresh = false;
    for (std::size_t want : {1, 2, 3, 0}) { list.next(Practice::InOrder, 0, 0); assert(list.at == want); }
    list.step(-1); assert(list.at == 3);
    list.step(1); assert(list.at == 0);
    for (double r = 0; r < 1; r += 0.01) { const auto was = list.at; list.next(Practice::Random, r, 0); assert(list.at != was && list.at < 4); }
    list.fresh = true;
    list.next(Practice::Random, 0.999, 0); assert(list.at == 3);
    list.played("b", 3, true); assert(list.info[3].goals == 1 && list.learned(1) == 1);
    list.at = 3; list.remove(1); assert(list.at == 2 && list.shots[2].key == 3);
    list.remove(2); assert(list.at == 0);
    list.remove(0); list.next(Practice::WeakShots, 0.5, 0); assert(list.at == 0);
    list.remove(0); assert(list.empty());
    std::cout << "tag shots tests passed\n";
}
