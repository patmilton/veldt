// Milestone 2.6 Pass 2 (save format v21): place memory, social learning,
// multi-timescale traces, the steady grip, longer lives, and the v20 fixture.

#include <cmath>
#include <cstdio>
#include <filesystem>

#include "test.hpp"
#include "veldt/brain.hpp"
#include "veldt/world.hpp"

using namespace veldt;

namespace {

// An empty field: no creatures, food, animals, weather or loose things
// unless a test adds them.
Config bare() {
    Config cfg;
    cfg.world_size = 160.0f;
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
    cfg.fiber_rate = 0.0f;
    cfg.fire = false;
    return cfg;
}

// Ignores its senses and always does the given actions.
Genome doing(float thrust, bool grab, bool bite, bool rest = false) {
    Genome g;
    g.hidden = 1;
    g.w_in.fill(0.0f);
    g.w_direct.fill(0.0f);
    g.w_out.fill(0.0f);
    for (int o = 0; o < kOutputs; ++o) g.b_out[o] = -10.0f;
    g.b_out[out::kThrust] = std::atanh(std::clamp(thrust, -0.29f, 0.999f));
    g.b_out[out::kTurn] = 0.0f;
    g.b_out[out::kGrab] = grab ? 10.0f : -10.0f;
    g.b_out[out::kBite] = bite ? 10.0f : -10.0f;
    g.b_out[out::kRest] = rest ? 10.0f : -10.0f;
    g.coat = 0.3f;
    return g;
}

const Creature* by_id(const World& w, uint64_t id) {
    for (const auto& c : w.creatures())
        if (c.id == id) return &c;
    return nullptr;
}

float sal(const Creature& c, int slot) { return c.place[static_cast<size_t>(3 * slot + 2)]; }
Vec2 spot(const Creature& c, int slot) { return {c.place[static_cast<size_t>(3 * slot)], c.place[static_cast<size_t>(3 * slot + 1)]}; }

}  // namespace

TEST(a_remembered_place_is_sensed_by_side_and_moves_with_the_body) {
    Config cfg = bare();
    World w(cfg);
    const uint64_t id = w.add_creature(doing(0.6f, false, false), {40, 80}, 0.0f, 1.0f);
    w.remember_place(id, place::kHome, {40, 90}, 1.0f);  // to the left (+y is left of a +x heading)
    auto b = w.inspect_brain(id);
    CHECK(b && b->inputs[in::kHomeLeft] > 0.9f && b->inputs[in::kHomeRight] < 0.1f);
    const float near0 = b->inputs[in::kHomeNear];
    CHECK(near0 > 0.4f && near0 < 0.6f);  // 10 units away: half
    CHECK(b->inputs[in::kMealPlaceNear] == 0.0f && b->inputs[in::kDangerNear] == 0.0f);
    w.run_ticks(300);
    const Creature* c = by_id(w, id);
    CHECK(c && c->pos.x > 60.0f);
    b = w.inspect_brain(id);
    // Now well behind on the left: all on the left ear, and further away.
    CHECK(b && b->inputs[in::kHomeLeft] > 0.9f * sal(*c, place::kHome) && b->inputs[in::kHomeRight] < 0.01f);
    CHECK(b->inputs[in::kHomeNear] < near0);
    // The spot stays where it was, give or take a little drift per unit walked.
    const float walked = c->pos.x - 40.0f;
    const Vec2 d = spot(*c, place::kHome) - Vec2{40, 90};
    CHECK(std::sqrt(d.len2()) <= cfg.place_drift * walked + 1e-3f);
    CHECK(std::sqrt(d.len2()) > 0.0f);
}

TEST(memories_fade_unless_refreshed) {
    Config cfg = bare();
    cfg.place_fade_days = 0.05f;
    World w(cfg);
    const uint64_t id = w.add_creature(doing(0.0f, false, false), {80, 80}, 0.0f, 1.0f);
    w.remember_place(id, place::kMeal, {90, 80}, 1.0f);
    w.run_ticks(static_cast<uint64_t>(cfg.place_fade_days * cfg.ticks_per_day()));
    const Creature* c = by_id(w, id);
    CHECK(c && std::fabs(sal(*c, place::kMeal) - std::exp(-1.0f)) < 0.02f);
    w.run_ticks(static_cast<uint64_t>(4 * cfg.place_fade_days * cfg.ticks_per_day()));
    c = by_id(w, id);
    CHECK(c && sal(*c, place::kMeal) == 0.0f);  // gone below the floor: forgotten
}

