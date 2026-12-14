// veldt_live: runs a Veldt world nonstop in real time and serves a live view
// to the browser at http://127.0.0.1:8080. The world saves itself, so quitting
// and starting again picks up where it left off.
//
//   veldt_live                         # continue out/world.veldt, or start one
//   veldt_live --new --seed 7          # start a fresh world (keeps a unique backup, aborts if it cannot)
//
// Two threads: the simulation thread owns the World; the main thread serves
// HTTP and only ever reads snapshots the simulation thread publishes.

#include <arpa/inet.h>
#include <netinet/in.h>
#include <poll.h>
#include <sys/socket.h>
#include <unistd.h>

#include <algorithm>
#include <atomic>
#include <cctype>
#include <chrono>
#include <csignal>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <mutex>
#include <optional>
#include <sstream>
#include <string>
#include <thread>
#include <unordered_set>
#include <vector>

#include "../common/encode.hpp"
#include "veldt/assay.hpp"
#include "veldt/family.hpp"
#include "veldt/world.hpp"

using namespace veldt;
using Clock = std::chrono::steady_clock;
namespace fs = std::filesystem;

namespace {

std::atomic<bool> g_stop{false};
void on_signal(int) { g_stop = true; }

struct Options {
    int port = 8080;
    std::string world_path = "out/world.veldt";
    bool fresh = false;
    uint64_t seed = 1;
    bool control = false;
    bool open_browser = true;
    double autosave_minutes = 2.0;
    std::string viewer_dir = VELDT_VIEWER_DIR;
    bool exit_with_parent = false;
};

void usage() {
    std::cout <<
        "usage: veldt_live [options]\n"
        "  --world PATH        world file to continue and autosave (default out/world.veldt)\n"
        "  --new               start a fresh world instead (the old file is kept as <world>-before-new.veldt)\n"
        "  --seed N            seed for a fresh world (default 1)\n"
        "  --control           fresh world without heredity (baseline)\n"
        "  --port N            web port on 127.0.0.1 (default 8080)\n"
        "  --autosave M        minutes between autosaves (default 2)\n"
        "  --no-open           do not open the browser\n"
        "  --viewer DIR        folder with live.html and veldt-view.js (default: the source tree)\n";
}

bool parse(int argc, char** argv, Options& o) {
    for (int i = 1; i < argc; ++i) {
        const std::string a = argv[i];
        auto next = [&]() -> const char* {
            if (i + 1 >= argc) { std::cerr << "missing value for " << a << "\n"; std::exit(2); }
            return argv[++i];
        };
        if (a == "--world") o.world_path = next();
        else if (a == "--new") o.fresh = true;
        else if (a == "--seed") o.seed = std::strtoull(next(), nullptr, 10);
        else if (a == "--control") o.control = true;
        else if (a == "--port") o.port = std::atoi(next());
        else if (a == "--autosave") o.autosave_minutes = std::strtod(next(), nullptr);
        else if (a == "--no-open") o.open_browser = false;
        else if (a == "--viewer") o.viewer_dir = next();
        else if (a == "--exit-with-parent") o.exit_with_parent = true;
        else if (a == "--help" || a == "-h") { usage(); return false; }
        else { std::cerr << "unknown option " << a << "\n"; usage(); std::exit(2); }
    }
    return true;
}

// ---------------------------------------------------------------------------
// State shared between the simulation thread and the web server.
// ---------------------------------------------------------------------------

struct Shared {
    std::mutex mu;
    // Published by the simulation thread.
    std::string frame = "null";
    std::string meta = "{}";
    std::vector<StatsSample> stats;
    uint64_t tick = 0;
    float day = 0.0f;
    int population = 0;
    int food = 0;
    uint64_t births = 0;
    double achieved_speed = 0.0;  // smoothed speed actually reached (multiple of real time)
    double capacity_speed = 0.0;  // smoothed speed this computer could reach right now
    double ms_per_tick = 0.0;     // smoothed time one tick takes
    float saved_day = -1.0f;
    std::string save_error;
    bool assay_running = false;
    std::string assay_json = "null";
    float assay_day = -1.0f;
    // Set by the web server.
    bool paused = false;
    double speed = 1.0;  // multiple of real time; 0 = as fast as one core allows
    std::vector<std::string> commands;
    // Families and worlds.
    std::string families_json = "[]";
    std::string worlds_json = "[]";
    std::string highlights_json = "[]";
    uint64_t highlights_count = 0;
    uint64_t inspect_id = 0;
    uint64_t brain_id = 0;
    std::string brain_json = "null";
    std::string notice;          // last result of a family save or new world, for the page
    float extinct_day = -1.0f;   // set when the creatures die out with refilling off
    bool reseed = true;
    bool learning = true;
    bool fire = true;
    bool wearing = true;
    bool place_memory = true;     // v21
    bool social_learning = true;  // v21
    bool rain = true;             // v22
    bool creature_combat = false; // v22 (off by default)
    std::string mind = "{}";     // v23 Stage 2 switches, as JSON
    bool multicore = false;      // think on several cores (runtime only, off by default to stay cool)
    uint64_t world_number = 0;   // changes when a new world starts, so the page reloads
};

// The v23 Stage 2 mind switches, for the page.
std::string mind_json(const veldt::Config& c) {
    auto b = [](bool v) { return v ? "true" : "false"; };
    return std::string("{\"normalized_td\":") + b(c.normalized_td) + ",\"nonlinear_critic\":" + b(c.nonlinear_critic) +
           ",\"slow_intent\":" + b(c.slow_intent) + ",\"rest_replay\":" + b(c.rest_replay) + ",\"curiosity\":" + b(c.curiosity) + "}";
}

fs::path world_dir(const Options& o) {
    const fs::path p(o.world_path);
    return p.has_parent_path() ? p.parent_path() : fs::path(".");
}

fs::path families_dir(const Options& o) { return world_dir(o) / "families"; }

bool is_safe_filename(const std::string& f) {
    return !f.empty() && f.find('\0') == std::string::npos && f.find('/') == std::string::npos &&
           f.find('\\') == std::string::npos && f.find("..") == std::string::npos && f[0] != '.';
}

// Cores the "Multi-core" switch uses: up to 4. Timing on an M-series
// laptop (Dec 2026) showed no gain past 3-4 threads, since the rest of the
// tick stays on one core; fewer threads keep the machine cooler.
int multicore_threads() { return std::max(1, std::min(4, static_cast<int>(std::thread::hardware_concurrency()))); }

// A manual backup's file: the given name (letters, digits, space, - and _
// only), or seed-<seed>-day-<day>; never one that exists already.
fs::path unique_named_backup_path(const Options& o, const std::string& name, const World& w) {
    std::string trimmed = name;
    while (!trimmed.empty() && std::isspace(static_cast<unsigned char>(trimmed.back()))) trimmed.pop_back();
    if (trimmed.size() >= 6) {
        std::string tail = trimmed.substr(trimmed.size() - 6);
        for (char& ch : tail) ch = static_cast<char>(std::tolower(static_cast<unsigned char>(ch)));
        if (tail == ".veldt") trimmed.resize(trimmed.size() - 6);
    }
    std::string base;
    for (char ch : trimmed)
        if (std::isalnum(static_cast<unsigned char>(ch)) || ch == '-' || ch == '_') base += ch;
        else if (ch == ' ') base += '-';
    if (base.size() > 60) base.resize(60);
    while (!base.empty() && (base.back() == '-' || base.front() == '-')) {
        if (base.back() == '-') base.pop_back();
        else base.erase(base.begin());
    }
    if (base.empty()) base = "seed-" + std::to_string(w.config().seed) + "-day-" + std::to_string(static_cast<int>(w.day()));
    fs::path p = world_dir(o) / (base + ".veldt");
    for (int k = 2; fs::exists(p) || p.filename() == fs::path(o.world_path).filename(); ++k)
        p = world_dir(o) / (base + "-" + std::to_string(k) + ".veldt");
    return p;
}

// Backup for --new: <world>-before-new.veldt, -2, -3, ... (never an existing file).
fs::path unique_new_backup_path(const Options& o) {
    const std::string base = fs::path(o.world_path).replace_extension("").string() + "-before-new";
    fs::path p = base + ".veldt";
    for (int k = 2; fs::exists(p); ++k) p = base + "-" + std::to_string(k) + ".veldt";
    return p;
}

fs::path unique_backup_path(const Options& o, float day) {
    const std::string stem = fs::path(o.world_path).replace_extension("").string();
    const std::string base = stem + "-before-day-" + std::to_string(static_cast<int>(day));
    fs::path p = base + ".veldt";
    for (int k = 2; fs::exists(p); ++k) p = base + "-" + std::to_string(k) + ".veldt";
    return p;
}

// Lists saved backup worlds in the same folder as world_path (newest first):
// [{file, day, seed, population, births, size_kb, reseed}].
std::string list_worlds(const Options& o) {
    std::error_code ec;
    const fs::path active = fs::path(o.world_path).filename();
    struct Entry {
        fs::path path;
        fs::file_time_type mtime;
        uintmax_t bytes = 0;
    };
    std::vector<Entry> entries;
    for (const auto& e : fs::directory_iterator(world_dir(o), ec)) {
        if (!e.is_regular_file(ec)) continue;
        const std::string name = e.path().filename().string();
        if (name == active.string() || name.ends_with(".tmp")) continue;
        if (!name.ends_with(".veldt") && !name.ends_with(".veldt.bak")) continue;
        entries.push_back({e.path(), e.last_write_time(ec), e.file_size(ec)});
    }
    std::sort(entries.begin(), entries.end(), [](const Entry& a, const Entry& b) {
        if (a.mtime != b.mtime) return a.mtime > b.mtime;
        return a.path.filename().string() > b.path.filename().string();
    });
    std::ostringstream s;
    s << '[';
    bool first = true;
    for (const auto& e : entries) {
        std::string err;
        auto w = World::load(e.path.string(), &err);
        if (!first) s << ',';
        first = false;
        s << "{\"file\":" << encode::json_string(e.path.filename().string())
          << ",\"size_kb\":" << std::max<uintmax_t>(1, (e.bytes + 512) / 1024);
        if (w) {
            s << ",\"day\":" << std::round(w->day() * 10.0) / 10.0
              << ",\"seed\":" << w->config().seed
              << ",\"population\":" << w->creatures().size()
              << ",\"births\":" << w->total_births()
              << ",\"reseed\":" << (w->config().reseed ? "true" : "false");
        } else {
            s << ",\"error\":" << encode::json_string(err);
        }
        s << '}';
    }
    s << ']';
    return s.str();
}

struct Highlight {
    uint64_t id = 0;
    float day = 0.0f;
    std::string kind;
    std::string text;
    uint64_t creature_id = 0;
};

struct HighlightTracker {
    static constexpr size_t kMaxItems = 60;
    uint64_t next_id = 1;
    std::vector<Highlight> items;
    uint64_t last_wolves_killed = 0;
    uint64_t last_grazers_hunted = 0;
    size_t last_stats_count = 0;
    int last_year = -1;
    int last_year_event = 0;
    int last_pop_high = 0;
    bool low_pop_warned = false;
    uint32_t last_gen_milestone = 0;
    bool extinct_logged = false;
    std::unordered_set<uint32_t> seen_species;
    uint64_t total_drops = 0, next_drop_milestone = 1;
    float next_shelter_day = 0.0f;
    // Fire and seeds (v14).
    uint64_t total_cooked = 0, next_cooked_milestone = 1;
    uint64_t total_seeds = 0, next_seed_milestone = 1;
    bool roasted_seen = false;
    float next_torch_day = 0.0f, next_fireside_day = 0.0f, next_lightning_day = 0.0f, next_spark_day = 0.0f;

