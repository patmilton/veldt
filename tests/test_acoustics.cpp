// Milestone 2.3 (save format v17): call pitch and how far calls carry, the
// heard-pitch sense, wolves hearing calls, the value guess ignoring noise,
// and loading v16 worlds and families.

#include <cmath>
#include <cstdio>
#include <filesystem>

#include "test.hpp"
#include "veldt/brain.hpp"
#include "veldt/family.hpp"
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
    cfg.min_wolves = 0;
    cfg.grazers_enabled = false;
    cfg.water = cfg.temperature = cfg.day_night = cfg.objects = cfg.terrain = false;
    cfg.learning = false;
    return cfg;
}

Genome still_creature() {
    Genome g;
    g.hidden = 1;
    for (int o = 0; o < kOutputs; ++o) g.b_out[o] = -10.0f;
    g.b_out[out::kThrust] = 0.0f;
    g.b_out[out::kTurn] = 0.0f;
    return g;
}

// Calls nonstop at full loudness, deep (pitch 0) or shrill (pitch 1).
Genome caller(bool shrill) {
    Genome g = still_creature();
    g.b_out[out::kSignal] = 10.0f;
    g.b_out[out::kPitch] = shrill ? 10.0f : -10.0f;
    return g;
}

WolfGenome listening_wolf() {
    WolfGenome g;  // all zero: no sight, no scent, stands still
    g.b_out[wout::kBite] = -10.0f;
    WolfGenome::add_hearing_instinct(g);
    return g;
}

}  // namespace

// (a)
TEST(the_value_guess_ignores_the_noise_sense_and_fades_gently) {
    Config cfg;
    Genome g;
    g.hidden = 1;
    Brain b;
    Rng rng(3);
    for (int t = 0; t < 3000; ++t) {
        std::array<float, kInputs> x{};
        x[in::kBias] = 1.0f;
        x[in::kNoise] = rng.range(-1.0f, 1.0f);
        b.step(g, x);
        if (t % 90 == 0) b.feel(1.0f);
        b.learn(g, 1.0f, cfg);
    }
    CHECK(b.v_w[static_cast<size_t>(kMaxHidden + in::kNoise)] == 0.0f);
    CHECK(b.v_e[static_cast<size_t>(kMaxHidden + in::kNoise)] == 0.0f);
    CHECK(b.v_w[static_cast<size_t>(kMaxHidden + in::kBias)] != 0.0f);  // it did learn from the rest
    // Only the noise differs: the same value.
    std::array<float, kInputs> x{};
    x[in::kBias] = 1.0f;
    x[in::kNoise] = 1.0f;
    b.step(g, x);
    const float v1 = b.value(g);
    b.x[in::kNoise] = -1.0f;
    CHECK(b.value(g) == v1);

    // With no learning step, the value weights fade by learn_forget per tick.
    Config fade = cfg;
    fade.value_rate = 0.0f;
    Brain c;
    c.v_w[static_cast<size_t>(kMaxHidden + in::kBias)] = 2.0f;
    for (int t = 0; t < 1000; ++t) {
        c.step(g, x);
        c.learn(g, 1.0f, fade);
    }
    const float expect = 2.0f * std::pow(1.0f - fade.learn_forget, 1000.0f);
    CHECK(std::fabs(c.v_w[static_cast<size_t>(kMaxHidden + in::kBias)] - expect) < 1e-3f);
    CHECK(expect < 1.7f);
}

