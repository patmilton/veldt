#include "veldt/assay.hpp"

#include <algorithm>

#include "veldt/world.hpp"

namespace veldt {

float forage_assay(const Genome& g, const Config& base, const AssaySettings& s) {
    double total = 0.0;
    for (int trial = 0; trial < s.trials; ++trial) {
        Config cfg = base;
        cfg.seed = s.seed + static_cast<uint64_t>(trial) * 7919u;
        cfg.initial_creatures = 0;
        cfg.min_creatures = 0;
        cfg.max_creatures = 1;   // no reproduction
        cfg.patch_count = 0;     // food evenly scattered
        cfg.background_food_share = 1.0f;
        cfg.initial_food = s.food;
        cfg.food_rate_start = cfg.food_rate_end = 0.0f;
        cfg.food_lifetime_days = 1e6f;
        cfg.stats_interval_ticks = 0;
        cfg.wolves_enabled = false;  // foraging skill only
        cfg.grazers_enabled = false;
        cfg.water = cfg.temperature = cfg.day_night = cfg.objects = cfg.terrain = false;  // foraging only
        cfg.seasons = false;
        World w(cfg);
        const float mid = cfg.world_size * 0.5f;
        w.add_creature(g, {mid, mid}, 0.0f, s.start_energy);
        const auto ticks = static_cast<uint64_t>(s.seconds * cfg.ticks_per_second);
        uint32_t eaten = 0;
        for (uint64_t t = 0; t < ticks && !w.creatures().empty(); ++t) {
            w.step();
            if (!w.creatures().empty()) eaten = w.creatures()[0].food_eaten;
        }
        total += eaten;
    }
    return static_cast<float>(total / std::max(1, s.trials));
}

AssaySummary summarize_assay(const std::vector<Genome>& genomes, const Config& base, const AssaySettings& s) {
    AssaySummary out;
    if (genomes.empty()) return out;
    std::vector<float> scores;
    scores.reserve(genomes.size());
    for (const auto& g : genomes) scores.push_back(forage_assay(g, base, s));
    std::sort(scores.begin(), scores.end());
    double sum = 0.0;
    int eating = 0;
    for (float v : scores) {
        sum += v;
        eating += v > 0.0f;
    }
    const size_t n = scores.size();
    out.mean = static_cast<float>(sum / static_cast<double>(n));
    out.median = scores[n / 2];
    const size_t q = std::max<size_t>(1, n / 4);
    double top = 0.0;
    for (size_t i = n - q; i < n; ++i) top += scores[i];
    out.top_quartile = static_cast<float>(top / static_cast<double>(q));
    out.share_eating = static_cast<float>(eating) / static_cast<float>(n);
    return out;
}

}  // namespace veldt
