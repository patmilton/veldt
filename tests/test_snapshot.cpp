#include <cstdio>
#include <filesystem>
#include <fstream>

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

TEST(snapshot_v2_world_gets_new_breeding_balance) {
    Config cfg;
    cfg.initial_creatures = 5;
    cfg.repro_energy_fraction = 0.5f;  // the v2 defaults
    cfg.child_energy_share = 0.4f;
    cfg.repro_cooldown_s = 10.0f;
    cfg.maturity_days = 0.25f;
    cfg.max_creatures = 123;           // a hand-tuned value is kept
    World w(cfg);
    const std::string path = (std::filesystem::temp_directory_path() / "veldt_v2.bin").string();
    CHECK(w.save(path));
    {
        std::fstream f(path, std::ios::in | std::ios::out | std::ios::binary);
        f.seekp(8);
        const uint32_t v2 = 2;
        f.write(reinterpret_cast<const char*>(&v2), sizeof v2);
    }
    auto l = World::load(path);
    CHECK(l.has_value());
    if (l) {
        const Config d;
        CHECK(l->config().repro_energy_fraction == d.repro_energy_fraction);
        CHECK(l->config().child_energy_share == d.child_energy_share);
        CHECK(l->config().repro_cooldown_s == d.repro_cooldown_s);
        CHECK(l->config().maturity_days == d.maturity_days);
        CHECK(l->config().max_creatures == 123);
    }
    std::remove(path.c_str());
}
