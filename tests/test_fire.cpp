// Fire (save format v14), lasting exploration, and seeds carried in the gut.

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <filesystem>

#include "test.hpp"
#include "veldt/world.hpp"

using namespace veldt;

namespace {

// An empty arena where the ground is dry enough to burn everywhere: no
// soil grid means moisture 0.5 everywhere, so the "too wet" line is raised
// above it. No seasons, so no damp winter and no lightning.
Config fire_arena() {
    Config cfg;
    cfg.initial_creatures = 0;
    cfg.initial_food = 0;
    cfg.min_creatures = 0;
    cfg.food_rate_start = cfg.food_rate_end = 0.0f;
    cfg.wolves_enabled = false;
    cfg.grazers_enabled = false;
    cfg.seasons = false;
    cfg.day_night = false;
    cfg.pond_count = 0;
    cfg.stone_count = cfg.branch_count = 0;
    cfg.curriculum_days = 0.0f;
    cfg.feature_fade_days = 0.0f;
    cfg.terrain = false;
    cfg.learning = false;
    cfg.fruit_trees = cfg.nut_trees = 0;
    cfg.fruit_drop_rate = 0.0f;
    cfg.nut_drop_rate = 0.0f;
    cfg.soil = false;
    cfg.wind = false;
    cfg.fire_dry_moisture = 0.9f;  // moisture 0.5 counts as bone dry
    cfg.lightning_rate = 0.0f;
    return cfg;
}

Genome doing(float thrust, bool bite, bool grab) {
    Genome g;
    g.hidden = 1;
    for (int o = 0; o < kOutputs; ++o) g.b_out[o] = -10.0f;
    g.b_out[out::kThrust] = std::atanh(std::clamp(thrust, -0.29f, 0.999f));
    g.b_out[out::kTurn] = 0.0f;
    g.b_out[out::kBite] = bite ? 10.0f : -10.0f;
    g.b_out[out::kGrab] = grab ? 10.0f : -10.0f;
    return g;
}

const Creature* by_id(const World& w, uint64_t id) {
    for (const auto& c : w.creatures())
        if (c.id == id) return &c;
    return nullptr;
}

int burning(const World& w) {
    int n = 0;
    for (float f : w.flame_grid()) n += f > 0.0f;
    return n;
}

float mean_fuel(const World& w) {
    double s = 0.0;
    for (float f : w.fuel_grid()) s += f;
    return static_cast<float>(s / static_cast<double>(w.fuel_grid().size()));
}

}  // namespace

TEST(fire_spreads_over_dry_ground_eats_fuel_and_dies_out) {
    World w(fire_arena());
    CHECK(w.fire_cells() > 0);
    const float fuel0 = mean_fuel(w);
    CHECK(w.ignite({80, 80}));
    w.run_ticks(30 * 20);
    CHECK(burning(w) > 5);
    // Left alone, it burns through its fuel and goes out.
    w.run_ticks(30 * 400);
    CHECK(burning(w) == 0);
    CHECK(mean_fuel(w) < fuel0 - 0.05f);
}

TEST(wet_ground_does_not_burn) {
    Config cfg = fire_arena();
    cfg.fire_dry_moisture = 0.4f;  // moisture 0.5 is too wet
    World w(cfg);
    w.ignite({80, 80});
    w.run_ticks(30 * 30);
    CHECK(burning(w) == 0);
}

TEST(flames_burn_but_nearby_warmth_does_not) {
    World w(fire_arena());
    const uint64_t in = w.add_creature(doing(0, false, false), {80, 80}, 0.0f, 0.8f);
    const uint64_t near = w.add_creature(doing(0, false, false), {80, 85}, 0.0f, 0.8f);
    const uint64_t far = w.add_creature(doing(0, false, false), {20, 20}, 0.0f, 0.8f);
    w.ignite({80, 80});
    w.run_ticks(15);
    const Creature* a = by_id(w, in);
    CHECK(a && a->in_fire && a->health < a->max_health);
    const Creature* b = by_id(w, near);
    CHECK(b && b->fire_heat > 0.0f && b->fire_heat < 1.0f);
    const Creature* c = by_id(w, far);
    CHECK(c && c->fire_heat == 0.0f && c->health == c->max_health);
    CHECK(b && c && b->felt_temp > c->felt_temp);
}

TEST(cooked_food_gives_more_energy) {
    Config cfg = fire_arena();
    cfg.fire = false;
    World w(cfg);
    const uint64_t raw = w.add_creature(doing(0, true, false), {40, 80}, 0.0f, 0.3f);
    const uint64_t cooked = w.add_creature(doing(0, true, false), {120, 80}, 0.0f, 0.3f);
    const float mouth = 0.8f + 0.3f;
    w.add_food({40 + mouth, 80}, food::kMeat);
    w.add_food({120 + mouth, 80}, food::kMeat | food::kCooked);
    const float e_raw = by_id(w, raw)->energy, e_cooked = by_id(w, cooked)->energy;
    w.step();
    CHECK(by_id(w, raw)->ate && by_id(w, cooked)->ate);
    CHECK(by_id(w, cooked)->energy - e_cooked > 1.4f * (by_id(w, raw)->energy - e_raw));
}

