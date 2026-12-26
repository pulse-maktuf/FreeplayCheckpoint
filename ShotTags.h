#pragma once
#include <algorithm>
#include <cctype>
#include <string>
#include <vector>

// Tags are kept as text, separated by commas. Upper and lower case are the same.
namespace ShotTags {
constexpr const char* Difficulty[] = {"Easy", "Medium", "Hard"};
constexpr const char* Common[] = {
    "Ground", "Dribble", "Flick", "Power shot", "Flip cancel", "Wave dash", "Wall", "Aerial", "Fast aerial",
    "Air dribble", "Flip reset", "Double tap", "Backboard", "Redirect", "Ceiling", "Pinch", "Freestyle", "Finish", "Neutral position"};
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
}
