// Controlled benchmark: one fresh world, summarised in thirds so trends show
// (rising = emerging, flat or falling = accidental).
//
// usage: veldt_bench DAYS SEED on|off [shelter 1|0] [key=value ...] [threads=N]
//   on|off      lifetime learning
//   key=value   overrides a Config field from the list below, e.g.
//               learn_explore=0.1 fire=0 food_rate_end=16
//   threads=N   think on N threads (runtime only; the world is the same bit for bit)
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <vector>
#include "veldt/assay.hpp"
#include "veldt/world.hpp"
using namespace veldt;

namespace {
#define VELDT_BENCH_FIELDS(X)                                                                                \
    X(learn_explore) X(learn_rate) X(learn_gain) X(learn_trace) X(learn_forget) X(learn_max)              \
    X(learn_explore_tau) X(learn_explore_old) X(spark_ignite) X(fire_dry_moisture) X(food_rate_end) X(food_rate_start) X(fruit_energy) X(nut_energy)                 \
    X(lightning_rate) X(strike_spark_chance) X(fire_spread) X(cooked_bonus) X(seed_gut_chance) X(seed_sprout_chance)             \
    X(tool_reward) X(curriculum_days) X(frost_dps) X(frost_temp) X(season_strength) X(winter_cold) X(night_cold) X(winter_wind_chill) \
    X(food_fade_days) X(juvenile_size) X(juvenile_speed) X(juvenile_cold) X(juvenile_heat_loss) X(kin_huddle)              \
    X(nurse_rate) X(nurse_efficiency) X(nurse_keep) X(nurse_kinship) X(species_protect_days) X(species_protect_margin) X(maturity_days) X(bite_cost) X(neuron_cost) X(repro_energy_fraction) \
    X(value_gamma) X(value_lambda) X(value_rate) X(fov_range_exp) X(fov_cost_exp) X(mut_leak_sigma)             \
    X(call_cost) X(call_range_low) X(call_range_high) X(call_cost_low) X(call_cost_high)                     \
    X(occl_object) X(occl_wedged) X(occl_trunk) X(occl_canopy) X(occl_body) X(occl_hill) X(occl_ear_height) X(occl_deep) X(occl_shrill) \
    X(shade_cooling) X(thermal_comfort_reward) X(enclosure_warmth) X(heat_trap) \
    X(world_size) X(food_cold_keep) X(windfall_rate) X(fiber_rate) X(wear_warmth) X(wear_heat_hold) X(wear_cost) X(coat_band) X(coat_band_days) \
    X(pelt_rot_days) X(pelt_cure_days) X(pelt_wear_days) X(pelt_cured_days) X(lifespan_days) \
    X(place_fade_days) X(place_drift) X(social_rate) X(social_adult) X(trace_leak_match) X(explore_while_holding) \
    X(synapse_cost) X(mut_link_prob) X(mut_add_link_prob) X(mut_split_prob) X(mut_drop_link_prob) X(mut_new_link_sigma) \
    X(founder_weight_sigma) X(founder_bias_sigma) X(wolf_reseed_interval_s) X(wolf_stomach_size) X(wolf_digest_s) \
    X(wolf_full_slow) X(wolf_full_burn) X(wolf_home_fade_days) \
    X(td_norm_floor) X(td_norm_learn_max) X(td_norm_clip) X(critic_rate) X(critic_init) X(intent_rate) X(intent_explore) X(intent_fast_explore) \
    X(intent_tau_min) X(intent_tau_max) X(replay_gain) X(replay_threshold) X(curiosity_gain) X(curiosity_max) X(curiosity_rate)
#define VELDT_BENCH_BOOLS(X) X(shelter) X(fire) X(cooking) X(seasons) X(wolves_enabled) X(reseed) X(seed_carrying) X(occlusion) X(wearing) X(renewable_wood) X(stone_outcrops) X(place_memory) X(social_learning) \
    X(rain) X(tubers) X(carcasses) X(trampling) X(torpor) X(knapping) X(creature_combat) \
    X(normalized_td) X(nonlinear_critic) X(slow_intent) X(rest_replay) X(curiosity)

bool apply_override(Config& c, const std::string& kv) {
    const auto eq = kv.find('=');
    if (eq == std::string::npos) return false;
    const std::string k = kv.substr(0, eq);
    const float v = std::strtof(kv.c_str() + eq + 1, nullptr);
#define X(f) if (k == #f) { c.f = v; return true; }
    VELDT_BENCH_FIELDS(X)
#undef X
#define X(f) if (k == #f) { c.f = v != 0.0f; return true; }
    VELDT_BENCH_BOOLS(X)
#undef X
    if (k == "hard_year_from_year") { c.hard_year_from_year = static_cast<int>(v); return true; }
    if (k == "founder_links_min") { c.founder_links_min = static_cast<int>(v); return true; }
    if (k == "founder_links_max") { c.founder_links_max = static_cast<int>(v); return true; }
    if (k == "founder_hidden") { c.founder_hidden = static_cast<int>(v); return true; }
    if (k == "min_wolves") { c.min_wolves = static_cast<int>(v); return true; }
    if (k == "species_distance") { c.species_distance = static_cast<float>(v); return true; }
    if (k == "cross_keep_disjoint") { c.cross_keep_disjoint = static_cast<float>(v); return true; }
    if (k == "initial_creatures") { c.initial_creatures = static_cast<int>(v); return true; }
    return false;
}
}  // namespace

