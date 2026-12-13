// Milestone 2.3b (save format v18): call tone, sound through obstacles with
// pitch-dependent diffraction, heard pitch and tone fading with loudness,
// no learning on call qualities while silent, and loading v17 worlds and
// families.

#include <cmath>
#include <cstdio>
#include <filesystem>

#include "test.hpp"
#include "veldt/brain.hpp"
#include "veldt/family.hpp"
#include "veldt/world.hpp"

using namespace veldt;

namespace {

// Nothing in the world but what a test puts there.
Config quiet(bool terrain = false) {
    Config cfg;
    cfg.initial_creatures = 0;
    cfg.initial_food = 0;
    cfg.min_creatures = 0;
    cfg.food_rate_start = cfg.food_rate_end = 0.0f;
    cfg.wolves_enabled = true;
    cfg.wolves_from_day = 0.0f;
    cfg.min_wolves = 0;
    cfg.grazers_enabled = false;
    cfg.seasons = cfg.day_night = false;
    cfg.pond_count = 0;
    cfg.stone_count = cfg.branch_count = 0;
    cfg.fruit_trees = cfg.nut_trees = 0;
    cfg.fruit_rate = cfg.fruit_drop_rate = cfg.nut_drop_rate = 0.0f;
    cfg.curriculum_days = cfg.feature_fade_days = 0.0f;
    cfg.fire = false;
    cfg.terrain = terrain;
    cfg.learning = false;
    return cfg;
}

Genome still() {
    Genome g;
    g.hidden = 1;
    for (int o = 0; o < kOutputs; ++o) g.b_out[o] = -10.0f;
    g.b_out[out::kThrust] = 0.0f;
    g.b_out[out::kTurn] = 0.0f;
    g.b_out[out::kTone] = 0.0f;
    return g;
}

// Calls nonstop at full loudness with this pitch (0 deep .. 1 shrill) and
// tone (-1 smooth .. +1 harsh).
Genome caller(float pitch, float tone) {
    Genome g = still();
    g.b_out[out::kSignal] = 10.0f;
    g.b_out[out::kPitch] = pitch <= 0.0f ? -10.0f : pitch >= 1.0f ? 10.0f : std::log(pitch / (1.0f - pitch));
    g.b_out[out::kTone] = std::atanh(std::clamp(tone, -0.9999f, 0.9999f));
    return g;
}

WolfGenome listening_wolf() {
    WolfGenome g;
    g.b_out[wout::kBite] = -10.0f;
    WolfGenome::add_hearing_instinct(g);
    return g;
}

BrainSnapshot hear(const Genome& call, Vec2 off) {
    World w(quiet());
    const uint64_t id = w.add_creature(still(), {80, 80}, 0.0f, 1.0f);
    w.add_creature(call, Vec2{80, 80} + off, 0.0f, 1.0f);
    w.run_ticks(3);
    return *w.inspect_brain(id);
}

// A ring of touching stones (each wedged between two others).
void stone_ring(World& w, Vec2 c, float r, int n) {
    for (int k = 0; k < n; ++k) w.add_object(obj::kStone, c + Vec2::from_angle(6.2831853f * k / n) * r);
}

}  // namespace

