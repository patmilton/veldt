#pragma once
// The Phase 0 world: a walled 2D arena with drifting food patches and
// evolving creatures. Single-threaded and deterministic: the same Config
// (including seed) always produces the same sequence of states.

#include <array>
#include <cmath>
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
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
    uint8_t kind = 0;  // bit 0: meat (else plant); bit 1: cooked (v14)
};

struct Pond {
    Vec2 center;
    float radius = 6.0f;
    float base_radius = 6.0f;  // swells slightly in rain, shrinks in droughts (v22)
};

// Immovable rock formations (v22): hillsides carry natural U-shaped boulder
// alcoves that block wind, rain, sound and wolves, and wedge loose objects.
struct Boulder {
    Vec2 pos;
    float radius = 1.0f;
    bool overhang = false;  // casts overhead shade and rain cover nearby
};

namespace food {
constexpr uint8_t kMeat = 1;
constexpr uint8_t kCooked = 2;
}  // namespace food

namespace obj {
constexpr uint8_t kStone = 0;
constexpr uint8_t kBranch = 1;
constexpr uint8_t kFruit = 2;
constexpr uint8_t kNut = 3;      // a seed in a hard shell
constexpr uint8_t kPelt = 4;     // a hide from a kill (v20): soft, warm, rots unless cured
constexpr uint8_t kFiber = 5;    // plant fibre and dry bark (v20): light, warm-ish, tinder
constexpr uint8_t kCarcass = 6;  // heavy kill carcass (v22): gnaw slowly or butcher with a stone
constexpr uint8_t kMeat = 7;     // carryable meat chunk (v22): butchered from a carcass, smoke-curable
constexpr uint8_t kTuber = 8;    // buried root (v22): dug from lush soil with a stick or stone
constexpr int kKinds = 9;
}  // namespace obj

// Seed genes, carried by trees and their nuts (save format v10). Today they
// set a nut's food value and shell; later, nuts that lie long enough may
// sprout into new trees with these genes, slightly mutated.
namespace plant {
constexpr int kCalories = 0;
constexpr int kHardness = 1;   // 0 soft .. 1 needs a hard knock
constexpr int kGrowth = 2;
constexpr int kHardiness = 3;  // drought and cold tolerance
}  // namespace plant

namespace tree {
constexpr uint8_t kFruitTree = 0;  // fruit hangs high: knock it down with a branch, or wait for it to fall
constexpr uint8_t kNutTree = 1;    // drops hard nuts: crack them with a stone
}  // namespace tree

struct Tree {
    Vec2 pos;
    float radius = 2.2f;            // canopy
    uint8_t kind = tree::kFruitTree;
    float hanging = 0.0f;           // ripe fruit up in the tree (whole ones count)
    float knock_cooldown_s = 0.0f;
    std::array<float, 4> plant{};   // seed genes
    // Save format v12.
    float age_s = 0.0f;
    bool alive = true;
    // Save format v14.
    float burning_s = 0.0f;         // seconds of fire left in the tree, 0 if not burning
};

// A loose physical object. Creatures push it by walking into it, carry it
// with grab, and throw it by letting go.
struct Object {
    uint64_t id = 0;
    Vec2 pos;
    Vec2 vel;
    float age_s = 0.0f;
    uint64_t held_by = 0;      // creature id, 0 if loose
    uint64_t thrown_by = 0;    // set while a throw is in flight
    uint8_t kind = obj::kStone;
    bool alive = true;
    std::array<float, 4> plant{};  // nuts: seed genes from the tree (v10)
    // Save format v14.
    float heat = 0.0f;         // 0 cold .. 1 burning hot
    float fuel_s = 0.0f;       // seconds it can still burn (branches), 0 if it cannot burn
    uint8_t cooked = 0;        // fruit: cooked in a fire
    // Save format v20.
    float cure = 0.0f;         // pelts & cured food: 0 raw .. 1 cured/dried
    float condition = 1.0f;    // pelts, fibre, branches, carcasses, meat, tubers: 1 whole .. 0 gone
    // Save format v22.
    float sharpness = 0.0f;    // stones & sharpened branches: 0 dull .. 1 razor-flaked
};

// What an object is like to the touch and in the hand. Tools work through
// these, not through what kind of thing they are, so a new object or an
// evolved nut fits in without new rules.
struct PhysicalProps {
    float hardness = 0.0f;    // 0 soft .. 1 rock-hard
    float length = 0.0f;      // 0 compact .. 1 long (reach)
    float mass = 0.0f;        // 0 light .. 1 heavy
    float edible = 0.0f;      // 0 inedible .. 1 calorie-rich
    float insulation = 0.0f;  // 0 none .. 1 keeps the body warm (v20)
    float sharpness = 0.0f;   // 0 dull .. 1 sharp cutting/piercing edge (v22)
};
PhysicalProps object_props(const Object& o);

