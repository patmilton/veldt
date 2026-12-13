// Shade, the smooth enclosure curve, felt relief, founding-safe hard years,
// and the obstacle grid for sound following direct changes (save format v19).

#include <cmath>
#include <cstdio>
#include <filesystem>
#include <string>

#include "test.hpp"
#include "veldt/world.hpp"

using namespace veldt;

namespace {

// An empty, windless arena with seasons and day and night. With a one-day
// year, midsummer falls at noon (day 0.25) and midwinter at midnight
// (day 0.75).
Config shade_arena() {
    Config cfg;
    cfg.initial_creatures = 0;
    cfg.initial_food = 0;
    cfg.min_creatures = 0;
    cfg.food_rate_start = cfg.food_rate_end = 0.0f;
    cfg.wolves_enabled = false;
    cfg.grazers_enabled = false;
    cfg.seasons = true;
    cfg.year_days = 1.0f;
    cfg.day_night = true;
    cfg.wind = false;
    cfg.fire = false;
    cfg.pond_count = 0;
    cfg.stone_count = cfg.branch_count = 0;
    cfg.fruit_rate = 0.0f;
    cfg.curriculum_days = 0.0f;
    cfg.feature_fade_days = 0.0f;
    cfg.terrain = false;
    cfg.learning = false;
    cfg.fruit_trees = cfg.nut_trees = 0;
    cfg.fruit_drop_rate = 0.0f;
    cfg.nut_drop_rate = 0.0f;
    return cfg;
}

void run_to_day(World& w, float day) {
    while (w.day() < day) w.run_ticks(1);
}

// Ignores its senses and stands still.
Genome still() {
    Genome g;
    g.hidden = 1;
    for (int o = 0; o < kOutputs; ++o) g.b_out[o] = -10.0f;
    g.b_out[out::kThrust] = 0.0f;
    g.b_out[out::kTurn] = 0.0f;
    return g;
}

const Creature* by_id(const World& w, uint64_t id) {
    for (const auto& c : w.creatures())
        if (c.id == id) return &c;
    return nullptr;
}

// Stones loose (not touching each other) around p, one per side, in the
// middle of each side.
void ring(World& w, Vec2 p, int n) {
    for (int k = 0; k < n; ++k)
        w.add_object(obj::kStone, p + Vec2::from_angle((static_cast<float>(k) + 0.5f) * 0.785398f) * 1.3f);
}

}  // namespace

TEST(shade_cools_a_hot_sunny_day_but_never_a_freezing_night) {
    const Config cfg = shade_arena();
    World w(cfg);
    const Vec2 t{40, 80}, under = t + Vec2{1.5f, 0.0f}, nook{120, 80}, open{80, 140};
    w.add_tree(t, tree::kFruitTree);
    ring(w, nook, 7);
    run_to_day(w, 0.25f);  // midsummer noon
    CHECK(w.warmth() > 0.9f && w.light() > 0.9f);
    const auto so = w.shelter_at(open), su = w.shelter_at(under), sn = w.shelter_at(nook);
    CHECK(so.shade == 0.0f);
    CHECK(su.shade > 0.6f);  // a crown overhead, a trunk alongside
    CHECK(sn.shade > 0.4f && sn.enclosure > 0.8f);
    const float f_open = w.felt_temp(open, so);
    CHECK(f_open > 0.4f);
    CHECK(w.felt_temp(under, su) < f_open - 0.2f);
    // The stone nook is cooler than the open too: its trapped warmth is gone
    // in the heat and its shade cools.
    CHECK(w.felt_temp(nook, sn) < f_open - 0.1f);
    // Outside the crown's fringe the tree casts nothing.
    CHECK(w.shelter_at(t + Vec2{2.2f + 1.6f, 0.0f}).shade < 0.2f);

    run_to_day(w, 0.75f);  // midwinter midnight
    CHECK(w.warmth() < -0.9f && w.light() < 0.05f);
    const auto wo = w.shelter_at(open), wu = w.shelter_at(under), wn = w.shelter_at(nook);
    const float c_open = w.felt_temp(open, wo);
    CHECK(c_open < -0.3f);
    // Shade does nothing in the cold: the tree spot is no colder than the
    // open (its trunk even holds a little warmth), and the nook is warmer.
    CHECK(w.felt_temp(under, wu) >= c_open);
    CHECK(w.felt_temp(nook, wn) > c_open + 0.2f);
}

