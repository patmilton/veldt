// Saved families, worlds founded from them, and extinction.

#include <cstdio>
#include <filesystem>

#include "test.hpp"
#include "veldt/family.hpp"
#include "veldt/world.hpp"

using namespace veldt;

TEST(family_file_round_trip) {
    Rng rng(3);
    FamilyFile f;
    f.name = "Riverside";
    f.from_day = 12.5f;
    f.generation = 40;
    f.hue = 120.0f;
    for (int i = 0; i < 5; ++i) f.genomes.push_back(Genome::random(rng));
    const auto path = (std::filesystem::temp_directory_path() / "veldt_test.vfam").string();
    CHECK(save_family(path, f));
    std::string err;
    const auto g = load_family(path, &err);
    CHECK(g.has_value());
    CHECK(g->name == "Riverside" && g->generation == 40 && g->genomes.size() == 5);
    CHECK(g->genomes[3].distance(f.genomes[3]) == 0.0f);
    std::remove(path.c_str());
    CHECK(!load_family(path, &err).has_value());
}

TEST(saved_family_holds_kin_not_strangers) {
    Config cfg;
    cfg.seed = 4;
    World w(cfg);
    const auto& c = w.creatures().front();
    // At the start every creature has its own random genome: its family is itself.
    CHECK(w.relatives_of(c.id, false).size() == 1);
    CHECK(w.relatives_of(999999999, false).empty());
}

TEST(founded_world_settles_each_family_apart) {
    Rng rng(5);
    std::vector<std::vector<Genome>> fams(2);
    for (auto& f : fams)
        for (int i = 0; i < 3; ++i) f.push_back(Genome::random(rng));
    Config cfg;
    cfg.seed = 6;
    cfg.initial_creatures = 40;
    World w = World::founded(cfg, fams, {"A", "B"});
    CHECK(w.creatures().size() == 40);
    Vec2 mean[2] = {};
    int n[2] = {};
    for (const auto& c : w.creatures()) {
        CHECK(c.family == 1 || c.family == 2);
        mean[c.family - 1] = mean[c.family - 1] + c.pos;
        ++n[c.family - 1];
    }
    CHECK(n[0] == 20 && n[1] == 20);
    CHECK((mean[0] * (1.0f / 20) - mean[1] * (1.0f / 20)).len() > 40.0f);
    CHECK(std::string(w.config().family_names[1]) == "B");
    w.step();
    CHECK(w.stats().empty() || w.stats().back().family_pop[0] > 0);
}

TEST(without_refilling_a_world_can_die_out) {
    Config cfg;
    cfg.seed = 7;
    cfg.initial_creatures = 10;
    cfg.initial_food = 0;
    cfg.food_rate_start = cfg.food_rate_end = 0.0f;
    cfg.reseed = false;
    World w(cfg);
    for (int i = 0; i < 30 * 600 && !w.creatures().empty(); ++i) w.step();
    CHECK(w.creatures().empty());
}