// Cracking nuts (see crack_chance in world.cpp).
float crack_chance(float force, float shell);  // per strike, 0..1
constexpr float kStrikesPerSecond = 4.0f;      // how often a biting mouth strikes a nut
constexpr float kSkid = 2.5f;                  // speed a nut skids away after a failed strike
constexpr float kThrowForce = 1.35f;           // a full-speed thrown stone strikes like a held one

// Solid things (see body.cpp). No rule builds a wall or a hearth; these are
// just how bodies, stones, branches and trunks push on each other.
constexpr float kTrunkRadius = 0.5f;     // the solid part of a tree
constexpr float kFiberBurnS = 20.0f;     // a tuft of fibre burns this long (tinder)
constexpr float kObjectRadius[obj::kKinds] = {0.45f, 0.55f, 0.4f, 0.3f, 0.5f, 0.3f, 0.70f, 0.35f, 0.32f};
constexpr float kMaxObjectRadius = 0.70f;  // the largest of kObjectRadius (object index queries)
// Only something soft and limp drapes over a body (v21 playtest fix): hard,
// stiff or juicy things (stones, branches, nuts, fruit) slide off. Pelts
// (0.05) and fibre (0.02) drape.
constexpr float kDrapeHardness = 0.08f;
inline bool drapes(const PhysicalProps& p) { return p.hardness <= kDrapeHardness && p.edible <= 0.0f; }
// Loose branches rot away over about this many days (x 1.4 on wet ground,
// x 0.6 on dry), returning a little fertility; burning still takes them first.
constexpr float kBranchRotDays = 30.0f;
constexpr float kTouching = 0.1f;        // gap that still counts as touching
constexpr float kWedgedResist = 400.0f;  // a wedged stone or branch is this much harder to shove (friction in the pile)
constexpr float kWolfMass = 2.0f;        // a wolf's body, against size^2 for creatures
constexpr float kBitingSpeed = 0.75f;    // top speed with the head down biting

struct Species {
    uint32_t id = 0;
    uint32_t members = 0;
    float born_day = 0.0f;
    float hue = 0.0f;          // members' mean hue, for drawing
    Genome rep;                // a current member, compared against at each census
};

struct FoodPatch {
    Vec2 center;
    Vec2 velocity;
    float phase = 0.0f;     // offset in the season cycle
    float richness = 1.0f;  // current share weight, recomputed every tick
};

// Everything about a creature but its genome and brain. Saved as one block
// (v23 chunked format): new fields go at the END, and older saves load them
// at their defaults.
struct CreatureState {
    uint64_t id = 0;
    uint64_t parent_id = 0;
    uint64_t parent2_id = 0;   // the other parent, 0 if bred alone
    uint32_t generation = 0;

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

    // Body state.
    float hydration = 1.0f;
    float body_temp = 0.0f;  // -1 freezing, 0 comfortable, +1 overheating
    float fat = 0.0f;        // energy stored as fat
    float stamina = 1.0f;
    uint64_t held = 0;       // id of the object in the mouth, 0 if none
    uint32_t species = 0;
    uint8_t family = 0;      // founding family 1..4 in a world started from saved families, else 0
    bool drank = false;
    bool in_water = false;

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
    // Save format v13: shelter at this spot, updated each tick.
    float windbreak = 0.0f;   // share of the wind blocked, 0..1
    float enclosure = 0.0f;   // how closely surrounded, 0..1
    float felt_temp = 0.0f;   // temperature felt here after shelter
    // Save format v14.
    std::array<float, kOutputs> explore{};  // a learner's lasting random variation on each action
    std::array<float, 4> gut_seed{};        // seed genes of a fruit eaten whole
    float gut_s = 0.0f;                     // seconds until that seed passes, 0 if none
    float fire_heat = 0.0f;                 // radiant heat of fire felt here, 0..1
    bool in_fire = false;                   // standing in flames this tick
    // Save format v20.
    uint64_t worn = 0;                      // id of the object on the body, 0 if none (its held_by is this creature too)
    // Save format v21. Remembered places (place::kHome, kMeal, kDanger): the
    // spot (x, y) and how strongly it is remembered (0 = nothing), never
    // inherited. The spot moves with the body (path integration) and drifts
    // a little with every step taken.
    std::array<float, 3 * place::kSlots> place{};
    float imitated = 0.0f;                  // lifetime seconds of watching kin's habits pay off (social learning)
    // Save format v22.
    float wetness = 0.0f;                   // 0 dry .. 1 soaked (rain or wading)
    float torpor = 0.0f;                    // 0 awake .. 1 deep sheltered rest
};

