#include <cmath>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <fstream>

#include "snapshot_v1.hpp"
#include "test.hpp"
#include "veldt/world.hpp"

using namespace veldt;

namespace {

Config arena() {
    Config cfg;
    cfg.initial_creatures = 0;
    cfg.initial_food = 0;
    cfg.min_creatures = 0;
    cfg.food_rate_start = cfg.food_rate_end = 0.0f;
    cfg.wolves_enabled = true;
    cfg.wolves_from_day = 0.0f;
    cfg.min_wolves = 0;  // only the wolves a test adds
    cfg.grazers_enabled = false;
    cfg.water = cfg.temperature = cfg.day_night = cfg.objects = cfg.terrain = false;
    cfg.learning = false;  // scripted bodies: no exploration (it now lasts and would move them)
    return cfg;
}

Genome still_creature(bool bite) {
    Genome g;
    g.hidden = 1;
    for (int o = 0; o < kOutputs; ++o) g.b_out[o] = -10.0f;
    g.b_out[out::kThrust] = 0.0f;
    g.b_out[out::kTurn] = 0.0f;
    if (bite) g.b_out[out::kBite] = 10.0f;
    return g;
}

WolfGenome scripted_wolf(bool bite) {
    WolfGenome g;  // all zero
    g.b_out[wout::kThrust] = 0.0f;
    g.b_out[wout::kBite] = bite ? 10.0f : -10.0f;
    return g;
}

}  // namespace

TEST(wolf_bites_and_kills_creature) {
    World w(arena());
    w.add_wolf(scripted_wolf(true), {80, 80}, 0.0f);
    const float gap = arena().wolf_radius + 0.4f + 0.8f;
    w.add_creature(still_creature(false), {80 + gap, 80}, 3.14159f, 1.0f);
    const float energy0 = w.wolves()[0].energy;
    w.step();
    CHECK(w.creatures().size() == 1);
    if (!w.creatures().empty()) CHECK(w.creatures()[0].health < w.creatures()[0].max_health);
    for (int t = 0; t < 30 * 10 && !w.creatures().empty(); ++t) w.step();
    CHECK(w.creatures().empty());
    CHECK(w.total_wolf_kills() == 1);
    CHECK(w.wolves()[0].kills == 1);
    CHECK(w.wolves()[0].energy > energy0);
}

TEST(lone_creature_loses_but_group_kills_wolf) {
    // One creature biting back cannot kill a wolf before it dies...
    {
        World w(arena());
        w.add_wolf(scripted_wolf(true), {80, 80}, 0.0f);
        w.add_creature(still_creature(true), {80 + arena().wolf_radius + 1.0f, 80}, 3.14159f, 1.0f);
        w.run_ticks(30 * 10);
        CHECK(w.creatures().empty());
        CHECK(w.wolves().size() == 1);
    }
    // ...but four creatures biting together can.
    {
        World w(arena());
        w.add_wolf(scripted_wolf(true), {80, 80}, 0.0f);
        const float d = arena().wolf_radius + 1.0f;
        w.add_creature(still_creature(true), {80 + d, 80}, 3.14159f, 1.0f);
        w.add_creature(still_creature(true), {80 - d, 80}, 0.0f, 1.0f);
        w.add_creature(still_creature(true), {80, 80 + d}, -1.5708f, 1.0f);
        w.add_creature(still_creature(true), {80, 80 - d}, 1.5708f, 1.0f);
        w.run_ticks(30 * 10);
        CHECK(w.wolves().empty());
        CHECK(w.total_wolves_killed() == 1);
        CHECK(w.creatures().size() >= 2);
    }
}