TEST(tone_is_heard_independently_of_pitch_and_costs_nothing) {
    // Same pitch, opposite tones: the listener tells them apart.
    const auto smooth = hear(caller(0.5f, -1.0f), {0, 4}), harsh = hear(caller(0.5f, 1.0f), {0, 4});
    CHECK(smooth.inputs[in::kHearTone] < -0.95f);
    CHECK(harsh.inputs[in::kHearTone] > 0.95f);
    CHECK(std::fabs(smooth.inputs[in::kHearPitch] - harsh.inputs[in::kHearPitch]) < 1e-5f);
    CHECK(std::fabs(smooth.inputs[in::kHearLeft] - harsh.inputs[in::kHearLeft]) < 1e-5f);  // equally loud
    // Opposite pitches, the same tone: the tone sense does not move.
    const auto deep = hear(caller(0.0f, 0.6f), {0, 4}), shrill = hear(caller(1.0f, 0.6f), {0, 4});
    CHECK(deep.inputs[in::kHearPitch] < -0.95f && shrill.inputs[in::kHearPitch] > 0.95f);
    CHECK(std::fabs(deep.inputs[in::kHearTone] - shrill.inputs[in::kHearTone]) < 1e-3f);
    CHECK(std::fabs(deep.inputs[in::kHearTone] - 0.6f) < 0.01f);
    // Tone changes neither how far a call carries nor what it costs.
    const auto far_smooth = hear(caller(0.5f, -1.0f), {0, 30}), far_harsh = hear(caller(0.5f, 1.0f), {0, 30});
    CHECK(far_smooth.inputs[in::kHearLeft] > 0.05f);
    CHECK(std::fabs(far_smooth.inputs[in::kHearLeft] - far_harsh.inputs[in::kHearLeft]) < 1e-5f);
    World w(quiet());
    w.add_creature(caller(0.5f, -1.0f), {40, 40}, 0.0f, 0.8f);
    w.add_creature(caller(0.5f, 1.0f), {120, 120}, 0.0f, 0.8f);
    w.run_ticks(300);
    CHECK(w.creatures()[0].act[out::kTone] < -0.99f && w.creatures()[1].act[out::kTone] > 0.99f);
    CHECK(std::fabs(w.creatures()[0].energy - w.creatures()[1].energy) < 1e-4f);
}

TEST(heard_pitch_and_tone_fade_smoothly_toward_the_edge_of_range) {
    const Config cfg = quiet();
    const float range = cfg.call_range(0.0f);
    float last_pitch = -1.0f, last_tone = 1.0f;
    bool monotone = true;
    for (float f : {0.3f, 0.6f, 0.8f, 0.9f, 0.95f, 0.99f}) {
        const auto b = hear(caller(0.0f, 1.0f), {0, f * range});
        monotone &= b.inputs[in::kHearPitch] >= last_pitch - 1e-6f && b.inputs[in::kHearTone] <= last_tone + 1e-6f;
        last_pitch = b.inputs[in::kHearPitch];
        last_tone = b.inputs[in::kHearTone];
        if (f <= 0.3f) CHECK(b.inputs[in::kHearPitch] < -0.95f && b.inputs[in::kHearTone] > 0.95f);
    }
    CHECK(monotone);
    CHECK(last_pitch > -0.05f && last_pitch < 0.0f);  // barely heard: nearly nothing, not a full -1
    CHECK(last_tone < 0.05f && last_tone > 0.0f);
    const auto gone = hear(caller(0.0f, 1.0f), {0, 1.01f * range});
    CHECK(gone.inputs[in::kHearPitch] == 0.0f && gone.inputs[in::kHearTone] == 0.0f);
}

TEST(stones_muffle_shrill_calls_far_more_than_deep_ones_and_fruit_barely) {
    World w(quiet());
    const Vec2 a{60, 80}, b{80, 80};
    CHECK(w.sound_transmission(a, b, 1.0f) == 1.0f);  // open air
    w.add_object(obj::kStone, {70, 80});
    w.run_ticks(1);
    const float shrill = w.sound_transmission(a, b, 1.0f), deep = w.sound_transmission(a, b, 0.0f);
    CHECK(shrill < 0.25f);
    CHECK(deep > 0.6f && deep < 1.0f);
    CHECK(w.sound_transmission({60, 90}, {80, 90}, 1.0f) == 1.0f);  // a line beside the stone
    // A wedged pile (a wall of touching stones) muffles more than a lone stone.
    World p(quiet());
    for (int k = -2; k <= 2; ++k) p.add_object(obj::kStone, {70, 80 + 0.9f * k});
    p.run_ticks(1);
    CHECK(p.sound_transmission(a, b, 1.0f) < 0.5f * shrill);
    CHECK(p.sound_transmission(a, b, 0.0f) < deep);
    // A fruit is small and soft: it hardly matters.
    World f(quiet());
    f.add_object(obj::kFruit, {70, 80});
    f.run_ticks(1);
    CHECK(f.sound_transmission(a, b, 1.0f) > 0.8f && f.sound_transmission(a, b, 1.0f) < 1.0f);
    // Occlusion can be switched off.
    Config off = quiet();
    off.occlusion = false;
    World o(off);
    o.add_object(obj::kStone, {70, 80});
    o.run_ticks(1);
    CHECK(o.sound_transmission(a, b, 1.0f) == 1.0f);
}

