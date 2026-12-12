// veldt_live: runs a Veldt world nonstop in real time and serves a live view
// to the browser at http://127.0.0.1:8080. The world saves itself, so quitting
// and starting again picks up where it left off.
//
//   veldt_live                         # continue out/world.veldt, or start one
//   veldt_live --new --seed 7          # start a fresh world (keeps a backup)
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
        "  --new               start a fresh world instead (the old file is kept as .bak)\n"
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
    double achieved_speed = 0.0;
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
    std::string notice;          // last result of a family save or new world, for the page
    float extinct_day = -1.0f;   // set when the creatures die out with refilling off
    bool reseed = true;
    uint64_t world_number = 0;   // changes when a new world starts, so the page reloads
};

fs::path families_dir(const Options& o) {
    const fs::path p(o.world_path);
    return (p.has_parent_path() ? p.parent_path() : fs::path(".")) / "families";
}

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
    double budget = 0.0;
    uint64_t saved_tick = world.tick();
    std::thread assay_worker;

    auto do_save = [&]() {
        std::string err;
        const bool ok = save_world(world, o.world_path, &err);
        std::lock_guard<std::mutex> lk(sh.mu);
        if (ok) { sh.saved_day = world.day(); sh.save_error.clear(); saved_tick = world.tick(); }
        else sh.save_error = err;
        last_save = Clock::now();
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
            else if (part[0] == "extinction" && part.size() == 2) {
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
            } else if (part[0] == "new_world" && part.size() == 4) {
                // seed, allow extinction (1/0), comma-separated family files
                do_save();
                std::string msg;
                std::error_code ec;
                const fs::path backup = fs::path(o.world_path).replace_extension("") .string() + "-before-day-" +
                                        std::to_string(static_cast<int>(world.day())) + ".veldt";
                fs::copy_file(o.world_path, backup, fs::copy_options::overwrite_existing, ec);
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
                saved_tick = ~0ull;
                do_save();
                msg += "Started a new world (seed " + part[1] + (fams.empty() ? ", random creatures" : ", " + std::to_string(fams.size()) + " saved famil" + (fams.size() == 1 ? "y" : "ies")) +
                       "). The old one is kept as " + backup.filename().string() + ".";
                std::lock_guard<std::mutex> lk(sh.mu);
                sh.notice = msg;
                sh.meta = encode::world_meta(world);
                sh.stats = world.stats();
                sh.extinct_day = -1.0f;
                sh.reseed = world.config().reseed;
                ++sh.world_number;
            }
        }

        const auto now = Clock::now();
        const double wall_dt = std::min(0.25, std::chrono::duration<double>(now - last).count());
        last = now;
        uint64_t ran = 0;
        if (!paused) {
            if (speed > 0.0) {
                budget += wall_dt * tps * speed;
                const auto n = static_cast<uint64_t>(budget);
                budget -= static_cast<double>(n);
                for (uint64_t i = 0; i < n; ++i) world.step();
                ran = n;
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

        if (Clock::now() >= next_publish) {
            const double win = std::chrono::duration<double>(Clock::now() - speed_window_start).count();
            std::string frame = encode::frame(world);
            std::lock_guard<std::mutex> lk(sh.mu);
            sh.frame = std::move(frame);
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
            if (win >= 1.0) {
                sh.achieved_speed = static_cast<double>(speed_window_ticks) / win / tps;
                speed_window_start = Clock::now();
                speed_window_ticks = 0;
            }
            next_publish = Clock::now() + publish_every;
        }

        if (o.autosave_minutes > 0 && Clock::now() - last_save >= autosave_every && world.tick() != saved_tick) do_save();

        if (paused || speed > 0.0) std::this_thread::sleep_for(std::chrono::milliseconds(paused ? 30 : 8));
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
    const char* reason = code == 200 ? "OK" : code == 404 ? "Not Found" : code == 405 ? "Method Not Allowed" : "Bad Request";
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
      << ",\"speed\":" << sh.speed << ",\"achieved_speed\":" << sh.achieved_speed << ",\"saved_day\":" << sh.saved_day
      << ",\"save_error\":" << encode::json_string(sh.save_error) << ",\"world_path\":" << encode::json_string(o.world_path)
      << ",\"stats_count\":" << sh.stats.size() << ",\"assay_running\":" << (sh.assay_running ? "true" : "false")
      << ",\"assay_day\":" << sh.assay_day << ",\"assay\":" << sh.assay_json
      << ",\"reseed\":" << (sh.reseed ? "true" : "false") << ",\"extinct_day\":" << sh.extinct_day
      << ",\"world_number\":" << sh.world_number << ",\"notice\":" << encode::json_string(sh.notice) << '}';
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
    if (path == "/api/control") {
        if (method != "POST") return respond(fd, 405, "text/plain", "use POST");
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
        else if (cmd == "extinction") sh.commands.push_back("extinction\t" + std::string(query_param(query, "on") == "1" ? "1" : "0"));
        else if (cmd == "save_family") {
            const std::string by = query_param(query, "by") == "species" ? "species" : "family";
            sh.commands.push_back("save_family\t" + query_param(query, "id") + "\t" + by + "\t" + url_decode(query_param(query, "name")));
            sh.notice = "Saving...";
        } else if (cmd == "new_world") {
            std::string fams = url_decode(query_param(query, "families"));
            for (char& ch : fams) if (ch == '\t') ch = ' ';
            sh.commands.push_back("new_world\t" + std::to_string(std::strtoull(query_param(query, "seed").c_str(), nullptr, 10)) + "\t" +
                                  (query_param(query, "extinct") == "1" ? "1" : "0") + "\t" + fams);
            sh.notice = "Starting a new world...";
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
                      << "start a fresh world with --new (the old file will be kept as .bak)\n";
            return 1;
        }
        std::printf("continuing %s from day %.1f\n", o.world_path.c_str(), static_cast<double>(world->day()));
    } else {
        if (fs::exists(o.world_path)) {
            std::error_code ec;
            fs::copy_file(o.world_path, o.world_path + ".bak", fs::copy_options::overwrite_existing, ec);
            if (!ec) std::printf("kept the previous world as %s.bak\n", o.world_path.c_str());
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
    sh.families_json = list_families(o);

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