struct Creature : CreatureState {
    Genome genome;   // saved gene by gene (snapshot.cpp)
    Brain brain;     // saved field by field (snapshot.cpp)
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
    // Water, temperature, body and objects.
    float mean_hydration = 0.0f;
    float mean_body_temp = 0.0f;
    float mean_fat = 0.0f;       // share of fat store filled
    float mean_coat = 0.0f;
    float mean_diet = 0.0f;
    int thirst_deaths = 0;       // in the window
    int holding = 0;             // creatures holding something now
    int throws = 0;              // in the window
    int stone_hits = 0;          // thrown objects that hit a wolf or grazer, in the window
    int meat_eaten = 0;          // in the window
    int species = 0;             // species with at least 2 members
    std::array<int, 4> family_pop{};  // creatures descended from each founding family
    float light = 1.0f;
    int year_event = 0;       // 0 none, 1 drought, 2 hard winter
    // Share of births in the window that had two parents.
    float two_parent_share = 0.0f;
    // Save format v9 (new fields go at the end).
    float mean_plasticity = 0.0f;  // plasticity gene
    float mean_learned = 0.0f;     // mean size of learned link changes x100
    // Save format v10.
    int nuts_cracked = 0;          // with a held stone
    int nuts_smashed = 0;          // by a thrown stone
    int fruit_knocked = 0;         // knocked down with a branch
    // Save format v11.
    float mean_moisture = 0.0f;
    float mean_fertility = 0.0f;
    int trees = 0;
    int sprouted = 0;
    float wind = 0.0f;
    float mean_nut_hardness = 0.0f;  // of nut trees
    // Save format v12.
    int trees_died = 0;
    // Save format v13.
    int drops = 0;                  // objects set down gently
    float shelter = 0.0f;           // mean shelter (wind blocked, enclosure) of creatures feeling cold, 0..1
    float shelter_baseline = 0.0f;  // the same measured at random spots: what chance alone gives
    int cold_creatures = 0;         // creatures feeling cold at the sample
    int cold_deaths = 0;
    float mean_felt_temp = 0.0f;
    // Save format v14.
    int burning_cells = 0;          // ground cells on fire now
    int cells_ignited = 0;          // in the window
    int lightning_fires = 0;        // fires lit by lightning, in the window
    int spark_fires = 0;            // fires lit by a creature's spark, in the window
    int sparks = 0;                 // sparks struck, in the window
    int burn_deaths = 0;
    int cooked_eaten = 0;           // cooked meals, in the window
    int torches = 0;                // creatures holding something burning now
    float near_fire_share = 0.0f;   // share of creatures feeling a fire's warmth now
    float near_fire_cold_share = 0.0f;  // the same among creatures feeling cold, -1 if none
    float mean_fuel = 0.0f;         // ground fuel, 0..1
    int seeds_carried = 0;          // seeds that passed a gut and sprouted, in the window
    float mean_fruit_calories = 0.0f;   // of fruit trees
    int fruit_trees = 0;
    int nuts_roasted = 0;           // nuts opened by fire, in the window
    float mean_tree_hardiness = 0.0f;
    // Save format v15.
    int juveniles = 0;              // creatures still growing, now
    int juvenile_deaths = 0;        // in the window
    float nursed = 0.0f;            // energy passed adult to child, in the window
    int young_species = 0;          // species still under young-species protection, now
    float juvenile_huddle_share = -1.0f;  // share of juveniles touching a relative now, -1 if none
    // Save format v16: longer-horizon brains.
    float mean_fov = 0.0f;           // sight cone, radians
    float mean_memory_s = 0.0f;      // mean time constant of active hidden neurons, seconds
    float slow_neuron_share = 0.0f;  // share of active hidden neurons slower than 1 s
    // Save format v17: acoustics. Pitch runs 0 deep .. 1 shrill.
    float mean_call_pitch = -1.0f;       // of creatures calling now, -1 if none
    float near_wolf_call_pitch = -1.0f;  // of callers that see a wolf now, -1 if none
    float wolves_hearing_share = -1.0f;  // share of wolves hearing a call now, -1 if no wolves
    // Save format v18: call tone and sound through obstacles. Tone is stored
    // 0 smooth .. 1 harsh (the actuator's -1..+1 mapped), -1 if no sample.
    float mean_call_tone = -1.0f;        // of creatures calling now
    float near_wolf_call_tone = -1.0f;   // of callers that see a wolf now
    // Share of a call's loudness lost to obstacles, averaged over 8 spots
    // round each caller at half its call's range, for callers in an enclosure (>= 0.5) and the
    // rest. -1 if no such caller.
    float sheltered_call_muffling = -1.0f;
    float exposed_call_muffling = -1.0f;
    // Save format v20: renewable materials and wearing.
    int branches = 0;               // loose branches on the ground
    int pelts = 0;                  // pelts anywhere (loose, carried or worn)
    int fibers = 0;
    int stones_in_piles = 0;        // stones wedged against others or a trunk
    int pelts_dropped = 0;          // in the window (kills)
    float wearing_share = 0.0f;     // share of creatures wearing something
    float mean_worn_insulation = 0.0f;  // over creatures wearing something, -1 if none
    float coat_band = 1.0f;         // coat warmth genes give now (1 = the old full band)
    // Save format v21: place memory and social learning.
    float places_known = 0.0f;      // mean remembered places per creature (0..3)
    float home_known_share = 0.0f;  // share of creatures remembering a home
    float near_home_share = -1.0f;  // of those, the share within place_near of it now; -1 if none
    float danger_known_share = 0.0f;  // share remembering where they got hurt
    float imitation_rate = 0.0f;    // seconds of watching kin's habits pay off, per creature per day of life
    float mean_lifespan_days = -1.0f;  // mean age at death in the window, -1 if nobody died
    // Save format v22: overhaul metrics.
    float alcove_share = 0.0f;         // share of creatures currently sheltered by rocky alcoves
    float rain = 0.0f;                 // rain intensity at the sample (0..1)
    float mean_wetness = 0.0f;         // mean creature wetness (0..1)
    float mean_trampling = 0.0f;       // mean ground trampling across the map (0..1)
    float mean_sharpness = 0.0f;       // mean sharpness of stones & branches
    int knaps = 0;                     // stone/spear sharpening events in the window
    int butchered = 0;                 // meat chunks carved from carcasses in the window
    int tubers_dug = 0;                // buried tubers unearthed in the window
    int cured_food = 0;                // cured meat/fruit/tubers currently on the map
    float torpor_share = 0.0f;         // share of creatures in deep rest (torpor >= 0.5)
    int creature_fights = 0;           // non-kin bite hits in the window
    int creature_kills = 0;            // creatures killed by non-kin in the window
    // v23: sparse brains and ecological wolves.
    float mean_links = 0.0f;           // links per creature brain
    float max_links = 0.0f;            // largest brain, in links
    float wolf_stomach = 0.0f;         // mean wolf belly fullness 0..1
    int wolf_reseeds = 0;              // wolves brought in from the edge in the window
    float wolves_near_home = -1.0f;    // share of wolves with a den within 30 units (-1 none has one)
    // v23 Stage 2: the learning mind.
    float mean_intent = 0.0f;          // mean size of the slow intent units (0..1)
    float replays_per_day = 0.0f;      // moments replayed per creature per day of life
    float curiosity = 0.0f;            // mean curiosity reward per half second, x1000
};

