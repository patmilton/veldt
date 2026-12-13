#include <algorithm>
#include <cstdio>
#include <filesystem>
#include <fstream>

#include "snapshot_v2.hpp"
#include "snapshot_v4.hpp"
#include "test.hpp"
#include "veldt/world.hpp"

using namespace veldt;

namespace {
std::string temp_path(const char* name) {
    return (std::filesystem::temp_directory_path() / name).string();
}
}  // namespace

TEST(snapshot_resume_matches_uninterrupted_run) {
    Config cfg;
    cfg.seed = 77;
    World straight(cfg);
    straight.run_ticks(4000);

    World first(cfg);
    first.run_ticks(1700);
    const std::string path = temp_path("veldt_test_snapshot.bin");
    std::string err;
    CHECK(first.save(path, &err));
    auto resumed = World::load(path, &err);
    CHECK(resumed.has_value());
    if (resumed) {
        CHECK(resumed->hash() == first.hash());
        resumed->run_ticks(2300);
        CHECK(resumed->hash() == straight.hash());
        CHECK(resumed->stats().size() == straight.stats().size());
        CHECK(resumed->total_births() == straight.total_births());
    }
    std::remove(path.c_str());
}

TEST(snapshot_rejects_garbage) {
    const std::string path = temp_path("veldt_test_garbage.bin");
    {
        std::FILE* f = std::fopen(path.c_str(), "wb");
        std::fputs("not a snapshot at all", f);
        std::fclose(f);
    }
    std::string err;
    CHECK(!World::load(path, &err).has_value());
    CHECK(!err.empty());
    CHECK(!World::load(temp_path("veldt_missing_file.bin"), &err).has_value());
    std::remove(path.c_str());
}

TEST(snapshot_v2_world_converts_and_gets_new_breeding_balance) {
    // Write a v2 file by hand from the frozen structs, as the wolves builds did.
    v2::Config ocfg;
    ocfg.seed = 5;
    ocfg.repro_energy_fraction = 0.5f;  // the v2 defaults
    ocfg.child_energy_share = 0.4f;
    ocfg.repro_cooldown_s = 10.0f;
    ocfg.maturity_days = 0.25f;
    ocfg.max_creatures = 123;           // a hand-tuned value is kept
    v2::Creature oc;
    oc.id = 7;
    oc.pos = {40, 50};
    oc.energy = 60;
    oc.health = 33;
    oc.max_health = 90;
    Rng rng(2);
    for (auto& v : oc.genome.w_in) v = rng.normal();
    for (auto& v : oc.genome.w_direct) v = rng.normal();
    oc.genome.hidden = 5;
    oc.genome.hue = 0.3f;
    oc.act[4] = 0.9f;  // was "calling" with a then-unused output
    v2::StatsSample os;
    os.population = 1;
    os.mean_neighbor_dist = 3.5f;
    const std::string path = (std::filesystem::temp_directory_path() / "veldt_v2.bin").string();
    {
        std::ofstream f(path, std::ios::binary);
        auto put = [&](const auto& v) { f.write(reinterpret_cast<const char*>(&v), sizeof v); };
        f.write("VELDTSNP", 8);
        put(uint32_t{2});
        put(static_cast<uint32_t>(sizeof(v2::Config) * 31u + sizeof(v2::Creature) * 7u + sizeof(v4::Wolf) * 3u +
                                  sizeof(v2::StatsSample)));
        put(ocfg);
        put(uint64_t{11}); put(uint64_t{13});         // rng
        put(uint64_t{5000}); put(uint64_t{8});        // tick, next id
        put(0.0f);
        put(uint64_t{0}); put(uint64_t{0});
        put(0); put(0); put(0);
        put(uint64_t{99}); put(uint64_t{0});          // births, reseeds
        put(1.0f);                                    // wolf reseed timer
        put(0); put(0);
        put(uint64_t{4}); put(uint64_t{2});           // wolf kills, wolves killed
        put(uint64_t{1}); put(oc);                    // creatures
        put(uint64_t{0});                             // food
        put(uint64_t{0});                             // patches
        put(uint64_t{0});                             // hall of fame
        put(uint64_t{1}); put(os);                    // stats
        put(uint64_t{0});                             // wolves
        put(uint64_t{0});                             // wolf hall of fame
    }
    std::string err;
    auto l = World::load(path, &err);
    CHECK(l.has_value());
    if (l) {
        const Config d;
        CHECK(l->config().seed == 5);
        CHECK(l->config().repro_energy_fraction == d.repro_energy_fraction);
        CHECK(l->config().child_energy_share == d.child_energy_share);
        CHECK(l->config().repro_cooldown_s == d.repro_cooldown_s);
        CHECK(l->config().maturity_days == d.maturity_days);
        CHECK(l->config().max_creatures == 123);
        CHECK(l->config().call_cost == d.call_cost);
        CHECK(l->tick() == 5000 && l->total_births() == 99 && l->total_wolf_kills() == 4);
        const Creature& c = l->creatures()[0];
        CHECK(c.id == 7 && c.health == 33.0f && c.genome.hidden == 5 && c.genome.hue == 0.3f);
        bool same = true, zero = true;
        for (int j = 0; j < kMaxHidden; ++j)
            for (int i = 0; i < kInputs; ++i) {
                const float v = c.genome.w_in[j * kInputs + i];
                if (i < v2::kInputs) same &= v == oc.genome.w_in[j * v2::kInputs + i];
                else zero &= v == 0.0f;
            }
        CHECK(same);
        CHECK(zero);
        CHECK(c.genome.kin_tag[0] == 0.0f);
        CHECK(l->stats()[0].mean_neighbor_dist == 3.5f);
        l->run_ticks(10);
        CHECK(l->save(path));
        CHECK(World::load(path).has_value());
    } else {
        std::fprintf(stderr, "  load error: %s\n", err.c_str());
    }
    std::remove(path.c_str());
}

