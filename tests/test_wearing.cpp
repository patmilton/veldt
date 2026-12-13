// Milestone 2.6 Pass 1 (save format v20): renewable wood, stone outcrops,
// pelts and fibre, the narrow coat, the body slot (out::kWear), its senses,
// food that keeps in the cold, and the v19 fixtures.

#include <cmath>
#include <cstdio>
#include <filesystem>

#include "test.hpp"
#include "veldt/family.hpp"
#include "veldt/world.hpp"

using namespace veldt;

namespace {

// An empty field: no creatures, food, animals, weather or loose things
// unless a test adds them.
Config bare() {
    Config cfg;
    cfg.world_size = 160.0f;
    cfg.initial_creatures = 0;
    cfg.initial_food = 0;
    cfg.min_creatures = 0;
    cfg.food_rate_start = cfg.food_rate_end = 0.0f;
    cfg.wolves_enabled = false;
    cfg.grazers_enabled = false;
    cfg.seasons = false;
    cfg.day_night = false;
    cfg.pond_count = 0;
    cfg.stone_count = cfg.branch_count = 0;
    cfg.fruit_rate = 0.0f;
    cfg.curriculum_days = 0.0f;
    cfg.feature_fade_days = 0.0f;
    cfg.terrain = false;
    cfg.learning = false;
    cfg.fruit_trees = cfg.nut_trees = 0;
    cfg.fiber_rate = 0.0f;
    cfg.fire = false;
    return cfg;
}

// Ignores its senses and always does the given actions.
Genome doing(float thrust, bool grab, bool wear) {
    Genome g;
    g.hidden = 1;
    g.w_in.fill(0.0f);
    g.w_direct.fill(0.0f);
    g.w_out.fill(0.0f);
    for (int o = 0; o < kOutputs; ++o) g.b_out[o] = -10.0f;
    g.b_out[out::kThrust] = std::atanh(std::clamp(thrust, -0.29f, 0.999f));
    g.b_out[out::kTurn] = 0.0f;
    g.b_out[out::kGrab] = grab ? 10.0f : -10.0f;
    g.b_out[out::kWear] = wear ? 10.0f : -10.0f;
    g.b_out[out::kReproduce] = -10.0f;
    g.coat = 0.3f;
    return g;
}

const Creature* by_id(const World& w, uint64_t id) {
    for (const auto& c : w.creatures())
        if (c.id == id) return &c;
    return nullptr;
}
const Object* obj_by_id(const World& w, uint64_t id) {
    for (const auto& o : w.objects())
        if (o.id == id) return &o;
    return nullptr;
}
int count_kind(const World& w, uint8_t kind) {
    int n = 0;
    for (const auto& o : w.objects()) n += o.alive && o.kind == kind;
    return n;
}

}  // namespace

TEST(wear_takes_up_what_lies_at_the_feet_and_the_hand_stays_free) {
    World w(bare());
    const uint64_t pelt = w.add_object(obj::kPelt, {80, 80});
    const uint64_t c = w.add_creature(doing(0, true, true), {80, 80}, 0.0f, 1.0f);
    w.run_ticks(3);
    CHECK(by_id(w, c)->worn == pelt);
    CHECK(by_id(w, c)->held == 0);
    // A stone at the mouth now goes into the hand; the pelt stays on.
    const float mouth = by_id(w, c)->radius + 0.35f;
    const uint64_t stone = w.add_object(obj::kStone, {80 + mouth, 80});
    w.run_ticks(3);
    CHECK(by_id(w, c)->worn == pelt);
    CHECK(by_id(w, c)->held == stone);
    CHECK(obj_by_id(w, pelt)->held_by == c && obj_by_id(w, stone)->held_by == c);
}