int main(int argc, char** argv) {
    if (argc < 4) {
        std::fprintf(stderr, "usage: veldt_bench DAYS SEED on|off [shelter 1|0] [key=value ...] [threads=N]\n");
        return 2;
    }
    const int days = std::atoi(argv[1]);
    Config c; c.seed = std::strtoull(argv[2], nullptr, 10);
    c.learning = std::string(argv[3]) == "on";
    std::string extra;
    int threads = 1;
    for (int i = 4; i < argc; ++i) {
        if (std::strncmp(argv[i], "threads=", 8) == 0) {
            threads = std::max(1, std::atoi(argv[i] + 8));
        } else if (std::strchr(argv[i], '=')) {
            if (!apply_override(c, argv[i])) { std::fprintf(stderr, "unknown override %s\n", argv[i]); return 2; }
            extra += std::string(" ") + argv[i];
        } else if (i == 4) {
            c.shelter = std::atoi(argv[i]) != 0;
        }
    }
    World w(c);
    w.set_threads(threads);
    const int tpd = static_cast<int>(c.ticks_per_day());
    int extinct_day = -1;
    for (int d = 0; d < days; ++d) {
        w.run_ticks(tpd);
        if (w.creatures().empty()) { extinct_day = d + 1; break; }  // nothing left to measure
    }
    const auto& st = w.stats();
    const size_t n = st.size();
    std::printf("seed %s learning %s shelter %d%s | pop_end %zu births %llu reseeds %llu\n", argv[2], argv[3], c.shelter ? 1 : 0,
                extra.c_str(), w.creatures().size(), (unsigned long long)w.total_births(), (unsigned long long)w.total_reseeds());
    std::printf("  third   pop  cdays  cracked smashed knocked throws drops /100cd | hold%% | cold_d thirst_d burn_d felt  shelter base ratio(n) "
                "| trees died sprout nutHard learned plast | fires burnt cooked nearfire gutTree food/cm | lfire sfire sparks torch cold/all-nearfire fruitcal ftrees\n");
    for (int t = 0; t < 3; ++t) {
        const size_t a = n * t / 3, b = n * (t + 1) / 3;
        double pop = 0, cd = 0, nc = 0, ns = 0, fk = 0, th = 0, dr = 0, cold = 0, thirst = 0, felt = 0, sh = 0, base = 0, le = 0, pl = 0;
        double lf = 0, sf = 0, spk = 0, torch = 0, coldfire = 0, nfall = 0; int cfn = 0;
        double hold = 0, burn = 0, fires = 0, burnt = 0, cooked = 0, nearfire = 0, seeds = 0, fpm = 0;
        int shn = 0;
        for (size_t i = a; i < b; ++i) {
            const auto& s = st[i];
            pop += s.population; nc += s.nuts_cracked; ns += s.nuts_smashed; fk += s.fruit_knocked; th += s.throws; dr += s.drops;
            cold += s.cold_deaths; thirst += s.thirst_deaths; felt += s.mean_felt_temp; le += s.mean_learned; pl += s.mean_plasticity;
            hold += s.population ? static_cast<double>(s.holding) / s.population : 0.0;
            burn += s.burn_deaths; fires += s.burning_cells; burnt += s.cells_ignited; cooked += s.cooked_eaten;
            nearfire += s.near_fire_share; seeds += s.seeds_carried; fpm += s.food_per_creature_min;
            lf += s.lightning_fires; sf += s.spark_fires; spk += s.sparks; torch += s.torches;
            if (s.near_fire_cold_share >= 0 && s.burning_cells > 0) { coldfire += s.near_fire_cold_share; nfall += s.near_fire_share; ++cfn; }
            if (s.cold_creatures >= 3) { sh += s.shelter; base += s.shelter_baseline; ++shn; }
        }
        const double k = static_cast<double>(b - a);
        cd = pop / k * (days / 3.0);  // creature-days
        long died = 0, sp = 0; for (size_t i = a; i < b; ++i) { died += st[i].trees_died; sp += st[i].sprouted; }
        std::printf("  %d     %5.1f %6.0f  %6.0f %6.0f %6.0f %6.0f %6.0f %5.2f/%4.2f/%4.2f | %4.1f | %5.0f %6.0f %6.0f %6.2f  %5.3f %5.3f %5.2f(%d) "
                    "| %3d %4ld %4ld %5.2f %5.2f %5.2f | %5.1f %6.0f %6.0f %5.3f %5.0f %5.2f | %4.0f %4.0f %5.0f %5.2f %5.3f/%5.3f %5.1f %3d\n",
                    t + 1, pop / k, cd, nc, ns, fk, th, dr, 100 * (nc + ns) / cd, 100 * fk / cd, 100 * dr / cd, 100 * hold / k,
                    cold, thirst, burn, felt / k,
                    shn ? sh / shn : 0, shn ? base / shn : 0, shn && base > 0 ? sh / base : 0, shn, st[b - 1].trees, died, sp,
                    st[b - 1].mean_nut_hardness, le / k, pl / k, fires / k, burnt, cooked, nearfire / k, seeds, fpm / k,
                    lf, sf, spk, torch / k, cfn ? coldfire / cfn : 0.0, cfn ? nfall / cfn : 0.0, st[b - 1].mean_fruit_calories, (int)st[b - 1].fruit_trees);
    }
    // Childhood and survival (v15).
    int min_pop = 1 << 30; float min_day = 0; double juv = 0, jd = 0, nursed = 0, hud = 0, ysp = 0, deaths = 0; int hn = 0;
    for (const auto& s : st) {
        if (s.population < min_pop) { min_pop = s.population; min_day = s.day; }
        juv += s.juveniles; jd += s.juvenile_deaths; deaths += s.deaths; nursed += s.nursed; ysp += s.young_species;
        if (s.juvenile_huddle_share >= 0) { hud += s.juvenile_huddle_share; ++hn; }
    }
    std::printf("  survival: %s | min pop %d (day %.1f) | young: mean %.1f, deaths %.0f of %.0f (%.0f%%), touching kin %.0f%%, nursed %.0f energy | young species mean %.1f\n",
                extinct_day > 0 ? ("EXTINCT day " + std::to_string(extinct_day)).c_str() : ("alive day " + std::to_string(days)).c_str(),
                n ? min_pop : 0, min_day, n ? juv / n : 0.0, jd, deaths, deaths > 0 ? 100 * jd / deaths : 0.0, hn ? 100 * hud / hn : 0.0, nursed,
                n ? ysp / n : 0.0);
    // Calls (v17 pitch, v18 tone and obstacles), per third: share calling
    // overall and near wolves, pitch and tone (0..1) overall and near wolves,
    // wolves within earshot, and how much of a call obstacles swallow for
    // callers in an enclosure vs in the open. "-" = no sample.
    std::printf("  calls:  third  call%%  nearW%%  pitch nearW  tone nearW  wolvesHear%%  muffled shelt/open (shelt n)\n");
    for (int t = 0; t < 3; ++t) {
        const size_t a = n * t / 3, b = n * (t + 1) / 3;
        double v[8] = {}; int k[8] = {};
        for (size_t i = a; i < b; ++i) {
            const auto& s = st[i];
            const float x[8] = {s.calling_share, s.calling_near_wolf_share, s.mean_call_pitch, s.near_wolf_call_pitch,
                                s.mean_call_tone, s.near_wolf_call_tone, s.wolves_hearing_share, s.sheltered_call_muffling};
            for (int j = 0; j < 8; ++j) if (x[j] >= 0.0f) { v[j] += x[j]; ++k[j]; }
        }
        double ex = 0; int exn = 0;
        for (size_t i = a; i < b; ++i) if (st[i].exposed_call_muffling >= 0.0f) { ex += st[i].exposed_call_muffling; ++exn; }
        char exbuf[16] = "    -";
        if (exn) std::snprintf(exbuf, sizeof exbuf, "%5.2f", ex / exn);
        auto m = [&](int j, double scale) { static char buf[8][16]; if (!k[j]) return "    -"; std::snprintf(buf[j], 16, "%5.2f", v[j] / k[j] * scale); return (const char*)buf[j]; };
        std::printf("          %d     %s  %s   %s %s  %s %s   %s        %s/%s (%d)\n", t + 1, m(0, 100), m(1, 100), m(2, 1), m(3, 1), m(4, 1), m(5, 1),
                    m(6, 100), m(7, 1), exbuf, k[7]);
    }
    // Wearing and materials (v20), per third: share wearing something in the
    // cold half of the year vs the warm half (the emergence signal), mean
    // pelts, fibre, loose branches and piled stones, pelts from kills.
    std::printf("  wear:   third  winter%%  summer%%  pelts fibre branches piled  pelts/day  cold_deaths\n");
    for (int t = 0; t < 3; ++t) {
        const size_t a = n * t / 3, b = n * (t + 1) / 3;
        double wc = 0, ww = 0, pe = 0, fi = 0, br = 0, pi = 0, pd = 0, cd = 0; int nc = 0, nw = 0;
        for (size_t i = a; i < b; ++i) {
            const auto& s = st[i];
            if (s.warmth < 0) { wc += s.wearing_share; ++nc; } else { ww += s.wearing_share; ++nw; }
            pe += s.pelts; fi += s.fibers; br += s.branches; pi += s.stones_in_piles; pd += s.pelts_dropped; cd += s.cold_deaths;
        }
        const double k = std::max<size_t>(1, b - a);
        std::printf("          %d     %6.2f   %6.2f   %5.1f %5.1f %8.1f %5.1f  %9.1f  %11.0f\n", t + 1, nc ? 100 * wc / nc : 0.0, nw ? 100 * ww / nw : 0.0,
                    pe / k, fi / k, br / k, pi / k, pd / (days / 3.0), cd);
    }
    // Place memory and learning by watching (v21), per third: share
    // remembering a home, of those the share near it (camp return), share
    // remembering a danger spot, seconds of watching kin per creature-day,
    // mean age at death.
    std::printf("  places: third  home%%  nearHome%%  danger%%  watch_s/day  deathAge\n");
    for (int t = 0; t < 3; ++t) {
        const size_t a = n * t / 3, b = n * (t + 1) / 3;
        double ho = 0, nh = 0, da = 0, im = 0, la = 0; int nn = 0, nl = 0;
        for (size_t i = a; i < b; ++i) {
            const auto& s = st[i];
            ho += s.home_known_share; da += s.danger_known_share; im += s.imitation_rate;
            if (s.near_home_share >= 0) { nh += s.near_home_share; ++nn; }
            if (s.mean_lifespan_days >= 0) { la += s.mean_lifespan_days; ++nl; }
        }
        const double k = std::max<size_t>(1, b - a);
        std::printf("          %d     %5.1f    %6.1f    %5.1f     %7.2f     %5.2f\n", t + 1, 100 * ho / k, nn ? 100 * nh / nn : -1.0,
                    100 * da / k, im / k, nl ? la / nl : -1.0);
    }
    // Stage 1 gate (v23): foraging skill alone, thirst deaths, how full and
    // how saturated the brains are, species, and the wolves.
    {
        double deaths = 0, thirst = 0, wk = 0, wre = 0, belly = 0, home = 0; int bn = 0, hn = 0;
        for (const auto& s : st) {
            deaths += s.deaths; thirst += s.thirst_deaths; wk += s.wolf_kills; wre += s.wolf_reseeds;
            if (s.wolves > 0) { belly += s.wolf_stomach; ++bn; }
            if (s.wolves_near_home >= 0) { home += s.wolves_near_home; ++hn; }
        }
        double flat = 0, neurons = 0, links = 0; int maxl = 0;
        for (const auto& cr : w.creatures()) {
            for (int j = 0; j < cr.genome.hidden; ++j) { flat += std::fabs(cr.brain.h[static_cast<size_t>(j)]) > 0.99f; ++neurons; }
            links += cr.genome.n_links;
            maxl = std::max(maxl, cr.genome.n_links);
        }
        int big = 0;
        for (const auto& sp : w.species()) big += sp.members >= 5;
        AssaySummary a{};
        if (!w.creatures().empty()) {
            std::vector<Genome> gs;
            const auto& cs = w.creatures();
            const size_t m = std::min<size_t>(cs.size(), 40);
            for (size_t i = 0; i < m; ++i) gs.push_back(cs[i * cs.size() / m].genome);
            a = summarize_assay(gs, c);
        }
        const double pop = std::max<size_t>(1, w.creatures().size());
        std::printf("  stage1: assay %.1f pellets/min (eating %.0f%%) | thirst deaths %.1f%% of %.0f | links mean %.1f max %d, hidden flat %.0f%% of %.0f "
                    "| species>=5: %d | wolves now %zu, kills %.0f, edge arrivals %.0f, belly %.2f, near den %.0f%%\n",
                    a.mean, 100.0 * a.share_eating, deaths > 0 ? 100.0 * thirst / deaths : 0.0, deaths, links / pop, maxl,
                    neurons > 0 ? 100.0 * flat / neurons : 0.0, neurons, big, w.wolves().size(), wk, wre, bn ? belly / bn : 0.0,
                    hn ? 100.0 * home / hn : -1.0);
    }
    // v23 Stage 2: what the five mechanisms are doing, averaged over the run.
    {
        double in = 0, rp = 0, cu = 0, le = 0, pop = 0, dr = 0;
        int k = 0;
        for (const auto& s : st) {
            pop += s.population;
            dr += s.drops;
            if (s.population <= 0) continue;
            in += s.mean_intent; rp += s.replays_per_day; cu += s.curiosity; le += s.mean_learned; ++k;
        }
        const double cd = st.empty() ? 0.0 : pop / static_cast<double>(st.size()) * days;
        std::printf("  stage2: intent %.0f%% | replays/day %.1f | curiosity x1000 %.2f | learned %.2f | drops/100cd %.1f\n",
                    k ? 100 * in / k : 0.0, k ? rp / k : 0.0, k ? cu / k : 0.0, k ? le / k : 0.0, cd > 0 ? 100 * dr / cd : 0.0);
    }
    // Longer-horizon brains (v16): genes at the last sample with creatures.
    for (size_t i = st.size(); i-- > 0;)
        if (st[i].population > 0) {
            std::printf("  brains: day %.1f | hidden %.1f | fov %.2f rad | neuron memory %.2f s, slow %.0f%% | learned %.2f plast %.2f\n", st[i].day,
                        st[i].mean_hidden, st[i].mean_fov, st[i].mean_memory_s, 100 * st[i].slow_neuron_share, st[i].mean_learned, st[i].mean_plasticity);
            break;
        }
}