// (b)
TEST(deep_calls_carry_far_and_cost_more_than_shrill_ones) {
    const Config cfg = arena();
    World w(cfg);
    CHECK(std::fabs(cfg.call_range(0.0f) - 58.0f) < 1e-4f && std::fabs(cfg.call_range(1.0f) - 14.0f) < 1e-4f);
    CHECK(w.heard_loudness(1.0f, 0.0f, {40.0f, 0.0f}) > 0.1f);   // deep: heard at 40
    CHECK(w.heard_loudness(1.0f, 1.0f, {40.0f, 0.0f}) == 0.0f);  // shrill: gone by 40
    CHECK(w.heard_loudness(1.0f, 1.0f, {10.0f, 0.0f}) > 0.2f);   // but heard close by
    CHECK(w.heard_loudness(1.0f, 0.0f, {0.0f, 10.0f}) > w.heard_loudness(1.0f, 1.0f, {0.0f, 10.0f}));
    CHECK(cfg.call_cost_factor(0.0f) > 1.0f && cfg.call_cost_factor(1.0f) < 1.0f);

    w.add_creature(still_creature(), {30, 30}, 0.0f, 0.8f);
    w.add_creature(caller(false), {80, 130}, 0.0f, 0.8f);
    w.add_creature(caller(true), {130, 30}, 0.0f, 0.8f);
    w.run_ticks(300);
    const auto& cs = w.creatures();
    CHECK(cs[1].act[out::kSignal] > 0.5f && cs[1].act[out::kPitch] < 0.01f);
    CHECK(cs[2].act[out::kSignal] > 0.5f && cs[2].act[out::kPitch] > 0.99f);
    const float deep_cost = cs[0].energy - cs[1].energy, shrill_cost = cs[0].energy - cs[2].energy;
    CHECK(shrill_cost > 0.5f);             // calling still costs
    CHECK(deep_cost > 1.8f * shrill_cost); // deep about 1.4 / 0.6 times dearer
}

// (c)
TEST(a_listener_hears_the_pitch_of_the_loudest_call) {
    auto heard = [](bool shrill, float dist) {
        World w(arena());
        const uint64_t id = w.add_creature(still_creature(), {80, 80}, 0.0f, 1.0f);
        w.add_creature(caller(shrill), {80, 80 + dist}, 0.0f, 1.0f);  // on its left
        w.run_ticks(3);
        return *w.inspect_brain(id);
    };
    // Close enough to be heard clearly (v18: what a call sounds like fades
    // with how loud it arrives).
    const auto deep_near = heard(false, 4.0f), shrill_near = heard(true, 4.0f);
    CHECK(deep_near.inputs[in::kHearPitch] < -0.95f);
    CHECK(shrill_near.inputs[in::kHearPitch] > 0.95f);
    CHECK(deep_near.inputs[in::kHearLeft] > deep_near.inputs[in::kHearRight]);
    const auto deep_far = heard(false, 30.0f), shrill_far = heard(true, 30.0f);
    CHECK(deep_far.inputs[in::kHearLeft] > 0.1f && deep_far.inputs[in::kHearPitch] < -0.95f);
    CHECK(shrill_far.inputs[in::kHearLeft] == 0.0f && shrill_far.inputs[in::kHearRight] == 0.0f);
    CHECK(shrill_far.inputs[in::kHearPitch] == 0.0f);  // nothing heard
    // Two callers at once: the louder (nearer) one sets the pitch.
    World w(arena());
    const uint64_t id = w.add_creature(still_creature(), {80, 80}, 0.0f, 1.0f);
    w.add_creature(caller(true), {80, 85}, 0.0f, 1.0f);
    w.add_creature(caller(false), {80, 40}, 0.0f, 1.0f);
    w.run_ticks(3);
    CHECK(w.inspect_brain(id)->inputs[in::kHearPitch] > 0.95f);
}

// (d)
TEST(wolves_turn_toward_deep_calls_and_miss_distant_shrill_ones) {
    auto wolf_turn = [](bool shrill, float dist) {
        World w(arena());
        w.add_wolf(listening_wolf(), {40, 40}, 0.0f);                   // facing +x: +y is its left
        w.add_creature(caller(shrill), {40, 40 + dist}, 0.0f, 1.0f);
        w.run_ticks(60);
        return w.wolves()[0].heading;
    };
    CHECK(wolf_turn(false, 35.0f) > 0.3f);              // a deep call 35 units off: it turns to it
    CHECK(wolf_turn(true, 35.0f) == 0.0f);              // a shrill one there is never heard
    CHECK(wolf_turn(true, 8.0f) > 0.3f);                // but close by it is
    // New wolves start with the pull; it lives in the two hearing columns.
    Rng rng(9);
    const WolfGenome g = WolfGenome::instinct(rng);
    CHECK(g.w_direct[static_cast<size_t>(wout::kTurn * kWolfInputs + win::kHearLeft)] > 1.5f);   // 2.5 plus a little random variation
    CHECK(g.w_direct[static_cast<size_t>(wout::kTurn * kWolfInputs + win::kHearRight)] < -1.5f);
}