TEST(wear_moves_the_held_thing_onto_the_body_and_off_lets_it_fall) {
    World w(bare());
    Genome g = doing(0, true, false);
    const uint64_t c = w.add_creature(g, {80, 80}, 0.0f, 1.0f);
    const float mouth = by_id(w, c)->radius + 0.35f;
    const uint64_t fibre = w.add_object(obj::kFiber, {80 + mouth, 80});
    w.run_ticks(2);
    CHECK(by_id(w, c)->held == fibre);
    // Same creature, now wearing: what was in the mouth goes on the body.
    World w2(bare());
    const uint64_t c2 = w2.add_creature(doing(0, true, true), {80, 80}, 0.0f, 1.0f);
    const uint64_t f2 = w2.add_object(obj::kFiber, {80 + mouth, 80});
    w2.run_ticks(2);
    const Creature* k = by_id(w2, c2);
    CHECK(k->worn == f2 || k->held == f2);  // first into the mouth, then onto the body
    w2.run_ticks(2);
    CHECK(by_id(w2, c2)->worn == f2);
    // Wear off: it falls.
    World w3(bare());
    const uint64_t c3 = w3.add_creature(doing(0, false, false), {80, 80}, 0.0f, 1.0f);
    (void)c3;
    const uint64_t p3 = w3.add_object(obj::kPelt, {80, 80});
    w3.run_ticks(3);
    CHECK(obj_by_id(w3, p3)->held_by == 0);
}

TEST(a_pelt_keeps_a_body_warm_in_winter_and_overheats_it_in_summer) {
    Config cfg = bare();
    cfg.seasons = true;
    cfg.year_days = 10.0f;
    cfg.water = true;
    cfg.pond_count = 1;  // thirst runs only with water in the world
    World w(cfg);
    w.clear_ponds();
    w.add_pond({5, 5}, 1.0f);
    w.run_ticks(static_cast<uint64_t>(37.5f * cfg.ticks_per_day()));  // midwinter of year 4 (full cold)
    const uint64_t bare_c = w.add_creature(doing(0, false, false), {30, 80}, 0.0f, 0.9f);
    const uint64_t wrapped = w.add_creature(doing(0, false, true), {120, 80}, 0.0f, 0.9f);
    w.add_object(obj::kPelt, {120, 80});
    w.run_ticks(30 * 40);
    CHECK(by_id(w, wrapped)->worn != 0);
    CHECK(by_id(w, wrapped)->body_temp > by_id(w, bare_c)->body_temp + 0.3f);

    // Midsummer: the same pelt makes its wearer hot and thirsty.
    World s(cfg);
    s.clear_ponds();
    s.add_pond({5, 5}, 1.0f);
    s.run_ticks(static_cast<uint64_t>(32.5f * cfg.ticks_per_day()));  // midsummer, midday
    const uint64_t a = s.add_creature(doing(0, false, false), {30, 80}, 0.0f, 0.9f);
    const uint64_t b = s.add_creature(doing(0, false, true), {120, 80}, 0.0f, 0.9f);
    s.add_object(obj::kPelt, {120, 80});
    s.run_ticks(30 * 60);
    CHECK(by_id(s, b)->body_temp > by_id(s, a)->body_temp + 0.2f);
    CHECK(by_id(s, b)->hydration < by_id(s, a)->hydration);
}

TEST(the_narrow_coat_eases_in_and_leaves_little_genetic_warmth) {
    Config cfg = bare();
    cfg.seasons = true;
    World w(cfg);
    CHECK(std::fabs(w.coat_band_now() - 1.0f) < 1e-4f);
    w.run_ticks(static_cast<uint64_t>(37.5f * cfg.ticks_per_day()));
    CHECK(std::fabs(w.coat_band_now() - cfg.coat_band) < 1e-4f);
    Genome thin = doing(0, false, false), thick = thin;
    thick.coat = 1.0f;
    const uint64_t a = w.add_creature(thin, {30, 30}, 0.0f, 0.8f);
    const uint64_t b = w.add_creature(thick, {130, 30}, 0.0f, 0.8f);
    w.run_ticks(30 * 40);
    const float gap = by_id(w, b)->body_temp - by_id(w, a)->body_temp;
    CHECK(gap > 0.05f && gap < 0.25f);  // was more than 0.5 with the full coat
}

