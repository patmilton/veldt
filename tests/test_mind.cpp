// v23 Stage 2: the learning mind (normalized TD, nonlinear critic, slow
// intent, replay during rest, curiosity as learning progress).
#include <cmath>

#include "test.hpp"
#include "veldt/brain.hpp"
#include "veldt/genome.hpp"
#include "veldt/world.hpp"

using namespace veldt;

namespace {
Config mind_off() {
    Config cfg;
    cfg.normalized_td = cfg.nonlinear_critic = cfg.slow_intent = cfg.rest_replay = cfg.curiosity = false;
    return cfg;
}

// Output 0 pushed up is rewarded; returns the learned drives after `ticks`.
std::array<float, kOutputs> rewarded_drive(const Config& cfg, int ticks, float reward) {
    Rng rng(5);
    Genome g;
    Brain b;
    std::array<float, kInputs> x{};
    x[in::kBias] = 1.0f;
    b.learn(g, 1.0f, cfg);
    for (int t = 0; t < ticks; ++t) {
        b.step(g, x);
        std::array<float, kOutputs> wobble{};
        for (auto& w : wobble) w = rng.normal();
        b.trace(g, wobble, cfg);
        if (wobble[0] > 0.5f) b.feel(reward);
        b.learn(g, 1.0f, cfg);
    }
    return b.dw_b;
}
}  // namespace

TEST(normalized_surprise_learns_past_the_old_limit) {
    Config cfg = mind_off();
    cfg.learn_trace = 0.95f;
    cfg.normalized_td = true;
    const auto d = rewarded_drive(cfg, 600, 0.3f);
    CHECK(d[0] > 1.0f);  // past learn_max, the Stage 1 limit
    CHECK(std::fabs(d[1]) < d[0] * 0.4f);
    // A tiny reward is not blown up (td_norm_floor): it teaches about as
    // little as under the Stage 1 rule, so a curiosity-sized blip can never
    // count like a meal.
    const auto small = rewarded_drive(cfg, 600, 0.005f);
    Config old = cfg;
    old.normalized_td = false;
    CHECK(small[0] < 1.5f * rewarded_drive(old, 600, 0.005f)[0] + 0.02f);
}

TEST(a_quiet_life_teaches_little_even_when_normalized) {
    Config cfg = mind_off();
    cfg.normalized_td = true;
    const auto d = rewarded_drive(cfg, 3000, 0.0f);
    for (float v : d) CHECK(std::fabs(v) < 0.3f);
}

TEST(nonlinear_critic_predicts_what_a_line_cannot) {
    // Reward follows "a or b but not both". A linear guess cannot tell; the
    // critic's units can.
    auto run = [](bool critic) {
        Config cfg = mind_off();
        cfg.nonlinear_critic = critic;
        cfg.critic_init = 1.0f;  // a strong start for a two-sense problem
        cfg.value_gamma = 0.0f;  // predict the next reward only
        cfg.learning = true;
        Rng rng(9);
        Genome g;
        Brain b;
        std::array<float, kInputs> x{};
        double err = 0.0;
        int n = 0;
        int a = 0, c = 0;
        for (int t = 0; t < 60000; ++t) {
            if (t % 20 == 0) { a = rng.below(2); c = rng.below(2); }
            x[in::kBias] = 1.0f;
            x[in::kEnergy] = static_cast<float>(a);
            x[in::kThirst] = static_cast<float>(c);
            b.step(g, x);
            if (t % 20 != 0 && (a ^ c)) b.feel(0.1f);  // the reward right after a state
            b.learn(g, 1.0f, cfg);
            if (t > 50000 && t % 20 != 0) { err += std::fabs(b.delta); ++n; }
        }
        return err / n;
    };
    const double lin = run(false), nl = run(true);
    CHECK(nl < 0.5 * lin);
}

TEST(slow_intent_holds_a_try_and_learns_which_pays) {
    // Being pushed upward on intent 0 (what the fast brain senses) pays.
    Config cfg = mind_off();
    cfg.slow_intent = true;
    cfg.normalized_td = true;
    double ib0 = 0.0, ib1 = 0.0;
    for (uint64_t seed = 101; seed <= 112; ++seed) {
        Rng rng(seed);
        Genome g;
        Brain b;
        std::array<float, kInputs> x{};
        x[in::kBias] = 1.0f;
        int changed = 0, flips = 0;
        double z3 = 0.0;
        float last3 = 0.0f;
        for (int t = 0; t < 30 * 1200; ++t) {
            b.step(g, x);
            b.learn(g, 1.0f, cfg);
            std::array<float, kIntents> tries{};
            for (auto& v : tries) v = rng.normal();
            const auto before = b.z;
            b.intend(g, tries, true, cfg);
            changed += b.z != before;
            if (b.z[0] > 0.0f) b.feel(0.1f);
            z3 += b.z[3] * b.z[3];
            if (t % 15 == 0) { flips += (b.z[3] > 0.0f) != (last3 > 0.0f); last3 = b.z[3]; }
        }
        CHECK(changed <= 30 * 1200 / 15 + 1);    // moves twice a second, not 30 times
        CHECK(std::sqrt(z3 / (30 * 1200)) > 0.25);  // the 60 s unit really moves...
        CHECK(flips < 30);                         // ...and holds a direction for long stretches
        ib0 += b.ib[0];
        ib1 += b.ib[1];
    }
    ib0 /= 12.0;
    ib1 /= 12.0;
    CHECK(ib0 > 0.25);                        // learned to lean that way
    CHECK(std::fabs(ib1) < 0.3 * ib0);         // an unrewarded unit drifts either way, not on average
    // The fast brain senses the units.
    World w(cfg);
    const uint64_t id = w.add_creature(Genome{}, {50, 50}, 0.0f, 1.0f);
    w.run_ticks(30 * 20);
    const auto snap = w.inspect_brain(id);
    CHECK(snap.has_value());
}

