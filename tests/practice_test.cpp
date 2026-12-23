#undef NDEBUG
#include "Practice.h"
#include "FlipStatus.h"
#include "PresetPack.h"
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
}
