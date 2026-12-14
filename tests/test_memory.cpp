// Longer-horizon brains (save format v16): leaky multi-timescale hidden
// neurons, the learned value (TD) predictor, the evolvable sight cone, and
// loading v15 worlds and families.

#include <cmath>
#include <cstdio>
#include <filesystem>
#include <string>

#include "test.hpp"
#include "veldt/family.hpp"
#include "veldt/world.hpp"

using namespace veldt;

namespace {

Config bare() {
    Config cfg;
    cfg.initial_creatures = 0;
    cfg.initial_food = 0;
    cfg.min_creatures = 0;
    cfg.reseed = false;
    cfg.food_rate_start = cfg.food_rate_end = 0.0f;
    cfg.wolves_enabled = cfg.grazers_enabled = false;
    cfg.water = cfg.temperature = cfg.day_night = cfg.objects = cfg.terrain = false;
    cfg.fruit_trees = cfg.nut_trees = 0;
    cfg.fire = false;
    return cfg;
}

}  // namespace

TEST(a_slow_neuron_holds_a_memory_for_seconds_while_a_fast_one_follows_at_once) {
    const Config cfg;
    Genome g;  // no links yet
    g.add_node(kHiddenId0, 0.0f, 1.0f);              // instant
    g.add_node(kHiddenId0 + 1, 0.0f, 1.0f / 900.0f); // about 30 s at 30 Hz
    const int cue = in::kFoodSector0;
    g.set_link(input_id(cue), kHiddenId0, 3.0f);
    g.set_link(input_id(cue), kHiddenId0 + 1, 3.0f);
    CHECK(std::fabs(g.memory_s(1, cfg.ticks_per_second) - 30.0f) < 0.01f);
    Brain b;
    std::array<float, kInputs> x{};
    x[cue] = 1.0f;
    b.step(g, x);
    CHECK(b.h[0] > 0.99f);   // the fast neuron answers on the first tick
    CHECK(b.h[1] < 0.01f);   // the slow one has barely begun
    for (int t = 0; t < 900; ++t) b.step(g, x);  // 30 s of cue
    CHECK(b.h[1] > 0.55f);
    x[cue] = 0.0f;
    b.step(g, x);
    CHECK(std::fabs(b.h[0]) < 1e-6f);  // the fast one forgets at once
    for (int t = 0; t < 299; ++t) b.step(g, x);  // 10 s after the cue went away
    CHECK(b.h[1] > 0.4f);              // the slow one still remembers it
    CHECK(std::fabs(b.h[0]) < 1e-6f);
}

TEST(leak_one_is_an_instant_neuron_and_new_neurons_mix_time_constants) {
    Rng rng(5);
    Config cfg;
    cfg.founder_hidden = 40;
    cfg.founder_links_min = cfg.founder_links_max = 200;
    uint32_t next = kHiddenId0;
    const Genome g = Genome::random(rng, cfg, next);
    int fast = 0, slow = 0;
    for (int j = 0; j < g.hidden; ++j) {
        const float m = g.memory_s(j, 30.0f);
        CHECK(g.nodes[j].leak > 0.0f && g.nodes[j].leak <= 1.0f);
        fast += m < 0.2f;
        slow += m > 0.9f;  // slow ones are log-spread from 1 s up
    }
    CHECK(fast >= 20 && slow >= 2);  // mostly instant, a few memories
    // Leak 1 gives exactly tanh of the input.
    Genome one;
    one.add_node(kHiddenId0, 0.3f, 1.0f);
    one.set_link(input_id(2), kHiddenId0, 0.5f);
    one.set_link(input_id(7), kHiddenId0, -1.5f);
    Brain b;
    std::array<float, kInputs> x{};
    for (int i = 0; i < kUsedInputs; ++i) x[i] = std::sin(static_cast<float>(i));
    b.step(one, x);
    float a = 0.3f;
    a += 0.5f * x[2];
    a += -1.5f * x[7];
    CHECK(std::fabs(b.h[0] - std::tanh(a)) < 1e-6f);
    // Mutation keeps leaks in range.
    Genome m = g;
    for (int k = 0; k < 300; ++k) m = m.mutated(rng, cfg, next);
    for (int j = 0; j < m.hidden; ++j)
        CHECK(m.nodes[j].leak >= 1.0f / (cfg.leak_slowest_s * cfg.ticks_per_second) - 1e-7f && m.nodes[j].leak <= 1.0f);
}

