// Tests for the v22 Big Overhaul: rock alcoves, bilateral fire glow & firelight,
// hearth embers, wind-direction & held-softness senses, consistent tool/torch
// combat, desire paths, rain & wetness, stone/spear knapping, carcasses &
// smoke-curing, buried tubers, biological play, winter torpor, and toggleable
// non-kin territorial conflict.

#include <cmath>
#include <cstdio>
#include <filesystem>

#include "test.hpp"
#include "veldt/world.hpp"

using namespace veldt;

namespace {

Config quiet_arena() {
    Config cfg;
    cfg.seed = 42;
    cfg.world_size = 160.0f;
    cfg.initial_creatures = 0;
    cfg.initial_food = 0;
    cfg.food_rate_start = 0.0f;
    cfg.food_rate_end = 0.0f;
    cfg.wolves_enabled = false;
    cfg.grazers_enabled = false;
    cfg.reseed = false;
    cfg.learning = false;
    cfg.water = false;
    cfg.terrain = false;
    cfg.rock_alcoves = false;
    cfg.trees = false;
    cfg.stone_count = 0;
    cfg.branch_count = 0;
    cfg.fire = false;
    cfg.rain = false;
    cfg.seasons = false;
    cfg.day_night = false;
    cfg.wind = false;
    cfg.soil = false;
    cfg.trampling = false;
    cfg.tubers = false;
    cfg.feature_fade_days = 0.0f;
    cfg.curriculum_days = 0.0f;
    return cfg;
}

Genome acting(float thrust, bool bite, bool grab, bool rest = false, bool wear = false) {
    Genome g;
    g.hidden = 1;
    for (int o = 0; o < kOutputs; ++o) g.b_out[static_cast<size_t>(o)] = -10.0f;
    g.b_out[out::kThrust] = thrust;
    g.b_out[out::kTurn] = 0.0f;
    g.b_out[out::kBite] = bite ? 10.0f : -10.0f;
    g.b_out[out::kGrab] = grab ? 10.0f : -10.0f;
    g.b_out[out::kRest] = rest ? 10.0f : -10.0f;
    g.b_out[out::kWear] = wear ? 10.0f : -10.0f;
    return g;
}

const Creature* by_id(const World& w, uint64_t id) {
    for (const auto& c : w.creatures()) if (c.id == id) return &c;
    return nullptr;
}

const Object* obj_by_id(const World& w, uint64_t id) {
    for (const auto& o : w.objects()) if (o.id == id) return &o;
    return nullptr;
}

}  // namespace

TEST(rock_alcoves_provide_shelter_rain_cover_and_block_wolves) {
    Config cfg = quiet_arena();
    cfg.shelter = true;
    cfg.wind = true;
    World w(cfg);
    // Open ground has zero shelter.
    const auto open = w.shelter_at({80, 80});
    CHECK(open.enclosure == 0.0f && open.rain_cover == 0.0f);
    // Build a U-shaped boulder alcove around (80, 80).
    constexpr float kAngles[5] = {-1.55f, -0.78f, 0.0f, 0.78f, 1.55f};
    for (int b = 0; b < 5; ++b) {
        w.add_boulder(Vec2{80, 80} + Vec2::from_angle(kAngles[b]) * 2.2f, 0.95f, b >= 1 && b <= 3);
    }
    const auto inside = w.shelter_at({80, 80});
    CHECK(inside.enclosure > 0.55f);
    CHECK(inside.rain_cover > 0.85f);
    CHECK(inside.shade > 0.7f);
    // Boulders are visible to creatures as hard rocks.
    const uint64_t viewer = w.add_creature(acting(0.0f, false, false), {76, 80}, 0.0f, 1.0f);
    const auto vsnap = w.inspect_brain(viewer);
    CHECK(vsnap.has_value() && (vsnap->inputs[in::kHardLeft] + vsnap->inputs[in::kHardRight]) > 0.3f);
    // A boulder stops a wolf pushing into it.
    WolfGenome wg;
    wg.b_out[wout::kThrust] = 10.0f;
    wg.b_out[wout::kTurn] = 0.0f;
    w.add_wolf(wg, {80.0f, 80.0f}, 0.0f);
    w.run_ticks(60);
    CHECK(w.wolves()[0].pos.x < 81.5f);  // stopped by the boulder at (82.2, 80)
}