TEST(eating_resting_sheltered_and_pain_are_remembered_where_they_happen) {
    Config cfg = bare();
    World w(cfg);
    // A meal.
    const uint64_t eater = w.add_creature(doing(0.0f, false, true), {40, 40}, 0.0f, 0.5f);
    const float mouth = by_id(w, eater)->radius + 0.3f;
    w.add_food({40 + mouth, 40});
    w.run_ticks(2);
    const Creature* e = by_id(w, eater);
    CHECK(e && sal(*e, place::kMeal) >= 0.49f);
    CHECK(e && (spot(*e, place::kMeal) - e->pos).len2() < 0.01f);
    CHECK(e && sal(*e, place::kHome) == 0.0f && sal(*e, place::kDanger) == 0.0f);
    // Rest inside a ring of stones: home.
    const uint64_t rester = w.add_creature(doing(0.0f, false, false, true), {100, 100}, 0.0f, 1.0f);
    for (int k = 0; k < 8; ++k) w.add_object(obj::kStone, Vec2{100, 100} + Vec2::from_angle(k * 0.785398f) * 1.8f);
    w.run_ticks(5);
    const Creature* r = by_id(w, rester);
    CHECK(r && r->enclosure >= 0.4f);
    CHECK(r && sal(*r, place::kHome) >= 0.49f && (spot(*r, place::kHome) - r->pos).len2() < 0.25f);
    // Resting in the open is not home.
    const uint64_t idle = w.add_creature(doing(0.0f, false, false, true), {130, 40}, 0.0f, 1.0f);
    w.run_ticks(5);
    CHECK(sal(*by_id(w, idle), place::kHome) == 0.0f);
}

TEST(a_newborn_remembers_only_where_it_was_born) {
    Config cfg = bare();
    cfg.maturity_days = 0.01f;
    cfg.repro_energy_fraction = 0.3f;
    World w(cfg);
    Genome g = doing(0.0f, false, false);
    g.b_out[out::kReproduce] = 10.0f;
    const uint64_t mum = w.add_creature(g, {80, 80}, 0.0f, 1.0f);
    w.remember_place(mum, place::kMeal, {20, 20}, 1.0f);
    w.remember_place(mum, place::kDanger, {30, 30}, 1.0f);
    w.remember_place(mum, place::kHome, {40, 40}, 1.0f);
    w.run_ticks(static_cast<uint64_t>(cfg.maturity_days * cfg.ticks_per_day()) + 30);
    const Creature* kid = nullptr;
    for (const auto& c : w.creatures())
        if (c.parent_id == mum) kid = &c;
    CHECK(kid != nullptr);
    if (!kid) return;
    CHECK(sal(*kid, place::kMeal) == 0.0f && sal(*kid, place::kDanger) == 0.0f);
    CHECK(sal(*kid, place::kHome) > 0.5f && sal(*kid, place::kHome) <= cfg.place_birth_salience);
    CHECK((spot(*kid, place::kHome) - Vec2{40, 40}).len2() > 100.0f);   // not the mother's home
    CHECK((spot(*kid, place::kHome) - kid->pos).len2() < 4.0f);          // its own birthplace
}

TEST(place_memory_off_remembers_and_senses_nothing) {
    Config cfg = bare();
    cfg.place_memory = false;
    World w(cfg);
    const uint64_t id = w.add_creature(doing(0.0f, false, true), {40, 40}, 0.0f, 0.5f);
    w.remember_place(id, place::kHome, {40, 50}, 1.0f);
    w.add_food({40 + by_id(w, id)->radius + 0.3f, 40});
    w.run_ticks(2);
    CHECK(sal(*by_id(w, id), place::kMeal) == 0.0f);
    const auto b = w.inspect_brain(id);
    for (int i = in::kPlace0; i < in::kPlace0 + 3 * place::kSlots; ++i) CHECK(b->inputs[static_cast<size_t>(i)] == 0.0f);
}

