#pragma once
// Names and scores of saved shots, in an optional text file next to the preset.
// The original .data file stays unchanged, so other versions can still read it.
#include <algorithm>
#include <atomic>
#include <cstdint>
#include <cstdlib>
#include <ctime>
#include <filesystem>
#include <fstream>
#include <sstream>
#include <string>
#include <unordered_map>
#include <utility>
#include <vector>

struct ShotInfo {
    std::string name;
    int tries = 0;
    int goals = 0; // Successful tries: goals, or saves if it is a save.
    std::uint32_t recent = 0; // Last results, newest in the lowest bit.
    std::uint64_t id = NextId(); // Finds the shot again when the list changes. Not saved.
    std::string note;
    std::string tags; // Separated by commas.
    bool skip = false; // Left out when practicing.
    bool save = false; // A shot to stop, so a goal is a miss.
    int vary = 0; // Starts differently every time: 1 small, 2 medium, 3 large.
    float bestSeconds = 0; // Fastest goal. Not used anymore, only kept for the files.
    int bestSpeed = 0;     // Hardest shot in km/h, 0 for none.
    int streak = 0;        // Goals in a row, up to now.
    int bestStreak = 0;
    int played = 0;        // Day of the last try, counted from 1970. 0 if it was never written down.

    static int Today() { return static_cast<int>(std::time(nullptr) / 86400); }
    void add(bool goal) {
        ++tries;
        played = Today();
        if (goal) ++goals;
        recent = (recent << 1) | (goal ? 1u : 0u);
        streak = goal ? streak + 1 : 0;
        if (streak > bestStreak) bestStreak = streak;
    }
    // Goals in the last 10 tries.
    int recentGoals() const {
        int count = 0;
        for (int i = 0; i < 10 && i < tries; ++i) count += (recent >> i) & 1u;
        return count;
    }
    // The tries stay the same, but what was a goal is now a missed save, or the other way around.
    void setSave(bool on) {
        if (save == on) return;
        save = on;
        goals = tries - goals;
        recent = ~recent;
        if (tries < 32) recent &= (1u << tries) - 1;
        streak = 0;
        while (streak < tries && streak < 32 && ((recent >> streak) & 1u)) ++streak;
        bestStreak = streak;
    }
    const char* word() const { return save ? " saves" : " goals"; }
    void clearScores() {
        tries = goals = bestSpeed = streak = bestStreak = played = 0;
        recent = 0;
        bestSeconds = 0;
    }
    // Puts back scores from before a reset. The shot may have become a save since.
    void restoreScores(ShotInfo from) {
        from.setSave(save);
        tries = from.tries;
        goals = from.goals;
        recent = from.recent;
        bestSeconds = from.bestSeconds;
        bestSpeed = from.bestSpeed;
        streak = from.streak;
        bestStreak = from.bestStreak;
        played = from.played;
    }
    bool extra() const {
        return skip || save || !note.empty() || !tags.empty() || bestSeconds > 0 || bestSpeed > 0 || bestStreak > 0;
    }
    bool empty() const { return name.empty() && tries == 0 && vary == 0 && !extra(); }

private:
    static std::uint64_t NextId() {
        static std::atomic<std::uint64_t> last{0};
        return ++last;
    }
};

