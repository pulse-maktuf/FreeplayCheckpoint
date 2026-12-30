#pragma once
// Which skill a shot trains, from its tags, or else from the name of its shot pack or block.
// Everybody names those differently, so it looks for words.
#include <cctype>
#include <string>
#include <vector>

namespace Skills {
enum Skill { None = 0, Aerials, ToNeutral, Finishes, Ceiling, FlipResets, Mustys, Dashes, Reads, Ground };
constexpr int Count = Ground + 1;
inline int Bit(int skill) { return skill > None && skill < Count ? 1 << skill : 0; }
constexpr int Every = (1 << Count) - 2;

inline const char* Name(int skill) {
    constexpr const char* names[Count] = {"Every skill", "Aerials", "Resets to neutral", "Finishes", "Ceiling shots", "Flip resets",
        "Mustys, flicks", "Flips, dashes", "Reads, redirects", "Ground shots"};
    return names[skill < 0 || skill >= Count ? 0 : skill];
}

// The only one in there, or None.
inline int Single(int skills) {
    for (int skill = 1; skill < Count; ++skill) if (skills == Bit(skill)) return skill;
    return None;
}

constexpr int NeedBothSides = (1 << Aerials) | (1 << Finishes);

// Whether a word of the text starts like this one. Expects lower case, with single spaces instead of dashes.
inline bool Has(const std::string& text, const char* word) {
    for (std::size_t at = text.find(word); at != std::string::npos; at = text.find(word, at + 1))
        if (at == 0 || !std::isalnum(static_cast<unsigned char>(text[at - 1]))) return true;
    return false;
}

inline int InText(const std::string& original) {
    std::string text;
    for (unsigned char c : original) text += c == '-' || c == '_' ? ' ' : static_cast<char>(std::tolower(c));
    int found = 0;
    const auto any = [&text](std::initializer_list<const char*> words) {
        for (const char* word : words) if (Has(text, word)) return true;
        return false;
    };
    const bool air = any({"air dribble", "airdribble"});
    const bool neutral = any({"to neutral", "back to neutral"});
    if (air || any({"aerial", "air roll", "airroll", "takeoff", "single jump"})) found |= Bit(Aerials);
    if (neutral) found |= Bit(ToNeutral);
    if (any({"finish", "double tap"})) found |= Bit(Finishes);
    if (any({"ceiling"})) found |= Bit(Ceiling);
    if (!neutral && any({"reset"})) found |= Bit(FlipResets);
    if (any({"musty", "flick", "scoop"})) found |= Bit(Mustys);
    if (any({"dash", "wavedash", "flip cancel", "flip control", "half flip", "halfflip", "speed flip", "speedflip", "stall", "recover", "movement"})) found |= Bit(Dashes);
    if (any({"read", "reads", "redirect"}) && !any({"ready"})) found |= Bit(Reads);
    if ((!air && any({"dribble"})) || any({"power shot", "powershot", "ground"})) found |= Bit(Ground);
    return found;
}

inline int Of(const std::vector<std::string>& tags, const std::string& pack, const std::string& block) {
    int found = 0;
    for (const auto& tag : tags) found |= InText(tag);
    if (found == 0) found = InText(pack);
    return found == 0 ? InText(block) : found;
}
} // namespace Skills