namespace {
// A watcher (learns, does nothing) faces a relative 5 units ahead that holds
// a stone and eats a pellet every tick. Returns the watcher's learned push on
// grab (the bias link) and its seconds of watching.
std::pair<float, float> watch_a_tool_user(bool social) {
    Config cfg = bare();
    cfg.learning = true;
    cfg.social_learning = social;
    World w(cfg);
    Genome user = doing(0.0f, true, true);
    user.plasticity = 0.0f;  // the demonstrator does not learn or try things
    const uint64_t a = w.add_creature(user, {80, 80}, 0.0f, 0.5f);
    const float mouth = by_id(w, a)->radius + 0.3f;
    w.add_object(obj::kStone, {80 + mouth, 80});
    Genome watcher = doing(0.0f, false, false);
    const uint64_t v = w.add_creature(watcher, {75, 80}, 0.0f, 1.0f);
    w.run_ticks(3);
    CHECK(by_id(w, a)->held != 0);
    for (int t = 0; t < 300; ++t) {
        w.add_food({80 + mouth, 80});
        w.step();
    }
    const Creature* c = by_id(w, v);
    if (!c) return {0.0f, 0.0f};
    return {c->brain.dw_direct[static_cast<size_t>(out::kGrab * kInputs + in::kBias)], c->imitated};
}
}  // namespace

TEST(watching_kin_eat_with_a_tool_makes_grabbing_more_likely) {
    const auto on = watch_a_tool_user(true);
    const auto off = watch_a_tool_user(false);
    CHECK(on.second > 100.0f);       // half a second per meal watched
    CHECK(off.second == 0.0f);
    CHECK(on.first > off.first + 0.05f);
}

TEST(grab_exploration_does_not_drop_a_held_tool) {
    auto drops = [](float keep) {
        Config cfg = bare();
        cfg.learning = true;
        cfg.learn_explore = 2.0f;
        cfg.explore_while_holding = keep;
        World w(cfg);
        Genome g = doing(0.0f, false, false);
        g.b_out[out::kGrab] = 0.5f;  // wants to hold, but not by much
        const uint64_t id = w.add_creature(g, {80, 80}, 0.0f, 1.0f);
        w.add_object(obj::kStone, {80 + by_id(w, id)->radius + 0.3f, 80});
        int n = 0;
        bool had = false;
        for (int t = 0; t < 600; ++t) {
            w.step();
            const bool has = by_id(w, id)->held != 0;
            n += had && !has;
            had = has;
        }
        return n;
    };
    CHECK(drops(0.0f) == 0);
    CHECK(drops(1.0f) > 0);  // the pre-v21 behaviour: random tries let go
}

TEST(slow_neurons_keep_their_learning_traces_longer) {
    Config cfg;
    Genome g;
    g.leak[0] = 1.0f;                                    // instant
    g.leak[1] = 1.0f / (10.0f * cfg.ticks_per_second);   // a 10 s memory
    g.leak[2] = 1.0f / (600.0f * cfg.ticks_per_second);  // slower than the cap
    CHECK(trace_keep(g, 0, cfg) == cfg.learn_trace);
    CHECK(std::fabs(trace_keep(g, 1, cfg) - (1.0f - 1.0f / (10.0f * cfg.ticks_per_second))) < 1e-5f);
    CHECK(std::fabs(trace_keep(g, 2, cfg) - (1.0f - 1.0f / (cfg.trace_slowest_s * cfg.ticks_per_second))) < 1e-5f);
    cfg.trace_leak_match = 0.0f;
    CHECK(trace_keep(g, 1, cfg) == cfg.learn_trace);
}

