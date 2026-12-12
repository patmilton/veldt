#pragma once
// Saved families: a set of genomes taken from a world, written to a small
// file, to found new worlds with. See World::founded.

#include <optional>
#include <string>
#include <vector>

#include "veldt/genome.hpp"

namespace veldt {

struct FamilyFile {
    std::string name;
    float from_day = 0.0f;           // the day in the source world when it was saved
    uint32_t generation = 0;         // generation of the creature it was saved from
    float hue = 0.0f;                // family colour
    std::vector<Genome> genomes;
};

bool save_family(const std::string& path, const FamilyFile& f, std::string* error = nullptr);
std::optional<FamilyFile> load_family(const std::string& path, std::string* error = nullptr);

}  // namespace veldt
