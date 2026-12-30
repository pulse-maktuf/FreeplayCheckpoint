#include "HoldButton.h"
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

    const auto share = [](std::vector<int> types, int minutes) { return Share(types, minutes); };
    using V = std::vector<int>;
    assert(share({New, Full}, 15) == V({5, 10}) && share({New, Full}, 25) == V({12, 13}) && share({New, Full}, 40) == V({20, 20}));
    assert(share({New, Inconsistent}, 25) == V({13, 12}) && share({New, Full, Mix}, 25) == V({8, 10, 7}) && share({Full}, 10) == V({10}));
    assert(!Fits({New, Full}, 10) && Fits({Full}, 10) && Fits({New, Mix, Inconsistent}, 10) && Fits({New, Full}, 15));
    for (const int minutes : MINUTES) // Every way to combine them adds up.
        for (int code = 0; code < 256; ++code) {
            V types;
            for (int i = 0, rest = code; i < 4; ++i, rest /= 4) if (!Has(types, rest % 4)) types.push_back(rest % 4);
            if (!Fits(types, minutes)) continue;
            auto several = quick;
            several.type = types[0];
            several.then.assign(types.begin() + 1, types.end());
            several.minutes = minutes;
            const auto plan = Make(several, {5, 5, 5});
            int total = 0;
            for (const auto& step : plan.steps) total += step.minutes;
            assert(total == minutes && plan.steps.size() == types.size() + (Has(types, Full) ? 3 : 0) && plan.steps.size() <= Trainer::MaxSteps);
            assert(plan.name.size() <= Trainer::MaxPlanName);
            Trainer::Data saved;
            saved.quick = several;
            assert(Trainer::Decode(Trainer::Encode(saved)).quick.then == several.then);
        }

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

    // Shots that weren't played in a while.
    const int today = ShotInfo::Today();
    ShotInfo old, recent, unknown;
    old.add(true);
    recent.add(true);
    unknown.add(true);
    assert(old.played == today && !Rested(old));
    old.played = today - RestedAfter;
    recent.played = today - RestedAfter + 1;
    unknown.played = 0; // From before this was written down.
    assert(Rested(old) && !Rested(recent) && !Rested(unknown) && !Rested(ShotInfo{}));
    TagShots::List some, warm;
    some.add({"a", 1, 0}, recent);
    some.add({"a", 2, 1}, old);
    old.played -= 5;
    some.add({"a", 3, 2}, old);
    warm.add({"a", 1, 0}, recent);
    warm.addRested(some, 1);
    assert(warm.shots.size() == 2 && warm.shots[1].key == 3); // The longest ago.
    warm.addRested(some, 5);
    assert(warm.shots.size() == 3);
    some.keep(RestedShots, 0.5);
    assert(some.shots.size() == 2);
    const std::string noDates = "FPCINFO1\n5 3 2 1 Name\nx 0 0 1 2 1 1\tFlick\tNote\nv 2\nd 20000\n6 1 1 1 Other\nd 20001\n";
    assert(ShotInfoStore::WithoutScores(noDates) == "FPCINFO1\n5 0 0 0 Name\nx 0 0 0 0 0 0\tFlick\tNote\nv 2\n6 0 0 0 Other\n");

    // The score of a plan, and which=5.
    Trainer::Data scored;
    scored.plans = {{"P", {{"a.data", 1, 5}}}};
    assert(Trainer::Encode(scored).find("score") == std::string::npos);
    scored.plans[0].score = 57;
    scored.plans[0].steps[0].which = RestedShots;
    const auto kept = Trainer::Decode(Trainer::Encode(scored));
    assert(kept.plans[0].score == 57 && kept.plans[0].steps.size() == 1 && kept.plans[0].steps[0].which == RestedShots);

    // 5 more minutes on the last try, also twice.
    Trainer::Run run;
    run.begin(0, 0);
    run.extend(10, 1, 300);
    assert(run.length(1) == 60); // Only on the last try.
    assert(run.next(50, 1) == Trainer::Run::Time::Left && run.next(70, 1) == Trainer::Run::Time::LastTry);
    run.extend(80, 1, 300);
    assert(!run.isLastTry() && run.length(1) == 380);
    for (int now = 120; now < 380; now += 40) assert(run.next(now, 1) == Trainer::Run::Time::Left);
    assert(run.next(385, 1) == Trainer::Run::Time::LastTry);
    run.extend(390, 1, 300);
    assert(run.length(1) == 690 && run.next(400, 1) == Trainer::Run::Time::Left);
    run.begin(1, 500);
    assert(run.length(1) == 60);

    HoldButton hold;
    assert(!hold.update(true, 0) && !hold.update(true, 0.4) && hold.progress(0.4) < 0); // It was down already.
    hold.update(false, 0.5);
    assert(!hold.update(true, 0.6) && hold.progress(0.7) < 0 && !hold.update(true, 1.0) && hold.progress(1.0) > 0.3f);
    assert(!hold.update(true, 1.4) && hold.update(true, 1.7) && !hold.update(true, 2.0));
    hold.update(false, 2.1);
    hold.update(true, 2.2);
    assert(!hold.update(true, 9.0)); // The game was stuck.

    Trainer::Result result;
    result.add(true);
    assert(result.tries() == 0 && !result.best());
    result.parts = {{"One", 10, 5}, {"Two", 4, 3}, {"Three", 1, 1}};
    result.miss("a", 1, "x");
    result.miss("a", 2, "y");
    result.miss("a", 2, "y");
    result.finish(1);
    assert(result.best()->name == "Two" && result.percent() == 60 && result.misses.size() == 1 && result.misses[0].name == "y");

    std::cout << "quick training tests passed\n";
}
