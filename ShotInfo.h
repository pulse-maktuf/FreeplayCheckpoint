#pragma once
// Names and scores of saved shots, in an optional text file next to the preset.
// The original .data file stays unchanged, so other versions can still read it.
#include <atomic>
#include <cstdint>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <sstream>
#include <string>
#include <unordered_map>
#include <vector>

struct ShotInfo {
    std::string name;
    int tries = 0;
    int goals = 0;
    std::uint32_t recent = 0; // Last results, newest in the lowest bit.
    std::uint64_t id = NextId(); // Finds the shot again when the list changes. Not saved.

    void add(bool goal) {
        ++tries;
        if (goal) ++goals;
        recent = (recent << 1) | (goal ? 1u : 0u);
    }
    bool empty() const { return name.empty() && tries == 0; }

private:
    static std::uint64_t NextId() {
        static std::atomic<std::uint64_t> last{0};
        return ++last;
    }
};

namespace ShotInfoStore {
inline constexpr char Header[] = "FPCINFO1";
inline constexpr std::size_t MaxName = 60;

inline std::filesystem::path SidecarPath(std::filesystem::path path) {
    path.replace_extension(".info");
    return path;
}

// One line, without control characters or a cut-off UTF-8 character at the end.
inline std::string CleanName(const std::string& text) {
    std::string name;
    for (unsigned char c : text) name += c < 32 || c == 127 ? ' ' : static_cast<char>(c);
    if (name.size() > MaxName) {
        std::size_t end = MaxName;
        while (end > 0 && (static_cast<unsigned char>(name[end]) & 0xC0) == 0x80) --end;
        name.resize(end);
    }
    const auto first = name.find_first_not_of(' ');
    return first == std::string::npos ? "" : name.substr(first, name.find_last_not_of(' ') - first + 1);
}

template<class State>
std::uint64_t Fingerprint(const State& state) {
    std::ostringstream out(std::ios::out | std::ios::binary);
    state.write(out);
    std::uint64_t hash = UINT64_C(14695981039346656037);
    for (unsigned char b : out.str()) { hash ^= b; hash *= UINT64_C(1099511628211); }
    return hash;
}

template<class State>
bool Save(const std::filesystem::path& preset, const std::vector<State>& shots, const std::vector<ShotInfo>& info) {
    const auto path = SidecarPath(preset);
    std::error_code ec;
    bool any = false;
    for (std::size_t i = 0; i < shots.size() && i < info.size(); ++i) any = any || !info[i].empty();
    if (!any) {
        std::filesystem::remove(path, ec);
        return !ec;
    }
    auto temp = path;
    temp += ".tmp";
    {
        std::ofstream out(temp, std::ios::binary | std::ios::trunc);
        out << Header << '\n';
        for (std::size_t i = 0; i < shots.size() && i < info.size(); ++i)
            out << Fingerprint(shots[i]) << ' ' << info[i].tries << ' ' << info[i].goals << ' '
                << info[i].recent << ' ' << CleanName(info[i].name) << '\n';
        out.close();
        if (!out) {
            std::filesystem::remove(temp, ec);
            return false;
        }
    }
    std::filesystem::rename(temp, path, ec);
    return !ec;
}

// Matches by content rather than position, so names stay with their shots even
// if another version of the plugin added or removed some.
template<class State>
std::vector<ShotInfo> Load(const std::filesystem::path& preset, const std::vector<State>& shots) {
    std::vector<ShotInfo> result(shots.size());
    std::ifstream in(SidecarPath(preset), std::ios::binary);
    std::string line;
    if (!in || !std::getline(in, line) || line != Header) return result;
    std::unordered_map<std::uint64_t, std::vector<ShotInfo>> saved;
    for (std::size_t count = 0; count < 100000 && std::getline(in, line); ++count) {
        std::istringstream fields(line);
        std::uint64_t key = 0;
        ShotInfo info;
        if (!(fields >> key >> info.tries >> info.goals >> info.recent)) continue;
        if (info.goals < 0 || info.tries < info.goals) continue;
        fields.get();
        std::getline(fields, info.name);
        info.name = CleanName(info.name);
        saved[key].push_back(info);
    }
    std::unordered_map<std::uint64_t, std::size_t> used;
    for (std::size_t i = 0; i < shots.size(); ++i) {
        const auto key = Fingerprint(shots[i]);
        const auto it = saved.find(key);
        if (it != saved.end() && used[key] < it->second.size()) result[i] = it->second[used[key]++];
    }
    return result;
}
} // namespace ShotInfoStore
