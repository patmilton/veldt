#include "test.hpp"
#include "veldt/brain.hpp"
#include "veldt/genome.hpp"
#include "veldt/world.hpp"

#include <cmath>

using namespace veldt;

namespace {
std::array<float, kInputs> sample_input(Rng& rng) {
    std::array<float, kInputs> x{};
    for (auto& v : x) v = rng.range(-1, 1);
    return x;
}
}  // namespace

TEST(brain_is_deterministic_and_finite) {
    Rng rng(11);
    const Genome g = Genome::random(rng, 12);
    Brain a, b;
    for (int t = 0; t < 100; ++t) {
        const auto x = sample_input(rng);
        const auto ra = a.step(g, x);
        const auto rb = b.step(g, x);
        for (int o = 0; o < kOutputs; ++o) {
            CHECK(ra[o] == rb[o]);
            CHECK(std::isfinite(ra[o]));
        }
    }
}

TEST(brain_inactive_neurons_have_no_effect) {
    Rng rng(12);
    Genome g = Genome::random(rng, 6);
    Genome g2 = g;
    // Scramble every weight that touches a latent neuron.
    for (int j = g.hidden; j < kMaxHidden; ++j) {
        for (int i = 0; i < kInputs; ++i) g2.w_in[j * kInputs + i] = 5.0f;
        for (int k = 0; k < kMaxHidden; ++k) {
            g2.w_rec[j * kMaxHidden + k] = 5.0f;
            g2.w_rec[k * kMaxHidden + j] = 5.0f;
        }
        for (int o = 0; o < kOutputs; ++o) g2.w_out[o * kMaxHidden + j] = 5.0f;
    }
    Brain a, b;
    for (int t = 0; t < 20; ++t) {
        const auto x = sample_input(rng);
        const auto ra = a.step(g, x);
        const auto rb = b.step(g2, x);
        for (int o = 0; o < kOutputs; ++o) CHECK(ra[o] == rb[o]);
    }
}

TEST(brain_recurrence_carries_memory) {
    Rng rng(13);
    const Genome g = Genome::random(rng, 8);
    Brain a, b;
    std::array<float, kInputs> pulse{}, zero{};
    pulse.fill(1.0f);
    a.step(g, pulse);
    b.step(g, zero);
    const auto ra = a.step(g, zero);
    const auto rb = b.step(g, zero);
    bool differs = false;
    for (int o = 0; o < kOutputs; ++o) differs |= ra[o] != rb[o];
    CHECK(differs);
}

TEST(genome_mutation_changes_and_stays_in_bounds) {
    Rng rng(14);
    Config cfg;
    Genome g = Genome::random(rng);
    CHECK(g.distance(g) == 0.0f);
    for (int i = 0; i < 500; ++i) {
        const Genome c = g.mutated(rng, cfg);
        CHECK(c.hidden >= kMinHidden && c.hidden <= kMaxHidden);
        CHECK(c.size >= 0.5f && c.size <= 2.0f);
        CHECK(c.speed >= 0.4f && c.speed <= 2.0f);
        CHECK(c.vision >= 6.0f && c.vision <= 24.0f);
        CHECK(c.hue >= 0.0f && c.hue < 1.0f);
        g = c;
    }
    const Genome fresh = Genome::random(rng);
    CHECK(g.distance(fresh) > 0.0f);
}

TEST(genome_growing_brain_is_neutral) {
    Rng rng(15);
    Config cfg;
    cfg.mut_weight_prob = 0.0f;
    cfg.mut_weight_reset_prob = 0.0f;
    cfg.mut_hidden_prob = 1.0f;
    cfg.mut_body_sigma = 0.0f;
    const Genome g = Genome::random(rng, 5);
    // Find a mutation that grows the brain.
    Genome grown = g;
    for (int tries = 0; tries < 100 && grown.hidden <= g.hidden; ++tries) grown = g.mutated(rng, cfg);
    CHECK(grown.hidden == g.hidden + 1);
    Brain a, b;
    for (int t = 0; t < 20; ++t) {
        const auto x = sample_input(rng);
        const auto ra = a.step(g, x);
        const auto rb = b.step(grown, x);
        for (int o = 0; o < kOutputs; ++o) CHECK(ra[o] == rb[o]);
    }
}

TEST(reward_strengthens_the_action_variations_that_paid_off) {
    // Reward follows whenever output 0 was pushed up while the bias input
    // was on: the learned change on that link should grow, others not.
    // Immediate reward: a short trace (the pre-v12 default) gives the
    // clearest credit; longer traces trade some of it for delayed rewards.
    Config cfg;
    cfg.learn_trace = 0.95f;
    Rng rng(5);
    Genome g = Genome::random(rng, 2);
    Brain b;
    std::array<float, kInputs> x{};
    x[in::kBias] = 1.0f;
    b.learn(g, 1.0f, cfg);
    for (int t = 0; t < 3000; ++t) {
        b.step(g, x);
        std::array<float, kOutputs> wobble{};
        for (auto& w : wobble) w = rng.normal();
        b.trace(g, wobble, cfg);
        if (wobble[0] > 0.5f) b.feel(0.05f);
        b.learn(g, 1.0f, cfg);
    }
    const float target = b.dw_direct[static_cast<size_t>(0 * kInputs + in::kBias)];
    const float other = b.dw_direct[static_cast<size_t>(1 * kInputs + in::kBias)];
    CHECK(target > 0.2f);
    CHECK(std::fabs(other) < target * 0.3f);
}

TEST(learning_off_leaves_brains_as_born) {
    Config cfg;
    cfg.seed = 3;
    cfg.learning = false;
    World w(cfg);
    for (int i = 0; i < 600; ++i) w.step();
    for (const auto& c : w.creatures()) CHECK(c.brain.learned_amount() == 0.0f);
    cfg.learning = true;
    World w2(cfg);
    for (int i = 0; i < 600; ++i) w2.step();
    float total = 0.0f;
    for (const auto& c : w2.creatures()) total += c.brain.learned_amount();
    CHECK(total > 0.0f);
}
