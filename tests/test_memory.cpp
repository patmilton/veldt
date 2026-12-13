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
    Genome g;  // all weights zero
    g.hidden = 2;
    g.leak[0] = 1.0f;            // instant
    g.leak[1] = 1.0f / 900.0f;   // about 30 s at 30 Hz
    const int cue = in::kFoodSector0;
    g.w_in[0 * kInputs + cue] = 3.0f;
    g.w_in[1 * kInputs + cue] = 3.0f;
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

TEST(leak_one_is_the_old_instant_neuron_and_random_brains_mix_time_constants) {
    Rng rng(5);
    const Genome g = Genome::random(rng, 12);
    int fast = 0, slow = 0;
    for (int j = 0; j < 12; ++j) {
        const float m = g.memory_s(j, 30.0f);
        CHECK(g.leak[j] > 0.0f && g.leak[j] <= 1.0f);
        fast += m < 0.2f;
        slow += m > 0.9f;  // slow ones are log-spread from 1 s up
    }
    CHECK(fast >= 2 && slow >= 2);  // the first neurons alone already hold both kinds
    // Leak 1 gives exactly tanh of the input, as before v16.
    Genome one = g;
    one.leak = Genome::filled_leak();
    Brain b;
    std::array<float, kInputs> x{};
    for (int i = 0; i < kUsedInputs; ++i) x[i] = std::sin(static_cast<float>(i));
    b.step(one, x);
    float a = one.b_hidden[0];
    for (int i = 0; i < kUsedInputs; ++i) a += one.w_in[i] * x[i];
    CHECK(b.h[0] == std::tanh(a));
    // Mutation keeps leaks in range.
    Config cfg;
    Genome m = g;
    for (int k = 0; k < 300; ++k) m = m.mutated(rng, cfg);
    for (float l : m.leak) CHECK(l >= 1.0f / (cfg.leak_slowest_s * cfg.ticks_per_second) - 1e-7f && l <= 1.0f);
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

TEST(a_v15_world_loads_as_v16_and_runs_deterministically) {
    const std::string path = std::string(VELDT_TEST_DATA) + "/world_v15.veldt";
    std::string err;
    auto a = World::load(path, &err);
    CHECK(a.has_value());
    if (!a) { std::printf("  %s\n", err.c_str()); return; }
    CHECK(a->config().seed == 77 && a->config().initial_creatures == 24);
    CHECK(a->config().bite_cost == 0.30f);  // migrated from the old 0.55 default
    CHECK(a->config().value_gamma == Config{}.value_gamma && a->config().fov_max == Config{}.fov_max);
    CHECK(!a->stats().empty() && a->stats().back().population > 0 && a->stats().back().mean_fov == 0.0f);
    CHECK(!a->creatures().empty());
    bool old_brains = true;
    for (const auto& c : a->creatures()) {
        old_brains &= c.genome.fov == a->config().fov && c.genome.hidden <= 24;
        for (float l : c.genome.leak) old_brains &= l == 1.0f;
        for (float v : c.brain.v_w) old_brains &= v == 0.0f;
    }
    CHECK(old_brains);  // converted genomes keep instant neurons and the old cone
    for (const auto& sp : a->species()) CHECK(sp.rep.fov == a->config().fov);
    auto b = World::load(path);
    a->run_ticks(600);
    b->run_ticks(300);
    const std::string mid = (std::filesystem::temp_directory_path() / "veldt_v15_mid.veldt").string();
    CHECK(b->save(mid));
    auto c = World::load(mid);
    CHECK(c.has_value());
    if (c) {
        c->run_ticks(300);
        CHECK(c->hash() == a->hash());
        CHECK(c->stats().back().mean_fov > 0.0f);
    }
    std::remove(mid.c_str());
}

TEST(a_v15_family_file_loads_with_converted_genomes) {
    std::string err;
    const auto f = load_family(std::string(VELDT_TEST_DATA) + "/family_v15.vfam", &err);
    CHECK(f.has_value());
    if (!f) { std::printf("  %s\n", err.c_str()); return; }
    CHECK(f->name == "v15 fixture" && f->genomes.size() == 3);
    for (const auto& g : f->genomes) {
        CHECK(g.hidden >= 1 && g.hidden <= 24 && g.fov == Config{}.fov && g.leak[0] == 1.0f);
        CHECK(g.size > 0.4f && g.size < 2.1f && g.vision >= 6.0f && g.vision <= 24.0f);
    }
    // Founding a world from them runs.
    Config cfg;
    cfg.initial_creatures = 6;
    World w = World::founded(cfg, {f->genomes}, {f->name});
    w.run_ticks(60);
    CHECK(!w.creatures().empty());
}
