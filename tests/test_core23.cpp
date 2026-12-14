// Cognitive Core, Stage 1 (save format v23): sparse growing brains in a
// living world, the chunked save format, and ecological wolves.

#include <cstdio>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <string>

#include "test.hpp"
#include "veldt/family.hpp"
#include "veldt/world.hpp"

using namespace veldt;

namespace {

std::string temp_path(const char* name) { return (std::filesystem::temp_directory_path() / name).string(); }

std::string read_file(const std::string& path) {
    std::ifstream f(path, std::ios::binary);
    return {std::istreambuf_iterator<char>(f), std::istreambuf_iterator<char>()};
}

// Removes one named chunk from a v23 save file.
std::string without_chunk(const std::string& data, const std::string& drop) {
    std::string out = data.substr(0, 12);  // magic + version
    size_t pos = 12;
    while (pos + 2 <= data.size()) {
        uint16_t len = 0;
        std::memcpy(&len, data.data() + pos, 2);
        const std::string name = data.substr(pos + 2, len);
        uint64_t n = 0;
        std::memcpy(&n, data.data() + pos + 2 + len, 8);
        const size_t whole = 2 + len + 8 + static_cast<size_t>(n);
        if (name != drop) out += data.substr(pos, whole);
        pos += whole;
        if (name == "end") break;
    }
    return out;
}

bool same_brains(const World& a, const World& b) {
    if (a.creatures().size() != b.creatures().size()) return false;
    for (size_t i = 0; i < a.creatures().size(); ++i) {
        const Genome &ga = a.creatures()[i].genome, &gb = b.creatures()[i].genome;
        if (ga.n_links != gb.n_links || ga.hidden != gb.hidden) return false;
        for (int k = 0; k < ga.n_links; ++k)
            if (ga.links[k].key() != gb.links[k].key() || ga.links[k].w != gb.links[k].w) return false;
        for (int j = 0; j < ga.hidden; ++j)
            if (ga.nodes[j].id != gb.nodes[j].id) return false;
        const Brain &ba = a.creatures()[i].brain, &bb = b.creatures()[i].brain;
        for (int k = 0; k < ga.n_links; ++k)
            if (ba.dw[k] != bb.dw[k] || ba.e[k] != bb.e[k]) return false;
    }
    return true;
}

Config wolf_arena() {
    Config cfg;
    cfg.seed = 21;
    cfg.world_size = 160.0f;
    cfg.initial_creatures = 0;
    cfg.initial_food = 0;
    cfg.food_rate_start = cfg.food_rate_end = 0.0f;
    cfg.grazers_enabled = false;
    cfg.wolves_enabled = false;  // no edge wolves unless a test asks
    cfg.terrain = cfg.water = cfg.objects = cfg.trees = cfg.fire = false;
    cfg.fruit_trees = cfg.nut_trees = 0;
    return cfg;
}

WolfGenome runner(float thrust) {
    WolfGenome g;
    for (int o = 0; o < kWolfOutputs; ++o) g.b_out[o] = -10.0f;
    g.b_out[wout::kThrust] = thrust;
    g.b_out[wout::kTurn] = 0.0f;
    return g;
}

}  // namespace

TEST(new_worlds_found_on_sparse_brains_with_v22_extras_off) {
    const Config cfg;
    CHECK(!cfg.rain && !cfg.tubers && !cfg.carcasses && !cfg.trampling && !cfg.torpor && !cfg.knapping);
    CHECK(cfg.min_wolves == 2 && cfg.wolf_reseed_interval_s >= 120.0f);
    World w(cfg);
    CHECK(!w.creatures().empty());
    for (const auto& c : w.creatures()) {
        CHECK(c.genome.n_links >= cfg.founder_links_min && c.genome.n_links <= cfg.founder_links_max);
        CHECK(c.genome.hidden == 0);
    }
    CHECK(w.next_node_id() == kHiddenId0);
}

TEST(brains_grow_the_same_on_one_thread_or_four) {
    Config cfg;
    cfg.seed = 2323;
    cfg.world_size = 160.0f;
    cfg.initial_creatures = 120;
    cfg.mut_split_prob = 0.5f;   // plenty of new neurons to number
    cfg.mut_add_link_prob = 0.8f;
    cfg.repro_cooldown_s = 5.0f;
    cfg.maturity_days = 0.0f;    // founders may breed at once
    World a(cfg), b(cfg);
    b.set_threads(4);
    a.run_ticks(2400);
    b.run_ticks(2400);
    CHECK(a.total_births() > 0);
    CHECK(a.next_node_id() > kHiddenId0);
    CHECK(a.next_node_id() == b.next_node_id());
    CHECK(a.hash() == b.hash());
    CHECK(same_brains(a, b));
}

TEST(chunked_save_round_trips_brains_and_resumes_exactly) {
    Config cfg;
    cfg.seed = 2324;
    cfg.world_size = 160.0f;
    cfg.mut_split_prob = 0.5f;
    cfg.repro_cooldown_s = 5.0f;
    cfg.maturity_days = 0.0f;
    World a(cfg);
    a.run_ticks(1800);
    CHECK(a.total_births() > 0 && a.next_node_id() > kHiddenId0);
    const std::string path = temp_path("veldt_test_v23.veldt");
    std::string err;
    CHECK(a.save(path, &err));
    auto b = World::load(path, &err);
    CHECK(b.has_value());
    if (!b) return;
    CHECK(b->hash() == a.hash());
    CHECK(same_brains(a, *b));
    CHECK(b->next_node_id() == a.next_node_id());
    a.run_ticks(600);
    b->run_ticks(600);
    CHECK(b->hash() == a.hash());
    std::remove(path.c_str());
}

