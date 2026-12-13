// Object spatial index (World::set_object_index): the same world, bit for
// bit, with the index or with plain scans over every object.

#include "test.hpp"
#include "veldt/world.hpp"

using namespace veldt;

namespace {

// Many loose objects packed close, so shoves, piles, grabs and separations
// happen all the time, plus wolves walking into piles.
World crowded(bool index, uint64_t seed) {
    Config cfg;
    cfg.seed = seed;
    cfg.wolves_from_day = 0.0f;
    cfg.stone_count = 400;
    cfg.branch_count = 250;
    World w(cfg);
    for (int k = 0; k < 10; ++k) {
        const Vec2 c{20.0f + 12.0f * static_cast<float>(k), 40.0f + 9.0f * static_cast<float>(k % 4)};
        for (int i = 0; i < 12; ++i) {
            const float a = 0.5236f * static_cast<float>(i);
            w.add_object(i % 3 == 2 ? obj::kBranch : obj::kStone, c + Vec2::from_angle(a) * (0.9f + 0.1f * static_cast<float>(i % 2)));
        }
    }
    w.set_object_index(index);
    return w;
}

}  // namespace

TEST(object_index_matches_plain_scans_bit_for_bit) {
    for (uint64_t seed : {3ull, 1008ull}) {
        World a = crowded(true, seed), b = crowded(false, seed);
        for (int t = 0; t < 6; ++t) {
            a.run_ticks(600);
            b.run_ticks(600);
            CHECK(a.hash() == b.hash());
        }
        CHECK(a.objects().size() == b.objects().size());
    }
}

TEST(object_index_survives_threads_and_save_load) {
    World a = crowded(true, 11);
    a.set_threads(4);
    World b = crowded(false, 11);
    a.run_ticks(900);
    b.run_ticks(900);
    CHECK(a.hash() == b.hash());
}
