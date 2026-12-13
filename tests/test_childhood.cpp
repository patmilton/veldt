// Childhood (save format v15): small newborns that grow, chill fast and can
// suckle from kin; young-species protection; the founding food fade; and
// loading v14 worlds.

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <filesystem>
#include <string>

#include "test.hpp"
#include "veldt/world.hpp"

using namespace veldt;

namespace {

Config nursery() {
    Config cfg;
    cfg.initial_creatures = 0;
    cfg.initial_food = 0;
    cfg.min_creatures = 0;
    cfg.reseed = false;
    cfg.food_rate_start = cfg.food_rate_end = 0.0f;
    cfg.wolves_enabled = false;
    cfg.grazers_enabled = false;
    cfg.seasons = false;
    cfg.day_night = false;
    cfg.pond_count = 0;
    cfg.water = false;
    cfg.stone_count = cfg.branch_count = 0;
    cfg.curriculum_days = 0.0f;
    cfg.food_fade_days = 0.0f;
    cfg.feature_fade_days = 0.0f;
    cfg.terrain = false;
    cfg.learning = false;
    cfg.fruit_trees = cfg.nut_trees = 0;
    cfg.fire = false;
    cfg.wind = false;
    return cfg;
}

Genome doing(float thrust, bool bite, bool rest, bool breed = false) {
    Genome g;
    g.hidden = 1;
    g.size = 1.0f;
    for (int o = 0; o < kOutputs; ++o) g.b_out[o] = -10.0f;
    g.b_out[out::kThrust] = std::atanh(std::clamp(thrust, -0.29f, 0.999f));
    g.b_out[out::kTurn] = 0.0f;
    g.b_out[out::kBite] = bite ? 10.0f : -10.0f;
    g.b_out[out::kRest] = rest ? 10.0f : -10.0f;
    g.b_out[out::kReproduce] = breed ? 10.0f : -10.0f;
    return g;
}

Genome stranger_of(Genome g) {
    for (auto& k : g.kin_tag) k += 3.0f;
    return g;
}

const Creature* by_id(const World& w, uint64_t id) {
    for (const auto& c : w.creatures())
        if (c.id == id) return &c;
    return nullptr;
}

}  // namespace

TEST(a_newborn_is_small_and_grows_to_its_adult_body) {
    Config cfg = nursery();
    cfg.maturity_days = 0.5f;  // the pre-v21 childhood (nobody eats here)
    World w(cfg);
    const Genome g = doing(0.0f, false, true);
    const uint64_t mum = w.add_creature(g, {40, 40}, 0.0f, 0.9f);
    const uint64_t kid = w.add_creature(g, {80, 80}, 0.0f, 0.9f, 1, mum);
    const Creature* m = by_id(w, mum);
    const Creature* k = by_id(w, kid);
    CHECK(w.growth_of(*m) == 1.0f && w.growth_of(*k) == 0.0f);
    CHECK(std::fabs(k->radius - cfg.juvenile_size * m->radius) < 1e-4f);
    CHECK(k->max_health < 0.35f * m->max_health && k->capacity < m->capacity);
    const int mat = static_cast<int>(cfg.maturity_days * cfg.ticks_per_day());
    w.run_ticks(static_cast<uint64_t>(mat / 2));
    k = by_id(w, kid);
    CHECK(k != nullptr);
    if (!k) return;
    const float half = k->radius;
    CHECK(half > cfg.juvenile_size * 0.8f + 0.05f && half < 0.8f - 0.05f);
    w.run_ticks(static_cast<uint64_t>(mat / 2 + 5));
    k = by_id(w, kid);
    m = by_id(w, mum);
    CHECK(k && m && k->radius == m->radius && k->capacity == m->capacity && k->max_health == m->max_health);
}