TEST(a_missing_chunk_loads_at_its_default_and_old_formats_are_refused) {
    Config cfg;
    cfg.seed = 2325;
    cfg.world_size = 160.0f;
    World a(cfg);
    a.run_ticks(300);
    const std::string path = temp_path("veldt_test_chunks.veldt");
    CHECK(a.save(path));
    const std::string data = read_file(path);
    {
        std::ofstream f(path, std::ios::binary | std::ios::trunc);
        const std::string cut = without_chunk(data, "win_knaps_");
        CHECK(cut.size() < data.size());
        f.write(cut.data(), static_cast<std::streamsize>(cut.size()));
    }
    std::string err;
    auto b = World::load(path, &err);
    CHECK(b.has_value());
    if (b) CHECK(b->hash() == a.hash());
    // A v22 file (a raw dump) is refused with a clear message.
    {
        std::ofstream f(path, std::ios::binary | std::ios::trunc);
        f.write("VELDTSNP", 8);
        const uint32_t v = 22;
        f.write(reinterpret_cast<const char*>(&v), sizeof v);
    }
    err.clear();
    CHECK(!World::load(path, &err).has_value());
    CHECK(err.find("older Veldt") != std::string::npos);
    std::remove(path.c_str());
}

TEST(families_keep_their_brains_and_get_fresh_neuron_ids) {
    Rng rng(31);
    Config gcfg;
    gcfg.mut_split_prob = 1.0f;
    uint32_t next = kHiddenId0;
    FamilyFile f;
    f.name = "Split";
    Genome g = Genome::random(rng, gcfg, next);
    for (int i = 0; i < 4; ++i) g = g.mutated(rng, gcfg, next);
    f.genomes = {g, g.mutated(rng, gcfg, next)};
    const auto path = temp_path("veldt_test_v23.vfam");
    CHECK(save_family(path, f));
    auto loaded = load_family(path);
    CHECK(loaded.has_value());
    if (!loaded) return;
    CHECK(loaded->genomes[0].n_links == g.n_links && loaded->genomes[0].hidden == g.hidden);
    CHECK(loaded->genomes[0].distance(g) == 0.0f);
    // Two families that happen to use the same ids get different ones.
    Config cfg;
    cfg.seed = 5;
    cfg.initial_creatures = 4;
    World w = World::founded(cfg, {loaded->genomes, loaded->genomes}, {"A", "B"});
    const auto& cs = w.creatures();
    CHECK(cs.size() == 4);
    CHECK(cs[0].genome.hidden > 0);
    CHECK(cs[0].genome.nodes[0].id != cs[2].genome.nodes[0].id);
    CHECK(cs[0].genome.nodes[0].id == cs[1].genome.nodes[0].id || cs[1].genome.hidden != cs[0].genome.hidden);
    CHECK(w.next_node_id() > cs[2].genome.max_node_id());
    std::remove(path.c_str());
}

TEST(a_full_belly_slows_a_wolf_and_running_on_it_costs_more) {
    World w(wolf_arena());
    const uint64_t hungry = w.add_wolf(runner(10.0f), {20, 40}, 0.0f);
    const uint64_t full = w.add_wolf(runner(10.0f), {20, 100}, 0.0f);
    w.feed_wolf(full, 200.0f);  // more than a full belly
    const float e0 = w.wolves()[0].energy, f0 = w.wolves()[1].energy;
    w.run_ticks(90);
    const Wolf& h = w.wolves()[0];
    const Wolf& f = w.wolves()[1];
    CHECK(h.id == hungry && f.id == full);
    CHECK(f.stomach > 0.9f && f.stomach < 1.0f);         // digesting
    CHECK(f.pos.x - 20.0f < 0.75f * (h.pos.x - 20.0f));  // slower
    CHECK(f0 - f.energy > e0 - h.energy);                // dearer running
    CHECK(f.home[2] > 0.0f && std::fabs(f.home[0] - 20.0f) < 0.01f);  // its den is where it ate
    CHECK(h.home[2] == 0.0f);
    w.run_ticks(static_cast<uint64_t>(wolf_arena().wolf_digest_s * 30.0f));
    CHECK(w.wolves()[1].stomach == 0.0f);                // digested
}

TEST(a_wolf_ranges_back_toward_its_den) {
    auto distance_from_den = [](bool instinct) {
        World w(wolf_arena());
        WolfGenome g = runner(1.0f);
        if (instinct) WolfGenome::add_home_instinct(g);
        const uint64_t id = w.add_wolf(g, {80, 80}, 0.0f);
        w.feed_wolf(id, 1.0f);  // a den here
        w.run_ticks(600);
        const Wolf& wolf = w.wolves()[0];
        return std::sqrt((wolf.pos - Vec2{80, 80}).len2());
    };
    CHECK(distance_from_den(true) < 25.0f);
    CHECK(distance_from_den(false) > 50.0f);
}

TEST(edge_wolves_arrive_one_per_interval) {
    Config cfg = wolf_arena();
    cfg.wolves_enabled = true;
    cfg.wolves_from_day = 0.0f;
    cfg.initial_creatures = 40;
    cfg.initial_food = 400;
    cfg.food_rate_start = cfg.food_rate_end = 30.0f;
    cfg.wolf_repro_energy = 1e9f;  // no pups: every wolf here came from the edge
    World w(cfg);
    auto arrived = [&]() {
        int n = 0;
        for (const auto& s : w.stats()) n += s.wolf_reseeds;
        return n;
    };
    w.run_ticks(5100);  // 170 s
    CHECK(arrived() == 1);
    CHECK(w.wolves().size() <= 1);
    CHECK(w.creatures().size() >= 24);  // the floor is still two wolves
    w.run_ticks(600);   // past 180 s
    CHECK(arrived() == 2);
}
