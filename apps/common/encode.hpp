#pragma once
// JSON encoding of world frames and stats, shared by the replay writer
// (veldt_headless) and the live server (veldt_live). Header-only.
// Numbers are scaled to integers to keep frames small; the field list tells
// the viewer how to read them.

#include <algorithm>
#include <cmath>
#include <sstream>
#include <string>
#include <vector>

#include "veldt/assay.hpp"
#include "veldt/world.hpp"

namespace veldt::encode {

inline int q(float v, float scale) { return static_cast<int>(std::lround(v * scale)); }

// Names of the per-creature numbers in each frame, in order.
inline const char* creature_fields() {
    return "[\"id\",\"x10\",\"y10\",\"heading100\",\"radius100\",\"hue\",\"energy_pct\",\"generation\",\"flags\","
           "\"age_days100\",\"food_eaten\",\"children\",\"hidden\",\"vision10\",\"speed10\",\"turn100\",\"parent\",\"health_pct\",\"pain100\",\"parent2\",\"mates\","
           "\"hydration_pct\",\"temp100\",\"fat_pct\",\"stamina_pct\",\"coat100\",\"diet100\",\"species\",\"held_kind\",\"family\",\"plasticity100\",\"learned1000\",\"fov100\",\"sight10\",\"memory100\",\"slow_pct\",\"pitch100\",\"tone100\",\"worn_kind\",\"wetness100\",\"torpor100\",\"links\"]";
}

inline const char* wolf_fields() {
    return "[\"id\",\"x10\",\"y10\",\"heading100\",\"energy_pct\",\"health_pct\",\"generation\",\"kills\",\"bit\","
           "\"pain100\",\"age_days100\"]";
}

// flags: 1 = just ate, 2 = biting, 4 = resting, 8 = wants to reproduce, 16 = calling,
// 32 = drinking, 64 = in water, 128 = holding something burning, 256 = in flames.
inline std::string frame(const World& w) {
    const Config& cfg = w.config();
    std::ostringstream s;
    s << "{\"t\":" << w.tick() << ",\"c\":[";
    bool first = true;
    for (const auto& c : w.creatures()) {
        if (!first) s << ',';
        first = false;
        int held_kind = -1;
        bool torch = false;
        int worn_kind = -1;
        for (const auto& o : w.objects()) {
            if (c.held != 0 && o.id == c.held) { held_kind = o.kind; torch = o.fuel_s > 0.0f && o.heat >= 0.6f; }
            if (c.worn != 0 && o.id == c.worn) worn_kind = o.kind;
        }
        const int flags = (c.ate ? 1 : 0) | (c.act[out::kBite] > 0.5f ? 2 : 0) | (c.act[out::kRest] > 0.5f ? 4 : 0) |
                          (c.act[out::kReproduce] > 0.5f ? 8 : 0) | (c.act[out::kSignal] > 0.5f ? 16 : 0) |
                          (c.drank ? 32 : 0) | (c.in_water ? 64 : 0) | (torch ? 128 : 0) | (c.in_fire ? 256 : 0);
        const float fat_cap = cfg.fat_share * c.capacity;
        s << c.id << ',' << q(c.pos.x, 10) << ',' << q(c.pos.y, 10) << ',' << q(c.heading, 100) << ','
          << q(c.radius, 100) << ',' << q(c.genome.hue, 360) << ',' << q(c.energy / c.capacity, 100) << ','
          << c.generation << ',' << flags << ',' << q(c.age_s / cfg.seconds_per_day, 100) << ',' << c.food_eaten
          << ',' << c.children << ',' << c.genome.hidden << ',' << q(c.genome.vision, 10) << ',' << q(c.speed, 10)
          << ',' << q(c.act[out::kTurn], 100) << ',' << c.parent_id << ',' << q(c.health / c.max_health, 100) << ','
          << q(c.pain, 100) << ',' << c.parent2_id << ',' << c.mates << ',' << q(c.hydration, 100) << ','
          << q(c.body_temp, 100) << ',' << q(fat_cap > 0.0f ? c.fat / fat_cap : 0.0f, 100) << ',' << q(c.stamina, 100)
          << ',' << q(c.genome.coat, 100) << ',' << q(c.genome.diet, 100) << ',' << c.species << ',' << held_kind << ',' << static_cast<int>(c.family)
          << ',' << q(c.genome.plasticity, 100) << ',' << q(c.brain.learned_amount(c.genome), 1000);
        float mem = 0.0f;
        int slow = 0;
        for (int j = 0; j < c.genome.hidden; ++j) {
            const float m = c.genome.memory_s(j, cfg.ticks_per_second);
            mem += m;
            slow += m > 1.0f;
        }
        const int nh = std::max(1, c.genome.hidden);
        s << ',' << q(c.genome.fov, 100) << ',' << q(w.sight_range(c.genome), 10) << ',' << q(mem / static_cast<float>(nh), 100)
          << ',' << q(static_cast<float>(slow) / static_cast<float>(nh), 100) << ',' << q(c.act[out::kPitch], 100) << ',' << q(c.act[out::kTone], 100)
          << ',' << worn_kind << ',' << q(c.wetness, 100) << ',' << q(c.torpor, 100) << ',' << c.genome.n_links;
    }
    s << "],\"f\":[";
    first = true;
    for (const auto& f : w.food()) {
        if (f.kind != 0) continue;  // raw plant food
        if (!first) s << ',';
        first = false;
        s << q(f.pos.x, 10) << ',' << q(f.pos.y, 10);
    }
    s << "],\"fm\":[";  // meat
    first = true;
    for (const auto& f : w.food()) {
        if (f.kind != food::kMeat) continue;  // raw meat
        if (!first) s << ',';
        first = false;
        s << q(f.pos.x, 10) << ',' << q(f.pos.y, 10);
    }
    s << "],\"fc\":[";  // cooked food, plant or meat (v14)
    first = true;
    for (const auto& f : w.food()) {
        if (!(f.kind & food::kCooked)) continue;
        if (!first) s << ',';
        first = false;
        s << q(f.pos.x, 10) << ',' << q(f.pos.y, 10);
    }
    s << "],\"o\":[";  // loose objects: kind, x10, y10, held (0/1), style (1=sharp, 2=cured, 4=cooked)
    first = true;
    for (const auto& o : w.objects()) {
        if (!first) s << ',';
        first = false;
        const int style = (o.sharpness >= 0.4f ? 1 : 0) | (o.cure >= 0.5f ? 2 : 0) | (o.cooked ? 4 : 0);
        s << static_cast<int>(o.kind) << ',' << q(o.pos.x, 10) << ',' << q(o.pos.y, 10) << ',' << (o.held_by ? 1 : 0) << ',' << style;
    }
    s << "],\"tr\":[";  // trees: kind, x10, y10, r10, fruit hanging
    first = true;
    for (const auto& t : w.trees()) {
        if (!first) s << ',';
        first = false;
        s << static_cast<int>(t.kind) << ',' << q(t.pos.x, 10) << ',' << q(t.pos.y, 10) << ',' << q(t.radius, 10) << ','
          << static_cast<int>(t.hanging);
    }
    s << "]";
    if (w.fire_cells() > 0) {
        // Fire (v14): ground fuel as digits (0 bare/burnt .. 9 thick), flames
        // as digits only while something burns (0 none, 1..9), hot or burning
        // objects (x10, y10, heat100, burning 0/1) and burning trees (x10, y10, r10).
        const auto& fu = w.fuel_grid();
        const auto& fl = w.flame_grid();
        std::string d(fu.size(), '0');
        bool any = false;
        for (size_t i = 0; i < fu.size(); ++i) d[i] = static_cast<char>('0' + std::clamp(static_cast<int>(fu[i] * 10.0f), 0, 9));
        s << ",\"fn\":" << w.fire_cells() << ",\"fu\":\"" << d << '"';
        for (size_t i = 0; i < fl.size(); ++i) {
            d[i] = fl[i] > 0.0f ? static_cast<char>('0' + std::clamp(1 + static_cast<int>(fl[i] * 9.0f), 1, 9)) : '0';
            any |= fl[i] > 0.0f;
        }
        if (any) s << ",\"fl\":\"" << d << '"';
        s << ",\"fo\":[";
        first = true;
        for (const auto& o : w.objects()) {
            if (o.heat < 0.05f) continue;
            if (!first) s << ',';
            first = false;
            s << q(o.pos.x, 10) << ',' << q(o.pos.y, 10) << ',' << q(o.heat, 100) << ',' << (o.fuel_s > 0.0f && o.heat >= 0.6f ? 1 : 0);
        }
        s << "],\"tf\":[";
        first = true;
        for (const auto& t : w.trees()) {
            if (t.burning_s <= 0.0f) continue;
            if (!first) s << ',';
            first = false;
            s << q(t.pos.x, 10) << ',' << q(t.pos.y, 10) << ',' << q(t.radius, 10);
        }
        s << ']';
    }
    if (w.soil_cells() > 0) {
        // Soil, one digit per cell (0 dry/poor .. 9 wet/rich), rows from the top.
        auto digits = [&](const std::vector<float>& g) {
            std::string d(g.size(), '0');
            for (size_t i = 0; i < g.size(); ++i) d[i] = static_cast<char>('0' + std::clamp(static_cast<int>(g[i] * 10.0f), 0, 9));
            return d;
        };
        s << ",\"sn\":" << w.soil_cells() << ",\"sm\":\"" << digits(w.moisture_grid()) << "\",\"sf\":\""
          << digits(w.fertility_grid()) << '"';
    }
    {
        const Vec2 wd = w.wind();
        s << ",\"wd\":[" << q(wd.x, 100) << ',' << q(wd.y, 100) << "],\"rn\":" << q(w.rain(), 100);
    }
    if (w.trail_cells() > 0 && !w.trampling_grid().empty()) {
        const auto& tr = w.trampling_grid();
        std::string d(tr.size(), '0');
        bool any = false;
        for (size_t i = 0; i < tr.size(); ++i) {
            const int v = std::clamp(static_cast<int>(tr[i] * 10.0f), 0, 9);
            d[i] = static_cast<char>('0' + v);
            any |= v > 0;
        }
        if (any) s << ",\"tn\":" << w.trail_cells() << ",\"tp\":\"" << d << '"';
    }
    s << ",\"wp\":[";  // ponds: x10, y10, r10
    first = true;
    for (const auto& p : w.ponds()) {
        if (!first) s << ',';
        first = false;
        s << q(p.center.x, 10) << ',' << q(p.center.y, 10) << ',' << q(p.radius, 10);
    }
    s << "],\"w\":[";
    first = true;
    for (const auto& wf : w.wolves()) {
        if (!first) s << ',';
        first = false;
        // Field order must match wolf_fields().
        s << wf.id << ',' << q(wf.pos.x, 10) << ',' << q(wf.pos.y, 10) << ',' << q(wf.heading, 100) << ','
          << q(wf.energy / cfg.wolf_capacity, 100) << ',' << q(wf.health / cfg.wolf_health, 100) << ',' << wf.generation
          << ',' << wf.kills << ',' << (wf.bit ? 1 : 0) << ',' << q(wf.pain, 100) << ',' << q(wf.age_s / cfg.seconds_per_day, 100);
    }
    s << "],\"g\":[";
    first = true;
    for (const auto& z : w.grazers()) {
        if (!first) s << ',';
        first = false;
        // id, x10, y10, heading100, energy_pct, flags (1 ate, 2 hurt)
        s << z.id << ',' << q(z.pos.x, 10) << ',' << q(z.pos.y, 10) << ',' << q(z.heading, 100) << ','
          << q(z.energy / cfg.grazer_capacity, 100) << ',' << ((z.ate ? 1 : 0) | (z.pain > 0.3f ? 2 : 0));
    }
    s << "],\"p\":[";
    first = true;
    for (const auto& p : w.patches()) {
        if (!first) s << ',';
        first = false;
        s << q(p.center.x, 10) << ',' << q(p.center.y, 10) << ',' << q(p.richness, 100);
    }
    // Season: warmth x100 (+100 midsummer, -100 midwinter), this year's event
    // (0 none, 1 drought, 2 hard winter), year number, food grown per second x10.
    // Then light x100 (0 midnight, 100 midday) and living species (2+ members).
    int species = 0;
    for (const auto& sp : w.species()) species += sp.members >= 2;
    s << "],\"s\":[" << q(w.warmth(), 100) << ',' << w.year_event() << ',' << w.year() << ',' << q(w.food_rate(), 10)
      << ',' << q(w.light(), 100) << ',' << species << "]}";
    return s.str();
}

// Stats samples [from, end) as columns: {"day":[...],"population":[...],...}.
inline std::string stats(const std::vector<StatsSample>& st, size_t from = 0) {
    from = std::min(from, st.size());
    std::ostringstream s;
    auto series = [&](const char* name, auto get, bool last = false) {
        s << '"' << name << "\":[";
        for (size_t i = from; i < st.size(); ++i) {
            if (i > from) s << ',';
            s << get(st[i]);
        }
        s << ']' << (last ? "" : ",");
    };
    s << '{';
    series("day", [](const StatsSample& x) { return std::round(x.day * 1000) / 1000; });
    series("population", [](const StatsSample& x) { return x.population; });
    series("food", [](const StatsSample& x) { return x.food; });
    series("births", [](const StatsSample& x) { return x.births; });
    series("deaths", [](const StatsSample& x) { return x.deaths; });
    series("reseeds", [](const StatsSample& x) { return x.reseeds; });
    series("food_per_min", [](const StatsSample& x) { return std::round(x.food_per_creature_min * 100) / 100; });
    series("mean_generation", [](const StatsSample& x) { return std::round(x.mean_generation * 10) / 10; });
    series("max_generation", [](const StatsSample& x) { return x.max_generation; });
    series("mean_hidden", [](const StatsSample& x) { return std::round(x.mean_hidden * 100) / 100; });
    series("mean_links", [](const StatsSample& x) { return std::round(x.mean_links * 10) / 10; });
    series("mean_intent", [](const StatsSample& x) { return std::round(x.mean_intent * 1000) / 10; });
    series("replays_per_day", [](const StatsSample& x) { return std::round(x.replays_per_day * 10) / 10; });
    series("curiosity", [](const StatsSample& x) { return std::round(x.curiosity * 100) / 100; });
    series("max_links", [](const StatsSample& x) { return x.max_links; });
    series("wolf_stomach", [](const StatsSample& x) { return std::round(x.wolf_stomach * 100) / 100; });
    series("wolf_reseeds", [](const StatsSample& x) { return x.wolf_reseeds; });
    series("wolves_near_home", [](const StatsSample& x) { return x.wolves_near_home < 0 ? -1.0f : std::round(x.wolves_near_home * 1000) / 10; });
    series("mean_size", [](const StatsSample& x) { return std::round(x.mean_size * 1000) / 1000; });
    series("mean_speed", [](const StatsSample& x) { return std::round(x.mean_speed * 1000) / 1000; });
    series("mean_vision", [](const StatsSample& x) { return std::round(x.mean_vision * 100) / 100; });
    series("mean_fov", [](const StatsSample& x) { return std::round(x.mean_fov * 100) / 100; });
    series("mean_memory_s", [](const StatsSample& x) { return std::round(x.mean_memory_s * 100) / 100; });
    series("slow_neurons", [](const StatsSample& x) { return std::round(x.slow_neuron_share * 1000) / 10; });
    series("wolves", [](const StatsSample& x) { return x.wolves; });
    series("wolf_kills", [](const StatsSample& x) { return x.wolf_kills; });
    series("wolves_killed", [](const StatsSample& x) { return x.wolves_killed; });
    series("neighbor_dist", [](const StatsSample& x) { return std::round(x.mean_neighbor_dist * 100) / 100; });
    series("calling", [](const StatsSample& x) { return std::round(x.calling_share * 1000) / 10; });
    // null when nobody was near a wolf (no sample).
    series("calling_near_wolf", [](const StatsSample& x) {
        if (x.calling_near_wolf_share < 0.0f) return std::string("null");
        std::ostringstream o;
        o << std::round(x.calling_near_wolf_share * 1000) / 10;
        return o.str();
    });
    // v17 acoustics, null when there was no sample (nobody calling, no wolves).
    auto maybe = [](float v, float scale) {
        if (v < 0.0f) return std::string("null");
        std::ostringstream o;
        o << std::round(v * scale) / 10;
        return o.str();
    };
    series("call_pitch", [&](const StatsSample& x) { return maybe(x.mean_call_pitch, 1000); });
    series("call_pitch_near_wolf", [&](const StatsSample& x) { return maybe(x.near_wolf_call_pitch, 1000); });
    series("wolves_hearing", [&](const StatsSample& x) { return maybe(x.wolves_hearing_share, 1000); });
    // v18: tone 0 smooth .. 100 harsh, and the share of a call lost to obstacles.
    series("call_tone", [&](const StatsSample& x) { return maybe(x.mean_call_tone, 1000); });
    series("call_tone_near_wolf", [&](const StatsSample& x) { return maybe(x.near_wolf_call_tone, 1000); });
    series("muffled_sheltered", [&](const StatsSample& x) { return maybe(x.sheltered_call_muffling, 1000); });
    series("muffled_exposed", [&](const StatsSample& x) { return maybe(x.exposed_call_muffling, 1000); });
    // v20: renewable materials and wearing. Wearing is split by season
    // (null in the other half of the year) so winter and summer can be
    // compared on one chart: the key sign of wearing for warmth.
    series("branches", [](const StatsSample& x) { return x.branches; });
    series("pelts", [](const StatsSample& x) { return x.pelts; });
    series("fibers", [](const StatsSample& x) { return x.fibers; });
    series("stones_in_piles", [](const StatsSample& x) { return x.stones_in_piles; });
    series("pelts_dropped", [](const StatsSample& x) { return x.pelts_dropped; });
    series("wearing", [](const StatsSample& x) { return std::round(x.wearing_share * 1000) / 10; });
    series("wearing_cold", [&](const StatsSample& x) { return x.warmth < 0.0f ? maybe(x.wearing_share, 1000) : std::string("null"); });
    series("wearing_warm", [&](const StatsSample& x) { return x.warmth >= 0.0f ? maybe(x.wearing_share, 1000) : std::string("null"); });
    series("worn_insulation", [&](const StatsSample& x) { return maybe(x.mean_worn_insulation, 1000); });
    series("coat_band", [](const StatsSample& x) { return std::round(x.coat_band * 1000) / 10; });
    // v21: place memory and social learning.
    series("places_known", [](const StatsSample& x) { return std::round(x.places_known * 100) / 100; });
    series("home_known", [](const StatsSample& x) { return std::round(x.home_known_share * 1000) / 10; });
    series("near_home", [&](const StatsSample& x) { return maybe(x.near_home_share, 1000); });
    series("danger_known", [](const StatsSample& x) { return std::round(x.danger_known_share * 1000) / 10; });
    series("imitation", [](const StatsSample& x) { return std::round(x.imitation_rate * 100) / 100; });
    series("lifespan", [&](const StatsSample& x) { return maybe(x.mean_lifespan_days, 100); });
    series("food_rate", [](const StatsSample& x) { return std::round(x.food_rate * 10) / 10; });
    series("warmth", [](const StatsSample& x) { return std::round(x.warmth * 100) / 100; });
    series("year_event", [](const StatsSample& x) { return x.year_event; });
    series("grazers", [](const StatsSample& x) { return x.grazers; });
    series("grazers_caught", [](const StatsSample& x) { return x.grazers_caught; });
    series("grazers_hunted", [](const StatsSample& x) { return x.grazers_hunted; });
    series("two_parent", [](const StatsSample& x) { return std::round(x.two_parent_share * 1000) / 10; });
    series("neighbor_kinship", [](const StatsSample& x) { return std::round(x.mean_neighbor_kinship * 100) / 100; });
    series("hydration", [](const StatsSample& x) { return std::round(x.mean_hydration * 100) / 100; });
    series("body_temp", [](const StatsSample& x) { return std::round(x.mean_body_temp * 100) / 100; });
    series("fat", [](const StatsSample& x) { return std::round(x.mean_fat * 100) / 100; });
    series("coat", [](const StatsSample& x) { return std::round(x.mean_coat * 1000) / 1000; });
    series("diet", [](const StatsSample& x) { return std::round(x.mean_diet * 1000) / 1000; });
    series("thirst_deaths", [](const StatsSample& x) { return x.thirst_deaths; });
    series("holding", [](const StatsSample& x) { return x.holding; });
    series("throws", [](const StatsSample& x) { return x.throws; });
    series("stone_hits", [](const StatsSample& x) { return x.stone_hits; });
    series("meat_eaten", [](const StatsSample& x) { return x.meat_eaten; });
    series("species", [](const StatsSample& x) { return x.species; });
    series("nuts_cracked", [](const StatsSample& x) { return x.nuts_cracked; });
    series("nuts_smashed", [](const StatsSample& x) { return x.nuts_smashed; });
    series("fruit_knocked", [](const StatsSample& x) { return x.fruit_knocked; });
    series("moisture", [](const StatsSample& x) { return std::round(x.mean_moisture * 100) / 100; });
    series("fertility", [](const StatsSample& x) { return std::round(x.mean_fertility * 100) / 100; });
    series("trees", [](const StatsSample& x) { return x.trees; });
    series("sprouted", [](const StatsSample& x) { return x.sprouted; });
    series("trees_died", [](const StatsSample& x) { return x.trees_died; });
    series("drops", [](const StatsSample& x) { return x.drops; });
    series("cold_deaths", [](const StatsSample& x) { return x.cold_deaths; });
    series("cold_creatures", [](const StatsSample& x) { return x.cold_creatures; });
    series("felt_temp", [](const StatsSample& x) { return std::round(x.mean_felt_temp * 100) / 100; });
    // Shelter of creatures feeling cold: null when nobody felt cold.
    series("shelter", [](const StatsSample& x) {
        if (x.cold_creatures == 0) return std::string("null");
        std::ostringstream o;
        o << std::round(x.shelter * 1000) / 10;
        return o.str();
    });
    series("shelter_baseline", [](const StatsSample& x) { return std::round(x.shelter_baseline * 1000) / 10; });
    series("wind", [](const StatsSample& x) { return std::round(x.wind * 100) / 100; });
    series("nut_hardness", [](const StatsSample& x) { return std::round(x.mean_nut_hardness * 1000) / 1000; });
    series("plasticity", [](const StatsSample& x) { return std::round(x.mean_plasticity * 1000) / 1000; });
    series("learned", [](const StatsSample& x) { return std::round(x.mean_learned * 100) / 100; });
    for (int k = 0; k < 4; ++k)
        series(("family" + std::to_string(k + 1)).c_str(), [k](const StatsSample& x) { return x.family_pop[static_cast<size_t>(k)]; });
    // Fire and seeds (v14).
    series("burning_cells", [](const StatsSample& x) { return x.burning_cells; });
    series("cells_ignited", [](const StatsSample& x) { return x.cells_ignited; });
    series("lightning_fires", [](const StatsSample& x) { return x.lightning_fires; });
    series("spark_fires", [](const StatsSample& x) { return x.spark_fires; });
    series("sparks", [](const StatsSample& x) { return x.sparks; });
    series("burn_deaths", [](const StatsSample& x) { return x.burn_deaths; });
    series("cooked_eaten", [](const StatsSample& x) { return x.cooked_eaten; });
    series("torches", [](const StatsSample& x) { return x.torches; });
    series("near_fire", [](const StatsSample& x) { return std::round(x.near_fire_share * 1000) / 10; });
    series("near_fire_cold", [](const StatsSample& x) {
        if (x.near_fire_cold_share < 0.0f) return std::string("null");
        std::ostringstream o;
        o << std::round(x.near_fire_cold_share * 1000) / 10;
        return o.str();
    });
    series("fuel", [](const StatsSample& x) { return std::round(x.mean_fuel * 100) / 100; });
    series("seeds_carried", [](const StatsSample& x) { return x.seeds_carried; });
    series("fruit_calories", [](const StatsSample& x) { return std::round(x.mean_fruit_calories * 10) / 10; });
    series("fruit_trees", [](const StatsSample& x) { return x.fruit_trees; });
    series("nuts_roasted", [](const StatsSample& x) { return x.nuts_roasted; });
    series("tree_hardiness", [](const StatsSample& x) { return std::round(x.mean_tree_hardiness * 1000) / 1000; });
    series("juveniles", [](const StatsSample& x) { return x.juveniles; });
    series("juvenile_deaths", [](const StatsSample& x) { return x.juvenile_deaths; });
    series("nursed", [](const StatsSample& x) { return std::round(x.nursed); });
    series("young_species", [](const StatsSample& x) { return x.young_species; });
    series("juvenile_huddle", [](const StatsSample& x) {
        if (x.juvenile_huddle_share < 0.0f) return std::string("null");
        std::ostringstream o;
        o << std::round(x.juvenile_huddle_share * 1000) / 10;
        return o.str();
    });
    series("wolf_mean_generation", [](const StatsSample& x) { return std::round(x.wolf_mean_generation * 10) / 10; });
    // v22 overhaul metrics.
    series("alcove_share", [](const StatsSample& x) { return std::round(x.alcove_share * 1000) / 10; });
    series("rain", [](const StatsSample& x) { return std::round(x.rain * 100); });
    series("wetness", [](const StatsSample& x) { return std::round(x.mean_wetness * 1000) / 10; });
    series("trampling", [](const StatsSample& x) { return std::round(x.mean_trampling * 1000) / 10; });
    series("sharpness", [](const StatsSample& x) { return std::round(x.mean_sharpness * 1000) / 10; });
    series("knaps", [](const StatsSample& x) { return x.knaps; });
    series("butchered", [](const StatsSample& x) { return x.butchered; });
    series("tubers_dug", [](const StatsSample& x) { return x.tubers_dug; });
    series("cured_food", [](const StatsSample& x) { return x.cured_food; });
    series("torpor", [](const StatsSample& x) { return std::round(x.torpor_share * 1000) / 10; });
    series("creature_fights", [](const StatsSample& x) { return x.creature_fights; });
    series("creature_kills", [](const StatsSample& x) { return x.creature_kills; }, true);
    s << '}';
    return s.str();
}

inline std::string stats(const World& w, size_t from = 0) { return stats(w.stats(), from); }

inline std::string json_string(const std::string& v) {
    std::string out = "\"";
    for (char ch : v) {
        if (ch == '"' || ch == '\\') { out += '\\'; out += ch; }
        else if (static_cast<unsigned char>(ch) < 0x20) out += ' ';
        else out += ch;
    }
    return out + "\"";
}

// World constants the viewer needs.
inline std::string world_meta(const World& w) {
    const Config& c = w.config();
    std::ostringstream s;
    s << "\"seed\":" << c.seed << ",\"control\":" << (c.heredity ? "false" : "true")
      << ",\"world_size\":" << c.world_size << ",\"ticks_per_second\":" << c.ticks_per_second
      << ",\"seconds_per_day\":" << c.seconds_per_day << ",\"lifespan_days\":" << c.lifespan_days
      << ",\"maturity_days\":" << c.maturity_days << ",\"repro_energy_fraction\":" << c.repro_energy_fraction
      << ",\"fov\":" << c.fov << ",\"patch_radius\":" << c.patch_radius
      << ",\"wolf_radius\":" << c.wolf_radius << ",\"wolf_fov\":" << c.wolf_fov << ",\"wolf_vision\":" << c.wolf_vision
      << ",\"seasons\":" << (c.seasons ? "true" : "false") << ",\"year_days\":" << c.year_days
      << ",\"grazer_radius\":" << c.grazer_radius
      << ",\"wolves_from_day\":" << c.wolves_from_day << ",\"wolves_enabled\":" << (c.wolves_enabled ? "true" : "false")
      << ",\"creature_fields\":" << creature_fields() << ",\"wolf_fields\":" << wolf_fields()
      << ",\"reseed\":" << (c.reseed ? "true" : "false") << ",\"learning\":" << (c.learning ? "true" : "false")
      << ",\"fire\":" << (c.fire ? "true" : "false")
      << ",\"families\":[";
    {
        int last = -1;
        for (int k = 0; k < 4; ++k) if (c.family_names[k][0]) last = k;
        for (int k = 0; k <= last; ++k) s << (k ? "," : "") << json_string(c.family_names[k]);
    }
    s << ']';
    if (c.terrain) {
        // Ground height on an 81 x 81 grid, 0..100, for drawing hills.
        constexpr int n = 81;
        const auto g = w.altitude_grid(n);
        s << ",\"terrain_n\":" << n << ",\"terrain\":[";
        for (size_t i = 0; i < g.size(); ++i) s << (i ? "," : "") << q(g[i], 100);
        s << ']';
    }
    if (!w.boulders().empty()) {
        s << ",\"boulders\":[";
        for (size_t i = 0; i < w.boulders().size(); ++i) {
            const auto& b = w.boulders()[i];
            if (i) s << ',';
            s << q(b.pos.x, 10) << ',' << q(b.pos.y, 10) << ',' << q(b.radius, 10) << ',' << (b.overhang ? 1 : 0);
        }
        s << ']';
    }
    return s.str();
}

inline std::string assay_summary(const AssaySummary& a) {
    std::ostringstream s;
    s << "{\"mean\":" << a.mean << ",\"median\":" << a.median << ",\"top_quartile\":" << a.top_quartile
      << ",\"share_eating\":" << a.share_eating << '}';
    return s.str();
}

inline std::string brain(const BrainSnapshot& b) {
    std::ostringstream s;
    s << "{\"id\":" << b.id << ",\"hidden\":" << b.hidden << ",\"links\":" << b.links << ",\"in\":[";
    for (int i = 0; i < kUsedInputs; ++i) s << (i ? "," : "") << q(b.inputs[static_cast<size_t>(i)], 100);
    s << "],\"h\":[";
    for (int j = 0; j < b.hidden; ++j) s << (j ? "," : "") << q(b.hidden_act[static_cast<size_t>(j)], 100);
    s << "],\"act\":[";
    for (int o = 0; o < kOutputs; ++o) s << (o ? "," : "") << q(b.act[static_cast<size_t>(o)], 100);
    s << "],\"mem\":[";
    for (int j = 0; j < b.hidden; ++j) s << (j ? "," : "") << q(b.memory_s[static_cast<size_t>(j)], 100);
    s << "],\"fov\":" << q(b.fov, 100) << ",\"value\":" << q(b.value, 100) << ",\"delta\":" << q(b.delta, 1000) << '}';
    return s.str();
}

}  // namespace veldt::encode