TEST(watching_kin_does_not_cut_back_a_strong_learned_weight) {
    Config cfg = mind_off();
    cfg.normalized_td = true;
    Genome g;
    g.set_direct(out::kGrab, in::kBias, 0.1f);
    Brain b;
    std::array<float, kInputs> x{};
    x[in::kBias] = 1.0f;
    b.step(g, x);
    b.dw_b[out::kGrab] = 1.2f;
    b.dw[0] = 1.2f;
    b.imitate(g, out::kGrab, 0.01f, cfg);
    CHECK(b.dw_b[out::kGrab] > 1.2f);
    CHECK(b.dw[0] > 1.2f);
}

TEST(curiosity_alone_is_never_kept_for_replay) {
    Config cfg = mind_off();
    cfg.rest_replay = true;
    Genome g;
    Brain b;
    std::array<float, kInputs> x{};
    x[in::kBias] = 1.0f;
    for (int t = 0; t < 600; ++t) { b.step(g, x); b.learn(g, 1.0f, cfg, false, 0.0f); }
    for (int t = 0; t < 30; ++t) { b.step(g, x); b.learn(g, 1.0f, cfg, false, t == 0 ? 0.5f : 0.0f); }  // a curiosity pulse only
    int kept = 0;
    for (const auto& m : b.moments) kept += m.salience > 0.0f;
    CHECK(kept == 0);
    // After a calm while, a real reward of the same size is kept.
    for (int t = 0; t < 1200; ++t) { b.step(g, x); b.learn(g, 1.0f, cfg, false, 0.0f); }
    b.feel(0.5f);
    b.step(g, x);
    b.learn(g, 1.0f, cfg, false, 0.0f);
    kept = 0;
    for (const auto& m : b.moments) kept += m.salience > 0.0f;
    CHECK(kept == 1);
}

TEST(replay_during_rest_relearns_a_big_surprise) {
    Config cfg = mind_off();
    cfg.rest_replay = true;
    Genome g;
    g.set_direct(out::kThrust, in::kBias, 0.1f);
    const int k = static_cast<int>(g.find_link(input_id(in::kBias), output_id(out::kThrust)) - g.links.data());
    Brain b;
    std::array<float, kInputs> x{};
    x[in::kBias] = 1.0f;
    b.learn(g, 1.0f, cfg);
    // A calm while, then running forward ends in a bad bite.
    for (int t = 0; t < 600; ++t) { b.step(g, x); b.learn(g, 1.0f, cfg); }
    std::array<float, kOutputs> wobble{};
    wobble[out::kThrust] = 1.0f;
    for (int t = 0; t < 10; ++t) { b.step(g, x); b.trace(g, wobble, cfg); b.learn(g, 1.0f, cfg); }
    b.step(g, x);
    b.learn(g, 0.6f, cfg);  // hurt
    int kept = 0;
    for (const auto& m : b.moments) kept += m.salience > 0.0f;
    CHECK(kept == 1);
    const float after_hurt = b.dw[k];
    CHECK(after_hurt < 0.0f);
    // Awake: nothing replays. Resting: the lesson is relearned.
    std::array<float, kOutputs> none{};
    for (int t = 0; t < 90; ++t) { b.step(g, x); b.trace(g, none, cfg); b.learn(g, 0.6f, cfg, false); }
    CHECK(b.replays == 0);
    const float awake = b.dw[k];
    for (int t = 0; t < 120; ++t) { b.step(g, x); b.trace(g, none, cfg); b.learn(g, 0.6f, cfg, true); }
    CHECK(b.replays >= 2);
    CHECK(b.dw[k] < awake);
}

TEST(curiosity_rewards_progress_not_noise) {
    auto run = [](bool learnable) {
        Config cfg = mind_off();
        cfg.curiosity = true;
        Rng rng(4);
        Brain b;
        Genome g;
        std::array<float, kInputs> x{};
        std::array<float, kOutputs> act{};
        float energy = 0.5f, total = 0.0f;
        for (int t = 0; t < 30 * 600; ++t) {
            if (t % 15 == 0) {
                // Learnable: the last bite filled the belly. Noise: it jumps at random.
                energy = learnable ? std::clamp(energy + (act[out::kBite] > 0.5f ? 0.02f : -0.02f), 0.0f, 1.0f)
                                   : rng.uniform();
                act[out::kBite] = rng.chance(0.5f) ? 1.0f : 0.0f;
            }
            x[in::kEnergy] = energy;
            b.step(g, x);
            total += b.wonder(cfg);
            b.predict(act, cfg);
            b.pleasure = 0.0f;
        }
        return total;
    };
    const float learnable = run(true), noise = run(false);
    CHECK(learnable > 0.0f);
    CHECK(learnable > 10.0f * noise);
}

TEST(mind_switches_off_leave_the_intents_silent) {
    Config cfg = mind_off();
    cfg.initial_creatures = 20;
    World w(cfg);
    w.run_ticks(300);
    for (const auto& c : w.creatures()) {
        for (float v : c.brain.z) CHECK(v == 0.0f);
        CHECK(c.brain.critic_ready == 0);
        CHECK(c.brain.replays == 0);
    }
    // And no link can come from an intent unit.
    Rng rng(1);
    uint32_t next = kHiddenId0;
    for (int i = 0; i < 50; ++i) {
        const Genome g = Genome::random(rng, cfg, next);
        for (int k = 0; k < g.n_links; ++k) CHECK(g.links[k].src < static_cast<uint32_t>(in::kIntent0) || g.links[k].src >= kOutputId0);
    }
}
