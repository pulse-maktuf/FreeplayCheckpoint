#undef NDEBUG
#include "../PresetBlocks.h"
#include <cassert>
#include <iostream>

using namespace PresetBlocks;

static std::string Names(const std::vector<Entry>& entries) {
    std::string text;
    for (const auto& e : entries) text += e.preset + " ";
    return text;
}

int main() {
    assert(Compare("2. Resets", "10. Mustys") < 0 && Compare("resets", "RESETS") == 0 && Compare("a", "ab") < 0 &&
        Compare("Heli 1", "Heli 2") < 0 && Compare("a02", "a2") == 0 && Compare("", "") == 0 && Compare("", "a") < 0);
    // Without blocks the order stays the same.
    std::vector<Entry> plain{{"a", {}}, {"b", {}}, {"c", {}}};
    Sort(plain);
    assert(Names(plain) == "a b c ");
    std::vector<Entry> list{{"a", {}}, {"b", {"10. X", 1}}, {"c", {"2. Y", 2}}, {"d", {"2. y", 1}}, {"e", {"2. Y", 2}}, {"f", {}}};
    Sort(list);
    assert(Names(list) == "d c e b a f ");
    auto moved = Move(list, "e", true);
    assert(Names(moved) == "d e c " && moved[1].block.place == 2 && moved[2].block.place == 3);
    assert(Move(list, "d", true).empty() && Move(list, "e", false).empty() && Move(list, "a", true).empty() && Move(list, "z", true).empty());

    const auto folder = std::filesystem::temp_directory_path() / "preset_blocks_test";
    std::filesystem::remove_all(folder);
    std::filesystem::create_directories(folder);
    const auto preset = folder / "One.data";
    assert(Read(preset).name.empty());
    assert(Write(preset, {"Air dribbles", 3}) && Read(preset).name == "Air dribbles" && Read(preset).place == 3);
    assert(Write(preset, {}) && !std::filesystem::exists(SidecarPath(preset)) && Write(preset, {}));
    for (const char* bad : {"", "FPCBLOCK1", "FPCBLOCK1\nx y\n", "FPCBLOCK1\n1 \n", "OTHER\n1 Name\n"}) {
        std::ofstream(SidecarPath(preset), std::ios::binary) << bad;
        assert(Read(preset).name.empty());
    }
    std::ofstream(SidecarPath(preset), std::ios::binary) << "FPCBLOCK1\n1 " << std::string(500, 'x') << "\n";
    assert(Read(preset).name.empty());
    std::filesystem::remove_all(folder);
    std::cout << "preset blocks ok\n";
}
