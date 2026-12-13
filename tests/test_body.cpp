// Water, light, body temperature, fat, diet, loose objects and species.

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <filesystem>

#include "test.hpp"
#include "veldt/world.hpp"

using namespace veldt;

namespace {

// An empty arena with every Phase 1 body feature on, no random ponds or
// objects, and the features fully faded in.
Config body_arena() {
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

// Ignores its senses and always does the given actions.
Genome doing(float thrust, bool bite, bool grab, bool rest = false) {
    Genome g;
    g.hidden = 1;
    for (int o = 0; o < kOutputs; ++o) g.b_out[o] = -10.0f;
    g.b_out[out::kThrust] = std::atanh(std::clamp(thrust, -0.29f, 0.999f));
    g.b_out[out::kTurn] = 0.0f;
    g.b_out[out::kBite] = bite ? 10.0f : -10.0f;
    g.b_out[out::kGrab] = grab ? 10.0f : -10.0f;
    g.b_out[out::kRest] = rest ? 10.0f : -10.0f;
    return g;
}

const Creature* by_id(const World& w, uint64_t id) {
    for (const auto& c : w.creatures())
        if (c.id == id) return &c;
    return nullptr;
}

}  // namespace

TEST(thirst_grows_and_drinking_in_a_pond_quenches_it) {
    Config cfg = body_arena();
    World w(cfg);
    w.add_pond({100, 80}, 6.0f);
    const uint64_t dry = w.add_creature(doing(0, false, false), {40, 80}, 0.0f, 0.8f);
    const uint64_t drinker = w.add_creature(doing(0, true, false), {93.5f, 80}, 0.0f, 0.8f);  // mouth in the pond
    w.run_ticks(30 * 20);
    CHECK(by_id(w, dry)->hydration < 0.9f);
    CHECK(by_id(w, drinker)->hydration > 0.99f);
    CHECK(by_id(w, drinker)->drank);
}

TEST(a_creature_without_water_loses_health) {
    Config cfg = body_arena();
    cfg.thirst_days = 0.05f;  // dry in 6 seconds
    World w(cfg);
    w.add_pond({150, 150}, 5.0f);
    const uint64_t id = w.add_creature(doing(0, false, false), {40, 40}, 0.0f, 0.8f);
    w.run_ticks(30 * 15);
    const Creature* c = by_id(w, id);
    CHECK(c && c->hydration == 0.0f);
    CHECK(c && c->health < c->max_health - 5.0f);
}

TEST(wading_is_slow) {
    Config cfg = body_arena();
    World w(cfg);
    w.add_pond({80, 80}, 20.0f);
    const uint64_t wet = w.add_creature(doing(0.5f, false, false), {80, 80}, 0.0f, 0.8f);
    const uint64_t dry = w.add_creature(doing(0.5f, false, false), {10, 10}, 0.0f, 0.8f);
    w.run_ticks(30 * 2);
    CHECK(by_id(w, wet)->speed < 0.6f * by_id(w, dry)->speed);
}

TEST(light_runs_from_midday_to_midnight) {
    Config cfg = body_arena();
    cfg.day_night = true;
    World w(cfg);
    w.run_ticks(static_cast<uint64_t>(0.25f * cfg.ticks_per_day()));
    CHECK(w.light() > 0.99f);
    w.run_ticks(static_cast<uint64_t>(0.5f * cfg.ticks_per_day()));
    CHECK(w.light() < 0.01f);
}

TEST(a_thick_coat_and_a_huddle_keep_a_body_warm_in_the_cold) {
    Config cfg = body_arena();
    cfg.seasons = true;
    cfg.year_days = 10.0f;
    cfg.coat_band = 1.0f;  // the full, pre-v20 coat (test_wearing.cpp checks the narrow one)
    World w(cfg);
    w.run_ticks(static_cast<uint64_t>(37.5f * cfg.ticks_per_day()));  // midwinter of year 4 (full cold)
    Genome thin = doing(0, false, false, true), thick = thin;
    thick.coat = 1.0f;
    const uint64_t a = w.add_creature(thin, {30, 30}, 0.0f, 0.8f);
    const uint64_t b = w.add_creature(thick, {130, 30}, 0.0f, 0.8f);
    const uint64_t h1 = w.add_creature(thin, {80, 130}, 0.0f, 0.8f);  // a huddle of four
    w.add_creature(thin, {81.5f, 130}, 0.0f, 0.8f);
    w.add_creature(thin, {80, 131.5f}, 0.0f, 0.8f);
    w.add_creature(thin, {81.5f, 131.5f}, 0.0f, 0.8f);
    w.run_ticks(30 * 40);
    CHECK(by_id(w, a)->body_temp < -0.3f);
    CHECK(by_id(w, b)->body_temp > by_id(w, a)->body_temp + 0.5f);
    CHECK(by_id(w, h1)->body_temp > by_id(w, a)->body_temp + 0.2f);
}

TEST(a_well_fed_body_stores_fat_and_burns_it_when_hungry) {
    Config cfg = body_arena();
    World w(cfg);
    const uint64_t id = w.add_creature(doing(0, false, false), {80, 80}, 0.0f, 1.0f);
    w.run_ticks(30 * 5);
    const Creature* c = by_id(w, id);
    CHECK(c->fat > 5.0f);
    CHECK(c->energy <= cfg.fat_store_above * c->capacity + 0.5f);
    const float fat = c->fat;
    w.run_ticks(30 * 60);  // a fast, down to the burning line
    c = by_id(w, id);
    CHECK(c && c->fat < fat);
}

TEST(meat_is_worth_more_to_a_meat_eater) {
    Config cfg = body_arena();
    World w(cfg);
    Genome plant = doing(0, true, false), meat = plant;
    plant.diet = 0.0f;
    meat.diet = 1.0f;
    const uint64_t a = w.add_creature(plant, {40, 40}, 0.0f, 0.3f);
    const uint64_t b = w.add_creature(meat, {120, 40}, 0.0f, 0.3f);
    const float ea = by_id(w, a)->energy, eb = by_id(w, b)->energy;
    w.add_food({40 + 0.8f + 0.3f, 40}, 1);
    w.add_food({120 + 0.8f + 0.3f, 40}, 1);
    w.step();
    CHECK(w.food().empty());
    const float ga = by_id(w, a)->energy - ea, gb = by_id(w, b)->energy - eb;
    CHECK(gb > 2.5f * ga);
}

TEST(grab_carries_a_stone_and_letting_go_throws_it) {
    Config cfg = body_arena();
    World w(cfg);
    const uint64_t stone = w.add_object(obj::kStone, {80 + 0.8f + 0.4f, 80});
    const uint64_t id = w.add_creature(doing(0.6f, false, true), {80, 80}, 0.0f, 0.8f);
    w.step();
    CHECK(by_id(w, id)->held == stone);
    w.run_ticks(30 * 2);
    const Object* o = nullptr;
    for (const auto& ob : w.objects()) if (ob.id == stone) o = &ob;
    CHECK(o && o->pos.x > 85.0f);  // carried along
    // Now let go: replace the creature's brain by one that does not grab.
    World w2(cfg);
    w2.add_object(obj::kStone, {80 + 0.8f + 0.4f, 80});
    Genome g = doing(0.8f, false, true);
    g.w_direct[out::kGrab * kInputs + in::kHeldHardness] = -40.0f;  // drop it as soon as it is held
    w2.add_creature(g, {80, 80}, 0.0f, 0.8f);
    bool flew = false;
    for (int t = 0; t < 30; ++t) {
        w2.step();
        for (const auto& ob : w2.objects()) flew |= ob.vel.len() > 2.0f && ob.held_by == 0;
    }
    CHECK(flew);
}

TEST(a_thrown_stone_hurts_a_wolf) {
    Config cfg = body_arena();
    cfg.wolves_enabled = true;
    cfg.wolves_from_day = 0.0f;
    cfg.min_wolves = 0;
    World w(cfg);
    WolfGenome still;  // stands and does nothing
    w.add_wolf(still, {86, 80}, 0.0f);
    w.add_object(obj::kStone, {80 + 0.8f + 0.4f, 80});
    Genome g = doing(0.8f, false, true);
    g.w_direct[out::kGrab * kInputs + in::kHeldHardness] = -40.0f;
    w.add_creature(g, {80, 80}, 0.0f, 0.8f);
    w.run_ticks(30);
    CHECK(w.wolves()[0].health < cfg.wolf_health);
}

TEST(very_different_creatures_form_separate_species) {
    Config cfg = body_arena();
    cfg.census_every_ticks = 30;
    World w(cfg);
    Rng rng(4);
    const Genome a = Genome::random(rng), b = Genome::random(rng);
    for (int i = 0; i < 4; ++i) {
        w.add_creature(a, {20.0f + 5.0f * static_cast<float>(i), 20}, 0.0f, 0.8f);
        w.add_creature(b, {20.0f + 5.0f * static_cast<float>(i), 120}, 0.0f, 0.8f);
    }
    w.run_ticks(31);
    CHECK(w.species().size() == 2);
    CHECK(w.creatures()[0].species != w.creatures()[1].species);
    CHECK(w.creatures()[0].species == w.creatures()[2].species);
}

TEST(world_with_every_feature_resumes_exactly) {
    Config cfg;
    cfg.seed = 21;
    World a(cfg), b(cfg);
    a.run_ticks(4000);
    b.run_ticks(2000);
    const std::string path = (std::filesystem::temp_directory_path() / "veldt_body_test.veldt").string();
    CHECK(b.save(path));
    auto c = World::load(path);
    CHECK(c.has_value());
    if (c) {
        c->run_ticks(2000);
        CHECK(c->hash() == a.hash());
        CHECK(c->ponds().size() == a.ponds().size());
        CHECK(c->objects().size() == a.objects().size());
    }
    std::remove(path.c_str());
}

TEST(hills_are_slow_to_climb_and_cold_on_top) {
    Config cfg;
    cfg.seed = 9;
    cfg.world_size = 160.0f;
    World w(cfg);
    // Find the highest and lowest sample points.
    Vec2 top, low;
    float hi = -1.0f, lo = 2.0f;
    for (float y = 5; y < cfg.world_size; y += 5)
        for (float x = 5; x < cfg.world_size; x += 5) {
            const float h = w.altitude({x, y});
            if (h > hi) { hi = h; top = {x, y}; }
            if (h < lo) { lo = h; low = {x, y}; }
        }
    CHECK(hi > 0.9f && lo < 0.1f);
    CHECK(w.ambient_temp(top) < w.ambient_temp(low) - 0.25f);
    // Walking toward the top from partway down is slower than walking away.
    const Vec2 mid = low + (top - low) * 0.5f;
    const Vec2 up = (top - mid) * (1.0f / (top - mid).len());
    CHECK(w.slope_factor(mid, up) < w.slope_factor(mid, up * -1.0f));
    // Same seed, same hills.
    World w2(cfg);
    CHECK(w2.altitude(mid) == w.altitude(mid));
}

TEST(creature_does_not_immediately_regrab_its_own_thrown_stone) {
    Config cfg = body_arena();
    cfg.stats_interval_ticks = 15;
    World w(cfg);
    w.add_object(obj::kStone, {80 + 0.8f + 0.4f, 80});
    Genome g = doing(0.5f, false, true);
    g.w_direct[out::kGrab * kInputs + in::kHeldHardness] = -40.0f;  // drops immediately upon holding
    w.add_creature(g, {80, 80}, 0.0f, 0.8f);
    w.run_ticks(15);
    CHECK(!w.stats().empty());
    if (!w.stats().empty()) CHECK(w.stats().back().throws == 1);
}

TEST(a_hard_nut_needs_a_stone) {
    Config cfg = body_arena();
    // A plain bite does nothing to a hard shell.
    World w(cfg);
    w.add_object(obj::kNut, {80 + 0.8f + 0.35f, 80});
    const uint64_t id = w.add_creature(doing(0.0f, true, false), {80, 80}, 0.0f, 0.5f);
    w.run_ticks(30);
    CHECK(w.objects().size() == 1);
    CHECK(by_id(w, id)->food_eaten == 0);
    // Pick up a stone first, walk on to the nut and bite: it cracks.
    World w2(cfg);
    w2.add_object(obj::kStone, {80 + 0.8f + 0.4f, 80});
    w2.add_object(obj::kNut, {83.5f, 80});
    const uint64_t id2 = w2.add_creature(doing(0.3f, true, true), {80, 80}, 0.0f, 0.5f);
    const float e0 = by_id(w2, id2)->energy;
    w2.run_ticks(30 * 3);
    bool nut_left = false;
    for (const auto& o : w2.objects()) nut_left |= o.kind == obj::kNut;
    CHECK(!nut_left);
    CHECK(by_id(w2, id2)->energy > e0 + 20.0f);
}

TEST(a_thrown_stone_cracks_a_nut_into_food) {
    Config cfg = body_arena();
    World w(cfg);
    w.add_object(obj::kNut, {85.0f, 80});
    w.add_object(obj::kStone, {80 + 0.8f + 0.4f, 80});
    Genome g = doing(0.8f, false, true);
    g.w_direct[out::kGrab * kInputs + in::kHeldHardness] = -40.0f;  // throw as soon as it is held
    w.add_creature(g, {80, 80}, 0.0f, 0.8f);
    w.run_ticks(30);
    bool nut_left = false;
    for (const auto& o : w.objects()) nut_left |= o.kind == obj::kNut;
    CHECK(!nut_left);
    CHECK(w.food().size() >= 3);
}

TEST(a_branch_knocks_fruit_out_of_a_tree) {
    Config cfg = body_arena();
    auto fruit_count = [](const World& w) {
        int n = 0;
        for (const auto& o : w.objects()) n += o.kind == obj::kFruit;
        return n;
    };
    // Biting at the tree without a branch: the fruit stays up.
    World w(cfg);
    w.add_tree({84, 80}, tree::kFruitTree);
    w.add_creature(doing(0.0f, true, false), {80, 80}, 0.0f, 0.5f);
    w.run_ticks(30 * 2);
    CHECK(fruit_count(w) == 0);
    // With a branch in the mouth, fruit comes down.
    World w2(cfg);
    w2.add_tree({84, 80}, tree::kFruitTree);
    w2.add_object(obj::kBranch, {80 + 0.8f + 0.45f, 80});
    w2.add_creature(doing(0.0f, true, true), {80, 80}, 0.0f, 0.5f);
    w2.run_ticks(30 * 2);
    CHECK(fruit_count(w2) + static_cast<int>(w2.creatures()[0].food_eaten) >= 2);
}

TEST(creatures_feel_what_objects_are_like_and_on_which_side) {
    // Facing +x, so left is +y.
    Config cfg = body_arena();
    World w(cfg);
    w.add_object(obj::kStone, {85, 82});   // ahead and to the left
    w.add_object(obj::kBranch, {86, 77});  // ahead and to the right
    const uint64_t id = w.add_creature(doing(0.0f, false, false), {80, 80}, 0.0f, 0.5f);
    const auto b = w.inspect_brain(id);
    CHECK(b.has_value());
    if (!b) return;
    const auto& x = b->inputs;
    CHECK(x[in::kHardLeft] > x[in::kHardRight]);
    CHECK(x[in::kLongRight] > x[in::kLongLeft]);
    CHECK(x[in::kEdibleObjLeft] == 0.0f && x[in::kEdibleObjRight] == 0.0f);
    CHECK(x[in::kHeldHardness] == 0.0f && x[in::kHeldLength] == 0.0f);
    // Fruit hanging in a tree to the left is high food on the left.
    w.add_tree({88, 86}, tree::kFruitTree);
    const auto b2 = w.inspect_brain(id);
    CHECK(b2->inputs[in::kHighFoodLeft] > b2->inputs[in::kHighFoodRight]);
    // Holding a stone feels hard, not long, not edible.
    World w2(cfg);
    w2.add_object(obj::kStone, {80 + 0.8f + 0.4f, 80});
    const uint64_t id2 = w2.add_creature(doing(0.0f, false, true), {80, 80}, 0.0f, 0.8f);
    w2.run_ticks(3);
    const auto b3 = w2.inspect_brain(id2);
    CHECK(by_id(w2, id2)->held != 0);
    CHECK(b3->inputs[in::kHeldHardness] > 0.9f && b3->inputs[in::kHeldLength] < 0.2f && b3->inputs[in::kHeldEdible] == 0.0f);
}

TEST(harder_shells_crack_less_often) {
    // The chance per strike falls steeply with hardness.
    CHECK(crack_chance(1.35f, 0.4f) == 1.0f);
    CHECK(crack_chance(1.35f, 0.7f) > 0.5f && crack_chance(1.35f, 0.7f) < 0.7f);
    CHECK(crack_chance(1.35f, 0.9f) < 0.2f);
    CHECK(crack_chance(1.35f, 1.0f) < 0.1f && crack_chance(1.35f, 1.0f) > 0.0f);
    CHECK(crack_chance(0.35f, 0.5f) == 0.0f);
    CHECK(crack_chance(0.35f, 0.1f) == 1.0f);
    // In the world: a creature with a stone in its mouth walks at a row of
    // nuts. Soft-ish shells all crack; most of the hardest ones skid away.
    auto cracked = [](float hardness) {
        int n = 0;
        for (int trial = 0; trial < 6; ++trial) {
            Config cfg = body_arena();
            cfg.seed = 900 + static_cast<uint64_t>(trial);
            cfg.nut_hardness = hardness;
            World w(cfg);
            w.add_object(obj::kStone, {80 + 0.8f + 0.4f, 80});
            for (int k = 0; k < 4; ++k) w.add_object(obj::kNut, {84.0f + 3.0f * static_cast<float>(k), 80});
            w.add_creature(doing(0.3f, true, true), {80, 80}, 0.0f, 0.5f);
            w.run_ticks(30 * 8);
            int left = 0;
            for (const auto& o : w.objects()) left += o.kind == obj::kNut;
            n += 4 - left;
        }
        return n;
    };
    const int soft = cracked(0.5f), hard = cracked(1.0f);
    CHECK(soft >= 14);  // (a few get nudged out of the creature's path)
    CHECK(2 * hard < soft);
}

TEST(tools_work_by_hardness_and_length_not_kind) {
    Config cfg = body_arena();
    cfg.nut_hardness = 0.6f;  // a firm shell: no bite alone cracks it, a stone always does
    auto nuts = [](const World& w) {
        int n = 0;
        for (const auto& o : w.objects()) n += o.kind == obj::kNut;
        return n;
    };
    // Hard and heavy in the mouth: cracks it.
    {
        World w(cfg);
        w.add_object(obj::kStone, {80 + 0.8f + 0.4f, 80});
        w.add_object(obj::kNut, {83.5f, 80});
        w.add_creature(doing(0.3f, true, true), {80, 80}, 0.0f, 0.5f);
        w.run_ticks(30 * 3);
        CHECK(nuts(w) == 0);
    }
    // Soft in the mouth (a fruit): the shell holds.
    {
        World w(cfg);
        w.add_object(obj::kFruit, {80 + 0.8f + 0.35f, 80});
        w.add_object(obj::kNut, {83.5f, 80});
        const uint64_t id = w.add_creature(doing(0.3f, true, true), {80, 80}, 0.0f, 0.5f);
        w.run_ticks(3);
        CHECK(by_id(w, id)->held != 0);
        w.run_ticks(30 * 3);
        CHECK(nuts(w) == 1);
    }
    // Something short and hard (a stone) does not reach fruit up in a tree.
    {
        World w(cfg);
        w.add_tree({84, 80}, tree::kFruitTree);
        w.add_object(obj::kStone, {80 + 0.8f + 0.4f, 80});
        w.add_creature(doing(0.0f, true, true), {80, 80}, 0.0f, 0.5f);
        w.run_ticks(30 * 2);
        CHECK(w.trees()[0].hanging >= static_cast<float>(cfg.max_hanging) - 0.01f);
        CHECK(w.stats().empty() || w.stats().back().fruit_knocked == 0);
    }
}

TEST(letting_go_while_still_sets_an_object_down) {
    Config cfg = body_arena();
    cfg.stats_interval_ticks = 30;
    // Standing still, not pushing: set down, no throw.
    {
        World w(cfg);
        const uint64_t stone = w.add_object(obj::kStone, {80 + 0.8f + 0.4f, 80});
        Genome g = doing(0.0f, false, true);
        g.w_direct[out::kGrab * kInputs + in::kHeldHardness] = -40.0f;  // let go once held
        w.add_creature(g, {80, 80}, 0.0f, 0.8f);
        bool moved_fast = false, was_held = false;
        for (int t = 0; t < 30; ++t) {
            w.step();
            for (const auto& o : w.objects())
                if (o.id == stone) { was_held |= o.held_by != 0; moved_fast |= o.held_by == 0 && o.vel.len() > 0.5f; }
        }
        CHECK(was_held);
        CHECK(!moved_fast);
        CHECK(!w.stats().empty() && w.stats().back().throws == 0);
        CHECK(!w.stats().empty() && w.stats().back().drops >= 1);  // it picks it up again and again
    }
    // Pushing forward: thrown.
    {
        World w(cfg);
        w.add_object(obj::kStone, {80 + 0.8f + 0.4f, 80});
        Genome g = doing(0.8f, false, true);
        g.w_direct[out::kGrab * kInputs + in::kHeldHardness] = -40.0f;
        w.add_creature(g, {80, 80}, 0.0f, 0.8f);
        w.run_ticks(30);
        CHECK(!w.stats().empty() && w.stats().back().throws == 1);
    }
}

TEST(loose_objects_push_apart) {
    Config cfg = body_arena();
    World w(cfg);
    w.add_object(obj::kStone, {80, 80});
    w.add_object(obj::kStone, {80.1f, 80});
    w.add_object(obj::kBranch, {80, 80});  // exactly on top of the first
    w.run_ticks(10);
    const auto& os = w.objects();
    CHECK(os.size() == 3);
    for (size_t i = 0; i < os.size(); ++i)
        for (size_t j = i + 1; j < os.size(); ++j) CHECK((os[i].pos - os[j].pos).len() > 0.8f);
}

TEST(trees_age_and_die_making_room_for_seedlings) {
    Config cfg = body_arena();
    cfg.tree_lifespan_days = 0.02f;
    cfg.max_trees = 6;
    cfg.nut_life_days = 0.01f;
    cfg.sprout_chance = 1.0f;
    cfg.stats_interval_ticks = 30;
    World w(cfg);
    for (int i = 0; i < 6; ++i) w.add_tree({20.0f + 20.0f * static_cast<float>(i), 30.0f}, tree::kNutTree);
    w.run_ticks(static_cast<uint64_t>(cfg.ticks_per_day() * 0.5f));
    int died = 0;
    for (const auto& s : w.stats()) died += s.trees_died;
    CHECK(died >= 2);
    CHECK(w.trees().size() == 4);  // the last few are spared
    // Now there is room: an uneaten nut sprouts.
    for (int k = 0; k < 10 && w.trees().size() == 4; ++k) {
        w.add_object(obj::kNut, {120.0f, 120.0f + 8.0f * static_cast<float>(k)});
        w.run_ticks(60);
    }
    CHECK(w.trees().size() == 5);
}

TEST(nobody_near_a_wolf_means_no_alarm_sample) {
    Config cfg = body_arena();
    cfg.stats_interval_ticks = 30;
    World w(cfg);
    w.add_creature(doing(0.0f, false, false), {80, 80}, 0.0f, 0.8f);
    w.run_ticks(30);
    CHECK(!w.stats().empty() && w.stats().back().calling_near_wolf_share < 0.0f);
}

TEST(soil_is_wetter_by_water_and_nuts_can_sprout) {
    Config cfg;
    cfg.seed = 12;
    cfg.terrain = false;
    World w(cfg);
    CHECK(w.soil_cells() > 0 && !w.ponds().empty());
    const Pond& p = w.ponds()[0];
    const Vec2 shore = p.center + Vec2{p.radius + 1.0f, 0.0f};
    // Find the spot on the map farthest from any pond.
    Vec2 far;
    float best = 0.0f;
    for (float y = 5; y < cfg.world_size; y += 5)
        for (float x = 5; x < cfg.world_size; x += 5) {
            float d = 1e9f;
            for (const auto& q : w.ponds()) d = std::min(d, (q.center - Vec2{x, y}).len() - q.radius);
            if (d > best) { best = d; far = {x, y}; }
        }
    CHECK(w.moisture(shore) > w.moisture(far) + 0.2f);

    // An uneaten nut on good ground grows into a nut tree like its parent.
    Config c2 = body_arena();
    c2.nut_life_days = 0.01f;
    c2.sprout_chance = 1.0f;
    World w2(c2);
    w2.add_object(obj::kNut, {80, 80});
    w2.run_ticks(60);
    CHECK(w2.trees().size() == 1);
    CHECK(w2.trees()[0].kind == tree::kNutTree);
    CHECK(std::fabs(w2.trees()[0].plant[plant::kHardness] - c2.nut_hardness) < 0.2f);
}

TEST(wind_carries_scent_downwind) {
    // Far from food, upwind sees nothing; downwind smells it.
    Config cfg = body_arena();
    World w(cfg);
    for (int i = 0; i < 400 && w.wind().len() < 0.2f; ++i) w.run_ticks(30);
    const Vec2 wd = w.wind();
    CHECK(wd.len() >= 0.2f);
    const Vec2 dir = wd * (1.0f / wd.len());
    w.add_food({80, 80}, 0);
    const float r = cfg.scent_range - 0.5f;
    const uint64_t down = w.add_creature(doing(0, false, false), Vec2{80, 80} + dir * r, 0.0f, 0.5f);
    const uint64_t up = w.add_creature(doing(0, false, false), Vec2{80, 80} - dir * r, 0.0f, 0.5f);
    const auto bd = w.inspect_brain(down), bu = w.inspect_brain(up);
    const float sd = bd->inputs[in::kScentLeft] + bd->inputs[in::kScentRight];
    const float su = bu->inputs[in::kScentLeft] + bu->inputs[in::kScentRight];
    CHECK(sd > su);
}

namespace {
// A cold, windy, open arena: strong wind chill, so shelter matters.
Config cold_arena() {
    Config cfg = body_arena();
    cfg.wind_chill = 8.0f;
    cfg.frost_temp = -0.2f;
    return cfg;
}
Vec2 upwind(const World& w) {
    const Vec2 wd = w.wind();
    return wd * (-1.0f / std::max(1e-6f, wd.len()));
}
}  // namespace

TEST(objects_upwind_block_the_wind_downwind_do_not) {
    Config cfg = cold_arena();
    World w(cfg);
    const Vec2 p{80, 80}, up = upwind(w);
    const Vec2 side{-up.y, up.x};
    const auto open = w.shelter_at(p);
    CHECK(open.windbreak == 0.0f && open.enclosure == 0.0f);
    // A short wall of stones and branches just upwind.
    for (int k = -1; k <= 1; ++k) w.add_object(k == 0 ? obj::kBranch : obj::kStone, p + up * 1.6f + side * (0.9f * static_cast<float>(k)));
    w.run_ticks(1);  // let them settle apart
    const auto lee = w.shelter_at(p);
    CHECK(lee.windbreak > 0.4f);
    CHECK(w.felt_temp(p, lee) > w.felt_temp(p, open) + 0.15f);
    // The same wall is no help on its windward side.
    const auto windward = w.shelter_at(p + up * 3.2f);
    CHECK(windward.windbreak < 0.1f);
    // A tree upwind shelters too, but only moderately: leaves let wind through.
    World w2(cfg);
    w2.add_tree(p + upwind(w2) * 3.5f, tree::kNutTree);
    CHECK(w2.shelter_at(p).windbreak > 0.2f);
    CHECK(w2.shelter_at(p).windbreak < 0.45f);
}

TEST(a_tree_alone_is_a_small_enclosure_but_helps_close_one_in) {
    Config cfg = cold_arena();
    World w(cfg);
    const Vec2 t{80, 80};
    w.add_tree(t, tree::kNutTree);
    // Under the canopy, and right against the trunk: some wind is taken
    // out, but only the trunk's side is closed: a little enclosure since
    // v19 (the curve rises from the first side), nowhere near a full one.
    for (const Vec2 p : {t + Vec2{1.5f, 0.0f}, t + Vec2{0.0f, 1.0f}, t + Vec2{0.3f, 0.3f}}) {
        const auto s = w.shelter_at(p);
        CHECK(s.enclosure > 0.0f && s.enclosure < 0.25f);
        CHECK(s.windbreak >= 0.35f && s.windbreak <= 0.45f);
    }
    // Stones piled around the far side finish the job.
    const Vec2 p = t + Vec2{1.2f, 0.0f};
    for (int k = -2; k <= 2; ++k) w.add_object(obj::kStone, p + Vec2::from_angle(static_cast<float>(k) * 0.785f) * 1.3f);
    const auto s = w.shelter_at(p);
    CHECK(s.enclosure >= 0.8f);
    // Without the tree, the same stones close fewer sides.
    World w2(cfg);
    for (int k = -2; k <= 2; ++k) w2.add_object(obj::kStone, p + Vec2::from_angle(static_cast<float>(k) * 0.785f) * 1.3f);
    CHECK(w2.shelter_at(p).enclosure < s.enclosure);
}

TEST(being_closed_in_keeps_a_body_warm_and_alive) {
    Config cfg = cold_arena();
    World w(cfg);
    const Vec2 a{40, 80}, b{120, 80};
    // A ring of stones around a; b stands in the open.
    for (int k = 0; k < 8; ++k) w.add_object(obj::kStone, a + Vec2::from_angle(static_cast<float>(k) * 0.785f) * 1.5f);
    CHECK(w.shelter_at(a).enclosure > 0.9f);
    CHECK(w.shelter_at(b).enclosure == 0.0f);
    const uint64_t in = w.add_creature(doing(0.0f, false, false), a, 0.0f, 0.8f);
    const uint64_t out = w.add_creature(doing(0.0f, false, false), b, 0.0f, 0.8f);
    w.run_ticks(30 * 60);
    const Creature* ci = by_id(w, in);
    const Creature* co = by_id(w, out);
    CHECK(ci != nullptr);  // the enclosed one lives
    if (!ci) return;
    CHECK(ci->health > 50.0f);
    if (co) {  // the exposed one is colder and worse off, if alive at all
        CHECK(ci->body_temp > co->body_temp + 0.1f);
        CHECK(ci->health > co->health);
    }
}

TEST(creatures_sense_the_shelter_where_they_stand) {
    Config cfg = cold_arena();
    World w(cfg);
    const Vec2 p{80, 80}, up = upwind(w), side{-up.y, up.x};
    for (int k = -1; k <= 1; ++k) w.add_object(obj::kStone, p + up * 1.6f + side * (0.9f * static_cast<float>(k)));
    const uint64_t lee = w.add_creature(doing(0.0f, false, false), p, 0.0f, 0.8f);
    const uint64_t open = w.add_creature(doing(0.0f, false, false), {20, 20}, 0.0f, 0.8f);
    w.run_ticks(2);
    const auto bl = w.inspect_brain(lee), bo = w.inspect_brain(open);
    CHECK(bl && bo);
    if (!bl || !bo) return;
    CHECK(bl->inputs[in::kLocalWind] < bo->inputs[in::kLocalWind]);
    CHECK(bl->inputs[in::kAmbientTemp] > bo->inputs[in::kAmbientTemp]);
    CHECK(std::fabs(bo->inputs[in::kAmbientTemp] - std::clamp(by_id(w, open)->felt_temp, -1.0f, 1.0f)) < 1e-5f);
}

TEST(creatures_see_what_their_neighbour_holds_and_does) {
    Config cfg = body_arena();
    World w(cfg);
    // The watcher faces +x; a neighbour ahead holds a branch and rests.
    w.add_object(obj::kBranch, {86 + 0.8f + 0.45f, 80});
    const uint64_t watcher = w.add_creature(doing(0.0f, false, false), {80, 80}, 0.0f, 0.8f);
    w.add_creature(doing(0.0f, false, true, true), {86, 80}, 0.0f, 0.8f);
    w.run_ticks(3);
    const auto b = w.inspect_brain(watcher);
    CHECK(b.has_value());
    if (!b) return;
    CHECK(b->inputs[in::kNeighborHeldLong] > 0.9f && b->inputs[in::kNeighborHeldHard] > 0.2f);
    CHECK(b->inputs[in::kNeighborHeldEdible] == 0.0f);
    CHECK(b->inputs[in::kNeighborResting] == 1.0f);
    // A creature behind, out of sight, is not watched.
    World w2(cfg);
    const uint64_t watcher2 = w2.add_creature(doing(0.0f, false, false), {80, 80}, 0.0f, 0.8f);
    w2.add_creature(doing(0.0f, false, false, true), {74, 80}, 0.0f, 0.8f);
    w2.run_ticks(2);
    CHECK(w2.inspect_brain(watcher2)->inputs[in::kNeighborResting] == 0.0f);
}