// A small world saved by the v11 build (seed 77, day 0.6), kept as a fixture.
TEST(v11_world_loads_with_new_senses_zeroed_and_runs_deterministically) {
    const std::string path = std::string(VELDT_TEST_DATA) + "/world_v11.veldt";
    std::string err;
    auto a = World::load(path, &err);
    CHECK(a.has_value());
    if (!a) { std::printf("  %s\n", err.c_str()); return; }
    CHECK(a->creatures().size() == 5 && a->trees().size() == 18 && a->objects().size() == 122);
    CHECK(a->config().learn_trace == 0.985f);
    bool replaced_zero = true, kept_live = false;
    for (const auto& c : a->creatures())
        for (int j = 0; j < kMaxHidden; ++j)
            for (int i = 0; i < kInputs; ++i) {
                const float v = c.genome.w_in[static_cast<size_t>(j * kInputs + i)];
                if (i == 54 || i >= 57) replaced_zero &= v == 0.0f;
                else kept_live |= v != 0.0f;
            }
    CHECK(replaced_zero && kept_live);
    // Tree ages are spread out, not all equal.
    float lo = 1e9f, hi = 0.0f;
    for (const auto& t : a->trees()) { lo = std::min(lo, t.age_s); hi = std::max(hi, t.age_s); }
    CHECK(hi > lo && hi <= 0.6f * a->config().tree_lifespan_days * a->config().seconds_per_day);
    auto b = World::load(path);
    a->run_ticks(600);
    b->run_ticks(300);
    const std::string mid = (std::filesystem::temp_directory_path() / "veldt_v11_mid.veldt").string();
    CHECK(b->save(mid));
    auto c = World::load(mid);
    CHECK(c.has_value());
    if (c) {
        c->run_ticks(300);
        CHECK(c->hash() == a->hash());
    }
    std::remove(mid.c_str());
}

// A small world saved by the v12 build (seed 77, day 0.6), kept as a fixture.
TEST(v12_world_loads_and_runs_deterministically) {
    const std::string path = std::string(VELDT_TEST_DATA) + "/world_v12.veldt";
    std::string err;
    auto a = World::load(path, &err);
    CHECK(a.has_value());
    if (!a) { std::printf("  %s\n", err.c_str()); return; }
    CHECK(a->creatures().size() == 4 && a->trees().size() == 18 && a->objects().size() == 120);
    const Config d;
    CHECK(a->config().shelter == d.shelter && a->config().frost_dps == d.frost_dps);
    for (const auto& c : a->creatures()) CHECK(c.windbreak == 0.0f && c.enclosure == 0.0f && c.genome.hidden > 0);
    auto b = World::load(path);
    a->run_ticks(600);
    b->run_ticks(300);
    const std::string mid = (std::filesystem::temp_directory_path() / "veldt_v12_mid.veldt").string();
    CHECK(b->save(mid));
    auto c = World::load(mid);
    CHECK(c.has_value());
    if (c) {
        c->run_ticks(300);
        CHECK(c->hash() == a->hash());
    }
    std::remove(mid.c_str());
}

// A small world saved by the v13 build (seed 77, 4 creatures, day 0.6).
// Fire arrives: the ground gets fuel, branches become burnable, wolves get
// the new wolves' wariness of heat.
TEST(v13_world_loads_with_fire_and_runs_deterministically) {
    const std::string path = std::string(VELDT_TEST_DATA) + "/world_v13.veldt";
    std::string err;
    auto a = World::load(path, &err);
    CHECK(a.has_value());
    if (!a) { std::printf("  %s\n", err.c_str()); return; }
    CHECK(a->creatures().size() == 4 && a->trees().size() == 18 && a->objects().size() == 118);
    CHECK(a->fire_cells() == a->config().fire_cells && a->config().fire);
    float fuel = 0.0f;
    for (float f : a->fuel_grid()) fuel += f;
    CHECK(fuel > 100.0f);
    bool branches_burn = true;
    for (const auto& o : a->objects())
        if (o.kind == obj::kBranch) branches_burn &= o.fuel_s > 0.0f;
    CHECK(branches_burn);
    for (const auto& c : a->creatures()) CHECK(c.gut_s == 0.0f && c.explore[0] == 0.0f);
    auto b = World::load(path);
    a->run_ticks(600);
    b->run_ticks(300);
    const std::string mid = (std::filesystem::temp_directory_path() / "veldt_v13_mid.veldt").string();
    CHECK(b->save(mid));
    auto c = World::load(mid);
    CHECK(c.has_value());
    if (c) {
        c->run_ticks(300);
        CHECK(c->hash() == a->hash());
    }
    std::remove(mid.c_str());
}