TEST(bilateral_fire_glow_wind_direction_and_held_softness_senses) {
    Config cfg = quiet_arena();
    cfg.fire = true;
    cfg.wind = true;
    cfg.soil = true;
    cfg.day_night = true;
    World w(cfg);
    // Creature facing east (+x) at (80, 80). Fire ahead-left at (86, 84).
    const uint64_t cid = w.add_creature(acting(0.0f, false, true), {80, 80}, 0.0f, 0.9f);
    const uint64_t br = w.add_object(obj::kBranch, {86, 84});
    CHECK(w.light_object(br));
    // Pelt right at the mouth so it grabs it.
    w.add_object(obj::kPelt, {81.0f, 80.0f});
    w.run_ticks(15);
    const auto snap = w.inspect_brain(cid);
    CHECK(snap.has_value());
    if (!snap) return;
    CHECK(snap->inputs[in::kFireGlowLeft] > snap->inputs[in::kFireGlowRight]);
    CHECK(snap->inputs[in::kFireGlowLeft] > 0.1f);
    CHECK(snap->inputs[in::kHeldInsulation] > 0.7f);
    CHECK(snap->inputs[in::kWindLeft] + snap->inputs[in::kWindRight] > 0.0f);
}

TEST(held_tool_and_torch_combat_work_on_grazers) {
    auto run_hunt = [&](int hold_kind, bool lit, float sharp) {
        Config cfg = quiet_arena();
        cfg.grazers_enabled = true;
        cfg.grazers_from_day = 0.0f;
        cfg.grazer_health = 100.0f;
        cfg.fire = lit;
        World w(cfg);
        const uint64_t cid = w.add_creature(acting(0.0f, true, hold_kind >= 0), {80, 80}, 0.0f, 1.0f);
        if (hold_kind >= 0) {
            const uint64_t oid = w.add_object(static_cast<uint8_t>(hold_kind), {81.0f, 80.0f});
            if (lit) w.light_object(oid);
            (void)sharp;
        }
        w.add_grazer(WolfGenome{}, {81.9f, 80.0f}, 0.0f);
        w.run_ticks(30);
        (void)cid;
        return w.grazers().empty() ? 0.0f : w.grazers()[0].health;
    };
    const float bare_hp = run_hunt(-1, false, 0.0f);
    const float stone_hp = run_hunt(obj::kStone, false, 0.1f);
    const float torch_hp = run_hunt(obj::kBranch, true, 0.0f);
    CHECK(stone_hp < bare_hp - 5.0f);
    CHECK(torch_hp < bare_hp - 5.0f);
}

TEST(desire_paths_boost_speed_and_clear_grass_fuel) {
    Config cfg = quiet_arena();
    cfg.trampling = true;
    cfg.fire = true;
    cfg.soil = true;
    World w(cfg);
    // Run creatures along y = 80 to wear a clear desire path.
    for (int k = 0; k < 10; ++k) w.add_creature(acting(10.0f, false, false), {76.0f + 0.3f * static_cast<float>(k), 80.0f}, 0.0f, 1.0f);
    w.run_ticks(120);
    int peak_i = 0;
    float peak_trample = 0.0f;
    const int n = w.fire_cells();
    for (int i = 0; i < n * n; ++i) {
        if (w.trampling_grid()[static_cast<size_t>(i)] > peak_trample) {
            peak_trample = w.trampling_grid()[static_cast<size_t>(i)];
            peak_i = i;
        }
    }
    CHECK(peak_trample > 0.35f);
    // Worn path cell holds noticeably less grass fuel than untouched ground.
    CHECK(w.fuel_grid()[static_cast<size_t>(peak_i)] < w.fuel_grid()[0] - 0.05f);
}