TEST(meat_lying_in_fire_gets_cooked) {
    World w(fire_arena());
    for (int k = 0; k < 10; ++k) w.add_food({80.0f + 0.2f * static_cast<float>(k), 80}, food::kMeat);
    w.ignite({80, 80});
    w.run_ticks(30 * 5);
    int cooked = 0;
    for (const auto& f : w.food()) cooked += (f.kind & food::kCooked) != 0;
    CHECK(cooked > 0);
}

TEST(branches_burn_away_and_stones_stay_hot) {
    World w(fire_arena());
    const uint64_t branch = w.add_object(obj::kBranch, {80, 80});
    w.add_object(obj::kStone, {81, 80});
    w.ignite({80, 80});
    w.run_ticks(30 * 30);
    bool branch_burning = false;
    float stone_heat = 0.0f;
    for (const auto& o : w.objects()) {
        if (o.id == branch) branch_burning = o.heat >= 0.6f && o.fuel_s < w.config().branch_burn_s;
        if (o.kind == obj::kStone) stone_heat = o.heat;
    }
    CHECK(branch_burning);
    CHECK(stone_heat > 0.3f);
    // Long after, the branch is ash; the stone is still a little warm.
    w.run_ticks(30 * 200);
    bool branch_left = false;
    for (const auto& o : w.objects()) {
        branch_left |= o.id == branch;
        if (o.kind == obj::kStone) stone_heat = o.heat;
    }
    CHECK(!branch_left);
    CHECK(stone_heat > 0.05f);
}

TEST(a_fire_roasts_a_nut_open) {
    World w(fire_arena());
    w.add_object(obj::kNut, {80, 80});
    w.ignite({80, 80});
    w.run_ticks(30 * 10);
    int nuts = 0, cooked = 0;
    for (const auto& o : w.objects()) nuts += o.kind == obj::kNut;
    for (const auto& f : w.food()) cooked += (f.kind & food::kCooked) != 0;
    CHECK(nuts == 0);
    CHECK(cooked > 0);
}

TEST(striking_stone_on_stone_throws_sparks_that_light_dry_grass) {
    Config cfg = fire_arena();
    cfg.stats_interval_ticks = 30;
    cfg.strike_spark_chance = 0.5f;
    cfg.spark_ignite = 1.0f;
    World w(cfg);
    // Holding a stone, biting at another stone on the ground in front.
    const uint64_t id = w.add_creature(doing(0, true, true), {80, 80}, 0.0f, 0.9f);
    w.add_object(obj::kStone, {80 + 0.8f + 0.35f, 80});  // picked up into the mouth
    w.step();
    CHECK(by_id(w, id)->held != 0);
    w.add_object(obj::kStone, {80 + 0.8f + 0.9f, 80});   // the one to strike on
    w.run_ticks(60);
    int sparks = 0, lit = 0;
    for (const auto& s : w.stats()) { sparks += s.sparks; lit += s.spark_fires; }
    CHECK(sparks > 0);
    CHECK(lit > 0);
}

TEST(turning_fire_off_puts_everything_out) {
    World w(fire_arena());
    w.ignite({80, 80});
    w.run_ticks(30 * 10);
    CHECK(burning(w) > 0);
    w.set_fire(false);
    CHECK(w.fire_cells() == 0);
    w.run_ticks(30 * 10);
    CHECK(w.fire_cells() == 0 && w.fire_heat_at({80, 80}) == 0.0f);
}

TEST(a_world_on_fire_resumes_exactly) {
    Config cfg = fire_arena();
    cfg.initial_creatures = 20;
    cfg.stone_count = 20;
    cfg.branch_count = 20;
    cfg.wind = true;
    World a(cfg);
    a.ignite({80, 80});
    a.ignite({40, 120});
    World b = a;
    a.run_ticks(30 * 20);
    b.run_ticks(30 * 7 + 3);
    const std::string path = (std::filesystem::temp_directory_path() / "veldt_fire_mid.veldt").string();
    CHECK(b.save(path));
    auto c = World::load(path);
    CHECK(c.has_value());
    if (c) {
        c->run_ticks(30 * 13 - 3);
        CHECK(c->hash() == a.hash());
    }
    std::remove(path.c_str());
}