struct BrainSnapshot {
    uint64_t id = 0;
    int hidden = 0;
    int links = 0;
    std::array<float, kInputs> inputs{};
    std::array<float, kMaxHidden> hidden_act{};
    std::array<float, kOutputs> act{};
    std::array<float, kMaxHidden> memory_s{};  // each hidden neuron's time constant (v16)
    float fov = 0.0f;
    float value = 0.0f;   // learned value of the current state
    float delta = 0.0f;   // last surprise (TD error)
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
    float winter_ramp() const;    // 0.35 .. 1: how hard winters bite yet (a new world's first three years are milder)
    float chill() const;          // 0 .. 1: winter cold now, after winter_ramp
    float smoulder_rate() const;  // how fast burning wood is used up: 0.4 in the cold .. 1 in summer heat
    float warmth() const;
    int year() const;
    // This year's event: 0 none, 1 drought, 2 hard winter.
    int year_event() const { return year_event_; }
    // Food grown per second right now, after curriculum, season and event.
    float food_rate() const;
    // 0 at the start of a new world, 1 once the curriculum is over.
    float curriculum() const;
    // 0 when features arrived in this world (or it began), 1 once they have
    // faded in fully.
    float feature_fade() const;
    // 0 midnight .. 1 midday.
    float light() const;
    // Evolvable sight cone (v16): daylight sight range for these genes (a
    // wider cone sees a little less far), and the eyes' upkeep in energy/s.
    float sight_range(const Genome& g) const;
    // How loud a call (loudness above 0.5, pitch 0 deep .. 1 shrill) is
    // heard at offset d from the caller in open air: fades linearly to 0 at
    // the pitch's range (v17). If dist is given, it receives |d|.
    float heard_loudness(float loud, float pitch, Vec2 d, float* dist = nullptr) const {
        const float range = cfg_.call_range(pitch), d2 = d.len2();
        if (loud <= 0.0f || d2 >= range * range) return 0.0f;
        const float r = std::sqrt(d2);
        if (dist) *dist = r;
        return loud * (1.0f - r / range);
    }
    // The one hearing rule creatures, wolves and the stats share (v18): the
    // open-air loudness from a caller at `from` to a listener at `to`, times
    // what gets through the obstacles on the line between them (see Config
    // "Sound through obstacles"). The two ids (creatures, 0 for none) are
    // left out of the bodies in the way. dist receives the distance.
    float heard_loudness_at(float loud, float pitch, Vec2 from, Vec2 to, uint64_t caller_id, uint64_t listener_id,
                            float* dist = nullptr) const;
    // Share of a call's loudness that gets through the obstacles on the line
    // from `from` to `to`: 1 in the open, toward 0 behind stone walls.
    float sound_transmission(Vec2 from, Vec2 to, float pitch, uint64_t skip_a = 0, uint64_t skip_b = 0) const;
    float vision_upkeep(const Genome& g) const;
    // Outside temperature here and now, -1 freezing .. +1 hot.
    float ambient_temp(Vec2 at) const;
    // Shelter at a spot: the share of the wind blocked upwind by objects,
    // trees and higher ground, and how closely things surround it (other
    // creatures are left out: huddling is counted separately).
    // windbreak: wind blocked, 0..1. enclosure: how closely surrounded, 0..1,
    // rising smoothly from the first closed side (v19). shade: sun kept off,
    // 0..1 (v19).
    struct ShelterHere { float windbreak = 0.0f, enclosure = 0.0f, shade = 0.0f, rain_cover = 0.0f; };
    ShelterHere shelter_at(Vec2 p) const;
    // Open-ground temperature with the blocked wind chill given back and the
    // enclosure's trapped warmth added.
    float felt_temp(Vec2 p, const ShelterHere& s) const;
    bool in_water(Vec2 p) const;
    // Ground height 0 (lowest) .. 1 (highest), and its gradient per world unit.
    float altitude(Vec2 p) const;
    Vec2 altitude_gradient(Vec2 p) const;
    // Speed multiplier for moving along dir (unit) at p.
    float slope_factor(Vec2 p, Vec2 dir) const;
    // The height grid the viewer draws: n x n samples across the map.
    std::vector<float> altitude_grid(int n) const;
    const std::vector<Pond>& ponds() const { return ponds_; }
    const std::vector<Boulder>& boulders() const { return boulders_; }
    const std::vector<Object>& objects() const { return objects_; }
    const std::vector<Tree>& trees() const { return trees_; }
    // Soil: 0..1, bilinear between grid points. Without soil both are 0.5.
    float moisture(Vec2 p) const;
    float fertility(Vec2 p) const;
    int soil_cells() const { return soil_n_; }
    const std::vector<float>& moisture_grid() const { return moisture_; }
    const std::vector<float>& fertility_grid() const { return fertility_; }
    Vec2 wind() const;  // direction the wind blows toward, length 0..1
    // Weather & trails (v22).
    float rain() const { return rain_; }
    void set_rain(bool on) { cfg_.rain = on; if (!on) { rain_ = 0.0f; rain_timer_ = 0.0f; } }
    void set_rain_now(float intensity, float duration_s = 30.0f) {
        rain_ = std::clamp(intensity, 0.0f, 1.0f);
        rain_timer_ = std::max(0.0f, duration_s);
    }
    int trail_cells() const { return trail_n_; }
    const std::vector<float>& trampling_grid() const { return trampling_; }
    float trampling_at(Vec2 p) const;
    // Fire: fuel and flames on an n x n grid (0..1 each), and the radiant heat
    // of all fire at a spot (0..1).
    int fire_cells() const { return fire_n_; }
    const std::vector<float>& fuel_grid() const { return fuel_; }
    const std::vector<float>& flame_grid() const { return flame_; }
    float fire_heat_at(Vec2 p) const;
    // Lights the ground (and anything burnable) at p, as lightning would.
    // Returns false if nothing there could burn.
    bool ignite(Vec2 p);
    // Switch fire on or off for this world (off puts out every flame).
    void set_fire(bool on);
    // For tests and tools: give a creature a memory of a place (v21).
    void remember_place(uint64_t id, int slot, Vec2 spot, float salience);
    // Test/god helper (v23): a wolf eats `energy` where it stands (fills its
    // belly and pulls its den here), as after a kill.
    void feed_wolf(uint64_t id, float energy);
    uint32_t next_node_id() const { return next_node_id_; }
    // For tests and tools: plant a tree (it starts full of fruit or nuts).
    void add_tree(Vec2 pos, uint8_t kind);
    const std::vector<Species>& species() const { return species_; }
    // 0 for a newborn .. 1 once grown (creatures without parents are born grown).
    float growth_of(const Creature& c) const { return growth(c); }
    // How much of the old coat warmth the coat gene gives now (1 = all, v20).
    float coat_band_now() const;
    // Insulation of what a creature wears, 0..1 (0 if nothing; v20).
    float worn_insulation(const Creature& c) const;
    // Metabolism discount a creature of this species gets now (young species).
    float species_margin_of(uint32_t species) const { return species_margin(species); }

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