TEST(a_child_born_to_a_parent_is_small_and_keeps_its_gift) {
    Config cfg = nursery();
    cfg.maturity_days = 0.01f;
    cfg.sexual = false;
    cfg.mut_body_sigma = 0.0f;  // the child's adult size = the mother's, so its store size is known
    World w(cfg);
    const uint64_t mum = w.add_creature(doing(0.0f, false, false, true), {80, 80}, 0.0f, 1.0f);
    const float before = by_id(w, mum)->energy;
    w.run_ticks(static_cast<uint64_t>(cfg.maturity_days * cfg.ticks_per_day()) + 3);
    CHECK(w.creatures().size() >= 2);
    const Creature* kid = nullptr;
    for (const auto& c : w.creatures())
        if (c.parent_id == mum) { kid = &c; break; }
    CHECK(kid != nullptr);
    if (!kid) return;
    const Creature* m = by_id(w, mum);
    CHECK(kid->radius < 0.7f * m->radius);
    // Nothing was made from nothing: the child holds at most what was given.
    CHECK(kid->energy + kid->fat <= (before - m->energy) * cfg.repro_efficiency + 1e-3f);
    CHECK(kid->energy > 0.8f * kid->capacity);  // the small store still holds the gift (any excess goes to fat)
}

TEST(a_newborn_chills_faster_and_a_relative_warms_it_more) {
    Config cfg = nursery();
    World w(cfg);
    const Genome g = doing(0.0f, false, true);
    // An adult alone, and a child alone of the same genes.
    const uint64_t adult = w.add_creature(g, {20, 20}, 0.0f, 0.9f);
    const uint64_t lone = w.add_creature(g, {60, 20}, 0.0f, 0.9f, 1, adult);
    // A child pressed against its kin, and a child pressed against a stranger.
    const uint64_t kin = w.add_creature(g, {20, 100}, 0.0f, 0.9f);
    const uint64_t a = w.add_creature(g, {21.3f, 100}, 0.0f, 0.9f, 1, kin);
    const uint64_t odd = w.add_creature(stranger_of(g), {100, 100}, 0.0f, 0.9f);
    const uint64_t b = w.add_creature(g, {101.3f, 100}, 0.0f, 0.9f, 1, odd);
    w.run_ticks(300);
    const Creature *ad = by_id(w, adult), *lo = by_id(w, lone), *ca = by_id(w, a), *cb = by_id(w, b);
    CHECK(ad && lo && ca && cb);
    if (!ad || !lo || !ca || !cb) return;
    CHECK(lo->body_temp < ad->body_temp - 0.02f);
    CHECK(ca->body_temp > cb->body_temp + 0.02f);
    CHECK(cb->body_temp > lo->body_temp);  // any touching body still helps
}

TEST(a_biting_child_suckles_from_a_still_relative_but_not_a_stranger) {
    Config cfg = nursery();
    cfg.temperature = false;
    auto trial = [&](bool related, float* child_gain, float* adult_loss) {
        World w(cfg);
        const Genome adult_g = doing(0.0f, false, true);
        const uint64_t mum = w.add_creature(related ? adult_g : stranger_of(adult_g), {81.2f, 80}, 0.0f, 0.85f);
        const uint64_t kid = w.add_creature(doing(0.0f, true, false), {80, 80}, 0.0f, 0.3f, 1, mum);
        const float k0 = by_id(w, kid)->energy, m0 = by_id(w, mum)->energy;
        w.run_ticks(30);
        *child_gain = by_id(w, kid)->energy - k0;
        *adult_loss = m0 - by_id(w, mum)->energy;
    };
    float kg = 0, ml = 0, sg = 0, sl = 0;
    trial(true, &kg, &ml);
    trial(false, &sg, &sl);
    CHECK(kg > 0.5f);              // milk outweighs the cost of biting
    CHECK(ml > kg);                // and some is lost on the way
    CHECK(sg < 0.0f);              // a stranger gives nothing
    CHECK(sl < 1.0f);
}

TEST(a_well_fed_adult_biting_a_hungry_child_of_its_kin_feeds_it) {
    Config cfg = nursery();
    cfg.temperature = false;
    World w(cfg);
    const uint64_t mum = w.add_creature(doing(0.0f, true, false), {80, 80}, 0.0f, 0.85f);
    const uint64_t kid = w.add_creature(doing(0.0f, false, true, false), {81.2f, 80}, 0.0f, 0.2f, 1, mum);
    const float k0 = by_id(w, kid)->energy;
    w.run_ticks(30);
    CHECK(by_id(w, kid)->energy > k0 + 1.5f);
}