TEST(trunks_muffle_strongly_canopies_lightly_and_bodies_a_little) {
    World w(quiet());
    w.add_tree({70, 80}, tree::kFruitTree);
    w.run_ticks(1);
    const float trunk = w.sound_transmission({60, 80}, {80, 80}, 1.0f);
    const float crown = w.sound_transmission({60, 81.5f}, {80, 81.5f}, 1.0f);  // under the leaves, beside the trunk
    CHECK(trunk < 0.2f);
    CHECK(crown > 0.7f && crown < 1.0f);
    CHECK(w.sound_transmission({60, 80}, {80, 80}, 0.0f) > 2.0f * trunk);  // deep sound bends round
    // A body in between takes a little; the caller's and listener's own don't count.
    World b(quiet());
    const uint64_t from = b.add_creature(still(), {60, 40}, 0.0f, 1.0f);
    const uint64_t to = b.add_creature(still(), {80, 40}, 0.0f, 1.0f);
    b.add_creature(still(), {70, 40}, 0.0f, 1.0f);
    b.run_ticks(1);
    const float body = b.sound_transmission({60, 40}, {80, 40}, 1.0f, from, to);
    CHECK(body > 0.7f && body < 0.95f);
    World alone(quiet());
    const uint64_t f2 = alone.add_creature(still(), {60, 40}, 0.0f, 1.0f);
    const uint64_t t2 = alone.add_creature(still(), {80, 40}, 0.0f, 1.0f);
    alone.run_ticks(1);
    CHECK(alone.sound_transmission({60, 40}, {80, 40}, 1.0f, f2, t2) == 1.0f);
}

TEST(a_hill_between_caller_and_listener_casts_an_acoustic_shadow) {
    World w(quiet(true));
    const float s = w.config().world_size, H = w.config().hill_height;
    // The highest ground, then a line across it whose two ends lie low.
    Vec2 top{};
    float best = -1.0f;
    for (float x = 20; x < s - 20; x += 2)
        for (float y = 20; y < s - 20; y += 2)
            if (w.altitude({x, y}) > best) { best = w.altitude({x, y}); top = {x, y}; }
    bool found = false;
    for (int k = 0; k < 16 && !found; ++k) {
        const Vec2 dir = Vec2::from_angle(6.2831853f * k / 16);
        const Vec2 a = top - dir * 24.0f, b = top + dir * 24.0f;
        if ((best - std::max(w.altitude(a), w.altitude(b))) * H < 2.0f) continue;
        found = true;
        const float shrill = w.sound_transmission(a, b, 1.0f), deep = w.sound_transmission(a, b, 0.0f);
        CHECK(shrill < 0.5f);
        CHECK(deep > shrill);
        // Along the same slope, not across the crest: hardly any shadow.
        CHECK(w.sound_transmission(a, a + dir * 2.0f, 1.0f) > 0.9f);
    }
    CHECK(found);
}

