#pragma once
#include <algorithm>
#include <cctype>
#include <filesystem>
#include <fstream>
#include <string>
#include <vector>

// Tags are kept as text, separated by commas. Upper and lower case are the same.
namespace ShotTags {
constexpr const char* Difficulty[] = {"Easy", "Medium", "Hard"};
constexpr const char* Common[] = { // The ones everybody starts with. All of them can be deleted.
    "Dribble", "Single jump", "Fast aerial", "Power shot", "Air dribble", "Neutral position", "Flip reset", "Ceiling shot",
    "Reset to neutral", "Rapid reset", "Speed flip", "Half flip", "Flip cancel", "Stall", "Wave dash", "Freestyle", "Pinch",
    "Double tap", "Spinning", "Flick", "Pre-flip", "Scoop", "Musty", "Backboard read", "Sidewall read", "Redirect",
    "Corner read", "Psycho", "Pop reset", "Heli reset", "BB reset", "Maktuf", "Beautiful musty", "Clear", "Finish"};
constexpr std::size_t MaxTag = 30, MaxKnown = 200;
using List = std::vector<std::string>;

inline bool Same(const std::string& a, const std::string& b) {
    return a.size() == b.size() && std::equal(a.begin(), a.end(), b.begin(), [](unsigned char x, unsigned char y) {
        return std::tolower(x) == std::tolower(y); });
}

inline bool Has(const List& tags, const std::string& tag) {
    return std::any_of(tags.begin(), tags.end(), [&tag](const std::string& t) { return Same(t, tag); });
}

inline List Split(const std::string& text) {
    List tags;
    for (std::size_t start = 0; start <= text.size();) {
        const std::size_t end = std::min(text.find(',', start), text.size());
        const std::string tag = text.substr(start, end - start);
        const auto first = tag.find_first_not_of(' ');
        if (first != std::string::npos) {
            const std::string clean = tag.substr(first, tag.find_last_not_of(' ') - first + 1);
            if (!Has(tags, clean)) tags.push_back(clean);
        }
        start = end + 1;
    }
    return tags;
}

inline std::string Join(const List& tags) {
    std::string text;
    for (const auto& tag : tags) text += (text.empty() ? "" : ", ") + tag;
    return text;
}

// 0 to 2 for easy to hard, or -1.
inline int DifficultyOf(const List& tags) {
    for (int i = 0; i < 3; i++) if (Has(tags, Difficulty[i])) return i;
    return -1;
}

inline void Remove(List& tags, const std::string& tag) {
    tags.erase(std::remove_if(tags.begin(), tags.end(), [&tag](const std::string& t) { return Same(t, tag); }), tags.end());
}

// A shot has only one difficulty.
inline void Add(List& tags, const std::string& tag) {
    if (Has(tags, tag)) return;
    const bool difficulty = std::any_of(std::begin(Difficulty), std::end(Difficulty), [&tag](const char* d) { return Same(d, tag); });
    if (difficulty) for (const char* d : Difficulty) Remove(tags, d);
    tags.insert(difficulty ? tags.begin() : tags.end(), tag);
}

// "Flick" becomes "Flick 2", and "Flick 2" becomes "Flick 3".
template<class Taken>
std::string NextName(const std::string& name, Taken taken) {
    std::string base = name;
    const auto space = name.find_last_of(' ');
    if (space != std::string::npos && space > 0 && space + 1 < name.size() && name.size() - space <= 4 &&
        name.find_first_not_of("0123456789", space + 1) == std::string::npos) {
        base = name.substr(0, space);
    }
    int n = 2;
    while (taken(base + " " + std::to_string(n))) n++;
    return base + " " + std::to_string(n);
}

// Applies the difference between two lists to another one.
inline List Change(List tags, const List& before, const List& after) {
    for (const auto& tag : before) if (!Has(after, tag)) Remove(tags, tag);
    for (const auto& tag : after) if (!Has(before, tag)) Add(tags, tag);
    return tags;
}

inline bool IsDifficulty(const std::string& tag) {
    return std::any_of(std::begin(Difficulty), std::end(Difficulty), [&tag](const char* d) { return Same(d, tag); });
}

inline std::size_t Find(const List& tags, const std::string& tag) {
    return static_cast<std::size_t>(std::find_if(tags.begin(), tags.end(), [&tag](const std::string& t) { return Same(t, tag); }) - tags.begin());
}

// One tag from what somebody typed, or "" if it can't be one.
inline std::string Clean(std::string text) {
    for (char& c : text) if (c == ',' || static_cast<unsigned char>(c) < 32 || c == 127) c = ' ';
    const auto first = text.find_first_not_of(' ');
    text = first == std::string::npos ? "" : text.substr(first, text.find_last_not_of(' ') - first + 1);
    if (text.size() > MaxTag) {
        std::size_t end = MaxTag; // Not in the middle of a character.
        while (end > 0 && (static_cast<unsigned char>(text[end]) & 0xC0) == 0x80) --end;
        text.resize(text.find_last_not_of(' ', end - 1) + 1);
    }
    return IsDifficulty(text) ? "" : text;
}

// Adds a tag to the list, or moves it. It goes before another one, or to the end.
inline void PlaceKnown(List& tags, const std::string& tag, const std::string& before) {
    if (tag.empty() || Same(tag, before) || (!Has(tags, tag) && tags.size() >= MaxKnown)) return;
    const std::size_t was = Find(tags, tag);
    const std::string name = was < tags.size() ? tags[was] : tag;
    Remove(tags, tag);
    tags.insert(tags.begin() + static_cast<std::ptrdiff_t>(Find(tags, before)), name);
}

// The tags to choose from, one on each line. Without a file it is the common ones.
inline List ReadKnown(const std::filesystem::path& path) {
    std::ifstream in(path, std::ios::binary);
    std::string line;
    if (!in || !std::getline(in, line) || line != "FPCTAGS1") return List(std::begin(Common), std::end(Common));
    List tags;
    while (tags.size() < MaxKnown && std::getline(in, line)) {
        const std::string tag = Clean(line);
        if (!tag.empty() && !Has(tags, tag)) tags.push_back(tag);
    }
    return tags;
}

inline bool WriteKnown(const std::filesystem::path& path, const List& tags) {
    std::error_code ec;
    auto temp = path;
    temp += ".tmp";
    {
        std::ofstream out(temp, std::ios::binary | std::ios::trunc);
        out << "FPCTAGS1\n";
        for (const auto& tag : tags) out << tag << '\n';
        out.close();
        if (!out) {
            std::filesystem::remove(temp, ec);
            return false;
        }
    }
    std::filesystem::rename(temp, path, ec);
    return !ec;
}
}
