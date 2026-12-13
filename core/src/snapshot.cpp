// World save and load.
//
// Format v2 is a straight binary dump of trivially copyable structs with a
// header and a version. Older versions are read through frozen copies of
// their structs (snapshot_v1.hpp) and converted, so worlds survive upgrades.
// v1 -> v2: creatures gained senses for wolves, health and pain. Their new
// input weights start at zero, so evolved behaviour carries over unchanged
// until evolution finds a use for the new senses.

#include <cstddef>
#include <cstring>
#include <fstream>
#include <type_traits>

#include "snapshot_v1.hpp"
#include "snapshot_v2.hpp"
#include "snapshot_v4.hpp"
#include "snapshot_v5.hpp"
#include "snapshot_v6.hpp"
#include "snapshot_v7.hpp"
#include "snapshot_v8.hpp"
#include "snapshot_v9.hpp"
#include "snapshot_v10.hpp"
#include "genome_convert.hpp"
#include "snapshot_v12.hpp"
#include "snapshot_v13.hpp"
#include "veldt/world.hpp"

namespace veldt {

namespace {

constexpr char kMagic[8] = {'V', 'E', 'L', 'D', 'T', 'S', 'N', 'P'};
// v3 has the same layout as v2; loading a v2 file applies the v3 balance.
// v4 adds calls and family scent (see the converter below).
// v5 adds mate choice and wolf scent (see its converter).
// v6 adds seasons, v7 grazers, v8 water, body state, objects and species,
// v9 lifetime learning, v10 trees and nuts, v11 soil and wind, v12 senses
// widened to 80 and tools by physical property, trees that age, v13 shelter
// and social senses.
constexpr uint32_t kVersion = 14;

static_assert(std::is_trivially_copyable_v<Config>);
static_assert(std::is_trivially_copyable_v<Creature>);
static_assert(std::is_trivially_copyable_v<Wolf>);
static_assert(std::is_trivially_copyable_v<Grazer>);
static_assert(std::is_trivially_copyable_v<Food>);
static_assert(std::is_trivially_copyable_v<FoodPatch>);
static_assert(std::is_trivially_copyable_v<HallOfFameEntry>);
static_assert(std::is_trivially_copyable_v<WolfHallOfFameEntry>);
static_assert(std::is_trivially_copyable_v<StatsSample>);
static_assert(std::is_trivially_copyable_v<Object>);
static_assert(std::is_trivially_copyable_v<Pond>);
static_assert(std::is_trivially_copyable_v<Species>);
static_assert(std::is_trivially_copyable_v<Tree>);

class Writer {
public:
    explicit Writer(std::ofstream& f) : f_(f) {}
    template <class T>
    void value(const T& v) { f_.write(reinterpret_cast<const char*>(&v), sizeof(T)); }
    template <class T>
    void vec(const std::vector<T>& v) {
        value(static_cast<uint64_t>(v.size()));
        if (!v.empty()) f_.write(reinterpret_cast<const char*>(v.data()), static_cast<std::streamsize>(sizeof(T) * v.size()));
    }
private:
    std::ofstream& f_;
};

class Reader {
public:
    explicit Reader(std::ifstream& f) : f_(f) {}
    template <class T>
    bool value(T& v) { return static_cast<bool>(f_.read(reinterpret_cast<char*>(&v), sizeof(T))); }
    template <class T>
    bool vec(std::vector<T>& v) {
        uint64_t n = 0;
        if (!value(n) || n > (1ull << 28)) return false;
        v.resize(static_cast<size_t>(n));
        if (n == 0) return true;
        return static_cast<bool>(f_.read(reinterpret_cast<char*>(v.data()), static_cast<std::streamsize>(sizeof(T) * n)));
    }
private:
    std::ifstream& f_;
};

void set_error(std::string* error, const std::string& msg) {
    if (error) *error = msg;
}

// Layout fingerprint: guards against loading a file written by a build whose
// structs differ without a version bump.
uint32_t layout_v14() {
    return static_cast<uint32_t>(sizeof(Config) * 31u + sizeof(Creature) * 7u + sizeof(Wolf) * 3u + sizeof(StatsSample) +
                                 sizeof(Grazer) * 5u + sizeof(Object) * 11u + sizeof(Species) * 13u + sizeof(Food) * 17u +
                                 sizeof(Tree) * 19u);
}
uint32_t layout_v13() {
    return static_cast<uint32_t>(sizeof(v13::Config) * 31u + sizeof(v13::Creature) * 7u + sizeof(v13::Wolf) * 3u +
                                 sizeof(v13::StatsSample) + sizeof(v13::Grazer) * 5u + sizeof(v13::Object) * 11u +
                                 sizeof(v13::Species) * 13u + sizeof(v13::Food) * 17u + sizeof(v13::Tree) * 19u);
}
uint32_t layout_v12() {
    return static_cast<uint32_t>(sizeof(v12::Config) * 31u + sizeof(v12::Creature) * 7u + sizeof(v12::Wolf) * 3u +
                                 sizeof(v12::StatsSample) + sizeof(v12::Grazer) * 5u + sizeof(v12::Object) * 11u +
                                 sizeof(v12::Species) * 13u + sizeof(v12::Food) * 17u + sizeof(v12::Tree) * 19u);
}
uint32_t layout_v11() {
    return static_cast<uint32_t>(sizeof(v11::Config) * 31u + sizeof(v11::Creature) * 7u + sizeof(v11::Wolf) * 3u +
                                 sizeof(v11::StatsSample) + sizeof(v11::Grazer) * 5u + sizeof(v11::Object) * 11u +
                                 sizeof(v11::Species) * 13u + sizeof(v11::Food) * 17u + sizeof(v11::Tree) * 19u);
}
uint32_t layout_v10() {
    return static_cast<uint32_t>(sizeof(v10::Config) * 31u + sizeof(v10::Creature) * 7u + sizeof(v10::Wolf) * 3u +
                                 sizeof(v10::StatsSample) + sizeof(v10::Grazer) * 5u + sizeof(v10::Object) * 11u +
                                 sizeof(v10::Species) * 13u + sizeof(v10::Food) * 17u + sizeof(v10::Tree) * 19u);
}
uint32_t layout_v9() {
    return static_cast<uint32_t>(sizeof(v9::Config) * 31u + sizeof(v9::Creature) * 7u + sizeof(v9::Wolf) * 3u +
                                 sizeof(v9::StatsSample) + sizeof(v9::Grazer) * 5u + sizeof(v9::Object) * 11u +
                                 sizeof(v9::Species) * 13u + sizeof(v9::Food) * 17u);
}
uint32_t layout_v8() {
    return static_cast<uint32_t>(sizeof(v8::Config) * 31u + sizeof(v8::Creature) * 7u + sizeof(v8::Wolf) * 3u +
                                 sizeof(v8::StatsSample) + sizeof(v8::Grazer) * 5u + sizeof(v8::Object) * 11u +
                                 sizeof(v8::Species) * 13u + sizeof(v8::Food) * 17u);
}
uint32_t layout_v7() {
    return static_cast<uint32_t>(sizeof(v7::Config) * 31u + sizeof(v7::Creature) * 7u + sizeof(v7::Wolf) * 3u +
                                 sizeof(v7::StatsSample) + sizeof(v7::Grazer) * 5u);
}
uint32_t layout_v6() {
    return static_cast<uint32_t>(sizeof(v6::Config) * 31u + sizeof(v6::Creature) * 7u + sizeof(v6::Wolf) * 3u +
                                 sizeof(v6::StatsSample));
}
uint32_t layout_v5() {
    return static_cast<uint32_t>(sizeof(v5::Config) * 31u + sizeof(v5::Creature) * 7u + sizeof(v5::Wolf) * 3u +
                                 sizeof(v5::StatsSample));
}
uint32_t layout_v4() {
    return static_cast<uint32_t>(sizeof(v4::Config) * 31u + sizeof(v4::Creature) * 7u + sizeof(v4::Wolf) * 3u +
                                 sizeof(v4::StatsSample));
}
uint32_t layout_v2() {
    return static_cast<uint32_t>(sizeof(v2::Config) * 31u + sizeof(v2::Creature) * 7u + sizeof(v4::Wolf) * 3u +
                                 sizeof(v2::StatsSample));
}
// v2 -> v3: slower, better-fed breeding. Only values still at the old
// defaults are changed, so a world someone tuned by hand keeps its numbers.
void apply_v3_balance(Config& c) {
    auto upd = [](float& v, float old_default, float new_default) {
        if (v == old_default) v = new_default;
    };
    upd(c.repro_energy_fraction, 0.5f, 0.85f);
    upd(c.child_energy_share, 0.4f, 0.6f);
    upd(c.repro_cooldown_s, 10.0f, 40.0f);
    upd(c.maturity_days, 0.25f, 0.5f);
}

uint32_t layout_v1() { return static_cast<uint32_t>(sizeof(v1::Creature)); }

// ---- v1 -> v2 conversion -----------------------------------------------------

Config convert(const v1::Config& o) {
    Config c;  // new fields keep their defaults
    c.seed = o.seed;
    c.ticks_per_second = o.ticks_per_second;
    c.seconds_per_day = o.seconds_per_day;
    c.world_size = o.world_size;
    c.patch_count = o.patch_count;
    c.patch_radius = o.patch_radius;
    c.patch_drift = o.patch_drift;
    c.season_days = o.season_days;
    c.background_food_share = o.background_food_share;
    c.food_rate_start = o.food_rate_start;
    c.food_rate_end = o.food_rate_end;
    c.curriculum_days = o.curriculum_days;
    c.food_energy = o.food_energy;
    c.food_lifetime_days = o.food_lifetime_days;
    c.initial_food = o.initial_food;
    c.max_food = o.max_food;
    c.initial_creatures = o.initial_creatures;
    c.min_creatures = o.min_creatures;
    c.max_creatures = o.max_creatures;
    c.heredity = o.heredity;
    c.hall_of_fame_size = o.hall_of_fame_size;
    c.max_speed = o.max_speed;
    c.turn_rate = o.turn_rate;
    c.base_radius = o.base_radius;
    c.energy_capacity = o.energy_capacity;
    c.base_metabolism = o.base_metabolism;
    c.neuron_cost = o.neuron_cost;
    c.vision_cost = o.vision_cost;
    c.move_cost = o.move_cost;
    c.bite_cost = o.bite_cost;
    c.rest_factor = o.rest_factor;
    c.lifespan_days = o.lifespan_days;
    c.maturity_days = o.maturity_days;
    c.fov = o.fov;
    c.scent_range = o.scent_range;
    c.repro_energy_fraction = o.repro_energy_fraction;
    c.child_energy_share = o.child_energy_share;
    c.repro_efficiency = o.repro_efficiency;
    c.repro_cooldown_s = o.repro_cooldown_s;
    c.mut_weight_prob = o.mut_weight_prob;
    c.mut_weight_sigma = o.mut_weight_sigma;
    c.mut_weight_reset_prob = o.mut_weight_reset_prob;
    c.mut_hidden_prob = o.mut_hidden_prob;
    c.mut_body_sigma = o.mut_body_sigma;
    c.stats_interval_ticks = o.stats_interval_ticks;
    return c;
}

Genome convert(const v1::Genome& o) {
    Genome g;  // new input weights start at zero
    for (int j = 0; j < kMaxHidden; ++j)
        for (int i = 0; i < v1::kInputs; ++i)
            g.w_in[static_cast<size_t>(j * kInputs + i)] = o.w_in[static_cast<size_t>(j * v1::kInputs + i)];
    g.w_rec = o.w_rec;
    g.b_hidden = o.b_hidden;
    g.w_out = o.w_out;
    for (int k = 0; k < kOutputs; ++k)
        for (int i = 0; i < v1::kInputs; ++i)
            g.w_direct[static_cast<size_t>(k * kInputs + i)] = o.w_direct[static_cast<size_t>(k * v1::kInputs + i)];
    g.b_out = o.b_out;
    g.hidden = o.hidden;
    g.size = o.size;
    g.speed = o.speed;
    g.vision = o.vision;
    g.hue = o.hue;
    return g;
}

Creature convert(const v1::Creature& o, const Config& cfg) {
    Creature c;
    c.id = o.id;
    c.parent_id = o.parent_id;
    c.generation = o.generation;
    c.pos = o.pos;
    c.heading = o.heading;
    c.speed = o.speed;
    c.energy = o.energy;
    c.age_s = o.age_s;
    c.repro_cooldown_s = o.repro_cooldown_s;
    c.radius = o.radius;
    c.capacity = o.capacity;
    c.bumped = o.bumped;
    c.ate = o.ate;
    c.act = o.act;
    c.food_eaten = o.food_eaten;
    c.children = o.children;
    c.alive = o.alive;
    c.genome = convert(o.genome);
    c.brain.h = o.brain.h;
    c.brain.raw = o.brain.raw;
    c.max_health = cfg.health_capacity * c.genome.size * c.genome.size;
    c.health = c.max_health;
    return c;
}

StatsSample convert(const v1::StatsSample& o) {
    StatsSample s;
    s.tick = o.tick;
    s.day = o.day;
    s.population = o.population;
    s.food = o.food;
    s.births = o.births;
    s.deaths = o.deaths;
    s.reseeds = o.reseeds;
    s.food_per_creature_min = o.food_per_creature_min;
    s.mean_generation = o.mean_generation;
    s.max_generation = o.max_generation;
    s.mean_hidden = o.mean_hidden;
    s.mean_size = o.mean_size;
    s.mean_speed = o.mean_speed;
    s.mean_vision = o.mean_vision;
    s.mean_energy_frac = o.mean_energy_frac;
    return s;
}


// ---- v2/v3 -> v4 conversion ----------------------------------------------------
// v4: creatures gained hearing, family scent and a family-scent gene, and
// brains got spare input columns. Old input weights keep their place, new
// ones start at zero. Everyone alive starts with the same family scent; it
// drifts apart within a few generations.

Config convert(const v2::Config& o) {
    Config c;  // new fields keep their defaults
    c.seed = o.seed;
    c.ticks_per_second = o.ticks_per_second;
    c.seconds_per_day = o.seconds_per_day;
    c.world_size = o.world_size;
    c.patch_count = o.patch_count;
    c.patch_radius = o.patch_radius;
    c.patch_drift = o.patch_drift;
    c.season_days = o.season_days;
    c.background_food_share = o.background_food_share;
    c.food_rate_start = o.food_rate_start;
    c.food_rate_end = o.food_rate_end;
    c.curriculum_days = o.curriculum_days;
    c.food_energy = o.food_energy;
    c.food_lifetime_days = o.food_lifetime_days;
    c.initial_food = o.initial_food;
    c.max_food = o.max_food;
    c.initial_creatures = o.initial_creatures;
    c.min_creatures = o.min_creatures;
    c.max_creatures = o.max_creatures;
    c.heredity = o.heredity;
    c.hall_of_fame_size = o.hall_of_fame_size;
    c.max_speed = o.max_speed;
    c.turn_rate = o.turn_rate;
    c.base_radius = o.base_radius;
    c.energy_capacity = o.energy_capacity;
    c.base_metabolism = o.base_metabolism;
    c.neuron_cost = o.neuron_cost;
    c.vision_cost = o.vision_cost;
    c.move_cost = o.move_cost;
    c.bite_cost = o.bite_cost;
    c.rest_factor = o.rest_factor;
    c.lifespan_days = o.lifespan_days;
    c.maturity_days = o.maturity_days;
    c.fov = o.fov;
    c.scent_range = o.scent_range;
    c.health_capacity = o.health_capacity;
    c.health_regen = o.health_regen;
    c.regen_energy_cost = o.regen_energy_cost;
    c.creature_bite_dps = o.creature_bite_dps;
    c.wolves_enabled = o.wolves_enabled;
    c.wolves_from_day = o.wolves_from_day;
    c.min_wolves = o.min_wolves;
    c.max_wolves = o.max_wolves;
    c.wolf_reseed_interval_s = o.wolf_reseed_interval_s;
    c.wolf_radius = o.wolf_radius;
    c.wolf_max_speed = o.wolf_max_speed;
    c.wolf_turn_rate = o.wolf_turn_rate;
    c.wolf_vision = o.wolf_vision;
    c.wolf_fov = o.wolf_fov;
    c.wolf_capacity = o.wolf_capacity;
    c.wolf_start_energy = o.wolf_start_energy;
    c.wolf_metabolism = o.wolf_metabolism;
    c.wolf_move_cost = o.wolf_move_cost;
    c.wolf_health = o.wolf_health;
    c.wolf_regen = o.wolf_regen;
    c.wolf_bite_damage = o.wolf_bite_damage;
    c.wolf_bite_cooldown_s = o.wolf_bite_cooldown_s;
    c.wolf_bite_cost = o.wolf_bite_cost;
    c.wolf_kill_energy = o.wolf_kill_energy;
    c.wolf_repro_energy = o.wolf_repro_energy;
    c.wolf_child_energy = o.wolf_child_energy;
    c.wolf_repro_cooldown_days = o.wolf_repro_cooldown_days;
    c.wolf_maturity_days = o.wolf_maturity_days;
    c.wolf_lifespan_days = o.wolf_lifespan_days;
    c.wolf_mutation_scale = o.wolf_mutation_scale;
    c.wolf_think_every = o.wolf_think_every;
    c.wolf_hall_of_fame_size = o.wolf_hall_of_fame_size;
    c.repro_energy_fraction = o.repro_energy_fraction;
    c.child_energy_share = o.child_energy_share;
    c.repro_efficiency = o.repro_efficiency;
    c.repro_cooldown_s = o.repro_cooldown_s;
    c.mut_weight_prob = o.mut_weight_prob;
    c.mut_weight_sigma = o.mut_weight_sigma;
    c.mut_weight_reset_prob = o.mut_weight_reset_prob;
    c.mut_hidden_prob = o.mut_hidden_prob;
    c.mut_body_sigma = o.mut_body_sigma;
    c.stats_interval_ticks = o.stats_interval_ticks;
    return c;
}

Genome convert(const v2::Genome& o) {
    Genome g;
    for (int j = 0; j < kMaxHidden; ++j)
        for (int i = 0; i < v2::kInputs; ++i)
            g.w_in[static_cast<size_t>(j * kInputs + i)] = o.w_in[static_cast<size_t>(j * v2::kInputs + i)];
    g.w_rec = o.w_rec;
    g.b_hidden = o.b_hidden;
    g.w_out = o.w_out;
    for (int k = 0; k < kOutputs; ++k)
        for (int i = 0; i < v2::kInputs; ++i)
            g.w_direct[static_cast<size_t>(k * kInputs + i)] = o.w_direct[static_cast<size_t>(k * v2::kInputs + i)];
    g.b_out = o.b_out;
    g.hidden = o.hidden;
    g.size = o.size;
    g.speed = o.speed;
    g.vision = o.vision;
    g.hue = o.hue;
    return g;
}

Creature convert(const v2::Creature& o) {
    Creature c;
    c.id = o.id;
    c.parent_id = o.parent_id;
    c.generation = o.generation;
    c.pos = o.pos;
    c.heading = o.heading;
    c.speed = o.speed;
    c.energy = o.energy;
    c.age_s = o.age_s;
    c.repro_cooldown_s = o.repro_cooldown_s;
    c.radius = o.radius;
    c.capacity = o.capacity;
    c.max_health = o.max_health;
    c.health = o.health;
    c.pain = o.pain;
    c.bumped = o.bumped;
    c.ate = o.ate;
    c.act = o.act;
    c.food_eaten = o.food_eaten;
    c.children = o.children;
    c.alive = o.alive;
    c.killed_by_wolf = o.killed_by_wolf;
    c.genome = convert(o.genome);
    c.brain.h = o.brain.h;
    c.brain.raw = o.brain.raw;
    return c;
}

StatsSample convert(const v2::StatsSample& o) {
    StatsSample s;
    s.tick = o.tick;
    s.day = o.day;
    s.population = o.population;
    s.food = o.food;
    s.births = o.births;
    s.deaths = o.deaths;
    s.reseeds = o.reseeds;
    s.food_per_creature_min = o.food_per_creature_min;
    s.mean_generation = o.mean_generation;
    s.max_generation = o.max_generation;
    s.mean_hidden = o.mean_hidden;
    s.mean_size = o.mean_size;
    s.mean_speed = o.mean_speed;
    s.mean_vision = o.mean_vision;
    s.mean_energy_frac = o.mean_energy_frac;
    s.wolves = o.wolves;
    s.wolf_kills = o.wolf_kills;
    s.wolves_killed = o.wolves_killed;
    s.wolf_mean_generation = o.wolf_mean_generation;
    s.mean_neighbor_dist = o.mean_neighbor_dist;
    return s;
}


// ---- v4 -> v5 conversion ----------------------------------------------------
// v5: mate choice (two-parent births, two new senses in spare slots) and
// wolves that smell prey and sense walls. Creature brains are unchanged in
// layout. Wolves get the new scent and wall instincts that new wolves are
// born with, so the wolves already in a world stop wandering blind.

Config convert(const v4::Config& o) {
    Config c;  // new fields keep their defaults
    c.seed = o.seed;
    c.ticks_per_second = o.ticks_per_second;
    c.seconds_per_day = o.seconds_per_day;
    c.world_size = o.world_size;
    c.patch_count = o.patch_count;
    c.patch_radius = o.patch_radius;
    c.patch_drift = o.patch_drift;
    c.season_days = o.season_days;
    c.background_food_share = o.background_food_share;
    c.food_rate_start = o.food_rate_start;
    c.food_rate_end = o.food_rate_end;
    c.curriculum_days = o.curriculum_days;
    c.food_energy = o.food_energy;
    c.food_lifetime_days = o.food_lifetime_days;
    c.initial_food = o.initial_food;
    c.max_food = o.max_food;
    c.initial_creatures = o.initial_creatures;
    c.min_creatures = o.min_creatures;
    c.max_creatures = o.max_creatures;
    c.heredity = o.heredity;
    c.hall_of_fame_size = o.hall_of_fame_size;
    c.max_speed = o.max_speed;
    c.turn_rate = o.turn_rate;
    c.base_radius = o.base_radius;
    c.energy_capacity = o.energy_capacity;
    c.base_metabolism = o.base_metabolism;
    c.neuron_cost = o.neuron_cost;
    c.vision_cost = o.vision_cost;
    c.move_cost = o.move_cost;
    c.bite_cost = o.bite_cost;
    c.rest_factor = o.rest_factor;
    c.lifespan_days = o.lifespan_days;
    c.maturity_days = o.maturity_days;
    c.fov = o.fov;
    c.scent_range = o.scent_range;
    c.health_capacity = o.health_capacity;
    c.health_regen = o.health_regen;
    c.regen_energy_cost = o.regen_energy_cost;
    c.creature_bite_dps = o.creature_bite_dps;
    c.call_cost = o.call_cost;
    c.hearing_range = o.hearing_range;
    c.wolves_enabled = o.wolves_enabled;
    c.wolves_from_day = o.wolves_from_day;
    c.min_wolves = o.min_wolves;
    c.max_wolves = o.max_wolves;
    c.wolf_reseed_interval_s = o.wolf_reseed_interval_s;
    c.wolf_radius = o.wolf_radius;
    c.wolf_max_speed = o.wolf_max_speed;
    c.wolf_turn_rate = o.wolf_turn_rate;
    c.wolf_vision = o.wolf_vision;
    c.wolf_fov = o.wolf_fov;
    c.wolf_capacity = o.wolf_capacity;
    c.wolf_start_energy = o.wolf_start_energy;
    c.wolf_metabolism = o.wolf_metabolism;
    c.wolf_move_cost = o.wolf_move_cost;
    c.wolf_health = o.wolf_health;
    c.wolf_regen = o.wolf_regen;
    c.wolf_bite_damage = o.wolf_bite_damage;
    c.wolf_bite_cooldown_s = o.wolf_bite_cooldown_s;
    c.wolf_bite_cost = o.wolf_bite_cost;
    c.wolf_kill_energy = o.wolf_kill_energy;
    c.wolf_repro_energy = o.wolf_repro_energy;
    c.wolf_child_energy = o.wolf_child_energy;
    c.wolf_repro_cooldown_days = o.wolf_repro_cooldown_days;
    c.wolf_maturity_days = o.wolf_maturity_days;
    c.wolf_lifespan_days = o.wolf_lifespan_days;
    c.wolf_mutation_scale = o.wolf_mutation_scale;
    c.wolf_think_every = o.wolf_think_every;
    c.wolf_hall_of_fame_size = o.wolf_hall_of_fame_size;
    c.repro_energy_fraction = o.repro_energy_fraction;
    c.child_energy_share = o.child_energy_share;
    c.repro_efficiency = o.repro_efficiency;
    c.repro_cooldown_s = o.repro_cooldown_s;
    c.mut_weight_prob = o.mut_weight_prob;
    c.mut_weight_sigma = o.mut_weight_sigma;
    c.mut_weight_reset_prob = o.mut_weight_reset_prob;
    c.mut_hidden_prob = o.mut_hidden_prob;
    c.mut_body_sigma = o.mut_body_sigma;
    c.stats_interval_ticks = o.stats_interval_ticks;
    return c;
}

Genome convert(const v7::Genome& o);  // below: v4 to v7 genomes share a layout

Genome convert(const v4::Genome& o) {
    static_assert(sizeof(v4::Genome) == sizeof(v7::Genome));
    v7::Genome g;
    std::memcpy(&g, &o, sizeof g);
    return convert(g);
}

Creature convert(const v4::Creature& o) {
    Creature c;
    c.id = o.id;
    c.parent_id = o.parent_id;
    c.generation = o.generation;
    c.pos = o.pos;
    c.heading = o.heading;
    c.speed = o.speed;
    c.energy = o.energy;
    c.age_s = o.age_s;
    c.repro_cooldown_s = o.repro_cooldown_s;
    c.radius = o.radius;
    c.capacity = o.capacity;
    c.max_health = o.max_health;
    c.health = o.health;
    c.pain = o.pain;
    c.bumped = o.bumped;
    c.ate = o.ate;
    c.act = o.act;
    c.food_eaten = o.food_eaten;
    c.children = o.children;
    c.alive = o.alive;
    c.killed_by_wolf = o.killed_by_wolf;
    c.genome = convert(o.genome);
    c.brain.h = o.brain.h;
    c.brain.raw = o.brain.raw;
    return c;
}

StatsSample convert(const v4::StatsSample& o) {
    StatsSample s;
    s.tick = o.tick;
    s.day = o.day;
    s.population = o.population;
    s.food = o.food;
    s.births = o.births;
    s.deaths = o.deaths;
    s.reseeds = o.reseeds;
    s.food_per_creature_min = o.food_per_creature_min;
    s.mean_generation = o.mean_generation;
    s.max_generation = o.max_generation;
    s.mean_hidden = o.mean_hidden;
    s.mean_size = o.mean_size;
    s.mean_speed = o.mean_speed;
    s.mean_vision = o.mean_vision;
    s.mean_energy_frac = o.mean_energy_frac;
    s.wolves = o.wolves;
    s.wolf_kills = o.wolf_kills;
    s.wolves_killed = o.wolves_killed;
    s.wolf_mean_generation = o.wolf_mean_generation;
    s.mean_neighbor_dist = o.mean_neighbor_dist;
    s.calling_share = o.calling_share;
    s.calling_near_wolf_share = o.calling_near_wolf_share;
    s.mean_neighbor_kinship = o.mean_neighbor_kinship;
    return s;
}

WolfGenome convert(const v4::WolfGenome& o) {
    WolfGenome g;
    for (int j = 0; j < kWolfHidden; ++j)
        for (int i = 0; i < v4::kWolfInputs; ++i)
            g.w_in[static_cast<size_t>(j * kWolfInputs + i)] = o.w_in[static_cast<size_t>(j * v4::kWolfInputs + i)];
    g.w_rec = o.w_rec;
    g.b_hidden = o.b_hidden;
    g.w_out = o.w_out;
    for (int k = 0; k < kWolfOutputs; ++k)
        for (int i = 0; i < v4::kWolfInputs; ++i)
            g.w_direct[static_cast<size_t>(k * kWolfInputs + i)] = o.w_direct[static_cast<size_t>(k * v4::kWolfInputs + i)];
    g.b_out = o.b_out;
    WolfGenome::add_scent_instinct(g);
    return g;
}

Wolf convert(const v4::Wolf& o) {
    Wolf w;
    w.id = o.id;
    w.parent_id = o.parent_id;
    w.generation = o.generation;
    w.pos = o.pos;
    w.heading = o.heading;
    w.speed = o.speed;
    w.energy = o.energy;
    w.health = o.health;
    w.age_s = o.age_s;
    w.bite_cooldown_s = o.bite_cooldown_s;
    w.repro_cooldown_s = o.repro_cooldown_s;
    w.pain = o.pain;
    w.act = o.act;
    w.bit = o.bit;
    w.kills = o.kills;
    w.children = o.children;
    w.alive = o.alive;
    w.genome = convert(o.genome);
    w.brain.h = o.brain.h;
    w.brain.raw = o.brain.raw;
    return w;
}


// ---- v5 -> v6 conversion ----------------------------------------------------
// v6 adds seasons (new Config fields, new stats, the year's event). Creatures
// and wolves did not change layout. Seasons switch on for old worlds too.

Config convert(const v5::Config& o) {
    Config c;  // new fields keep their defaults
    c.seed = o.seed;
    c.ticks_per_second = o.ticks_per_second;
    c.seconds_per_day = o.seconds_per_day;
    c.world_size = o.world_size;
    c.patch_count = o.patch_count;
    c.patch_radius = o.patch_radius;
    c.patch_drift = o.patch_drift;
    c.season_days = o.season_days;
    c.background_food_share = o.background_food_share;
    c.food_rate_start = o.food_rate_start;
    c.food_rate_end = o.food_rate_end;
    c.curriculum_days = o.curriculum_days;
    c.food_energy = o.food_energy;
    c.food_lifetime_days = o.food_lifetime_days;
    c.initial_food = o.initial_food;
    c.max_food = o.max_food;
    c.initial_creatures = o.initial_creatures;
    c.min_creatures = o.min_creatures;
    c.max_creatures = o.max_creatures;
    c.heredity = o.heredity;
    c.hall_of_fame_size = o.hall_of_fame_size;
    c.max_speed = o.max_speed;
    c.turn_rate = o.turn_rate;
    c.base_radius = o.base_radius;
    c.energy_capacity = o.energy_capacity;
    c.base_metabolism = o.base_metabolism;
    c.neuron_cost = o.neuron_cost;
    c.vision_cost = o.vision_cost;
    c.move_cost = o.move_cost;
    c.bite_cost = o.bite_cost;
    c.rest_factor = o.rest_factor;
    c.lifespan_days = o.lifespan_days;
    c.maturity_days = o.maturity_days;
    c.fov = o.fov;
    c.scent_range = o.scent_range;
    c.health_capacity = o.health_capacity;
    c.health_regen = o.health_regen;
    c.regen_energy_cost = o.regen_energy_cost;
    c.creature_bite_dps = o.creature_bite_dps;
    c.call_cost = o.call_cost;
    c.hearing_range = o.hearing_range;
    c.wolves_enabled = o.wolves_enabled;
    c.wolves_from_day = o.wolves_from_day;
    c.min_wolves = o.min_wolves;
    c.max_wolves = o.max_wolves;
    c.wolf_reseed_interval_s = o.wolf_reseed_interval_s;
    c.wolf_radius = o.wolf_radius;
    c.wolf_max_speed = o.wolf_max_speed;
    c.wolf_turn_rate = o.wolf_turn_rate;
    c.wolf_vision = o.wolf_vision;
    c.wolf_fov = o.wolf_fov;
    c.wolf_capacity = o.wolf_capacity;
    c.wolf_start_energy = o.wolf_start_energy;
    c.wolf_metabolism = o.wolf_metabolism;
    c.wolf_move_cost = o.wolf_move_cost;
    c.wolf_health = o.wolf_health;
    c.wolf_regen = o.wolf_regen;
    c.wolf_bite_damage = o.wolf_bite_damage;
    c.wolf_bite_cooldown_s = o.wolf_bite_cooldown_s;
    c.wolf_bite_cost = o.wolf_bite_cost;
    c.wolf_kill_energy = o.wolf_kill_energy;
    c.wolf_repro_energy = o.wolf_repro_energy;
    c.wolf_child_energy = o.wolf_child_energy;
    c.wolf_repro_cooldown_days = o.wolf_repro_cooldown_days;
    c.wolf_maturity_days = o.wolf_maturity_days;
    c.wolf_lifespan_days = o.wolf_lifespan_days;
    c.wolf_mutation_scale = o.wolf_mutation_scale;
    c.wolf_think_every = o.wolf_think_every;
    c.wolf_hall_of_fame_size = o.wolf_hall_of_fame_size;
    c.repro_energy_fraction = o.repro_energy_fraction;
    c.child_energy_share = o.child_energy_share;
    c.repro_efficiency = o.repro_efficiency;
    c.repro_cooldown_s = o.repro_cooldown_s;
    c.sexual = o.sexual;
    c.mate_reach = o.mate_reach;
    c.mate_energy_fraction = o.mate_energy_fraction;
    c.mut_weight_prob = o.mut_weight_prob;
    c.mut_weight_sigma = o.mut_weight_sigma;
    c.mut_weight_reset_prob = o.mut_weight_reset_prob;
    c.mut_hidden_prob = o.mut_hidden_prob;
    c.mut_body_sigma = o.mut_body_sigma;
    c.stats_interval_ticks = o.stats_interval_ticks;
    return c;
}

StatsSample convert(const v5::StatsSample& o) {
    StatsSample s;
    s.tick = o.tick;
    s.day = o.day;
    s.population = o.population;
    s.food = o.food;
    s.births = o.births;
    s.deaths = o.deaths;
    s.reseeds = o.reseeds;
    s.food_per_creature_min = o.food_per_creature_min;
    s.mean_generation = o.mean_generation;
    s.max_generation = o.max_generation;
    s.mean_hidden = o.mean_hidden;
    s.mean_size = o.mean_size;
    s.mean_speed = o.mean_speed;
    s.mean_vision = o.mean_vision;
    s.mean_energy_frac = o.mean_energy_frac;
    s.wolves = o.wolves;
    s.wolf_kills = o.wolf_kills;
    s.wolves_killed = o.wolves_killed;
    s.wolf_mean_generation = o.wolf_mean_generation;
    s.mean_neighbor_dist = o.mean_neighbor_dist;
    s.calling_share = o.calling_share;
    s.calling_near_wolf_share = o.calling_near_wolf_share;
    s.mean_neighbor_kinship = o.mean_neighbor_kinship;
    s.two_parent_share = o.two_parent_share;
    return s;
}


// ---- v6 -> v7 conversion ----------------------------------------------------
// v7 adds grazers (new Config fields, stats and world state). Creatures and
// wolves did not change layout. Grazers arrive in old worlds after loading.

Config convert(const v6::Config& o) {
    Config c;  // new fields keep their defaults
    c.seed = o.seed;
    c.ticks_per_second = o.ticks_per_second;
    c.seconds_per_day = o.seconds_per_day;
    c.world_size = o.world_size;
    c.patch_count = o.patch_count;
    c.patch_radius = o.patch_radius;
    c.patch_drift = o.patch_drift;
    c.season_days = o.season_days;
    c.background_food_share = o.background_food_share;
    c.food_rate_start = o.food_rate_start;
    c.food_rate_end = o.food_rate_end;
    c.curriculum_days = o.curriculum_days;
    c.food_energy = o.food_energy;
    c.food_lifetime_days = o.food_lifetime_days;
    c.initial_food = o.initial_food;
    c.max_food = o.max_food;
    c.seasons = o.seasons;
    c.year_days = o.year_days;
    c.season_strength = o.season_strength;
    c.winter_cold = o.winter_cold;
    c.hard_year_chance = o.hard_year_chance;
    c.hard_year_factor = o.hard_year_factor;
    c.initial_creatures = o.initial_creatures;
    c.min_creatures = o.min_creatures;
    c.max_creatures = o.max_creatures;
    c.heredity = o.heredity;
    c.hall_of_fame_size = o.hall_of_fame_size;
    c.max_speed = o.max_speed;
    c.turn_rate = o.turn_rate;
    c.base_radius = o.base_radius;
    c.energy_capacity = o.energy_capacity;
    c.base_metabolism = o.base_metabolism;
    c.neuron_cost = o.neuron_cost;
    c.vision_cost = o.vision_cost;
    c.move_cost = o.move_cost;
    c.bite_cost = o.bite_cost;
    c.rest_factor = o.rest_factor;
    c.lifespan_days = o.lifespan_days;
    c.maturity_days = o.maturity_days;
    c.fov = o.fov;
    c.scent_range = o.scent_range;
    c.health_capacity = o.health_capacity;
    c.health_regen = o.health_regen;
    c.regen_energy_cost = o.regen_energy_cost;
    c.creature_bite_dps = o.creature_bite_dps;
    c.call_cost = o.call_cost;
    c.hearing_range = o.hearing_range;
    c.wolves_enabled = o.wolves_enabled;
    c.wolves_from_day = o.wolves_from_day;
    c.min_wolves = o.min_wolves;
    c.max_wolves = o.max_wolves;
    c.wolf_reseed_interval_s = o.wolf_reseed_interval_s;
    c.wolf_radius = o.wolf_radius;
    c.wolf_max_speed = o.wolf_max_speed;
    c.wolf_turn_rate = o.wolf_turn_rate;
    c.wolf_vision = o.wolf_vision;
    c.wolf_fov = o.wolf_fov;
    c.wolf_capacity = o.wolf_capacity;
    c.wolf_start_energy = o.wolf_start_energy;
    c.wolf_metabolism = o.wolf_metabolism;
    c.wolf_move_cost = o.wolf_move_cost;
    c.wolf_health = o.wolf_health;
    c.wolf_regen = o.wolf_regen;
    c.wolf_bite_damage = o.wolf_bite_damage;
    c.wolf_bite_cooldown_s = o.wolf_bite_cooldown_s;
    c.wolf_bite_cost = o.wolf_bite_cost;
    c.wolf_kill_energy = o.wolf_kill_energy;
    c.wolf_repro_energy = o.wolf_repro_energy;
    c.wolf_child_energy = o.wolf_child_energy;
    c.wolf_repro_cooldown_days = o.wolf_repro_cooldown_days;
    c.wolf_maturity_days = o.wolf_maturity_days;
    c.wolf_lifespan_days = o.wolf_lifespan_days;
    c.wolf_mutation_scale = o.wolf_mutation_scale;
    c.wolf_think_every = o.wolf_think_every;
    c.wolf_hall_of_fame_size = o.wolf_hall_of_fame_size;
    c.repro_energy_fraction = o.repro_energy_fraction;
    c.child_energy_share = o.child_energy_share;
    c.repro_efficiency = o.repro_efficiency;
    c.repro_cooldown_s = o.repro_cooldown_s;
    c.sexual = o.sexual;
    c.mate_reach = o.mate_reach;
    c.mate_energy_fraction = o.mate_energy_fraction;
    c.mut_weight_prob = o.mut_weight_prob;
    c.mut_weight_sigma = o.mut_weight_sigma;
    c.mut_weight_reset_prob = o.mut_weight_reset_prob;
    c.mut_hidden_prob = o.mut_hidden_prob;
    c.mut_body_sigma = o.mut_body_sigma;
    c.stats_interval_ticks = o.stats_interval_ticks;
    return c;
}

StatsSample convert(const v6::StatsSample& o) {
    StatsSample s;
    s.tick = o.tick;
    s.day = o.day;
    s.population = o.population;
    s.food = o.food;
    s.births = o.births;
    s.deaths = o.deaths;
    s.reseeds = o.reseeds;
    s.food_per_creature_min = o.food_per_creature_min;
    s.mean_generation = o.mean_generation;
    s.max_generation = o.max_generation;
    s.mean_hidden = o.mean_hidden;
    s.mean_size = o.mean_size;
    s.mean_speed = o.mean_speed;
    s.mean_vision = o.mean_vision;
    s.mean_energy_frac = o.mean_energy_frac;
    s.wolves = o.wolves;
    s.wolf_kills = o.wolf_kills;
    s.wolves_killed = o.wolves_killed;
    s.wolf_mean_generation = o.wolf_mean_generation;
    s.mean_neighbor_dist = o.mean_neighbor_dist;
    s.calling_share = o.calling_share;
    s.calling_near_wolf_share = o.calling_near_wolf_share;
    s.mean_neighbor_kinship = o.mean_neighbor_kinship;
    s.food_rate = o.food_rate;
    s.warmth = o.warmth;
    s.year_event = o.year_event;
    s.two_parent_share = o.two_parent_share;
    return s;
}


// ---- v7 -> v8 conversion ----------------------------------------------------
// v8 adds water, day and night, body temperature, fat, stamina, the coat and
// diet genes, loose objects and species. Brains got more input columns: old
// weights keep their place, new ones start at zero. The new features arrive
// in an old world on the day it is loaded and fade in from there.

Config convert(const v7::Config& o) {
    Config c;  // new fields keep their defaults
    c.seed = o.seed;
    c.ticks_per_second = o.ticks_per_second;
    c.seconds_per_day = o.seconds_per_day;
    c.world_size = o.world_size;
    c.patch_count = o.patch_count;
    c.patch_radius = o.patch_radius;
    c.patch_drift = o.patch_drift;
    c.season_days = o.season_days;
    c.background_food_share = o.background_food_share;
    c.food_rate_start = o.food_rate_start;
    c.food_rate_end = o.food_rate_end;
    c.curriculum_days = o.curriculum_days;
    c.food_energy = o.food_energy;
    c.food_lifetime_days = o.food_lifetime_days;
    c.initial_food = o.initial_food;
    c.max_food = o.max_food;
    c.seasons = o.seasons;
    c.year_days = o.year_days;
    c.season_strength = o.season_strength;
    c.winter_cold = o.winter_cold;
    c.hard_year_chance = o.hard_year_chance;
    c.hard_year_factor = o.hard_year_factor;
    c.initial_creatures = o.initial_creatures;
    c.min_creatures = o.min_creatures;
    c.max_creatures = o.max_creatures;
    c.heredity = o.heredity;
    c.hall_of_fame_size = o.hall_of_fame_size;
    c.max_speed = o.max_speed;
    c.turn_rate = o.turn_rate;
    c.base_radius = o.base_radius;
    c.energy_capacity = o.energy_capacity;
    c.base_metabolism = o.base_metabolism;
    c.neuron_cost = o.neuron_cost;
    c.vision_cost = o.vision_cost;
    c.move_cost = o.move_cost;
    c.bite_cost = o.bite_cost;
    c.rest_factor = o.rest_factor;
    c.lifespan_days = o.lifespan_days;
    c.maturity_days = o.maturity_days;
    c.fov = o.fov;
    c.scent_range = o.scent_range;
    c.health_capacity = o.health_capacity;
    c.health_regen = o.health_regen;
    c.regen_energy_cost = o.regen_energy_cost;
    c.creature_bite_dps = o.creature_bite_dps;
    c.call_cost = o.call_cost;
    c.hearing_range = o.hearing_range;
    c.wolves_enabled = o.wolves_enabled;
    c.wolves_from_day = o.wolves_from_day;
    c.min_wolves = o.min_wolves;
    c.max_wolves = o.max_wolves;
    c.wolf_reseed_interval_s = o.wolf_reseed_interval_s;
    c.wolf_radius = o.wolf_radius;
    c.wolf_max_speed = o.wolf_max_speed;
    c.wolf_turn_rate = o.wolf_turn_rate;
    c.wolf_vision = o.wolf_vision;
    c.wolf_fov = o.wolf_fov;
    c.wolf_capacity = o.wolf_capacity;
    c.wolf_start_energy = o.wolf_start_energy;
    c.wolf_metabolism = o.wolf_metabolism;
    c.wolf_move_cost = o.wolf_move_cost;
    c.wolf_health = o.wolf_health;
    c.wolf_regen = o.wolf_regen;
    c.wolf_bite_damage = o.wolf_bite_damage;
    c.wolf_bite_cooldown_s = o.wolf_bite_cooldown_s;
    c.wolf_bite_cost = o.wolf_bite_cost;
    c.wolf_kill_energy = o.wolf_kill_energy;
    c.wolf_repro_energy = o.wolf_repro_energy;
    c.wolf_child_energy = o.wolf_child_energy;
    c.wolf_repro_cooldown_days = o.wolf_repro_cooldown_days;
    c.wolf_maturity_days = o.wolf_maturity_days;
    c.wolf_lifespan_days = o.wolf_lifespan_days;
    c.wolf_mutation_scale = o.wolf_mutation_scale;
    c.wolf_think_every = o.wolf_think_every;
    c.wolf_hall_of_fame_size = o.wolf_hall_of_fame_size;
    c.grazers_enabled = o.grazers_enabled;
    c.grazers_from_day = o.grazers_from_day;
    c.min_grazers = o.min_grazers;
    c.max_grazers = o.max_grazers;
    c.grazer_radius = o.grazer_radius;
    c.grazer_max_speed = o.grazer_max_speed;
    c.grazer_turn_rate = o.grazer_turn_rate;
    c.grazer_vision = o.grazer_vision;
    c.grazer_fov = o.grazer_fov;
    c.grazer_capacity = o.grazer_capacity;
    c.grazer_start_energy = o.grazer_start_energy;
    c.grazer_metabolism = o.grazer_metabolism;
    c.grazer_move_cost = o.grazer_move_cost;
    c.grazer_health = o.grazer_health;
    c.grazer_repro_energy = o.grazer_repro_energy;
    c.grazer_child_energy = o.grazer_child_energy;
    c.grazer_repro_cooldown_s = o.grazer_repro_cooldown_s;
    c.grazer_maturity_days = o.grazer_maturity_days;
    c.grazer_lifespan_days = o.grazer_lifespan_days;
    c.grazer_kill_energy = o.grazer_kill_energy;
    c.grazer_meat_pellets = o.grazer_meat_pellets;
    c.grazer_hall_of_fame_size = o.grazer_hall_of_fame_size;
    c.repro_energy_fraction = o.repro_energy_fraction;
    c.child_energy_share = o.child_energy_share;
    c.repro_efficiency = o.repro_efficiency;
    c.repro_cooldown_s = o.repro_cooldown_s;
    c.sexual = o.sexual;
    c.mate_reach = o.mate_reach;
    c.mate_energy_fraction = o.mate_energy_fraction;
    c.mut_weight_prob = o.mut_weight_prob;
    c.mut_weight_sigma = o.mut_weight_sigma;
    c.mut_weight_reset_prob = o.mut_weight_reset_prob;
    c.mut_hidden_prob = o.mut_hidden_prob;
    c.mut_body_sigma = o.mut_body_sigma;
    c.stats_interval_ticks = o.stats_interval_ticks;
    return c;
}

StatsSample convert(const v7::StatsSample& o) {
    StatsSample s;
    s.tick = o.tick;
    s.day = o.day;
    s.population = o.population;
    s.food = o.food;
    s.births = o.births;
    s.deaths = o.deaths;
    s.reseeds = o.reseeds;
    s.food_per_creature_min = o.food_per_creature_min;
    s.mean_generation = o.mean_generation;
    s.max_generation = o.max_generation;
    s.mean_hidden = o.mean_hidden;
    s.mean_size = o.mean_size;
    s.mean_speed = o.mean_speed;
    s.mean_vision = o.mean_vision;
    s.mean_energy_frac = o.mean_energy_frac;
    s.wolves = o.wolves;
    s.wolf_kills = o.wolf_kills;
    s.wolves_killed = o.wolves_killed;
    s.wolf_mean_generation = o.wolf_mean_generation;
    s.mean_neighbor_dist = o.mean_neighbor_dist;
    s.calling_share = o.calling_share;
    s.calling_near_wolf_share = o.calling_near_wolf_share;
    s.mean_neighbor_kinship = o.mean_neighbor_kinship;
    s.food_rate = o.food_rate;
    s.grazers = o.grazers;
    s.grazers_caught = o.grazers_caught;
    s.grazers_hunted = o.grazers_hunted;
    s.warmth = o.warmth;
    s.year_event = o.year_event;
    s.two_parent_share = o.two_parent_share;
    return s;
}

Genome convert(const v7::Genome& o) {
    Genome g;
    for (int j = 0; j < kMaxHidden; ++j)
        for (int i = 0; i < v7::kInputs; ++i)
            g.w_in[static_cast<size_t>(j * kInputs + i)] = o.w_in[static_cast<size_t>(j * v7::kInputs + i)];
    g.w_rec = o.w_rec;
    g.b_hidden = o.b_hidden;
    g.w_out = o.w_out;
    for (int k = 0; k < kOutputs; ++k)
        for (int i = 0; i < v7::kInputs; ++i)
            g.w_direct[static_cast<size_t>(k * kInputs + i)] = o.w_direct[static_cast<size_t>(k * v7::kInputs + i)];
    g.b_out = o.b_out;
    g.hidden = o.hidden;
    g.size = o.size;
    g.speed = o.speed;
    g.vision = o.vision;
    g.hue = o.hue;
    g.kin_tag = o.kin_tag;
    return g;
}

Creature convert(const v7::Creature& o) {
    Creature c;
    c.id = o.id;
    c.parent_id = o.parent_id;
    c.parent2_id = o.parent2_id;
    c.generation = o.generation;
    c.pos = o.pos;
    c.heading = o.heading;
    c.speed = o.speed;
    c.energy = o.energy;
    c.age_s = o.age_s;
    c.repro_cooldown_s = o.repro_cooldown_s;
    c.radius = o.radius;
    c.capacity = o.capacity;
    c.max_health = o.max_health;
    c.health = o.health;
    c.pain = o.pain;
    c.bumped = o.bumped;
    c.ate = o.ate;
    c.act = o.act;
    c.food_eaten = o.food_eaten;
    c.children = o.children;
    c.mates = o.mates;
    c.alive = o.alive;
    c.killed_by_wolf = o.killed_by_wolf;
    c.genome = convert(o.genome);
    c.brain.h = o.brain.h;
    c.brain.raw = o.brain.raw;
    return c;
}

// ---- v8 -> v9 -------------------------------------------------------------
// Config, Genome and StatsSample only gained fields at the end: copy the old
// bytes up to the first new field and keep the new defaults.
template <class New, class Old>
void prefix_copy(New& n, const Old& o, size_t first_new) {
    std::memcpy(static_cast<void*>(&n), &o, std::min(sizeof(Old), first_new));
}
Config convert(const v8::Config& o) {
    Config c;
    prefix_copy(c, o, offsetof(Config, learning));
    return c;
}
StatsSample convert(const v8::StatsSample& o) {
    StatsSample s;
    prefix_copy(s, o, offsetof(StatsSample, mean_plasticity));
    return s;
}
Genome convert(const v8::Genome& o) { return genome_from_v8(o); }
Creature convert(const v8::Creature& o) {
    Creature c;
    c.id = o.id;
    c.parent_id = o.parent_id;
    c.parent2_id = o.parent2_id;
    c.generation = o.generation;
    c.genome = convert(o.genome);
    c.brain.h = o.brain.h;
    c.brain.raw = o.brain.raw;
    c.pos = o.pos;
    c.heading = o.heading;
    c.speed = o.speed;
    c.energy = o.energy;
    c.age_s = o.age_s;
    c.repro_cooldown_s = o.repro_cooldown_s;
    c.radius = o.radius;
    c.capacity = o.capacity;
    c.max_health = o.max_health;
    c.health = o.health;
    c.pain = o.pain;
    c.hydration = o.hydration;
    c.body_temp = o.body_temp;
    c.fat = o.fat;
    c.stamina = o.stamina;
    c.held = o.held;
    c.species = o.species;
    c.family = o.family;
    c.drank = o.drank;
    c.in_water = o.in_water;
    c.bumped = o.bumped;
    c.ate = o.ate;
    c.act = o.act;
    c.food_eaten = o.food_eaten;
    c.children = o.children;
    c.mates = o.mates;
    c.alive = o.alive;
    c.killed_by_wolf = o.killed_by_wolf;
    return c;
}
Species convert(const v8::Species& o) {
    Species sp;
    sp.id = o.id;
    sp.members = o.members;
    sp.born_day = o.born_day;
    sp.hue = o.hue;
    sp.rep = convert(o.rep);
    return sp;
}

// ---- v9 -> v10: trees and nuts. Only new fields at the end of Config,
// StatsSample and Object.
Config convert(const v9::Config& o) {
    Config c;
    prefix_copy(c, o, offsetof(Config, trees));
    return c;
}
StatsSample convert(const v9::StatsSample& o) {
    StatsSample s;
    prefix_copy(s, o, offsetof(StatsSample, nuts_cracked));
    return s;
}
Object convert(const v9::Object& o) {
    Object n;
    prefix_copy(n, o, offsetof(Object, plant));
    return n;
}

// ---- v10 -> v11: soil and wind. Only new fields at the end of Config and
// StatsSample.
Config convert(const v10::Config& o) {
    Config c;
    prefix_copy(c, o, offsetof(Config, soil));
    return c;
}
StatsSample convert(const v10::StatsSample& o) {
    StatsSample s;
    prefix_copy(s, o, offsetof(StatsSample, mean_moisture));
    return s;
}

// ---- v11 -> v12: senses widened from 64 to 80; the held-kind sense (54)
// and the six kind-in-sight senses (57..62) were replaced by property
// senses. Weights on kept senses carry over, the rest start at zero (see
// genome_convert.hpp). Learned changes and traces follow the same rule.
Config convert(const v11::Config& o) {
    Config c;
    prefix_copy(c, o, offsetof(Config, drop_thrust_threshold));
    return c;
}
StatsSample convert(const v11::StatsSample& o) {
    StatsSample s;
    prefix_copy(s, o, offsetof(StatsSample, trees_died));
    return s;
}
Tree convert(const v11::Tree& o) {
    Tree t;
    prefix_copy(t, o, offsetof(Tree, age_s));
    return t;
}
Genome convert(const v11::Genome& o) { return genome_from_v11(o); }
Creature convert(const v11::Creature& o) {
    Creature c;
    c.id = o.id;
    c.parent_id = o.parent_id;
    c.parent2_id = o.parent2_id;
    c.generation = o.generation;
    c.genome = genome_from_v11(o.genome);
    c.brain.h = o.brain.h;
    c.brain.raw = o.brain.raw;
    c.brain.dw_out = o.brain.dw_out;
    copy_kept_columns(c.brain.dw_direct, o.brain.dw_direct);
    c.brain.e_out = o.brain.e_out;
    copy_kept_columns(c.brain.e_direct, o.brain.e_direct);
    for (int i = 0; i < v11::kInputs; ++i)
        if (v11_sense_kept(i)) c.brain.x[static_cast<size_t>(i)] = o.brain.x[static_cast<size_t>(i)];
    c.brain.pleasure = o.brain.pleasure;
    c.brain.last_health = o.brain.last_health;
    c.brain.reward_base = o.brain.reward_base;
    c.pos = o.pos;
    c.heading = o.heading;
    c.speed = o.speed;
    c.energy = o.energy;
    c.age_s = o.age_s;
    c.repro_cooldown_s = o.repro_cooldown_s;
    c.radius = o.radius;
    c.capacity = o.capacity;
    c.max_health = o.max_health;
    c.health = o.health;
    c.pain = o.pain;
    c.hydration = o.hydration;
    c.body_temp = o.body_temp;
    c.fat = o.fat;
    c.stamina = o.stamina;
    c.held = o.held;
    c.species = o.species;
    c.family = o.family;
    c.drank = o.drank;
    c.in_water = o.in_water;
    c.bumped = o.bumped;
    c.ate = o.ate;
    c.act = o.act;
    c.food_eaten = o.food_eaten;
    c.children = o.children;
    c.mates = o.mates;
    c.alive = o.alive;
    c.killed_by_wolf = o.killed_by_wolf;
    return c;
}
Species convert(const v11::Species& o) {
    Species sp;
    sp.id = o.id;
    sp.members = o.members;
    sp.born_day = o.born_day;
    sp.hue = o.hue;
    sp.rep = genome_from_v11(o.rep);
    return sp;
}

// ---- v12 -> v13: shelter and social senses. Senses did not change size;
// only new fields at the end of Config, Creature and StatsSample.
Config convert(const v12::Config& o) {
    Config c;
    prefix_copy(c, o, offsetof(Config, shelter));
    return c;
}
StatsSample convert(const v12::StatsSample& o) {
    StatsSample s;
    prefix_copy(s, o, offsetof(StatsSample, drops));
    return s;
}
Creature convert(const v12::Creature& o) {
    static_assert(sizeof(v12::Genome) == sizeof(Genome) && sizeof(v12::Brain) == sizeof(Brain));
    Creature c;
    prefix_copy(c, o, offsetof(Creature, windbreak));
    return c;
}

// ---- v13 -> v14: fire, lasting exploration, seeds carried in the gut. Only
// new fields at the end of Config, Creature, StatsSample, Object and Tree.
Config convert(const v13::Config& o) {
    Config c;
    prefix_copy(c, o, offsetof(Config, learn_explore_tau));
    return c;
}
StatsSample convert(const v13::StatsSample& o) {
    StatsSample s;
    prefix_copy(s, o, offsetof(StatsSample, burning_cells));
    return s;
}
Creature convert(const v13::Creature& o) {
    static_assert(sizeof(v13::Genome) == sizeof(Genome) && sizeof(v13::Brain) == sizeof(Brain));
    Creature c;
    prefix_copy(c, o, offsetof(Creature, explore));
    return c;
}
Object convert(const v13::Object& o) {
    Object n;
    prefix_copy(n, o, offsetof(Object, heat));
    return n;
}
Tree convert(const v13::Tree& o) {
    Tree t;
    prefix_copy(t, o, offsetof(Tree, burning_s));
    return t;
}

Food convert(const v7::Food& o) {
    Food f;
    f.pos = o.pos;
    f.age_s = o.age_s;
    f.alive = o.alive;
    return f;
}

}  // namespace

World::World(const Config& cfg, NoInit)
    : cfg_(cfg), rng_(cfg.seed), food_hash_(cfg.world_size, 10.0f), creature_hash_(cfg.world_size, 10.0f),
      grazer_hash_(cfg.world_size, 10.0f) {
    build_terrain();
}

bool World::save(const std::string& path, std::string* error) const {
    std::ofstream f(path, std::ios::binary | std::ios::trunc);
    if (!f) { set_error(error, "cannot open " + path + " for writing"); return false; }
    Writer w(f);
    f.write(kMagic, sizeof kMagic);
    w.value(kVersion);
    w.value(layout_v14());
    w.value(cfg_);
    w.value(rng_.state());
    w.value(rng_.increment());
    w.value(tick_);
    w.value(next_id_);
    w.value(food_accumulator_);
    w.value(win_eaten_);
    w.value(win_creature_ticks_);
    w.value(win_births_);
    w.value(win_two_parent_births_);
    w.value(year_event_);
    w.value(year_event_for_);
    w.value(win_deaths_);
    w.value(win_reseeds_);
    w.value(total_births_);
    w.value(total_reseeds_);
    w.value(wolf_reseed_timer_);
    w.value(win_wolf_kills_);
    w.value(win_wolves_killed_);
    w.value(total_wolf_kills_);
    w.value(total_wolves_killed_);
    w.vec(creatures_);
    w.vec(food_);
    w.vec(patches_);
    w.vec(hall_of_fame_);
    w.vec(stats_);
    w.vec(wolves_);
    w.vec(wolf_hall_of_fame_);
    w.value(grazer_reseed_timer_);
    w.value(win_grazers_caught_);
    w.value(win_grazers_hunted_);
    w.value(total_grazers_caught_);
    w.value(total_grazers_hunted_);
    w.vec(grazers_);
    w.vec(grazer_hall_of_fame_);
    w.vec(ponds_);
    w.vec(objects_);
    w.vec(species_);
    w.value(next_species_);
    w.value(features_from_day_);
    w.value(fruit_accumulator_);
    w.value(win_thirst_deaths_);
    w.value(win_throws_);
    w.value(win_stone_hits_);
    w.value(win_meat_eaten_);
    w.vec(trees_);
    w.value(win_nuts_cracked_);
    w.value(win_nuts_smashed_);
    w.value(win_fruit_knocked_);
    w.value(soil_n_);
    w.vec(moisture_);
    w.vec(fertility_);
    w.value(soil_timer_);
    w.value(wind_angle_);
    w.value(wind_strength_);
    w.value(win_sprouted_);
    w.value(win_trees_died_);
    w.value(win_drops_);
    w.value(win_cold_deaths_);
    w.value(fire_n_);
    w.vec(fuel_);
    w.vec(flame_);
    w.value(fire_timer_);
    w.value(win_cells_ignited_);
    w.value(win_lightning_fires_);
    w.value(win_spark_fires_);
    w.value(win_sparks_);
    w.value(win_burn_deaths_);
    w.value(win_cooked_eaten_);
    w.value(win_seeds_carried_);
    w.value(win_nuts_roasted_);
    if (!f) { set_error(error, "write failed for " + path); return false; }
    return true;
}

std::optional<World> World::load(const std::string& path, std::string* error) {
    std::ifstream f(path, std::ios::binary);
    if (!f) { set_error(error, "cannot open " + path); return std::nullopt; }
    Reader r(f);
    char magic[8] = {};
    f.read(magic, sizeof magic);
    if (!f || std::memcmp(magic, kMagic, sizeof kMagic) != 0) { set_error(error, path + " is not a Veldt snapshot"); return std::nullopt; }
    uint32_t version = 0, layout = 0;
    if (!r.value(version) || version < 1 || version > kVersion) { set_error(error, "unsupported snapshot version"); return std::nullopt; }
    if (!r.value(layout) || layout != (version == 1 ? layout_v1() : version <= 3 ? layout_v2() : version == 4 ? layout_v4() : version == 5 ? layout_v5() : version == 6 ? layout_v6() : version == 7 ? layout_v7() : version == 8 ? layout_v8() : version == 9 ? layout_v9() : version == 10 ? layout_v10() : version == 11 ? layout_v11() : version == 12 ? layout_v12() : version == 13 ? layout_v13() : layout_v14())) {
        set_error(error, "snapshot was written by a different build of Veldt");
        return std::nullopt;
    }

    if (version == 1) {
        v1::Config old_cfg;
        if (!r.value(old_cfg)) { set_error(error, "truncated snapshot"); return std::nullopt; }
        Config new_cfg = convert(old_cfg);
        apply_v3_balance(new_cfg);
        World w(new_cfg, NoInit{});
        uint64_t rng_state = 0, rng_inc = 0;
        std::vector<v1::Creature> cs;
        std::vector<v1::Food> fs;
        std::vector<v1::FoodPatch> ps;
        std::vector<v1::HallOfFameEntry> hof;
        std::vector<v1::StatsSample> st;
        const bool ok = r.value(rng_state) && r.value(rng_inc) && r.value(w.tick_) && r.value(w.next_id_) &&
                        r.value(w.food_accumulator_) && r.value(w.win_eaten_) && r.value(w.win_creature_ticks_) &&
                        r.value(w.win_births_) && r.value(w.win_deaths_) && r.value(w.win_reseeds_) &&
                        r.value(w.total_births_) && r.value(w.total_reseeds_) && r.vec(cs) && r.vec(fs) && r.vec(ps) &&
                        r.vec(hof) && r.vec(st);
        if (!ok) { set_error(error, "truncated or corrupt snapshot"); return std::nullopt; }
        w.rng_.restore(rng_state, rng_inc);
        for (const auto& c : cs) w.creatures_.push_back(convert(c, w.cfg_));
        for (const auto& fd : fs) w.food_.push_back({fd.pos, fd.age_s, fd.alive});
        for (const auto& p : ps) w.patches_.push_back({p.center, p.velocity, p.phase, p.richness});
        for (const auto& e : hof) w.hall_of_fame_.push_back({e.score, e.generation, convert(e.genome)});
        for (const auto& s : st) w.stats_.push_back(convert(s));
        w.add_new_features();
        return w;
    }

    // v2 to v4: same file order as today, older struct layouts.
    auto read_old = [&](auto old_cfg, auto creature_tag, auto hof_tag, auto stats_tag) -> std::optional<World> {
        using OldCreature = decltype(creature_tag);
        using OldHof = decltype(hof_tag);
        using OldStats = decltype(stats_tag);
        if (!r.value(old_cfg)) { set_error(error, "truncated snapshot"); return std::nullopt; }
        Config cfg = convert(old_cfg);
        if (version == 2) apply_v3_balance(cfg);
        World w(cfg, NoInit{});
        uint64_t rng_state = 0, rng_inc = 0;
        std::vector<OldCreature> cs;
        std::vector<OldHof> hof;
        std::vector<OldStats> st;
        std::vector<v4::Wolf> ws;
        std::vector<v4::WolfHallOfFameEntry> whof;
        const bool ok = r.value(rng_state) && r.value(rng_inc) && r.value(w.tick_) && r.value(w.next_id_) &&
                        r.value(w.food_accumulator_) && r.value(w.win_eaten_) && r.value(w.win_creature_ticks_) &&
                        r.value(w.win_births_) && r.value(w.win_deaths_) && r.value(w.win_reseeds_) &&
                        r.value(w.total_births_) && r.value(w.total_reseeds_) && r.value(w.wolf_reseed_timer_) &&
                        r.value(w.win_wolf_kills_) && r.value(w.win_wolves_killed_) && r.value(w.total_wolf_kills_) &&
                        r.value(w.total_wolves_killed_) && r.vec(cs) && r.vec(w.food_) && r.vec(w.patches_) &&
                        r.vec(hof) && r.vec(st) && r.vec(ws) && r.vec(whof);
        if (!ok) { set_error(error, "truncated or corrupt snapshot"); return std::nullopt; }
        w.rng_.restore(rng_state, rng_inc);
        for (const auto& c : cs) w.creatures_.push_back(convert(c));
        for (const auto& e : hof) w.hall_of_fame_.push_back({e.score, e.generation, convert(e.genome)});
        for (const auto& x : st) w.stats_.push_back(convert(x));
        for (const auto& x : ws) w.wolves_.push_back(convert(x));
        for (const auto& e : whof) w.wolf_hall_of_fame_.push_back({e.score, e.generation, convert(e.genome)});
        for (auto& fd : w.food_) fd.kind = 0;  // was padding
        w.add_new_features();
        return w;
    };
    if (version <= 3) return read_old(v2::Config{}, v2::Creature{}, v2::HallOfFameEntry{}, v2::StatsSample{});
    if (version == 4) return read_old(v4::Config{}, v4::Creature{}, v4::HallOfFameEntry{}, v4::StatsSample{});

    // v5 to v8 share the file order. v5 to v7 creatures share a layout
    // (read as v7); wolves have not changed since v5.
    static_assert(sizeof(v5::Creature) == sizeof(v7::Creature) && sizeof(v6::Creature) == sizeof(v7::Creature) &&
                  sizeof(v5::Wolf) == sizeof(Wolf) && sizeof(v7::Wolf) == sizeof(Wolf) &&
                  sizeof(v5::HallOfFameEntry) == sizeof(v7::HallOfFameEntry) &&
                  sizeof(v5::WolfHallOfFameEntry) == sizeof(WolfHallOfFameEntry) && sizeof(v7::Grazer) == sizeof(Grazer));
    Config cfg;
    std::vector<v5::StatsSample> stats5;
    std::vector<v6::StatsSample> stats6;
    std::vector<v7::StatsSample> stats7;
    std::vector<v7::Creature> old_creatures;
    std::vector<v7::Food> old_food;
    std::vector<v7::HallOfFameEntry> old_hof;
    std::vector<v8::Creature> creatures8;
    std::vector<v8::HallOfFameEntry> hof8;
    std::vector<v8::StatsSample> stats8;
    std::vector<v8::Species> species8;
    std::vector<v9::StatsSample> stats9;
    std::vector<v9::Object> objects9;  // v8 objects have the same layout
    static_assert(sizeof(v8::Object) == sizeof(v9::Object) && sizeof(v9::Creature) == sizeof(v11::Creature) &&
                  sizeof(v9::Species) == sizeof(v11::Species) && sizeof(v9::HallOfFameEntry) == sizeof(v11::HallOfFameEntry));
    const bool no_trees = version < 10;
    std::vector<v10::StatsSample> stats10;
    static_assert(sizeof(v10::Object) == sizeof(v13::Object) && sizeof(v11::Object) == sizeof(v13::Object) &&
                  sizeof(v10::Tree) == sizeof(v11::Tree) && sizeof(v10::Creature) == sizeof(v11::Creature) &&
                  sizeof(v10::Species) == sizeof(v11::Species));
    // v9 to v11 creatures, hall of fame, species and trees are read as v11.
    const bool v9to11 = version >= 9 && version <= 11;
    std::vector<v11::Creature> creatures11;
    std::vector<v11::HallOfFameEntry> hof11;
    std::vector<v11::Species> species11;
    std::vector<v11::StatsSample> stats11;
    std::vector<v11::Tree> trees11;
    std::vector<v12::Creature> creatures12;
    std::vector<v12::StatsSample> stats12;
    static_assert(sizeof(v12::Object) == sizeof(v13::Object) && sizeof(v12::Tree) == sizeof(v13::Tree) &&
                  sizeof(v12::Species) == sizeof(Species) && sizeof(v12::HallOfFameEntry) == sizeof(HallOfFameEntry));
    // v10 to v13 objects, and v12 to v13 trees, are read as v13.
    std::vector<v13::Creature> creatures13;
    std::vector<v13::StatsSample> stats13;
    std::vector<v13::Object> objects13;
    std::vector<v13::Tree> trees13;
    const bool old = version < 8, v8file = version == 8;
    if (version == 5) {
        v5::Config old_cfg;
        if (!r.value(old_cfg)) { set_error(error, "truncated snapshot"); return std::nullopt; }
        cfg = convert(old_cfg);
    } else if (version == 6) {
        v6::Config old_cfg;
        if (!r.value(old_cfg)) { set_error(error, "truncated snapshot"); return std::nullopt; }
        cfg = convert(old_cfg);
    } else if (version == 7) {
        v7::Config old_cfg;
        if (!r.value(old_cfg)) { set_error(error, "truncated snapshot"); return std::nullopt; }
        cfg = convert(old_cfg);
    } else if (version == 8) {
        v8::Config old_cfg;
        if (!r.value(old_cfg)) { set_error(error, "truncated snapshot"); return std::nullopt; }
        cfg = convert(old_cfg);
    } else if (version == 9) {
        v9::Config old_cfg;
        if (!r.value(old_cfg)) { set_error(error, "truncated snapshot"); return std::nullopt; }
        cfg = convert(old_cfg);
    } else if (version == 10) {
        v10::Config old_cfg;
        if (!r.value(old_cfg)) { set_error(error, "truncated snapshot"); return std::nullopt; }
        cfg = convert(old_cfg);
    } else if (version == 11) {
        v11::Config old_cfg;
        if (!r.value(old_cfg)) { set_error(error, "truncated snapshot"); return std::nullopt; }
        cfg = convert(old_cfg);
    } else if (version == 12) {
        v12::Config old_cfg;
        if (!r.value(old_cfg)) { set_error(error, "truncated snapshot"); return std::nullopt; }
        cfg = convert(old_cfg);
    } else if (version == 13) {
        v13::Config old_cfg;
        if (!r.value(old_cfg)) { set_error(error, "truncated snapshot"); return std::nullopt; }
        cfg = convert(old_cfg);
    } else if (!r.value(cfg)) {
        set_error(error, "truncated snapshot");
        return std::nullopt;
    }
    // Learning traces were lengthened in v12; keep a world's own setting
    // unless it is the old default.
    if (version >= 9 && version <= 11 && cfg.learn_trace == 0.95f) cfg.learn_trace = 0.985f;
    // Biting got dearer and hidden neurons cheaper (Dec 13, still v14):
    // likewise, a world still on the old defaults moves to the new ones.
    if (cfg.bite_cost == 0.1f) cfg.bite_cost = 0.55f;
    if (cfg.neuron_cost == 0.015f) cfg.neuron_cost = 0.004f;
    World w(cfg, NoInit{});
    uint64_t rng_state = 0, rng_inc = 0;
    bool ok = r.value(rng_state) && r.value(rng_inc) && r.value(w.tick_) && r.value(w.next_id_) &&
              r.value(w.food_accumulator_) && r.value(w.win_eaten_) && r.value(w.win_creature_ticks_) &&
              r.value(w.win_births_) && r.value(w.win_two_parent_births_);
    if (ok && version >= 6) ok = r.value(w.year_event_) && r.value(w.year_event_for_);
    ok = ok && r.value(w.win_deaths_) && r.value(w.win_reseeds_) && r.value(w.total_births_) &&
         r.value(w.total_reseeds_) && r.value(w.wolf_reseed_timer_) && r.value(w.win_wolf_kills_) &&
         r.value(w.win_wolves_killed_) && r.value(w.total_wolf_kills_) && r.value(w.total_wolves_killed_) &&
         (old ? r.vec(old_creatures) : v8file ? r.vec(creatures8) : v9to11 ? r.vec(creatures11) : version == 12 ? r.vec(creatures12) : version == 13 ? r.vec(creatures13) : r.vec(w.creatures_)) &&
         (old ? r.vec(old_food) : r.vec(w.food_)) && r.vec(w.patches_) &&
         (old ? r.vec(old_hof) : v8file ? r.vec(hof8) : v9to11 ? r.vec(hof11) : r.vec(w.hall_of_fame_)) &&
         (version == 5 ? r.vec(stats5) : version == 6 ? r.vec(stats6) : version == 7 ? r.vec(stats7) : v8file ? r.vec(stats8) : version == 9 ? r.vec(stats9) : version == 10 ? r.vec(stats10) : version == 11 ? r.vec(stats11) : version == 12 ? r.vec(stats12) : version == 13 ? r.vec(stats13) : r.vec(w.stats_)) &&
         r.vec(w.wolves_) && r.vec(w.wolf_hall_of_fame_);
    if (ok && version >= 7)
        ok = r.value(w.grazer_reseed_timer_) && r.value(w.win_grazers_caught_) && r.value(w.win_grazers_hunted_) &&
             r.value(w.total_grazers_caught_) && r.value(w.total_grazers_hunted_) && r.vec(w.grazers_) &&
             r.vec(w.grazer_hall_of_fame_);
    if (ok && version >= 8)
        ok = r.vec(w.ponds_) && (no_trees ? r.vec(objects9) : version < 14 ? r.vec(objects13) : r.vec(w.objects_)) && (v8file ? r.vec(species8) : v9to11 ? r.vec(species11) : r.vec(w.species_)) && r.value(w.next_species_) &&
             r.value(w.features_from_day_) && r.value(w.fruit_accumulator_) && r.value(w.win_thirst_deaths_) &&
             r.value(w.win_throws_) && r.value(w.win_stone_hits_) && r.value(w.win_meat_eaten_);
    if (ok && version >= 10)
        ok = (version <= 11 ? r.vec(trees11) : version < 14 ? r.vec(trees13) : r.vec(w.trees_)) && r.value(w.win_nuts_cracked_) && r.value(w.win_nuts_smashed_) && r.value(w.win_fruit_knocked_);
    if (ok && version >= 11) {
        ok = r.value(w.soil_n_) && r.vec(w.moisture_) && r.vec(w.fertility_) && r.value(w.soil_timer_) &&
             r.value(w.wind_angle_) && r.value(w.wind_strength_) && r.value(w.win_sprouted_);
        const size_t cells = static_cast<size_t>(std::max(0, w.soil_n_) * std::max(0, w.soil_n_));
        if (ok && (w.moisture_.size() != cells || w.fertility_.size() != cells)) ok = false;
    }
    if (ok && version >= 12) ok = r.value(w.win_trees_died_);
    if (ok && version >= 13) ok = r.value(w.win_drops_) && r.value(w.win_cold_deaths_);
    if (ok && version >= 14) {
        ok = r.value(w.fire_n_) && r.vec(w.fuel_) && r.vec(w.flame_) && r.value(w.fire_timer_) && r.value(w.win_cells_ignited_) &&
             r.value(w.win_lightning_fires_) && r.value(w.win_spark_fires_) && r.value(w.win_sparks_) &&
             r.value(w.win_burn_deaths_) && r.value(w.win_cooked_eaten_) && r.value(w.win_seeds_carried_) &&
             r.value(w.win_nuts_roasted_);
        const size_t cells = static_cast<size_t>(std::max(0, w.fire_n_) * std::max(0, w.fire_n_));
        if (ok && (w.fuel_.size() != cells || w.flame_.size() != cells)) ok = false;
    }
    if (!ok) { set_error(error, "truncated or corrupt snapshot"); return std::nullopt; }
    for (const auto& x : creatures11) w.creatures_.push_back(convert(x));
    for (const auto& x : creatures12) w.creatures_.push_back(convert(x));
    for (const auto& x : creatures13) w.creatures_.push_back(convert(x));
    for (const auto& x : stats13) w.stats_.push_back(convert(x));
    for (const auto& x : objects13) w.objects_.push_back(convert(x));
    for (const auto& x : trees13) w.trees_.push_back(convert(x));
    for (const auto& x : stats12) w.stats_.push_back(convert(x));
    for (const auto& e : hof11) w.hall_of_fame_.push_back({e.score, e.generation, convert(e.genome)});
    for (const auto& x : species11) w.species_.push_back(convert(x));
    for (const auto& x : stats11) w.stats_.push_back(convert(x));
    for (const auto& x : trees11) w.trees_.push_back(convert(x));
    for (const auto& x : stats5) w.stats_.push_back(convert(x));
    for (const auto& x : stats6) w.stats_.push_back(convert(x));
    for (const auto& x : stats7) w.stats_.push_back(convert(x));
    for (const auto& x : stats8) w.stats_.push_back(convert(x));
    for (const auto& x : creatures8) w.creatures_.push_back(convert(x));
    for (const auto& e : hof8) w.hall_of_fame_.push_back({e.score, e.generation, convert(e.genome)});
    for (const auto& x : species8) w.species_.push_back(convert(x));
    for (const auto& x : stats9) w.stats_.push_back(convert(x));
    for (const auto& x : objects9) w.objects_.push_back(convert(x));
    for (const auto& x : stats10) w.stats_.push_back(convert(x));
    for (const auto& x : old_creatures) w.creatures_.push_back(convert(x));
    for (const auto& x : old_food) w.food_.push_back(convert(x));
    for (const auto& e : old_hof) w.hall_of_fame_.push_back({e.score, e.generation, convert(e.genome)});
    w.rng_.restore(rng_state, rng_inc);
    if (old) w.add_new_features();
    else if (no_trees) w.place_trees();
    if (version < 11 && w.moisture_.empty()) w.init_soil();
    // Trees from before v12 had no age: spread them over the first 60% of a
    // lifespan (by position in the list) so they do not all die at once.
    if (!trees11.empty()) w.stagger_tree_ages(false);
    if (version < 14) {
        // Fire arrives: branches become fuel, the ground gets its grass,
        // and wolves get new wolves' wariness of heat.
        for (auto& o : w.objects_)
            if (o.kind == obj::kBranch) o.fuel_s = w.cfg_.branch_burn_s;
        w.init_fire();
        for (auto& wf : w.wolves_) WolfGenome::add_fire_instinct(wf.genome);
        for (auto& e : w.wolf_hall_of_fame_) WolfGenome::add_fire_instinct(e.genome);
    }
    w.rebuild_fire_sources();
    return w;
}

}  // namespace veldt
