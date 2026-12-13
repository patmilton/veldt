// World save and load (format v15; v14 files are converted on load).
//
// Straight binary dump of trivially copyable structs with a header, version,
// and layout fingerprint. Legacy v1-v13 converters were removed once all active
// worlds moved to v14 (they remain in git history if ever needed).

#include <algorithm>
#include <cstddef>
#include <cstring>
#include <fstream>
#include <type_traits>

#include "veldt/world.hpp"
#include "snapshot_v14.hpp"

namespace veldt {

namespace {

constexpr char kMagic[8] = {'V', 'E', 'L', 'D', 'T', 'S', 'N', 'P'};
constexpr uint32_t kVersion = 15;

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
    return static_cast<uint32_t>(sizeof(v14::Config) * 31u + sizeof(v14::Creature) * 7u + sizeof(v14::Wolf) * 3u +
                                 sizeof(v14::StatsSample) + sizeof(v14::Grazer) * 5u + sizeof(v14::Object) * 11u +
                                 sizeof(v14::Species) * 13u + sizeof(v14::Food) * 17u + sizeof(v14::Tree) * 19u);
}
uint32_t layout_v15() {
    return static_cast<uint32_t>(sizeof(Config) * 31u + sizeof(Creature) * 7u + sizeof(Wolf) * 3u + sizeof(StatsSample) +
                                 sizeof(Grazer) * 5u + sizeof(Object) * 11u + sizeof(Species) * 13u + sizeof(Food) * 17u +
                                 sizeof(Tree) * 19u);
}

// ---- v14 -> v15: childhood, young-species protection, founding food fade.
// Only Config and StatsSample gained fields, at the end: copy the old bytes up
// to the first new field and keep the new defaults.
template <class New, class Old>
void prefix_copy(New& n, const Old& o, size_t first_new) {
    std::memcpy(static_cast<void*>(&n), &o, std::min(sizeof(Old), first_new));
}
Config convert(const v14::Config& o) {
    Config c;
    prefix_copy(c, o, offsetof(Config, juvenile_size));
    // A running world keeps its founding food on the curriculum clock it began with.
    c.food_fade_days = 0.0f;
    return c;
}
StatsSample convert(const v14::StatsSample& o) {
    StatsSample s;
    prefix_copy(s, o, offsetof(StatsSample, juveniles));
    return s;
}
// Every other saved struct is unchanged since v14.
static_assert(sizeof(v14::Creature) == sizeof(Creature) && sizeof(v14::Wolf) == sizeof(Wolf) &&
              sizeof(v14::Grazer) == sizeof(Grazer) && sizeof(v14::Object) == sizeof(Object) &&
              sizeof(v14::Species) == sizeof(Species) && sizeof(v14::Food) == sizeof(Food) &&
              sizeof(v14::Tree) == sizeof(Tree) && sizeof(v14::HallOfFameEntry) == sizeof(HallOfFameEntry));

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
    w.value(layout_v15());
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
    w.value(win_juvenile_deaths_);
    w.value(win_nursed_);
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
    if (!r.value(version) || version < 14 || version > kVersion) { set_error(error, "unsupported snapshot version"); return std::nullopt; }
    if (!r.value(layout) || layout != (version == 14 ? layout_v14() : layout_v15())) {
        set_error(error, "snapshot was written by a different build of Veldt");
        return std::nullopt;
    }

    Config cfg;
    if (version == 14) {
        v14::Config old;
        if (!r.value(old)) { set_error(error, "truncated snapshot"); return std::nullopt; }
        cfg = convert(old);
    } else if (!r.value(cfg)) {
        set_error(error, "truncated snapshot");
        return std::nullopt;
    }
    // Biting got dearer and hidden neurons cheaper (Dec 13, still v14):
    // a world still on the old defaults moves to the new ones.
    if (cfg.bite_cost == 0.1f) cfg.bite_cost = 0.55f;
    if (cfg.neuron_cost == 0.015f) cfg.neuron_cost = 0.004f;