TEST(a_v20_world_loads_as_v21_and_runs_deterministically) {
    const std::string path = std::string(VELDT_TEST_DATA) + "/world_v20.veldt";
    std::string err;
    auto a = World::load(path, &err);
    CHECK(a.has_value());
    if (!a) { std::printf("  %s\n", err.c_str()); return; }
    CHECK(a->config().seed == 77 && a->config().world_size == 160.0f);
    CHECK(a->config().place_memory && a->config().social_learning);  // v21 fields get their defaults
    CHECK(a->config().lifespan_days == 10.0f && a->config().maturity_days == 1.0f && a->config().tool_reward == 0.2f);
    CHECK(!a->creatures().empty() && !a->stats().empty());
    for (const auto& c : a->creatures()) {
        for (float v : c.place) CHECK(v == 0.0f);
        CHECK(c.imitated == 0.0f);
        CHECK(c.genome.w_in[static_cast<size_t>(in::kHomeLeft)] == 0.0f);
    }
    auto b = World::load(path);
    a->run_ticks(600);
    b->run_ticks(300);
    const std::string mid = (std::filesystem::temp_directory_path() / "veldt_v20_mid.veldt").string();
    CHECK(b->save(mid));
    auto c = World::load(mid);
    CHECK(c.has_value());
    if (c) {
        c->run_ticks(300);
        CHECK(c->hash() == a->hash());
    }
    std::remove(mid.c_str());
    // Something is remembered after a short while (meals at least).
    int known = 0;
    for (const auto& cr : a->creatures()) known += sal(cr, place::kMeal) > 0.0f;
    CHECK(known > 0);
}

TEST(a_world_with_memory_and_watching_is_the_same_on_one_thread_or_four) {
    Config cfg;
    cfg.seed = 4040;
    cfg.world_size = 160.0f;
    cfg.initial_creatures = 120;  // crowded, so kin watch kin
    World a(cfg), b(cfg);
    b.set_threads(4);
    for (int k = 0; k < 3; ++k) {
        a.run_ticks(200);
        b.run_ticks(200);
        CHECK(a.hash() == b.hash());
    }
}

// Pass 1 playtest fixes (still v21).

TEST(only_soft_limp_things_can_be_worn) {
    Config cfg = bare();
    World w(cfg);
    Genome g = doing(0.0f, false, false);
    g.b_out[out::kWear] = 10.0f;
    const uint64_t a = w.add_creature(g, {40, 40}, 0.0f, 1.0f);
    w.add_object(obj::kStone, {40, 40});
    w.add_object(obj::kBranch, {40.3f, 40});
    w.run_ticks(3);
    CHECK(by_id(w, a)->worn == 0);  // stones and branches slide off
    const uint64_t pelt = w.add_object(obj::kPelt, {40, 40.2f});
    w.run_ticks(3);
    CHECK(by_id(w, a)->worn == pelt);
    // A stone in the mouth stays there when wear comes on.
    Genome h = doing(0.0f, true, false);
    h.b_out[out::kWear] = 10.0f;
    const uint64_t b = w.add_creature(h, {100, 100}, 0.0f, 1.0f);
    const uint64_t stone = w.add_object(obj::kStone, {100 + by_id(w, b)->radius + 0.3f, 100});
    w.run_ticks(5);
    CHECK(by_id(w, b)->held == stone && by_id(w, b)->worn == 0);
}

TEST(loose_branches_rot_away_but_held_ones_do_not) {
    Config cfg = bare();
    cfg.renewable_wood = false;
    World w(cfg);
    const uint64_t lying = w.add_object(obj::kBranch, {40, 40});
    const uint64_t c = w.add_creature(doing(0.0f, true, false), {100, 100}, 0.0f, 1.0f);
    const uint64_t held = w.add_object(obj::kBranch, {100 + by_id(w, c)->radius + 0.4f, 100});
    w.run_ticks(5);
    CHECK(by_id(w, c)->held == held);
    w.run_ticks(static_cast<uint64_t>(0.5f * cfg.ticks_per_day()));
    float cond_lying = -1.0f, cond_held = -1.0f;
    for (const auto& o : w.objects()) {
        if (o.id == lying) cond_lying = o.condition;
        if (o.id == held) cond_held = o.condition;
    }
    CHECK(cond_lying > 0.95f && cond_lying < 0.995f);  // about 0.5 / 30 to 0.5 / 18 gone
    CHECK(cond_held == 1.0f);
}

TEST(a_narrow_sight_cone_sees_further_but_costs_no_less) {
    Config cfg = bare();
    World w(cfg);
    Genome base, narrow, wide;
    narrow.fov = 1.0f;
    wide.fov = 4.0f;
    CHECK(w.sight_range(narrow) > w.sight_range(base));
    CHECK(w.vision_upkeep(narrow) == w.vision_upkeep(base));
    CHECK(w.vision_upkeep(wide) > w.vision_upkeep(base));
}