    void push(float day, const std::string& kind, const std::string& text, uint64_t cid = 0) {
        items.push_back({next_id++, day, kind, text, cid});
        if (items.size() > kMaxItems) items.erase(items.begin());
    }

    void reset(const World& w) {
        items.clear();
        total_drops = 0;
        for (const auto& s : w.stats()) total_drops += static_cast<uint64_t>(std::max(0, s.drops));
        next_drop_milestone = 1;
        while (next_drop_milestone <= total_drops) next_drop_milestone *= 10;
        next_shelter_day = w.day();
        total_cooked = total_seeds = 0;
        roasted_seen = false;
        for (const auto& s : w.stats()) {
            total_cooked += static_cast<uint64_t>(std::max(0, s.cooked_eaten));
            total_seeds += static_cast<uint64_t>(std::max(0, s.seeds_carried));
            roasted_seen |= s.nuts_roasted > 0;
        }
        next_cooked_milestone = next_seed_milestone = 1;
        while (next_cooked_milestone <= total_cooked) next_cooked_milestone *= 10;
        while (next_seed_milestone <= total_seeds) next_seed_milestone *= 10;
        next_torch_day = next_fireside_day = next_lightning_day = next_spark_day = w.day();
        last_wolves_killed = w.total_wolves_killed();
        last_grazers_hunted = w.total_grazers_hunted();
        last_stats_count = w.stats().size();
        last_year = w.year();
        last_year_event = w.year_event();
        const int pop = static_cast<int>(w.creatures().size());
        last_pop_high = (pop / 100) * 100;
        low_pop_warned = pop < 20;
        uint32_t max_gen = 0;
        for (const auto& c : w.creatures()) max_gen = std::max(max_gen, c.generation);
        last_gen_milestone = (max_gen / 25) * 25;
        extinct_logged = w.creatures().empty();
        seen_species.clear();
        for (const auto& sp : w.species()) if (sp.members >= 2) seen_species.insert(sp.id);

        // Seed a few recent historical highlights from stats so an existing world starts with context.
        const auto& st = w.stats();
        if (!st.empty()) {
            int prev_ev = 0;
            int prev_sp = 1;
            int prev_pop_hi = 0;
            uint32_t prev_gen = 0;
            for (const auto& s : st) {
                if (s.year_event != 0 && s.year_event != prev_ev) {
                    push(s.day, "weather", s.year_event == 1 ? "Drought began" : "Hard winter began");
                }
                prev_ev = s.year_event;
                if (s.species > prev_sp) {
                    push(s.day, "species", "Species count rose to " + std::to_string(s.species));
                }
                prev_sp = s.species;
                if (s.stone_hits > 0) {
                    push(s.day, "tool", "Thrown object hit wildlife (" + std::to_string(s.stone_hits) + ")");
                }
                if (s.wolves_killed >= 2) {
                    push(s.day, "wolf", "Creatures killed " + std::to_string(s.wolves_killed) + " wolves in one burst");
                }
                if (s.population >= prev_pop_hi + 100) {
                    prev_pop_hi = (s.population / 100) * 100;
                    push(s.day, "pop", "Population reached " + std::to_string(prev_pop_hi));
                }
                if (s.max_generation >= prev_gen + 25) {
                    prev_gen = (s.max_generation / 25) * 25;
                    push(s.day, "gen", "Lineage reached generation " + std::to_string(prev_gen));
                }
            }
            if (items.size() > 12) items.erase(items.begin(), items.end() - 12);
        }
    }

