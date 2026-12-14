// World save and load (save format v23, chunked).
//
// File: the magic, a u32 version, then chunks until one named "end":
//   [u16 name length][name][u64 byte length][payload]
// The loader reads every chunk into a table first and then looks up what it
// knows by name. A chunk it does not find keeps the world's default, and one
// it does not know is skipped, so later versions can add state without
// breaking older saves. Plain structs (Config, Object, Tree, StatsSample,
// wolves, ...) are stored with their size and read by prefix copy: new fields
// go at the END of those structs. Genomes and brains are tagged records
// (serial.hpp), stored link by link. A creature is its CreatureState block,
// then its genome, then its brain.
//
// v22 and older saves (raw struct dumps) are not read: v23 replaced the
// dense brains. The v22 code is on the `backup-v22` tag.

#include <algorithm>
#include <cstring>
#include <fstream>
#include <iterator>
#include <map>
#include <type_traits>

#include "serial.hpp"
#include "veldt/world.hpp"

namespace veldt {

namespace {

constexpr char kMagic[8] = {'V', 'E', 'L', 'D', 'T', 'S', 'N', 'P'};
constexpr uint32_t kVersion = 23;

static_assert(std::is_trivially_copyable_v<Config>);
static_assert(std::is_trivially_copyable_v<CreatureState>);
static_assert(std::is_trivially_copyable_v<Creature>);
static_assert(std::is_trivially_copyable_v<Wolf>);
static_assert(std::is_trivially_copyable_v<Grazer>);
static_assert(std::is_trivially_copyable_v<Food>);
static_assert(std::is_trivially_copyable_v<FoodPatch>);
static_assert(std::is_trivially_copyable_v<WolfHallOfFameEntry>);
static_assert(std::is_trivially_copyable_v<StatsSample>);
static_assert(std::is_trivially_copyable_v<Object>);
static_assert(std::is_trivially_copyable_v<Pond>);
static_assert(std::is_trivially_copyable_v<Boulder>);
static_assert(std::is_trivially_copyable_v<Tree>);

// Wolves and grazers keep their small dense brains inside their structs. A
// change to that brain's size would shift the fields after it, so the save
// records it and refuses a mismatch rather than misreading.
constexpr uint32_t wolf_brain_layout() {
    return static_cast<uint32_t>(sizeof(WolfGenome) * 1000u + sizeof(WolfBrain) * 7u + kWolfInputs);
}

void set_error(std::string* error, const std::string& msg) {
    if (error) *error = msg;
}

// The world's plain counters and scalars, saved one chunk each by name.
#define VELDT_WORLD_SCALARS(X)                                                                                       \
    X(tick_) X(next_id_) X(next_node_id_) X(food_accumulator_) X(win_eaten_) X(win_creature_ticks_) X(win_births_)  \
    X(win_two_parent_births_) X(year_event_) X(year_event_for_) X(win_deaths_) X(win_reseeds_) X(total_births_)     \
    X(total_reseeds_) X(wolf_reseed_timer_) X(win_wolf_reseeds_) X(win_wolf_kills_) X(win_wolves_killed_)          \
    X(total_wolf_kills_) X(total_wolves_killed_) X(grazer_reseed_timer_) X(win_grazers_caught_)                   \
    X(win_grazers_hunted_) X(total_grazers_caught_) X(total_grazers_hunted_) X(next_species_)                    \
    X(features_from_day_) X(fruit_accumulator_) X(win_thirst_deaths_) X(win_throws_) X(win_stone_hits_)            \
    X(win_meat_eaten_) X(win_nuts_cracked_) X(win_nuts_smashed_) X(win_fruit_knocked_) X(win_knaps_)              \
    X(win_butchered_) X(win_tubers_dug_) X(win_creature_fights_) X(win_creature_kills_) X(soil_n_) X(soil_timer_) \
    X(wind_angle_) X(wind_strength_) X(win_sprouted_) X(win_trees_died_) X(win_drops_) X(win_cold_deaths_)        \
    X(fire_n_) X(fire_timer_) X(win_cells_ignited_) X(win_lightning_fires_) X(win_spark_fires_) X(win_sparks_)    \
    X(win_burn_deaths_) X(win_cooked_eaten_) X(win_seeds_carried_) X(win_nuts_roasted_) X(win_juvenile_deaths_)   \
    X(win_nursed_) X(win_pelts_dropped_) X(win_death_age_s_) X(trail_n_) X(rain_) X(rain_timer_)

// Plain vectors, saved one chunk each by name.
#define VELDT_WORLD_VECTORS(X)                                                                                 \
    X(food_) X(patches_) X(stats_) X(wolves_) X(wolf_hall_of_fame_) X(grazers_) X(grazer_hall_of_fame_) X(ponds_) \
    X(boulders_) X(objects_) X(trees_) X(moisture_) X(fertility_) X(fuel_) X(flame_) X(trampling_)

class FileOut {
public:
    explicit FileOut(std::ofstream& f) : f_(f) {}
    void chunk(std::string_view name, const serial::Out& body) {
        const auto len = static_cast<uint16_t>(name.size());
        f_.write(reinterpret_cast<const char*>(&len), sizeof len);
        f_.write(name.data(), static_cast<std::streamsize>(name.size()));
        const auto n = static_cast<uint64_t>(body.buf.size());
        f_.write(reinterpret_cast<const char*>(&n), sizeof n);
        f_.write(body.buf.data(), static_cast<std::streamsize>(body.buf.size()));
    }
    template <class T>
    void scalar(std::string_view name, const T& v) {
        serial::Out o;
        o.put(v);
        chunk(name, o);
    }

private:
    std::ofstream& f_;
};

}  // namespace

World::World(const Config& cfg, NoInit)
    : cfg_(cfg),
      rng_(cfg.seed),
      food_hash_(cfg.world_size, 10.0f),
      creature_hash_(cfg.world_size, 10.0f),
      grazer_hash_(cfg.world_size, 10.0f) {
    build_terrain();
}

bool World::save(const std::string& path, std::string* error) const {
    std::ofstream f(path, std::ios::binary | std::ios::trunc);
    if (!f) { set_error(error, "cannot open " + path + " for writing"); return false; }
    f.write(kMagic, sizeof kMagic);
    f.write(reinterpret_cast<const char*>(&kVersion), sizeof kVersion);
    FileOut out(f);
    {
        serial::Out o;
        serial::pod(o, cfg_);
        out.chunk("config", o);
    }
    {
        serial::Out o;
        o.put(rng_.state());
        o.put(rng_.increment());
        out.chunk("rng", o);
    }
    out.scalar("wolf_brain_layout", wolf_brain_layout());
#define VELDT_SAVE_SCALAR(name) out.scalar(#name, name);
    VELDT_WORLD_SCALARS(VELDT_SAVE_SCALAR)
#undef VELDT_SAVE_SCALAR
#define VELDT_SAVE_VECTOR(name) { serial::Out o; serial::pod_vec(o, name); out.chunk(#name, o); }
    VELDT_WORLD_VECTORS(VELDT_SAVE_VECTOR)
#undef VELDT_SAVE_VECTOR
    {
        serial::Out o;
        o.put(static_cast<uint64_t>(creatures_.size()));
        for (const auto& c : creatures_) {
            serial::pod(o, static_cast<const CreatureState&>(c));
            serial::genome(o, c.genome);
            serial::brain(o, c.brain, c.genome);
        }
        out.chunk("creatures_", o);
    }
    {
        serial::Out o;
        o.put(static_cast<uint64_t>(hall_of_fame_.size()));
        for (const auto& e : hall_of_fame_) {
            o.put(e.score);
            o.put(e.generation);
            serial::genome(o, e.genome);
        }
        out.chunk("hall_of_fame_", o);
    }
    {
        serial::Out o;
        o.put(static_cast<uint64_t>(species_.size()));
        for (const auto& s : species_) {
            o.put(s.id);
            o.put(s.members);
            o.put(s.born_day);
            o.put(s.hue);
            serial::genome(o, s.rep);
        }
        out.chunk("species_", o);
    }
    out.chunk("end", serial::Out{});
    if (!f) { set_error(error, "write failed for " + path); return false; }
    return true;
}

std::optional<World> World::load(const std::string& path, std::string* error) {
    std::ifstream f(path, std::ios::binary);
    if (!f) { set_error(error, "cannot open " + path); return std::nullopt; }
    const std::string data((std::istreambuf_iterator<char>(f)), std::istreambuf_iterator<char>());
    serial::In in(data.data(), data.size());
    char magic[8] = {};
    uint32_t version = 0;
    if (!in.bytes(magic, sizeof magic) || std::memcmp(magic, kMagic, sizeof kMagic) != 0) {
        set_error(error, path + " is not a Veldt snapshot");
        return std::nullopt;
    }
    if (!in.get(version) || version < 23) {
        set_error(error, "this world was saved by an older Veldt (save format v" + std::to_string(version) +
                             "); v23 replaced the creatures' brains and cannot read it. Start a new world (the old file is kept)");
        return std::nullopt;
    }
    if (version > kVersion) {
        set_error(error, "this world was saved by a newer Veldt (save format v" + std::to_string(version) + ")");
        return std::nullopt;
    }
    std::map<std::string, serial::In, std::less<>> chunks;
    for (;;) {
        uint16_t len = 0;
        uint64_t n = 0;
        std::string name;
        if (!in.get(len)) { set_error(error, "truncated snapshot"); return std::nullopt; }
        name.assign(in.here(), std::min<size_t>(len, in.left()));
        serial::In skip, body;
        if (!in.view(len, skip) || !in.get(n) || n > in.left() || !in.view(static_cast<size_t>(n), body)) {
            set_error(error, "truncated snapshot");
            return std::nullopt;
        }
        if (name == "end") break;
        chunks[name] = body;
    }
    auto chunk = [&](std::string_view name) -> serial::In* {
        auto it = chunks.find(name);
        return it == chunks.end() ? nullptr : &it->second;
    };
    auto corrupt = [&](const std::string& what) {
        set_error(error, "corrupt snapshot (" + what + ")");
        return std::nullopt;
    };

    Config cfg;
    if (serial::In* c = chunk("config"); !c || !serial::pod(*c, cfg)) return corrupt("config");
    if (serial::In* c = chunk("wolf_brain_layout")) {
        uint32_t layout = 0;
        if (!c->get(layout) || layout != wolf_brain_layout()) {
            set_error(error, "this world's wolves were saved by a build of Veldt with a different wolf brain");
            return std::nullopt;
        }
    }

    World w(cfg, NoInit{});
    uint64_t rng_state = 0, rng_inc = 0;
    if (serial::In* c = chunk("rng"); !c || !c->get(rng_state) || !c->get(rng_inc)) return corrupt("rng");
#define VELDT_LOAD_SCALAR(name)                                                                  \
    if (serial::In* c = chunk(#name)) {                                                          \
        if (c->left() != sizeof(w.name) || !c->get(w.name)) return corrupt(#name);               \
    }
    VELDT_WORLD_SCALARS(VELDT_LOAD_SCALAR)
#undef VELDT_LOAD_SCALAR
#define VELDT_LOAD_VECTOR(name) \
    if (serial::In* c = chunk(#name); c && !serial::pod_vec(*c, w.name)) return corrupt(#name);
    VELDT_WORLD_VECTORS(VELDT_LOAD_VECTOR)
#undef VELDT_LOAD_VECTOR
    if (serial::In* c = chunk("creatures_")) {
        uint64_t n = 0;
        if (!c->get(n) || n > (1u << 24)) return corrupt("creatures");
        w.creatures_.assign(static_cast<size_t>(n), Creature{});
        for (auto& cr : w.creatures_) {
            CreatureState st;
            if (!serial::pod(*c, st) || !serial::genome(*c, cr.genome) || !serial::brain(*c, cr.brain)) return corrupt("creature");
            static_cast<CreatureState&>(cr) = st;
        }
    }
    if (serial::In* c = chunk("hall_of_fame_")) {
        uint64_t n = 0;
        if (!c->get(n) || n > (1u << 20)) return corrupt("hall of fame");
        w.hall_of_fame_.assign(static_cast<size_t>(n), HallOfFameEntry{});
        for (auto& e : w.hall_of_fame_)
            if (!c->get(e.score) || !c->get(e.generation) || !serial::genome(*c, e.genome)) return corrupt("hall of fame");
    }
    if (serial::In* c = chunk("species_")) {
        uint64_t n = 0;
        if (!c->get(n) || n > (1u << 20)) return corrupt("species");
        w.species_.assign(static_cast<size_t>(n), Species{});
        for (auto& s : w.species_)
            if (!c->get(s.id) || !c->get(s.members) || !c->get(s.born_day) || !c->get(s.hue) || !serial::genome(*c, s.rep))
                return corrupt("species");
    }

    const size_t soil_cells = static_cast<size_t>(std::max(0, w.soil_n_) * std::max(0, w.soil_n_));
    const size_t fire_cells = static_cast<size_t>(std::max(0, w.fire_n_) * std::max(0, w.fire_n_));
    const size_t trail_cells = static_cast<size_t>(std::max(0, w.trail_n_) * std::max(0, w.trail_n_));
    if (w.moisture_.size() != soil_cells || w.fertility_.size() != soil_cells || w.fuel_.size() != fire_cells ||
        w.flame_.size() != fire_cells || w.trampling_.size() != trail_cells)
        return corrupt("grid sizes");
    // Never hand out a hidden-neuron id that is already in use.
    uint32_t top = kHiddenId0;
    for (const auto& c : w.creatures_) top = std::max(top, c.genome.max_node_id() + 1);
    for (const auto& e : w.hall_of_fame_) top = std::max(top, e.genome.max_node_id() + 1);
    for (const auto& s : w.species_) top = std::max(top, s.rep.max_node_id() + 1);
    w.next_node_id_ = std::max(w.next_node_id_, top);
    w.rng_.restore(rng_state, rng_inc);
    w.rebuild_fire_sources();
    return w;
}

}  // namespace veldt