TEST(the_value_predictor_learns_to_expect_a_delayed_reward_and_stays_bounded) {
    Config cfg;
    Genome g;  // silent brain: the value reads the senses directly
    g.hidden = 1;
    Brain b;
    const int cue = in::kFoodSector0;
    float first_reward_delta = 0.0f, last_reward_delta = 0.0f, last_cue_delta = 0.0f, cue_value = 0.0f, bg_value = 0.0f;
    for (int ep = 0; ep < 300; ++ep) {
        std::array<float, kInputs> x{};
        x[in::kBias] = 1.0f;
        for (int t = 0; t < 120; ++t) {
            // A cue (a light) comes on at t 30 and stays until food arrives
            // a second later; then 2.5 quiet seconds.
            x[cue] = (t >= 30 && t < 61) ? 1.0f : 0.0f;
            b.step(g, x);
            b.learn(g, 1.0f, cfg);
            if (t == 29) bg_value = b.value(g);
            if (t == 30) { last_cue_delta = b.delta; cue_value = b.value(g); }
            if (t == 61) {  // the food was felt during the last tick
                if (ep == 0) first_reward_delta = b.delta;
                last_reward_delta = b.delta;
            }
            if (t == 60) b.feel(1.0f);
        }
    }
    CHECK(first_reward_delta > 0.9f);              // at first the food is a full surprise
    CHECK(last_reward_delta < 0.5f * first_reward_delta);  // later it is expected
    CHECK(last_cue_delta > 0.3f);                  // and the surprise moved to the cue
    // The cue now promises the food on top of the usual (the food comes
    // back every 4 s, so even the quiet background is worth something).
    CHECK(cue_value > bg_value + 0.3f && cue_value < cfg.value_max);
    // Even absurd rewards never blow up or go NaN.
    for (int t = 0; t < 2000; ++t) {
        std::array<float, kInputs> x{};
        x[in::kBias] = 1.0f;
        x[cue] = (t % 7) ? 1.0f : -1.0f;
        b.step(g, x);
        b.feel(t % 3 ? 1e6f : -1e6f);
        b.learn(g, 1.0f, cfg);
        CHECK(std::isfinite(b.delta) && std::isfinite(b.v_prev));
        CHECK(std::fabs(b.v_prev) <= cfg.value_max);
    }
    for (float w : b.v_w) CHECK(std::isfinite(w) && std::fabs(w) <= cfg.value_w_max);
}

TEST(the_sight_cone_gene_trades_width_for_range_and_upkeep) {
    const Config cfg = bare();
    auto seen = [&](float fov, Vec2 food, int sector) {
        World w(cfg);
        Genome g;
        g.hidden = 1;
        g.vision = 14.0f;
        g.fov = fov;
        const uint64_t id = w.add_creature(g, {80, 80}, 0.0f, 0.8f);
        w.add_food(food);
        const auto snap = w.inspect_brain(id);
        return snap ? snap->inputs[in::kFoodSector0 + sector] : -1.0f;
    };
    // Off to the side at 1.6 rad: outside a 2.4 rad cone, inside a 4 rad one.
    const Vec2 side{80.0f + 5.0f * std::cos(1.6f), 80.0f + 5.0f * std::sin(1.6f)};
    float narrow_side = 0.0f, wide_side = 0.0f;
    for (int s = 0; s < kSectors; ++s) { narrow_side += seen(2.4f, side, s); wide_side += seen(4.0f, side, s); }
    CHECK(narrow_side == 0.0f);
    CHECK(wide_side > 0.5f);
    // Straight ahead at 13 units: the default cone sees it (range 14), the
    // wide one (range 12.3) does not; at 16 only a narrow 1 rad cone does.
    CHECK(seen(2.4f, {93, 80}, 2) > 0.0f);
    CHECK(seen(4.0f, {93, 80}, 2) == 0.0f);
    CHECK(seen(2.4f, {96, 80}, 2) == 0.0f);
    CHECK(seen(1.0f, {96, 80}, 2) > 0.0f);
    // Upkeep grows with the cone; at the base cone it is the old cost.
    World w(cfg);
    Genome g;
    g.vision = 14.0f;
    g.fov = cfg.fov_base;
    CHECK(std::fabs(w.vision_upkeep(g) - cfg.vision_cost * 14.0f) < 1e-6f);
    CHECK(std::fabs(w.sight_range(g) - 14.0f) < 1e-5f);
    const float base = w.vision_upkeep(g);
    g.fov = 4.0f;
    CHECK(w.vision_upkeep(g) > base * 1.1f);
    g.fov = 1.0f;
    CHECK(w.vision_upkeep(g) == base);  // narrower is no cheaper since v21
}