TEST(rain_wets_exposed_creatures_while_cured_pelt_and_alcove_protect) {
    Config cfg = quiet_arena();
    cfg.rain = true;
    cfg.shelter = true;
    cfg.temperature = true;
    cfg.wearing = true;
    World w(cfg);
    // Creature A: exposed in open rain.
    const uint64_t a = w.add_creature(acting(0.0f, false, false), {40, 80}, 0.0f, 1.0f);
    // Creature B: under a boulder overhang.
    w.add_boulder({80, 78}, 1.0f, true);
    w.add_boulder({80, 82}, 1.0f, true);
    const uint64_t b = w.add_creature(acting(0.0f, false, false), {80, 80}, 0.0f, 1.0f);
    // Creature C: exposed, wearing a pelt.
    const uint64_t c = w.add_creature(acting(0.0f, false, false, false, true), {120, 80}, 0.0f, 1.0f);
    w.add_object(obj::kPelt, {120, 80});
    w.set_rain_now(1.0f, 60.0f);
    w.run_ticks(180);
    CHECK(by_id(w, a)->wetness > 0.45f);
    CHECK(by_id(w, b)->wetness < by_id(w, a)->wetness * 0.35f);
    CHECK(by_id(w, c)->wetness < by_id(w, a)->wetness * 0.7f);
}

TEST(stone_knapping_and_carcass_butchering_and_tubers) {
    Config cfg = quiet_arena();
    cfg.carcasses = true;
    cfg.tubers = true;
    cfg.knapping = true;
    cfg.soil = true;
    cfg.fertility_base = 0.65f;  // rich soil for tuber digging
    cfg.water = true;
    World w(cfg);
    // Knapping: creature holds stone s1 and strikes another stone s2 on the ground.
    const uint64_t k = w.add_creature(acting(0.0f, true, true), {40, 80}, 0.0f, 1.0f);
    const uint64_t s1 = w.add_object(obj::kStone, {41.15f, 80.0f});
    w.add_object(obj::kStone, {41.7f, 80.0f});
    w.run_ticks(300);
    CHECK(obj_by_id(w, s1) && obj_by_id(w, s1)->sharpness > 0.25f);
    (void)k;

    // Carcass butchering: holding a stone at a carcass carves carryable meat chunks.
    const uint64_t b = w.add_creature(acting(0.0f, true, true), {80, 80}, 0.0f, 1.0f);
    w.add_object(obj::kStone, {81.0f, 80.0f});
    w.add_object(obj::kCarcass, {81.4f, 80.0f});
    // Set servings via a killed wolf so spawn_carcass_obj runs end-to-end too.
    w.add_wolf(WolfGenome{}, {115.0f, 80.0f}, 0.0f);
    w.add_creature(acting(0.0f, true, true), {113.5f, 80.0f}, 0.0f, 1.0f);
    w.add_object(obj::kStone, {114.5f, 80.0f});
    w.run_ticks(240);
    int meat_chunks = 0;
    for (const auto& o : w.objects()) meat_chunks += (o.kind == obj::kMeat);
    (void)b;
    CHECK(meat_chunks > 0);

    // Tubers: holding a branch and biting rich, moist ground unearths (and eats) tubers.
    w.add_pond({120, 128}, 6.0f);
    w.run_ticks(30);
    for (int i = 0; i < 4; ++i) {
        const float y = 112.0f + 4.0f * static_cast<float>(i);
        w.add_creature(acting(0.0f, true, true), {120.0f, y}, 0.0f, 1.0f);
        w.add_object(obj::kBranch, {121.15f, y});
    }
    w.run_ticks(900);
    int dug = 0;
    for (const auto& s : w.stats()) dug += s.tubers_dug;
    CHECK(dug > 0);
}

