#include "HoldButton.h"
#include "QuickTraining.h"
#include <cassert>
#include <iostream>

int main() {
    using namespace Practice;
    assert(KindOf(0, 0) == NewShots && KindOf(1, 1) == KnownShots && KindOf(1, 0) == InconsistentShots);
    assert(KindOf(50, 6) == KnownShots && KindOf(50, 5) == InconsistentShots);

    using namespace QuickTraining;
    using V = std::vector<int>;
    const auto shots = [](std::initializer_list<int> skills, int each = 5) {
        Counts c{each, each, each};
        for (int skill : skills) c.skill[skill] = each;
        c.soft = 15;
        return c;
    };
    const auto total = [](const Trainer::Plan& plan) { int n = 0; for (const auto& s : plan.steps) n += s.minutes; return n; };
    const auto rich = shots({Skills::Aerials, Skills::ToNeutral, Skills::Finishes, Skills::Ceiling});
    Trainer::Quick quick;
    quick.packs = {"a.data", "b.data"};
    for (int type = 0; type < TYPES; ++type)
        for (int minutes = Need(type); minutes <= 60; ++minutes)
            for (const auto& counts : {rich, shots({}), shots({Skills::Mustys}), shots({Skills::Finishes}, 2), shots({Skills::Aerials})})
                for (int cap = 0; cap < 3; ++cap) {
                    quick.type = type;
                    quick.minutes = minutes;
                    quick.cap = cap;
                    const auto plan = Make(quick, counts);
                    assert(total(plan) == minutes && plan.steps.size() <= 5 && plan.name.size() <= Trainer::MaxPlanName);
                    int vary = -1;
                    for (const auto& step : plan.steps) {
                        assert(step.minutes >= 1 && (step.listed() || step.pack()) && !step.finisher());
                        if (step.pack()) { assert(type == WarmUp && cap == 2 && &step == &plan.steps.back()); continue; }
                        assert(step.cap == cap || (step.cap == 1 && cap == 2 && step.vary == 0));
                        assert(step.mirror != Trainer::OneSide && (step.mirror == Trainer::BothForSome || step.vary != 0)); // Aerials and finishes: always both sides.
                        if (type != New) { assert(step.vary >= vary); vary = step.vary; }
                        if (step.skills != 0 && step.which == EasyShots && minutes >= 10) assert(step.minutes >= 2); // Long enough for one skill.
                    }
                }
    quick.cap = 2;

    // The full session, step by step.
    const auto make = [&](int type, int minutes, const Counts& counts) { quick.type = type; quick.minutes = minutes; return Make(quick, counts); };
    auto full = make(Full, 25, rich);
    assert(full.steps.size() == 5 && StepName(full.steps[0]) == "Basics: Aerials" && StepName(full.steps[1]) == "Basics: Resets to neutral");
    assert(full.steps[0].minutes == 3 && full.steps[1].minutes == 2 && full.steps[0].tries == 2 && full.steps[0].vary == 0 && full.steps[0].mirror == Trainer::BothForSome && full.steps[0].mode == InOrder);
    assert(full.steps[2].which == EveryShot && full.steps[2].mode == Random && full.steps[2].vary == 0 && full.steps[2].cap == 1 && full.steps[2].skills == 0 && full.steps[3].cap == 2);
    assert(full.steps[3].mode == WeakShots && full.steps[3].skills == 0 && full.steps[3].vary == 0 && full.steps[4].vary == 2 && full.steps[4].mirror == 1 && full.steps[4].mode == Random);
    assert(full.steps[2].minutes == 6 && full.steps[3].minutes == 8 && full.steps[4].minutes == 6);
    auto tomorrow = rich;
    tomorrow.turn = 1;
    assert(StepName(make(Full, 25, tomorrow).steps[1]) == "Basics: Finishes" && StepName(make(Full, 25, tomorrow).steps[0]) == "Basics: Aerials");
    full = make(Full, 40, rich);
    assert(full.steps[0].minutes + full.steps[1].minutes == 5); // Never longer.
    assert(make(Full, 10, rich).steps.size() == 4 && make(Full, 10, rich).steps[0].minutes == 2);
    full = make(Full, 25, shots({Skills::Aerials})); // One skill, and then easy shots for anything.
    assert(StepName(full.steps[0]) == "Basics: Aerials" && full.steps[1].which == EasyShots && full.steps[1].skills == 0 && full.steps[1].minutes == 2);
    assert(make(Full, 25, shots({Skills::Mustys})).steps[0].skills == 0); // No aerials: easy shots of what was picked.
    full = make(Full, 25, shots({})); // Nothing is recognized: the easiest shots.
    assert(full.steps.size() == 4 && full.steps[0].skills == 0 && full.steps[0].which == EasyShots && full.steps[0].tries == 2 && full.steps[1].skills == 0);
    full = make(Full, 25, Counts{5, 5, 5}); // Only hard ones.
    assert(full.steps[0].skills == 0 && full.steps[1].cap == 2);
    quick.mirror = 0;
    for (const auto& step : make(Full, 25, rich).steps) assert(step.mirror == Trainer::OneSide);
    quick.mirror = 1;
    assert(make(Mix, 10, rich).steps[0].mirror == Trainer::RandomSide);
    quick.mirror = -1;
    assert(make(Mix, 10, rich).steps[0].mirror == Trainer::BothOrUsual);

    // The warm-up: 5 minutes of own shots, then the training pack, or own shots with a lower limit.
    auto warm = make(WarmUp, 10, rich);
    assert(warm.steps.size() == 3 && warm.steps[0].minutes == 3 && warm.steps[1].minutes == 2 && warm.steps[2].minutes == 5 && warm.steps[2].code == Trainer::PackCode(PackCode));
    quick.cap = 1;
    warm = make(WarmUp, 10, rich);
    assert(warm.steps.size() == 3 && !warm.steps[2].pack() && warm.steps[2].which == EveryShot && warm.steps[2].mode == WeakShots && warm.steps[2].cap == 1);
    quick.cap = 2;
    assert(make(WarmUp, 15, rich).steps.size() == 4);

    auto fresh = make(New, 15, rich);
    assert(fresh.steps.size() == 2 && fresh.steps[0].which == NewShots && fresh.steps[0].tries == 2 && fresh.steps[1].which == JustTrained && fresh.steps[1].mode == Random);
    auto weak = make(Inconsistent, 15, rich);
    assert(weak.steps.size() == 2 && weak.steps[0].tries == 2 && weak.steps[0].vary == 0 && weak.steps[1].vary == 1 && weak.steps[1].mode == WeakShots);
    quick.type = Inconsistent;
    assert(!CanStart(quick, {5, 0, 5}) && CanStart(quick, {5, 1, 5}));
    quick.type = Mix;
    assert(!CanStart(quick, {}) && CanStart(quick, {0, 0, 5}));

    const auto share = [](std::vector<int> types, int minutes) { return Share(types, minutes); };
    assert(share({New, Full}, 15) == V({5, 10}) && share({New, Full}, 25) == V({13, 12}) && share({New, Full}, 40) == V({20, 20}));
    assert(share({New, Inconsistent}, 25) == V({13, 12}) && share({Full}, 10) == V({10}) && share({Full, WarmUp, Mix}, 25) == V({10, 10, 5}));
    assert(!Fits({New, Full}, 10) && Fits({Full}, 10) && Fits({New, Mix, Inconsistent}, 10) && Fits({New, Full}, 15));
    assert(AtLeast({New, Full}, 10) == 15 && AtLeast({Full}, 10) == 10 && AtLeast({0, 1, 2, 3, 4}, 10) == 40 && AtLeast({Mix}, 25) == 25);
    for (const int minutes : MINUTES) // Every way to combine them adds up.
        for (int mask = 1; mask < 32; ++mask) {
            V types;
            for (int i = 0; i < TYPES; ++i) if (mask & (1 << i)) types.push_back(i);
            do {
                if (!Fits(types, minutes)) continue;
                auto several = quick;
                several.type = types[0];
                several.then.assign(types.begin() + 1, types.end());
                several.minutes = minutes;
                const auto shares = Share(types, minutes);
                if (types.size() > 1) for (std::size_t i = 0; i < types.size(); ++i) assert(shares[i] >= Need(types[i]));
                const auto plan = Make(several, rich);
                assert(total(plan) == minutes && plan.steps.size() <= Trainer::MaxSteps && plan.name.size() <= Trainer::MaxPlanName);
                Trainer::Data saved;
                saved.quick = several;
                saved.quick.every = true;
                saved.plans = {plan};
                const auto back = Trainer::Decode(Trainer::Encode(saved));
                assert(back.quick.then == several.then && back.quick.every && Trainer::Encode(back) == Trainer::Encode(saved));
                assert(back.plans[0].steps.size() == plan.steps.size() && back.plans[0].steps[0].tries == plan.steps[0].tries && back.plans[0].steps[0].skills == plan.steps[0].skills && back.plans[0].steps[0].mirror == plan.steps[0].mirror);
            } while (mask % 7 == 0 && std::next_permutation(types.begin(), types.end()));
        }

    // Which skill a shot is for.
    using namespace Skills;
    const auto of = [](std::vector<std::string> tags, const char* pack = "", const char* block = "") { return Skills::Of(tags, pack, block); };
    assert(of({"Easy", "Air dribble", "Neutral position"}) == Bit(Aerials) && of({"Long air dribble"}) == Bit(Aerials) && of({"Dribble"}) == Bit(Ground));
    assert(of({"Reset to neutral"}) == Bit(ToNeutral) && of({"Neutral to reset"}) == Bit(FlipResets) && of({"Heli reset"}, "Finish 1") == Bit(FlipResets));
    assert(of({"Medium", "Off the wall"}, "Finish 2 - From an air dribble") == (Bit(Finishes) | Bit(Aerials)) && of({}, "ARR", "7. Finishes") == Bit(Finishes));
    assert(of({}, "Maktuf - Airroll medium pack") == Bit(Aerials) && of({"Neutral to ceiling"}) == Bit(Ceiling) && of({"Wave dash"}) == Bit(Dashes) && of({"Pre-flip"}) == 0);
    assert(of({"Backboard read"}) == Bit(Reads) && of({}, "Already good") == 0 && of({}, "Spread") == 0 && Single(Bit(Reads)) == Reads && Single(6) == None && Single(0) == None);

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
    assert(keys(EasyShots) == "2457" && keys(EasyShots, 0.99) == "2457"); // By tag and name of the pack.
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
    data.quick.minutes = 25;
    const auto calm = Make(back.quick, rich);
    for (const auto& part : calm.steps) assert(part.vary == 0 && part.cap == 0);
    quick.type = Mix;
    quick.vary = 1;
    quick.mirror = -1;
    quick.minutes = 10;
    assert(Make(quick, {5, 5, 5}).steps[0].vary == 1 && Make(quick, {5, 5, 5}).steps[0].mirror == Trainer::BothOrUsual);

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
    TagShots::List some;
    some.add({"a", 1, 0}, recent);
    some.add({"a", 2, 1}, old);
    some.add({"a", 3, 2}, old);
    some.keep(RestedShots, 0.5);
    assert(some.shots.size() == 2);

    // Medium with a few hard ones, and the new ones that were just played.
    TagShots::List levels;
    for (std::uint64_t i = 0; i < 30; ++i) {
        ShotInfo info;
        info.tags = i < 10 ? "Easy" : i < 22 ? "Medium" : "Hard";
        levels.add({"a", i, 0}, info);
    }
    auto middle = levels;
    middle.keep(MediumShots, 0.99);
    assert(middle.shots.size() == 15 && middle.shots.front().key == 10 && middle.shots.back().key == 29);
    auto few = levels;
    few.keep(EasyShots, 0, 6);
    assert(few.shots.size() == 6);
    levels.shots.resize(11);
    levels.info.resize(11);
    levels.info[4].add(false);
    middle = levels;
    middle.keep(MediumShots, 0);
    assert(middle.shots.size() == 11); // Too few of them.
    levels.keep(JustTrained, 0);
    assert(levels.shots.size() == 1 && levels.shots[0].key == 4);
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