// (e)
TEST(a_v16_world_loads_as_v17_and_runs_deterministically) {
    const std::string path = std::string(VELDT_TEST_DATA) + "/world_v16.veldt";
    std::string err;
    auto a = World::load(path, &err);
    CHECK(a.has_value());
    if (!a) { std::printf("  %s\n", err.c_str()); return; }
    CHECK(a->config().seed == 77 && a->config().initial_creatures == 24);
    CHECK(a->config().call_range_low == Config{}.call_range_low && a->config().call_cost_high == Config{}.call_cost_high);
    CHECK(!a->stats().empty() && a->stats().back().population > 0 && a->stats().back().mean_fov > 0.0f);
    CHECK(a->stats().back().mean_call_pitch == -1.0f);
    CHECK(!a->creatures().empty());
    bool converted = true;
    for (const auto& c : a->creatures()) {
        const Genome& g = c.genome;
        converted &= g.b_out[out::kPitch] == 0.0f && c.act[out::kPitch] == 0.5f;
        for (int j = 0; j < kMaxHidden; ++j) {
            converted &= g.w_out[static_cast<size_t>(out::kPitch * kMaxHidden + j)] == 0.0f;
            for (int i = 79; i < kInputs; ++i) converted &= g.w_in[static_cast<size_t>(j * kInputs + i)] == 0.0f;
        }
        for (int i = 0; i < kInputs; ++i) converted &= g.w_direct[static_cast<size_t>(out::kPitch * kInputs + i)] == 0.0f;
        converted &= c.brain.v_w[static_cast<size_t>(kMaxHidden + in::kNoise)] == 0.0f;
    }
    CHECK(converted);
    // The old layout's columns landed where they belong: some old weight on
    // the last v16 sense (held heat, 78) survives.
    bool kept = false;
    for (const auto& c : a->creatures())
        kept |= c.genome.w_direct[static_cast<size_t>(out::kBite * kInputs + in::kHeldHeat)] != 0.0f;
    CHECK(kept);
    // Wolves got ears.
    CHECK(!a->wolves().empty());
    for (const auto& wolf : a->wolves())
        CHECK(wolf.genome.w_direct[static_cast<size_t>(wout::kTurn * kWolfInputs + win::kHearLeft)] == 2.5f);

    auto b = World::load(path);
    a->run_ticks(600);
    b->run_ticks(300);
    const std::string mid = (std::filesystem::temp_directory_path() / "veldt_v16_mid.veldt").string();
    CHECK(b->save(mid));
    auto c = World::load(mid);
    CHECK(c.has_value());
    if (c) {
        c->run_ticks(300);
        CHECK(c->hash() == a->hash());
    }
    std::remove(mid.c_str());

    const auto f = load_family(std::string(VELDT_TEST_DATA) + "/family_v16.vfam", &err);
    CHECK(f.has_value());
    if (!f) { std::printf("  %s\n", err.c_str()); return; }
    CHECK(f->name == "v16 fixture" && f->genomes.size() == 3);
    for (const auto& g : f->genomes) CHECK(g.b_out[out::kPitch] == 0.0f && g.hidden >= 1 && g.size > 0.4f);
    Config cfg;
    cfg.initial_creatures = 6;
    World fw = World::founded(cfg, {f->genomes}, {f->name});
    fw.run_ticks(60);
    CHECK(!fw.creatures().empty());
}
