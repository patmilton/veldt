#include "test.hpp"
#include "veldt/brain.hpp"
#include "veldt/genome.hpp"
#include "veldt/world.hpp"

#include <cmath>
#include <vector>

using namespace veldt;

namespace {
std::array<float, kInputs> sample_input(Rng& rng) {
    std::array<float, kInputs> x{};
    for (auto& v : x) v = rng.range(-1, 1);
    return x;
}
// A founder with a few hidden neurons, so every kind of link is exercised.
Genome founder(Rng& rng, int hidden = 4) {
    Config cfg;
    cfg.founder_hidden = hidden;
    cfg.founder_links_min = cfg.founder_links_max = 60;
    uint32_t next = kHiddenId0;
    return Genome::random(rng, cfg, next);
}

bool well_formed(const Genome& g) {
    bool ok = g.hidden >= 0 && g.hidden <= kMaxHidden && g.n_links >= 0 && g.n_links <= kMaxLinks;
    for (int j = 1; j < g.hidden; ++j) ok &= g.nodes[j - 1].id < g.nodes[j].id;
    for (int k = 0; k < g.n_links; ++k) {
        const auto& l = g.links[k];
        if (k) ok &= g.links[k - 1].key() < l.key();
        ok &= (is_input_id(l.src) && l.src < static_cast<uint32_t>(kUsedInputs)) || g.node_index(l.src) >= 0;
        ok &= is_output_id(l.dst) || g.node_index(l.dst) >= 0;
        ok &= std::isfinite(l.w) && std::fabs(l.w) <= 8.0f;
    }
    // Every hidden neuron is touched by some link (orphans are pruned).
    for (int j = 0; j < g.hidden; ++j) {
        bool used = false;
        for (int k = 0; k < g.n_links; ++k) used |= g.links[k].src == g.nodes[j].id || g.links[k].dst == g.nodes[j].id;
        ok &= used;
    }
    return ok;
}

}  // namespace