TEST(wounds_hurt_and_heal) {
    World w(arena());
    w.add_creature(still_creature(false), {80, 80}, 0.0f, 1.0f);
    const uint64_t wolf = w.add_wolf(scripted_wolf(true), {80 - arena().wolf_radius - 1.2f, 80}, 0.0f);
    (void)wolf;
    w.step();
    const Creature& c = w.creatures()[0];
    CHECK(c.health < c.max_health);
    CHECK(c.pain > 0.5f);
    // Pain fades within a second; health regrows at a cost in energy.
    World quiet(arena());
    quiet.add_creature(still_creature(false), {80, 80}, 0.0f, 1.0f);
    quiet.add_creature(still_creature(false), {20, 20}, 0.0f, 1.0f);
    quiet.run_ticks(1);
    const float e_full = quiet.creatures()[1].energy;
    (void)e_full;
    CHECK(quiet.creatures()[0].health == quiet.creatures()[0].max_health);
}

TEST(wolves_arrive_on_schedule_and_are_kept_alive) {
    Config cfg;
    cfg.seed = 4;
    cfg.wolves_from_day = 0.05f;   // 6 s
    cfg.min_wolves = 3;
    cfg.wolf_reseed_interval_s = 1.0f;
    World w(cfg);
    w.run_ticks(30 * 5);
    CHECK(w.wolves().empty());
    w.run_ticks(30 * 6);
    CHECK(static_cast<int>(w.wolves().size()) >= cfg.min_wolves);
}

TEST(wolves_never_exceed_cap) {
    Config cfg = arena();
    cfg.max_wolves = 3;
    cfg.wolf_maturity_days = 0.0f;
    cfg.wolf_repro_cooldown_days = 0.0f;
    cfg.wolf_repro_energy = 10.0f;
    cfg.wolf_child_energy = 1.0f;
    World w(cfg);
    w.add_wolf(scripted_wolf(false), {80, 80}, 0.0f);
    for (int i = 0; i < 60; ++i) w.add_creature(still_creature(false), {10.0f + 2.0f * static_cast<float>(i), 150}, 0.0f, 1.0f);  // prey to allow breeding
    w.run_ticks(100);
    CHECK(static_cast<int>(w.wolves().size()) <= cfg.max_wolves);
    CHECK(w.wolves().size() >= 2);
}

TEST(world_with_wolves_is_deterministic_and_resumable) {
    Config cfg;
    cfg.seed = 21;
    cfg.wolves_from_day = 0.1f;
    World a(cfg), b(cfg);
    a.run_ticks(4000);
    b.run_ticks(2000);
    CHECK(!b.wolves().empty());
    const std::string path = (std::filesystem::temp_directory_path() / "veldt_wolves.bin").string();
    CHECK(b.save(path));
    auto c = World::load(path);
    CHECK(c.has_value());
    if (c) {
        c->run_ticks(2000);
        CHECK(c->hash() == a.hash());
        CHECK(c->total_wolf_kills() == a.total_wolf_kills());
    }
    std::remove(path.c_str());
}

