#include <algorithm>
#include <vector>

#include "test.hpp"
#include "veldt/rng.hpp"
#include "veldt/spatial_hash.hpp"

using namespace veldt;

TEST(spatial_hash_matches_brute_force) {
    Rng rng(3);
    std::vector<Vec2> pts;
    for (int i = 0; i < 2000; ++i) pts.push_back({rng.range(0, 160), rng.range(0, 160)});
    SpatialHash h(160.0f, 10.0f);
    h.build(pts.size(), [&](size_t i) { return pts[i]; });

    for (int q = 0; q < 200; ++q) {
        const Vec2 p{rng.range(-5, 165), rng.range(-5, 165)};
        const float r = rng.range(0.5f, 25.0f);
        std::vector<uint32_t> got, want;
        h.query(p, r, [&](uint32_t i) {
            if ((pts[i] - p).len2() <= r * r) got.push_back(i);
        });
        for (uint32_t i = 0; i < pts.size(); ++i)
            if ((pts[i] - p).len2() <= r * r) want.push_back(i);
        std::sort(got.begin(), got.end());
        CHECK(got == want);
    }
}

TEST(spatial_hash_each_item_once) {
    std::vector<Vec2> pts{{0, 0}, {159.9f, 159.9f}, {80, 80}, {80.1f, 80.1f}, {200, -10}};
    SpatialHash h(160.0f, 10.0f);
    h.build(pts.size(), [&](size_t i) { return pts[i]; });
    std::vector<int> seen(pts.size(), 0);
    h.query({80, 80}, 500.0f, [&](uint32_t i) { ++seen[i]; });
    for (int s : seen) CHECK(s == 1);
}
