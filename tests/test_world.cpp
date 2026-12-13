#include "test.hpp"
#include "veldt/world.hpp"

using namespace veldt;

namespace {

// An empty arena: no food growth, no starting creatures, no reseeding.
Config empty_config() {
    Config cfg;
    cfg.initial_creatures = 0;
    cfg.initial_food = 0;
    cfg.min_creatures = 0;
    cfg.food_rate_start = 0.0f;
    cfg.food_rate_end = 0.0f;
    cfg.wolves_enabled = false;
    cfg.grazers_enabled = false;
    cfg.water = cfg.temperature = cfg.day_night = cfg.objects = cfg.terrain = false;
    return cfg;
}

// A genome whose brain ignores its senses and always does the given actions.
Genome scripted(float thrust, float bite, float rest, float reproduce) {
    Genome g;  // all weights zero
    g.hidden = 1;
    g.b_out[out::kThrust] = std::atanh(std::clamp(thrust, -0.29f, 0.999f));
    g.b_out[out::kTurn] = 0.0f;
    g.b_out[out::kBite] = bite > 0.5f ? 10.0f : -10.0f;
    g.b_out[out::kGrab] = -10.0f;
    g.b_out[out::kSignal] = -10.0f;
    g.b_out[out::kRest] = rest > 0.5f ? 10.0f : -10.0f;
    g.b_out[out::kReproduce] = reproduce > 0.5f ? 10.0f : -10.0f;
    return g;
}

}  // namespace

TEST(world_same_seed_is_deterministic) {
    Config cfg;
    cfg.seed = 123;
    World a(cfg), b(cfg);
    a.run_ticks(3000);
    b.run_ticks(3000);
    CHECK(a.hash() == b.hash());
    CHECK(a.creatures().size() == b.creatures().size());
    CHECK(a.total_births() == b.total_births());
}

TEST(world_different_seeds_diverge) {
    Config c1, c2;
    c1.seed = 1;
    c2.seed = 2;
    World a(c1), b(c2);
    a.run_ticks(300);
    b.run_ticks(300);
    CHECK(a.hash() != b.hash());
}

TEST(world_starving_creature_dies) {
    World w(empty_config());
    w.add_creature(scripted(1.0f, 0, 0, 0), {80, 80}, 0, 0.1f);
    float last = w.creatures()[0].energy;
    bool decreasing = true;
    for (int t = 0; t < 30 * 60 && !w.creatures().empty(); ++t) {
        w.step();
        if (!w.creatures().empty()) {
            decreasing &= w.creatures()[0].energy < last;
            last = w.creatures()[0].energy;
        }
    }
    CHECK(decreasing);
    CHECK(w.creatures().empty());
}

TEST(world_resting_saves_energy) {
    World w(empty_config());
    w.add_creature(scripted(1.0f, 0, 0, 0), {40, 80}, 0, 0.9f);
    w.add_creature(scripted(1.0f, 0, 1, 0), {120, 80}, 3.14f, 0.9f);
    w.run_ticks(300);
    CHECK(w.creatures().size() == 2);
    CHECK(w.creatures()[1].energy > w.creatures()[0].energy);
}

TEST(world_biting_eats_food_in_front) {
    World w(empty_config());
    w.add_creature(scripted(0.0f, 1, 0, 0), {80, 80}, 0.0f, 0.5f);
    const float r = w.creatures()[0].radius;
    w.add_food({80 + r + 0.3f, 80});   // right at the mouth
    w.add_food({80 - r - 2.0f, 80});   // behind: must not be eaten
    const float before = w.creatures()[0].energy;
    w.step();
    CHECK(w.food().size() == 1);
    CHECK(w.creatures()[0].food_eaten == 1);
    CHECK(w.creatures()[0].energy > before);
    CHECK(w.food()[0].pos.x < 80);
}

TEST(world_not_biting_eats_nothing) {
    World w(empty_config());
    w.add_creature(scripted(0.0f, 0, 0, 0), {80, 80}, 0.0f, 0.5f);
    w.add_food({80 + w.creatures()[0].radius + 0.3f, 80});
    w.run_ticks(10);
    CHECK(w.food().size() == 1);
}