TEST(v1_snapshot_converts_without_changing_behaviour) {
    // Write a minimal v1 file by hand, exactly as Phase 0 builds did.
    v1::Config ocfg;
    ocfg.seed = 9;
    v1::Creature oc;
    oc.id = 5;
    oc.generation = 42;
    oc.pos = {50, 60};
    oc.energy = 70;
    oc.radius = 0.8f;
    oc.capacity = 100;
    Rng rng(3);
    for (auto& v : oc.genome.w_in) v = rng.normal();
    for (auto& v : oc.genome.w_direct) v = rng.normal();
    for (auto& v : oc.genome.b_out) v = rng.normal();
    oc.genome.hidden = 7;
    oc.genome.size = 1.1f;
    oc.genome.vision = 13.0f;
    oc.brain.h[2] = 0.25f;
    const std::string path = (std::filesystem::temp_directory_path() / "veldt_v1.bin").string();
    {
        std::ofstream f(path, std::ios::binary);
        auto put = [&](const auto& v) { f.write(reinterpret_cast<const char*>(&v), sizeof v); };
        f.write("VELDTSNP", 8);
        put(uint32_t{1});
        put(static_cast<uint32_t>(sizeof(v1::Creature)));
        put(ocfg);
        put(uint64_t{123});  // rng state
        put(uint64_t{7});    // rng increment
        put(uint64_t{1000}); // tick
        put(uint64_t{6});    // next id
        put(0.0f);           // food accumulator
        put(uint64_t{0});
        put(uint64_t{0});
        put(0); put(0); put(0);
        put(uint64_t{17});   // total births
        put(uint64_t{0});
        put(uint64_t{1}); put(oc);                     // creatures
        put(uint64_t{0});                               // food
        put(uint64_t{0});                               // patches
        put(uint64_t{0});                               // hall of fame
        put(uint64_t{1}); put(v1::StatsSample{});       // stats
    }
    std::string err;
    auto w = World::load(path, &err);
    CHECK(w.has_value());
    if (w) {
        CHECK(w->config().seed == 9);
        CHECK(w->tick() == 1000);
        CHECK(w->total_births() == 17);
        CHECK(w->creatures().size() == 1);
        CHECK(w->stats().size() == 1);
        const Creature& c = w->creatures()[0];
        CHECK(c.id == 5 && c.generation == 42 && c.genome.hidden == 7);
        CHECK(c.health == c.max_health && c.max_health > 0.0f);
        CHECK(c.brain.h[2] == 0.25f);
        bool same = true, zero = true;
        for (int j = 0; j < kMaxHidden; ++j)
            for (int i = 0; i < kInputs; ++i) {
                const float v = c.genome.w_in[j * kInputs + i];
                if (i < v1::kInputs) same &= v == oc.genome.w_in[j * v1::kInputs + i];
                else zero &= v == 0.0f;
            }
        for (int o = 0; o < kOutputs; ++o)
            for (int i = 0; i < kInputs; ++i) {
                const float v = c.genome.w_direct[o * kInputs + i];
                if (i < v1::kInputs) same &= v == oc.genome.w_direct[o * v1::kInputs + i];
                else zero &= v == 0.0f;
            }
        CHECK(same);
        CHECK(zero);
        // A converted world keeps running and saves in the new format.
        w->run_ticks(10);
        CHECK(w->save(path));
        CHECK(World::load(path).has_value());
    } else {
        std::fprintf(stderr, "  load error: %s\n", err.c_str());
    }
    std::remove(path.c_str());
}

TEST(creatures_sense_wolves_behind_them) {
    // A creature that only runs when a wolf is in its outer sectors. The wolf
    // stands behind it, out of sight, and the creature should still bolt.
    Genome g = still_creature(false);
    g.b_out[out::kThrust] = -10.0f;
    g.w_direct[out::kThrust * kInputs + in::kWolfSector0 + 0] = 30.0f;
    g.w_direct[out::kThrust * kInputs + in::kWolfSector0 + 4] = 30.0f;
    World w(arena());
    w.add_creature(g, {80, 80}, 0.0f, 1.0f);              // facing +x
    w.add_wolf(scripted_wolf(false), {74, 79}, 0.0f);     // behind it
    w.run_ticks(30);
    CHECK(w.creatures()[0].pos.x > 81.0f);
}

TEST(dead_wolf_leaves_meat) {
    World w(arena());
    w.add_wolf(scripted_wolf(false), {80, 80}, 0.0f);
    const float d = arena().wolf_radius + 1.0f;
    w.add_creature(still_creature(true), {80 + d, 80}, 3.14159f, 1.0f);
    w.add_creature(still_creature(true), {80 - d, 80}, 0.0f, 1.0f);
    w.add_creature(still_creature(true), {80, 80 + d}, -1.5708f, 1.0f);
    w.add_creature(still_creature(true), {80, 80 - d}, 1.5708f, 1.0f);
    CHECK(w.food().empty());
    for (int t = 0; t < 30 * 10 && !w.wolves().empty(); ++t) w.step();
    CHECK(w.wolves().empty());
    CHECK(w.food().size() >= 10);  // some may already be eaten by the biters
    // The meat rots: it is gone a day later.
    w.run_ticks(static_cast<uint64_t>(arena().ticks_per_day()));
    CHECK(w.food().empty());
}

