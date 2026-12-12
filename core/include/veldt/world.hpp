#pragma once
// The Phase 0 world: a walled 2D arena with drifting food patches and
// evolving creatures. Single-threaded and deterministic: the same Config
// (including seed) always produces the same sequence of states.

#include <array>
#include <cstdint>
#include <optional>
#include <string>
#include <vector>

#include "veldt/brain.hpp"
#include "veldt/config.hpp"
#include "veldt/genome.hpp"
#include "veldt/rng.hpp"
#include "veldt/spatial_hash.hpp"
#include "veldt/vec2.hpp"

namespace veldt {

struct Food {
    Vec2 pos;
    float age_s = 0.0f;
    bool alive = true;
};

struct FoodPatch {
    Vec2 center;
    Vec2 velocity;
    float phase = 0.0f;     // offset in the season cycle
    float richness = 1.0f;  // current share weight, recomputed every tick
};

struct Creature {
    uint64_t id = 0;
    uint64_t parent_id = 0;
    uint32_t generation = 0;
    Genome genome;
    Brain brain;

    Vec2 pos;
    float heading = 0.0f;  // radians
    float speed = 0.0f;    // current forward speed
    float energy = 0.0f;
    float age_s = 0.0f;
    float repro_cooldown_s = 0.0f;

    // Derived from genes at birth.
    float radius = 0.8f;
    float capacity = 100.0f;

    // Per-tick sensory flags.
    bool bumped = false;
    bool ate = false;

    // Actuator outputs after activation, from the last think step.
    std::array<float, kOutputs> act{};

    // Lifetime record.
    uint32_t food_eaten = 0;
    uint32_t children = 0;
    bool alive = true;
};

struct HallOfFameEntry {
    float score = 0.0f;
    uint32_t generation = 0;
    Genome genome;
};

struct StatsSample {
    uint64_t tick = 0;
    float day = 0.0f;
    int population = 0;
    int food = 0;
    // Counts within the sample window.
    int births = 0;
    int deaths = 0;
    int reseeds = 0;
    // Foraging skill: pellets eaten per creature per simulated minute.
    float food_per_creature_min = 0.0f;
    float mean_generation = 0.0f;
    uint32_t max_generation = 0;
    float mean_hidden = 0.0f;
    float mean_size = 0.0f;
    float mean_speed = 0.0f;
    float mean_vision = 0.0f;
    float mean_energy_frac = 0.0f;
};

class World {
public:
    explicit World(const Config& cfg);

    void step();
    void run_ticks(uint64_t n);

    const Config& config() const { return cfg_; }
    uint64_t tick() const { return tick_; }
    float time_s() const { return static_cast<float>(tick_) / cfg_.ticks_per_second; }
    float day() const { return time_s() / cfg_.seconds_per_day; }

    const std::vector<Creature>& creatures() const { return creatures_; }
    const std::vector<Food>& food() const { return food_; }
    const std::vector<FoodPatch>& patches() const { return patches_; }
    const std::vector<StatsSample>& stats() const { return stats_; }
    const std::vector<HallOfFameEntry>& hall_of_fame() const { return hall_of_fame_; }
    uint64_t total_births() const { return total_births_; }
    uint64_t total_reseeds() const { return total_reseeds_; }

    // FNV-1a hash of the full dynamic state. Equal hashes on two runs mean
    // the runs are (with overwhelming likelihood) identical.
    uint64_t hash() const;

    // Snapshot of the complete state. Loading a snapshot and stepping on gives
    // exactly the same world as never having stopped. The format is a raw
    // binary dump for this build and machine, not a portable file format.
    bool save(const std::string& path, std::string* error = nullptr) const;
    static std::optional<World> load(const std::string& path, std::string* error = nullptr);

    // Setup helpers for tests and, later, god tools.
    uint64_t add_creature(const Genome& g, Vec2 pos, float heading, float energy_fraction,
                          uint32_t generation = 0, uint64_t parent_id = 0);
    void add_food(Vec2 pos);

private:
    struct NoInit {};
    World(const Config& cfg, NoInit);

    void update_patches(float dt);
    void spawn_food(float dt);
    Vec2 random_food_position();
    void think(Creature& c);
    void act(Creature& c, float dt);
    void try_reproduce(Creature& c);
    void resolve_collisions();
    void metabolize(Creature& c, float dt);
    void consider_hall_of_fame(const Creature& c);
    void reseed_if_needed();
    void record_stats();
    Vec2 clamp_to_world(Vec2 p, float r, bool* hit) const;

    Config cfg_;
    Rng rng_;
    uint64_t tick_ = 0;
    uint64_t next_id_ = 1;

    std::vector<Creature> creatures_;
    std::vector<Creature> births_;  // appended after the act phase
    std::vector<Food> food_;
    std::vector<FoodPatch> patches_;
    std::vector<HallOfFameEntry> hall_of_fame_;
    std::vector<StatsSample> stats_;

    SpatialHash food_hash_;
    SpatialHash creature_hash_;
    float food_accumulator_ = 0.0f;

    // Window accumulators for stats.
    uint64_t win_eaten_ = 0;
    uint64_t win_creature_ticks_ = 0;
    int win_births_ = 0;
    int win_deaths_ = 0;
    int win_reseeds_ = 0;
    uint64_t total_births_ = 0;
    uint64_t total_reseeds_ = 0;
};

}  // namespace veldt
