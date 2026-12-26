#pragma once
#include <string>
#include <vector>

// The training packs the game keeps on this computer: favorites, your own, and
// the ones you opened last. Only reads, and only when the menu asks for it.
namespace TrainingFiles {
struct Shot {
    float ball[3] = {}, ballSpeed[3] = {}, car[3] = {}, carSpeed[3] = {};
    int carRotation[3] = {}; // Pitch, yaw, roll.
};
struct Pack {
    std::string name;
    std::string code; // Packs that were never published have none.
    std::string creator;
    std::string file; // Only the file name.
    int shots = 0;
    bool own = false;
    bool goalie = false;
    std::vector<Shot> list; // Only if asked for.
};
bool Read(const std::string& fileBytes, Pack& pack, bool withShots = false);
std::vector<Pack> List(); // By name, each code once. Favorites and your own.
// With its shots. Looks for the file name if there is one, otherwise for the code.
bool Find(const std::string& code, const std::string& file, Pack& pack, bool onlyRecent = false);
} // namespace TrainingFiles
