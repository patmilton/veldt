#include "veldt/family.hpp"

#include <algorithm>
#include <cmath>
#include <cstring>
#include <fstream>
#include <iterator>
#include <map>

#include "serial.hpp"
#include "veldt/world.hpp"

namespace veldt {

namespace {

constexpr char kMagic[8] = {'V', 'E', 'L', 'D', 'T', 'F', 'A', 'M'};
// 3 since save format v23: genomes are tagged records, link by link
// (serial.hpp), so later brain changes keep families loadable.
constexpr uint32_t kFamilyVersion = 3;
constexpr float kPi = 3.14159265358979f;

void set_error(std::string* e, const std::string& m) { if (e) *e = m; }

}  // namespace

bool save_family(const std::string& path, const FamilyFile& f, std::string* error) {
    serial::Out o;
    o.bytes(kMagic, sizeof kMagic);
    o.put(kFamilyVersion);
    o.put(static_cast<uint32_t>(f.name.size()));
    o.bytes(f.name.data(), f.name.size());
    o.put(f.from_day);
    o.put(f.generation);
    o.put(f.hue);
    o.put(static_cast<uint32_t>(f.genomes.size()));
    for (const auto& g : f.genomes) serial::genome(o, g);
    std::ofstream out(path, std::ios::binary | std::ios::trunc);
    if (!out) { set_error(error, "cannot write " + path); return false; }
    out.write(o.buf.data(), static_cast<std::streamsize>(o.buf.size()));
    if (!out) { set_error(error, "write failed for " + path); return false; }
    return true;
}

std::optional<FamilyFile> load_family(const std::string& path, std::string* error) {
    std::ifstream file(path, std::ios::binary);
    if (!file) { set_error(error, "cannot open " + path); return std::nullopt; }
    const std::string data((std::istreambuf_iterator<char>(file)), std::istreambuf_iterator<char>());
    serial::In in(data.data(), data.size());
    char magic[8] = {};
    uint32_t version = 0, name_len = 0, count = 0;
    if (!in.bytes(magic, sizeof magic) || std::memcmp(magic, kMagic, sizeof kMagic) != 0 || !in.get(version)) {
        set_error(error, path + " is not a Veldt family file");
        return std::nullopt;
    }
    if (version != kFamilyVersion) {
        set_error(error, path + " was saved before v23 (its brains are the old dense kind) and cannot be read");
        return std::nullopt;
    }
    FamilyFile f;
    if (!in.get(name_len) || name_len > 256) { set_error(error, "corrupt family file"); return std::nullopt; }
    f.name.resize(name_len);
    if (!in.bytes(f.name.data(), name_len) || !in.get(f.from_day) || !in.get(f.generation) || !in.get(f.hue) ||
        !in.get(count) || count > 100000) {
        set_error(error, "corrupt family file");
        return std::nullopt;
    }
    f.genomes.resize(count);
    for (auto& g : f.genomes)
        if (!serial::genome(in, g)) { set_error(error, "truncated family file"); return std::nullopt; }
    return f;
}

std::vector<Genome> World::relatives_of(uint64_t id, bool whole_species) const {
    const Creature* who = nullptr;
    for (const auto& c : creatures_)
        if (c.id == id) who = &c;
    std::vector<Genome> out;
    if (!who) return out;
    for (const auto& c : creatures_) {
        const bool kin = whole_species ? c.species == who->species : who->genome.kinship(c.genome) >= 0.3f;
        if (kin || c.id == id) out.push_back(c.genome);
    }
    return out;
}

World World::founded(Config cfg, const std::vector<std::vector<Genome>>& families, const std::vector<std::string>& names) {
    const int total = cfg.initial_creatures;
    cfg.initial_creatures = 0;
    for (size_t k = 0; k < 4; ++k) {
        std::memset(cfg.family_names[k], 0, sizeof cfg.family_names[k]);
        if (k < names.size()) std::strncpy(cfg.family_names[k], names[k].c_str(), sizeof cfg.family_names[k] - 1);
    }
    World w(cfg);
    const size_t n = std::min<size_t>(families.size(), 4);
    const float s = cfg.world_size;
    for (size_t k = 0; k < n; ++k) {
        // Each family's hidden neurons get fresh ids in this world, so two
        // families saved from different worlds never line up by accident
        // when they mate (the same id must mean the same ancestral neuron).
        std::vector<Genome> group = families[k];
        if (group.empty()) continue;
        std::map<uint32_t, uint32_t> fresh;
        for (auto& g : group)
            g.renumber([&](uint32_t id) {
                auto it = fresh.find(id);
                if (it == fresh.end()) it = fresh.emplace(id, w.next_node_id_++).first;
                return it->second;
            });
        const float a = 2.0f * kPi * static_cast<float>(k) / static_cast<float>(n) + 0.785f;
        const Vec2 home = n == 1 ? Vec2{s * 0.5f, s * 0.5f} : Vec2{s * 0.5f, s * 0.5f} + Vec2::from_angle(a) * (s * 0.3f);
        const int count = std::max(1, total / static_cast<int>(n));
        for (int i = 0; i < count; ++i) {
            const Genome& g = group[static_cast<size_t>(i) % group.size()];
            Vec2 p = home + Vec2{w.rng_.normal(), w.rng_.normal()} * 8.0f;
            for (int t = 0; t < 10 && w.in_water(p); ++t) p = home + Vec2{w.rng_.normal(), w.rng_.normal()} * 12.0f;
            w.add_creature(g, p, w.rng_.range(-kPi, kPi), 0.6f);
            w.creatures_.back().family = static_cast<uint8_t>(k + 1);
        }
    }
    w.census();
    return w;
}

}  // namespace veldt