TEST(lasting_exploration_drifts_smoothly) {
    Config cfg = fire_arena();
    cfg.learning = true;
    cfg.learn_explore_tau = 1.0f;
    World w(cfg);
    const uint64_t id = w.add_creature(doing(0, false, false), {80, 80}, 0.0f, 0.9f);
    // Consecutive values of the variation are strongly correlated, and over
    // many seconds it wanders on both sides of zero.
    double same = 0.0, total = 0.0;
    float prev = 0.0f, lo = 0.0f, hi = 0.0f;
    for (int t = 0; t < 30 * 60; ++t) {
        w.step();
        const float e = by_id(w, id)->explore[out::kGrab];
        if (t > 0) { same += prev * e; total += prev * prev; }
        prev = e;
        lo = std::min(lo, e);
        hi = std::max(hi, e);
    }
    CHECK(total > 0.0 && same / total > 0.9);
    CHECK(lo < -0.5f && hi > 0.5f);
}

TEST(a_fruit_seed_passes_the_gut_and_grows_a_tree) {
    Config cfg = fire_arena();
    cfg.fire = false;
    cfg.seed_gut_chance = 1.0f;
    cfg.seed_sprout_chance = 1.0f;
    cfg.gut_min_s = cfg.gut_max_s = 5.0f;
    World w(cfg);
    const uint64_t id = w.add_creature(doing(0.6f, true, false), {40, 80}, 0.0f, 0.5f);
    w.add_object(obj::kFruit, {40 + 1.1f, 80});
    w.step();
    const Creature* c = by_id(w, id);
    CHECK(c && c->ate && c->gut_s > 0.0f);
    CHECK(w.trees().empty());
    w.run_ticks(30 * 6);
    CHECK(w.trees().size() == 1);
    if (!w.trees().empty()) {
        const Tree& t = w.trees()[0];
        CHECK(t.kind == tree::kFruitTree && t.pos.x > 50.0f);  // grew where the creature had wandered to
        CHECK(t.plant[plant::kCalories] > 20.0f && t.plant[plant::kCalories] < 40.0f);
    }
    c = by_id(w, id);
    CHECK(c && c->gut_s == 0.0f);
}

TEST(wood_smoulders_longer_in_the_cold) {
    // A short year (8 minutes) so summer and winter come quickly.
    Config cfg = fire_arena();
    cfg.seasons = true;
    cfg.year_days = 4.0f;
    cfg.branch_burn_s = 20.0f;
    auto burns_for = [&](float start_s) {
        World w(cfg);
        w.run_ticks(static_cast<int>(start_s * 30.0f));
        const uint64_t id = w.add_object(obj::kBranch, {80, 80});
        w.ignite({80, 80});
        for (int t = 1; t < 30 * 200; ++t) {
            w.step();
            bool left = false;
            for (const auto& o : w.objects()) left |= o.id == id;
            if (!left) return static_cast<float>(t) / 30.0f;
        }
        return 200.0f;
    };
    const float summer = burns_for(120.0f);  // midsummer
    const float winter = burns_for(360.0f);  // midwinter
    CHECK(summer < 30.0f);
    CHECK(winter > 1.8f * summer);
}

TEST(a_burnt_out_tree_drops_burning_limbs) {
    World w(fire_arena());
    w.add_tree({80, 80}, tree::kNutTree);
    CHECK(w.objects().empty());
    w.ignite({80, 80});
    CHECK(w.trees().front().burning_s > 0.0f);
    w.run_ticks(static_cast<int>(30.0f * (w.config().tree_burn_s / w.smoulder_rate() + 3.0f)));
    int limbs = 0;
    for (const auto& o : w.objects()) limbs += o.kind == obj::kBranch && o.heat >= 0.6f && o.fuel_s > 0.0f;
    CHECK(limbs >= 1);
}

TEST(lightning_strikes_in_autumn_and_cold_spells_too) {
    // Count strikes that light dry grass over each quarter of many years.
    Config cfg = fire_arena();
    cfg.seasons = true;
    cfg.year_days = 1.0f;
    cfg.seconds_per_day = 40.0f;
    cfg.lightning_rate = 0.5f;
    cfg.hard_year_chance = 0.0f;
    cfg.stats_interval_ticks = 30;
    cfg.fire_spread = 0.0f;  // each strike stays one burning cell
    World w(cfg);
    w.run_ticks(30 * 40 * 20);
    double by_quarter[4] = {0, 0, 0, 0};
    for (size_t i = 0; i < w.stats().size(); ++i) {
        const float phase = std::fmod(static_cast<float>(i + 1) / 40.0f, 1.0f);
        by_quarter[std::min(3, static_cast<int>(phase * 4.0f))] += w.stats()[i].lightning_fires;
    }
    // Spring and summer storms most, then autumn; winter has a few.
    CHECK(by_quarter[2] > 0.0);
    CHECK(by_quarter[3] > 0.0);
    CHECK(by_quarter[1] > by_quarter[3]);
}