TEST(a_body_in_shade_runs_cooler_in_summer) {
    Config cfg = shade_arena();
    cfg.day_night = false;  // steady sun
    cfg.year_days = 4.0f;   // a long midsummer: warmth > 0.9 from day 0.72 to 1.28
    World w(cfg);
    Genome g = still();
    g.coat = 0.8f;  // a thick coat, the kind that overheats
    w.add_tree({40, 80}, tree::kFruitTree);
    run_to_day(w, 0.75f);
    const uint64_t shaded = w.add_creature(g, {41.5f, 80}, 0.0f, 0.8f);
    const uint64_t sunny = w.add_creature(g, {120, 80}, 0.0f, 0.8f);
    w.run_ticks(30 * 40);
    const Creature* a = by_id(w, shaded);
    const Creature* b = by_id(w, sunny);
    CHECK(a && b);
    if (!a || !b) return;
    CHECK(b->body_temp > 0.5f);  // the sunny one overheats
    CHECK(a->body_temp < b->body_temp - 0.15f);
    CHECK(a->felt_temp < b->felt_temp - 0.2f);
}

TEST(enclosure_rises_smoothly_from_the_first_stone) {
    const Config cfg = shade_arena();
    World w0(cfg);
    const Vec2 p{80, 80};
    CHECK(w0.shelter_at(p).enclosure == 0.0f);
    float prev = 0.0f, prev_step = 0.0f;
    for (int n = 1; n <= 7; ++n) {
        World w(cfg);
        ring(w, p, n);
        const float e = w.shelter_at(p).enclosure;
        CHECK(e > prev);  // every stone helps, the first one too
        if (n == 1) CHECK(e > 0.03f && e < 0.15f);
        if (n == 2) CHECK(e < 0.3f);
        if (n >= 3) CHECK(e - prev >= prev_step - 1e-4f);  // convex: later stones help more
        prev_step = e - prev;
        prev = e;
    }
    CHECK(prev > 0.8f);  // seven sides: close to a full enclosure
}

TEST(a_stone_wedged_into_a_pile_closes_more_than_a_loose_one) {
    const Config cfg = shade_arena();
    const Vec2 p{80, 80};
    const Vec2 front = p + Vec2{2.2f, 0.0f};
    // Loose: a single stone in front of p.
    World loose(cfg);
    loose.add_object(obj::kStone, front);
    // Wedged: the same stone with two more pressed behind it, out of p's
    // enclosure range, so they close no side themselves.
    World pile(cfg);
    // (Each touches the front stone: 0.92 apart, under the 1.0 that counts
    // as touching; each lies about 3.0 from p, past the 2.5 enclosure range.)
    pile.add_object(obj::kStone, front);
    pile.add_object(obj::kStone, front + Vec2{0.8f, 0.42f});
    pile.add_object(obj::kStone, front + Vec2{0.8f, -0.42f});
    const float el = loose.shelter_at(p).enclosure, ep = pile.shelter_at(p).enclosure;
    CHECK(el > 0.0f);
    CHECK(ep > el);
    CHECK(pile.shelter_at(p).shade > loose.shelter_at(p).shade);
}