    // Read-only snapshot of a creature's current senses, hidden activations and
    // actuator outputs, for the live inspector. Never mutates world state.
    std::optional<BrainSnapshot> inspect_brain(uint64_t id) const;

    // FNV-1a hash of the full dynamic state. Equal hashes on two runs mean
    // the runs are (with overwhelming likelihood) identical.
    uint64_t hash() const;

    // Snapshot of the complete state. Loading a snapshot and stepping on gives
    // exactly the same world as never having stopped. The format is a raw
    // binary dump for this build and machine, not a portable file format.
    bool save(const std::string& path, std::string* error = nullptr) const;
    static std::optional<World> load(const std::string& path, std::string* error = nullptr);

    // A new world whose first creatures are copies of saved genomes: each
    // group is one founding family (up to 4), settled in its own part of the
    // map. Config::initial_creatures is shared out between the groups.
    static World founded(Config cfg, const std::vector<std::vector<Genome>>& families,
                         const std::vector<std::string>& names);
    // The genomes of a creature's close family (family scent within about
    // ten generations), or of its whole species.
    std::vector<Genome> relatives_of(uint64_t id, bool whole_species) const;
    // Switch refilling on or off for this world (the "allow extinction" switch).
    void set_reseed(bool on) { cfg_.reseed = on; }
    // Switch lifetime learning on or off for this world.
    void set_learning(bool on) { cfg_.learning = on; }
    // Switch wearing (the body slot) on or off; off lets everything worn fall (v20).
    void set_wearing(bool on) { cfg_.wearing = on; }
    void set_place_memory(bool on) { cfg_.place_memory = on; }   // v21
    // v23 Stage 2 mind switches by name (normalized_td, nonlinear_critic,
    // slow_intent, rest_replay, curiosity). Returns false for an unknown name.
    bool set_mind_switch(std::string_view name, bool on);
    void set_social_learning(bool on) { cfg_.social_learning = on; }  // v21
    void set_creature_combat(bool on) { cfg_.creature_combat = on; }  // v22
    void set_torpor(bool on) { cfg_.torpor = on; if (!on) for (auto& c : creatures_) c.torpor = 0.0f; }
    // Threads for the think phase (runtime only, not saved in Config). With
    // n > 1 and at least 16 creatures, sensing and deciding run on a small
    // persistent thread pool; the result is bit-for-bit the same world as
    // with 1 thread (same RNG stream, same order of effects).
    void set_threads(int n) { threads_ = n < 1 ? 1 : (n > 64 ? 64 : n); }
    int threads() const { return threads_; }
    // Object spatial index (runtime only, default on). Off runs the plain
    // scans over every object; the world is the same bit for bit either way
    // (tests/test_object_index.cpp).
    void set_object_index(bool on) { objg_use_ = on; objg_ok_ = false; }
    bool object_index() const { return objg_use_; }

