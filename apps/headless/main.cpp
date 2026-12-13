// veldt_headless: runs the simulation without graphics, prints daily stats,
// and can write a CSV of stats plus a self-contained HTML replay viewer.
//
//   veldt_headless --days 30 --seed 7 --html out/run.html --csv out/run.csv
//   veldt_headless --days 30 --seed 7 --control      # no heredity, for comparison
//   veldt_headless --days 30 --save out/world.veldt   # keep the world
//   veldt_headless --load out/world.veldt --days 30 --save out/world.veldt   # continue it

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <optional>
#include <iostream>
#include <sstream>
#include <string>
#include <vector>

#include "../common/encode.hpp"
#include "veldt/assay.hpp"
#include "veldt/world.hpp"

using namespace veldt;

namespace {

struct Options {
    uint64_t seed = 1;
    float days = 30.0f;
    bool control = false;
    bool quiet = false;
    std::string csv_path;
    std::string html_path;
    std::string json_path;
    int record_every = 6;        // ticks between recorded frames (5 per sim second)
    float clip_seconds = 60.0f;  // length of each recorded clip
    int assay = 60;              // genomes to test in the foraging assay (0 = skip)
    std::string load_path;
    std::string save_path;
    bool seed_given = false;
    bool no_wolves = false;
    int threads = 1;             // think-phase threads (same world bit for bit)
};

struct AssayResult {
    bool ran = false;
    size_t n = 0;
    AssaySummary population;
    AssaySummary random;
};

void usage() {
    std::cout <<
        "usage: veldt_headless [options]\n"
        "  --seed N            world seed (default 1)\n"
        "  --days D            simulated days to run (default 30); with --load, days to add\n"
        "  --load PATH         continue a saved world instead of starting a new one\n"
        "  --save PATH         save the world at the end, to continue it later\n"
        "  --control           no heredity: offspring get random brains (baseline)\n"
        "  --no-wolves         a new world without wolves (for comparison)\n"
        "  --csv PATH          write stats samples as CSV\n"
        "  --html PATH         write a self-contained replay viewer\n"
        "  --json PATH         write the raw replay JSON\n"
        "  --record-every K    ticks between recorded frames (default 6)\n"
        "  --clip-seconds S    length of each recorded clip (default 60)\n"
        "  --assay N           foraging assay on N creatures vs N random brains (default 60, 0 = off)\n"
        "  --threads N         think on N threads (default 1; the world is the same bit for bit)\n"
        "  --quiet             only print the summary\n";
}

bool parse(int argc, char** argv, Options& o) {
    for (int i = 1; i < argc; ++i) {
        const std::string a = argv[i];
        auto next = [&]() -> const char* {
            if (i + 1 >= argc) { std::cerr << "missing value for " << a << "\n"; std::exit(2); }
            return argv[++i];
        };
        if (a == "--seed") { o.seed = std::strtoull(next(), nullptr, 10); o.seed_given = true; }
        else if (a == "--load") o.load_path = next();
        else if (a == "--no-wolves") o.no_wolves = true;
        else if (a == "--save") o.save_path = next();
        else if (a == "--days") o.days = std::strtof(next(), nullptr);
        else if (a == "--control") o.control = true;
        else if (a == "--quiet") o.quiet = true;
        else if (a == "--threads") o.threads = std::max(1, std::atoi(next()));
        else if (a == "--assay") o.assay = std::max(0, std::atoi(next()));
        else if (a == "--csv") o.csv_path = next();
        else if (a == "--html") o.html_path = next();
        else if (a == "--json") o.json_path = next();
        else if (a == "--record-every") o.record_every = std::max(1, std::atoi(next()));
        else if (a == "--clip-seconds") o.clip_seconds = std::strtof(next(), nullptr);
        else if (a == "--help" || a == "-h") { usage(); return false; }
        else { std::cerr << "unknown option " << a << "\n"; usage(); std::exit(2); }
    }
    return true;
}

// Replay recording: a few clips (start, middle, end) of compact integer frames.
struct Recorder {
    struct Clip {
        std::string label;
        uint64_t start = 0;
        uint64_t end = 0;
        std::vector<std::string> frames;
    };
    std::vector<Clip> clips;
    int every = 6;

    void maybe_record(const World& w) {
        for (auto& clip : clips) {
            if (w.tick() < clip.start || w.tick() >= clip.end) continue;
            if ((w.tick() - clip.start) % static_cast<uint64_t>(every) != 0) continue;
            clip.frames.push_back(frame(w));
        }
    }

