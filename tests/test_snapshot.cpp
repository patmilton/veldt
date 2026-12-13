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

TEST(snapshot_rejects_garbage_and_old_versions) {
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

    {
        std::ofstream f(path, std::ios::binary | std::ios::trunc);
        f.write("VELDTSNP", 8);
        uint32_t old_ver = 13, layout = 0;
        f.write(reinterpret_cast<const char*>(&old_ver), sizeof old_ver);
        f.write(reinterpret_cast<const char*>(&layout), sizeof layout);
    }
    err.clear();
    CHECK(!World::load(path, &err).has_value());
    CHECK(!err.empty());
    std::remove(path.c_str());
}
