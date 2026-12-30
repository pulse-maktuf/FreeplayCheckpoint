#undef NDEBUG
#include "../PresetBlocks.h"
#include <cassert>
#include <iostream>

using namespace PresetBlocks;

static std::string Text(const std::vector<Entry>& entries) {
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
    assert(Text(plain) == "a b c ");
    std::vector<Entry> list{{"a", {}}, {"b", {"10. X", 1}}, {"c", {"2. Y", 2}}, {"d", {"2. y", 1}}, {"e", {"2. Y", 2}}, {"f", {}}};
    Sort(list);
    assert(Text(list) == "d c e b a f ");

    // Dragging.
    std::vector<Entry> drag{{"p", {"R", 1}}, {"q", {"R", 2}}, {"r", {"R", 3}}, {"s", {"S", 1}}, {"t", {}}};
    const auto after = [&](const std::string& preset, const std::string& block, const std::string& before) {
        auto all = drag;
        for (const auto& c : Place(drag, preset, block, before)) for (auto& e : all) if (e.preset == c.preset) e = c;
        Sort(all);
        return Text(all);
    };
    assert(after("r", "R", "q") == "p r q s t " && after("p", "R", "r") == "q p r s t " && after("p", "R", "") == "q r p s t ");
    assert(after("r", "r", "p") == "r p q s t " && after("q", "S", "s") == "p r q s t " && after("t", "S", "") == "p q r s t ");
    assert(after("q", "", "") == "p r s q t " && after("t", "New", "") == "t p q r s ");
    assert(Place(drag, "q", "R", "q").empty() && Place(drag, "q", "R", "r").empty() && Place(drag, "r", "R", "").empty() && Place(drag, "r", "R", "r").empty());
    assert(Place(drag, "t", "", "").empty() && Place(drag, "none", "R", "").empty());
    assert(Place(drag, "t", "r", "p")[0].block.name == "R");
    // Several together.
    const auto many = [&](const std::vector<std::string>& presets, const std::string& block, const std::string& before) {
        auto all = drag;
        for (const auto& c : PlaceAll(drag, presets, block, before)) for (auto& e : all) if (e.preset == c.preset) e = c;
        Sort(all);
        return Text(all);
    };
    assert(many({"p", "q"}, "R", "") == "r p q s t " && many({"p", "r"}, "S", "s") == "q p r s t " && many({"q", "t"}, "R", "p") == "q t p r s ");
    assert(many({"p", "q"}, "R", "p") == "p q r s t " && many({"p", "r"}, "R", "p") == "p r q s t " && many({"p", "q", "r"}, "R", "q") == "p q r s t ");
    assert(many({"p", "s"}, "", "") == "q r p s t " && PlaceAll(drag, {"p", "q"}, "R", "r").empty() && PlaceAll(drag, {}, "R", "").empty());
    assert(many({"p", "t"}, "New", "") == "p t q r s ");
    // The order of the blocks.
    using List = PresetBlocks::Names;
    const List abc{"A", "B", "C"};
    assert(Blocks(drag) == (List{"R", "S"}));
    assert(MoveBlock(abc, "c", "A") == (List{"C", "A", "B"}) && MoveBlock(abc, "A", "C") == (List{"B", "A", "C"}) && MoveBlock(abc, "A", "") == (List{"B", "C", "A"}));
    assert(MoveBlock(abc, "A", "a") == abc && MoveBlock(abc, "X", "A") == abc && MoveBlock(abc, "C", "") == abc);
    assert(All({"R", "S"}, {"B", "s", "10", "2"}, {}) == (List{"2", "10", "B", "R", "S"}) && All({}, {}, {"X"}).empty());
    assert(All({"R", "S"}, {"B", "X"}, {"S", "x"}) == (List{"S", "X", "B", "R"}));
    Sort(drag, {"s", "R"});
    assert(Text(drag) == "s p q r t ");
    Sort(drag, {"S"}); // R isn't in it.
    assert(Text(drag) == "s p q r t ");
    Sort(drag);
    assert(Text(drag) == "p q r s t ");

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
    assert(ReadOrder(folder / "blocks.txt").empty() && WriteOrder(folder / "blocks.txt", abc) && ReadOrder(folder / "blocks.txt") == abc);
    std::ofstream(folder / "blocks.txt", std::ios::binary) << "OTHER\nA\n";
    assert(ReadOrder(folder / "blocks.txt").empty());
    std::filesystem::remove_all(folder);
    std::cout << "preset blocks ok\n";
}