TEST(winter_torpor_saves_energy_and_dulls_wolf_awareness) {
    Config cfg = quiet_arena();
    cfg.torpor = true;
    cfg.shelter = true;
    cfg.torpor_ramp_s = 5.0f;
    World w(cfg);
    // Sheltered resting creature enters torpor and burns less energy than an exposed rester.
    constexpr float kAngles[5] = {-1.55f, -0.78f, 0.0f, 0.78f, 1.55f};
    for (int b = 0; b < 5; ++b) w.add_boulder(Vec2{50, 80} + Vec2::from_angle(kAngles[b]) * 2.1f, 0.95f, true);
    const uint64_t in_alcove = w.add_creature(acting(0.0f, false, false, true), {50, 80}, 0.0f, 0.8f);
    const uint64_t in_open = w.add_creature(acting(0.0f, false, false, true), {120, 80}, 0.0f, 0.8f);
    w.run_ticks(300);  // 10 s
    CHECK(by_id(w, in_alcove)->torpor > 0.7f);
    CHECK(by_id(w, in_open)->torpor < 0.05f);
    CHECK(by_id(w, in_alcove)->energy > by_id(w, in_open)->energy);
    // Torpor dulls wolf awareness behind the creature.
    w.add_wolf(WolfGenome{}, {45, 80}, 0.0f);
    w.add_wolf(WolfGenome{}, {115, 80}, 0.0f);
    const auto sa = w.inspect_brain(in_alcove), so = w.inspect_brain(in_open);
    CHECK(sa.has_value() && so.has_value());
    if (sa && so) {
        const float wa = std::max(sa->inputs[in::kWolfSector0], sa->inputs[in::kWolfSector0 + 4]);
        const float wo = std::max(so->inputs[in::kWolfSector0], so->inputs[in::kWolfSector0 + 4]);
        CHECK(wa < wo * 0.6f);
    }
}

TEST(non_kin_combat_is_off_by_default_and_hurts_rivals_when_enabled) {
    Config cfg = quiet_arena();
    CHECK(!cfg.creature_combat);  // off by default
    Genome a = acting(10.0f, true, false), b = acting(0.0f, false, false);
    a.kin_tag = {0.0f, 0.0f, 0.0f};
    b.kin_tag = {5.0f, 5.0f, 5.0f};  // unrelated
    {
        World w(cfg);
        w.add_creature(a, {80, 80}, 0.0f, 1.0f);
        const uint64_t bid = w.add_creature(b, {81.4f, 80}, 0.0f, 1.0f);
        w.run_ticks(60);
        CHECK(by_id(w, bid)->health >= by_id(w, bid)->max_health - 0.1f);
    }
    {
        cfg.creature_combat = true;
        World w(cfg);
        w.add_creature(a, {80, 80}, 0.0f, 1.0f);
        const uint64_t bid = w.add_creature(b, {81.4f, 80}, 0.0f, 1.0f);
        w.run_ticks(60);
        CHECK(by_id(w, bid)->health < by_id(w, bid)->max_health - 5.0f);
    }
}

TEST(full_v22_overhaul_save_load_and_multicore_determinism) {
    Config cfg;
    cfg.seed = 2027;
    cfg.wolves_from_day = 0.0f;
    cfg.grazers_from_day = 0.0f;
    cfg.creature_combat = true;
    World a(cfg), b(cfg);
    CHECK(!a.boulders().empty());
    b.set_threads(4);
    a.set_rain_now(0.8f, 20.0f);
    b.set_rain_now(0.8f, 20.0f);
    a.run_ticks(240);
    b.run_ticks(240);
    CHECK(a.hash() == b.hash());
    const std::string path = (std::filesystem::temp_directory_path() / "veldt_v22_full.veldt").string();
    CHECK(a.save(path));
    auto c = World::load(path);
    std::filesystem::remove(path);
    CHECK(c.has_value());
    if (c) {
        a.run_ticks(180);
        c->run_ticks(180);
        CHECK(a.hash() == c->hash());
    }
}

TEST(knapping_off_leaves_struck_stones_blunt) {
    Config cfg = quiet_arena();
    cfg.knapping = false;
    World w(cfg);
    w.add_creature(acting(0.0f, true, true), {40, 80}, 0.0f, 1.0f);
    const uint64_t s1 = w.add_object(obj::kStone, {41.15f, 80.0f});
    w.add_object(obj::kStone, {41.7f, 80.0f});
    w.run_ticks(300);
    CHECK(obj_by_id(w, s1) && obj_by_id(w, s1)->sharpness < 0.25f);
}