TEST(a_raw_pelt_rots_but_a_cured_one_outlasts_its_maker) {
    Config cfg = bare();
    World w(cfg);
    const uint64_t lying = w.add_object(obj::kPelt, {40, 40});
    // A short-lived wearer that needs no food: cures its pelt, then dies of
    // old age and drops it.
    cfg.lifespan_days = 1.4f;
    cfg.base_metabolism = 0.02f;
    cfg.vision_cost = cfg.neuron_cost = 0.0f;
    World v(cfg);
    const uint64_t c = v.add_creature(doing(0, false, true), {80, 80}, 0.0f, 1.0f);
    const uint64_t worn = v.add_object(obj::kPelt, {80, 80});
    v.run_ticks(static_cast<uint64_t>(1.2f * cfg.ticks_per_day()));
    CHECK(by_id(v, c) && by_id(v, c)->worn == worn);
    CHECK(obj_by_id(v, worn)->cure > 0.99f);
    CHECK(obj_by_id(v, worn)->condition > 0.6f);

    w.run_ticks(static_cast<uint64_t>(1.6f * cfg.ticks_per_day()));
    CHECK(obj_by_id(w, lying) == nullptr);  // rotted away
    v.run_ticks(static_cast<uint64_t>(3.0f * cfg.ticks_per_day()));
    CHECK(by_id(v, c) == nullptr);  // its maker is dead
    const Object* p = obj_by_id(v, worn);
    CHECK(p != nullptr && p->held_by == 0 && p->condition > 0.4f);  // still there, a whole season on
}

TEST(pelts_come_only_from_kills) {
    Config cfg = bare();
    cfg.grazers_enabled = true;
    cfg.min_grazers = 0;
    cfg.grazers_from_day = 0.0f;
    cfg.grazer_lifespan_days = 0.02f;
    World w(cfg);
    WolfGenome still;
    still.b_out[wout::kThrust] = 0.0f;
    w.add_grazer(still, {80, 80}, 0.0f);
    w.run_ticks(30 * 5);
    CHECK(w.grazers().empty());           // died of old age
    CHECK(count_kind(w, obj::kPelt) == 0);
    // A grazer a creature bites to death leaves a hide.
    cfg.grazer_lifespan_days = 6.0f;
    World h(cfg);
    Genome biter = doing(0, false, false);
    biter.b_out[out::kBite] = 10.0f;
    h.add_creature(biter, {80, 80}, 0.0f, 1.0f);
    h.add_grazer(still, {80 + 0.8f + 0.9f, 80}, 0.0f);
    for (int t = 0; t < 30 * 5 && !h.grazers().empty(); ++t) h.step();
    CHECK(h.grazers().empty());
    CHECK(count_kind(h, obj::kPelt) == 1);
}

TEST(trees_shed_wood_and_fibre_and_it_comes_back) {
    Config cfg = bare();
    cfg.fruit_trees = 0;
    cfg.nut_trees = 6;
    cfg.windfall_rate = 4.0f;
    cfg.fiber_rate = 2.0f;
    World w(cfg);
    CHECK(count_kind(w, obj::kBranch) == 0);  // as after a wildfire: no wood about
    w.run_ticks(static_cast<uint64_t>(1.5f * cfg.ticks_per_day()));
    const int b = count_kind(w, obj::kBranch);
    CHECK(b >= 6);
    CHECK(b <= static_cast<int>(w.trees().size()) * cfg.windfall_cap);  // capped near each tree
    CHECK(count_kind(w, obj::kFiber) > 0);
    // Without renewable wood, nothing comes back.
    cfg.renewable_wood = false;
    World off(cfg);
    off.run_ticks(static_cast<uint64_t>(1.5f * cfg.ticks_per_day()));
    CHECK(count_kind(off, obj::kBranch) == 0);
}

TEST(stones_cluster_in_outcrops_on_high_ground) {
    Config cfg;
    cfg.seed = 5;
    cfg.initial_creatures = 0;
    cfg.wolves_enabled = cfg.grazers_enabled = false;
    World w(cfg);
    cfg.stone_outcrops = false;
    World even(cfg);
    auto mean_alt = [](const World& x) {
        double h = 0; int n = 0;
        for (const auto& o : x.objects())
            if (o.kind == obj::kStone) { h += x.altitude(o.pos); ++n; }
        return n ? h / n : 0.0;
    };
    CHECK(count_kind(w, obj::kStone) == cfg.stone_count);
    CHECK(mean_alt(w) > mean_alt(even) + 0.1);
}