TEST(world_reproduction_makes_mutated_child) {
    Config cfg = empty_config();
    cfg.repro_energy_fraction = 0.3f;  // still fed enough after waiting to mature
    cfg.maturity_days = 0.5f;          // the pre-v21 childhood: a scripted forager-less adult cannot wait a full day
    World w(cfg);
    w.add_creature(scripted(0.0f, 0, 1, 1), {80, 80}, 0.0f, 1.0f);
    // Too young to breed at first.
    w.run_ticks(30);
    CHECK(w.creatures().size() == 1);
    const auto maturity_ticks = static_cast<uint64_t>(cfg.maturity_days * cfg.ticks_per_day());
    w.run_ticks(maturity_ticks);
    CHECK(w.creatures().size() >= 2);
    if (w.creatures().size() >= 2) {
        const auto& parent = w.creatures()[0];
        const auto& child = w.creatures()[1];
        CHECK(child.generation == parent.generation + 1);
        CHECK(child.parent_id == parent.id);
        CHECK(child.genome.distance(parent.genome) > 0.0f);
        CHECK(child.energy > 0.0f);
        CHECK(parent.children >= 1);
    }
}

TEST(world_population_capped) {
    Config cfg = empty_config();
    cfg.max_creatures = 5;
    cfg.repro_cooldown_s = 0.0f;
    cfg.repro_energy_fraction = 0.0f;
    cfg.maturity_days = 0.0f;
    cfg.mut_weight_prob = 0.0f;
    cfg.mut_weight_reset_prob = 0.0f;
    World w(cfg);
    w.add_creature(scripted(0.0f, 0, 1, 1), {80, 80}, 0.0f, 1.0f);
    w.run_ticks(60);
    CHECK(static_cast<int>(w.creatures().size()) <= cfg.max_creatures);
}

TEST(world_reseeds_when_empty) {
    Config cfg = empty_config();
    cfg.min_creatures = 10;
    World w(cfg);
    w.run_ticks(20);
    CHECK(w.creatures().size() == 10);
    CHECK(w.total_reseeds() == 10);
}

TEST(world_bodies_do_not_overlap_much) {
    World w(empty_config());
    w.add_creature(scripted(1.0f, 0, 0, 0), {80, 80}, 0.0f, 1.0f);
    w.add_creature(scripted(1.0f, 0, 0, 0), {84, 80}, 3.14159f, 1.0f);
    w.run_ticks(60);
    const auto& a = w.creatures()[0];
    const auto& b = w.creatures()[1];
    CHECK((a.pos - b.pos).len() > 0.8f * (a.radius + b.radius));
}

TEST(world_creatures_stay_inside_walls) {
    Config cfg;
    cfg.seed = 5;
    World w(cfg);
    for (int t = 0; t < 1500; ++t) {
        w.step();
        for (const auto& c : w.creatures()) {
            CHECK(c.pos.x >= 0 && c.pos.x <= cfg.world_size);
            CHECK(c.pos.y >= 0 && c.pos.y <= cfg.world_size);
        }
        if (vt::failures()) break;
    }
}

TEST(world_records_stats) {
    Config cfg;
    World w(cfg);
    w.run_ticks(static_cast<uint64_t>(cfg.stats_interval_ticks) * 3);
    CHECK(w.stats().size() == 3);
    CHECK(w.stats().back().population > 0);
}

TEST(two_willing_creatures_that_touch_have_a_child_together) {
    Config cfg = empty_config();
    cfg.repro_energy_fraction = 0.3f;
    cfg.maturity_days = 0.5f;  // the pre-v21 childhood (no food here to wait a full day on)
    World w(cfg);
    const Genome g = scripted(0.0f, 0, 1, 1);
    w.add_creature(g, {80, 80}, 0.0f, 1.0f);
    w.add_creature(g, {81.8f, 80}, 3.14159f, 1.0f);
    w.run_ticks(static_cast<uint64_t>(cfg.maturity_days * cfg.ticks_per_day()) + 30);
    CHECK(w.creatures().size() == 3);  // one shared child, not two
    if (w.creatures().size() == 3) {
        const Creature& child = w.creatures()[2];
        CHECK(child.parent2_id != 0);
        CHECK(child.parent_id != child.parent2_id);
        CHECK(w.creatures()[0].mates == 1 && w.creatures()[1].mates == 1);
    }
}

TEST(crossover_takes_each_neuron_from_one_parent) {
    Rng rng(5);
    Genome a = Genome::random(rng), b = Genome::random(rng);
    const Genome c = Genome::cross(a, b, rng);
    int from_a = 0, from_b = 0;
    for (int j = 0; j < kMaxHidden; ++j) {
        const bool fa = c.b_hidden[j] == a.b_hidden[j] && c.w_in[j * kInputs] == a.w_in[j * kInputs];
        const bool fb = c.b_hidden[j] == b.b_hidden[j] && c.w_in[j * kInputs] == b.w_in[j * kInputs];
        CHECK(fa || fb);
        from_a += fa;
        from_b += fb;
    }
    CHECK(from_a > 0 && from_b > 0);
    CHECK(std::fabs(c.kin_tag[0] - 0.5f * (a.kin_tag[0] + b.kin_tag[0])) < 1e-5f);
}