TEST(a_newborn_species_gets_a_fading_margin_while_small) {
    Config cfg = nursery();
    cfg.species_protect_days = 0.5f;
    cfg.temperature = false;
    auto energy_after = [&](float margin, float* got_margin) {
        Config c = cfg;
        c.species_protect_margin = margin;
        World w(c);
        const uint64_t id = w.add_creature(doing(0.0f, false, true), {80, 80}, 0.0f, 0.9f);
        w.run_ticks(static_cast<uint64_t>(c.census_every_ticks) + 300);
        const Creature* cr = by_id(w, id);
        *got_margin = w.species_margin_of(cr->species);
        return cr->energy;
    };
    float m_on = 0, m_off = 0;
    const float e_on = energy_after(0.12f, &m_on), e_off = energy_after(0.0f, &m_off);
    CHECK(m_on > 0.08f && m_on <= 0.12f && m_off == 0.0f);
    CHECK(e_on > e_off);

    // A big species gets nothing, and the margin is gone after protect_days.
    World w(cfg);
    for (int i = 0; i < cfg.species_protect_members + 5; ++i)
        w.add_creature(doing(0.0f, false, true), {10.0f + 6.0f * static_cast<float>(i), 80}, 0.0f, 0.9f);
    w.run_ticks(static_cast<uint64_t>(cfg.census_every_ticks) + 1);
    CHECK(w.species_margin_of(w.creatures()[0].species) == 0.0f);
    World s(cfg);
    const uint64_t id = s.add_creature(doing(0.0f, false, true), {80, 80}, 0.0f, 0.9f);
    s.run_ticks(3000);  // born at the first census (day 0.25), protected until day 0.75
    const Creature* c = by_id(s, id);
    CHECK(c && s.species_margin_of(c->species) == 0.0f);
}

TEST(founding_food_fades_on_its_own_clock) {
    Config cfg = nursery();
    cfg.seconds_per_day = 2.0f;
    cfg.food_rate_start = 40.0f;
    cfg.food_rate_end = 19.0f;
    cfg.curriculum_days = 8.0f;
    cfg.food_fade_days = 15.0f;
    cfg.max_food = 50;
    World w(cfg);
    CHECK(std::fabs(w.food_rate() - 40.0f) < 1e-3f);
    w.run_ticks(static_cast<uint64_t>(7.5f * cfg.ticks_per_day()));
    CHECK(std::fabs(w.food_rate() - 29.5f) < 0.2f);  // the curriculum alone would be near 20
    w.run_ticks(static_cast<uint64_t>(8.0f * cfg.ticks_per_day()));
    CHECK(std::fabs(w.food_rate() - 19.0f) < 1e-3f);
}

TEST(a_v14_world_loads_as_v16_and_runs_deterministically) {
    const std::string path = std::string(VELDT_TEST_DATA) + "/world_v14.veldt";
    std::string err;
    auto a = World::load(path, &err);
    CHECK(a.has_value());
    if (!a) { std::printf("  %s\n", err.c_str()); return; }
    CHECK(a->config().seed == 77 && a->config().initial_creatures == 24);
    CHECK(a->config().food_fade_days == 0.0f);  // keeps the curriculum clock it began with
    CHECK(a->config().juvenile_size == Config{}.juvenile_size && a->config().nurse_rate == Config{}.nurse_rate);
    CHECK(!a->stats().empty() && a->stats().back().juvenile_huddle_share == -1.0f && a->stats().back().juveniles == 0);
    CHECK(a->stats().back().population > 0 && a->stats().back().day > 0.0f);
    CHECK(!a->creatures().empty());
    auto b = World::load(path);
    a->run_ticks(600);
    b->run_ticks(300);
    const std::string mid = (std::filesystem::temp_directory_path() / "veldt_v14_mid.veldt").string();
    CHECK(b->save(mid));
    auto c = World::load(mid);
    CHECK(c.has_value());
    if (c) {
        c->run_ticks(300);
        CHECK(c->hash() == a->hash());
    }
    std::remove(mid.c_str());
}
