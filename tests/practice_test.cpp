#undef NDEBUG
#include "Practice.h"
#include "FlipStatus.h"
#include "PresetPack.h"
#include "ShotPacks.h"
#include "Trainer.h"
#include "Variation.h"
#include <cmath>
#include <cassert>
#include <iostream>

struct State {
    int value;
    void write(std::ostream& out) const { out.write(reinterpret_cast<const char*>(&value), sizeof(value)); }
};

int main() {
    if (FlipStatus::Label(false, 0.3f, 1.2f) != "No flip" || FlipStatus::Label(true, -1.0f, 1.2f) != "Flip" ||
        FlipStatus::Label(true, 0.4f, 1.2f) != "Flip 0.8 s" || FlipStatus::Label(true, 1.3f, 1.2f) != "Flip 0.0 s") {
        return 1;
    }
    using namespace Practice;
    // Tries.
    Attempt a;
    assert(a.finish(5) == Attempt::Result::None);
    a.start(7, 10); assert(a.active() && a.finish(10.5) == Attempt::Result::None && !a.active());
    a.start(7, 10); assert(a.finish(12) == Attempt::Result::Miss && a.finish(13) == Attempt::Result::None);
    a.start(7, 10); a.goal(10.4); a.goal(15);
    assert(a.elapsed(20) > 0.39 && a.elapsed(20) < 0.41 && a.finish(20) == Attempt::Result::Goal);
    a.start(7, 10); a.goal(11); a.start(8, 20); assert(!a.scored() && a.id() == 8);
    a.start(9, 20); a.paused(5); a.goal(27); a.paused(50); assert(a.elapsed(99) == 2); a.start(8, 20);
    a.cancel(); a.goal(21); assert(a.finish(30) == Attempt::Result::None);

    // Which shot comes next.
    std::vector<ShotInfo> shots(4);
    assert(Pick(SameShot, 2, shots, 0.5) == 2 && Pick(InOrder, 2, shots, 0) == 3 && Pick(InOrder, 3, shots, 0) == 0);
    assert(Pick(Random, 0, {ShotInfo{}}, 0.9) == 0);
    for (int i = 0; i < 10; ++i) { shots[1].add(true); shots[2].add(false); }
    int hits[4]{};
    for (int i = 0; i < 10000; ++i) {
        const std::size_t r = Pick(Random, 1, shots, i / 10000.0);
        assert(r < 4 && r != 1);
        ++hits[Pick(WeakShots, 0, shots, i / 10000.0)];
    }
    assert(hits[0] == 0 && hits[1] > 0 && hits[2] > hits[3] && hits[3] > hits[1]);
    for (int i = 0; i < 10; ++i) shots[2].add(true); // Learned it.
    assert(Weight(shots[2]) == 0.1 && shots[2].tries == 20 && shots[2].goals == 10);

    // Names and scores survive saving, reordering and outside changes.
    const auto dir = std::filesystem::temp_directory_path() / "fpc_practice_test";
    std::filesystem::create_directories(dir);
    const auto preset = dir / "a.data";
    std::vector<State> states{{1}, {2}, {2}, {3}};
    std::vector<ShotInfo> info(4);
    info[0].name = "  Double tap\nleft ";
    info[1].name = "first twin"; info[2].name = "second twin"; info[2].add(true);
    assert(ShotInfoStore::Save(preset, states, info));
    auto loaded = ShotInfoStore::Load(preset, states);
    assert(loaded[0].name == "Double tap left" && loaded[1].name == "first twin" && loaded[2].name == "second twin");
    assert(loaded[2].tries == 1 && loaded[2].goals == 1 && loaded[2].recent == 1 && loaded[3].empty());
    assert(loaded[0].id != loaded[1].id && loaded[0].id != info[0].id);
    loaded = ShotInfoStore::Load(preset, std::vector<State>{{9}, {2}, {1}});
    assert(loaded[0].empty() && loaded[1].name == "first twin" && loaded[2].name == "Double tap left");
    std::ofstream(ShotInfoStore::SidecarPath(preset)) << "FPCINFO1\ngarbage\n1 2 9 0 x\n1 -1 -1 0 y\n";
    for (const auto& i : ShotInfoStore::Load(preset, states)) assert(i.empty());
    assert(ShotInfoStore::Save(preset, states, std::vector<ShotInfo>(4)));
    assert(!std::filesystem::exists(ShotInfoStore::SidecarPath(preset)));
    assert(ShotInfoStore::CleanName(std::string(59, 'a') + "\xC3\xA9") == std::string(59, 'a'));

    // Packs.
    const auto pack = dir / "p.fpc";
    std::vector<PresetPack::File> files{{"a.data", std::string("\0\1\"x", 4)}, {"empty.info", ""}}, back;
    assert(PresetPack::Write(pack, files) && PresetPack::Read(pack, back) && back.size() == 2);
    assert(back[0].name == "a.data" && back[0].bytes == files[0].bytes && back[1].bytes.empty());
    std::string bytes;
    assert(PresetPack::ReadFile(pack, bytes));
    for (std::size_t n = 0; n < bytes.size(); ++n) { // Cut off anywhere: rejected.
        std::ofstream(pack, std::ios::binary).write(bytes.data(), static_cast<std::streamsize>(n));
        assert(!PresetPack::Read(pack, back) && back.empty());
    }
    for (std::size_t n = 0; n < bytes.size(); ++n) { // Damaged anywhere: no crash, no huge allocation.
        std::string bad = bytes; bad[n] = '\xff';
        std::ofstream(pack, std::ios::binary).write(bad.data(), static_cast<std::streamsize>(bad.size()));
        PresetPack::Read(pack, back);
    }
    std::error_code ec;
    std::filesystem::remove_all(dir, ec);

    using V = std::vector<std::string>;
    assert((PresetPack::SplitPaths(" C:\\a b.data ") == V{"C:\\a b.data"}));
    assert((PresetPack::SplitPaths("\"C:\\a.data\"\"C:\\b.fpc\"") == V{"C:\\a.data", "C:\\b.fpc"}));
    assert((PresetPack::SplitPaths("\"C:\\a.data\" \"C:\\b.fpc\"") == V{"C:\\a.data", "C:\\b.fpc"}));
    assert(PresetPack::SplitPaths("  ").empty() && PresetPack::SplitPaths("\"\"").empty());

    { // Skipped and learned shots.
        std::vector<ShotInfo> s(4);
        s[1].skip = true;
        for (int i = 0; i < 7; ++i) s[2].add(true);
        assert(Learned(s[2], 7) && !Learned(s[2], 8) && !Learned(s[2], 0) && !Learned(s[0], 1));
        assert(Pick(InOrder, 0, s, 0, 7) == 3 && Pick(InOrder, 0, s, 0) == 2 && Pick(InOrder, 3, s, 0, 7) == 0);
        for (int i = 0; i < 1000; ++i) {
            assert(Pick(Random, 0, s, i / 1000.0, 7) == 3);
            assert(Pick(WeakShots, 3, s, i / 1000.0, 7) == 0);
        }
        s[0].skip = s[3].skip = true; // Only a learned one is left: it comes back.
        assert(Pick(Random, 0, s, 0.5, 7) == 2 && Pick(Random, 2, s, 0.5, 7) == 2 && Pick(InOrder, 2, s, 0, 7) == 2);
        s[2].skip = true; // Everything skipped is the same as nothing skipped.
        assert(Pick(InOrder, 0, s, 0, 7) == 1);
    }
    { // Saves count the other way around.
        ShotInfo s;
        for (bool goal : {true, false, false, true, false, false}) s.add(goal);
        assert(s.goals == 2 && s.streak == 0 && s.bestStreak == 1);
        s.setSave(true);
        assert(s.goals == 4 && s.tries == 6 && s.recentGoals() == 4 && s.streak == 2);
        s.setSave(true); assert(s.goals == 4);
        s.setSave(false); assert(s.goals == 2 && s.recentGoals() == 2);
        for (int i = 0; i < 40; ++i) s.add(true);
        s.setSave(true); assert(s.goals == 4 && s.recentGoals() == 0 && s.streak == 0);
        Attempt a2; a2.start(1, 0);
        assert(a2.finish(1.5, 1.9) == Attempt::Result::None);
    }
    { // Everything about a shot survives saving. Sharing leaves the scores out.
        const auto d = std::filesystem::temp_directory_path() / "fpc_practice_test2";
        std::filesystem::create_directories(d);
        std::vector<State> st{{1}, {2}, {2}};
        std::vector<ShotInfo> in(3);
        in[0].name = "A b"; in[0].note = "Jump\tearly"; in[0].tags = "flick, easy"; in[0].skip = in[0].save = true;
        in[0].add(true); in[0].bestSeconds = 2.35f; in[0].bestSpeed = 101;
        in[2].note = "only a note"; in[1].add(false);
        assert(ShotInfoStore::Save(d / "a.data", st, in));
        auto r = ShotInfoStore::Load(d / "a.data", st);
        assert(r[0].name == "A b" && r[0].note == "Jump early" && r[0].tags == "flick, easy" && r[0].skip && r[0].save);
        assert(r[0].bestSeconds == 2.35f && r[0].bestSpeed == 101 && r[0].bestStreak == 1 && r[0].streak == 1);
        assert(r[1].tries == 1 && r[1].note.empty() && r[2].note == "only a note" && r[2].tries == 0);
        std::string bytes2;
        assert(PresetPack::ReadFile(d / "a.info", bytes2));
        std::ofstream(d / "b.info", std::ios::binary) << ShotInfoStore::WithoutScores(bytes2);
        r = ShotInfoStore::Load(d / "b.data", st);
        assert(r[0].name == "A b" && r[0].note == "Jump early" && r[0].tags == "flick, easy" && r[0].save && !r[0].skip);
        assert(r[0].tries == 0 && r[0].bestSpeed == 0 && r[0].bestStreak == 0 && r[1].empty() && r[2].note == "only a note");
        std::error_code e; std::filesystem::remove_all(d, e);
    }
    { // A save ends 2 seconds after the first touch.
        SaveTimer t;
        assert(!t.done(100));
        t.touch(5); t.touch(6.5f);
        assert(!t.done(6.9f) && t.done(7));
        t.clear();
        assert(!t.done(50));
        t.touch(0); // The game clock can start at 0.
        assert(!t.done(1.9f) && t.done(2));
    }
    { // The plan only counts time spent playing.
        Trainer::Run run;
        assert(!run.finished(100, 1));
        run.begin(1, 100);
        assert(!run.finished(130, 1) && !run.finished(125, 1) && run.finished(155, 1));
        run.begin(2, 0);
        assert(!run.finished(3600, 2) && run.played() == 60);
        Trainer::Data data;
        data.plans.push_back({"Warm; up", {{"Air dribbles; 100%.data", 3, 10}, {"", 1, 5}}, "Focus on touches", "Month 1", 3, 1});
        data.plans.push_back({"Two", {{"b.data", 1, 5}}});
        data.plan = 1;
        Trainer::AddToday(data.days, {"2026-12-30", 4, 2, 60});
        Trainer::AddToday(data.days, {"2026-12-31", 0, 0, 0});
        Trainer::AddToday(data.days, {"2026-12-31", 3, 1, 20});
        Trainer::AddToday(data.days, {"2026-12-31", 2, 2, 10});
        assert(data.days.size() == 2 && data.days[1].tries == 5 && data.days[1].goals == 3 && data.days[1].seconds == 30);
        const auto b2 = Trainer::Decode(Trainer::Encode(data));
        assert(b2.plans.size() == 2 && b2.plan == 1 && b2.days.size() == 2 && b2.days[1].goals == 3);
        const auto& q = b2.plans[0];
        assert(q.name == "Warm; up" && q.about == "Focus on touches" && q.program == "Month 1" && q.times == 3 && q.done == 1);
        assert(q.steps.size() == 2 && q.steps[0].preset == "Air dribbles; 100%.data" && q.steps[0].minutes == 10 && q.steps[0].mode == 3);
        assert(q.steps[1].finisher() && q.steps[1].minutes == 5 && b2.plans[1].steps[0].preset == "b.data");
        assert(Trainer::Decode("nonsense").plans.empty());
        const auto old = Trainer::Decode("FPCTRAIN1\nstep 9 5 a\nstep 1\nday x 1 5 2\nstep 1 999 ok.data\nuse 7\n");
        assert(old.plans.size() == 1 && old.plans[0].name == "My plan" && old.plans[0].steps.size() == 1 && old.plans[0].steps[0].minutes == 60 && old.plan == 0);
        std::string many = "FPCTRAIN1\n";
        for (int i = 0; i < 30; ++i) many += "plan p\nabout x\nstep 1 5 a.data\n";
        const auto full = Trainer::Decode(many);
        assert(full.plans.size() == Trainer::MaxPlans && full.plans.back().steps.size() == 1);
    }
    { // Programs go on when a plan was done often enough.
        std::vector<Trainer::Plan> v(4);
        for (int i = 0; i < 4; ++i) { v[i].name = std::to_string(i); v[i].program = i == 1 ? "" : "A"; v[i].times = 2; }
        assert(Trainer::Finish(v, 0) == 0 && Trainer::Finish(v, 0) == 2 && Trainer::Finish(v, 2) == 2 && Trainer::Finish(v, 2) == 3);
        Trainer::Finish(v, 3);
        assert(Trainer::Finish(v, 3) == 3 && v[3].finished());
        Trainer::Plan again = v[2]; again.about = "new"; again.done = 9;
        assert(Trainer::AddPlans(v, {again, {"fresh"}}) == 2 && v.size() == 5 && v[2].about == "new" && v[2].done == 2 && v[4].done == 0);
        std::vector<Trainer::Plan> crowd(Trainer::MaxPlans);
        assert(Trainer::AddPlans(crowd, {{"no room"}}) == crowd.size() && crowd.size() == Trainer::MaxPlans);
    }
    { // The finisher: most missed first, one preset at a time, gone after two in a row.
        std::vector<Trainer::Missed> m;
        Trainer::AddTry(m, "a", 1, true); assert(m.empty());
        Trainer::AddTry(m, "a", 1, false); Trainer::AddTry(m, "b", 1, false); Trainer::AddTry(m, "a", 2, false); Trainer::AddTry(m, "a", 2, false);
        assert(m.size() == 3 && Trainer::NextMissed(m, "b") == 1 && Trainer::NextMissed(m, "a") == 2 && Trainer::NextMissed({}, "a") == 0);
        std::string order;
        for (std::string at = "a"; order.size() < 6;) { const auto n = Trainer::NextMissed(m, at); m[n].round++; at = m[n].preset; order += at + std::to_string(m[n].shot); }
        assert(order == "a2a1b1");
        Trainer::AddTry(m, "a", 2, true); Trainer::AddTry(m, "a", 2, false); Trainer::AddTry(m, "a", 2, true); assert(m.size() == 3);
        Trainer::AddTry(m, "a", 2, true); assert(m.size() == 2);
    }
    { // Resetting progress and bringing it back, also with twins and a shot that became a save.
        std::vector<State> st{{1}, {2}, {2}, {3}};
        std::vector<ShotInfo> in(4);
        in[0].name = "keep"; in[0].skip = true;
        in[0].add(true); in[1].add(false); in[2].add(true); in[2].add(true); in[3].add(true); in[3].bestSpeed = 90;
        const auto undo = ShotInfoStore::ResetScores("p", st, in, {true, true, true, false});
        assert(undo.shots.size() == 3 && in[0].tries == 0 && in[0].name == "keep" && in[0].skip && in[2].tries == 0 && in[3].bestSpeed == 90);
        in[0].setSave(true);
        ShotInfoStore::RestoreScores(undo, st, in);
        assert(in[0].tries == 1 && in[0].goals == 0 && in[0].save && in[1].goals == 0 && in[1].tries == 1 && in[2].goals == 2 && in[3].goals == 1);
    }
    { // A different start for single shots.
        std::vector<State> st{{1}, {1}, {2}};
        std::vector<ShotInfo> in(3);
        in[1].vary = 2; // The same shot twice, only the second one varies.
        in[2].vary = 3;
        in[2].note = "tip";
        in[2].add(true);
        const auto file = std::filesystem::temp_directory_path() / "fpc_vary.data";
        assert(ShotInfoStore::Save(file, st, in));
        auto back = ShotInfoStore::Load(file, st);
        assert(back[0].vary == 0 && back[1].vary == 2 && back[2].vary == 3 && back[2].note == "tip" && back[2].goals == 1);
        std::string bytes;
        assert(PresetPack::ReadFile(ShotInfoStore::SidecarPath(file), bytes));
        std::ofstream(ShotInfoStore::SidecarPath(file), std::ios::binary) << ShotInfoStore::WithoutScores(bytes);
        back = ShotInfoStore::Load(file, st);
        assert(back[0].vary == 0 && back[1].vary == 2 && back[2].vary == 3 && back[2].note == "tip" && back[2].tries == 0);
        std::filesystem::remove(ShotInfoStore::SidecarPath(file));

        struct V { float X, Y, Z; };
        struct R { int Pitch, Yaw, Roll; };
        struct Car { V location, velocity; R rotation; };
        const auto speed = [](const V& v) { return std::sqrt(v.X * v.X + v.Y * v.Y + v.Z * v.Z); };
        for (int amount = 1; amount <= 3; ++amount)
            for (float a = -1; a <= 1; a += 0.25f)
                for (float b = -1; b <= 1; b += 0.25f)
                    for (int yaw = -32768; yaw < 32768; yaw += 4096)
                        for (float x : {0.0f, 3650.0f, -3900.0f}) {
                            const float r = yaw * 6.2831853f / 65536;
                            const Car was{{x, 100, 17}, {std::cos(r) * 1000, std::sin(r) * 1000, 0}, {-100, yaw, 0}};
                            Car now = was;
                            Variation::VaryStart(now, amount, a, b, a);
                            const auto& most = Variation::START[amount - 1];
                            const float moved = std::hypot(now.location.X - was.location.X, now.location.Y - was.location.Y);
                            assert(moved <= most.side + 0.01f && now.location.Z == 17);
                            assert(x == 0 ? moved > most.side * 0.39f : x > 0 ? now.location.X < 3700 : moved == 0);
                            assert(std::fabs(speed(now.velocity) / 1000 - 1) <= most.speed + 0.001f);
                            // Still drives the way it points.
                            const float n = now.rotation.Yaw * 6.2831853f / 65536;
                            assert(std::fabs(std::cos(n) * now.velocity.Y - std::sin(n) * now.velocity.X) < 1);
                            assert(now.rotation.Yaw >= -32768 && now.rotation.Yaw <= 32768 && now.rotation.Yaw != yaw);
                        }
        const Car wall{{4080, 0, 900}, {0, 0, 1000}, {16384, 0, 16384}};
        Car now = wall;
        Variation::VaryStart(now, 3, 1, 1, 1);
        assert(now.location.X == 4080 && now.rotation.Yaw == 0 && now.velocity.X == 0 && now.velocity.Z > 1000);
        now = wall;
        Variation::VaryStart(now, 0, 1, 1, 1);
        assert(now.velocity.Z == 1000);
    }
    { // The online list and presets as text.
        const auto packs = ShotPacks::ParseIndex("flip-resets.fpc|2026-12-30|Flip resets|https://youtu.be/abc_D-1\r\n"
            "../evil.fpc|1|x|\nbad.exe|1|x|\nok.fpc|2026|No video|http://evil.com/\n|||\njunk\na.fpc|1|Trick|https://youtu.be/a\"&calc\n");
        assert(packs.size() == 3 && packs[0].title == "Flip resets" && packs[0].video == "https://youtu.be/abc_D-1");
        assert(packs[1].file == "ok.fpc" && packs[1].video.empty() && packs[2].video.empty());
        assert(ShotPacks::ParseIndex("a.fpc|\";quit|x|\n").empty());
        std::string have = ShotPacks::Remember("old.fpc", packs[0]);
        assert(have == "old.fpc|flip-resets.fpc@2026-12-30" && ShotPacks::Find(have, packs[0]) == ShotPacks::Added::Yes);
        auto newer = packs[0];
        newer.date = "2026-12-31";
        assert(ShotPacks::Find(have, newer) == ShotPacks::Added::Older && ShotPacks::Find(have, packs[1]) == ShotPacks::Added::No);
        assert(ShotPacks::Remember(have, newer) == "old.fpc|flip-resets.fpc@2026-12-31");
        std::string bytes3, out3;
        for (int i = 0; i < 700; ++i) {
            const std::string text = ShotPacks::ToText(bytes3);
            assert(ShotPacks::FromText("hey: " + text + " enjoy.", out3) && out3 == bytes3);
            bytes3 += static_cast<char>(i * 37);
        }
        std::string text = ShotPacks::ToText(bytes3);
        for (std::size_t n = 0; n < text.size(); n += 7) assert(!ShotPacks::FromText(text.substr(0, n), out3));
        std::string wrapped = text; wrapped.insert(300, "\r\n");
        assert(ShotPacks::FromText(wrapped, out3) && out3 == bytes3);
        text[200] = text[200] == 'A' ? 'B' : 'A';
        assert(!ShotPacks::FromText(text, out3));
    }
}