TEST(a_stone_ring_hides_a_shrill_caller_from_wolves_but_not_from_kin_inside) {
    auto run = [](bool ring) {
        World w(quiet());
        const Vec2 c{80, 80};
        if (ring) stone_ring(w, c, 2.2f, 15);
        w.add_creature(caller(1.0f, 0.0f), c, 0.0f, 1.0f);
        const uint64_t kin = w.add_creature(still(), c + Vec2{0, 1.1f}, 0.0f, 1.0f);
        w.add_wolf(listening_wolf(), {80, 71}, 0.0f);  // facing +x, the caller 9 units on its left
        w.run_ticks(45);
        struct R { float wolf_heading, kin_hears; };
        return R{w.wolves()[0].heading, w.inspect_brain(kin)->inputs[in::kHearRight] + w.inspect_brain(kin)->inputs[in::kHearLeft]};
    };
    const auto open = run(false), walled = run(true);
    CHECK(open.wolf_heading > 0.3f);                       // heard and turned to
    CHECK(std::fabs(walled.wolf_heading) < 0.25f * open.wolf_heading);  // barely heard through the wall
    CHECK(walled.kin_hears > 0.5f);                        // kin inside still hear clearly
    CHECK(std::fabs(walled.kin_hears - open.kin_hears) < 0.05f);
    // A deep call goes through the same wall far better (diffraction).
    World w(quiet());
    stone_ring(w, {80, 80}, 2.2f, 15);
    w.run_ticks(1);
    CHECK(w.sound_transmission({80, 80}, {80, 71}, 0.0f) > 4.0f * w.sound_transmission({80, 80}, {80, 71}, 1.0f));
}

TEST(the_stats_count_sheltered_calls_as_muffled_and_tone_as_charted) {
    Config cfg = quiet();
    cfg.stats_interval_ticks = 30;
    World w(cfg);
    stone_ring(w, {50, 80}, 2.2f, 15);
    w.add_creature(caller(1.0f, 1.0f), {50, 80}, 0.0f, 1.0f);    // sheltered, harsh
    w.add_creature(caller(1.0f, -1.0f), {120, 80}, 0.0f, 1.0f);  // in the open, smooth
    w.run_ticks(60);
    const StatsSample& s = w.stats().back();
    CHECK(s.sheltered_call_muffling > 0.8f);
    CHECK(s.exposed_call_muffling >= 0.0f && s.exposed_call_muffling < 0.05f);
    CHECK(std::fabs(s.mean_call_tone - 0.5f) < 0.01f);  // one harsh (1), one smooth (0)
    CHECK(s.near_wolf_call_tone == -1.0f);              // no wolves: no sample
}

TEST(a_silent_learner_lays_no_traces_on_call_pitch_or_tone) {
    auto traces = [](bool calls) {
        Config cfg = quiet();
        cfg.learning = true;
        World w(cfg);
        Genome g = calls ? caller(0.5f, 0.0f) : still();
        g.b_out[out::kThrust] = 0.5f;
        g.plasticity = 1.0f;
        for (int i = 0; i < kUsedInputs; ++i) {  // some links, so traces have something to follow
            g.w_direct[static_cast<size_t>(out::kPitch * kInputs + i)] = 0.1f;
            g.w_direct[static_cast<size_t>(out::kTone * kInputs + i)] = 0.1f;
        }
        w.add_creature(g, {80, 80}, 0.0f, 1.0f);
        w.run_ticks(300);
        const Brain& b = w.creatures()[0].brain;
        double pitch_tone = 0.0, thrust = 0.0;
        for (int o : {out::kPitch, out::kTone}) {
            for (int j = 0; j < kMaxHidden; ++j) pitch_tone += std::fabs(b.e_out[static_cast<size_t>(o * kMaxHidden + j)]);
            for (int i = 0; i < kInputs; ++i) pitch_tone += std::fabs(b.e_direct[static_cast<size_t>(o * kInputs + i)]);
        }
        for (int i = 0; i < kInputs; ++i) thrust += std::fabs(b.e_direct[static_cast<size_t>(out::kThrust * kInputs + i)]);
        return std::pair<double, double>{pitch_tone, thrust};
    };
    const auto silent = traces(false), calling = traces(true);
    CHECK(silent.first == 0.0);
    CHECK(silent.second > 0.0);   // it is learning: other actions have traces
    CHECK(calling.first > 0.0);   // a caller's pitch and tone do get credit
}

