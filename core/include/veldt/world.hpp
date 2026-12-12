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
#include "veldt/grazer.hpp"
#include "veldt/rng.hpp"
#include "veldt/spatial_hash.hpp"
#include "veldt/vec2.hpp"
#include "veldt/wolf.hpp"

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
    uint64_t parent2_id = 0;   // the other parent, 0 if bred alone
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
    float max_health = 100.0f;

    float health = 100.0f;
    float pain = 0.0f;  // 1 just after a wolf bite, fades over half a second

    // Per-tick sensory flags.
    bool bumped = false;
    bool ate = false;

    // Actuator outputs after activation, from the last think step.
    std::array<float, kOutputs> act{};

    // Lifetime record.
    uint32_t food_eaten = 0;
    uint32_t children = 0;
    uint32_t mates = 0;        // children had with a partner
    bool alive = true;
    bool killed_by_wolf = false;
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
    // Wolves.
    int wolves = 0;
    int wolf_kills = 0;       // creatures killed by wolves in the window
    int wolves_killed = 0;    // wolves killed by creatures in the window
    float wolf_mean_generation = 0.0f;
    // Grouping: mean distance from each creature to its nearest neighbour.
    float mean_neighbor_dist = 0.0f;
    // Calls: share of all creatures calling, and share calling among those
    // that can sense a wolf. If the second is higher, calls mean "wolf".
    float calling_share = 0.0f;
    float calling_near_wolf_share = 0.0f;
    // How related each creature is to its nearest neighbour, on average.
    float mean_neighbor_kinship = 0.0f;
    // Seasons.
    float food_rate = 0.0f;   // pellets grown per second at this moment
    // Grazers.
    int grazers = 0;
    int grazers_caught = 0;   // by wolves, in the window
    int grazers_hunted = 0;   // by creatures, in the window
    float warmth = 0.0f;      // +1 midsummer, -1 midwinter
    int year_event = 0;       // 0 none, 1 drought, 2 hard winter
    // Share of births in the window that had two parents.
    float two_parent_share = 0.0f;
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
    // Seasons. Year phase 0 is the start of spring; 0.25 midsummer, 0.75
    // midwinter. warmth() is +1 in midsummer and -1 in midwinter.
    float year_phase() const;
    float warmth() const;
    int year() const;
    // This year's event: 0 none, 1 drought, 2 hard winter.
    int year_event() const { return year_event_; }
    // Food grown per second right now, after curriculum, season and event.
    float food_rate() const;
    // 0 at the start of a new world, 1 once the curriculum is over.
    float curriculum() const;

    const std::vector<Creature>& creatures() const { return creatures_; }
    const std::vector<Food>& food() const { return food_; }
    const std::vector<FoodPatch>& patches() const { return patches_; }
    const std::vector<StatsSample>& stats() const { return stats_; }
    const std::vector<HallOfFameEntry>& hall_of_fame() const { return hall_of_fame_; }
    const std::vector<Wolf>& wolves() const { return wolves_; }
    const std::vector<Grazer>& grazers() const { return grazers_; }
    uint64_t total_grazers_caught() const { return total_grazers_caught_; }
    uint64_t total_grazers_hunted() const { return total_grazers_hunted_; }
    uint64_t total_wolf_kills() const { return total_wolf_kills_; }
    uint64_t total_wolves_killed() const { return total_wolves_killed_; }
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
    uint64_t add_wolf(const WolfGenome& g, Vec2 pos, float heading, uint32_t generation = 0, uint64_t parent_id = 0);
    uint64_t add_grazer(const WolfGenome& g, Vec2 pos, float heading, uint32_t generation = 0, uint64_t parent_id = 0);

private:
    struct NoInit {};
    World(const Config& cfg, NoInit);

    void update_patches(float dt);
    void spawn_food(float dt);
    Vec2 random_food_position();
    void think(Creature& c);
    void act(Creature& c, float dt);
    void try_reproduce(Creature& c);
    bool ready_to_breed(const Creature& c) const;
    bool can_mate(const Creature& c) const;
    Creature* find_mate(const Creature& c);
    void drop_carcass(Vec2 at);
    void resolve_collisions();
    void metabolize(Creature& c, float dt);
    void consider_hall_of_fame(const Creature& c);
    void think_wolf(Wolf& w);
    void act_wolf(Wolf& w, float dt);
    void metabolize_wolf(Wolf& w, float dt);
    void consider_wolf_hall_of_fame(const Wolf& w);
    void reseed_wolves(float dt);
    bool wolves_active() const;
    bool grazers_active() const;
    void think_grazer(Grazer& g);
    void act_grazer(Grazer& g, float dt);
    void metabolize_grazer(Grazer& g, float dt);
    void consider_grazer_hall_of_fame(const Grazer& g);
    void reseed_grazers(float dt);
    void drop_meat(Vec2 at, int pellets);
    void reseed_if_needed();
    void record_stats();
    Vec2 clamp_to_world(Vec2 p, float r, bool* hit) const;

    Config cfg_;
    Rng rng_;
    uint64_t tick_ = 0;
    uint64_t next_id_ = 1;

    std::vector<Creature> creatures_;
    std::vector<Creature> births_;  // appended after the act phase
    std::vector<float> call_loud_;
    std::vector<uint8_t> willing_;  // ready and wanting to breed at the start of the tick (derived, not saved)  // loudness of each creature's call at the start of the tick (derived, not saved)
    std::vector<Food> food_;
    std::vector<FoodPatch> patches_;
    std::vector<HallOfFameEntry> hall_of_fame_;
    std::vector<StatsSample> stats_;
    std::vector<Wolf> wolves_;
    std::vector<Wolf> wolf_births_;
    std::vector<WolfHallOfFameEntry> wolf_hall_of_fame_;
    std::vector<Grazer> grazers_;
    std::vector<Grazer> grazer_births_;
    std::vector<WolfHallOfFameEntry> grazer_hall_of_fame_;
    float grazer_reseed_timer_ = 0.0f;
    int win_grazers_caught_ = 0, win_grazers_hunted_ = 0;
    uint64_t total_grazers_caught_ = 0, total_grazers_hunted_ = 0;
    float wolf_reseed_timer_ = 0.0f;

    SpatialHash food_hash_;
    SpatialHash creature_hash_;
    SpatialHash grazer_hash_;
    float food_accumulator_ = 0.0f;
    int year_event_ = 0;
    int year_event_for_ = -1;  // the year year_event_ was rolled for

    // Window accumulators for stats.
    uint64_t win_eaten_ = 0;
    uint64_t win_creature_ticks_ = 0;
    int win_births_ = 0;
    int win_two_parent_births_ = 0;
    int win_deaths_ = 0;
    int win_reseeds_ = 0;
    uint64_t total_births_ = 0;
    uint64_t total_reseeds_ = 0;
    int win_wolf_kills_ = 0;
    int win_wolves_killed_ = 0;
    uint64_t total_wolf_kills_ = 0;
    uint64_t total_wolves_killed_ = 0;

};

}  // namespace veldt
