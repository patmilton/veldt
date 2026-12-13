// World save and load (format v21; v20, v19, v18, v17, v16, v15 and v14 files are converted on load).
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
#include "snapshot_v15.hpp"
#include "snapshot_v16.hpp"
#include "snapshot_v17.hpp"
#include "snapshot_v18.hpp"
#include "snapshot_v19.hpp"
#include "snapshot_v20.hpp"
#include "convert_v15.hpp"
#include "convert_v16.hpp"
#include "convert_v17.hpp"
#include "convert_v19.hpp"

namespace veldt {

namespace {

constexpr char kMagic[8] = {'V', 'E', 'L', 'D', 'T', 'S', 'N', 'P'};
constexpr uint32_t kVersion = 21;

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
    return static_cast<uint32_t>(sizeof(v15::Config) * 31u + sizeof(v15::Creature) * 7u + sizeof(v15::Wolf) * 3u +
                                 sizeof(v15::StatsSample) + sizeof(v15::Grazer) * 5u + sizeof(v15::Object) * 11u +
                                 sizeof(v15::Species) * 13u + sizeof(v15::Food) * 17u + sizeof(v15::Tree) * 19u);
}
uint32_t layout_v16() {
    return static_cast<uint32_t>(sizeof(v16::Config) * 31u + sizeof(v16::Creature) * 7u + sizeof(v16::Wolf) * 3u +
                                 sizeof(v16::StatsSample) + sizeof(v16::Grazer) * 5u + sizeof(v16::Object) * 11u +
                                 sizeof(v16::Species) * 13u + sizeof(v16::Food) * 17u + sizeof(v16::Tree) * 19u);
}
uint32_t layout_v17() {
    return static_cast<uint32_t>(sizeof(v17::Config) * 31u + sizeof(v17::Creature) * 7u + sizeof(v17::Wolf) * 3u +
                                 sizeof(v17::StatsSample) + sizeof(v17::Grazer) * 5u + sizeof(v17::Object) * 11u +
                                 sizeof(v17::Species) * 13u + sizeof(v17::Food) * 17u + sizeof(v17::Tree) * 19u);
}
uint32_t layout_v18() {
    return static_cast<uint32_t>(sizeof(v18::Config) * 31u + sizeof(v18::Creature) * 7u + sizeof(v18::Wolf) * 3u +
                                 sizeof(v18::StatsSample) + sizeof(v18::Grazer) * 5u + sizeof(v18::Object) * 11u +
                                 sizeof(v18::Species) * 13u + sizeof(v18::Food) * 17u + sizeof(v18::Tree) * 19u);
}
uint32_t layout_v19() {
    return static_cast<uint32_t>(sizeof(v19::Config) * 31u + sizeof(v19::Creature) * 7u + sizeof(v19::Wolf) * 3u +
                                 sizeof(v19::StatsSample) + sizeof(v19::Grazer) * 5u + sizeof(v19::Object) * 11u +
                                 sizeof(v19::Species) * 13u + sizeof(v19::Food) * 17u + sizeof(v19::Tree) * 19u);
}
uint32_t layout_v20() {
    return static_cast<uint32_t>(sizeof(v20::Config) * 31u + sizeof(v20::Creature) * 7u + sizeof(v20::Wolf) * 3u +
                                 sizeof(v20::StatsSample) + sizeof(v20::Grazer) * 5u + sizeof(v20::Object) * 11u +
                                 sizeof(v20::Species) * 13u + sizeof(v20::Food) * 17u + sizeof(v20::Tree) * 19u);
}
uint32_t layout_v21() {
    return static_cast<uint32_t>(sizeof(Config) * 31u + sizeof(Creature) * 7u + sizeof(Wolf) * 3u + sizeof(StatsSample) +
                                 sizeof(Grazer) * 5u + sizeof(Object) * 11u + sizeof(Species) * 13u + sizeof(Food) * 17u +
                                 sizeof(Tree) * 19u);
}

template <class New, class Old>
void prefix_copy(New& n, const Old& o, size_t first_new) {
    std::memcpy(static_cast<void*>(&n), &o, std::min(sizeof(Old), first_new));
}

// ---- v14 -> v15: childhood, young-species protection, founding food fade.
// Only Config and StatsSample gained fields, at the end: copy the old bytes up
// to the first new field and keep the new defaults.
v15::Config convert(const v14::Config& o) {
    v15::Config c;
    prefix_copy(c, o, offsetof(v15::Config, juvenile_size));
    // A running world keeps its founding food on the curriculum clock it began with.
    c.food_fade_days = 0.0f;
    return c;
}
v15::StatsSample convert(const v14::StatsSample& o) {
    v15::StatsSample s;
    prefix_copy(s, o, offsetof(v15::StatsSample, juveniles));
    return s;
}
static_assert(sizeof(v14::Creature) == sizeof(v15::Creature) && sizeof(v14::Wolf) == sizeof(v15::Wolf) &&
              sizeof(v14::Grazer) == sizeof(v15::Grazer) && sizeof(v14::Object) == sizeof(v15::Object) &&
              sizeof(v14::Species) == sizeof(v15::Species) && sizeof(v14::Food) == sizeof(v15::Food) &&
              sizeof(v14::Tree) == sizeof(v15::Tree) && sizeof(v14::HallOfFameEntry) == sizeof(v15::HallOfFameEntry));

// Every field of a creature but its genome, brain and the two per-output
// arrays, which are re-laid out when the brain changes shape.
template <class New, class Old>
void copy_creature_body(New& c, const Old& o) {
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
    c.food_eaten = o.food_eaten;
    c.children = o.children;
    c.mates = o.mates;
    c.alive = o.alive;
    c.killed_by_wolf = o.killed_by_wolf;
    c.windbreak = o.windbreak;
    c.enclosure = o.enclosure;
    c.felt_temp = o.felt_temp;
    c.gut_seed = o.gut_seed;
    c.gut_s = o.gut_s;
    c.fire_heat = o.fire_heat;
    c.in_fire = o.in_fire;
}

// ---- v15 -> v16: longer-horizon brains. Config and StatsSample gained
// fields at the end; Genome and Brain were re-laid out (kMaxHidden 24 -> 40),
// so Creature, HallOfFameEntry and Species are converted field by field.
v16::Config convert(const v15::Config& o) {
    v16::Config c;
    prefix_copy(c, o, offsetof(v16::Config, value_gamma));
    return c;
}
v16::StatsSample convert(const v15::StatsSample& o) {
    v16::StatsSample s;
    prefix_copy(s, o, offsetof(v16::StatsSample, mean_fov));
    return s;
}
v16::Creature convert(const v15::Creature& o, float fov) {
    v16::Creature c;
    copy_creature_body(c, o);
    c.genome = conv16::genome(o.genome, fov);
    c.brain = conv16::brain(o.brain);
    c.act = o.act;
    c.explore = o.explore;
    return c;
}
v16::HallOfFameEntry convert(const v15::HallOfFameEntry& o, float fov) {
    v16::HallOfFameEntry e;
    e.score = o.score;
    e.generation = o.generation;
    e.genome = conv16::genome(o.genome, fov);
    return e;
}
v16::Species convert(const v15::Species& o, float fov) {
    v16::Species sp;
    sp.id = o.id;
    sp.members = o.members;
    sp.born_day = o.born_day;
    sp.hue = o.hue;
    sp.rep = conv16::genome(o.rep, fov);
    return sp;
}

// ---- v16 -> v17: acoustics. Config and StatsSample gained fields at the
// end; Genome and Brain were re-laid out (kOutputs 7 -> 8 for call pitch,
// kInputs 80 -> 96), so Creature, HallOfFameEntry and Species are converted
// field by field. Wolves keep their layout (hearing used two spare columns).
v17::Config convert(const v16::Config& o) {
    v17::Config c;
    prefix_copy(c, o, offsetof(v17::Config, call_range_low));
    return c;
}
v17::StatsSample convert(const v16::StatsSample& o) {
    v17::StatsSample s;
    prefix_copy(s, o, offsetof(v17::StatsSample, mean_call_pitch));
    return s;
}
v17::Creature convert(const v16::Creature& o) {
    v17::Creature c;
    copy_creature_body(c, o);
    c.genome = conv17::genome(o.genome);
    c.brain = conv17::brain(o.brain);
    c.act = conv17::widen<v17::kOutputs>(o.act);
    c.act[out::kPitch] = 0.5f;  // what the converted brain will choose (sigmoid 0)
    c.explore = conv17::widen<v17::kOutputs>(o.explore);
    return c;
}
v17::HallOfFameEntry convert(const v16::HallOfFameEntry& o) {
    v17::HallOfFameEntry e;
    e.score = o.score;
    e.generation = o.generation;
    e.genome = conv17::genome(o.genome);
    return e;
}
v17::Species convert(const v16::Species& o) {
    v17::Species sp;
    sp.id = o.id;
    sp.members = o.members;
    sp.born_day = o.born_day;
    sp.hue = o.hue;
    sp.rep = conv17::genome(o.rep);
    return sp;
}
// ---- v17 -> v18: call tone and sound through obstacles. Config and
// StatsSample gained fields at the end; Genome and Brain gained a 9th output
// row (tone), so Creature, HallOfFameEntry and Species are converted field
// by field. The senses kept their 96 columns (slot 80 was spare).
v18::Config convert(const v17::Config& o) {
    v18::Config c;
    prefix_copy(c, o, offsetof(v18::Config, occlusion));
    return c;
}
v19::StatsSample convert(const v17::StatsSample& o) {
    v19::StatsSample s;
    prefix_copy(s, o, offsetof(v19::StatsSample, mean_call_tone));
    return s;
}
v19::Creature convert(const v17::Creature& o) {
    v19::Creature c;
    copy_creature_body(c, o);
    c.genome = conv18::genome(o.genome);
    c.brain = conv18::brain(o.brain);
    c.act = conv18::widen<v19::kOutputs>(o.act);  // tone 0: what the converted brain will choose (tanh 0)
    c.explore = conv18::widen<v19::kOutputs>(o.explore);
    return c;
}
v19::HallOfFameEntry convert(const v17::HallOfFameEntry& o) {
    v19::HallOfFameEntry e;
    e.score = o.score;
    e.generation = o.generation;
    e.genome = conv18::genome(o.genome);
    return e;
}
v19::Species convert(const v17::Species& o) {
    v19::Species sp;
    sp.id = o.id;
    sp.members = o.members;
    sp.born_day = o.born_day;
    sp.hue = o.hue;
    sp.rep = conv18::genome(o.rep);
    return sp;
}
// Every other saved struct is unchanged since v15.
static_assert(sizeof(v15::Wolf) == sizeof(Wolf) && sizeof(v15::Grazer) == sizeof(Grazer) &&
              sizeof(v15::Object) == sizeof(v19::Object) && sizeof(v15::Food) == sizeof(Food) &&
              sizeof(v15::Tree) == sizeof(Tree) && sizeof(v15::WolfHallOfFameEntry) == sizeof(WolfHallOfFameEntry) &&
              sizeof(v16::Wolf) == sizeof(Wolf) && sizeof(v16::WolfHallOfFameEntry) == sizeof(WolfHallOfFameEntry) &&
              sizeof(v17::Wolf) == sizeof(Wolf) && sizeof(v17::Grazer) == sizeof(Grazer) &&
              sizeof(v17::Object) == sizeof(v19::Object) && sizeof(v17::Food) == sizeof(Food) &&
              sizeof(v17::Tree) == sizeof(Tree) && sizeof(v17::WolfHallOfFameEntry) == sizeof(WolfHallOfFameEntry));

// ---- v18 -> v19: shade, thermal comfort and safe founding years. Only
// Config gained fields, at the end; every other saved struct is unchanged.
v19::Config convert(const v18::Config& o) {
    v19::Config c;
    prefix_copy(c, o, offsetof(v19::Config, shade_cooling));
    return c;
}
static_assert(sizeof(v18::Config) < sizeof(v19::Config) && sizeof(v18::Creature) == sizeof(v19::Creature) &&
              sizeof(v18::HallOfFameEntry) == sizeof(v19::HallOfFameEntry) && sizeof(v18::Species) == sizeof(v19::Species) &&
              sizeof(v18::StatsSample) == sizeof(v19::StatsSample) && sizeof(v18::Wolf) == sizeof(v19::Wolf) &&
              sizeof(v18::Grazer) == sizeof(v19::Grazer) && sizeof(v18::Object) == sizeof(v19::Object) &&
              sizeof(v18::Food) == sizeof(v19::Food) && sizeof(v18::Tree) == sizeof(v19::Tree) &&
              sizeof(v18::WolfHallOfFameEntry) == sizeof(v19::WolfHallOfFameEntry));

// ---- v19 -> v20: renewable materials, pelts and fibre, wearing, the
// narrow coat and food that keeps in the cold. Config, StatsSample, Object
// and Creature gained fields at the end; Genome and Brain gained a 10th
// output row (wear), so Creature, HallOfFameEntry and Species are converted
// field by field. The senses kept their 96 columns (81-84 were spare).
Config convert(const v19::Config& o) {
    Config c;
    prefix_copy(c, o, offsetof(Config, food_cold_keep));
    return c;
}
StatsSample convert(const v19::StatsSample& o) {
    StatsSample s;
    prefix_copy(s, o, offsetof(StatsSample, branches));
    return s;
}
Object convert(const v19::Object& o) {
    Object n;
    prefix_copy(n, o, offsetof(Object, cure));
    return n;
}
Creature convert(const v19::Creature& o) {
    Creature c;
    copy_creature_body(c, o);
    c.genome = conv20::genome(o.genome);
    c.brain = conv20::brain(o.brain);
    c.act = conv20::widen<kOutputs>(o.act);
    c.act[out::kWear] = 0.0f;  // nothing worn
    c.explore = conv20::widen<kOutputs>(o.explore);
    return c;
}
HallOfFameEntry convert(const v19::HallOfFameEntry& o) {
    HallOfFameEntry e;
    e.score = o.score;
    e.generation = o.generation;
    e.genome = conv20::genome(o.genome);
    return e;
}
Species convert(const v19::Species& o) {
    Species sp;
    sp.id = o.id;
    sp.members = o.members;
    sp.born_day = o.born_day;
    sp.hue = o.hue;
    sp.rep = conv20::genome(o.rep);
    return sp;
}
static_assert(sizeof(v19::Wolf) == sizeof(Wolf) && sizeof(v19::Grazer) == sizeof(Grazer) &&
              sizeof(v19::Food) == sizeof(Food) && sizeof(v19::Tree) == sizeof(Tree) &&
              sizeof(v19::WolfHallOfFameEntry) == sizeof(WolfHallOfFameEntry) && sizeof(v19::Pond) == sizeof(Pond) &&
              sizeof(v19::FoodPatch) == sizeof(FoodPatch));

// ---- v20 -> v21: place memory, social learning, multi-timescale traces,
// steadier grip, longer lives. Config, StatsSample and Creature gained
// fields at the end; Genome and Brain are unchanged (the place senses use
// spare columns 85-93, which mutation keeps at zero).
Config convert(const v20::Config& o) {
    Config c;
    prefix_copy(c, o, offsetof(Config, place_memory));
    return c;
}
StatsSample convert(const v20::StatsSample& o) {
    StatsSample s;
    prefix_copy(s, o, offsetof(StatsSample, places_known));
    return s;
}
Creature convert(const v20::Creature& o) {
    Creature c;
    prefix_copy(c, o, offsetof(Creature, place));
    return c;
}
static_assert(sizeof(v20::Genome) == sizeof(Genome) && sizeof(v20::Brain) == sizeof(Brain) &&
              offsetof(v20::Creature, worn) == offsetof(Creature, worn) &&
              sizeof(v20::HallOfFameEntry) == sizeof(HallOfFameEntry) && sizeof(v20::Species) == sizeof(Species) &&
              sizeof(v20::Object) == sizeof(Object) && sizeof(v20::Wolf) == sizeof(Wolf) &&
              sizeof(v20::Grazer) == sizeof(Grazer) && sizeof(v20::Food) == sizeof(Food) &&
              sizeof(v20::Tree) == sizeof(Tree) && sizeof(v20::WolfHallOfFameEntry) == sizeof(WolfHallOfFameEntry) &&
              sizeof(v20::Pond) == sizeof(Pond) && sizeof(v20::FoodPatch) == sizeof(FoodPatch) &&
              offsetof(v20::Config, coat_band_days) == offsetof(Config, coat_band_days) &&
              offsetof(v20::StatsSample, coat_band) == offsetof(StatsSample, coat_band));

template <class Old, class New, class F>
bool read_converted(Reader& r, std::vector<New>& out, F&& conv) {
    std::vector<Old> old;
    if (!r.vec(old)) return false;
    out.clear();
    out.reserve(old.size());
    for (const auto& o : old) out.push_back(conv(o));
    return true;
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
    w.value(layout_v21());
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
    w.value(win_pelts_dropped_);  // v20
    w.value(win_death_age_s_);    // v21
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
    const uint32_t expect = version == 14 ? layout_v14() : version == 15 ? layout_v15() : version == 16 ? layout_v16()
                          : version == 17 ? layout_v17() : version == 18 ? layout_v18() : version == 19 ? layout_v19() : version == 20 ? layout_v20() : layout_v21();
    if (!r.value(layout) || layout != expect) {
        set_error(error, "snapshot was written by a different build of Veldt");
        return std::nullopt;
    }

    Config cfg;
    if (version <= 19) {
    v19::Config old19;
    if (version <= 18) {
    v18::Config old18;
    if (version <= 17) {
    v17::Config old17;
    if (version <= 16) {
        v16::Config old16;
        if (version <= 15) {
            v15::Config old15;
            if (version == 14) {
                v14::Config old14;
                if (!r.value(old14)) { set_error(error, "truncated snapshot"); return std::nullopt; }
                old15 = convert(old14);
            } else if (!r.value(old15)) {
                set_error(error, "truncated snapshot");
                return std::nullopt;
            }
            old16 = convert(old15);
        } else if (!r.value(old16)) {
            set_error(error, "truncated snapshot");
            return std::nullopt;
        }
        old17 = convert(old16);
    } else if (!r.value(old17)) {
        set_error(error, "truncated snapshot");
        return std::nullopt;
    }
    old18 = convert(old17);
    } else if (!r.value(old18)) {
        set_error(error, "truncated snapshot");
        return std::nullopt;
    }
    old19 = convert(old18);
    // Enclosures hold a little more warmth since v19 (0.2 before).
    if (old19.enclosure_warmth == 0.2f) old19.enclosure_warmth = 0.28f;
    } else if (!r.value(old19)) {
        set_error(error, "truncated snapshot");
        return std::nullopt;
    }
    cfg = convert(old19);
    // The narrow coat eases in from the day an older world is loaded.
    float loaded_day = 0.0f;
    {
        const std::streampos at = f.tellg();
        uint64_t st = 0, inc = 0, tick = 0;
        if (r.value(st) && r.value(inc) && r.value(tick)) loaded_day = static_cast<float>(tick) / cfg.ticks_per_second / cfg.seconds_per_day;
        f.seekg(at);
    }
    cfg.coat_band_from_day = loaded_day;
    } else if (version == 20) {
        v20::Config old20;
        if (!r.value(old20)) { set_error(error, "truncated snapshot"); return std::nullopt; }
        cfg = convert(old20);
    } else if (!r.value(cfg)) {
        set_error(error, "truncated snapshot");
        return std::nullopt;
    }
    // Longer lives and childhood, and a larger tool reward (v21): a world
    // still on the old defaults moves to the new ones.
    if (version <= 20) {
        if (cfg.lifespan_days == 5.0f) cfg.lifespan_days = 10.0f;
        if (cfg.maturity_days == 0.5f) cfg.maturity_days = 1.0f;
        if (cfg.tool_reward == 0.12f) cfg.tool_reward = 0.2f;
    }
    // Old genomes keep the world's fixed sight cone as their fov gene.
    const float old_fov = cfg.fov;
    // Biting got dearer and hidden neurons cheaper (Dec 13, v14), then biting
    // eased back to 0.30 (v16) after it starved fresh worlds: a world still
    // on an old default moves to the current one.
    if (cfg.bite_cost == 0.1f || cfg.bite_cost == 0.55f) cfg.bite_cost = 0.30f;
    if (cfg.neuron_cost == 0.015f) cfg.neuron_cost = 0.004f;
    // Deep calls carry 58 units since v18 (46 before), well past wolf scent.
    if (cfg.call_range_low == 46.0f) cfg.call_range_low = 58.0f;

    World w(cfg, NoInit{});
    uint64_t rng_state = 0, rng_inc = 0;
    bool ok = r.value(rng_state) && r.value(rng_inc) && r.value(w.tick_) && r.value(w.next_id_) &&
              r.value(w.food_accumulator_) && r.value(w.win_eaten_) && r.value(w.win_creature_ticks_) &&
              r.value(w.win_births_) && r.value(w.win_two_parent_births_) &&
              r.value(w.year_event_) && r.value(w.year_event_for_) &&
              r.value(w.win_deaths_) && r.value(w.win_reseeds_) && r.value(w.total_births_) &&
              r.value(w.total_reseeds_) && r.value(w.wolf_reseed_timer_) && r.value(w.win_wolf_kills_) &&
              r.value(w.win_wolves_killed_) && r.value(w.total_wolf_kills_) && r.value(w.total_wolves_killed_);
    const bool old = version <= 15;
    if (ok && old) {
        // v14 and v15 creatures, hall of fame and species share one layout.
        ok = read_converted<v15::Creature>(r, w.creatures_, [&](const v15::Creature& o) { return convert(convert(convert(convert(o, old_fov)))); }) &&
             r.vec(w.food_) && r.vec(w.patches_) &&
             read_converted<v15::HallOfFameEntry>(r, w.hall_of_fame_, [&](const v15::HallOfFameEntry& o) { return convert(convert(convert(convert(o, old_fov)))); });
    } else if (ok && version == 16) {
        ok = read_converted<v16::Creature>(r, w.creatures_, [](const v16::Creature& o) { return convert(convert(convert(o))); }) &&
             r.vec(w.food_) && r.vec(w.patches_) &&
             read_converted<v16::HallOfFameEntry>(r, w.hall_of_fame_, [](const v16::HallOfFameEntry& o) { return convert(convert(convert(o))); });
    } else if (ok && version == 17) {
        ok = read_converted<v17::Creature>(r, w.creatures_, [](const v17::Creature& o) { return convert(convert(o)); }) &&
             r.vec(w.food_) && r.vec(w.patches_) &&
             read_converted<v17::HallOfFameEntry>(r, w.hall_of_fame_, [](const v17::HallOfFameEntry& o) { return convert(convert(o)); });
    } else if (ok && version <= 19) {
        ok = read_converted<v19::Creature>(r, w.creatures_, [](const v19::Creature& o) { return convert(o); }) &&
             r.vec(w.food_) && r.vec(w.patches_) &&
             read_converted<v19::HallOfFameEntry>(r, w.hall_of_fame_, [](const v19::HallOfFameEntry& o) { return convert(o); });
    } else if (ok && version == 20) {
        ok = read_converted<v20::Creature>(r, w.creatures_, [](const v20::Creature& o) { return convert(o); }) &&
             r.vec(w.food_) && r.vec(w.patches_) && r.vec(w.hall_of_fame_);
    } else if (ok) {
        ok = r.vec(w.creatures_) && r.vec(w.food_) && r.vec(w.patches_) && r.vec(w.hall_of_fame_);
    }
    if (ok && version == 14) {
        ok = read_converted<v14::StatsSample>(r, w.stats_, [](const v14::StatsSample& o) { return convert(convert(convert(convert(convert(o))))); });
    } else if (ok && version == 15) {
        ok = read_converted<v15::StatsSample>(r, w.stats_, [](const v15::StatsSample& o) { return convert(convert(convert(convert(o)))); });
    } else if (ok && version == 16) {
        ok = read_converted<v16::StatsSample>(r, w.stats_, [](const v16::StatsSample& o) { return convert(convert(convert(o))); });
    } else if (ok && version == 17) {
        ok = read_converted<v17::StatsSample>(r, w.stats_, [](const v17::StatsSample& o) { return convert(convert(o)); });
    } else if (ok && version <= 19) {
        ok = read_converted<v19::StatsSample>(r, w.stats_, [](const v19::StatsSample& o) { return convert(o); });
    } else if (ok && version == 20) {
        ok = read_converted<v20::StatsSample>(r, w.stats_, [](const v20::StatsSample& o) { return convert(o); });
    } else if (ok) {
        ok = r.vec(w.stats_);
    }
    ok = ok && r.vec(w.wolves_) && r.vec(w.wolf_hall_of_fame_) &&
              r.value(w.grazer_reseed_timer_) && r.value(w.win_grazers_caught_) && r.value(w.win_grazers_hunted_) &&
              r.value(w.total_grazers_caught_) && r.value(w.total_grazers_hunted_) && r.vec(w.grazers_) &&
              r.vec(w.grazer_hall_of_fame_) && r.vec(w.ponds_) &&
              (version <= 19 ? read_converted<v19::Object>(r, w.objects_, [](const v19::Object& o) { return convert(o); }) : r.vec(w.objects_)) &&
              (old ? read_converted<v15::Species>(r, w.species_, [&](const v15::Species& o) { return convert(convert(convert(convert(o, old_fov)))); })
               : version == 16 ? read_converted<v16::Species>(r, w.species_, [](const v16::Species& o) { return convert(convert(convert(o))); })
               : version == 17 ? read_converted<v17::Species>(r, w.species_, [](const v17::Species& o) { return convert(convert(o)); })
               : version <= 19 ? read_converted<v19::Species>(r, w.species_, [](const v19::Species& o) { return convert(o); })
                               : r.vec(w.species_)) &&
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
    if (ok && version >= 20) ok = r.value(w.win_pelts_dropped_);
    if (ok && version >= 21) ok = r.value(w.win_death_age_s_);
    const size_t soil_cells = static_cast<size_t>(std::max(0, w.soil_n_) * std::max(0, w.soil_n_));
    const size_t fire_cells = static_cast<size_t>(std::max(0, w.fire_n_) * std::max(0, w.fire_n_));
    if (ok && (w.moisture_.size() != soil_cells || w.fertility_.size() != soil_cells ||
               w.fuel_.size() != fire_cells || w.flame_.size() != fire_cells)) {
        ok = false;
    }
    if (!ok) { set_error(error, "truncated or corrupt snapshot"); return std::nullopt; }
    // Wolves from before v17 had no ears: give them (and the wolves they
    // breed from) the same small pull toward calls that new wolves start with.
    if (version <= 16) {
        for (auto& wolf : w.wolves_) WolfGenome::add_hearing_instinct(wolf.genome);
        for (auto& e : w.wolf_hall_of_fame_) WolfGenome::add_hearing_instinct(e.genome);
    }
    w.rng_.restore(rng_state, rng_inc);
    w.rebuild_fire_sources();
    return w;
}

}  // namespace veldt
