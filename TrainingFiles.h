#pragma once
#include <string>
#include <vector>

// The training packs the game keeps on this computer: favorites and your own.
// Only reads, and only when the menu asks for the list.
namespace TrainingFiles {
struct Pack {
    std::string name;
    std::string code; // Packs that were never published have none, and are left out.
    int shots = 0;
    bool own = false;
};
bool Read(const std::string& fileBytes, Pack& pack);
std::vector<Pack> List(); // By name, each code once.
} // namespace TrainingFiles
