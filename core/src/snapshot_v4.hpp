#pragma once
// Frozen copies of the state structs as they were in snapshot format v4
// (calls and family scent, before mate choice and wolf scent). Used only to
// read old save files and convert them. Never edit these: their memory
// layout must match the old files. Food and FoodPatch did not change.

#include <array>
#include <cstdint>

#include "veldt/vec2.hpp"

namespace veldt::v4 {

constexpr int kSectors = 5;
constexpr int kInputs = 40;
constexpr int kOutputs = 7;
constexpr int kMaxHidden = 24;
constexpr int kWolfSectors = 5;
constexpr int kWolfInputs = 12;
constexpr int kWolfHidden = 8;
constexpr int kWolfOutputs = 3;

struct Config {
    uint64_t seed = 1;

    // --- Time -------------------------------------------------------------
    float ticks_per_second = 30.0f;   // fixed timestep, dt = 1 / ticks_per_second
    float seconds_per_day = 120.0f;   // one simulated "day"

    // --- World ------------------------------------------------------------
    float world_size = 160.0f;        // square arena with walls

    // --- Food -------------------------------------------------------------
    // Food grows in fertile patches that drift around and wax and wane, so a
    // fixed route never stays good. A small share falls anywhere.
    int   patch_count = 7;
    float patch_radius = 12.0f;
    float patch_drift = 0.25f;        // max drift speed of a patch centre
    float season_days = 4.0f;         // period of each patch's richness cycle
    float background_food_share = 0.15f;
    // Curriculum: plenty of food at first so random brains survive long
    // enough for selection to start, then scarcer.
    float food_rate_start = 40.0f;    // pellets per second at day 0
    float food_rate_end = 16.0f;      // pellets per second after the curriculum
    float curriculum_days = 8.0f;
    float food_energy = 12.0f;
    float food_lifetime_days = 1.5f;
    int   initial_food = 1500;
    int   max_food = 3000;

    // --- Population -------------------------------------------------------
    int  initial_creatures = 150;
    int  min_creatures = 30;          // below this, reseed from the hall of fame
    int  max_creatures = 400;         // reproduction fails above this
    bool heredity = true;             // false = control run: offspring get random brains
    int  hall_of_fame_size = 48;

    // --- Body -------------------------------------------------------------
    float max_speed = 5.0f;           // units/s at speed gene 1
    float turn_rate = 3.5f;           // rad/s at full turn
    float base_radius = 0.8f;         // at size gene 1
    float energy_capacity = 100.0f;   // at size gene 1 (scales with size^2)
    float base_metabolism = 1.0f;     // energy/s at size 1 (scales with size^1.5)
    float neuron_cost = 0.015f;       // energy/s per active hidden neuron
    float vision_cost = 0.01f;        // energy/s per unit of vision range
    float move_cost = 0.8f;           // energy/s at full thrust, size 1, speed 1
    float bite_cost = 0.1f;           // energy/s while biting
    float rest_factor = 0.5f;         // metabolism multiplier while resting
    float lifespan_days = 5.0f;
    float maturity_days = 0.5f;
    float fov = 2.4f;                 // radians, split into kSectors vision sectors
    float scent_range = 20.0f;

    // --- Health ------------------------------------------------------------
    float health_capacity = 100.0f;   // at size 1 (scales with size^2)
    float health_regen = 2.0f;        // health/s (doubled while resting)
    float regen_energy_cost = 0.5f;   // energy per point of health regrown
    float creature_bite_dps = 12.0f;  // damage per second a biting creature deals to a wolf (scales with size)

    // --- Calls ---------------------------------------------------------------
    // A creature can call (the signal actuator). Others hear calls with two
    // ears, so they can tell the direction, and sense whether the caller is
    // family. Calling costs energy, so it only lasts if it pays.
    float call_cost = 0.3f;           // energy/s at full loudness
    float hearing_range = 30.0f;

    // --- Wolves -------------------------------------------------------------
    // Background predators on small brains. They arrive once the creatures
    // have had a few days to get going, and the hall of fame keeps at least
    // min_wolves around so neither side wipes the other out for good.
    bool  wolves_enabled = true;
    float wolves_from_day = 3.0f;
    int   min_wolves = 4;
    int   max_wolves = 12;
    float wolf_reseed_interval_s = 5.0f;
    float wolf_radius = 1.1f;
    float wolf_max_speed = 5.5f;      // creatures top out near 5, so a chase is close
    float wolf_turn_rate = 2.5f;      // but wolves turn more slowly
    float wolf_vision = 16.0f;
    float wolf_fov = 3.0f;
    float wolf_capacity = 300.0f;
    float wolf_start_energy = 200.0f;
    float wolf_metabolism = 0.6f;     // energy/s
    float wolf_move_cost = 0.6f;      // energy/s at full thrust
    float wolf_health = 100.0f;
    float wolf_regen = 1.0f;
    float wolf_bite_damage = 30.0f;
    float wolf_bite_cooldown_s = 0.7f;
    float wolf_bite_cost = 0.5f;
    float wolf_kill_energy = 90.0f;   // at prey size 1 (scales with size^2)
    float wolf_repro_energy = 240.0f;
    float wolf_child_energy = 100.0f;
    float wolf_repro_cooldown_days = 1.0f;
    float wolf_maturity_days = 1.0f;
    float wolf_lifespan_days = 8.0f;
    float wolf_mutation_scale = 0.5f; // guardrail: wolves evolve at half the step size
    int   wolf_think_every = 6;       // ticks between wolf brain updates (5 per second)
    int   wolf_hall_of_fame_size = 16;

