#include "veldt/family.hpp"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstring>
#include <fstream>

#include "snapshot_v8.hpp"
#include "veldt/world.hpp"

namespace veldt {

namespace {

constexpr char kMagic[8] = {'V', 'E', 'L', 'D', 'T', 'F', 'A', 'M'};
constexpr uint32_t kFamilyVersion = 1;
constexpr float kPi = 3.14159265358979f;

void set_error(std::string* e, const std::string& m) { if (e) *e = m; }

}  // namespace

bool save_family(const std::string& path, const FamilyFile& f, std::string* error) {
    std::ofstream out(path, std::ios::binary | std::ios::trunc);
    if (!out) { set_error(error, "cannot write " + path); return false; }
    auto put = [&](const auto& v) { out.write(reinterpret_cast<const char*>(&v), sizeof v); };
    out.write(kMagic, sizeof kMagic);
    put(kFamilyVersion);
    put(static_cast<uint32_t>(sizeof(Genome)));
    put(static_cast<uint32_t>(f.name.size()));
    out.write(f.name.data(), static_cast<std::streamsize>(f.name.size()));
    put(f.from_day);
    put(f.generation);
    put(f.hue);
    put(static_cast<uint32_t>(f.genomes.size()));
    out.write(reinterpret_cast<const char*>(f.genomes.data()), static_cast<std::streamsize>(sizeof(Genome) * f.genomes.size()));
    if (!out) { set_error(error, "write failed for " + path); return false; }
    return true;
}

std::optional<FamilyFile> load_family(const std::string& path, std::string* error) {
    std::ifstream in(path, std::ios::binary);
    if (!in) { set_error(error, "cannot open " + path); return std::nullopt; }
    char magic[8] = {};
    in.read(magic, sizeof magic);
    auto get = [&](auto& v) { return static_cast<bool>(in.read(reinterpret_cast<char*>(&v), sizeof v)); };
    uint32_t version = 0, gsize = 0, name_len = 0, count = 0;
    if (!in || std::memcmp(magic, kMagic, sizeof kMagic) != 0 || !get(version) || version != kFamilyVersion) {
        set_error(error, path + " is not a Veldt family file");
        return std::nullopt;
    }
    // Families saved before lifetime learning (save format v8) hold shorter
    // genomes; they are widened with the new genes at their defaults.
    if (!get(gsize) || (gsize != sizeof(Genome) && gsize != sizeof(v8::Genome))) {
        set_error(error, "family was saved by a different build of Veldt");
        return std::nullopt;
    }
    FamilyFile f;
    if (!get(name_len) || name_len > 256) { set_error(error, "corrupt family file"); return std::nullopt; }
    f.name.resize(name_len);
    in.read(f.name.data(), name_len);
    if (!get(f.from_day) || !get(f.generation) || !get(f.hue) || !get(count) || count > 100000) {
        set_error(error, "corrupt family file");
        return std::nullopt;
    }
    f.genomes.resize(count);
    if (gsize == sizeof(v8::Genome) && gsize != sizeof(Genome)) {
        std::vector<v8::Genome> old(count);
        if (!in.read(reinterpret_cast<char*>(old.data()), static_cast<std::streamsize>(sizeof(v8::Genome) * count))) {
            set_error(error, "truncated family file");
            return std::nullopt;
        }
        for (size_t i = 0; i < count; ++i)
            std::memcpy(static_cast<void*>(&f.genomes[i]), &old[i], std::min(sizeof(v8::Genome), offsetof(Genome, plasticity)));
    } else if (!in.read(reinterpret_cast<char*>(f.genomes.data()), static_cast<std::streamsize>(sizeof(Genome) * count))) {
        set_error(error, "truncated family file");
        return std::nullopt;
    }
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
        const auto& group = families[k];
        if (group.empty()) continue;
        // Each family settles around its own spot: the map centre for one
        // family, evenly round a ring for several.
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