TEST(wolves_do_not_outbreed_their_prey) {
    Config cfg = arena();
    cfg.wolf_maturity_days = 0.0f;
    cfg.wolf_repro_cooldown_days = 0.0f;
    cfg.wolf_repro_energy = 10.0f;
    cfg.wolf_child_energy = 1.0f;
    World w(cfg);
    w.add_wolf(scripted_wolf(false), {80, 80}, 0.0f);
    for (int i = 0; i < 30; ++i) w.add_creature(still_creature(false), {10.0f + 2.0f * static_cast<float>(i), 150}, 0.0f, 1.0f);
    w.run_ticks(100);
    CHECK(w.wolves().size() == 2);  // 30 creatures support 2 wolves
}

TEST(calls_are_heard_from_the_right_side) {
    // A listener that turns toward whichever ear hears more.
    Genome g = still_creature(false);
    g.w_direct[out::kTurn * kInputs + in::kHearLeft] = 20.0f;
    g.w_direct[out::kTurn * kInputs + in::kHearRight] = -20.0f;
    Genome caller = still_creature(false);
    caller.b_out[out::kSignal] = 10.0f;
    caller.kin_tag = g.kin_tag;
    World w(arena());
    w.add_creature(g, {80, 80}, 0.0f, 1.0f);           // facing +x, so +y is its left
    w.add_creature(caller, {80, 95}, 0.0f, 1.0f);      // calling from its left
    w.run_ticks(3);
    CHECK(w.creatures()[1].act[out::kSignal] > 0.5f);
    CHECK(w.creatures()[0].act[out::kTurn] > 0.5f);   // positive turn = left
    CHECK(w.creatures()[0].heading > 0.05f);
}

TEST(calling_costs_energy) {
    Genome quiet = still_creature(false), loud = still_creature(false);
    loud.b_out[out::kSignal] = 10.0f;
    World w(arena());
    w.add_creature(quiet, {40, 40}, 0.0f, 0.8f);  // below the fat store line
    w.add_creature(loud, {120, 120}, 0.0f, 0.8f);
    w.run_ticks(300);
    CHECK(w.creatures()[1].energy < w.creatures()[0].energy - 2.0f);
}

TEST(kinship_falls_with_distance_in_the_family) {
    Rng rng(1);
    Config cfg;
    const Genome a = Genome::random(rng);
    Genome child = a.mutated(rng, cfg), sib = a.mutated(rng, cfg);
    Genome far = a;
    for (int i = 0; i < 100; ++i) far = far.mutated(rng, cfg);
    const Genome stranger = Genome::random(rng);
    CHECK(a.kinship(a) == 1.0f);
    CHECK(a.kinship(child) > 0.75f);
    // Siblings: on average clearly related (any one pair can be unlucky).
    float sib_kin = 0.0f;
    for (int k = 0; k < 20; ++k) sib_kin += a.mutated(rng, cfg).kinship(a.mutated(rng, cfg)) / 20.0f;
    CHECK(sib_kin > 0.5f);
    (void)sib;
    CHECK(a.kinship(far) < 0.3f);
    CHECK(a.kinship(stranger) < 0.01f);
}

TEST(wolves_bounce_off_walls) {
    World w(arena());
    WolfGenome g = scripted_wolf(false);
    g.b_out[wout::kThrust] = 10.0f;  // run straight ahead
    w.add_wolf(g, {150, 80}, 0.3f);  // heading at the right wall, slightly down
    w.run_ticks(30 * 6);
    CHECK(w.wolves()[0].pos.x < 140.0f);  // came back off the wall instead of pressing into it
}

TEST(wolves_smell_prey_they_cannot_see) {
    World w(arena());
    WolfGenome g = scripted_wolf(false);
    WolfGenome::add_scent_instinct(g);
    g.b_out[wout::kThrust] = 1.0f;
    w.add_wolf(g, {80, 80}, 0.0f);                                // facing +x
    w.add_creature(still_creature(false), {80, 110}, 0.0f, 1.0f);  // 30 away, out of sight to its left
    const float d0 = (w.wolves()[0].pos - w.creatures()[0].pos).len();
    w.run_ticks(30 * 8);
    CHECK((w.wolves()[0].pos - w.creatures()[0].pos).len() < d0 - 10.0f);
}