TEST(learned_amount_averages_over_the_senses_that_exist) {
    Brain b;
    for (int o = 0; o < kOutputs; ++o)
        for (int i = 0; i < kUsedInputs; ++i) b.dw_direct[static_cast<size_t>(o * kInputs + i)] = 1.0f;
    const float expect = static_cast<float>(kOutputs * kUsedInputs) / static_cast<float>(kOutputs * kMaxHidden + kOutputs * kUsedInputs);
    CHECK(std::fabs(b.learned_amount() - expect) < 1e-5f);
}

TEST(a_v17_world_loads_as_v18_and_runs_deterministically) {
    const std::string path = std::string(VELDT_TEST_DATA) + "/world_v17.veldt";
    std::string err;
    auto a = World::load(path, &err);
    CHECK(a.has_value());
    if (!a) { std::printf("  %s\n", err.c_str()); return; }
    CHECK(a->config().seed == 77 && a->config().initial_creatures == 24);
    CHECK(a->config().call_range_low == 58.0f);      // moved off the old 46 default
    CHECK(a->config().occlusion && a->config().occl_trunk == Config{}.occl_trunk);
    CHECK(!a->stats().empty() && a->stats().back().population > 0);
    CHECK(a->stats().back().mean_call_tone == -1.0f && a->stats().back().sheltered_call_muffling == -1.0f);
    CHECK(!a->creatures().empty());
    bool converted = true, pitch_kept = false;
    for (const auto& c : a->creatures()) {
        const Genome& g = c.genome;
        converted &= g.b_out[out::kTone] == 0.0f && c.act[out::kTone] == 0.0f;
        for (int j = 0; j < kMaxHidden; ++j) {
            converted &= g.w_out[static_cast<size_t>(out::kTone * kMaxHidden + j)] == 0.0f;
            converted &= g.w_in[static_cast<size_t>(j * kInputs + in::kHearTone)] == 0.0f;
        }
        for (int i = 0; i < kInputs; ++i) converted &= g.w_direct[static_cast<size_t>(out::kTone * kInputs + i)] == 0.0f;
        for (int o = 0; o < kOutputs; ++o) converted &= g.w_direct[static_cast<size_t>(o * kInputs + in::kHearTone)] == 0.0f;
        pitch_kept |= g.b_out[out::kPitch] != 0.0f;
    }
    CHECK(converted);
    CHECK(pitch_kept);  // the old 8 outputs landed where they belong

    auto b = World::load(path);
    a->run_ticks(600);
    b->run_ticks(300);
    const std::string mid = (std::filesystem::temp_directory_path() / "veldt_v17_mid.veldt").string();
    CHECK(b->save(mid));
    auto c = World::load(mid);
    CHECK(c.has_value());
    if (c) {
        c->run_ticks(300);
        CHECK(c->hash() == a->hash());
    }
    std::remove(mid.c_str());

    const auto f = load_family(std::string(VELDT_TEST_DATA) + "/family_v17.vfam", &err);
    CHECK(f.has_value());
    if (!f) { std::printf("  %s\n", err.c_str()); return; }
    CHECK(f->name == "v17 fixture" && f->genomes.size() == 3);
    for (const auto& g : f->genomes) CHECK(g.b_out[out::kTone] == 0.0f && g.hidden >= 1 && g.size > 0.4f);
    Config cfg;
    cfg.initial_creatures = 6;
    World fw = World::founded(cfg, {f->genomes}, {f->name});
    fw.run_ticks(60);
    CHECK(!fw.creatures().empty());
}
