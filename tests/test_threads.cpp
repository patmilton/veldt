// Multi-core think (World::set_threads): the same world, bit for bit, on one
// thread or several.

#include <cstdio>
#include <filesystem>
#include <string>

#include "test.hpp"
#include "veldt/world.hpp"

using namespace veldt;

namespace {

// A busy young world: 150 creatures learning, wolves from the start, fire,
// shelter, sound through obstacles, and stone piles and rings among them.
Config busy_config() {
    Config cfg;
    cfg.seed = 1008;
    cfg.wolves_from_day = 0.0f;
    cfg.learning = true;
    cfg.fire = true;
    cfg.shelter = true;
    cfg.occlusion = true;
    return cfg;
}

void add_piles(World& w) {
    for (int k = 0; k < 6; ++k) {
        const Vec2 c{40.0f + 30.0f * static_cast<float>(k), 60.0f + 15.0f * static_cast<float>(k % 3)};
        for (int i = 0; i < 8; ++i) {
            const float a = 0.785398f * static_cast<float>(i);
            w.add_object(i % 3 == 2 ? obj::kBranch : obj::kStone, c + Vec2::from_angle(a) * 1.15f);
        }
    }
}

World busy_world(int threads) {
    World w(busy_config());
    add_piles(w);
    w.ignite({100.0f, 100.0f});
    w.ignite({160.0f, 40.0f});
    w.set_threads(threads);
    return w;
}

}  // namespace

TEST(multicore_think_gives_the_same_world_as_one_thread) {
    World a = busy_world(1);
    World b = busy_world(4);
    CHECK(a.creatures().size() >= 16);
    CHECK(a.hash() == b.hash());
    bool wolves = false, fire = false, learning = false, calls = false;
    for (int t = 0; t < 360; ++t) {
        a.step();
        b.step();
        if (t % 30 == 29) CHECK(a.hash() == b.hash());
        wolves = wolves || !a.wolves().empty();
        for (float f : a.flame_grid()) fire = fire || f > 0.0f;
        for (const auto& c : a.creatures()) {
            learning = learning || c.genome.plasticity > 0.0f;
            calls = calls || c.act[out::kSignal] > 0.5f;
        }
    }
    CHECK(a.hash() == b.hash());
    CHECK(a.tick() == 360);
    CHECK(wolves);
    CHECK(fire);
    CHECK(learning);
    CHECK(calls);
}

TEST(multicore_think_matches_on_odd_thread_counts_and_a_saved_world) {
    const std::string path = std::string(VELDT_TEST_DATA) + "/world_v18.veldt";
    auto a = World::load(path);
    auto b = World::load(path);
    CHECK(a.has_value() && b.has_value());
    if (!a || !b) return;
    CHECK(a->creatures().size() >= 16);
    b->set_threads(3);
    for (int t = 0; t < 300; ++t) {
        a->step();
        b->step();
    }
    CHECK(a->hash() == b->hash());
}

TEST(multicore_world_saves_and_resumes_like_a_single_core_one) {
    World a = busy_world(4);
    a.run_ticks(150);
    const auto path = (std::filesystem::temp_directory_path() / "veldt_threads_test.veldt").string();
    CHECK(a.save(path));
    auto b = World::load(path);
    std::filesystem::remove(path);
    CHECK(b.has_value());
    if (!b) return;
    CHECK(b->threads() == 1);  // runtime only, never saved
    a.run_ticks(150);
    b->run_ticks(150);
    CHECK(a.hash() == b->hash());
}
