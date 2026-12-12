#pragma once
// PCG32 random number generator (O'Neill, pcg-random.org).
// Small, fast and fully deterministic: the same seed always gives the same stream.

#include <cmath>
#include <cstdint>

namespace veldt {

class Rng {
public:
    explicit Rng(uint64_t seed = 1, uint64_t stream = 0x5eed) { reseed(seed, stream); }

    void reseed(uint64_t seed, uint64_t stream = 0x5eed) {
        state_ = 0;
        inc_ = (stream << 1u) | 1u;
        next_u32();
        state_ += seed;
        next_u32();
    }

    uint32_t next_u32() {
        const uint64_t old = state_;
        state_ = old * 6364136223846793005ULL + inc_;
        const auto xorshifted = static_cast<uint32_t>(((old >> 18u) ^ old) >> 27u);
        const auto rot = static_cast<uint32_t>(old >> 59u);
        return (xorshifted >> rot) | (xorshifted << ((32u - rot) & 31u));
    }

    // Uniform in [0, 1).
    float uniform() { return static_cast<float>(next_u32() >> 8) * (1.0f / 16777216.0f); }
    float range(float lo, float hi) { return lo + (hi - lo) * uniform(); }
    // Uniform integer in [0, n). Tiny modulo bias is irrelevant here.
    int below(int n) { return n <= 0 ? 0 : static_cast<int>(next_u32() % static_cast<uint32_t>(n)); }
    bool chance(float p) { return uniform() < p; }

    // Standard normal via Box-Muller (no cached second value, to keep state simple).
    float normal() {
        float u1 = uniform();
        if (u1 < 1e-7f) u1 = 1e-7f;
        const float u2 = uniform();
        return std::sqrt(-2.0f * std::log(u1)) * std::cos(6.28318530718f * u2);
    }

    uint64_t state() const { return state_; }
    uint64_t increment() const { return inc_; }
    void restore(uint64_t s, uint64_t inc) { state_ = s; inc_ = inc; }

private:
    uint64_t state_ = 0;
    uint64_t inc_ = 1;
};

}  // namespace veldt