    World w(cfg, NoInit{});
    uint64_t rng_state = 0, rng_inc = 0;
    bool ok = r.value(rng_state) && r.value(rng_inc) && r.value(w.tick_) && r.value(w.next_id_) &&
              r.value(w.food_accumulator_) && r.value(w.win_eaten_) && r.value(w.win_creature_ticks_) &&
              r.value(w.win_births_) && r.value(w.win_two_parent_births_) &&
              r.value(w.year_event_) && r.value(w.year_event_for_) &&
              r.value(w.win_deaths_) && r.value(w.win_reseeds_) && r.value(w.total_births_) &&
              r.value(w.total_reseeds_) && r.value(w.wolf_reseed_timer_) && r.value(w.win_wolf_kills_) &&
              r.value(w.win_wolves_killed_) && r.value(w.total_wolf_kills_) && r.value(w.total_wolves_killed_) &&
              r.vec(w.creatures_) && r.vec(w.food_) && r.vec(w.patches_) && r.vec(w.hall_of_fame_);
    if (ok && version == 14) {
        std::vector<v14::StatsSample> old;
        ok = r.vec(old);
        w.stats_.clear();
        w.stats_.reserve(old.size());
        for (const auto& o : old) w.stats_.push_back(convert(o));
    } else if (ok) {
        ok = r.vec(w.stats_);
    }
    ok = ok && r.vec(w.wolves_) && r.vec(w.wolf_hall_of_fame_) &&
              r.value(w.grazer_reseed_timer_) && r.value(w.win_grazers_caught_) && r.value(w.win_grazers_hunted_) &&
              r.value(w.total_grazers_caught_) && r.value(w.total_grazers_hunted_) && r.vec(w.grazers_) &&
              r.vec(w.grazer_hall_of_fame_) && r.vec(w.ponds_) && r.vec(w.objects_) && r.vec(w.species_) &&
              r.value(w.next_species_) && r.value(w.features_from_day_) && r.value(w.fruit_accumulator_) &&
              r.value(w.win_thirst_deaths_) && r.value(w.win_throws_) && r.value(w.win_stone_hits_) &&
              r.value(w.win_meat_eaten_) && r.vec(w.trees_) && r.value(w.win_nuts_cracked_) &&
              r.value(w.win_nuts_smashed_) && r.value(w.win_fruit_knocked_) &&
              r.value(w.soil_n_) && r.vec(w.moisture_) && r.vec(w.fertility_) && r.value(w.soil_timer_) &&
              r.value(w.wind_angle_) && r.value(w.wind_strength_) && r.value(w.win_sprouted_) &&
              r.value(w.win_trees_died_) && r.value(w.win_drops_) && r.value(w.win_cold_deaths_) &&
              r.value(w.fire_n_) && r.vec(w.fuel_) && r.vec(w.flame_) && r.value(w.fire_timer_) &&
              r.value(w.win_cells_ignited_) && r.value(w.win_lightning_fires_) && r.value(w.win_spark_fires_) &&
              r.value(w.win_sparks_) && r.value(w.win_burn_deaths_) && r.value(w.win_cooked_eaten_) &&
              r.value(w.win_seeds_carried_) && r.value(w.win_nuts_roasted_);
    if (ok && version >= 15) ok = r.value(w.win_juvenile_deaths_) && r.value(w.win_nursed_);
    const size_t soil_cells = static_cast<size_t>(std::max(0, w.soil_n_) * std::max(0, w.soil_n_));
    const size_t fire_cells = static_cast<size_t>(std::max(0, w.fire_n_) * std::max(0, w.fire_n_));
    if (ok && (w.moisture_.size() != soil_cells || w.fertility_.size() != soil_cells ||
               w.fuel_.size() != fire_cells || w.flame_.size() != fire_cells)) {
        ok = false;
    }
    if (!ok) { set_error(error, "truncated or corrupt snapshot"); return std::nullopt; }
    w.rng_.restore(rng_state, rng_inc);
    w.rebuild_fire_sources();
    return w;
}

}  // namespace veldt
