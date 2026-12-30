#pragma once
// Optional blocks to sort presets into, for example "Air dribbles". Each preset
// keeps its own block in a small file next to it, so it goes along when the
// preset is renamed, copied, backed up or shared. Without blocks nothing changes.
#include <algorithm>
#include <cctype>
#include <filesystem>
#include <fstream>
#include <string>
#include <vector>

namespace PresetBlocks {
inline constexpr char Header[] = "FPCBLOCK1";
inline constexpr std::size_t MaxName = 40;

struct Block {
    std::string name; // "" for none.
    int place = 0;    // Order inside the block. The same place goes by name.
};

struct Entry {
    std::string preset;
    Block block;
};

inline std::filesystem::path SidecarPath(std::filesystem::path preset) {
    preset.replace_extension(".block");
    return preset;
}

// Upper and lower case are the same, and 2 comes before 10.
inline int Compare(const std::string& a, const std::string& b) {
    const auto digit = [](char c) { return c >= '0' && c <= '9'; };
    std::size_t i = 0, j = 0;
    while (i < a.size() && j < b.size()) {
        if (digit(a[i]) && digit(b[j])) {
            while (i < a.size() && a[i] == '0') ++i;
            while (j < b.size() && b[j] == '0') ++j;
            std::size_t endA = i, endB = j;
            while (endA < a.size() && digit(a[endA])) ++endA;
            while (endB < b.size() && digit(b[endB])) ++endB;
            if (endA - i != endB - j) return endA - i < endB - j ? -1 : 1;
            for (; i < endA; ++i, ++j) if (a[i] != b[j]) return a[i] < b[j] ? -1 : 1;
            continue;
        }
        const int x = std::tolower(static_cast<unsigned char>(a[i++]));
        const int y = std::tolower(static_cast<unsigned char>(b[j++]));
        if (x != y) return x < y ? -1 : 1;
    }
    return i < a.size() ? 1 : j < b.size() ? -1 : 0;
}

inline bool Same(const std::string& a, const std::string& b) { return Compare(a, b) == 0; }

using Names = std::vector<std::string>;

inline std::size_t Rank(const Names& order, const std::string& block) {
    return static_cast<std::size_t>(std::find_if(order.begin(), order.end(), [&](const std::string& n) { return Same(n, block); }) - order.begin());
}

// Presets come sorted by name. Those in a block go first, and the rest keeps its order.
// Blocks go in the player's own order, and those that aren't in it come after them by name.
inline void Sort(std::vector<Entry>& entries, const Names& order = {}) {
    std::stable_sort(entries.begin(), entries.end(), [&](const Entry& a, const Entry& b) {
        if (a.block.name.empty() || b.block.name.empty()) return !a.block.name.empty() && b.block.name.empty();
        const std::size_t rankA = Rank(order, a.block.name), rankB = Rank(order, b.block.name);
        if (rankA != rankB) return rankA < rankB;
        const int byName = Compare(a.block.name, b.block.name);
        if (byName != 0) return byName < 0;
        return a.block.place < b.block.place;
    });
}

inline Block Read(const std::filesystem::path& preset) {
    Block block;
    std::ifstream in(SidecarPath(preset), std::ios::binary);
    std::string line;
    if (!in || !std::getline(in, line) || line != Header || !(in >> block.place)) return {};
    in.get();
    std::getline(in, line);
    // May come from someone else.
    for (char& c : line) if (static_cast<unsigned char>(c) < 32) c = ' ';
    const auto first = line.find_first_not_of(' ');
    if (first == std::string::npos || line.size() > MaxName * 2) return {};
    block.name = line.substr(first, line.find_last_not_of(' ') - first + 1);
    return block;
}

// Without a name the preset leaves its block.
inline bool Write(const std::filesystem::path& preset, const Block& block) {
    const auto path = SidecarPath(preset);
    std::error_code ec;
    if (block.name.empty()) {
        std::filesystem::remove(path, ec);
        return !ec;
    }
    auto temp = path;
    temp += ".tmp";
    {
        std::ofstream out(temp, std::ios::binary | std::ios::trunc);
        out << Header << '\n' << block.place << ' ' << block.name << '\n';
        out.close();
        if (!out) {
            std::filesystem::remove(temp, ec);
            return false;
        }
    }
    std::filesystem::rename(temp, path, ec);
    return !ec;
}

// Puts a preset in a block, right before another one, or at the end if that one isn't there.
// Without a block it leaves its own. Returns the presets that changed.
inline std::vector<Entry> Place(const std::vector<Entry>& sorted, const std::string& preset, const std::string& block, std::string before) {
    const auto at = std::find_if(sorted.begin(), sorted.end(), [&](const Entry& e) { return e.preset == preset; });
    if (at == sorted.end()) return {};
    if (block.empty()) return at->block.name.empty() ? std::vector<Entry>{} : std::vector<Entry>{{preset, {}}};
    std::vector<Entry> inside;
    std::string name = block;
    bool found = false;
    for (const auto& entry : sorted) {
        if (entry.block.name.empty() || !Same(entry.block.name, block)) continue;
        name = entry.block.name; // Written the same way everywhere.
        if (entry.preset == preset) { // Dropped on itself: before the one that follows.
            if (before == preset) before.clear(), found = true;
            continue;
        }
        if (found && before.empty()) before = entry.preset;
        inside.push_back(entry);
    }
    const auto spot = std::find_if(inside.begin(), inside.end(), [&](const Entry& e) { return e.preset == before; });
    inside.insert(spot, Entry{preset, at->block});
    std::vector<Entry> changed;
    for (std::size_t i = 0; i < inside.size(); ++i) {
        Entry next{inside[i].preset, {name, static_cast<int>(i) + 1}};
        if (next.block.name != inside[i].block.name || next.block.place != inside[i].block.place) changed.push_back(next);
    }
    return changed;
}

// The same for several presets, which end up next to each other in the order given.
inline std::vector<Entry> PlaceAll(const std::vector<Entry>& sorted, const std::vector<std::string>& presets, const std::string& block, std::string before) {
    const auto moving = [&](const std::string& p) { return std::find(presets.begin(), presets.end(), p) != presets.end(); };
    if (moving(before)) { // Dropped on one of them: before the first one after it that stays.
        auto at = std::find_if(sorted.begin(), sorted.end(), [&](const Entry& e) { return e.preset == before; });
        before.clear();
        for (; at != sorted.end() && Same(at->block.name, block); ++at) {
            if (!moving(at->preset)) {
                before = at->preset;
                break;
            }
        }
    }
    auto all = sorted;
    for (const auto& preset : presets) {
        for (const auto& change : Place(all, preset, block, before)) {
            std::find_if(all.begin(), all.end(), [&](const Entry& e) { return e.preset == change.preset; })->block = change.block;
        }
        Sort(all);
    }
    std::vector<Entry> changed;
    for (const auto& entry : all) {
        const auto was = std::find_if(sorted.begin(), sorted.end(), [&](const Entry& e) { return e.preset == entry.preset; });
        if (was->block.name != entry.block.name || was->block.place != entry.block.place) changed.push_back(entry);
    }
    return changed;
}

// The blocks in the order they are shown.
inline Names Blocks(const std::vector<Entry>& sorted) {
    Names names;
    for (const auto& entry : sorted)
        if (!entry.block.name.empty() && (names.empty() || !Same(names.back(), entry.block.name))) names.push_back(entry.block.name);
    return names;
}

// With the empty ones, which only the player's own list knows about.
inline Names All(Names used, const Names& kept, const Names& order) {
    for (const auto& name : kept)
        if (Rank(used, name) == used.size()) used.push_back(name);
    std::stable_sort(used.begin(), used.end(), [&](const std::string& a, const std::string& b) {
        const std::size_t rankA = Rank(order, a), rankB = Rank(order, b);
        return rankA != rankB ? rankA < rankB : Compare(a, b) < 0;
    });
    return used;
}

// Puts a block right before another one, or at the end if that one isn't there.
inline Names MoveBlock(Names names, const std::string& block, const std::string& before) {
    const std::size_t from = Rank(names, block);
    if (from >= names.size() || Same(block, before)) return names;
    const std::string name = names[from];
    names.erase(names.begin() + static_cast<std::ptrdiff_t>(from));
    names.insert(names.begin() + static_cast<std::ptrdiff_t>(before.empty() ? names.size() : Rank(names, before)), name);
    return names;
}

inline constexpr char OrderHeader[] = "FPCORDER1";

inline Names ReadOrder(const std::filesystem::path& path) {
    Names names;
    std::ifstream in(path, std::ios::binary);
    std::string line;
    if (!in || !std::getline(in, line) || line != OrderHeader) return names;
    while (names.size() < 1000 && std::getline(in, line)) {
        if (!line.empty() && line.size() <= MaxName * 2) names.push_back(line);
    }
    return names;
}

inline bool WriteOrder(const std::filesystem::path& path, const Names& names) {
    std::error_code ec;
    auto temp = path;
    temp += ".tmp";
    {
        std::ofstream out(temp, std::ios::binary | std::ios::trunc);
        out << OrderHeader << '\n';
        for (const auto& name : names) out << name << '\n';
        out.close();
        if (!out) {
            std::filesystem::remove(temp, ec);
            return false;
        }
    }
    std::filesystem::rename(temp, path, ec);
    return !ec;
}
} // namespace PresetBlocks