    bool update(const World& w) {
        const uint64_t before = next_id;
        const float d = w.day();
        if (w.total_wolves_killed() > last_wolves_killed) {
            const uint64_t delta = w.total_wolves_killed() - last_wolves_killed;
            last_wolves_killed = w.total_wolves_killed();
            uint64_t fighter = 0;
            for (const auto& c : w.creatures()) {
                if (c.act[out::kBite] > 0.5f && (fighter == 0 || c.pain > 0.2f)) fighter = c.id;
            }
            std::string msg = delta > 1
                ? "Creatures killed " + std::to_string(delta) + " wolves (" + std::to_string(last_wolves_killed) + " total)"
                : "Creatures killed a wolf (" + std::to_string(last_wolves_killed) + " total)";
            push(d, "wolf", msg, fighter);
        }
        if (w.total_grazers_hunted() > last_grazers_hunted) {
            const uint64_t delta = w.total_grazers_hunted() - last_grazers_hunted;
            last_grazers_hunted = w.total_grazers_hunted();
            push(d, "hunt", delta > 1
                ? "Creatures hunted " + std::to_string(delta) + " grazers"
                : "Creatures hunted a grazer (" + std::to_string(last_grazers_hunted) + " total)");
        }
        const auto& st = w.stats();
        if (st.size() > last_stats_count) {
            int hits = 0;
            for (size_t i = last_stats_count; i < st.size(); ++i) hits += st[i].stone_hits;
            if (hits > 0) {
                uint64_t carrier = 0;
                for (const auto& c : w.creatures()) if (c.held != 0) { carrier = c.id; break; }
                push(d, "tool", hits > 1
                    ? "Thrown objects hit wildlife (" + std::to_string(hits) + " hits)"
                    : "A thrown object hit a wolf or grazer", carrier);
            }
            int drops = 0, froze = 0;
            for (size_t i = last_stats_count; i < st.size(); ++i) { drops += st[i].drops; froze += st[i].cold_deaths; }
            total_drops += static_cast<uint64_t>(drops);
            if (total_drops >= next_drop_milestone) {
                push(d, "tool", next_drop_milestone == 1 ? "A creature set an object down gently for the first time"
                                                         : "Objects set down gently: " + std::to_string(next_drop_milestone));
                while (next_drop_milestone <= total_drops) next_drop_milestone *= 10;
            }
            if (froze >= 3) push(d, "weather", std::to_string(froze) + " creatures froze to death");
            // Fire.
            int lightning = 0, spark = 0, burned = 0, cooked = 0, seeds = 0, roasted = 0;
            for (size_t i = last_stats_count; i < st.size(); ++i) {
                lightning += st[i].lightning_fires; spark += st[i].spark_fires; burned += st[i].burn_deaths;
                cooked += st[i].cooked_eaten; seeds += st[i].seeds_carried; roasted += st[i].nuts_roasted;
            }
            if (lightning > 0 && d >= next_lightning_day) {
                push(d, "fire", "Lightning started a fire");
                next_lightning_day = d + 0.5f;
            }
            if (spark > 0 && d >= next_spark_day) {
                // Credit the creature most likely to have struck it: one biting
                // with a stone in its mouth.
                uint64_t striker = 0;
                for (const auto& c : w.creatures())
                    if (c.held != 0 && c.act[out::kBite] > 0.5f) { striker = c.id; break; }
                push(d, "fire", "A creature struck a spark, stone on stone, and started a fire", striker);
                next_spark_day = d + 0.5f;
            }
            if (burned >= 3) push(d, "fire", std::to_string(burned) + " creatures burned in a fire");
            total_cooked += static_cast<uint64_t>(cooked);
            if (total_cooked >= next_cooked_milestone) {
                push(d, "fire", next_cooked_milestone == 1 ? "A creature ate cooked food for the first time"
                                                           : "Cooked meals eaten: " + std::to_string(next_cooked_milestone));
                while (next_cooked_milestone <= total_cooked) next_cooked_milestone *= 10;
            }
            if (roasted > 0 && !roasted_seen) {
                roasted_seen = true;
                push(d, "fire", "A fire roasted nuts open");
            }
            total_seeds += static_cast<uint64_t>(seeds);
            if (total_seeds >= next_seed_milestone) {
                push(d, "plant", next_seed_milestone == 1 ? "A seed a creature carried in its gut grew into a fruit tree"
                                                          : "Fruit trees grown from carried seeds: " + std::to_string(next_seed_milestone));
                while (next_seed_milestone <= total_seeds) next_seed_milestone *= 10;
            }
            const auto& last = st.back();
            if (last.torches > 0 && d >= next_torch_day) {
                uint64_t carrier = 0;
                for (const auto& c : w.creatures())
                    if (c.held != 0)
                        for (const auto& o : w.objects())
                            if (o.id == c.held && o.fuel_s > 0.0f && o.heat >= 0.6f) carrier = c.id;
                push(d, "fire", "A creature is carrying a burning branch", carrier);
                next_torch_day = std::floor(d) + 1.0f;
            }
            if (last.near_fire_cold_share >= 0.25f && last.cold_creatures >= 5 && d >= next_fireside_day) {
                push(d, "fire", "Cold creatures are gathered by a fire's warmth");
                next_fireside_day = std::floor(d) + 1.0f;
            }
            last_stats_count = st.size();
        }
        // A creature well sheltered while the open ground is bitterly cold
        // (at most once a day).
        if (d >= next_shelter_day) {
            for (const auto& c : w.creatures()) {
                if (w.ambient_temp(c.pos) < -0.4f && c.windbreak + c.enclosure > 1.0f) {
                    push(d, "shelter", "A creature found shelter from the cold", c.id);
                    next_shelter_day = std::floor(d) + 1.0f;
                    break;
                }
            }
        }
        if (w.year_event() != 0 && (w.year() != last_year || w.year_event() != last_year_event)) {
            push(d, "weather", "Year " + std::to_string(w.year() + 1) +
                 (w.year_event() == 1 ? " brought a drought" : " brought a hard winter"));
        }
        last_year = w.year();
        last_year_event = w.year_event();

        for (const auto& sp : w.species()) {
            if (sp.members >= 3 && seen_species.insert(sp.id).second) {
                uint64_t member = 0;
                for (const auto& c : w.creatures()) if (c.species == sp.id) { member = c.id; break; }
                push(d, "species", "New species #" + std::to_string(sp.id) + " emerged (" + std::to_string(sp.members) + " members)", member);
            }
        }
        const int pop = static_cast<int>(w.creatures().size());
        if (pop >= last_pop_high + 100) {
            last_pop_high = (pop / 100) * 100;
            push(d, "pop", "Population reached " + std::to_string(last_pop_high));
        }
        if (pop == 0 && !w.config().reseed && !extinct_logged) {
            extinct_logged = true;
            push(d, "extinct", "All creatures died out");
        } else if (pop > 0 && pop < 20 && !w.config().reseed && !low_pop_warned) {
            low_pop_warned = true;
            push(d, "warn", "Population fell to " + std::to_string(pop) + " — near extinction");
        } else if (pop >= 35) {
            low_pop_warned = false;
        }
        uint32_t max_gen = 0;
        uint64_t gen_leader = 0;
        for (const auto& c : w.creatures()) {
            if (c.generation > max_gen) { max_gen = c.generation; gen_leader = c.id; }
        }
        if (max_gen >= last_gen_milestone + 25) {
            last_gen_milestone = (max_gen / 25) * 25;
            push(d, "gen", "Lineage reached generation " + std::to_string(last_gen_milestone), gen_leader);
        }
        return next_id != before;
    }