TEST(food_keeps_longer_in_the_cold) {
    Config cfg = bare();
    cfg.seasons = true;
    cfg.year_days = 10.0f;
    World w(cfg);
    w.run_ticks(static_cast<uint64_t>(37.0f * cfg.ticks_per_day()));  // deep winter
    w.add_food({50, 50});
    w.run_ticks(static_cast<uint64_t>(cfg.food_lifetime_days * cfg.ticks_per_day()));
    CHECK(w.food().size() == 1);  // would have rotted by now in mild weather
    CHECK(w.food()[0].age_s < 0.7f * cfg.food_lifetime_days * cfg.seconds_per_day);
}

TEST(soft_things_and_what_is_worn_are_sensed) {
    World w(bare());
    const uint64_t c = w.add_creature(doing(0, false, true), {80, 80}, 0.0f, 1.0f);
    w.add_object(obj::kPelt, {80, 80});
    w.add_object(obj::kFiber, {86, 83});  // ahead, to the left (+y is left of +x heading)
    w.run_ticks(3);
    const auto snap = w.inspect_brain(c);
    CHECK(snap.has_value());
    if (!snap) return;
    CHECK(snap->inputs[in::kWornInsulation] > 0.7f);
    CHECK(snap->inputs[in::kSoftLeft] > snap->inputs[in::kSoftRight]);
    CHECK(snap->inputs[in::kSoftLeft] > 0.0f);
}

TEST(a_v19_world_loads_as_v20_and_runs_deterministically) {
    const std::string path = std::string(VELDT_TEST_DATA) + "/world_v19.veldt";
    std::string err;
    auto a = World::load(path, &err);
    CHECK(a.has_value());
    if (!a) { std::printf("  %s\n", err.c_str()); return; }
    CHECK(a->config().seed == 77 && a->config().initial_creatures == 24);
    CHECK(a->config().world_size == 160.0f);                     // the old map keeps its size
    CHECK(a->config().food_rate_end == 19.0f);
    CHECK(a->config().wearing && a->config().renewable_wood);    // v20 fields get their defaults
    CHECK(a->config().coat_band_from_day > 0.5f);                // the narrow coat eases in from now
    CHECK(!a->creatures().empty() && !a->stats().empty());
    for (const auto& c : a->creatures()) {
        CHECK(c.worn == 0);
        CHECK(c.genome.b_out[out::kWear] < -1.0f);               // wears nothing until it evolves to
        CHECK(c.genome.w_in[static_cast<size_t>(in::kSoftLeft)] == 0.0f);
    }
    for (const auto& o : a->objects()) CHECK(o.condition == 1.0f && o.cure == 0.0f);

    auto b = World::load(path);
    a->run_ticks(600);
    b->run_ticks(300);
    const std::string mid = (std::filesystem::temp_directory_path() / "veldt_v19_mid.veldt").string();
    CHECK(b->save(mid));
    auto c = World::load(mid);
    CHECK(c.has_value());
    if (c) {
        c->run_ticks(300);
        CHECK(c->hash() == a->hash());
    }
    std::remove(mid.c_str());

    const auto f = load_family(std::string(VELDT_TEST_DATA) + "/family_v19.vfam", &err);
    CHECK(f.has_value());
    if (!f) { std::printf("  %s\n", err.c_str()); return; }
    CHECK(f->name == "v19 fixture" && f->genomes.size() == 3);
    for (const auto& g : f->genomes) CHECK(g.b_out[out::kWear] < -1.0f && g.hidden >= 1);
    Config cfg;
    cfg.initial_creatures = 6;
    World fw = World::founded(cfg, {f->genomes}, {f->name});
    fw.run_ticks(60);
    CHECK(!fw.creatures().empty());
}

TEST(a_fresh_220_world_is_the_same_on_one_thread_or_four) {
    Config cfg;
    cfg.seed = 2026;
    cfg.wolves_from_day = 0.0f;
    cfg.grazers_from_day = 0.0f;
    World a(cfg), b(cfg);
    b.set_threads(4);
    for (int k = 0; k < 3; ++k) {
        a.run_ticks(200);
        b.run_ticks(200);
        CHECK(a.hash() == b.hash());
    }
    CHECK(a.config().world_size == 220.0f);
}