    static std::string frame(const World& w) { return encode::frame(w); }
};

std::string replay_json(const World& w, float start_day, const Recorder& rec, const AssayResult& assay) {
    std::ostringstream s;
    s << "{\"meta\":{" << encode::world_meta(w) << ",\"start_day\":" << start_day << ",\"end_day\":" << w.day()
      << ",\"record_every\":" << rec.every << ",\"total_births\":" << w.total_births();
    if (assay.ran) {
        s << ",\"assay\":{\"n\":" << assay.n << ",\"population\":" << encode::assay_summary(assay.population)
          << ",\"random\":" << encode::assay_summary(assay.random) << '}';
    }
    s << "},\"stats\":" << encode::stats(w) << ",\"clips\":[";
    for (size_t i = 0; i < rec.clips.size(); ++i) {
        const auto& clip = rec.clips[i];
        if (i) s << ',';
        s << "{\"label\":\"" << clip.label << "\",\"frames\":[";
        for (size_t k = 0; k < clip.frames.size(); ++k) {
            if (k) s << ',';
            s << clip.frames[k];
        }
        s << "]}";
    }
    s << "]}";
    return s.str();
}

bool write_file(const std::string& path, const std::string& data) {
    std::ofstream f(path, std::ios::binary);
    if (!f) { std::cerr << "cannot write " << path << "\n"; return false; }
    f << data;
    return static_cast<bool>(f);
}

std::string read_text(const std::string& path) {
    std::ifstream t(path, std::ios::binary);
    if (!t) return {};
    std::stringstream buf;
    buf << t.rdbuf();
    return buf.str();
}

bool write_html(const std::string& path, const std::string& json) {
    const std::string dir = VELDT_VIEWER_DIR;
    std::string html = read_text(dir + "/replay.html");
    const std::string lib = read_text(dir + "/veldt-view.js");
    if (html.empty() || lib.empty()) { std::cerr << "cannot read viewer files in " << dir << "\n"; return false; }
    // The replay must be one self-contained file, so inline the shared script.
    const std::string tag = "<script src=\"veldt-view.js\"></script>";
    const auto at_lib = html.find(tag);
    if (at_lib == std::string::npos) { std::cerr << "replay.html does not load veldt-view.js\n"; return false; }
    html.replace(at_lib, tag.size(), "<script>\n" + lib + "\n</script>");
    const std::string css = read_text(dir + "/veldt-view.css");
    const std::string link = "<link rel=\"stylesheet\" href=\"veldt-view.css\">";
    const auto at_css = html.find(link);
    if (css.empty() || at_css == std::string::npos) { std::cerr << "cannot inline veldt-view.css\n"; return false; }
    html.replace(at_css, link.size(), "<style>\n" + css + "\n</style>");
    const std::string marker = "/*REPLAY_DATA*/null";
    const auto at = html.find(marker);
    if (at == std::string::npos) { std::cerr << "viewer template has no data marker\n"; return false; }
    html.replace(at, marker.size(), json);
    return write_file(path, html);
}

void write_csv(const std::string& path, const World& w) {
    std::ofstream f(path);
    f << "tick,day,population,food,births,deaths,reseeds,food_per_creature_min,mean_generation,max_generation,"
         "mean_hidden,mean_size,mean_speed,mean_vision,mean_energy_frac\n";
    for (const auto& s : w.stats()) {
        f << s.tick << ',' << s.day << ',' << s.population << ',' << s.food << ',' << s.births << ',' << s.deaths
          << ',' << s.reseeds << ',' << s.food_per_creature_min << ',' << s.mean_generation << ','
          << s.max_generation << ',' << s.mean_hidden << ',' << s.mean_size << ',' << s.mean_speed << ','
          << s.mean_vision << ',' << s.mean_energy_frac << '\n';
    }
}

// Mean foraging rate over the samples whose day falls in [from, to).
float mean_food_rate(const World& w, float from, float to) {
    double sum = 0;
    int n = 0;
    for (const auto& s : w.stats()) {
        if (s.day > from && s.day <= to) { sum += s.food_per_creature_min; ++n; }
    }
    return n ? static_cast<float>(sum / n) : 0.0f;
}

}  // namespace