    std::string to_json() const {
        std::ostringstream s;
        s << '[';
        for (size_t i = items.size(); i-- > 0;) {
            if (i + 1 < items.size()) s << ',';
            const auto& h = items[i];
            s << "{\"id\":" << h.id << ",\"day\":" << std::round(h.day * 10.0) / 10.0
              << ",\"kind\":" << encode::json_string(h.kind)
              << ",\"text\":" << encode::json_string(h.text)
              << ",\"creature_id\":" << h.creature_id << '}';
        }
        s << ']';
        return s.str();
    }
};

std::string safe_name(const std::string& n) {
    std::string out;
    for (char ch : n)
        if (std::isalnum(static_cast<unsigned char>(ch)) || ch == ' ' || ch == '-' || ch == '_') out += ch;
    while (!out.empty() && out.back() == ' ') out.pop_back();
    if (out.size() > 30) out.resize(30);
    return out.empty() ? "family" : out;
}

// Lists saved families as JSON: [{file, name, count, day, generation, hue}].
std::string list_families(const Options& o) {
    std::ostringstream s;
    s << '[';
    bool first = true;
    std::error_code ec;
    std::vector<fs::path> files;
    for (const auto& e : fs::directory_iterator(families_dir(o), ec))
        if (e.path().extension() == ".vfam") files.push_back(e.path());
    std::sort(files.begin(), files.end());
    for (const auto& p : files) {
        std::string err;
        const auto f = load_family(p.string(), &err);
        if (!first) s << ',';
        first = false;
        s << "{\"file\":" << encode::json_string(p.filename().string());
        if (f) s << ",\"name\":" << encode::json_string(f->name) << ",\"count\":" << f->genomes.size() << ",\"day\":" << f->from_day
                 << ",\"generation\":" << f->generation << ",\"hue\":" << f->hue;
        else s << ",\"error\":" << encode::json_string(err);
        s << '}';
    }
    s << ']';
    return s.str();
}

std::vector<std::string> split(const std::string& s, char sep) {
    std::vector<std::string> out;
    std::string cur;
    for (char ch : s) {
        if (ch == sep) { out.push_back(cur); cur.clear(); }
        else cur += ch;
    }
    out.push_back(cur);
    return out;
}

bool save_world(const World& w, const std::string& path, std::string* err) {
    const fs::path p(path);
    if (p.has_parent_path()) fs::create_directories(p.parent_path());
    const std::string tmp = path + ".tmp";
    if (!w.save(tmp, err)) return false;
    std::error_code ec;
    fs::rename(tmp, path, ec);
    if (ec) { *err = ec.message(); return false; }
    return true;
}

void run_assay(World const& w, Shared& sh, std::thread& worker) {
    {
        std::lock_guard<std::mutex> lk(sh.mu);
        if (sh.assay_running) return;
        sh.assay_running = true;
    }
    if (worker.joinable()) worker.join();
    const auto& cs = w.creatures();
    std::vector<Genome> current, random;
    const size_t n = std::min<size_t>(cs.size(), 40);
    for (size_t i = 0; i < n; ++i) current.push_back(cs[i * cs.size() / n].genome);
    Rng rng(4242);
    for (size_t i = 0; i < n; ++i) random.push_back(Genome::random(rng));
    const Config cfg = w.config();
    const float day = w.day();
    worker = std::thread([&sh, current = std::move(current), random = std::move(random), cfg, day, n]() {
        const AssaySummary a = summarize_assay(current, cfg);
        const AssaySummary b = summarize_assay(random, cfg);
        std::ostringstream s;
        s << "{\"n\":" << n << ",\"population\":" << encode::assay_summary(a) << ",\"random\":" << encode::assay_summary(b) << '}';
        std::lock_guard<std::mutex> lk(sh.mu);
        sh.assay_json = s.str();
        sh.assay_day = day;
        sh.assay_running = false;
    });
}

// The simulation thread: owns the world, runs it at the requested speed,
// publishes a frame about 15 times a second, and autosaves.
void simulate(std::optional<World>& wopt, const Options& o, Shared& sh) {
    World* wp = &*wopt;
#define world (*wp)  // the current world; a new one can replace it
    const double tps = world.config().ticks_per_second;
    const auto publish_every = std::chrono::milliseconds(66);
    const auto autosave_every = std::chrono::duration<double>(o.autosave_minutes * 60.0);
    auto last = Clock::now(), next_publish = last, last_save = last;
    auto speed_window_start = last;
    uint64_t speed_window_ticks = 0;
    double speed_window_busy = 0.0;      // seconds spent stepping in the window
    double ema_speed = -1.0, ema_capacity = -1.0, ema_ms = -1.0;
    double last_target = -2.0;           // speed setting the averages belong to
    double budget = 0.0;
    uint64_t saved_tick = world.tick();
    std::thread assay_worker;
    HighlightTracker highlights;
    bool multicore = false;  // the page's "Multi-core" switch (runtime only)
    highlights.reset(world);
    {
        std::lock_guard<std::mutex> lk(sh.mu);
        sh.highlights_json = highlights.to_json();
        sh.highlights_count = highlights.next_id;
    }

    auto do_save = [&]() -> bool {
        std::string err;
        const bool ok = save_world(world, o.world_path, &err);
        std::lock_guard<std::mutex> lk(sh.mu);
        if (ok) { sh.saved_day = world.day(); sh.save_error.clear(); saved_tick = world.tick(); }
        else sh.save_error = err;
        last_save = Clock::now();
        return ok;
    };

    while (!g_stop) {
        bool paused;
        double speed;
        std::vector<std::string> cmds;
        {
            std::lock_guard<std::mutex> lk(sh.mu);
            paused = sh.paused;
            speed = sh.speed;
            cmds.swap(sh.commands);
        }
        for (const auto& c : cmds) {
            const auto part = split(c, '\t');
            if (c == "save") do_save();
            else if (c == "assay") run_assay(world, sh, assay_worker);
            else if (part[0] == "learning" && part.size() == 2) {
                world.set_learning(part[1] == "1");
                std::lock_guard<std::mutex> lk(sh.mu);
                sh.learning = world.config().learning;
                sh.fire = world.config().fire;
                sh.wearing = world.config().wearing;
                sh.place_memory = world.config().place_memory;
                sh.social_learning = world.config().social_learning;
                sh.mind = mind_json(world.config());
            } else if (part[0] == "wearing" && part.size() == 2) {
                world.set_wearing(part[1] == "1");
                std::lock_guard<std::mutex> lk(sh.mu);
                sh.wearing = world.config().wearing;
                sh.place_memory = world.config().place_memory;
                sh.social_learning = world.config().social_learning;
                sh.mind = mind_json(world.config());
            } else if (part[0] == "place_memory" && part.size() == 2) {
                world.set_place_memory(part[1] == "1");
                std::lock_guard<std::mutex> lk(sh.mu);
                sh.place_memory = world.config().place_memory;
            } else if (part[0] == "social_learning" && part.size() == 2) {
                world.set_social_learning(part[1] == "1");
                std::lock_guard<std::mutex> lk(sh.mu);
                sh.social_learning = world.config().social_learning;
                sh.mind = mind_json(world.config());
            } else if (part[0] == "mind" && part.size() == 3) {
                world.set_mind_switch(part[1], part[2] == "1");
                std::lock_guard<std::mutex> lk(sh.mu);
                sh.mind = mind_json(world.config());
            } else if (part[0] == "rain" && part.size() == 2) {
                world.set_rain(part[1] == "1");
                std::lock_guard<std::mutex> lk(sh.mu);
                sh.rain = world.config().rain;
            } else if (part[0] == "creature_combat" && part.size() == 2) {
                world.set_creature_combat(part[1] == "1");
                std::lock_guard<std::mutex> lk(sh.mu);
                sh.creature_combat = world.config().creature_combat;
            } else if (part[0] == "fire" && part.size() == 2) {
                world.set_fire(part[1] == "1");
                std::lock_guard<std::mutex> lk(sh.mu);
                sh.fire = world.config().fire;
                sh.wearing = world.config().wearing;
                sh.place_memory = world.config().place_memory;
                sh.social_learning = world.config().social_learning;
                sh.mind = mind_json(world.config());
            } else if (c == "lightning") {
                // A god-tool strike at a random spot: tries a few spots and
                // stops at the first that catches.
                static uint64_t strike = 0x9e3779b97f4a7c15ULL;
                const float size = world.config().world_size;
                bool lit = false;
                for (int k = 0; k < 20 && !lit; ++k) {
                    strike = strike * 6364136223846793005ULL + 1442695040888963407ULL;
                    const float x = static_cast<float>((strike >> 40) & 0xffff) / 65535.0f * size;
                    const float y = static_cast<float>((strike >> 20) & 0xffff) / 65535.0f * size;
                    lit = world.ignite({x, y});
                }
                if (lit) highlights.push(world.day(), "fire", "Lightning struck (by hand) and the ground caught fire");
                else highlights.push(world.day(), "fire", "Lightning struck (by hand), but nothing was dry enough to burn");
                std::lock_guard<std::mutex> lk(sh.mu);
                sh.highlights_json = highlights.to_json();
                sh.highlights_count = highlights.next_id;
            } else if (part[0] == "extinction" && part.size() == 2) {
                world.set_reseed(part[1] != "1");
                std::lock_guard<std::mutex> lk(sh.mu);
                sh.reseed = world.config().reseed;
            } else if (part[0] == "save_family" && part.size() == 4) {
                // id, "family" or "species", name
                const uint64_t id = std::strtoull(part[1].c_str(), nullptr, 10);
                FamilyFile f;
                f.name = safe_name(part[3]);
                f.genomes = world.relatives_of(id, part[2] == "species");
                f.from_day = world.day();
                for (const auto& cr : world.creatures())
                    if (cr.id == id) { f.generation = cr.generation; f.hue = cr.genome.hue; }
                std::string msg;
                if (f.genomes.empty()) msg = "That creature is no longer alive, so nothing was saved.";
                else {
                    std::error_code ec;
                    fs::create_directories(families_dir(o), ec);
                    fs::path p = families_dir(o) / (f.name + ".vfam");
                    for (int k = 2; fs::exists(p); ++k) p = families_dir(o) / (f.name + " " + std::to_string(k) + ".vfam");
                    std::string err;
                    msg = save_family(p.string(), f, &err)
                              ? "Saved " + std::to_string(f.genomes.size()) + " creatures as \"" + p.stem().string() + "\"."
                              : "Could not save: " + err;
                }
                const std::string list = list_families(o);
                std::lock_guard<std::mutex> lk(sh.mu);
                sh.notice = msg;
                sh.families_json = list;
            } else if (part[0] == "multicore" && part.size() == 2) {
                multicore = part[1] == "1";
                world.set_threads(multicore ? multicore_threads() : 1);
                std::lock_guard<std::mutex> lk(sh.mu);
                sh.multicore = multicore;
            } else if (part[0] == "save_backup" && part.size() == 2) {
                // A snapshot of the running world under its own name; the
                // world keeps running from where it is.
                const fs::path p = unique_named_backup_path(o, part[1], world);
                std::string err;
                char day_buf[32];
                std::snprintf(day_buf, sizeof day_buf, "%.1f", static_cast<double>(world.day()));
                const bool ok = save_world(world, p.string(), &err);
                const std::string worlds = list_worlds(o);
                std::lock_guard<std::mutex> lk(sh.mu);
                sh.notice = ok ? "Saved a backup of this world (day " + std::string(day_buf) + ") as " + p.filename().string() + "."
                               : "Could not save the backup: " + err;
                sh.worlds_json = worlds;
            } else if (part[0] == "delete_backup" && part.size() == 2) {
                const std::string& file = part[1];
                std::string msg;
                const fs::path target = world_dir(o) / file;
                std::error_code ec;
                if (!is_safe_filename(file) || !(file.ends_with(".veldt") || file.ends_with(".veldt.bak"))) {
                    msg = "Invalid backup filename.";
                } else if (fs::path(file).filename() == fs::path(o.world_path).filename() ||
                           fs::equivalent(target, o.world_path, ec)) {
                    msg = "The active world file " + file + " is never deleted.";
                } else if (!fs::is_regular_file(target, ec)) {
                    msg = "No backup called " + file + ".";
                } else if (!fs::remove(target, ec) || ec) {
                    msg = "Could not delete " + file + (ec ? ": " + ec.message() : ".");
                } else {
                    msg = "Deleted the backup " + file + ".";
                }
                const std::string worlds = list_worlds(o);
                std::lock_guard<std::mutex> lk(sh.mu);
                sh.notice = msg;
                sh.worlds_json = worlds;
            } else if (part[0] == "new_world" && part.size() == 4) {
                // seed, allow extinction (1/0), comma-separated family files
                // A world with no one left alive is not kept (dead early
                // runs would pile up); any other is saved and kept as a backup.
                const bool keep = !world.creatures().empty();
                const float old_day = world.day();
                std::string msg;
                fs::path backup;
                std::string kept_msg;
                std::string backup_error;
                if (keep) {
                    std::error_code ec;
                    backup = unique_backup_path(o, world.day());
                    if (!do_save()) { std::lock_guard<std::mutex> lk(sh.mu); backup_error = "could not save the current world first (" + sh.save_error + ")"; }
                    else {
                        const bool copied = fs::copy_file(o.world_path, backup, fs::copy_options::none, ec);
                        if (ec || !copied) backup_error = ec ? ec.message() : "copy failed";
                    }
                    kept_msg = " The old one is kept as " + backup.filename().string() + ".";
                } else {
                    char day_buf[32];
                    std::snprintf(day_buf, sizeof day_buf, "%.1f", static_cast<double>(old_day));
                    kept_msg = std::string(" The old world (day ") + day_buf + ") had died out, so it was not kept as a backup.";
                }
                if (!backup_error.empty()) {
                    // Never replace a living world we could not keep a copy of.
                    std::lock_guard<std::mutex> lk(sh.mu);
                    sh.notice = "Did not start a new world: could not keep the current one as a backup (" + backup_error +
                                "). Nothing was changed.";
                } else {
                Config cfg;
                cfg.seed = std::strtoull(part[1].c_str(), nullptr, 10);
                cfg.reseed = part[2] != "1";
                std::vector<std::vector<Genome>> fams;
                std::vector<std::string> names;
                for (const auto& file : split(part[3], ',')) {
                    if (file.empty() || file.find('/') != std::string::npos || fams.size() >= 4) continue;
                    std::string err;
                    auto f = load_family((families_dir(o) / file).string(), &err);
                    if (!f || f->genomes.empty()) { msg += "Skipped " + file + ": " + err + " "; continue; }
                    fams.push_back(std::move(f->genomes));
                    names.push_back(f->name);
                }
                if (fams.empty()) wopt.emplace(cfg);
                else wopt.emplace(World::founded(cfg, fams, names));
                wp = &*wopt;
                world.set_threads(multicore ? multicore_threads() : 1);
                saved_tick = ~0ull;
                do_save();
                highlights.reset(world);
                const std::string worlds = list_worlds(o);
                msg += "Started a new world (seed " + part[1] + (fams.empty() ? ", random creatures" : ", " + std::to_string(fams.size()) + " saved famil" + (fams.size() == 1 ? "y" : "ies")) +
                       ")." + kept_msg;
                std::lock_guard<std::mutex> lk(sh.mu);
                sh.notice = msg;
                sh.meta = encode::world_meta(world);
                sh.stats = world.stats();
                sh.worlds_json = worlds;
                sh.highlights_json = highlights.to_json();
                sh.highlights_count = highlights.next_id;
                sh.assay_json = "null";
                sh.assay_day = -1.0f;
                sh.inspect_id = 0;
                sh.brain_id = 0;
                sh.brain_json = "null";
                sh.extinct_day = -1.0f;
                sh.reseed = world.config().reseed;
                sh.learning = world.config().learning;
                sh.fire = world.config().fire;
                sh.wearing = world.config().wearing;
                sh.place_memory = world.config().place_memory;
                sh.social_learning = world.config().social_learning;
                sh.mind = mind_json(world.config());
                sh.rain = world.config().rain;
                sh.creature_combat = world.config().creature_combat;
                ++sh.world_number;
                }
            } else if (part[0] == "load_world" && part.size() == 2) {
                const std::string& file = part[1];
                std::string msg;
                if (!is_safe_filename(file)) {
                    msg = "Invalid world filename.";
                    std::lock_guard<std::mutex> lk(sh.mu);
                    sh.notice = msg;
                } else {
                    const fs::path src = world_dir(o) / file;
                    std::string err;
                    auto loaded = World::load(src.string(), &err);
                    if (!loaded) {
                        std::lock_guard<std::mutex> lk(sh.mu);
                        sh.notice = "Could not load " + file + ": " + err;
                    } else {
                        const bool keep = !world.creatures().empty();
                        std::string kept_msg, backup_error;
                        if (keep) {
                            std::error_code ec;
                            const fs::path backup = unique_backup_path(o, world.day());
                            if (!do_save()) { std::lock_guard<std::mutex> lk(sh.mu); backup_error = "could not save the current world first (" + sh.save_error + ")"; }
                            else {
                                const bool copied = fs::copy_file(o.world_path, backup, fs::copy_options::none, ec);
                                if (ec || !copied) backup_error = ec ? ec.message() : "copy failed";
                            }
                            kept_msg = " Previous world kept as " + backup.filename().string() + ".";
                        } else {
                            kept_msg = " The previous world had died out, so it was not kept as a backup.";
                        }
                        if (!backup_error.empty()) {
                            std::lock_guard<std::mutex> lk(sh.mu);
                            sh.notice = "Did not load " + file + ": could not keep the current world as a backup (" +
                                        backup_error + "). Nothing was changed.";
                        } else {
                        wopt = std::move(loaded);
                        wp = &*wopt;
                        world.set_threads(multicore ? multicore_threads() : 1);
                        saved_tick = ~0ull;
                        do_save();
                        highlights.reset(world);
                        const std::string worlds = list_worlds(o);
                        char day_buf[32];
                        std::snprintf(day_buf, sizeof day_buf, "%.1f", static_cast<double>(world.day()));
                        msg = "Loaded " + file + " (day " + day_buf + ")." + kept_msg;
                        std::lock_guard<std::mutex> lk(sh.mu);
                        sh.notice = msg;
                        sh.meta = encode::world_meta(world);
                        sh.stats = world.stats();
                        sh.worlds_json = worlds;
                        sh.highlights_json = highlights.to_json();
                        sh.highlights_count = highlights.next_id;
                        sh.assay_json = "null";
                        sh.assay_day = -1.0f;
                        sh.inspect_id = 0;
                        sh.brain_id = 0;
                        sh.brain_json = "null";
                        sh.extinct_day = (world.creatures().empty() && !world.config().reseed) ? world.day() : -1.0f;
                        sh.reseed = world.config().reseed;
                        sh.learning = world.config().learning;
                sh.fire = world.config().fire;
                sh.wearing = world.config().wearing;
                sh.place_memory = world.config().place_memory;
                sh.social_learning = world.config().social_learning;
                sh.mind = mind_json(world.config());
                sh.rain = world.config().rain;
                sh.creature_combat = world.config().creature_combat;
                        sh.paused = false;
                        ++sh.world_number;
                        }
                    }
                }
            }
        }

        const auto now = Clock::now();
        const double wall_dt = std::min(0.25, std::chrono::duration<double>(now - last).count());
        last = now;
        uint64_t ran = 0;
        const auto busy_from = Clock::now();
        if (!paused) {
            if (speed > 0.0) {
                // Target speed: run the ticks owed, but never more than about
                // 50 ms at a time, so frames keep flowing smoothly when the
                // computer cannot keep up. A backlog beyond a tenth of a
                // second is dropped rather than raced through later, so the
                // world never lurches ahead to catch up.
                budget += wall_dt * tps * speed;
                budget = std::min(budget, std::max(1.0, 0.1 * tps * speed));
                const auto until = now + std::chrono::milliseconds(50);
                while (budget >= 1.0) {
                    world.step();
                    ++ran;
                    budget -= 1.0;
                    if ((ran & 7) == 0 && Clock::now() >= until) break;
                }
            } else {
                // Flat out on this one thread, coming up for air to publish.
                const auto until = now + std::chrono::milliseconds(50);
                while (Clock::now() < until) { world.step(); ++ran; }
                budget = 0.0;
            }
        } else {
            budget = 0.0;
        }
        speed_window_ticks += ran;
        if (ran) speed_window_busy += std::chrono::duration<double>(Clock::now() - busy_from).count();

        if (Clock::now() >= next_publish) {
            const double win = std::chrono::duration<double>(Clock::now() - speed_window_start).count();
            uint64_t want_brain = 0;
            {
                std::lock_guard<std::mutex> lk(sh.mu);
                want_brain = sh.inspect_id;
            }
            std::string frame = encode::frame(world);
            std::string brain_str = "null";
            if (want_brain != 0) {
                if (const auto snap = world.inspect_brain(want_brain)) brain_str = encode::brain(*snap);
            }
            const bool hl_changed = highlights.update(world);
            std::string hl_str = hl_changed ? highlights.to_json() : std::string();
            std::lock_guard<std::mutex> lk(sh.mu);
            sh.frame = std::move(frame);
            sh.brain_id = want_brain;
            sh.brain_json = std::move(brain_str);
            if (hl_changed) {
                sh.highlights_json = std::move(hl_str);
                sh.highlights_count = highlights.next_id;
            }
            if (sh.stats.size() != world.stats().size()) sh.stats = world.stats();
            sh.tick = world.tick();
            sh.day = world.day();
            sh.population = static_cast<int>(world.creatures().size());
            sh.food = static_cast<int>(world.food().size());
            sh.births = world.total_births();
            if (world.creatures().empty() && !world.config().reseed && sh.extinct_day < 0.0f) {
                sh.extinct_day = world.day();
                sh.paused = true;  // nothing left to watch evolve
            }
            // Speed feedback, measured over half-second windows and smoothed
            // over a few seconds so Max does not swing from frame to frame.
            // Changing the setting (or pausing) starts the averages afresh.
            const double target = paused ? -1.0 : speed;
            if (target != last_target) {
                last_target = target;
                ema_speed = -1.0;
                speed_window_start = Clock::now();
                speed_window_ticks = 0;
                speed_window_busy = 0.0;
                if (paused) sh.achieved_speed = 0.0;
            } else if (win >= 0.5) {
                auto ease = [](double& ema, double v) { ema = ema < 0.0 ? v : ema + 0.3 * (v - ema); };
                ease(ema_speed, static_cast<double>(speed_window_ticks) / win / tps);
                if (speed_window_ticks > 0 && speed_window_busy > 0.0) {
                    ease(ema_capacity, static_cast<double>(speed_window_ticks) / speed_window_busy / tps);
                    ease(ema_ms, 1000.0 * speed_window_busy / static_cast<double>(speed_window_ticks));
                }
                sh.achieved_speed = paused ? 0.0 : ema_speed;
                sh.capacity_speed = std::max(0.0, ema_capacity);
                sh.ms_per_tick = std::max(0.0, ema_ms);
                speed_window_start = Clock::now();
                speed_window_ticks = 0;
                speed_window_busy = 0.0;
            }
            next_publish = Clock::now() + publish_every;
        }

        if (o.autosave_minutes > 0 && Clock::now() - last_save >= autosave_every && world.tick() != saved_tick) do_save();

        // Rest between slices, unless the target speed is still owed ticks
        // (then the computer is the limit and resting would only lose speed).
        if (paused) std::this_thread::sleep_for(std::chrono::milliseconds(30));
        else if (speed > 0.0 && budget < 1.0) std::this_thread::sleep_for(std::chrono::milliseconds(8));
    }
    do_save();
    if (assay_worker.joinable()) assay_worker.join();
#undef world
}

// ---------------------------------------------------------------------------
// A tiny HTTP/1.1 server: one request per connection, localhost only.
// ---------------------------------------------------------------------------

std::string read_file(const std::string& path) {
    std::ifstream f(path, std::ios::binary);
    if (!f) return {};
    std::stringstream b;
    b << f.rdbuf();
    return b.str();
}

void respond(int fd, int code, const std::string& type, const std::string& body) {
    const char* reason = code == 200 ? "OK" : code == 403 ? "Forbidden" : code == 404 ? "Not Found" : code == 405 ? "Method Not Allowed" : "Bad Request";
    std::ostringstream h;
    h << "HTTP/1.1 " << code << ' ' << reason << "\r\nContent-Type: " << type << "\r\nContent-Length: " << body.size()
      << "\r\nCache-Control: no-store\r\nConnection: close\r\n\r\n";
    const std::string head = h.str();
    auto send_all = [fd](const char* p, size_t n) {
        while (n > 0) {
            const ssize_t k = ::send(fd, p, n, 0);
            if (k <= 0) return;
            p += k;
            n -= static_cast<size_t>(k);
        }
    };
    send_all(head.data(), head.size());
    send_all(body.data(), body.size());
}

std::string query_param(const std::string& query, const std::string& key) {
    size_t pos = 0;
    while (pos < query.size()) {
        const size_t amp = query.find('&', pos);
        const std::string part = query.substr(pos, amp == std::string::npos ? std::string::npos : amp - pos);
        const size_t eq = part.find('=');
        if (part.substr(0, eq) == key) return eq == std::string::npos ? "" : part.substr(eq + 1);
        if (amp == std::string::npos) break;
        pos = amp + 1;
    }
    return {};
}

std::string url_decode(const std::string& v) {
    std::string out;
    for (size_t i = 0; i < v.size(); ++i) {
        if (v[i] == '+') out += ' ';
        else if (v[i] == '%' && i + 2 < v.size() && std::isxdigit(static_cast<unsigned char>(v[i + 1])) &&
                 std::isxdigit(static_cast<unsigned char>(v[i + 2]))) {
            out += static_cast<char>(std::strtol(v.substr(i + 1, 2).c_str(), nullptr, 16));
            i += 2;
        } else out += v[i];
    }
    return out;
}

std::string status_json(Shared& sh, const Options& o) {
    std::ostringstream s;
    s << "{\"tick\":" << sh.tick << ",\"day\":" << sh.day << ",\"population\":" << sh.population
      << ",\"food\":" << sh.food << ",\"births\":" << sh.births << ",\"paused\":" << (sh.paused ? "true" : "false")
      << ",\"speed\":" << sh.speed << ",\"achieved_speed\":" << sh.achieved_speed
      << ",\"capacity_speed\":" << sh.capacity_speed << ",\"ms_per_tick\":" << sh.ms_per_tick
      << ",\"saved_day\":" << sh.saved_day
      << ",\"save_error\":" << encode::json_string(sh.save_error) << ",\"world_path\":" << encode::json_string(o.world_path)
      << ",\"stats_count\":" << sh.stats.size() << ",\"assay_running\":" << (sh.assay_running ? "true" : "false")
      << ",\"assay_day\":" << sh.assay_day << ",\"assay\":" << sh.assay_json
      << ",\"reseed\":" << (sh.reseed ? "true" : "false") << ",\"learning\":" << (sh.learning ? "true" : "false") << ",\"fire\":" << (sh.fire ? "true" : "false") << ",\"wearing\":" << (sh.wearing ? "true" : "false") << ",\"place_memory\":" << (sh.place_memory ? "true" : "false") << ",\"social_learning\":" << (sh.social_learning ? "true" : "false") << ",\"rain\":" << (sh.rain ? "true" : "false") << ",\"creature_combat\":" << (sh.creature_combat ? "true" : "false") << ",\"mind\":" << sh.mind << ",\"extinct_day\":" << sh.extinct_day
      << ",\"multicore\":" << (sh.multicore ? "true" : "false") << ",\"cores\":" << multicore_threads()
      << ",\"world_number\":" << sh.world_number << ",\"highlights_count\":" << sh.highlights_count
      << ",\"notice\":" << encode::json_string(sh.notice) << '}';
    return s.str();
}

void handle(int fd, Shared& sh, const Options& o) {
    std::string req;
    char buf[4096];
    while (req.find("\r\n\r\n") == std::string::npos && req.size() < 65536) {
        const ssize_t n = ::recv(fd, buf, sizeof buf, 0);
        if (n <= 0) break;
        req.append(buf, static_cast<size_t>(n));
    }
    std::istringstream line(req.substr(0, req.find("\r\n")));
    std::string method, target;
    line >> method >> target;
    const size_t qm = target.find('?');
    const std::string path = target.substr(0, qm);
    const std::string query = qm == std::string::npos ? "" : target.substr(qm + 1);
    const std::string& dir = o.viewer_dir;

    if (method == "GET" && (path == "/" || path == "/index.html")) {
        const std::string page = read_file(dir + "/live.html");
        return page.empty() ? respond(fd, 404, "text/plain", "live.html missing") : respond(fd, 200, "text/html; charset=utf-8", page);
    }
    if (method == "GET" && (path == "/veldt-view.js" || path == "/veldt-view.css")) {
        const std::string body = read_file(dir + path);
        const std::string type = path.ends_with(".js") ? "text/javascript; charset=utf-8" : "text/css; charset=utf-8";
        return body.empty() ? respond(fd, 404, "text/plain", "missing") : respond(fd, 200, type, body);
    }
    if (method == "GET" && path == "/api/frame") {
        std::lock_guard<std::mutex> lk(sh.mu);
        return respond(fd, 200, "application/json", "{\"status\":" + status_json(sh, o) + ",\"frame\":" + sh.frame + "}");
    }
    if (method == "GET" && path == "/api/meta") {
        std::lock_guard<std::mutex> lk(sh.mu);
        return respond(fd, 200, "application/json", "{" + sh.meta + "}");
    }
    if (method == "GET" && path == "/api/stats") {
        const size_t from = static_cast<size_t>(std::strtoull(query_param(query, "from").c_str(), nullptr, 10));
        std::lock_guard<std::mutex> lk(sh.mu);
        std::ostringstream s;
        s << "{\"from\":" << std::min(from, sh.stats.size()) << ",\"stats\":" << encode::stats(sh.stats, from) << '}';
        return respond(fd, 200, "application/json", s.str());
    }
    if (method == "GET" && path == "/api/families") {
        std::lock_guard<std::mutex> lk(sh.mu);
        return respond(fd, 200, "application/json", sh.families_json);
    }
    if (method == "GET" && path == "/api/worlds") {
        std::lock_guard<std::mutex> lk(sh.mu);
        return respond(fd, 200, "application/json", sh.worlds_json);
    }
    if (method == "GET" && path == "/api/highlights") {
        std::lock_guard<std::mutex> lk(sh.mu);
        return respond(fd, 200, "application/json", sh.highlights_json);
    }
    if (method == "GET" && path == "/api/brain") {
        const uint64_t id = std::strtoull(query_param(query, "id").c_str(), nullptr, 10);
        std::lock_guard<std::mutex> lk(sh.mu);
        sh.inspect_id = id;
        return respond(fd, 200, "application/json", (id != 0 && sh.brain_id == id) ? sh.brain_json : "null");
    }
    if (path == "/api/control") {
        if (method != "POST") return respond(fd, 405, "text/plain", "use POST");
        // If a browser sent an Origin header, only allow our own local page.
        {
            std::string origin;
            std::istringstream hdrs(req.substr(0, req.find("\r\n\r\n")));
            std::string h;
            std::getline(hdrs, h);  // request line
            while (std::getline(hdrs, h)) {
                if (!h.empty() && h.back() == '\r') h.pop_back();
                const size_t colon = h.find(':');
                if (colon == std::string::npos) continue;
                std::string key = h.substr(0, colon);
                for (char& ch : key) ch = static_cast<char>(std::tolower(static_cast<unsigned char>(ch)));
                if (key == "origin") {
                    origin = h.substr(colon + 1);
                    while (!origin.empty() && (origin.front() == ' ' || origin.front() == '\t')) origin.erase(origin.begin());
                    break;
                }
            }
            const std::string port_str = std::to_string(o.port);
            if (!origin.empty() && origin != "http://127.0.0.1:" + port_str && origin != "http://localhost:" + port_str)
                return respond(fd, 403, "text/plain", "forbidden origin");
        }
        const std::string cmd = query_param(query, "cmd");
        std::lock_guard<std::mutex> lk(sh.mu);
        if (cmd == "pause") sh.paused = true;
        else if (cmd == "play") sh.paused = false;
        else if (cmd == "speed") {
            const double v = std::strtod(query_param(query, "x").c_str(), nullptr);
            if (v < 0.0 || v > 1000.0) return respond(fd, 400, "text/plain", "bad speed");
            sh.speed = v;
            sh.paused = false;
        } else if (cmd == "save" || cmd == "assay") sh.commands.push_back(cmd);
        else if (cmd == "learning") sh.commands.push_back("learning\t" + std::string(query_param(query, "on") == "1" ? "1" : "0"));
        else if (cmd == "extinction") sh.commands.push_back("extinction\t" + std::string(query_param(query, "on") == "1" ? "1" : "0"));
        else if (cmd == "fire") sh.commands.push_back("fire\t" + std::string(query_param(query, "on") == "1" ? "1" : "0"));
        else if (cmd == "wearing") sh.commands.push_back("wearing\t" + std::string(query_param(query, "on") == "1" ? "1" : "0"));
        else if (cmd == "place_memory") sh.commands.push_back("place_memory\t" + std::string(query_param(query, "on") == "1" ? "1" : "0"));
        else if (cmd == "social_learning") sh.commands.push_back("social_learning\t" + std::string(query_param(query, "on") == "1" ? "1" : "0"));
        else if (cmd == "mind") {
            const std::string name = query_param(query, "name");
            if (name == "normalized_td" || name == "nonlinear_critic" || name == "slow_intent" || name == "rest_replay" || name == "curiosity")
                sh.commands.push_back("mind\t" + name + "\t" + std::string(query_param(query, "on") == "1" ? "1" : "0"));
        }
        else if (cmd == "rain") sh.commands.push_back("rain\t" + std::string(query_param(query, "on") == "1" ? "1" : "0"));
        else if (cmd == "creature_combat") sh.commands.push_back("creature_combat\t" + std::string(query_param(query, "on") == "1" ? "1" : "0"));
        else if (cmd == "lightning") sh.commands.push_back("lightning");
        else if (cmd == "multicore") {
            sh.multicore = query_param(query, "on") == "1";
            sh.commands.push_back("multicore\t" + std::string(sh.multicore ? "1" : "0"));
        } else if (cmd == "save_backup") {
            std::string name = url_decode(query_param(query, "name"));
            for (char& ch : name) if (ch == '\t') ch = ' ';
            sh.commands.push_back("save_backup\t" + name);
            sh.notice = "Saving a backup...";
        } else if (cmd == "delete_backup") {
            std::string file = url_decode(query_param(query, "file"));
            for (char& ch : file) if (ch == '\t') ch = ' ';
            sh.commands.push_back("delete_backup\t" + file);
            sh.notice = "Deleting " + file + "...";
        } else if (cmd == "save_family") {
            const std::string by = query_param(query, "by") == "species" ? "species" : "family";
            sh.commands.push_back("save_family\t" + query_param(query, "id") + "\t" + by + "\t" + url_decode(query_param(query, "name")));
            sh.notice = "Saving...";
        } else if (cmd == "new_world") {
            std::string fams = url_decode(query_param(query, "families"));
            for (char& ch : fams) if (ch == '\t') ch = ' ';
            sh.commands.push_back("new_world\t" + std::to_string(std::strtoull(query_param(query, "seed").c_str(), nullptr, 10)) + "\t" +
                                  (query_param(query, "extinct") == "1" ? "1" : "0") + "\t" + fams);
            sh.notice = "Starting a new world...";
        } else if (cmd == "load_world") {
            std::string file = url_decode(query_param(query, "file"));
            for (char& ch : file) if (ch == '\t') ch = ' ';
            sh.commands.push_back("load_world\t" + file);
            sh.notice = "Loading " + file + "...";
        }
        else return respond(fd, 400, "text/plain", "unknown command");
        return respond(fd, 200, "application/json", status_json(sh, o));
    }
    respond(fd, 404, "text/plain", "not found");
}

}  // namespace