TEST(brain_is_deterministic_and_finite) {
    Rng rng(11);
    const Genome g = founder(rng);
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

TEST(only_linked_senses_reach_the_brain) {
    // v23 sparse brains: a sense with no link has no effect at all.
    Rng rng(12);
    const Genome g = founder(rng);
    std::vector<bool> linked(kInputs, false);
    for (int k = 0; k < g.n_links; ++k)
        if (is_input_id(g.links[k].src)) linked[g.links[k].src] = true;
    Brain a, b;
    for (int t = 0; t < 20; ++t) {
        auto x = sample_input(rng), y = x;
        for (int i = 0; i < kInputs; ++i)
            if (!linked[static_cast<size_t>(i)]) y[static_cast<size_t>(i)] = 5.0f;
        const auto ra = a.step(g, x);
        const auto rb = b.step(g, y);
        for (int o = 0; o < kOutputs; ++o) CHECK(ra[o] == rb[o]);
    }
}

TEST(brain_recurrence_carries_memory) {
    // One slow neuron fed by a cue and read by thrust: a pulse is still felt
    // later, after the cue is gone.
    Genome g;
    g.add_node(kHiddenId0, 0.0f, 1.0f / 60.0f);
    g.set_link(input_id(in::kBias), kHiddenId0, 2.0f);
    g.set_link(kHiddenId0, output_id(out::kThrust), 1.0f);
    CHECK(g.n_links == 2 && g.hidden == 1);
    Brain a, b;
    std::array<float, kInputs> pulse{}, zero{};
    pulse[in::kBias] = 1.0f;
    for (int t = 0; t < 30; ++t) a.step(g, pulse);
    for (int t = 0; t < 30; ++t) b.step(g, zero);
    const auto ra = a.step(g, zero);
    const auto rb = b.step(g, zero);
    CHECK(ra[out::kThrust] > rb[out::kThrust] + 0.1f);
}

TEST(founders_get_a_uniform_handful_of_links) {
    Rng rng(16);
    Config cfg;
    uint32_t next = kHiddenId0;
    std::vector<int> per_output(kOutputs, 0);
    std::vector<int> per_input(kInputs, 0);
    for (int i = 0; i < 400; ++i) {
        const Genome g = Genome::random(rng, cfg, next);
        CHECK(g.n_links >= cfg.founder_links_min && g.n_links <= cfg.founder_links_max);
        CHECK(g.hidden == cfg.founder_hidden);
        CHECK(well_formed(g));
        for (int k = 0; k < g.n_links; ++k) {
            ++per_output[g.links[k].dst - kOutputId0];
            ++per_input[g.links[k].src];
        }
    }
    CHECK(next == kHiddenId0);  // no hidden neurons, no ids used
    // About 1100 links per action and 110 per sense: none favoured.
    for (int o = 0; o < kOutputs; ++o) CHECK(per_output[o] > 900 && per_output[o] < 1300);
    for (int i = 0; i < kUsedInputs; ++i) CHECK(per_input[i] > 60 && per_input[i] < 170);
    for (int i = kUsedInputs; i < kInputs; ++i) CHECK(per_input[i] == 0);
}

TEST(genome_mutation_changes_and_stays_in_bounds) {
    Rng rng(14);
    Config cfg;
    cfg.mut_add_link_prob = 0.6f;
    cfg.mut_split_prob = 0.2f;
    uint32_t next = kHiddenId0;
    Genome g = Genome::random(rng, cfg, next);
    CHECK(g.distance(g) == 0.0f);
    for (int i = 0; i < 1500; ++i) {
        const Genome c = g.mutated(rng, cfg, next);
        CHECK(well_formed(c));
        CHECK(c.size >= 0.5f && c.size <= 2.0f);
        CHECK(c.speed >= 0.4f && c.speed <= 2.0f);
        CHECK(c.vision >= 6.0f && c.vision <= 24.0f);
        CHECK(c.hue >= 0.0f && c.hue < 1.0f);
        for (int j = 0; j < c.hidden; ++j) CHECK(c.nodes[j].id < next && c.nodes[j].leak > 0.0f && c.nodes[j].leak <= 1.0f);
        g = c;
    }
    CHECK(g.hidden > 0);   // splits happened
    CHECK(g.n_links > 30); // links were added faster than dropped
    const Genome fresh = Genome::random(rng, cfg, next);
    CHECK(g.distance(fresh) > 0.5f);
}

TEST(a_split_puts_a_new_neuron_in_the_middle_of_a_link) {
    Rng rng(15);
    Config cfg;
    cfg.mut_link_prob = cfg.mut_weight_reset_prob = cfg.mut_weight_prob = 0.0f;
    cfg.mut_add_link_prob = cfg.mut_drop_link_prob = 0.0f;
    cfg.mut_split_prob = 1.0f;
    cfg.mut_body_sigma = 0.0f;
    Genome g;
    g.set_direct(out::kThrust, in::kEnergy, 0.7f);
    uint32_t next = 1000;
    const Genome c = g.mutated(rng, cfg, next);
    CHECK(next == 1001);
    CHECK(c.hidden == 1 && c.nodes[0].id == 1000);
    CHECK(c.n_links == 2);
    CHECK(c.find_link(input_id(in::kEnergy), output_id(out::kThrust)) == nullptr);
    CHECK(c.find_link(input_id(in::kEnergy), 1000)->w == 1.0f);
    CHECK(c.find_link(1000, output_id(out::kThrust))->w == 0.7f);
}

TEST(adding_and_dropping_links) {
    Rng rng(17);
    Config cfg;
    cfg.mut_link_prob = cfg.mut_weight_reset_prob = cfg.mut_split_prob = 0.0f;
    cfg.mut_drop_link_prob = 0.0f;
    cfg.mut_add_link_prob = 1.0f;
    uint32_t next = kHiddenId0;
    Genome g = Genome::random(rng, cfg, next);
    const int n0 = g.n_links;
    for (int i = 0; i < 20; ++i) g = g.mutated(rng, cfg, next);
    CHECK(g.n_links > n0 + 15);  // a few draws hit an existing link
    cfg.mut_add_link_prob = 0.0f;
    cfg.mut_drop_link_prob = 1.0f;
    const int n1 = g.n_links;
    for (int i = 0; i < 10; ++i) g = g.mutated(rng, cfg, next);
    CHECK(g.n_links == n1 - 10);
    CHECK(well_formed(g));
}

TEST(crossover_lines_up_links_and_neurons_by_id) {
    Rng rng(18);
    Config cfg;
    cfg.mut_split_prob = 1.0f;
    uint32_t next = kHiddenId0;
    const Genome parent = Genome::random(rng, cfg, next);
    // Two descendants share the parent's links and one split neuron.
    const Genome base = parent.mutated(rng, cfg, next);
    const uint32_t shared = base.nodes[0].id;
    Genome a = base.mutated(rng, cfg, next), b = base.mutated(rng, cfg, next);
    for (int i = 0; i < 5; ++i) { a = a.mutated(rng, cfg, next); b = b.mutated(rng, cfg, next); }
    for (int trial = 0; trial < 50; ++trial) {
        const Genome c = Genome::cross(a, b, rng);
        CHECK(well_formed(c));
        for (int k = 0; k < c.n_links; ++k) {
            const auto& l = c.links[k];
            const LinkGene* la = a.find_link(l.src, l.dst);
            const LinkGene* lb = b.find_link(l.src, l.dst);
            CHECK(la || lb);  // every link comes from a parent...
            CHECK((la && la->w == l.w) || (lb && lb->w == l.w));  // ...whole
        }
        // A neuron both parents have is the same neuron in the child.
        if (const int j = c.node_index(shared); j >= 0) {
            const NodeGene& n = c.nodes[j];
            const NodeGene& na = a.nodes[a.node_index(shared)];
            const NodeGene& nb = b.nodes[b.node_index(shared)];
            CHECK((n.bias == na.bias && n.leak == na.leak) || (n.bias == nb.bias && n.leak == nb.leak));
        }
    }
    CHECK(std::fabs(Genome::cross(a, b, rng).kin_tag[0] - 0.5f * (a.kin_tag[0] + b.kin_tag[0])) < 1e-5f);
    // Relatives are much closer than strangers.
    const Genome stranger = Genome::random(rng, cfg, next);
    CHECK(a.distance(b) < a.distance(stranger));
}

TEST(reward_strengthens_the_action_variations_that_paid_off) {
    // Reward follows whenever output 0 was pushed up: the learned change on
    // that action's drive and its links should grow, others not.
    // Immediate reward: a short trace (the pre-v12 default) gives the
    // clearest credit; longer traces trade some of it for delayed rewards.
    Config cfg;
    cfg.learn_trace = 0.95f;
    // The Stage 1 rule (test_mind covers the Stage 2 mechanisms).
    cfg.normalized_td = cfg.nonlinear_critic = cfg.slow_intent = cfg.rest_replay = cfg.curiosity = false;
    Rng rng(5);
    Genome g;
    g.set_direct(0, in::kEnergy, 0.1f);
    g.set_direct(1, in::kEnergy, 0.1f);
    Brain b;
    std::array<float, kInputs> x{};
    x[in::kEnergy] = 1.0f;
    b.learn(g, 1.0f, cfg);
    for (int t = 0; t < 3000; ++t) {
        b.step(g, x);
        std::array<float, kOutputs> wobble{};
        for (auto& w : wobble) w = rng.normal();
        b.trace(g, wobble, cfg);
        if (wobble[0] > 0.5f) b.feel(0.05f);
        b.learn(g, 1.0f, cfg);
    }
    const float target = b.dw_b[0], other = b.dw_b[1];
    CHECK(target > 0.2f);
    CHECK(std::fabs(other) < target * 0.3f);
    const int k0 = static_cast<int>(g.find_link(input_id(in::kEnergy), output_id(0)) - g.links.data());
    const int k1 = static_cast<int>(g.find_link(input_id(in::kEnergy), output_id(1)) - g.links.data());
    CHECK(b.dw[k0] > 0.2f);
    CHECK(std::fabs(b.dw[k1]) < b.dw[k0] * 0.3f);
}

TEST(learning_off_leaves_brains_as_born) {
    Config cfg;
    cfg.seed = 3;
    cfg.learning = false;
    World w(cfg);
    for (int i = 0; i < 600; ++i) w.step();
    for (const auto& c : w.creatures()) CHECK(c.brain.learned_amount(c.genome) == 0.0f);
    cfg.learning = true;
    World w2(cfg);
    for (int i = 0; i < 600; ++i) w2.step();
    float total = 0.0f;
    for (const auto& c : w2.creatures()) total += c.brain.learned_amount(c.genome);
    CHECK(total > 0.0f);
}

TEST(every_link_costs_upkeep) {
    // Two still creatures, alike but for 40 extra links that do nothing.
    Config cfg;
    cfg.seed = 9;
    cfg.initial_creatures = 0;
    cfg.initial_food = 0;
    cfg.food_rate_start = cfg.food_rate_end = 0.0f;
    cfg.wolves_enabled = cfg.grazers_enabled = false;
    cfg.seasons = false;
    cfg.terrain = cfg.water = cfg.shelter = cfg.temperature = cfg.objects = cfg.trees = cfg.fire = false;
    World w(cfg);
    Genome lean;
    for (int o = 0; o < kOutputs; ++o) lean.b_out[o] = -10.0f;
    Genome rich = lean;
    for (int i = 0; i < 40; ++i) rich.set_direct(out::kTone, i, 0.0f);
    CHECK(rich.n_links == 40);
    w.add_creature(lean, {50, 50}, 0, 0.8f);
    w.add_creature(rich, {80, 80}, 0, 0.8f);
    w.run_ticks(300);
    const float gap = w.creatures()[0].energy - w.creatures()[1].energy;
    CHECK(std::fabs(gap - 40.0f * cfg.synapse_cost * 10.0f) < 0.05f);
}