int main(int argc, char** argv) {
    Options o;
    if (!parse(argc, argv, o)) return 0;

    std::optional<World> loaded;
    if (!o.load_path.empty()) {
        std::string err;
        loaded = World::load(o.load_path, &err);
        if (!loaded) { std::cerr << "could not load " << o.load_path << ": " << err << "\n"; return 1; }
        if (o.seed_given || o.control) std::cerr << "note: --seed and --control are ignored when continuing a saved world\n";
    } else {
        Config cfg;
        cfg.seed = o.seed;
        cfg.heredity = !o.control;
        cfg.wolves_enabled = !o.no_wolves;
        loaded.emplace(cfg);
    }
    World& world = *loaded;
    world.set_threads(o.threads);
    const Config& cfg = world.config();
    const bool control = !cfg.heredity;

    const uint64_t start_tick = world.tick();
    const float start_day = world.day();
    const auto total_ticks = start_tick + static_cast<uint64_t>(std::llround(o.days * cfg.ticks_per_day()));
    const auto clip_ticks = static_cast<uint64_t>(std::llround(o.clip_seconds * cfg.ticks_per_second));
    const bool recording = !o.html_path.empty() || !o.json_path.empty();

    Recorder rec;
    rec.every = o.record_every;
    if (recording) {
        const uint64_t last_start = total_ticks - start_tick > clip_ticks ? total_ticks - clip_ticks : start_tick;
        auto add_clip = [&](const char* name, uint64_t at) {
            at = std::clamp(at, start_tick, last_start);
            char label[64];
            std::snprintf(label, sizeof label, "%s (day %.1f)", name, static_cast<double>(at) / cfg.ticks_per_day());
            rec.clips.push_back({label, at, at + clip_ticks, {}});
        };
        add_clip("Start", start_tick);
        add_clip("Middle", start_tick + (total_ticks - start_tick) / 2);
        add_clip("End", last_start);
    }

    if (!o.quiet) {
        if (start_tick > 0) {
            std::printf("Veldt Phase 0  continuing seed=%llu from day %.1f for %.1f more days  %s\n",
                        static_cast<unsigned long long>(cfg.seed), static_cast<double>(start_day),
                        static_cast<double>(o.days), control ? "CONTROL (no heredity)" : "evolution");
        } else {
            std::printf("Veldt Phase 0  seed=%llu  days=%.1f  %s\n", static_cast<unsigned long long>(cfg.seed),
                        static_cast<double>(o.days), control ? "CONTROL (no heredity)" : "evolution");
        }
        std::printf("%5s %5s %5s %6s %6s %6s %9s %7s %6s %6s %5s %5s %6s %6s %6s %6s %6s %6s %6s %5s %5s %4s %4s %4s %6s %5s %5s %5s %5s %5s %5s %5s %5s %5s %4s\n", "day", "pop", "food", "births",
                    "deaths", "reseed", "food/min", "meanGen", "maxGen", "hidden", "size", "speed", "vision", "wolves",
                    "eaten", "killed", "nnDist", "call%", "callW%", "kin", "2par%", "grz", "grzW", "hunt",
                    "thirst", "hyd", "temp", "fat", "coat", "diet", "meat", "hold", "throw", "hits", "spp");
    }

    const auto t0 = std::chrono::steady_clock::now();
    const auto ticks_per_day = static_cast<uint64_t>(cfg.ticks_per_day());
    double day_two_parent = 0;
    int day_grazers_caught = 0, day_grazers_hunted = 0;
    int day_thirst = 0, day_meat = 0, day_throws = 0, day_hits = 0;
    int day_births = 0, day_deaths = 0, day_reseeds = 0, day_wolf_kills = 0, day_wolves_killed = 0;
    size_t seen_samples = world.stats().size();
    while (world.tick() < total_ticks) {
        if (recording) rec.maybe_record(world);
        world.step();
        const auto& st = world.stats();
        for (; seen_samples < st.size(); ++seen_samples) {
            day_births += st[seen_samples].births;
            day_deaths += st[seen_samples].deaths;
            day_reseeds += st[seen_samples].reseeds;
            day_grazers_caught += st[seen_samples].grazers_caught;
            day_grazers_hunted += st[seen_samples].grazers_hunted;
            day_thirst += st[seen_samples].thirst_deaths;
            day_meat += st[seen_samples].meat_eaten;
            day_throws += st[seen_samples].throws;
            day_hits += st[seen_samples].stone_hits;
            day_two_parent += static_cast<double>(st[seen_samples].two_parent_share) * st[seen_samples].births;
            day_wolf_kills += st[seen_samples].wolf_kills;
            day_wolves_killed += st[seen_samples].wolves_killed;
        }
        if (world.tick() % ticks_per_day == 0 && !st.empty() && !o.quiet) {
            const auto& s = st.back();
            const float d = world.day();
            std::printf("%5.0f %5d %5d %6d %6d %6d %9.2f %7.1f %6u %6.2f %5.2f %5.2f %6.2f %6d %6d %6d %6.2f %6.0f %6.0f %5.2f %5.0f %4d %4d %4d %6d %5.2f %5.2f %5.2f %5.2f %5.2f %5d %5d %5d %5d %4d\n",
                        static_cast<double>(d), s.population, s.food, day_births, day_deaths, day_reseeds,
                        static_cast<double>(mean_food_rate(world, d - 1.0f, d)),
                        static_cast<double>(s.mean_generation), s.max_generation,
                        static_cast<double>(s.mean_hidden), static_cast<double>(s.mean_size),
                        static_cast<double>(s.mean_speed), static_cast<double>(s.mean_vision), s.wolves, day_wolf_kills,
                        day_wolves_killed, static_cast<double>(s.mean_neighbor_dist),
                        100.0 * static_cast<double>(s.calling_share), 100.0 * static_cast<double>(std::max(0.0f, s.calling_near_wolf_share)),
                        static_cast<double>(s.mean_neighbor_kinship), 100.0 * day_two_parent / std::max(1, day_births),
                        s.grazers, day_grazers_caught, day_grazers_hunted, day_thirst,
                        static_cast<double>(s.mean_hydration), static_cast<double>(s.mean_body_temp),
                        static_cast<double>(s.mean_fat), static_cast<double>(s.mean_coat),
                        static_cast<double>(s.mean_diet), day_meat, s.holding, day_throws, day_hits, s.species);
            std::fflush(stdout);
            day_births = day_deaths = day_reseeds = day_wolf_kills = day_wolves_killed = 0;
            day_two_parent = 0;
            day_grazers_caught = day_grazers_hunted = 0;
            day_thirst = day_meat = day_throws = day_hits = 0;
        }
    }
    const double secs = std::max(1e-9, std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count());

    const float d = world.day();
    const float late = mean_food_rate(world, std::max(0.0f, d - 3.0f), d);
    std::printf("summary seed=%llu mode=%s day=%.1f pop=%zu wolves=%zu births=%llu reseeds=%llu eaten-by-wolves=%llu "
                "wolves-killed=%llu food/min last-3-days=%.2f hash=%016llx  (%.1fs, %.0f ticks/s)\n",
                static_cast<unsigned long long>(cfg.seed), control ? "control" : "evolve", static_cast<double>(d),
                world.creatures().size(), world.wolves().size(), static_cast<unsigned long long>(world.total_births()),
                static_cast<unsigned long long>(world.total_reseeds()),
                static_cast<unsigned long long>(world.total_wolf_kills()),
                static_cast<unsigned long long>(world.total_wolves_killed()), static_cast<double>(late),
                static_cast<unsigned long long>(world.hash()), secs,
                static_cast<double>(world.tick() - start_tick) / secs);

    AssayResult assay;
    if (o.assay > 0 && !world.creatures().empty()) {
        // Same standard arenas for both groups, so the scores are comparable.
        const auto& cs = world.creatures();
        std::vector<Genome> current, random;
        const size_t n = std::min(cs.size(), static_cast<size_t>(o.assay));
        for (size_t i = 0; i < n; ++i) current.push_back(cs[i * cs.size() / n].genome);
        Rng rng(4242);
        for (size_t i = 0; i < n; ++i) random.push_back(Genome::random(rng));
        assay = {true, n, summarize_assay(current, cfg), summarize_assay(random, cfg)};
        for (int k = 0; k < 2; ++k) {
            const AssaySummary& a = k == 0 ? assay.population : assay.random;
            std::printf("assay (pellets eaten alone in 60s, %zu each)  %-8s mean=%5.2f median=%5.2f top25%%=%5.2f eating=%3.0f%%\n",
                        n, k == 0 ? (control ? "final" : "evolved") : "random", static_cast<double>(a.mean),
                        static_cast<double>(a.median), static_cast<double>(a.top_quartile),
                        static_cast<double>(a.share_eating * 100));
        }
    }

    if (!o.csv_path.empty()) write_csv(o.csv_path, world);
    if (recording) {
        const std::string json = replay_json(world, start_day, rec, assay);
        if (!o.json_path.empty() && !write_file(o.json_path, json)) return 1;
        if (!o.html_path.empty() && !write_html(o.html_path, json)) return 1;
    }
    if (!o.save_path.empty()) {
        std::string err;
        if (!world.save(o.save_path, &err)) { std::cerr << "could not save: " << err << "\n"; return 1; }
        std::printf("saved world at day %.1f to %s (continue with --load %s)\n", static_cast<double>(d),
                    o.save_path.c_str(), o.save_path.c_str());
    }
    return 0;
}
