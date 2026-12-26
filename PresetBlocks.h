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

// Presets come sorted by name. Those in a block go first, and the rest keeps its order.
inline void Sort(std::vector<Entry>& entries) {
    std::stable_sort(entries.begin(), entries.end(), [](const Entry& a, const Entry& b) {
        if (a.block.name.empty() || b.block.name.empty()) return !a.block.name.empty() && b.block.name.empty();
        const int order = Compare(a.block.name, b.block.name);
        if (order != 0) return order < 0;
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

// Puts a preset one place earlier or later in its block. Returns the whole
// block with its new places, or nothing if it can't move.
inline std::vector<Entry> Move(const std::vector<Entry>& sorted, const std::string& preset, bool up) {
    const auto at = std::find_if(sorted.begin(), sorted.end(), [&](const Entry& e) { return e.preset == preset; });
    if (at == sorted.end() || at->block.name.empty()) return {};
    std::vector<Entry> block;
    std::size_t row = 0;
    for (const auto& entry : sorted) {
        if (!Same(entry.block.name, at->block.name) || entry.block.name.empty()) continue;
        if (entry.preset == preset) row = block.size();
        block.push_back(entry);
    }
    if (up ? row == 0 : row + 1 >= block.size()) return {};
    std::swap(block[row], block[up ? row - 1 : row + 1]);
    for (std::size_t i = 0; i < block.size(); ++i) block[i].block.place = static_cast<int>(i) + 1;
    return block;
}
} // namespace PresetBlocks
