#include "test.hpp"
#include "veldt/rng.hpp"

using veldt::Rng;

TEST(rng_same_seed_same_stream) {
    Rng a(42), b(42);
    for (int i = 0; i < 1000; ++i) CHECK(a.next_u32() == b.next_u32());
}

TEST(rng_different_seeds_differ) {
    Rng a(1), b(2);
    int same = 0;
    for (int i = 0; i < 100; ++i) same += a.next_u32() == b.next_u32();
    CHECK(same < 3);
}

TEST(rng_uniform_in_range_and_unbiased) {
    Rng r(7);
    double sum = 0;
    const int n = 100000;
    for (int i = 0; i < n; ++i) {
        const float u = r.uniform();
        CHECK(u >= 0.0f && u < 1.0f);
        sum += u;
    }
    CHECK_NEAR(sum / n, 0.5, 0.01);
}

TEST(rng_normal_moments) {
    Rng r(9);
    double sum = 0, sq = 0;
    const int n = 100000;
    for (int i = 0; i < n; ++i) {
        const double x = r.normal();
        sum += x;
        sq += x * x;
    }
    CHECK_NEAR(sum / n, 0.0, 0.02);
    CHECK_NEAR(sq / n, 1.0, 0.03);
}
