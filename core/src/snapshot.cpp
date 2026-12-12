// World save and load. Every piece of state is a trivially copyable struct,
// so the snapshot is a straight binary dump with a header and a version.

#include <cstring>
#include <fstream>
#include <type_traits>

#include "veldt/world.hpp"

namespace veldt {

namespace {

constexpr char kMagic[8] = {'V', 'E', 'L', 'D', 'T', 'S', 'N', 'P'};
constexpr uint32_t kVersion = 1;

static_assert(std::is_trivially_copyable_v<Config>);
static_assert(std::is_trivially_copyable_v<Creature>);
static_assert(std::is_trivially_copyable_v<Food>);
static_assert(std::is_trivially_copyable_v<FoodPatch>);
static_assert(std::is_trivially_copyable_v<HallOfFameEntry>);
static_assert(std::is_trivially_copyable_v<StatsSample>);

class Writer {
public:
    explicit Writer(std::ofstream& f) : f_(f) {}
    template <class T>
    void value(const T& v) { f_.write(reinterpret_cast<const char*>(&v), sizeof(T)); }
    template <class T>
    void vec(const std::vector<T>& v) {
        value(static_cast<uint64_t>(v.size()));
        if (!v.empty()) f_.write(reinterpret_cast<const char*>(v.data()), static_cast<std::streamsize>(sizeof(T) * v.size()));
    }
private:
    std::ofstream& f_;
};

class Reader {
public:
    explicit Reader(std::ifstream& f) : f_(f) {}
    template <class T>
    bool value(T& v) { return static_cast<bool>(f_.read(reinterpret_cast<char*>(&v), sizeof(T))); }
    template <class T>
    bool vec(std::vector<T>& v) {
        uint64_t n = 0;
        if (!value(n) || n > (1ull << 28)) return false;
        v.resize(static_cast<size_t>(n));
        if (n == 0) return true;
        return static_cast<bool>(f_.read(reinterpret_cast<char*>(v.data()), static_cast<std::streamsize>(sizeof(T) * n)));
    }
private:
    std::ifstream& f_;
};

void set_error(std::string* error, const std::string& msg) {
    if (error) *error = msg;
}

}  // namespace

World::World(const Config& cfg, NoInit)
    : cfg_(cfg), rng_(cfg.seed), food_hash_(cfg.world_size, 10.0f), creature_hash_(cfg.world_size, 10.0f) {}

bool World::save(const std::string& path, std::string* error) const {
    std::ofstream f(path, std::ios::binary | std::ios::trunc);
    if (!f) { set_error(error, "cannot open " + path + " for writing"); return false; }
    Writer w(f);
    f.write(kMagic, sizeof kMagic);
    w.value(kVersion);
    w.value(static_cast<uint32_t>(sizeof(Creature)));  // guards against loading another build's layout
    w.value(cfg_);
    w.value(rng_.state());
    w.value(rng_.increment());
    w.value(tick_);
    w.value(next_id_);
    w.value(food_accumulator_);
    w.value(win_eaten_);
    w.value(win_creature_ticks_);
    w.value(win_births_);
    w.value(win_deaths_);
    w.value(win_reseeds_);
    w.value(total_births_);
    w.value(total_reseeds_);
    w.vec(creatures_);
    w.vec(food_);
    w.vec(patches_);
    w.vec(hall_of_fame_);
    w.vec(stats_);
    if (!f) { set_error(error, "write failed for " + path); return false; }
    return true;
}

std::optional<World> World::load(const std::string& path, std::string* error) {
    std::ifstream f(path, std::ios::binary);
    if (!f) { set_error(error, "cannot open " + path); return std::nullopt; }
    Reader r(f);
    char magic[8] = {};
    f.read(magic, sizeof magic);
    if (!f || std::memcmp(magic, kMagic, sizeof kMagic) != 0) { set_error(error, path + " is not a Veldt snapshot"); return std::nullopt; }
    uint32_t version = 0, creature_size = 0;
    if (!r.value(version) || version != kVersion) { set_error(error, "unsupported snapshot version"); return std::nullopt; }
    if (!r.value(creature_size) || creature_size != sizeof(Creature)) {
        set_error(error, "snapshot was written by a different build of Veldt");
        return std::nullopt;
    }
    Config cfg;
    if (!r.value(cfg)) { set_error(error, "truncated snapshot"); return std::nullopt; }
    World w(cfg, NoInit{});
    uint64_t rng_state = 0, rng_inc = 0;
    bool ok = r.value(rng_state) && r.value(rng_inc) && r.value(w.tick_) && r.value(w.next_id_) &&
              r.value(w.food_accumulator_) && r.value(w.win_eaten_) && r.value(w.win_creature_ticks_) &&
              r.value(w.win_births_) && r.value(w.win_deaths_) && r.value(w.win_reseeds_) &&
              r.value(w.total_births_) && r.value(w.total_reseeds_) && r.vec(w.creatures_) && r.vec(w.food_) &&
              r.vec(w.patches_) && r.vec(w.hall_of_fame_) && r.vec(w.stats_);
    if (!ok) { set_error(error, "truncated or corrupt snapshot"); return std::nullopt; }
    w.rng_.restore(rng_state, rng_inc);
    return w;
}

}  // namespace veldt