    // Setup helpers for tests and, later, god tools.
    uint64_t add_creature(const Genome& g, Vec2 pos, float heading, float energy_fraction,
                          uint32_t generation = 0, uint64_t parent_id = 0);
    void add_food(Vec2 pos, uint8_t kind = 0);
    uint64_t add_object(uint8_t kind, Vec2 pos);
    // Set a branch alight, as a spark would (false if it cannot burn).
    bool light_object(uint64_t id);
    void add_pond(Vec2 center, float radius) { ponds_.push_back({center, radius, radius}); }
    void clear_ponds() { ponds_.clear(); }
    void add_boulder(Vec2 pos, float radius = 1.0f, bool overhang = true) {
        boulders_.push_back({clamp_to_world(pos, radius, nullptr), radius, overhang});
        occl_built_for_ = ~0ull;
    }
    void clear_boulders() { boulders_.clear(); occl_built_for_ = ~0ull; }
    uint64_t add_wolf(const WolfGenome& g, Vec2 pos, float heading, uint32_t generation = 0, uint64_t parent_id = 0);
    uint64_t add_grazer(const WolfGenome& g, Vec2 pos, float heading, uint32_t generation = 0, uint64_t parent_id = 0);

private:
    struct NoInit {};
    World(const Config& cfg, NoInit);

