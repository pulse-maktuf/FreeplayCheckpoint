#include "QuickTraining.h"
#include <cassert>
#include <iostream>

int main() {
    using namespace Practice;
    assert(KindOf(0, 0) == NewShots && KindOf(1, 1) == KnownShots && KindOf(1, 0) == InconsistentShots);
    assert(KindOf(50, 6) == KnownShots && KindOf(50, 5) == InconsistentShots);

    using namespace QuickTraining;
    Trainer::Quick quick;
    quick.packs = {"a.data", "b.data"};
    for (int type = 0; type < TYPES; ++type)
        for (int minutes = 1; minutes <= 60; ++minutes)
            for (int kinds = 1; kinds < 8; ++kinds) {
                quick.type = type;
                quick.minutes = minutes;
                Counts counts;
                counts.fresh = kinds & 1 ? 5 : 0;
                counts.inconsistent = kinds & 2 ? 5 : 0;
                counts.known = kinds & 4 ? 5 : 0;
                const auto plan = Make(quick, counts);
                int total = 0, vary = -1;
                for (const auto& step : plan.steps) {
                    total += step.minutes;
                    assert(step.minutes >= 1 && step.listed() && step.vary >= vary);
                    vary = step.vary;
                }
                assert(plan.steps.size() == (type == Full ? 4u : 1u));
                if (minutes >= 10) assert(total == minutes);
            }
    assert(!CanStart(Inconsistent, {5, 0, 5}) && CanStart(New, {0, 0, 5}) && !CanStart(Mix, {}));
    assert(Suggested({5, 0, 0}) == New && Suggested({5, 1, 0}) == Full);

    TagShots::List all;
    auto add = [&](const char* preset, std::uint64_t key, const char* tags, int tries, int goals) {
        ShotInfo info;
        info.tags = tags;
        for (int i = 0; i < tries; ++i) info.add(i < goals);
        all.add({preset, key, 0}, info);
    };
    add("x.data", 1, "Hard", 0, 0);
    add("x.data", 2, "Easy", 0, 0);
    add("x.data", 3, "", 10, 9);
    add("x.data", 4, "Easy", 10, 2);
    add("Basics.data", 5, "", 3, 0);
    add("Expert.data", 6, "", 1, 0);
    add("Expert.data", 7, "Easy", 1, 1);
    auto keys = [&](Which which, double random = 0) {
        auto list = all;
        list.keep(which, random);
        std::string text;
        for (const auto& shot : list.shots) text += std::to_string(shot.key);
        return text;
    };
    assert(keys(EveryShot) == "1234567");
    assert(keys(NewShots) == "21"); // Easy ones first.
    assert(keys(InconsistentShots) == "456");
    assert(keys(KnownShots) == "37");
    assert(keys(EasyShots) == "23457" && keys(EasyShots, 0.99) == "23457"); // By tag, name of the pack, and goals.
    all.info[0].add(true);
    for (int i = 0; i < 2; ++i) all.info[1].add(true);
    assert(keys(NewShots) == "25716"); // None are new, so the ones trained least.
    TagShots::List many;
    for (std::uint64_t i = 0; i < 90; ++i) many.add({"a", i, 0}, {});
    auto low = many, high = many;
    low.keep(EasyShots, 0);
    high.keep(EasyShots, 0.999);
    assert(low.shots.size() == TagShots::List::WarmUp && high.shots.size() == low.shots.size() && high.shots.back().key == 29);
    TagShots::List none;
    none.keep(NewShots, 0.5);
    none.keep(EasyShots, 0.5);
    assert(none.empty());

    Trainer::Step step;
    step.preset = "Air dribbles.data";
    assert(!step.listed() && StepName(step) == "Air dribbles");
    step.which = NewShots;
    assert(step.listed() && StepName(step) == "New shots: Air dribbles");
    step.preset.clear();
    step.packs = {"a.data", "b.data"};
    step.tags = "Hard";
    assert(StepName(step) == "New shots: 2 shot packs (Hard shots)" && !step.finisher());
    step.which = EveryShot;
    step.mode = Random;
    assert(StepName(step) == "Random shots: 2 shot packs (Hard shots)");
    step = {};
    step.preset = "a.data";
    step.cap = 1;
    assert(step.listed() && StepName(step) == "a, up to medium");
    Trainer::Data data;
    data.plans = {{"Plan", {step}}};
    data.quick = quick;
    data.quick.type = Full;
    data.quick.cap = 0;
    data.quick.vary = 0;
    data.quick.mirror = 1;
    const auto text = Trainer::Encode(data);
    const auto back = Trainer::Decode(text);
    assert(Trainer::Encode(back) == text && back.plans[0].steps[0].cap == 1 && back.quick.cap == 0 && back.quick.vary == 0 && back.quick.mirror == 1);
    const auto calm = Make(back.quick, {5, 5, 5});
    for (const auto& part : calm.steps) assert(part.vary == 0 && part.cap == 0);
    quick.type = Mix;
    quick.vary = 1;
    quick.mirror = -1;
    assert(Make(quick, {5, 5, 5}).steps[0].vary == 1 && Make(quick, {5, 5, 5}).steps[0].mirror == -1);

    std::cout << "quick training tests passed\n";
}