TEST(seasons_change_food_growth_and_are_sensed) {
    Config cfg = empty_config();
    cfg.food_rate_start = cfg.food_rate_end = 10.0f;
    cfg.curriculum_days = 0.0f;
    cfg.hard_year_chance = 0.0f;
    cfg.year_days = 1.0f;
    World w(cfg);
    w.run_ticks(static_cast<uint64_t>(0.25f * cfg.ticks_per_day()));  // midsummer
    CHECK(w.warmth() > 0.99f);
    CHECK(std::fabs(w.food_rate() - 10.0f * (1.0f + cfg.season_strength)) < 0.1f);
    w.run_ticks(static_cast<uint64_t>(0.5f * cfg.ticks_per_day()));   // midwinter
    CHECK(w.warmth() < -0.99f);
    // (A new world's first winters are milder.)
    CHECK(w.winter_ramp() > 0.4f && w.winter_ramp() < 0.6f);
    CHECK(std::fabs(w.food_rate() - 10.0f * (1.0f - cfg.season_strength * w.winter_ramp())) < 0.1f);
    CHECK(w.year() == 0);
    w.run_ticks(static_cast<uint64_t>(0.5f * cfg.ticks_per_day()));
    CHECK(w.year() == 1);
    // From the fourth year on, winters bite in full.
    w.run_ticks(static_cast<uint64_t>(2.5f * cfg.ticks_per_day()));  // midwinter, year 4
    CHECK(w.winter_ramp() == 1.0f);
    CHECK(std::fabs(w.food_rate() - 10.0f * (1.0f - cfg.season_strength)) < 0.1f);
}

TEST(seasons_fade_in_over_the_curriculum) {
    Config cfg = empty_config();
    cfg.food_rate_start = cfg.food_rate_end = 10.0f;
    cfg.year_days = 1.0f;
    cfg.curriculum_days = 8.0f;
    World w(cfg);
    w.run_ticks(static_cast<uint64_t>(0.25f * cfg.ticks_per_day()));  // midsummer of year 1, early curriculum
    CHECK(w.food_rate() < 10.0f * (1.0f + 0.1f * cfg.season_strength));
}

TEST(two_moderately_fed_creatures_can_mate_below_solo_threshold) {
    Config cfg = empty_config();
    cfg.repro_energy_fraction = 0.85f;
    cfg.mate_energy_fraction = 0.5f;
    cfg.maturity_days = 0.0f;
    cfg.curriculum_days = 0.0f;
    World w(cfg);
    const Genome g = scripted(0.0f, 0, 1, 1);
    const uint64_t a = w.add_creature(g, {80, 80}, 0.0f, 0.65f);
    const uint64_t b = w.add_creature(g, {81.8f, 80}, 3.14159f, 0.65f);
    const uint64_t solo = w.add_creature(g, {20, 20}, 0.0f, 0.65f);
    w.run_ticks(5);
    CHECK(w.creatures().size() == 4);  // pair had one shared child; solo did not breed
    const Creature* child = nullptr;
    for (const auto& c : w.creatures()) {
        if (c.id != a && c.id != b && c.id != solo) child = &c;
        if (c.id == solo) CHECK(c.children == 0);
    }
    CHECK(child != nullptr);
    if (child) {
        CHECK(child->parent2_id != 0);
        CHECK((child->parent_id == a && child->parent2_id == b) || (child->parent_id == b && child->parent2_id == a));
    }
}

TEST(inspect_brain_reads_senses_without_changing_world) {
    Config cfg = empty_config();
    World a(cfg), b(cfg);
    const Genome g = scripted(0.5f, 1, 0, 0);
    const uint64_t id = a.add_creature(g, {80, 80}, 0.0f, 0.8f);
    b.add_creature(g, {80, 80}, 0.0f, 0.8f);
    a.add_food({85, 80});
    b.add_food({85, 80});
    a.run_ticks(3);
    b.run_ticks(3);
    const auto snap = a.inspect_brain(id);
    CHECK(snap.has_value());
    if (snap) {
        CHECK(snap->id == id);
        CHECK(snap->inputs[in::kFoodSector0 + 2] > 0.3f);  // food straight ahead
        CHECK(snap->act[out::kBite] > 0.5f);
    }
    a.run_ticks(30);
    b.run_ticks(30);
    CHECK(a.hash() == b.hash());
}