    void update_patches(float dt);
    void spawn_food(float dt);
    Vec2 random_food_position();
    void think(Creature& c);
    // Every creature thinks; on the thread pool when threads_ > 1 (see set_threads).
    void think_creatures();
    // The rest of think() after sensing: brain step, learning, outputs.
    // normals are the exploration draws (used only when learns).
    // seen is the index of the nearest creature in sight (-1 if none), for social learning.
    // Exploration draws: one per action, then one per slow intent unit.
    using Draws = std::array<float, kOutputs + kIntents>;
    void decide(Creature& c, const std::array<float, kInputs>& x, const Draws& normals, bool learns, int seen);
    void draw_exploration(bool learn, Draws& d);
    // Social learning (v21/v22): watching the nearest creature in sight. Reads
    // only state that is not written while creatures decide.
    void imitate(Creature& c, const Creature& o, size_t o_idx);
    // Place memory (v21): fade, drift and refresh the three remembered spots.
    void update_place(Creature& c, float dt);
    void imprint(Creature& c, int slot, float strength);
    bool learns(const Creature& c) const { return cfg_.learning && cfg_.heredity && c.genome.plasticity > 0.0f; }
    // seen_idx, if given, receives the index of the nearest creature in
    // sight (whose resting flag fills in::kNeighborResting), or -1.
    std::array<float, kInputs> sense(const Creature& c, float noise, bool use_hashes = true, int* seen_idx = nullptr) const;
    void act(Creature& c, float dt);
    void try_reproduce(Creature& c);
    bool ready_to_breed(const Creature& c) const;
    bool can_mate(const Creature& c) const;
    Creature* find_mate(const Creature& c);
    void drop_carcass(Vec2 at);
    void spawn_carcass_obj(Vec2 at, float servings);
    void resolve_collisions();
    void metabolize(Creature& c, float dt);
    void consider_hall_of_fame(const Creature& c);
    void think_wolf(Wolf& w);
    void act_wolf(Wolf& w, float dt);
    void metabolize_wolf(Wolf& w, float dt);
    void consider_wolf_hall_of_fame(const Wolf& w);
    void reseed_wolves(float dt);
    void wolf_ate(Wolf& w, float energy);
    bool wolves_active() const;
    bool grazers_active() const;
    void think_grazer(Grazer& g);
    void act_grazer(Grazer& g, float dt);
    void metabolize_grazer(Grazer& g, float dt);
    void consider_grazer_hall_of_fame(const Grazer& g);
    void reseed_grazers(float dt);
    void drop_meat(Vec2 at, int pellets);
    void reseed_if_needed();
    void place_ponds();
    void place_alcoves();
    void build_terrain();
    void scatter_objects();
    void place_trees();
    void init_soil();
    void update_soil(float dt);
    void init_trampling();
    void trample(Vec2 p, float dist);
    void update_weather(float dt);
    void enrich(Vec2 p, float amount);  // adds fertility to the cell at p
    float lushness(Vec2 p) const;       // how well a plant grows here, 0..1
    // Fire (fire.cpp).
    void init_fire();
    void update_fire(float dt);
    void rebuild_fire_sources();
    int fire_cell_of(Vec2 p) const;
    float dryness(Vec2 p) const;        // 0 too wet to burn .. 1 tinder-dry
    bool spark(Vec2 p);                 // a spark at p: may light tinder or a branch
    float flames_at(Vec2 p, float r) const;  // flame a body of radius r at p is touching, 0..1
    std::vector<float> stone_cover() const;  // per fire cell, 0..1 of its grass smothered by stones
    float hearth_open(Vec2 p) const;         // share of directions from p not walled off by stones
    Tree seedling(Vec2 at, uint8_t kind, const std::array<float, 4>& seed);  // a young tree from a seed, genes slightly changed
    void sprout_gut_seed(Creature& c);
    void fire_senses(const Creature& c, std::array<float, kInputs>& x) const;
    float exposure(Vec2 p) const;       // how windy it is here, 0..1
    void update_trees(float dt);
    // A stone that cracks a nut: the kernel falls out as food.
    void smash_nut(Object& nut);
    void update_objects(float dt);
    void act_hands(Creature& c, const Vec2& fwd);
    // Wearing (v20): the body slot, after the hands.
    void act_body(Creature& c, const Vec2& fwd);
    // A hide from a kill (v20).
    void drop_pelt(Vec2 at);
    // Pelts cure in use and rot or wear out; fibre crumbles (v20).
    void age_soft_object(Object& o, float dt);
    // Lets go of an object from whoever holds or wears it.
    void release_object(Object& o);
    void body_upkeep(Creature& c, float dt);
    // Childhood (v15): 0 at birth .. 1 grown; creatures without parents are born grown.
    float growth(const Creature& c) const;
    void grow(Creature& c);
    float body_size(const Creature& c) const;  // the size gene, scaled down while growing              // sets radius, capacity and max health for the age
    void nurse(Creature& c, const Vec2& fwd, float dt);
    float species_margin(uint32_t species) const;  // young-species metabolism discount, 0..margin
    void census();
    float food_energy_for(const Creature& c, uint8_t food_kind) const;
    Object* find_object(uint64_t id);
    const Object* find_object(uint64_t id) const;
    // Object spatial index (object_index.cpp). A grid of loose-object
    // indices kept exact while objects move: every write to an object's
    // position calls objg_moved(i), appends call objg_added(), and removals
    // drop the grid (rebuilt on the next query). objects_near() calls
    // fn(i) for every object index i whose position lies within the square
    // of half-width r around p (callers still check exact distances), in
    // increasing index order when sorted is true (so effects that depend on
    // order match a plain loop over objects_). Rebuilding is lazy and not
    // thread safe: objg_ensure() runs before the parallel think.
    void objg_ensure() const;
    void objg_moved(size_t i) const;
    void objg_added() const;
    template <class Fn> void objects_near(Vec2 p, float r, bool sorted, Fn&& fn) const;
    Creature* find_creature(uint64_t id);
    void separate_objects();
    // An unheld stone or branch touching two others, or a tree trunk:
    // wedged into a pile, and much harder to shove (it can still be picked up).
    bool wedged(const Object& o) const;
    float shove_mass(const Object& o) const;  // its mass, or far more when wedged
    // Bodies against trunks and loose objects (after they push each other).
    void bodies_meet_solids();
    void stagger_tree_ages(bool random);  // spread tree ages over 0..60% of the lifespan
    // Arrives in an old world: ponds, objects, fresh body state.
    void add_new_features();
    void record_stats();
    Vec2 clamp_to_world(Vec2 p, float r, bool* hit) const;

    Config cfg_;
    Rng rng_;
    uint64_t tick_ = 0;
    uint64_t next_id_ = 1;
    uint32_t next_node_id_ = kHiddenId0;  // next hidden-neuron id (v23), handed out in creature order

