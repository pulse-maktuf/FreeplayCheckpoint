#pragma once
// The shot packs inside the plugin. The files are in the shotpacks folder and
// CheckpointPlugin.rc puts them in the DLL, in the same order as here.
#include <string>
#include <vector>

namespace BuiltInPacks {
inline constexpr int FirstResource = 201;

inline const std::vector<const char*>& Titles() {
    static const std::vector<const char*> titles = {"Air dribbles", "Resets"};
    return titles;
}
} // namespace BuiltInPacks

// The bytes of a pack, "" if there is none.
std::string builtInPack(size_t index);