    // --- Reproduction -----------------------------------------------------
    // Fewer, better-fed children: a parent must be well fed, gives most of
    // its energy away, and waits between litters. This makes each life last
    // longer (about 2 minutes on average instead of 40 s), so dangers met
    // during a life, like wolves, matter to who gets to breed.
    float repro_energy_fraction = 0.85f; // need this share of capacity to breed
    float child_energy_share = 0.6f;     // share of parent's energy given away
    float repro_efficiency = 0.85f;      // share of that which reaches the child
    float repro_cooldown_s = 40.0f;

    // --- Mutation ---------------------------------------------------------
    float mut_weight_prob = 0.05f;    // chance each weight is nudged
    float mut_weight_sigma = 0.3f;
    float mut_weight_reset_prob = 0.005f;
    float mut_hidden_prob = 0.05f;    // chance hidden count changes by +-1
    float mut_body_sigma = 0.05f;

    // --- Stats ------------------------------------------------------------
    int stats_interval_ticks = 300;   // one sample every 10 simulated seconds

};

struct Genome {
    std::array<float, kMaxHidden * kInputs> w_in{};     // [hidden][input]
    std::array<float, kMaxHidden * kMaxHidden> w_rec{};  // [hidden][hidden]
    std::array<float, kMaxHidden> b_hidden{};
    std::array<float, kOutputs * kMaxHidden> w_out{};    // [output][hidden]
    std::array<float, kOutputs * kInputs> w_direct{};    // [output][input]
    std::array<float, kOutputs> b_out{};

    int hidden = 8;        // active hidden neurons
    float size = 1.0f;     // body scale: radius, capacity, metabolism
    float speed = 1.0f;    // leg gene: top speed vs movement cost
    float vision = 14.0f;  // sight range, costs energy
    float hue = 0.0f;      // neutral marker in [0,1), drifts; shows lineages
    // Family scent: a neutral marker that drifts fast enough to tell close
    // relatives from distant ones. Others sense it as kinship.
    std::array<float, 3> kin_tag{};

    // Mean absolute difference over active weights and body genes.
    // 1 for identical family scent, about 0.8 for siblings, near 0 for
    // creatures more than about 15 generations apart.
};

struct Brain {
    std::array<float, kMaxHidden> h{};    // hidden state, carried between ticks
    std::array<float, kOutputs> raw{};    // pre-activation outputs from the last step

    // Runs one step. Writes raw outputs into `raw` and returns them.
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
};

struct WolfGenome {
    std::array<float, kWolfHidden * kWolfInputs> w_in{};
    std::array<float, kWolfHidden * kWolfHidden> w_rec{};
    std::array<float, kWolfHidden> b_hidden{};
    std::array<float, kWolfOutputs * kWolfHidden> w_out{};
    std::array<float, kWolfOutputs * kWolfInputs> w_direct{};
    std::array<float, kWolfOutputs> b_out{};

    // A starting instinct for new wolves: turn toward the nearest prey, run,
    // and bite when it is close and straight ahead, plus random variation.
    // Evolution can reshape all of it. Wolves are background wildlife, so
    // unlike the main creatures they are allowed to start with a hunting prior.
};

struct WolfBrain {
    std::array<float, kWolfHidden> h{};
    std::array<float, kWolfOutputs> raw{};
};

struct Wolf {
    uint64_t id = 0;
    uint64_t parent_id = 0;
    uint32_t generation = 0;
    WolfGenome genome;
    WolfBrain brain;

    Vec2 pos;
    float heading = 0.0f;
    float speed = 0.0f;
    float energy = 0.0f;
    float health = 0.0f;
    float age_s = 0.0f;
    float bite_cooldown_s = 0.0f;
    float repro_cooldown_s = 0.0f;
    float pain = 0.0f;   // 1 when just bitten, fades

    std::array<float, kWolfOutputs> act{};  // thrust, turn, bite (after activation)
    bool bit = false;                       // landed a bite this tick (for the viewer)
    uint32_t kills = 0;
    uint32_t children = 0;
    bool alive = true;
};

struct WolfHallOfFameEntry {
    float score = 0.0f;
    uint32_t generation = 0;
    WolfGenome genome;
};

}  // namespace veldt::v4