    std::vector<Creature> creatures_;
    std::vector<Creature> births_;  // appended after the act phase
    std::vector<float> call_loud_;   // loudness of each creature's call at the start of the tick (derived, not saved)
    std::vector<float> call_pitch_;  // and its pitch (v17)
    std::vector<float> call_tone_;   // and its tone (v18)
    std::vector<uint32_t> callers_;  // indices of the creatures calling at the start of the tick (v18)
    // Sound obstacles (v18), derived from where things are; rebuilt lazily
    // whenever the tick has moved on since the last build (never saved).
    struct Occluder { Vec2 pos; float r = 0.0f, damp = 0.0f; uint64_t creature = 0; };
    mutable std::vector<Occluder> occl_;
    mutable std::vector<uint32_t> occl_cell_start_, occl_items_, occl_cursor_;
    mutable uint64_t occl_built_for_ = ~0ull;
    mutable uint64_t occl_gen_ = 0;  // unique id of the current build (each thread keeps its own visit stamps)
    mutable int occl_dim_ = 0;
    void build_occluders() const;
    // Wedged flags (World::wedged) for every object, derived once with a
    // sweep along x instead of a scan per object. Trusted only inside a
    // window where nothing moves (the metabolism pass, stats); outside one,
    // wedged_at() asks World::wedged directly. Never saved.
    mutable std::vector<uint8_t> wedged_;
    mutable std::vector<uint32_t> wedged_order_;
    mutable size_t wedged_objects_ = 0, wedged_trees_ = 0;
    mutable bool wedged_ok_ = false;
    bool wedged_window_ = false;
    void refresh_wedged() const;
    bool wedged_at(size_t i) const;
    // Object spatial index (runtime only, never saved; see objects_near).
    bool objg_use_ = true;
    mutable bool objg_ok_ = false;
    mutable int objg_dim_ = 0;
    mutable float objg_inv_cell_ = 0.25f;
    mutable std::vector<std::vector<uint32_t>> objg_cells_;
    mutable std::vector<uint32_t> objg_cell_of_;
    int objg_cell(Vec2 p) const;
    // Multi-core think (runtime only).
    int threads_ = 1;
    std::vector<std::array<float, kInputs>> par_x_;
    std::vector<Draws> par_normals_;
    std::vector<float> par_noise_;
    std::vector<int> par_seen_, par_level_;
    std::vector<uint8_t> par_learns_;
    std::vector<uint32_t> par_order_, par_level_start_, par_cursor_;
    std::vector<uint8_t> willing_;   // ready and wanting to breed at the start of the tick (derived, not saved)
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
    int win_wolf_reseeds_ = 0;

    SpatialHash food_hash_;
    SpatialHash creature_hash_;
    SpatialHash grazer_hash_;
    float food_accumulator_ = 0.0f;
    int year_event_ = 0;
    int year_event_for_ = -1;  // the year year_event_ was rolled for

    std::vector<Pond> ponds_;
    std::vector<Boulder> boulders_;
    std::vector<float> height_;  // derived from the seed, not saved
    int height_n_ = 0;
    std::vector<Object> objects_;
    std::vector<Tree> trees_;
    std::vector<float> moisture_, fertility_;
    int soil_n_ = 0;
    float soil_timer_ = 0.0f;
    float wind_angle_ = 0.0f, wind_strength_ = 0.3f;
    std::vector<float> trampling_;
    int trail_n_ = 0;
    float rain_ = 0.0f;
    float rain_timer_ = 0.0f;
    int win_sprouted_ = 0;
    int win_trees_died_ = 0;
    int win_drops_ = 0;
    int win_cold_deaths_ = 0;
    // Childhood (v15).
    int win_juvenile_deaths_ = 0;
    int win_pelts_dropped_ = 0;  // v20
    double win_death_age_s_ = 0.0;  // v21: summed age of the window's dead
    float win_nursed_ = 0.0f;
    // Fire (v14). fire_src_ is derived: every flame and hot thing, rebuilt
    // at each fire update and on load.
    struct FireSource { Vec2 pos; float heat; };
    std::vector<float> fuel_, flame_;
    std::vector<FireSource> fire_src_, smoke_src_;
    std::vector<float> heat_;  // radiant heat at cell centres (derived)
    int fire_n_ = 0;
    float fire_timer_ = 0.0f;
    int win_cells_ignited_ = 0, win_lightning_fires_ = 0, win_spark_fires_ = 0, win_sparks_ = 0;
    int win_burn_deaths_ = 0, win_cooked_eaten_ = 0, win_seeds_carried_ = 0, win_nuts_roasted_ = 0;
    std::vector<Species> species_;
    uint32_t next_species_ = 1;
    float features_from_day_ = 0.0f;
    float fruit_accumulator_ = 0.0f;
    int win_thirst_deaths_ = 0, win_throws_ = 0, win_stone_hits_ = 0, win_meat_eaten_ = 0;
    int win_nuts_cracked_ = 0, win_nuts_smashed_ = 0, win_fruit_knocked_ = 0;
    int win_knaps_ = 0, win_butchered_ = 0, win_tubers_dug_ = 0;
    int win_creature_fights_ = 0, win_creature_kills_ = 0;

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
