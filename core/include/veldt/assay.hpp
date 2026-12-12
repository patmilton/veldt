#pragma once
// Foraging assay: a standard test of foraging skill that does not depend on
// how crowded or food-rich the live world happens to be.
//
// Each genome is placed alone in a fresh arena with evenly scattered food and
// runs for a fixed time without reproducing. The score is pellets eaten. The
// same assay seeds are used for every genome, so scores are directly
// comparable between populations (for example evolved vs. random brains).

#include <cstdint>
#include <vector>

#include "veldt/config.hpp"
#include "veldt/genome.hpp"

namespace veldt {

struct AssaySettings {
    float seconds = 60.0f;
    int food = 500;            // pellets scattered over the whole arena
    float start_energy = 0.5f; // share of capacity at the start
    int trials = 3;            // arenas per genome (different food layouts)
    uint64_t seed = 991;
};

// Pellets eaten, averaged over the trials.
float forage_assay(const Genome& g, const Config& base, const AssaySettings& s = {});

struct AssaySummary {
    float mean = 0.0f;
    float median = 0.0f;
    float top_quartile = 0.0f;  // mean of the best 25 %
    float share_eating = 0.0f;  // share of genomes that ate at least one pellet
};

AssaySummary summarize_assay(const std::vector<Genome>& genomes, const Config& base,
                             const AssaySettings& s = {});

}  // namespace veldt