TEST(felt_relief_rewards_moving_toward_thermal_comfort) {
    Config cfg = shade_arena();
    cfg.day_night = false;
    cfg.year_days = 4.0f;
    World w(cfg);
    Genome g = still();
    g.coat = 1.0f;
    run_to_day(w, 0.75f);
    const uint64_t id = w.add_creature(g, {80, 80}, 0.0f, 0.8f);
    // Heating up in the sun past comfort feels a little bad.
    w.run_ticks(30 * 30);
    const Creature* c = by_id(w, id);
    CHECK(c && c->body_temp > 0.6f);
    if (!c) return;
    const float hot = c->brain.pleasure;
    CHECK(hot < 0.0f);
    // A crown grows over it (the world changes, the creature stays): as it
    // cools toward comfort it feels relief.
    w.add_tree({81.5f, 80}, tree::kFruitTree);
    w.run_ticks(30 * 20);
    c = by_id(w, id);
    CHECK(c != nullptr);
    if (!c) return;
    const float relief = c->brain.pleasure - hot;
    CHECK(relief > 0.0f);
    CHECK(relief < 0.5f);  // small next to a meal
    // Without the reward nothing is felt.
    Config off = cfg;
    off.thermal_comfort_reward = 0.0f;
    World w2(off);
    run_to_day(w2, 0.75f);
    const uint64_t id2 = w2.add_creature(g, {80, 80}, 0.0f, 0.8f);
    w2.run_ticks(30 * 30);
    CHECK(by_id(w2, id2) && by_id(w2, id2)->brain.pleasure == 0.0f);
}

TEST(no_hard_winter_or_drought_before_year_three) {
    Config cfg = shade_arena();
    cfg.seconds_per_day = 6.0f;  // quick days
    cfg.year_days = 1.0f;
    cfg.hard_year_chance = 1.0f;  // every year that may be hard is
    World w(cfg);
    bool early = false, later = false;
    while (w.day() < 5.5f) {
        w.run_ticks(10);
        if (w.year() < 3 && w.year_event() != 0) early = true;
        if (w.year() >= 3 && w.year_event() != 0) later = true;
    }
    CHECK(!early);
    CHECK(later);
    // Control: allowed from year 0, the very first year is hard.
    cfg.hard_year_from_year = 0;
    World w2(cfg);
    w2.run_ticks(10);
    CHECK(w2.year() == 0 && w2.year_event() != 0);
}

TEST(sound_transmission_sees_an_object_added_on_the_same_tick) {
    Config cfg = shade_arena();
    World w(cfg);
    const Vec2 a{60, 80}, b{70, 80};
    const float before = w.sound_transmission(a, b, 1.0f);
    CHECK(before > 0.99f);
    w.add_object(obj::kStone, {65, 80});
    const float after = w.sound_transmission(a, b, 1.0f);
    CHECK(after < before - 0.3f);
    // The same holds for a trunk and a body.
    World w2(cfg);
    CHECK(w2.sound_transmission(a, b, 1.0f) > 0.99f);
    w2.add_tree({65, 80}, tree::kNutTree);
    CHECK(w2.sound_transmission(a, b, 1.0f) < 0.5f);
    World w3(cfg);
    CHECK(w3.sound_transmission(a, b, 1.0f) > 0.99f);
    w3.add_creature(still(), {65, 80}, 0.0f, 0.8f);
    CHECK(w3.sound_transmission(a, b, 1.0f) < 0.99f);
}

TEST(a_v18_world_loads_as_v19_and_runs_deterministically) {
    const std::string path = std::string(VELDT_TEST_DATA) + "/world_v18.veldt";
    std::string err;
    auto a = World::load(path, &err);
    CHECK(a.has_value());
    if (!a) { std::printf("  %s\n", err.c_str()); return; }
    CHECK(a->config().seed == 77 && a->config().initial_creatures == 24);
    CHECK(a->config().occlusion);  // v18 fields kept
    CHECK(a->config().shade_cooling == Config{}.shade_cooling);  // v19 fields get their defaults
    CHECK(a->config().thermal_comfort_reward == Config{}.thermal_comfort_reward);
    CHECK(a->config().hard_year_from_year == 3);
    CHECK(a->config().enclosure_warmth == 0.28f);  // moved off the old 0.2 default
    CHECK(!a->creatures().empty() && !a->stats().empty());

    auto b = World::load(path);
    a->run_ticks(600);
    b->run_ticks(300);
    const std::string mid = (std::filesystem::temp_directory_path() / "veldt_v18_mid.veldt").string();
    CHECK(b->save(mid));
    auto c = World::load(mid);
    CHECK(c.has_value());
    if (c) {
        c->run_ticks(300);
        CHECK(c->hash() == a->hash());
    }
    std::remove(mid.c_str());
}