namespace ShotInfoStore {
inline constexpr char Header[] = "FPCINFO1";
inline constexpr std::size_t MaxName = 60;
inline constexpr std::size_t MaxNote = 120;

inline std::filesystem::path SidecarPath(std::filesystem::path path) {
    path.replace_extension(".info");
    return path;
}

// One line, without control characters or a cut-off UTF-8 character at the end.
inline std::string CleanName(const std::string& text, std::size_t max = MaxName) {
    std::string name;
    for (unsigned char c : text) name += c < 32 || c == 127 ? ' ' : static_cast<char>(c);
    if (name.size() > max) {
        std::size_t end = max;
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
        for (std::size_t i = 0; i < shots.size() && i < info.size(); ++i) {
            const ShotInfo& s = info[i];
            out << Fingerprint(shots[i]) << ' ' << s.tries << ' ' << s.goals << ' ' << s.recent << ' '
                << CleanName(s.name) << '\n';
            // On its own line, which older versions skip.
            if (s.extra())
                out << "x " << s.skip << ' ' << s.save << ' ' << s.bestSeconds << ' ' << s.bestSpeed << ' ' << s.streak << ' '
                    << s.bestStreak << '\t' << CleanName(s.tags, MaxNote) << '\t' << CleanName(s.note, MaxNote) << '\n';
            if (s.vary > 0) out << "v " << s.vary << '\n'; // Skipped by older versions too.
            if (s.played > 0) out << "d " << s.played << '\n'; // Always last, for the same reason.
        }
        out.close();
        if (!out) {
            std::filesystem::remove(temp, ec);
            return false;
        }
    }
    std::filesystem::rename(temp, path, ec);
    return !ec;
}

// The same file without scores, for sharing. Keeps names, notes and tags.
inline std::string WithoutScores(const std::string& bytes) {
    std::istringstream in(bytes);
    std::string line, result;
    if (!std::getline(in, line) || line != Header) return "";
    result = line + '\n';
    while (std::getline(in, line)) {
        std::istringstream fields(line);
        std::string key;
        fields >> key;
        const auto text = line.find('\t');
        if (key == "d") continue;
        if (key == "v") {
            result += line + '\n';
            continue;
        }
        if (key == "x") {
            std::string skip, save;
            fields >> skip >> save;
            if (text != std::string::npos) result += "x 0 " + std::string(save == "1" ? "1" : "0") + " 0 0 0 0" + line.substr(text) + '\n';
            continue;
        }
        std::string number, name;
        fields >> number >> number >> number;
        fields.get();
        std::getline(fields, name);
        result += key + " 0 0 0 " + name + '\n';
    }
    return result;
}

// What the file says, in the order of the shots. The key is the fingerprint.
inline std::vector<std::pair<std::uint64_t, ShotInfo>> ReadAll(const std::filesystem::path& preset) {
    std::vector<std::pair<std::uint64_t, ShotInfo>> saved;
    std::ifstream in(SidecarPath(preset), std::ios::binary);
    std::string line;
    if (!in || !std::getline(in, line) || line != Header) return saved;
    ShotInfo* last = nullptr;
    ShotInfo* shot = nullptr;
    ShotInfo* dated = nullptr;
    for (std::size_t count = 0; count < 200000 && std::getline(in, line); ++count) {
        std::istringstream fields(line);
        if (line.rfind("d ", 0) == 0) {
            if (dated) dated->played = std::max(std::atoi(line.c_str() + 2), 0);
            last = shot = dated = nullptr;
            continue;
        }
        if (line.rfind("v ", 0) == 0) {
            const int vary = std::atoi(line.c_str() + 2);
            if (shot && vary > 0 && vary <= 3) shot->vary = vary;
            last = shot = nullptr;
            continue;
        }
        if (line.rfind("x ", 0) == 0) {
            ShotInfo extra;
            char kind = 0;
            if (last && (fields >> kind >> extra.skip >> extra.save >> extra.bestSeconds >> extra.bestSpeed >> extra.streak >> extra.bestStreak) &&
                extra.bestSeconds >= 0 && extra.bestSpeed >= 0 && extra.streak >= 0 && extra.bestStreak >= extra.streak) {
                fields.get();
                std::getline(fields, extra.tags, '\t');
                std::getline(fields, extra.note);
                last->skip = extra.skip;
                last->save = extra.save;
                last->bestSeconds = extra.bestSeconds;
                last->bestSpeed = extra.bestSpeed;
                last->streak = extra.streak;
                last->bestStreak = extra.bestStreak;
                last->tags = CleanName(extra.tags, MaxNote);
                last->note = CleanName(extra.note, MaxNote);
            }
            last = nullptr;
            continue;
        }
        last = shot = dated = nullptr;
        std::uint64_t key = 0;
        ShotInfo info;
        if (!(fields >> key >> info.tries >> info.goals >> info.recent)) continue;
        if (info.goals < 0 || info.tries < info.goals) continue;
        fields.get();
        std::getline(fields, info.name);
        info.name = CleanName(info.name);
        saved.emplace_back(key, info);
        last = shot = dated = &saved.back().second;
    }
    return saved;
}

// Matches by content rather than position, so names stay with their shots even
// if another version of the plugin added or removed some.
template<class State>
std::vector<ShotInfo> Load(const std::filesystem::path& preset, const std::vector<State>& shots) {
    std::vector<ShotInfo> result(shots.size());
    std::unordered_map<std::uint64_t, std::vector<ShotInfo>> saved;
    for (auto& entry : ReadAll(preset)) saved[entry.first].push_back(std::move(entry.second));
    std::unordered_map<std::uint64_t, std::size_t> used;
    for (std::size_t i = 0; i < shots.size(); ++i) {
        const auto key = Fingerprint(shots[i]);
        const auto it = saved.find(key);
        if (it != saved.end() && used[key] < it->second.size()) result[i] = it->second[used[key]++];
    }
    return result;
}

// Scores that were reset, to undo it. Found again by content, like names.
struct ScoreBackup {
    std::string preset;
    std::vector<std::pair<std::uint64_t, ShotInfo>> shots;
};

template<class State>
ScoreBackup ResetScores(const std::string& preset, const std::vector<State>& shots, std::vector<ShotInfo>& info,
    const std::vector<bool>& which) {
    ScoreBackup backup{preset, {}};
    for (std::size_t i = 0; i < shots.size() && i < info.size() && i < which.size(); ++i) {
        if (!which[i]) continue;
        backup.shots.emplace_back(Fingerprint(shots[i]), info[i]);
        info[i].clearScores();
    }
    return backup;
}

template<class State>
void RestoreScores(ScoreBackup backup, const std::vector<State>& shots, std::vector<ShotInfo>& info) {
    for (std::size_t i = 0; i < shots.size() && i < info.size(); ++i) {
        const auto key = Fingerprint(shots[i]);
        for (auto it = backup.shots.begin(); it != backup.shots.end(); ++it) {
            if (it->first != key) continue;
            info[i].restoreScores(it->second);
            backup.shots.erase(it);
            break;
        }
    }
}
} // namespace ShotInfoStore