int main(int argc, char** argv) {
    Options o;
    if (!parse(argc, argv, o)) return 0;

    std::optional<World> world;
    if (!o.fresh && fs::exists(o.world_path)) {
        std::string err;
        world = World::load(o.world_path, &err);
        if (!world) {
            std::cerr << "could not load " << o.world_path << ": " << err << "\n"
                      << "start a fresh world with --new (the old file is kept as a backup first)\n";
            return 1;
        }
        std::printf("continuing %s from day %.1f\n", o.world_path.c_str(), static_cast<double>(world->day()));
    } else {
        if (fs::exists(o.world_path)) {
            // Keep the old file under a name no earlier backup uses, and never
            // go on if that copy failed: the new world will autosave over
            // world_path.
            const fs::path backup = unique_new_backup_path(o);
            std::error_code ec;
            const bool copied = fs::copy_file(o.world_path, backup, fs::copy_options::none, ec);
            if (ec || !copied || !fs::exists(backup)) {
                std::cerr << "could not keep the previous world as " << backup.string() << ": "
                          << (ec ? ec.message() : std::string("copy failed")) << "\n"
                          << "nothing was changed; " << o.world_path << " is untouched\n";
                return 1;
            }
            std::printf("kept the previous world as %s\n", backup.string().c_str());
        }
        Config cfg;
        cfg.seed = o.seed;
        cfg.heredity = !o.control;
        world.emplace(cfg);
        std::printf("started a new world, seed %llu\n", static_cast<unsigned long long>(cfg.seed));
    }

    Shared sh;
    sh.meta = encode::world_meta(*world);
    sh.stats = world->stats();
    sh.frame = encode::frame(*world);
    sh.tick = world->tick();
    sh.day = world->day();
    sh.reseed = world->config().reseed;
    sh.learning = world->config().learning;
    sh.fire = world->config().fire;
    sh.wearing = world->config().wearing;
    sh.place_memory = world->config().place_memory;
    sh.social_learning = world->config().social_learning;
    sh.mind = mind_json(world->config());
    sh.rain = world->config().rain;
    sh.creature_combat = world->config().creature_combat;
    sh.families_json = list_families(o);
    sh.worlds_json = list_worlds(o);

    const int srv = ::socket(AF_INET, SOCK_STREAM, 0);
    int one = 1;
    ::setsockopt(srv, SOL_SOCKET, SO_REUSEADDR, &one, sizeof one);
    sockaddr_in addr{};
    addr.sin_family = AF_INET;
    addr.sin_port = htons(static_cast<uint16_t>(o.port));
    addr.sin_addr.s_addr = htonl(INADDR_LOOPBACK);  // this machine only
    if (::bind(srv, reinterpret_cast<sockaddr*>(&addr), sizeof addr) != 0 || ::listen(srv, 16) != 0) {
        std::cerr << "port " << o.port << " is busy. Is veldt_live already running? Try --port 8081\n";
        return 1;
    }

    std::signal(SIGINT, on_signal);
    std::signal(SIGTERM, on_signal);
    std::signal(SIGPIPE, SIG_IGN);

    std::thread sim([&] { simulate(world, o, sh); });

    const std::string url = "http://127.0.0.1:" + std::to_string(o.port) + "/";
    std::printf("Veldt is live at %s  (Ctrl-C to stop; the world saves itself)\n", url.c_str());
    std::fflush(stdout);
    if (o.open_browser) {
        const std::string cmd = "open '" + url + "' >/dev/null 2>&1 &";
        if (std::system(cmd.c_str()) != 0) std::printf("open %s in your browser\n", url.c_str());
    }

    const pid_t parent = ::getppid();
    while (!g_stop) {
        // Started by Veldt.app: if the app goes away without stopping us, save and stop.
        if (o.exit_with_parent && ::getppid() != parent) break;
        pollfd p{srv, POLLIN, 0};
        if (::poll(&p, 1, 250) <= 0) continue;
        const int fd = ::accept(srv, nullptr, nullptr);
        if (fd < 0) continue;
        timeval tv{2, 0};
        ::setsockopt(fd, SOL_SOCKET, SO_RCVTIMEO, &tv, sizeof tv);
        handle(fd, sh, o);
        ::close(fd);
    }
    ::close(srv);
    g_stop = true;
    std::printf("\nstopping, saving the world...\n");
    sim.join();
    std::printf("saved %s at day %.1f\n", o.world_path.c_str(), static_cast<double>(world->day()));
    return 0;
}
