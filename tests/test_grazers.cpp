#include <cmath>
#include <cstdio>
#include <filesystem>

#include "test.hpp"
#include "veldt/world.hpp"

using namespace veldt;

namespace {

Config field() {
    Config cfg;
    cfg.initial_creatures = 0;
    cfg.initial_food = 0;
    cfg.min_creatures = 0;
    cfg.food_rate_start = cfg.food_rate_end = 0.0f;
    cfg.wolves_enabled = false;
    cfg.min_grazers = 0;
    cfg.seasons = false;
    cfg.water = cfg.temperature = cfg.day_night = cfg.objects = cfg.terrain = false;
    return cfg;
}

WolfGenome still() {
    WolfGenome g;
    g.b_out[wout::kThrust] = 0.0f;
    return g;
}

}  // namespace

TEST(grazers_eat_food_they_touch) {
    World w(field());
    w.add_grazer(still(), {80, 80}, 0.0f);
    w.add_food({80 + field().grazer_radius + 0.1f, 80});
    const float e0 = w.grazers()[0].energy;
    w.step();
    CHECK(w.food().empty());
    CHECK(w.grazers()[0].energy > e0);
}

TEST(grazer_instinct_heads_for_food_and_flees_wolves) {
    Rng rng(3);
    Config cfg = field();
    cfg.wolves_enabled = true;
    cfg.wolves_from_day = 0.0f;
    cfg.min_wolves = 0;
    World w(cfg);
    w.add_grazer(grazer_instinct(rng), {80, 80}, 0.0f);   // facing +x
    WolfGenome wolf;                                       // a wolf that stands still
    w.add_wolf(wolf, {88, 80}, 3.14159f);                  // right in front
    w.run_ticks(30 * 3);
    CHECK(w.grazers()[0].pos.x < 80.0f || std::fabs(w.grazers()[0].pos.y - 80.0f) > 4.0f);
    CHECK((w.grazers()[0].pos - Vec2{88, 80}).len() > 8.0f);
}

TEST(creatures_can_hunt_grazers_for_meat) {
    World w(field());
    Genome biter;
    biter.hidden = 1;
    for (int o = 0; o < kOutputs; ++o) biter.b_out[o] = -10.0f;
    biter.b_out[out::kThrust] = 0.0f;
    biter.b_out[out::kTurn] = 0.0f;
    biter.b_out[out::kBite] = 10.0f;
    w.add_creature(biter, {80, 80}, 0.0f, 1.0f);
    w.add_grazer(still(), {80 + 0.8f + 0.9f, 80}, 0.0f);
    for (int t = 0; t < 30 * 5 && !w.grazers().empty(); ++t) w.step();
    CHECK(w.grazers().empty());
    CHECK(w.total_grazers_hunted() == 1);
    CHECK(w.food().size() >= 3);  // meat, minus whatever the biter already ate
}

TEST(wolves_catch_grazers) {
    Config cfg = field();
    cfg.wolves_enabled = true;
    cfg.wolves_from_day = 0.0f;
    cfg.min_wolves = 0;
    World w(cfg);
    WolfGenome wolf;
    wolf.b_out[wout::kBite] = 10.0f;
    w.add_wolf(wolf, {80, 80}, 0.0f);
    w.add_grazer(still(), {80 + cfg.wolf_radius + 0.9f, 80}, 0.0f);
    w.run_ticks(30 * 3);
    CHECK(w.grazers().empty());
    CHECK(w.total_grazers_caught() == 1);
    CHECK(w.wolves()[0].kills == 1);
}

TEST(grazers_arrive_and_stay_within_bounds) {
    Config cfg;
    cfg.seed = 8;
    cfg.world_size = 160.0f;
    cfg.min_grazers = 8;
    cfg.max_grazers = 12;
    cfg.grazers_from_day = 0.05f;
    World w(cfg);
    w.run_ticks(30 * 3);
    CHECK(w.grazers().empty());
    w.run_ticks(30 * 30);
    CHECK(static_cast<int>(w.grazers().size()) >= cfg.min_grazers);
    w.run_ticks(static_cast<uint64_t>(cfg.ticks_per_day() * 2));
    CHECK(static_cast<int>(w.grazers().size()) <= cfg.max_grazers);
}

TEST(world_with_grazers_resumes_exactly) {
    Config cfg;
    cfg.seed = 12;
    cfg.grazers_from_day = 0.05f;
    cfg.wolves_from_day = 0.1f;
    World a(cfg), b(cfg);
    a.run_ticks(6000);
    b.run_ticks(3000);
    CHECK(!b.grazers().empty());
    const std::string path = (std::filesystem::temp_directory_path() / "veldt_grazers.bin").string();
    CHECK(b.save(path));
    auto c = World::load(path);
    CHECK(c.has_value());
    if (c) {
        c->run_ticks(3000);
        CHECK(c->hash() == a.hash());
        CHECK(c->grazers().size() == a.grazers().size());
    }
    std::remove(path.c_str());
}
