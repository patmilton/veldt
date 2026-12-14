#include "object_index.hpp"
#include "veldt/world.hpp"
#include "parallel.hpp"

#include <algorithm>
#include <cmath>
#include <cstring>

namespace veldt {

// Chance that one strike of this force cracks a shell of this hardness:
// none at or below the hardness, rising steeply with the ratio. A held stone
// (force 1.35) cracks an average shell (0.7) about 60% of the time, a hard
// one (0.9) about 15%, the hardest (1.0) under 10%.
float crack_chance(float force, float shell) {
    if (force <= shell) return 0.0f;
    if (shell <= 1e-3f) return 1.0f;
    const float x = std::min(1.0f, (force / shell - 1.0f) / 1.2f);
    return x * x;
}


namespace {

constexpr float kPi = 3.14159265358979f;
constexpr float kTwoPi = 6.28318530718f;
constexpr float kFoodRadius = 0.35f;

float sigmoid(float x) { return 1.0f / (1.0f + std::exp(-x)); }

float wrap_angle(float a) {
    while (a > kPi) a -= kTwoPi;
    while (a < -kPi) a += kTwoPi;
    return a;
}

struct Fnv {
    uint64_t h = 1469598103934665603ULL;
    void bytes(const void* p, size_t n) {
        const auto* b = static_cast<const unsigned char*>(p);
        for (size_t i = 0; i < n; ++i) {
            h ^= b[i];
            h *= 1099511628211ULL;
        }
    }
    template <class T>
    void add(const T& v) { bytes(&v, sizeof(T)); }
};

}  // namespace

World::World(const Config& cfg)
    : cfg_(cfg),
      rng_(cfg.seed),
      food_hash_(cfg.world_size, 10.0f),
      creature_hash_(cfg.world_size, 10.0f),
      grazer_hash_(cfg.world_size, 10.0f) {
    build_terrain();
    const float s = cfg_.world_size;
    for (int i = 0; i < cfg_.patch_count; ++i) {
        FoodPatch p;
        p.center = {rng_.range(cfg_.patch_radius, s - cfg_.patch_radius),
                    rng_.range(cfg_.patch_radius, s - cfg_.patch_radius)};
        p.phase = rng_.range(0.0f, kTwoPi);
        patches_.push_back(p);
    }
    update_patches(0.0f);
    place_ponds();
    place_alcoves();
    scatter_objects();
    place_trees();
    init_soil();
    init_fire();
    init_trampling();
    for (int i = 0; i < cfg_.initial_food; ++i) add_food(random_food_position());
    for (int i = 0; i < cfg_.initial_creatures; ++i) {
        const Genome g = Genome::random(rng_, cfg_, next_node_id_);
        add_creature(g, {rng_.range(2.0f, s - 2.0f), rng_.range(2.0f, s - 2.0f)},
                     rng_.range(-kPi, kPi), 0.6f);
    }
    census();
}

uint64_t World::add_creature(const Genome& g, Vec2 pos, float heading, float energy_fraction,
                             uint32_t generation, uint64_t parent_id) {
    Creature c;
    c.id = next_id_++;
    c.parent_id = parent_id;
    c.generation = generation;
    c.genome = g;
    c.radius = cfg_.base_radius * g.size;
    c.capacity = cfg_.energy_capacity * g.size * g.size;
    c.max_health = cfg_.health_capacity * g.size * g.size;
    if (parent_id != 0) grow(c);  // a child: born small
    c.energy = c.capacity * std::clamp(energy_fraction, 0.0f, 1.0f);
    c.health = c.max_health;
    c.pos = clamp_to_world(pos, c.radius, nullptr);
    c.heading = wrap_angle(heading);
    creatures_.push_back(c);
    occl_built_for_ = ~0ull;  // the obstacle grid for sound is stale now
    return c.id;
}

uint64_t World::add_wolf(const WolfGenome& g, Vec2 pos, float heading, uint32_t generation, uint64_t parent_id) {
    Wolf w;
    w.id = next_id_++;
    w.parent_id = parent_id;
    w.generation = generation;
    w.genome = g;
    w.pos = clamp_to_world(pos, cfg_.wolf_radius, nullptr);
    w.heading = wrap_angle(heading);
    w.energy = cfg_.wolf_start_energy;
    w.health = cfg_.wolf_health;
    wolves_.push_back(w);
    return w.id;
}

void World::add_food(Vec2 pos, uint8_t kind) {
    Food f;
    f.pos = clamp_to_world(pos, kFoodRadius, nullptr);
    f.kind = kind;
    food_.push_back(f);
}

Vec2 World::clamp_to_world(Vec2 p, float r, bool* hit) const {
    const float lo = r, hi = cfg_.world_size - r;
    Vec2 q{std::clamp(p.x, lo, hi), std::clamp(p.y, lo, hi)};
    if (hit) *hit = (q.x != p.x) || (q.y != p.y);
    return q;
}

void World::run_ticks(uint64_t n) {
    for (uint64_t i = 0; i < n; ++i) step();
}

// ---------------------------------------------------------------------------
// Tick
// ---------------------------------------------------------------------------

void World::step() {
    const float dt = cfg_.dt();

    // 1. Index the world as it stands at the start of the tick.
    food_hash_.build(food_.size(), [&](size_t i) { return food_[i].pos; });
    creature_hash_.build(creatures_.size(), [&](size_t i) { return creatures_[i].pos; });
    grazer_hash_.build(grazers_.size(), [&](size_t i) { return grazers_[i].pos; });

    // 2. Every animal senses and decides from the same snapshot. Wolves
    //    think less often and hold their last decision in between. Calls are
    //    read from last tick's decisions before anyone decides again.
    call_loud_.resize(creatures_.size());
    call_pitch_.resize(creatures_.size());
    call_tone_.resize(creatures_.size());
    willing_.resize(creatures_.size());
    callers_.clear();
    for (size_t i = 0; i < creatures_.size(); ++i) {
        const float a = creatures_[i].act[out::kSignal];
        call_loud_[i] = a > 0.5f ? a : 0.0f;
        call_pitch_[i] = creatures_[i].act[out::kPitch];
        call_tone_[i] = creatures_[i].act[out::kTone];
        if (call_loud_[i] > 0.0f) callers_.push_back(static_cast<uint32_t>(i));
        willing_[i] = creatures_[i].act[out::kReproduce] > 0.5f && can_mate(creatures_[i]);
    }
    think_creatures();
    const bool wolves_think = cfg_.wolf_think_every <= 1 || tick_ % static_cast<uint64_t>(cfg_.wolf_think_every) == 0;
    if (wolves_think) for (auto& w : wolves_) think_wolf(w);
    if (wolves_think) for (auto& z : grazers_) think_grazer(z);

    // 3. Act in a fixed order (eating and biting conflicts resolve by order).
    for (auto& c : creatures_) act(c, dt);
    for (auto& w : wolves_) act_wolf(w, dt);
    for (auto& z : grazers_) act_grazer(z, dt);

    // 4. Bodies push each other apart.
    resolve_collisions();

    // 5. Metabolism, ageing, death. Nothing moves here, so shelter can
    // share one set of wedged flags.
    wedged_window_ = true;
    wedged_ok_ = false;
    for (auto& c : creatures_) metabolize(c, dt);
    wedged_window_ = false;
    for (auto& w : wolves_) metabolize_wolf(w, dt);
    for (auto& z : grazers_) metabolize_grazer(z, dt);
    win_creature_ticks_ += creatures_.size();
    for (const auto& c : creatures_) {
        if (!c.alive) {
            consider_hall_of_fame(c);
            ++win_deaths_;
            win_death_age_s_ += c.age_s;
            if (growth(c) < 1.0f) ++win_juvenile_deaths_;
            if (c.in_fire && !c.killed_by_wolf) ++win_burn_deaths_;
            else if (c.hydration <= 0.0f && !c.killed_by_wolf) ++win_thirst_deaths_;
            else if (cfg_.shelter && !c.killed_by_wolf && c.body_temp < cfg_.frost_temp) ++win_cold_deaths_;
            if (c.held != 0)
                if (Object* o = find_object(c.held)) o->held_by = 0;
            if (c.worn != 0)  // what it wore falls where it died
                if (Object* o = find_object(c.worn)) { o->held_by = 0; o->vel = {}; }
        }
    }
    std::erase_if(creatures_, [](const Creature& c) { return !c.alive; });
    for (const auto& w : wolves_) {
        if (w.alive) continue;
        consider_wolf_hall_of_fame(w);
        if (cfg_.objects && cfg_.carcasses) {
            spawn_carcass_obj(w.pos, 12.0f);
            drop_meat(w.pos, 4);
        } else {
            drop_carcass(w.pos);
        }
        if (w.health <= 0.0f) drop_pelt(w.pos);  // killed, not starved or old: its hide (v20)
    }
    std::erase_if(wolves_, [](const Wolf& w) { return !w.alive; });
    for (const auto& z : grazers_) {
        if (z.alive) continue;
        consider_grazer_hall_of_fame(z);
        if (z.killed_by_creature) {
            if (cfg_.objects && cfg_.carcasses) {
                spawn_carcass_obj(z.pos, 6.0f);
                drop_meat(z.pos, 2);
            } else {
                drop_meat(z.pos, cfg_.grazer_meat_pellets);
            }
            drop_pelt(z.pos);
        }
    }
    std::erase_if(grazers_, [](const Grazer& z) { return !z.alive; });

    // 6. Newborns join at the end, keeping iteration order stable.
    for (auto& b : births_) creatures_.push_back(std::move(b));
    births_.clear();
    for (auto& b : wolf_births_) wolves_.push_back(std::move(b));
    wolf_births_.clear();
    for (auto& b : grazer_births_) grazers_.push_back(std::move(b));
    grazer_births_.clear();

    // 7. Food.
    update_patches(dt);
    spawn_food(dt);
    const float food_life = cfg_.food_lifetime_days * cfg_.seconds_per_day;
    // Food keeps in the cold (v20): pellets age more slowly in winter.
    const float food_dt = dt * std::max(0.0f, 1.0f - cfg_.food_cold_keep * chill());
    for (auto& f : food_) {
        f.age_s += food_dt;
        if (f.age_s > food_life) {
            f.alive = false;
            enrich(f.pos, cfg_.rot_fertility * ((f.kind & food::kMeat) ? 2.0f : 1.0f));
        }
    }
    soil_timer_ += dt;
    if (soil_timer_ >= cfg_.soil_update_s) {
        update_soil(soil_timer_);
        soil_timer_ = 0.0f;
    }
    std::erase_if(food_, [](const Food& f) { return !f.alive; });

    // 8. Never let the world go empty.
    reseed_if_needed();
    reseed_wolves(dt);
    reseed_grazers(dt);
    if (fire_n_) {
        fire_timer_ += dt;
        if (fire_timer_ >= cfg_.fire_update_s) {
            update_fire(fire_timer_);
            fire_timer_ = 0.0f;
        }
    }
    update_objects(dt);
    // Radiant heat, smoke and glow follow the flames and hot things as they
    // are now (derived, so a loaded world rebuilds them the same way).
    if (fire_n_) rebuild_fire_sources();

    ++tick_;
    if (cfg_.census_every_ticks > 0 && tick_ % static_cast<uint64_t>(cfg_.census_every_ticks) == 0) census();
    if (cfg_.stats_interval_ticks > 0 && tick_ % static_cast<uint64_t>(cfg_.stats_interval_ticks) == 0) {
        record_stats();
    }
}

// ---------------------------------------------------------------------------
// Food
// ---------------------------------------------------------------------------

void World::update_patches(float dt) {
    const float s = cfg_.world_size, r = cfg_.patch_radius;
    const float season_s = cfg_.season_days * cfg_.seconds_per_day;
    for (auto& p : patches_) {
        p.velocity += Vec2{rng_.normal(), rng_.normal()} * (0.5f * dt);
        const float v = p.velocity.len();
        if (v > cfg_.patch_drift && v > 0.0f) p.velocity = p.velocity * (cfg_.patch_drift / v);
        p.center += p.velocity * dt;
        if (p.center.x < r || p.center.x > s - r) p.velocity.x = -p.velocity.x;
        if (p.center.y < r || p.center.y > s - r) p.velocity.y = -p.velocity.y;
        p.center = {std::clamp(p.center.x, r, s - r), std::clamp(p.center.y, r, s - r)};
        const float cycle = season_s > 0.0f ? std::sin(kTwoPi * time_s() / season_s + p.phase) : 1.0f;
        p.richness = 0.2f + 0.8f * (0.5f + 0.5f * cycle);
    }
}

Vec2 World::random_food_position() {
    const float s = cfg_.world_size;
    if (patches_.empty() || rng_.chance(cfg_.background_food_share)) {
        return {rng_.range(0.0f, s), rng_.range(0.0f, s)};
    }
    float total = 0.0f;
    for (const auto& p : patches_) total += p.richness;
    float pick = rng_.uniform() * total;
    const FoodPatch* chosen = &patches_.back();
    for (const auto& p : patches_) {
        pick -= p.richness;
        if (pick <= 0.0f) { chosen = &p; break; }
    }
    const float spread = cfg_.patch_radius * 0.5f;
    return chosen->center + Vec2{rng_.normal(), rng_.normal()} * spread;
}

float World::year_phase() const {
    if (!cfg_.seasons || cfg_.year_days <= 0.0f) return 0.0f;
    const float y = day() / cfg_.year_days;
    return y - std::floor(y);
}

float World::warmth() const { return cfg_.seasons ? std::sin(kTwoPi * year_phase()) : 0.0f; }

// A new world's first winters are milder: the cold of winter (frost, bitter
// nights, winter wind and hunger) grows from about a third to full strength
// over its first three years, so the first creatures have time to evolve
// coats, fat and sheltering before winters bite in full. Worlds older than
// three years are not affected.
float World::winter_ramp() const {
    if (!cfg_.seasons || cfg_.year_days <= 0.0f) return 1.0f;
    return std::clamp(0.35f + 0.65f * day() / (3.0f * cfg_.year_days), 0.35f, 1.0f);
}

float World::chill() const { return std::max(0.0f, -warmth()) * winter_ramp(); }

int World::year() const {
    return cfg_.seasons && cfg_.year_days > 0.0f ? static_cast<int>(std::floor(day() / cfg_.year_days)) : 0;
}

float World::curriculum() const {
    return cfg_.curriculum_days > 0.0f ? std::clamp(day() / cfg_.curriculum_days, 0.0f, 1.0f) : 1.0f;
}

float World::food_rate() const {
    const float t = curriculum();
    // Founding food eases down on its own clock (v15), so the founding boom
    // is past before it ends and it does not end right as the first winter
    // starts.
    const float tf = cfg_.food_fade_days > 0.0f ? std::clamp(day() / cfg_.food_fade_days, 0.0f, 1.0f) : t;
    float rate = cfg_.food_rate_start + (cfg_.food_rate_end - cfg_.food_rate_start) * tf;
    if (!cfg_.seasons) return rate;
    // Seasons fade in over the curriculum, so a new world's first random
    // brains are not hit by a winter before anything has evolved.
    const float warm = warmth();
    rate *= 1.0f + cfg_.season_strength * t * (warm > 0.0f ? warm : -chill());
    if ((year_event_ == 1 && warm > 0.0f) || (year_event_ == 2 && warm < 0.0f)) rate *= cfg_.hard_year_factor;
    return rate;
}

void World::spawn_food(float dt) {
    // Roll this year's event once, at the start of the year.
    if (cfg_.seasons && year() != year_event_for_) {
        year_event_for_ = year();
        year_event_ = 0;
        // Not while a world is still founding (v19): only from
        // hard_year_from_year on, when the winter ramp is at full strength.
        if (curriculum() >= 1.0f && year() >= cfg_.hard_year_from_year && rng_.chance(cfg_.hard_year_chance))
            year_event_ = rng_.chance(0.5f) ? 1 : 2;
    }
    food_accumulator_ += food_rate() * dt;
    while (food_accumulator_ >= 1.0f) {
        food_accumulator_ -= 1.0f;
        const Vec2 p = random_food_position();
        if (static_cast<int>(food_.size()) >= cfg_.max_food) continue;
        // A plant takes root where the ground suits it: a few places are
        // tried, and wet, fertile soil is likelier to take.
        Vec2 at = p;
        bool rooted = false;
        for (int tries = 0; tries < std::max(1, soil_n_ ? cfg_.soil_tries : 1) && !rooted; ++tries) {
            if (tries > 0) at = random_food_position();
            if (in_water(at)) continue;
            // Hilltops are poor ground.
            const float h = altitude(at);
            if (h > 0.0f && rng_.chance(cfg_.altitude_barren * h * h)) continue;
            if (soil_n_ && !rng_.chance(lushness(at))) continue;
            rooted = true;
        }
        if (!rooted) continue;
        add_food(at);
        enrich(at, -cfg_.growth_drain);
    }
}

// ---------------------------------------------------------------------------
// Creatures
// ---------------------------------------------------------------------------

float World::sight_range(const Genome& g) const {
    return g.vision * std::pow(cfg_.fov_base / std::max(0.1f, g.fov), cfg_.fov_range_exp);
}

float World::vision_upkeep(const Genome& g) const {
    // A narrower cone than fov_base sees further but is no cheaper (v21
    // playtest fix: it used to be both, which made spinning telephoto eyes
    // the best eyes); a wider one costs more.
    return cfg_.vision_cost * g.vision * std::pow(std::max(1.0f, g.fov / cfg_.fov_base), cfg_.fov_cost_exp);
}

std::array<float, kInputs> World::sense(const Creature& c, float noise, bool use_hashes, int* seen_idx) const {
    std::array<float, kInputs> x{};
    const Genome& g = c.genome;
    const Vec2 fwd = Vec2::from_angle(c.heading);
    const Vec2 left{-fwd.y, fwd.x};
    const float fov = g.fov;  // evolvable sight cone (v16)
    const float half_fov = fov * 0.5f;
    // Firelight & torches locally lift nighttime darkness (v22).
    float held_fire = 0.0f;
    if (c.held != 0)
        if (const Object* h = find_object(c.held))
            if (h->fuel_s > 0.0f && h->heat >= 0.6f) held_fire = 0.85f;
    const float local_light = std::clamp(light() + cfg_.fire_light_boost * std::max(c.fire_heat, held_fire), 0.0f, 1.0f);
    const float dark = 1.0f - local_light;
    const float vision = sight_range(g) * (1.0f - (1.0f - cfg_.night_vision) * dark * feature_fade());
    const float vision2 = vision * vision;
    const float scent2 = cfg_.scent_range * cfg_.scent_range;

    auto sector_of = [&](Vec2 d, float* dist_out) -> int {
        const float d2 = d.len2();
        if (d2 >= vision2) return -1;
        const float ang = std::atan2(d.dot(left), d.dot(fwd));
        if (std::fabs(ang) >= half_fov) return -1;
        *dist_out = std::sqrt(d2);
        return std::min(kSectors - 1, static_cast<int>((ang + half_fov) / fov * kSectors));
    };

    // Food: sight sectors plus two nostrils for a smell gradient.
    const Vec2 nose_l = c.pos + fwd * (c.radius * 0.5f) + left * (c.radius * 0.7f);
    const Vec2 nose_r = c.pos + fwd * (c.radius * 0.5f) - left * (c.radius * 0.7f);
    float scent_l = 0.0f, scent_r = 0.0f, meat_l = 0.0f, meat_r = 0.0f;
    // Scent is carried downwind: smelled as if from a little downwind of its source.
    const Vec2 drift = wind() * cfg_.wind_scent;
    auto check_food = [&](const Food& f) {
        if (!f.alive) return;
        const Vec2 d = f.pos - c.pos;
        if ((d + drift).len2() < scent2) {
            const Vec2 src = f.pos + drift;
            const float l = 1.0f / (1.0f + 0.25f * (src - nose_l).len2());
            const float r = 1.0f / (1.0f + 0.25f * (src - nose_r).len2());
            if (f.kind & food::kMeat) { meat_l += l; meat_r += r; }
            else { scent_l += l; scent_r += r; }
        }
        float dist = 0.0f;
        const int s = sector_of(d, &dist);
        if (s >= 0) {
            float& slot = x[static_cast<size_t>(in::kFoodSector0 + s)];
            slot = std::max(slot, 1.0f - dist / vision);
        }
    };
    if (use_hashes) food_hash_.query(c.pos, std::max(vision, cfg_.scent_range + drift.len()), [&](uint32_t idx) { check_food(food_[idx]); });
    else for (const auto& f : food_) check_food(f);

    // Other creatures: sight sectors, plus the family scent of the nearest one
    // in any direction.
    float nearest_d2 = 1e30f;
    const Creature* nearest = nullptr;
    float seen_d = 1e30f;
    const Creature* seen = nullptr;  // nearest in sight
    auto check_creature = [&](size_t idx, const Creature& o) {
        if (o.id == c.id) return;
        const float od2 = (o.pos - c.pos).len2();
        if (od2 < nearest_d2) { nearest_d2 = od2; nearest = &o; }
        const bool is_willing = use_hashes ? (willing_[idx] != 0) : (o.act[out::kReproduce] > 0.5f && can_mate(o));
        if (is_willing && od2 < vision2) {
            const float close = 1.0f - std::sqrt(od2) / vision;
            if (close > x[in::kMateNear]) {
                x[in::kMateNear] = close;
                x[in::kMateCondition] = o.energy / o.capacity;
            }
        }
        float dist = 0.0f;
        const int s = sector_of(o.pos - c.pos, &dist);
        if (s >= 0) {
            float& slot = x[static_cast<size_t>(in::kCreatureSector0 + s)];
            slot = std::max(slot, 1.0f - dist / vision);
            if (dist < seen_d) { seen_d = dist; seen = &o; }
        }
    };
    if (use_hashes) creature_hash_.query(c.pos, vision, [&](uint32_t idx) { check_creature(idx, creatures_[idx]); });
    else for (size_t idx = 0; idx < creatures_.size(); ++idx) {
        if ((creatures_[idx].pos - c.pos).len2() <= vision2) check_creature(idx, creatures_[idx]);
    }
    // The nearest creature in sight: what it holds, whether it just ate,
    // whether it rests. Watching others is how a find can spread.
    if (seen) {
        if (seen->held != 0)
            if (const Object* o = find_object(seen->held)) {
                const PhysicalProps p = object_props(*o);
                x[in::kNeighborHeldHard] = p.hardness;
                x[in::kNeighborHeldLong] = p.length;
                x[in::kNeighborHeldEdible] = p.edible;
            }
        x[in::kNeighborAte] = seen->ate ? 1.0f : 0.0f;
        x[in::kNeighborWorn] = worn_insulation(*seen);  // v20
        x[in::kNeighborResting] = seen->act[out::kRest] > 0.5f ? 1.0f : 0.0f;
    }
    if (seen_idx) *seen_idx = seen ? static_cast<int>(seen - creatures_.data()) : -1;
    // Shelter: what this spot feels like (from the last body update).
    if (cfg_.temperature) x[in::kAmbientTemp] = std::clamp(c.felt_temp, -1.0f, 1.0f);
    if (cfg_.wind) {
        const float lw = std::clamp(wind_strength_ * exposure(c.pos) * (1.0f - c.windbreak), 0.0f, 1.0f);
        x[in::kLocalWind] = lw;
        // Direction the wind comes FROM on the body's skin (v22): positive
        // left means wind hits the left flank, right means the right flank.
        if (lw > 1e-4f) {
            const Vec2 from = Vec2::from_angle(wind_angle_) * -1.0f;
            const float side = from.dot(left);
            const float ahead = from.dot(fwd);
            const float lean = ahead > 0.0f ? side : (side >= 0.0f ? 1.0f : -1.0f);
            x[in::kWindLeft] = lw * 0.5f * (1.0f + lean);
            x[in::kWindRight] = lw * 0.5f * (1.0f - lean);
        }
    }

    // Wolves: sensed all the way round, like prey animals that hear and smell
    // danger behind them. Ahead, a wolf lands in the sight sector it is in;
    // beside or behind, it lands in the outermost sector on its side (0 is
    // right, 4 is left), so "turn away from that side" works from any angle.
    // Range is the creature's vision. There are few wolves, so a plain loop.
    // Watch or eat: with its head down biting, a creature senses wolves
    // beside and behind it much less well.
    const float behind = (c.act[out::kBite] > 0.5f ? cfg_.head_down_hearing : 1.0f) * (1.0f - 0.65f * c.torpor);
    const float front_alert = 1.0f - 0.35f * c.torpor;
    for (const auto& w : wolves_) {
        const Vec2 d = w.pos - c.pos;
        const float d2 = d.len2();
        if (d2 >= vision2) continue;
        const float ang = std::atan2(d.dot(left), d.dot(fwd));
        int s;
        float k = front_alert;
        if (std::fabs(ang) < half_fov) s = std::min(kSectors - 1, static_cast<int>((ang + half_fov) / fov * kSectors));
        else { s = ang > 0.0f ? kSectors - 1 : 0; k = behind; }
        float& slot = x[static_cast<size_t>(in::kWolfSector0 + s)];
        slot = std::max(slot, k * (1.0f - std::sqrt(d2) / vision));
    }
    // Loose objects in sight: where (sectors) and what they are like (hard,
    // long, edible), by side. Same left/right split as water and hearing;
    // the strongest object on each side counts, so a close tool is not
    // drowned out by clutter further off.
    auto by_side = [&](Vec2 d, float dist, float v, int left_slot) {
        const float side = dist > 1e-4f ? std::clamp(d.dot(left) / dist, -1.0f, 1.0f) : 0.0f;
        float& l = x[static_cast<size_t>(left_slot)];
        float& r = x[static_cast<size_t>(left_slot + 1)];
        l = std::max(l, v * 0.5f * (1.0f + side));
        r = std::max(r, v * 0.5f * (1.0f - side));
    };
    // Sorted so floating-point meat-scent sums match plain scans bit for bit.
    objects_near(c.pos, std::max(vision, cfg_.scent_range + drift.len()), true, [&](size_t i) {
        const Object& o = objects_[i];
        if (o.held_by != 0) return;
        const Vec2 d = o.pos - c.pos;
        if ((o.kind == obj::kCarcass || o.kind == obj::kMeat) && (d + drift).len2() < scent2) {
            const Vec2 src = o.pos + drift;
            const float w = o.kind == obj::kCarcass ? 3.5f : 1.5f;
            meat_l += w / (1.0f + 0.25f * (src - nose_l).len2());
            meat_r += w / (1.0f + 0.25f * (src - nose_r).len2());
        }
        float dist = 0.0f;
        const int s = sector_of(d, &dist);
        if (s >= 0) {
            const float close = 1.0f - dist / vision;
            float& slot = x[static_cast<size_t>(in::kObjectSector0 + s)];
            slot = std::max(slot, close);
            const PhysicalProps p = object_props(o);
            by_side(d, dist, close * p.hardness, in::kHardLeft);
            by_side(d, dist, close * p.length, in::kLongLeft);
            by_side(d, dist, close * p.edible, in::kEdibleObjLeft);
            by_side(d, dist, close * p.insulation, in::kSoftLeft);  // v20
        }
    });
    // Rocky alcove boulders are visible as hard rocks too (v22 tuning), so
    // brains can visually bridge natural rock alcoves and loose stone piles.
    for (const auto& b : boulders_) {
        float dist = 0.0f;
        const Vec2 d = b.pos - c.pos;
        const int s = sector_of(d, &dist);
        if (s >= 0) {
            const float close = 1.0f - std::max(0.0f, dist - b.radius) / vision;
            float& slot = x[static_cast<size_t>(in::kObjectSector0 + s)];
            slot = std::max(slot, close);
            by_side(d, dist, close, in::kHardLeft);
        }
    }
    // Fruit hanging up in a tree: food in sight but out of reach.
    for (const auto& t : trees_) {
        if (t.kind != tree::kFruitTree || t.hanging < 1.0f) continue;
        float dist = 0.0f;
        const Vec2 d = t.pos - c.pos;
        if (sector_of(d, &dist) < 0) continue;
        by_side(d, dist, 1.0f - std::max(0.0f, dist - t.radius) / vision, in::kHighFoodLeft);
    }
    // Water: smelled within 40 units, by side, stronger nearer the shore.
    if (!ponds_.empty()) {
        float wl = 0.0f, wr = 0.0f;
        for (const auto& pd : ponds_) {
            const Vec2 d = pd.center - c.pos;
            const float dist = std::sqrt(d.len2());
            const float shore = std::max(0.0f, dist - pd.radius);
            if (shore >= 40.0f) continue;
            const float strength = 1.0f - shore / 40.0f;
            const float side = dist > 1e-4f ? d.dot(left) / dist : 0.0f;
            const float ahead = dist > 1e-4f ? d.dot(fwd) / dist : 1.0f;
            const float lean = ahead > 0.0f ? side : (side >= 0.0f ? 1.0f : -1.0f);
            wl += strength * 0.5f * (1.0f + lean);
            wr += strength * 0.5f * (1.0f - lean);
        }
        x[in::kWaterLeft] = std::min(1.0f, wl);
        x[in::kWaterRight] = std::min(1.0f, wr);
    }
    x[in::kThirst] = 1.0f - c.hydration;
    x[in::kWornInsulation] = worn_insulation(c);  // v20
    // Remembered places (v21): bearing by side and closeness, scaled by how
    // strongly each is remembered. Behind counts fully on its side, like water.
    if (cfg_.place_memory) {
        for (int s = 0; s < place::kSlots; ++s) {
            const float sal = c.place[static_cast<size_t>(3 * s + 2)];
            if (sal <= 0.0f) continue;
            const Vec2 d = Vec2{c.place[static_cast<size_t>(3 * s)], c.place[static_cast<size_t>(3 * s + 1)]} - c.pos;
            const float dist = std::sqrt(d.len2());
            float lean = 0.0f;
            if (dist > 0.5f) {
                const float side = d.dot(left) / dist, ahead = d.dot(fwd) / dist;
                lean = ahead > 0.0f ? side : (side >= 0.0f ? 1.0f : -1.0f);
            }
            const size_t k = static_cast<size_t>(in::kPlace0 + 3 * s);
            x[k] = sal * 0.5f * (1.0f + lean);
            x[k + 1] = sal * 0.5f * (1.0f - lean);
            x[k + 2] = sal / (1.0f + dist / std::max(0.1f, cfg_.place_near));
        }
    }
    x[in::kAltitude] = altitude(c.pos);
    x[in::kSlopeAhead] = std::clamp(altitude_gradient(c.pos).dot(fwd) * cfg_.hill_height, -1.0f, 1.0f);
    x[in::kInWater] = c.in_water ? 1.0f : 0.0f;
    x[in::kLight] = light();
    x[in::kBodyTemp] = std::clamp(c.body_temp, -1.0f, 1.0f);
    x[in::kFat] = c.fat / std::max(1.0f, cfg_.fat_share * c.capacity);
    x[in::kStamina] = c.stamina;
    x[in::kWetness] = c.wetness;
    x[in::kTorpor] = c.torpor;
    x[in::kMeatScentLeft] = std::tanh(meat_l * 0.25f);
    x[in::kMeatScentRight] = std::tanh(meat_r * 0.25f);
    if (c.held != 0)
        if (const Object* o = find_object(c.held)) {
            const PhysicalProps p = object_props(*o);
            x[in::kHeldHardness] = p.hardness;
            x[in::kHeldLength] = p.length;
            x[in::kHeldEdible] = p.edible;
            x[in::kHeldInsulation] = p.insulation;
            x[in::kHeldSharpness] = p.sharpness;
        }
    // Grazers: sight sectors.
    auto check_grazer = [&](const Grazer& z) {
        float dist = 0.0f;
        const int s = sector_of(z.pos - c.pos, &dist);
        if (s >= 0) {
            float& slot = x[static_cast<size_t>(in::kGrazerSector0 + s)];
            slot = std::max(slot, 1.0f - dist / vision);
        }
    };
    if (use_hashes) grazer_hash_.query(c.pos, vision, [&](uint32_t idx) { check_grazer(grazers_[idx]); });
    else for (const auto& z : grazers_) check_grazer(z);
    x[in::kHealth] = c.health / c.max_health;
    x[in::kHurt] = c.pain;
    if (nearest) x[in::kKin] = g.kinship(nearest->genome);

    // Hearing: two ears on the sides of the head. Each call carries as far
    // as its pitch lets it (v17): deep calls far, shrill calls near; and
    // loses loudness to whatever stands in the way (v18, heard_loudness_at).
    {
        float ear_l = 0.0f, ear_r = 0.0f, kin_call = 0.0f, loudest = 0.0f, loudest_pitch = 0.5f, loudest_tone = 0.0f;
        auto check_call = [&](float loud, float pitch, float tone, const Creature& o) {
            if (loud <= 0.0f || o.id == c.id) return;
            float dist = 0.0f;
            const float l = heard_loudness_at(loud, pitch, o.pos, c.pos, o.id, c.id, &dist);
            if (l <= 0.0f) return;
            const Vec2 d = o.pos - c.pos;
            const float side = dist > 1e-4f ? d.dot(left) / dist : 0.0f;  // +1 left, -1 right
            ear_l += l * 0.5f * (1.0f + side);
            ear_r += l * 0.5f * (1.0f - side);
            kin_call = std::max(kin_call, l * g.kinship(o.genome));
            if (l > loudest) { loudest = l; loudest_pitch = pitch; loudest_tone = tone; }
        };
        if (use_hashes) {
            for (uint32_t idx : callers_) check_call(call_loud_[idx], call_pitch_[idx], call_tone_[idx], creatures_[idx]);
        } else {
            for (const auto& o : creatures_)
                check_call(o.act[out::kSignal] > 0.5f ? o.act[out::kSignal] : 0.0f, o.act[out::kPitch], o.act[out::kTone], o);
        }
        x[in::kHearLeft] = std::tanh(ear_l);
        x[in::kHearRight] = std::tanh(ear_r);
        x[in::kKinCall] = kin_call;
        // What a call sounds like fades with how loud it is heard (v18): a
        // call at the edge of hearing tells little, instead of snapping from
        // a full -1 or +1 to 0 when it passes out of range.
        const float clarity = std::min(1.0f, 2.0f * loudest);
        x[in::kHearPitch] = (2.0f * loudest_pitch - 1.0f) * clarity;
        x[in::kHearTone] = loudest_tone * clarity;
    }

    x[in::kScentLeft] = std::tanh(scent_l * 0.25f);
    x[in::kScentRight] = std::tanh(scent_r * 0.25f);
    x[in::kEnergy] = c.energy / c.capacity;
    x[in::kAge] = c.age_s / (cfg_.lifespan_days * cfg_.seconds_per_day);
    x[in::kSpeed] = c.speed / (cfg_.max_speed * g.speed);
    x[in::kBump] = c.bumped ? 1.0f : 0.0f;
    x[in::kAte] = c.ate ? 1.0f : 0.0f;
    x[in::kClock] = std::sin(kTwoPi * day());
    x[in::kSeason] = warmth();
    x[in::kNoise] = noise;
    x[in::kBias] = 1.0f;
    fire_senses(c, x);
    if (cfg_.slow_intent)
        for (int k = 0; k < kIntents; ++k) x[static_cast<size_t>(in::kIntent0 + k)] = c.brain.z[static_cast<size_t>(k)];
    return x;
}

void World::think(Creature& c) {
    const bool learn = learns(c);
    int seen = -1;
    const auto x = sense(c, rng_.range(-1.0f, 1.0f), true, &seen);
    Draws normals{};
    draw_exploration(learn, normals);
    decide(c, x, normals, learn, seen);
}

bool World::set_mind_switch(std::string_view name, bool on) {
    if (name == "normalized_td") cfg_.normalized_td = on;
    else if (name == "nonlinear_critic") cfg_.nonlinear_critic = on;
    else if (name == "slow_intent") cfg_.slow_intent = on;
    else if (name == "rest_replay") cfg_.rest_replay = on;
    else if (name == "curiosity") cfg_.curiosity = on;
    else return false;
    return true;
}

void World::draw_exploration(bool learn, Draws& d) {
    if (!learn) return;
    for (int o = 0; o < kOutputs; ++o) d[static_cast<size_t>(o)] = rng_.normal();
    if (cfg_.slow_intent)
        for (int k = 0; k < kIntents; ++k) d[static_cast<size_t>(kOutputs + k)] = rng_.normal();
}

void World::decide(Creature& c, const std::array<float, kInputs>& x, const Draws& normals, bool learn, int seen) {
    auto raw = c.brain.step(c.genome, x);
    // Learning (v16) runs after the step, so the surprise is judged against
    // the value of the state just entered. This tick's outputs already used
    // the links as they were.
    if (learn) {
        // Curiosity (Stage 2) is felt with this tick's rewards.
        const float curious = c.brain.wonder(cfg_);
        c.brain.learn(c.genome, c.health / c.max_health, cfg_, c.act[out::kRest] > 0.5f, curious);
    }
    // A learner tries small random variations on what its brain says, and
    // learns from which variations turned out well (see Brain::trace).
    // The variation drifts smoothly (lasting about learn_explore_tau) so a
    // try lasts long enough to matter, and it fades with age.
    std::array<float, kOutputs> wobble{};
    if (learn) {
        // Biological "play" (v22): safe, well-fed juveniles get sustained
        // multi-second exploration drift so they can discover tool/pelt/fire
        // chains; hungry or adult creatures keep crisp learn_explore_tau.
        const bool playing = cfg_.play_explore_tau > 0.0f && c.parent_id != 0 &&
                             c.age_s < cfg_.maturity_days * cfg_.seconds_per_day &&
                             c.energy > 0.55f * c.capacity && c.pain <= 0.05f && c.body_temp > -0.35f;
        const float tau = playing ? cfg_.play_explore_tau : cfg_.learn_explore_tau;
        const float a = tau > 0.0f ? std::exp(-cfg_.dt() / tau) : 0.0f;
        const float b = std::sqrt(1.0f - a * a);
        const float life = std::min(1.0f, c.age_s / (cfg_.lifespan_days * cfg_.seconds_per_day));
        float amp = cfg_.learn_explore * std::min(1.0f, c.genome.plasticity) * (1.0f - (1.0f - cfg_.learn_explore_old) * life);
        // With slow intent (Stage 2) most exploration happens there.
        if (cfg_.slow_intent) amp *= cfg_.intent_fast_explore;
        for (int o = 0; o < kOutputs; ++o) {
            float& e = c.explore[static_cast<size_t>(o)];
            e = a * e + b * normals[static_cast<size_t>(o)];
            // A steady grip (v21): with something already held (or worn),
            // random tries on letting go are damped, so a working tool is
            // not dropped by chance. The trace follows what was tried.
            float k = 1.0f;
            if ((o == out::kGrab && c.held != 0) || (o == out::kWear && c.worn != 0)) k = cfg_.explore_while_holding;
            wobble[static_cast<size_t>(o)] = k * e;
            raw[static_cast<size_t>(o)] += amp * k * e;
        }
        if (cfg_.social_learning && seen >= 0) imitate(c, creatures_[static_cast<size_t>(seen)], static_cast<size_t>(seen));
    }
    c.act[out::kThrust] = std::clamp(std::tanh(raw[out::kThrust]), -0.3f, 1.0f);
    c.act[out::kTurn] = std::tanh(raw[out::kTurn]);
    c.act[out::kBite] = sigmoid(raw[out::kBite]);
    c.act[out::kGrab] = sigmoid(raw[out::kGrab]);
    c.act[out::kSignal] = sigmoid(raw[out::kSignal]);
    c.act[out::kRest] = sigmoid(raw[out::kRest]);
    c.act[out::kReproduce] = sigmoid(raw[out::kReproduce]);
    c.act[out::kPitch] = sigmoid(raw[out::kPitch]);
    c.act[out::kTone] = std::tanh(raw[out::kTone]);
    c.act[out::kWear] = sigmoid(raw[out::kWear]);
    if (learn) {
        // A silent creature's call qualities did nothing: no credit for them (v18).
        if (c.act[out::kSignal] <= 0.5f) wobble[out::kPitch] = wobble[out::kTone] = 0.0f;
        c.brain.trace(c.genome, wobble, cfg_);
    }
    // Stage 2: the slow intent units move on, and curiosity guesses what
    // these actions will do to the body.
    std::array<float, kIntents> tries{};
    for (int k = 0; k < kIntents; ++k) tries[static_cast<size_t>(k)] = normals[static_cast<size_t>(kOutputs + k)];
    c.brain.intend(c.genome, tries, learn, cfg_);
    if (learn) c.brain.predict(c.act, cfg_);
}

// Social learning (v21). The nearest creature in sight, if it is close and
// kin, is watched: eating with something in its mouth makes holding look
// good, and staying warmer than oneself in something worn makes wearing look
// good, so the watcher's links into grab or wear are strengthened in its
// own present context (Brain::imitate). Children learn most. Reads only
// what creatures do not write while deciding (held, worn, ate, body
// temperature, genome, position), so threads see the same world.
void World::imitate(Creature& c, const Creature& o, size_t o_idx) {
    const Vec2 d = o.pos - c.pos;
    if (d.len2() > cfg_.social_range * cfg_.social_range) return;
    const float kin = c.genome.kinship(o.genome);
    if (kin <= 0.05f) return;
    const float mat = std::max(1.0f, cfg_.maturity_days * cfg_.seconds_per_day);
    const float young = std::clamp(1.0f - c.age_s / (2.0f * mat), 0.0f, 1.0f);
    const float w = kin * (cfg_.social_adult + (1.0f - cfg_.social_adult) * young);
    // A meal is a moment (half a second's worth); staying warm is watched
    // for as long as it lasts.
    if (o.ate && o.held != 0 && c.held == 0) {
        c.brain.imitate(c.genome, out::kGrab, cfg_.social_rate * 0.5f * w, cfg_);
        c.imitated += 0.5f;
    }
    if (cfg_.wearing && o.worn != 0 && c.worn == 0 && (o.ate || o.body_temp > c.body_temp + 0.15f) && c.body_temp < 0.0f) {
        const float t = o.ate ? 0.5f : cfg_.dt();
        c.brain.imitate(c.genome, out::kWear, cfg_.social_rate * t * w, cfg_);
        c.imitated += t;
    }
    // Sheltered / fireside rest imitation (v22): reads only non-decide fields
    // (enclosure, fire_heat, speed, body_temp) so multi-core stays bit-exact.
    if (c.body_temp < -0.1f && o.body_temp > c.body_temp + 0.12f &&
        (o.enclosure >= 0.35f || o.fire_heat >= 0.15f) && std::fabs(o.speed) < 0.5f) {
        const float t = cfg_.dt();
        c.brain.imitate(c.genome, out::kRest, cfg_.social_rate * t * w, cfg_);
        c.imitated += t;
    }
    // Vocal dialect imitation (v22): young listeners gently adopt kin pitch
    // and tone from start-of-tick calls in the present context.
    if (young > 0.1f && o_idx < call_loud_.size() && call_loud_[o_idx] > 0.5f) {
        const float t = cfg_.dt();
        const float pitch_dir = 2.0f * call_pitch_[o_idx] - 1.0f;
        c.brain.imitate(c.genome, out::kPitch, cfg_.social_rate * 0.5f * t * w * young * pitch_dir, cfg_);
        c.brain.imitate(c.genome, out::kTone, cfg_.social_rate * 0.5f * t * w * young * call_tone_[o_idx], cfg_);
        c.imitated += 0.25f * t;
    }
}

// Every creature thinks. With one thread, in index order. With more, the
// same world comes out bit for bit:
//  - the random draws (sense noise, then exploration if it learns) are taken
//    from rng_ first, in index order, exactly as the sequential loop takes them;
//  - the derived obstacle grid is built first, so sensing only reads;
//  - sensing runs for everyone at once (it reads the start-of-tick world);
//  - the one sense that reads another creature's fresh decision (whether the
//    nearest creature in sight rests: an earlier creature has already
//    decided this tick, a later one has not) is honoured by deciding in
//    waves: a creature whose nearest seen creature comes earlier in the list
//    decides in the wave after that creature's.
void World::think_creatures() {
    const size_t n = creatures_.size();
    if (objg_use_) objg_ensure();  // built here, read-only while senses run in parallel
    if (threads_ <= 1 || n < 16) {
        for (auto& c : creatures_) think(c);
        return;
    }
    if (cfg_.occlusion && occl_built_for_ != tick_) build_occluders();
    par_x_.resize(n);
    par_normals_.resize(n);
    par_noise_.resize(n);
    par_seen_.resize(n);
    par_level_.resize(n);
    par_learns_.resize(n);
    for (size_t i = 0; i < n; ++i) {
        const bool l = learns(creatures_[i]);
        par_learns_[i] = l ? 1 : 0;
        par_noise_[i] = rng_.range(-1.0f, 1.0f);
        par_normals_[i] = {};
        draw_exploration(l, par_normals_[i]);
    }
    parallel_for(threads_, n, [&](size_t i) {
        int seen = -1;
        par_x_[i] = sense(creatures_[i], par_noise_[i], true, &seen);
        par_seen_[i] = seen;
    });
    // Waves.
    int top = 0;
    for (size_t i = 0; i < n; ++i) {
        const int s = par_seen_[i];
        par_level_[i] = (s >= 0 && static_cast<size_t>(s) < i) ? par_level_[static_cast<size_t>(s)] + 1 : 0;
        top = std::max(top, par_level_[i]);
    }
    par_level_start_.assign(static_cast<size_t>(top) + 2, 0u);
    for (size_t i = 0; i < n; ++i) ++par_level_start_[static_cast<size_t>(par_level_[i]) + 1];
    for (size_t l = 1; l < par_level_start_.size(); ++l) par_level_start_[l] += par_level_start_[l - 1];
    par_order_.resize(n);
    par_cursor_.assign(par_level_start_.begin(), par_level_start_.end() - 1);
    for (size_t i = 0; i < n; ++i) par_order_[par_cursor_[static_cast<size_t>(par_level_[i])]++] = static_cast<uint32_t>(i);
    auto decide_one = [&](size_t i) {
        Creature& c = creatures_[i];
        const int s = par_seen_[i];
        if (s >= 0 && static_cast<size_t>(s) < i)
            par_x_[i][in::kNeighborResting] = creatures_[static_cast<size_t>(s)].act[out::kRest] > 0.5f ? 1.0f : 0.0f;
        decide(c, par_x_[i], par_normals_[i], par_learns_[i] != 0, s);
    };
    for (int l = 0; l <= top; ++l) {
        const uint32_t a = par_level_start_[static_cast<size_t>(l)], b = par_level_start_[static_cast<size_t>(l) + 1];
        if (b - a < 8) {
            for (uint32_t k = a; k < b; ++k) decide_one(par_order_[k]);
        } else {
            parallel_for(threads_, b - a, [&](size_t k) { decide_one(par_order_[a + k]); });
        }
    }
}

std::optional<BrainSnapshot> World::inspect_brain(uint64_t id) const {
    for (const auto& c : creatures_) {
        if (c.id != id) continue;
        BrainSnapshot snap;
        snap.id = c.id;
        snap.hidden = c.genome.hidden;
        snap.links = c.genome.n_links;
        snap.inputs = sense(c, 0.0f, false);
        snap.hidden_act = c.brain.h;
        snap.act = c.act;
        for (int j = 0; j < kMaxHidden; ++j) snap.memory_s[static_cast<size_t>(j)] = c.genome.memory_s(j, cfg_.ticks_per_second);
        snap.fov = c.genome.fov;
        snap.value = std::clamp(c.brain.value(c.genome, cfg_.nonlinear_critic), -cfg_.value_max, cfg_.value_max);
        snap.delta = c.brain.delta;
        return snap;
    }
    return std::nullopt;
}

void World::act(Creature& c, float dt) {
    const Genome& g = c.genome;
    const bool resting = c.act[out::kRest] > 0.5f;
    float thrust = resting ? 0.0f : c.act[out::kThrust];
    float turn = c.act[out::kTurn] * (resting ? 0.3f : 1.0f);
    c.act[out::kThrust] = thrust;  // store what was actually applied (for metabolism)

    c.heading = wrap_angle(c.heading + turn * cfg_.turn_rate * dt);
    // Sprinting above 0.6 thrust needs stamina; without it, 0.6 is the limit.
    if (c.stamina <= 0.0f) thrust = std::min(thrust, 0.6f);
    float top = cfg_.max_speed * g.speed * (1.0f + cfg_.sprint_bonus * std::max(0.0f, thrust - 0.6f) / 0.4f);
    const float fat_cap = cfg_.fat_share * c.capacity;
    if (fat_cap > 0.0f) top *= 1.0f - 0.25f * c.fat / fat_cap;  // fat is heavy
    if (c.held != 0) {
        float drag = 0.9f;
        if (const Object* h = find_object(c.held))
            if (object_props(*h).mass >= 0.9f && h->kind == obj::kCarcass) drag = 0.65f;  // heavy carcass drag
        top *= drag;
    }
    if (c.act[out::kBite] > 0.5f) top *= kBitingSpeed;  // head down, chomping
    if (c.torpor > 0.0f) top *= 1.0f - 0.5f * c.torpor; // groggy waking from deep rest
    if (const float gr = growth(c); gr < 1.0f) top *= cfg_.juvenile_speed + (1.0f - cfg_.juvenile_speed) * gr;  // short legs
    c.in_water = !ponds_.empty() && in_water(c.pos);
    if (c.in_water) top *= cfg_.wade_factor;
    else if (cfg_.trampling && trail_n_) top *= 1.0f + cfg_.trail_speed_bonus * trampling_at(c.pos);
    top *= slope_factor(c.pos, Vec2::from_angle(c.heading));
    const float target = thrust * top;
    c.speed += (target - c.speed) * std::min(1.0f, 6.0f * dt);
    const Vec2 fwd = Vec2::from_angle(c.heading);
    bool hit = false;
    c.pos = clamp_to_world(c.pos + fwd * (c.speed * dt), c.radius, &hit);
    if (cfg_.trampling && std::fabs(c.speed) > 0.3f) trample(c.pos, std::fabs(c.speed) * dt);
    c.bumped = hit;
    if (hit) c.speed *= 0.5f;

    // Drinking: biting with the mouth in water.
    c.drank = false;
    const Vec2 snout = c.pos + fwd * (c.radius + 0.3f);
    if (c.act[out::kBite] > 0.5f && !ponds_.empty() && in_water(snout)) {
        const float before = c.hydration;
        c.hydration = std::min(1.0f, c.hydration + cfg_.drink_rate * dt);
        c.brain.feel(c.hydration - before);
        c.drank = true;
    }
    act_hands(c, fwd);
    act_body(c, fwd);

    // Bite: eat the closest pellet in front of the mouth.
    c.ate = false;
    if (c.act[out::kBite] > 0.5f) {
        const Vec2 mouth = c.pos + fwd * (c.radius + 0.3f);
        const float reach = 0.5f + 0.5f * c.radius;
        float best = reach * reach;
        int best_idx = -1;
        food_hash_.query(mouth, reach, [&](uint32_t idx) {
            const Food& f = food_[idx];
            if (!f.alive) return;
            const float d2 = (f.pos - mouth).len2();
            if (d2 < best) { best = d2; best_idx = static_cast<int>(idx); }
        });
        if (best_idx >= 0) {
            Food& fd = food_[static_cast<size_t>(best_idx)];
            fd.alive = false;
            const float before = c.energy;
            c.energy = std::min(c.capacity, c.energy + food_energy_for(c, fd.kind));
            c.brain.feel((c.energy - before) / c.capacity);
            enrich(c.pos, cfg_.dung_fertility);
            c.ate = true;
            ++c.food_eaten;
            ++win_eaten_;
            if (fd.kind & food::kMeat) ++win_meat_eaten_;
            else c.hydration = std::min(1.0f, c.hydration + cfg_.plant_moisture);
            if (fd.kind & food::kCooked) ++win_cooked_eaten_;
        } else {
            // Edible objects on the ground: fruit, meat chunks, tubers, nuts
            // (cracked by force), and heavy carcasses (gnawed slowly by mouth,
            // or butchered with a hard/sharp tool into carryable meat chunks).
            float tool_force = 0.0f, tool_hard = 0.0f, tool_sharp = 0.0f;
            if (c.held != 0)
                if (const Object* h = find_object(c.held)) {
                    const PhysicalProps p = object_props(*h);
                    tool_force = p.hardness * (0.4f + 0.6f * p.mass);
                    tool_hard = p.hardness;
                    tool_sharp = p.sharpness;
                }
            const float bite_force = (cfg_.soft_shell + tool_force) * body_size(c);
            const float r = reach + kMaxObjectRadius;
            bool done = false;  // the plain loop's break
            bool spawn_meat = false;
            Vec2 meat_pos{};
            uint8_t meat_cooked = 0;
            objects_near(mouth, r, true, [&](size_t oi) {
                if (done) return;
                Object& o = objects_[oi];
                if ((o.kind != obj::kFruit && o.kind != obj::kNut && o.kind != obj::kMeat &&
                     o.kind != obj::kTuber && o.kind != obj::kCarcass) ||
                    o.held_by != 0 || !o.alive) return;
                const float obj_r = reach + kObjectRadius[o.kind];
                if ((o.pos - mouth).len2() > obj_r * obj_r) return;
                if (o.kind == obj::kNut) {
                    const float shell = o.plant[plant::kHardness];
                    if (bite_force <= shell) return;
                    if (!rng_.chance(kStrikesPerSecond * dt)) { done = true; return; }  // not this tick
                    if (!rng_.chance(crack_chance(bite_force, shell))) {
                        // A glancing blow: the nut shoots off, out from under the mouth.
                        const Vec2 away = o.pos - mouth;
                        const float a = (away.len2() > 1e-8f ? std::atan2(away.y, away.x) : c.heading) + rng_.range(-1.2f, 1.2f);
                        o.vel += Vec2::from_angle(a) * kSkid;
                        { done = true; return; }
                    }
                    const bool with_stone = tool_force > 0.0f && cfg_.soft_shell * body_size(c) <= shell;  // the tool made the difference
                    o.alive = false;
                    const float before = c.energy;
                    c.energy = std::min(c.capacity, c.energy + o.plant[plant::kCalories] * (1.1f - 0.5f * c.genome.diet));
                    c.brain.feel((c.energy - before) / c.capacity + 0.2f);
                    c.ate = true;
                    c.food_eaten += 3;
                    win_eaten_ += 3;
                    if (with_stone) ++win_nuts_cracked_;
                    { done = true; return; }
                }
                if (o.kind == obj::kCarcass) {
                    const bool can_butcher = tool_hard >= 0.5f || tool_sharp >= 0.35f;
                    if (can_butcher) {
                        if (!rng_.chance(kStrikesPerSecond * dt * (0.5f + tool_sharp))) { done = true; return; }
                        spawn_meat = true;
                        meat_pos = o.pos + Vec2{rng_.normal(), rng_.normal()} * 0.45f;
                        meat_cooked = o.cooked;
                        o.plant[0] -= 2.0f;
                        if (o.plant[0] <= 0.0f) o.alive = false;
                        c.brain.feel(cfg_.tool_reward);
                        ++win_butchered_;
                        done = true;
                        return;
                    }
                    if (!rng_.chance(2.0f * dt)) { done = true; return; }
                    const uint8_t fk = static_cast<uint8_t>(food::kMeat | (o.cooked ? food::kCooked : 0));
                    const float before = c.energy;
                    c.energy = std::min(c.capacity, c.energy + food_energy_for(c, fk));
                    c.brain.feel((c.energy - before) / c.capacity);
                    enrich(c.pos, cfg_.dung_fertility);
                    c.ate = true;
                    ++c.food_eaten;
                    ++win_eaten_;
                    ++win_meat_eaten_;
                    if (o.cooked) ++win_cooked_eaten_;
                    o.plant[0] -= 1.0f;
                    if (o.plant[0] <= 0.0f) o.alive = false;
                    done = true;
                    return;
                }
                if (o.kind == obj::kMeat) {
                    o.alive = false;
                    const float before = c.energy;
                    const float d = c.genome.diet;
                    const float diet_mult = o.cooked ? (0.6f + 0.4f * d) : (0.3f + 0.7f * d);
                    const float bonus = (o.cooked ? 1.0f + cfg_.cooked_bonus : 1.0f) * (1.0f + 0.25f * o.cure);
                    c.energy = std::min(c.capacity, c.energy + cfg_.meat_chunk_energy * diet_mult * bonus);
                    c.brain.feel((c.energy - before) / c.capacity + 0.2f);
                    enrich(c.pos, cfg_.dung_fertility * 2.0f);
                    c.ate = true;
                    c.food_eaten += 3;
                    win_eaten_ += 3;
                    ++win_meat_eaten_;
                    if (o.cooked) ++win_cooked_eaten_;
                    done = true;
                    return;
                }
                if (o.kind == obj::kTuber) {
                    o.alive = false;
                    const float before = c.energy;
                    const float bonus = (o.cooked ? 1.0f + cfg_.tuber_cook_bonus : 1.0f) * (1.0f + 0.15f * o.cure);
                    c.energy = std::min(c.capacity, c.energy + cfg_.tuber_energy * bonus * (1.1f - 0.5f * c.genome.diet));
                    c.brain.feel((c.energy - before) / c.capacity + 0.2f);
                    c.hydration = std::min(1.0f, c.hydration + 5.0f * cfg_.plant_moisture);
                    enrich(c.pos, cfg_.dung_fertility);
                    c.ate = true;
                    c.food_eaten += 2;
                    win_eaten_ += 2;
                    if (o.cooked) ++win_cooked_eaten_;
                    done = true;
                    return;
                }
                o.alive = false;
                const float before = c.energy;
                const float cal = (o.plant[plant::kCalories] > 0.0f ? o.plant[plant::kCalories] : cfg_.fruit_energy) *
                                  (o.cooked ? 1.0f + cfg_.cooked_bonus : 1.0f) * (1.0f + 0.15f * o.cure);
                c.energy = std::min(c.capacity, c.energy + cal * (1.1f - 0.5f * c.genome.diet));
                if (o.cooked) ++win_cooked_eaten_;
                // Swallowed whole, the seed rides along in the gut.
                if (cfg_.seed_carrying && o.plant[plant::kGrowth] > 0.0f && c.gut_s <= 0.0f && rng_.chance(cfg_.seed_gut_chance)) {
                    c.gut_seed = o.plant;
                    c.gut_s = rng_.range(cfg_.gut_min_s, cfg_.gut_max_s);
                }
                c.brain.feel((c.energy - before) / c.capacity + 0.2f);
                c.hydration = std::min(1.0f, c.hydration + 15.0f * cfg_.plant_moisture);
                c.ate = true;
                c.food_eaten += 2;
                win_eaten_ += 2;
                { done = true; return; }
            });
            if (spawn_meat) {
                add_object(obj::kMeat, meat_pos);
                objects_.back().cooked = meat_cooked;
                if (Object* h = find_object(c.held)) h->sharpness = std::max(0.05f, h->sharpness - 0.02f);
            }
        }
    }

    // Striking & knapping: biting with a hard heavy stone at another stone
    // throws sparks and chips a sharp edge; biting a branch with a sharp stone
    // sharpens the branch into a spear (v22).
    bool tool_acted = false;
    if (c.act[out::kBite] > 0.5f && c.held != 0) {
        Object* h = find_object(c.held);
        if (h) {
            const PhysicalProps hp = object_props(*h);
            if (hp.hardness >= 0.7f && hp.mass >= 0.6f) {
                const Vec2 mouth = c.pos + fwd * (c.radius + 0.3f);
                const float reach = 0.5f + 0.5f * c.radius + 0.4f;
                bool done = false;
                objects_near(mouth, reach, true, [&](size_t oi) {
                    Object& o = objects_[oi];
                    if (done || o.held_by != 0 || !o.alive || o.id == c.held || (o.pos - mouth).len2() > reach * reach) return;
                    const PhysicalProps op = object_props(o);
                    if (op.hardness >= 0.7f && op.mass >= 0.6f) {
                        if (fire_n_ && rng_.chance(cfg_.strike_spark_chance)) spark(mouth);
                        if (cfg_.knapping && h->sharpness < 0.95f && rng_.chance(0.08f * kStrikesPerSecond * dt)) {
                            const float before = h->sharpness;
                            h->sharpness = std::min(0.95f, h->sharpness + 0.18f);
                            if (before < 0.45f && h->sharpness >= 0.45f) c.brain.feel(cfg_.tool_reward * 0.6f);
                            ++win_knaps_;
                        }
                        done = tool_acted = true;
                    } else if (cfg_.knapping && o.kind == obj::kBranch && hp.sharpness >= 0.45f && o.sharpness < 0.85f) {
                        if (rng_.chance(0.08f * kStrikesPerSecond * dt)) {
                            o.sharpness = std::min(0.85f, o.sharpness + 0.20f);
                            h->sharpness = std::max(0.1f, h->sharpness - 0.02f);
                            c.brain.feel(cfg_.tool_reward * 0.6f);
                            ++win_knaps_;
                        }
                        done = tool_acted = true;
                    }
                });
            }
        }
    }

    // Fruit hangs out of reach. Biting at a fruit tree with something long
    // in the mouth knocks one down, to land near the biter.
    if (c.act[out::kBite] > 0.5f && c.held != 0 && !trees_.empty()) {
        const Object* h = find_object(c.held);
        const float length = h ? object_props(*h).length : 0.0f;
        if (length >= 0.4f) {
            const Vec2 mouth = c.pos + fwd * (c.radius + 0.3f);
            for (auto& t : trees_) {
                if (t.kind != tree::kFruitTree || t.hanging < 1.0f || t.knock_cooldown_s > 0.0f) continue;
                const float reach = t.radius + cfg_.knock_reach * length;
                if ((t.pos - mouth).len2() > reach * reach) continue;
                t.hanging -= 1.0f;
                t.knock_cooldown_s = cfg_.knock_cooldown_s;
                const Vec2 toward = c.pos - t.pos;
                const float d = std::max(0.1f, toward.len());
                add_object(obj::kFruit, t.pos + toward * (std::min(d, t.radius) / d) + Vec2{rng_.normal(), rng_.normal()} * 0.3f);
                objects_.back().plant = t.plant;
                c.brain.feel(cfg_.tool_reward);
                ++win_fruit_knocked_;
                tool_acted = true;
                break;
            }
        }
    }

    // Buried tubers (v22): striking lush, fertile ground with a long stick or
    // hard stone unearths a nutritious root (draining a little fertility).
    if (cfg_.tubers && cfg_.objects && c.act[out::kBite] > 0.5f && !c.ate && !tool_acted && c.held != 0) {
        const Object* h = find_object(c.held);
        if (h) {
            const PhysicalProps hp = object_props(*h);
            const Vec2 mouth = c.pos + fwd * (c.radius + 0.3f);
            if ((hp.length >= 0.4f || hp.hardness >= 0.6f) && !in_water(mouth)) {
                const float lush = lushness(mouth), fert = fertility(mouth);
                if (lush >= 0.55f && fert >= 0.55f && rng_.chance(cfg_.dig_rate * lush * dt)) {
                    add_object(obj::kTuber, mouth);
                    enrich(mouth, -0.15f);
                    c.brain.feel(cfg_.tool_reward);
                    ++win_tubers_dug_;
                }
            }
        }
    }

    if (!c.ate) nurse(c, fwd, dt);

    // Melee combat: held stones multiply bite damage, held branches add reach,
    // and a burning branch transfers contact burn damage — consistently across
    // wolves, grazers, and (when enabled) non-kin rivals (v22).
    if (c.act[out::kBite] > 0.5f && (!wolves_.empty() || !grazers_.empty() || cfg_.creature_combat)) {
        const Vec2 mouth = c.pos + fwd * (c.radius + 0.3f);
        float mult = 1.0f, extra = 0.0f, torch_dps = 0.0f;
        if (c.held != 0)
            if (const Object* o = find_object(c.held)) {
                const PhysicalProps p = object_props(*o);
                mult = (1.0f + (cfg_.held_stone_bite - 1.0f) * p.hardness * p.mass) * (1.0f + cfg_.sharp_bite_bonus * p.sharpness);
                extra = cfg_.branch_reach * p.length;
                if (o->fuel_s > 0.0f && o->heat >= 0.6f) torch_dps = cfg_.torch_burn_dps;
            }
        const float dmg = (cfg_.creature_bite_dps * body_size(c) * mult + torch_dps) * dt;
        for (auto& w : wolves_) {
            if (!w.alive) continue;
            const float reach = cfg_.wolf_radius + 0.5f * c.radius + extra;
            if ((w.pos - mouth).len2() > reach * reach) continue;
            w.health -= dmg;
            w.pain = 1.0f;
            if (w.health <= 0.0f) {
                w.alive = false;
                ++win_wolves_killed_;
                ++total_wolves_killed_;
            }
            break;
        }
        const float graze_reach = cfg_.grazer_radius + 0.5f * c.radius + extra;
        bool landed = false;
        grazer_hash_.query(mouth, graze_reach + 1.0f, [&](uint32_t idx) {
            Grazer& z = grazers_[idx];
            if (landed || !z.alive || (z.pos - mouth).len2() > graze_reach * graze_reach) return;
            landed = true;
            z.health -= dmg;
            z.pain = 1.0f;
            if (z.health <= 0.0f) {
                z.alive = false;
                z.killed_by_creature = true;
                ++win_grazers_hunted_;
                ++total_grazers_hunted_;
            }
        });
        // Non-kin territorial conflict (v22, off by default): low-kinship
        // biting deals damage + knockback; a kill leaves meat/carcass.
        if (cfg_.creature_combat && !c.ate && !landed) {
            bool hit_rival = false;
            Vec2 kill_pos{};
            bool killed = false;
            creature_hash_.query(mouth, 0.5f * c.radius + extra + 2.0f * cfg_.base_radius, [&](uint32_t idx) {
                if (hit_rival) return;
                Creature& o = creatures_[idx];
                if (!o.alive || o.id == c.id) return;
                if (c.genome.kinship(o.genome) >= cfg_.combat_kinship) return;
                const float r = o.radius + 0.5f * c.radius + extra;
                if ((o.pos - mouth).len2() > r * r) return;
                hit_rival = true;
                o.health -= (cfg_.creature_bite_dps * 0.6f * body_size(c) * mult + torch_dps) * dt;
                o.pain = 1.0f;
                o.torpor = 0.0f;
                const Vec2 push = o.pos - c.pos;
                const float pd = push.len();
                if (pd > 1e-4f) o.pos = clamp_to_world(o.pos + push * (2.5f * dt / pd), o.radius, nullptr);
                ++win_creature_fights_;
                if (o.health <= 0.0f) {
                    o.alive = false;
                    killed = true;
                    kill_pos = o.pos;
                    ++win_creature_kills_;
                }
            });
            if (killed) {
                if (cfg_.objects && cfg_.carcasses) spawn_carcass_obj(kill_pos, 8.0f);
                else drop_meat(kill_pos, 6);
            }
        }
    }

    if (c.act[out::kReproduce] > 0.5f) try_reproduce(c);
}

// ---------------------------------------------------------------------------
// Wolves
// ---------------------------------------------------------------------------

bool World::wolves_active() const { return cfg_.wolves_enabled && day() >= cfg_.wolves_from_day; }

void World::think_wolf(Wolf& w) {
    std::array<float, kWolfInputs> x{};
    const Vec2 fwd = Vec2::from_angle(w.heading);
    const Vec2 left{-fwd.y, fwd.x};
    const float half = cfg_.wolf_fov * 0.5f;
    const float vision = cfg_.wolf_vision * (1.0f - (1.0f - cfg_.wolf_night_vision) * (1.0f - light()) * feature_fade());
    // Prey is creatures and grazers alike. Only creatures count toward the
    // crowd (a mob that can bite back).
    int crowd = 0;
    auto see = [&](Vec2 p, bool is_creature) {
        const Vec2 d = p - w.pos;
        const float d2 = d.len2();
        if (d2 >= vision * vision) return;
        if (is_creature && d2 < 36.0f) ++crowd;
        const float ang = std::atan2(d.dot(left), d.dot(fwd));
        if (std::fabs(ang) >= half) return;
        const int s = std::min(kWolfSectors - 1, static_cast<int>((ang + half) / cfg_.wolf_fov * kWolfSectors));
        float& slot = x[static_cast<size_t>(win::kPreySector0 + s)];
        slot = std::max(slot, 1.0f - std::sqrt(d2) / vision);
    };
    creature_hash_.query(w.pos, vision, [&](uint32_t idx) { see(creatures_[idx].pos, true); });
    grazer_hash_.query(w.pos, vision, [&](uint32_t idx) { see(grazers_[idx].pos, false); });
    x[win::kCrowd] = std::min(1.0f, static_cast<float>(crowd) / 6.0f);

    // Scent: prey within kWolfScentRange in any direction, split by side,
    // nearer prey smelling stronger, so a wolf can track prey it cannot see.
    {
        float sl = 0.0f, sr = 0.0f;
        const float r = kWolfScentRange;
        auto smell = [&](Vec2 p) {
            const Vec2 d = p - w.pos;
            const float dist = std::sqrt(d.len2());
            if (dist >= r || dist < 1e-4f) return;
            const float strength = 1.0f - dist / r;
            const float side = d.dot(left) / dist;   // +1 left, -1 right
            const float ahead = d.dot(fwd) / dist;
            // Prey dead ahead counts on both sides equally; prey behind counts
            // fully on its side so the wolf turns round.
            const float lean = ahead > 0.0f ? side : (side >= 0.0f ? 1.0f : -1.0f);
            sl += strength * std::max(0.0f, lean);
            sr += strength * std::max(0.0f, -lean);
        };
        creature_hash_.query(w.pos, r, [&](uint32_t idx) { smell(creatures_[idx].pos); });
        grazer_hash_.query(w.pos, r, [&](uint32_t idx) { smell(grazers_[idx].pos); });
        x[win::kScentLeft] = std::tanh(0.5f * sl);
        x[win::kScentRight] = std::tanh(0.5f * sr);
    }
    // Wall ahead: distance along the heading to the arena edge.
    {
        const float s = cfg_.world_size;
        float t = 1e9f;
        if (fwd.x > 1e-4f) t = std::min(t, (s - w.pos.x) / fwd.x);
        if (fwd.x < -1e-4f) t = std::min(t, -w.pos.x / fwd.x);
        if (fwd.y > 1e-4f) t = std::min(t, (s - w.pos.y) / fwd.y);
        if (fwd.y < -1e-4f) t = std::min(t, -w.pos.y / fwd.y);
        x[win::kWall] = std::max(0.0f, 1.0f - t / 8.0f);
    }
    // Fire's heat by side (v14), from the flames within 15 units.
    if (fire_n_ && !smoke_src_.empty()) {
        float hl = 0.0f, hr = 0.0f;
        for (const auto& s : smoke_src_) {
            const Vec2 d = s.pos - w.pos;
            const float dist = std::sqrt(d.len2());
            if (dist >= 15.0f) continue;
            const float strength = s.heat * (1.0f - dist / 15.0f);
            const float side = dist > 1e-4f ? d.dot(left) / dist : 0.0f;
            hl += strength * std::max(0.0f, 0.5f * (1.0f + side));
            hr += strength * std::max(0.0f, 0.5f * (1.0f - side));
        }
        x[win::kHeatLeft] = std::tanh(hl);
        x[win::kHeatRight] = std::tanh(hr);
    }
    // Creature calls by side (v17), carried by the same pitch physics and
    // through the same obstacles (v18) the creatures hear with. Calls from
    // behind count fully on their side, so a wolf can turn round toward them.
    {
        float hl = 0.0f, hr = 0.0f;
        for (uint32_t idx : callers_) {
            if (idx >= creatures_.size()) continue;
            const Creature& o = creatures_[idx];
            float dist = 0.0f;
            const float l = heard_loudness_at(call_loud_[idx], call_pitch_[idx], o.pos, w.pos, o.id, 0, &dist);
            if (l <= 0.0f || dist < 1e-4f) continue;
            const Vec2 d = o.pos - w.pos;
            const float side = d.dot(left) / dist, ahead = d.dot(fwd) / dist;
            const float lean = ahead > 0.0f ? side : (side >= 0.0f ? 1.0f : -1.0f);
            hl += l * 0.5f * (1.0f + lean);
            hr += l * 0.5f * (1.0f - lean);
        }
        x[win::kHearLeft] = std::tanh(hl);
        x[win::kHearRight] = std::tanh(hr);
    }
    // Belly and den (v23).
    x[win::kStomach] = w.stomach;
    if (const float sal = w.home[2]; sal > 0.0f) {
        const Vec2 d = Vec2{w.home[0], w.home[1]} - w.pos;
        const float dist = std::sqrt(d.len2());
        float lean = 0.0f;
        if (dist > 0.5f) {
            const float side = d.dot(left) / dist, ahead = d.dot(fwd) / dist;
            lean = ahead > 0.0f ? side : (side >= 0.0f ? 1.0f : -1.0f);
        }
        x[win::kHomeLeft] = sal * 0.5f * (1.0f + lean);
        x[win::kHomeRight] = sal * 0.5f * (1.0f - lean);
        x[win::kHomeNear] = sal / (1.0f + dist / std::max(0.1f, cfg_.wolf_home_near));
    }
    x[win::kEnergy] = w.energy / cfg_.wolf_capacity;
    x[win::kHealth] = w.health / cfg_.wolf_health;
    x[win::kHurt] = w.pain;
    x[win::kSpeed] = w.speed / cfg_.wolf_max_speed;
    x[win::kNoise] = rng_.range(-1.0f, 1.0f);
    x[win::kBias] = 1.0f;
    const auto& raw = w.brain.step(w.genome, x);
    w.act[wout::kThrust] = std::clamp(std::tanh(raw[wout::kThrust]), -0.3f, 1.0f);
    w.act[wout::kTurn] = std::tanh(raw[wout::kTurn]);
    w.act[wout::kBite] = sigmoid(raw[wout::kBite]);
}

void World::act_wolf(Wolf& w, float dt) {
    if (!w.alive) return;  // killed by creatures earlier this tick
    w.heading = wrap_angle(w.heading + w.act[wout::kTurn] * cfg_.wolf_turn_rate * dt);
    // A full belly slows the chase (v23).
    const float target = w.act[wout::kThrust] * cfg_.wolf_max_speed * (in_water(w.pos) ? cfg_.wade_factor : 1.0f) *
                         slope_factor(w.pos, Vec2::from_angle(w.heading)) *
                         (1.0f - cfg_.wolf_full_slow * std::clamp(w.stomach, 0.0f, 1.0f));
    w.speed += (target - w.speed) * std::min(1.0f, 4.0f * dt);
    const Vec2 fwd = Vec2::from_angle(w.heading);
    bool hit = false;
    const Vec2 before = w.pos;
    w.pos = clamp_to_world(w.pos + fwd * (w.speed * dt), cfg_.wolf_radius, &hit);
    if (cfg_.trampling && std::fabs(w.speed) > 0.3f) trample(w.pos, std::fabs(w.speed) * dt * 0.5f);
    if (hit) {
        // Bounce off the wall like a ball (mirror the heading), instead of
        // pushing into it. Without this a wolf could sit in a corner
        // turning on the spot.
        Vec2 f = fwd;
        const float lo = cfg_.wolf_radius, hi = cfg_.world_size - cfg_.wolf_radius;
        if ((w.pos.x <= lo && f.x < 0.0f) || (w.pos.x >= hi && f.x > 0.0f)) f.x = -f.x;
        if ((w.pos.y <= lo && f.y < 0.0f) || (w.pos.y >= hi && f.y > 0.0f)) f.y = -f.y;
        w.heading = std::atan2(f.y, f.x);
        (void)before;
        w.speed *= 0.7f;
    }

    w.bit = false;
    if (w.act[wout::kBite] > 0.5f && w.bite_cooldown_s <= 0.0f) {
        w.bite_cooldown_s = cfg_.wolf_bite_cooldown_s;
        w.energy -= cfg_.wolf_bite_cost;
        const Vec2 mouth = w.pos + fwd * (cfg_.wolf_radius + 0.4f);
        Creature* best = nullptr;
        float best_d2 = 1e9f;
        creature_hash_.query(mouth, 2.5f, [&](uint32_t idx) {
            Creature& c = creatures_[idx];
            if (!c.alive) return;
            const float reach = 0.5f + c.radius;
            const float d2 = (c.pos - mouth).len2();
            if (d2 < reach * reach && d2 < best_d2) { best_d2 = d2; best = &c; }
        });
        Grazer* best_z = nullptr;
        grazer_hash_.query(mouth, 2.5f, [&](uint32_t idx) {
            Grazer& z = grazers_[idx];
            if (!z.alive) return;
            const float reach = 0.5f + cfg_.grazer_radius;
            const float d2 = (z.pos - mouth).len2();
            if (d2 < reach * reach && d2 < best_d2) { best_d2 = d2; best_z = &z; best = nullptr; }
        });
        if (best_z) {
            w.bit = true;
            best_z->health -= cfg_.wolf_bite_damage;
            best_z->pain = 1.0f;
            if (best_z->health <= 0.0f) {
                best_z->alive = false;
                drop_pelt(best_z->pos);  // what the wolves leave of it (v20)
                w.energy = std::min(cfg_.wolf_capacity, w.energy + cfg_.grazer_kill_energy);
                wolf_ate(w, cfg_.grazer_kill_energy);
                ++w.kills;
                ++win_grazers_caught_;
                ++total_grazers_caught_;
            }
        }
        if (best) {
            w.bit = true;
            best->health -= cfg_.wolf_bite_damage;
            best->pain = 1.0f;
            if (best->health <= 0.0f) {
                best->alive = false;
                best->killed_by_wolf = true;
                const float meal = cfg_.wolf_kill_energy * body_size(*best) * body_size(*best);
                w.energy = std::min(cfg_.wolf_capacity, w.energy + meal);
                wolf_ate(w, meal);
                ++w.kills;
                ++win_wolf_kills_;
                ++total_wolf_kills_;
            }
        }
    }

    // Reproduce when well fed: asexual, with the gentler wolf mutation.
    const float day_s = cfg_.seconds_per_day;
    if (w.energy >= cfg_.wolf_repro_energy && w.age_s >= cfg_.wolf_maturity_days * day_s && w.repro_cooldown_s <= 0.0f &&
        static_cast<int>(wolves_.size() + wolf_births_.size()) < cfg_.max_wolves &&
        // Guardrail: at most one wolf per 12 creatures, so a wolf boom cannot
        // wipe out prey that now breed slowly.
        (wolves_.size() + wolf_births_.size() + 1) * 12 <= creatures_.size() + grazers_.size()) {
        w.energy -= cfg_.wolf_child_energy;
        w.repro_cooldown_s = cfg_.wolf_repro_cooldown_days * day_s;
        ++w.children;
        Wolf pup;
        pup.id = next_id_++;
        pup.parent_id = w.id;
        pup.generation = w.generation + 1;
        pup.genome = w.genome.mutated(rng_, cfg_);
        pup.pos = clamp_to_world(w.pos - fwd * (2.0f * cfg_.wolf_radius), cfg_.wolf_radius, nullptr);
        pup.heading = rng_.range(-kPi, kPi);
        pup.energy = cfg_.wolf_child_energy * 0.9f;
        pup.health = cfg_.wolf_health;
        // A pup's den is where it was born (v23).
        pup.home = {pup.pos.x, pup.pos.y, cfg_.wolf_birth_salience};
        wolf_births_.push_back(pup);
    }
}

// A kill fills the belly and pulls the den toward the kill site (v23), with
// the same weighted move as a creature's remembered places.
void World::wolf_ate(Wolf& w, float energy) {
    w.stomach = std::min(1.0f, w.stomach + energy / std::max(1.0f, cfg_.wolf_stomach_size));
    const float sal = w.home[2], s = cfg_.wolf_kill_salience;
    const float k = sal <= 0.0f ? 1.0f : s / (sal + s);
    w.home[0] += (w.pos.x - w.home[0]) * k;
    w.home[1] += (w.pos.y - w.home[1]) * k;
    w.home[2] = std::max(sal, s);
}

void World::feed_wolf(uint64_t id, float energy) {
    for (auto& w : wolves_)
        if (w.id == id) wolf_ate(w, energy);
}

void World::metabolize_wolf(Wolf& w, float dt) {
    if (!w.alive) return;
    // Running on a full belly costs more (v23); the belly empties as it digests.
    const float full = std::clamp(w.stomach, 0.0f, 1.0f);
    w.energy -= (cfg_.wolf_metabolism + cfg_.wolf_move_cost * (1.0f + cfg_.wolf_full_burn * full) * std::fabs(w.act[wout::kThrust])) * dt;
    w.stomach = std::max(0.0f, w.stomach - dt / std::max(1.0f, cfg_.wolf_digest_s));
    if (w.home[2] > 0.0f) {
        w.home[2] *= std::exp(-dt / std::max(1.0f, cfg_.wolf_home_fade_days * cfg_.seconds_per_day));
        if (w.home[2] < 0.02f) w.home = {0.0f, 0.0f, 0.0f};
    }
    w.health = std::min(cfg_.wolf_health, w.health + cfg_.wolf_regen * dt);
    if (fire_n_) {  // flames burn wolves too
        const float f = flames_at(w.pos, cfg_.wolf_radius);
        if (f > 0.15f) { w.health -= cfg_.burn_dps * f * dt; w.pain = 1.0f; }
        if (w.health <= 0.0f) w.alive = false;
    }
    w.age_s += dt;
    w.pain = std::max(0.0f, w.pain - 2.0f * dt);
    // A wolf that is being bitten flinches: it bites at half the rate. This
    // gives a creature that bites back a direct payoff (it lives longer and
    // may get away), not only the group.
    w.bite_cooldown_s = std::max(0.0f, w.bite_cooldown_s - (w.pain > 0.5f ? 0.5f : 1.0f) * dt);
    w.repro_cooldown_s = std::max(0.0f, w.repro_cooldown_s - dt);
    if (w.energy <= 0.0f || w.age_s > cfg_.wolf_lifespan_days * cfg_.seconds_per_day) w.alive = false;
}

void World::consider_wolf_hall_of_fame(const Wolf& w) {
    if (cfg_.wolf_hall_of_fame_size <= 0) return;
    // Hunting success, not just survival: a wolf that never kills is not a
    // good parent for the next wave.
    const float score = 10.0f * static_cast<float>(w.kills) + 20.0f * static_cast<float>(w.children) +
                        0.1f * w.age_s / cfg_.seconds_per_day;
    if (static_cast<int>(wolf_hall_of_fame_.size()) < cfg_.wolf_hall_of_fame_size) {
        wolf_hall_of_fame_.push_back({score, w.generation, w.genome});
        return;
    }
    auto worst = std::min_element(wolf_hall_of_fame_.begin(), wolf_hall_of_fame_.end(),
                                  [](const auto& a, const auto& b) { return a.score < b.score; });
    if (score > worst->score) *worst = {score, w.generation, w.genome};
}

void World::reseed_wolves(float dt) {
    // The wolf floor follows the same guardrail as wolf births: no more than
    // one wolf per 12 prey. Without it, a few surviving creatures in a world
    // that allows extinction were hunted down by wolves that kept arriving.
    const int floor = std::min(cfg_.min_wolves, static_cast<int>((creatures_.size() + grazers_.size()) / 12));
    // v23: at most one wolf from the edge per wolf_reseed_interval_s, so a
    // small band of creatures gets real breathing room between arrivals.
    wolf_reseed_timer_ = std::max(0.0f, wolf_reseed_timer_ - dt);
    if (!wolves_active() || static_cast<int>(wolves_.size()) >= floor || wolf_reseed_timer_ > 0.0f) return;
    wolf_reseed_timer_ = cfg_.wolf_reseed_interval_s;
    ++win_wolf_reseeds_;
    WolfGenome g;
    uint32_t gen = 0;
    if (!wolf_hall_of_fame_.empty() && rng_.chance(0.8f)) {
        const auto& e = wolf_hall_of_fame_[static_cast<size_t>(rng_.below(static_cast<int>(wolf_hall_of_fame_.size())))];
        g = e.genome.mutated(rng_, cfg_);
        gen = e.generation + 1;
    } else {
        g = WolfGenome::instinct(rng_);
    }
    // Wolves come in from the edge of the arena.
    const float s = cfg_.world_size, t = rng_.range(0.0f, s);
    Vec2 p;
    switch (rng_.below(4)) {
        case 0: p = {t, 1.5f}; break;
        case 1: p = {t, s - 1.5f}; break;
        case 2: p = {1.5f, t}; break;
        default: p = {s - 1.5f, t}; break;
    }
    const Vec2 centre{s * 0.5f, s * 0.5f};
    const Vec2 d = centre - p;
    add_wolf(g, p, std::atan2(d.y, d.x), gen);
}

// A dead wolf leaves meat: a pile of food pellets that rots in about half a
// day. Whoever killed it is standing right there, so fighting back pays the
// fighters, not just the group.
void World::spawn_carcass_obj(Vec2 at, float servings) {
    if (!cfg_.objects) return;
    add_object(obj::kCarcass, at);
    objects_.back().plant[0] = servings;
}

void World::drop_carcass(Vec2 at) {
    constexpr int kMeatPellets = 20;
    const float food_life = cfg_.food_lifetime_days * cfg_.seconds_per_day;
    const float rot_after = 0.5f * cfg_.seconds_per_day;
    for (int i = 0; i < kMeatPellets; ++i) {
        const float a = rng_.range(-kPi, kPi), r = 2.0f * std::sqrt(rng_.uniform());
        Food f;
        f.pos = clamp_to_world(at + Vec2::from_angle(a) * r, 0.2f, nullptr);
        f.age_s = std::max(0.0f, food_life - rot_after);
        f.kind = 1;
        food_.push_back(f);
    }
}

// Early in a new world, breeding needs less energy (half full, rising to
// the full requirement over the curriculum), so the first lucky foragers can
// found families before the slow, well-fed breeding of a settled world.
// ---------------------------------------------------------------------------
// Childhood (v15)
// ---------------------------------------------------------------------------

float World::growth(const Creature& c) const {
    const float mat = cfg_.maturity_days * cfg_.seconds_per_day;
    if (c.parent_id == 0 || mat <= 0.0f || cfg_.juvenile_size >= 1.0f) return 1.0f;
    // Childhood fades in over the curriculum, like the seasons: a new world's
    // first random brains have children born nearly grown.
    return 1.0f - (1.0f - std::clamp(c.age_s / mat, 0.0f, 1.0f)) * curriculum();
}

float World::body_size(const Creature& c) const {
    const float gr = growth(c);
    if (gr >= 1.0f) return c.genome.size;
    return c.genome.size * (cfg_.juvenile_size + (1.0f - cfg_.juvenile_size) * gr);
}

// A growing body: radius and health scale with its size, its energy store
// with the square root of its mass (so a newborn can still hold its parent's gift).
void World::grow(Creature& c) {
    const float g = c.genome.size, bs = body_size(c), s = bs / g;
    c.radius = cfg_.base_radius * bs;
    c.capacity = cfg_.energy_capacity * g * g * s;
    // Health grows with the body (a healthy child stays healthy; growing is
    // not an injury to be healed at the energy cost of regrowth).
    const float max_health = cfg_.health_capacity * bs * bs;
    c.health = c.max_health > 0.0f ? std::min(max_health, c.health * max_health / c.max_health) : max_health;
    c.max_health = max_health;
}

// Suckling and feeding: a biting mouth against a relative's body. A child
// draws from a still, well-fed adult; a well-fed adult feeds a hungry child.
// Energy moves from one body to the other, with some lost on the way.
void World::nurse(Creature& c, const Vec2& fwd, float dt) {
    if (cfg_.nurse_rate <= 0.0f || c.act[out::kBite] <= 0.5f) return;
    const Vec2 mouth = c.pos + fwd * (c.radius + 0.3f);
    Creature* other = nullptr;
    float best = 1e30f;
    creature_hash_.query(mouth, 2.0f * cfg_.base_radius + 0.5f, [&](uint32_t idx) {
        Creature& o = creatures_[idx];
        if (o.id == c.id || !o.alive) return;
        const float d2 = (o.pos - mouth).len2(), r = o.radius + 0.3f;
        if (d2 < r * r && d2 < best) { best = d2; other = &o; }
    });
    if (!other) return;
    const float gc = growth(c), go = growth(*other);
    Creature* giver = nullptr;
    Creature* taker = nullptr;
    if (gc < 1.0f && go >= 1.0f && other->speed < 1.0f) { giver = other; taker = &c; }        // suckling
    else if (gc >= 1.0f && go < 1.0f && other->energy < 0.8f * other->capacity) { giver = &c; taker = other; }  // feeding
    if (!giver || c.genome.kinship(other->genome) < cfg_.nurse_kinship) return;
    const float eff = std::max(0.01f, cfg_.nurse_efficiency);
    const float amt = std::min({cfg_.nurse_rate * dt, giver->energy - cfg_.nurse_keep * giver->capacity,
                                (taker->capacity - taker->energy) / eff});
    if (amt <= 0.0f) return;
    giver->energy -= amt;
    taker->energy += amt * eff;
    win_nursed_ += amt * eff;
    taker->brain.feel(amt * eff / taker->capacity);
}

float World::species_margin(uint32_t id) const {
    if (cfg_.species_protect_margin <= 0.0f || cfg_.species_protect_days <= 0.0f) return 0.0f;
    for (const auto& s : species_) {
        if (s.id != id) continue;
        // Founding species (the world's first census) are not newborn lineages.
        if (s.born_day <= 0.0f || static_cast<int>(s.members) > cfg_.species_protect_members) return 0.0f;
        const float age = day() - s.born_day;
        if (age >= cfg_.species_protect_days) return 0.0f;
        return cfg_.species_protect_margin * (1.0f - age / cfg_.species_protect_days);
    }
    return 0.0f;
}

bool World::ready_to_breed(const Creature& c) const {
    const float need = std::min(cfg_.repro_energy_fraction,
                                0.5f + (cfg_.repro_energy_fraction - 0.5f) * curriculum());
    return c.alive && c.age_s >= cfg_.maturity_days * cfg_.seconds_per_day && c.repro_cooldown_s <= 0.0f &&
           c.energy >= need * c.capacity;
}

// Partners pay half the cost, so they need to be less well fed.
bool World::can_mate(const Creature& c) const {
    return c.alive && c.age_s >= cfg_.maturity_days * cfg_.seconds_per_day && c.repro_cooldown_s <= 0.0f &&
           c.energy >= cfg_.mate_energy_fraction * c.capacity;
}

// A partner: touching, also wanting to breed this tick, and ready. The
// closest one wins.
Creature* World::find_mate(const Creature& c) {
    Creature* best = nullptr;
    float best_d2 = 1e30f;
    const float max_r = cfg_.base_radius * 2.0f;
    creature_hash_.query(c.pos, c.radius + max_r + cfg_.mate_reach + 1.0f, [&](uint32_t idx) {
        Creature& o = creatures_[idx];
        if (o.id == c.id || o.act[out::kReproduce] <= 0.5f || !can_mate(o)) return;
        const float reach = c.radius + o.radius + cfg_.mate_reach;
        const float d2 = (o.pos - c.pos).len2();
        if (d2 < reach * reach && d2 < best_d2) { best_d2 = d2; best = &o; }
    });
    return best;
}

void World::try_reproduce(Creature& c) {
    if (static_cast<int>(creatures_.size() + births_.size()) >= cfg_.max_creatures) return;

    Creature* mate = (cfg_.sexual && cfg_.heredity && can_mate(c)) ? find_mate(c) : nullptr;
    if (!mate && !ready_to_breed(c)) return;
    float gift = 0.0f;
    if (mate) {
        // Each parent pays half the usual share.
        const float g1 = c.energy * cfg_.child_energy_share * 0.5f, g2 = mate->energy * cfg_.child_energy_share * 0.5f;
        c.energy -= g1;
        mate->energy -= g2;
        mate->brain.feel(cfg_.learn_birth_reward);
        gift = g1 + g2;
        mate->repro_cooldown_s = cfg_.repro_cooldown_s;
        ++mate->children;
        ++mate->mates;
        ++c.mates;
        ++win_two_parent_births_;
    } else {
        gift = c.energy * cfg_.child_energy_share;
        c.energy -= gift;
    }
    c.brain.feel(cfg_.learn_birth_reward);
    c.repro_cooldown_s = cfg_.repro_cooldown_s;
    ++c.children;

    Genome child_genome = !cfg_.heredity ? Genome::random(rng_, cfg_, next_node_id_)
                          : mate        ? Genome::cross(c.genome, mate->genome, rng_, cfg_.cross_keep_disjoint).mutated(rng_, cfg_, next_node_id_)
                                        : c.genome.mutated(rng_, cfg_, next_node_id_);
    Creature child;
    child.id = next_id_++;
    child.parent_id = c.id;
    child.parent2_id = mate ? mate->id : 0;
    child.generation = (mate ? std::max(c.generation, mate->generation) : c.generation) + 1;
    child.genome = child_genome;
    grow(child);  // born small (v15)
    child.health = child.max_health;
    // What does not fit in the small body's energy store is laid down as fat.
    const float given = gift * cfg_.repro_efficiency;
    child.energy = std::min(child.capacity, given);
    child.fat = std::min(cfg_.fat_share * child.capacity, given - child.energy);
    const Vec2 back = Vec2::from_angle(c.heading) * -(c.radius + child.radius);
    child.pos = clamp_to_world(c.pos + back + Vec2{rng_.range(-0.3f, 0.3f), rng_.range(-0.3f, 0.3f)},
                               child.radius, nullptr);
    child.heading = rng_.range(-kPi, kPi);
    child.species = c.species;
    child.family = c.family;
    child.hydration = std::max(0.5f, c.hydration);
    child.body_temp = c.body_temp;
    // A newborn remembers where it was born as home (v21): not the parent's
    // memories, just the spot.
    if (cfg_.place_memory) {
        child.place[3 * place::kHome] = child.pos.x;
        child.place[3 * place::kHome + 1] = child.pos.y;
        child.place[3 * place::kHome + 2] = cfg_.place_birth_salience;
    }
    child.genome = std::move(child_genome);
    births_.push_back(std::move(child));
    ++win_births_;
    ++total_births_;
}

void World::resolve_collisions() {
    creature_hash_.build(creatures_.size(), [&](size_t i) { return creatures_[i].pos; });
    const float max_r = cfg_.base_radius * 2.0f;  // size gene is capped at 2
    for (size_t i = 0; i < creatures_.size(); ++i) {
        Creature& a = creatures_[i];
        creature_hash_.query(a.pos, a.radius + max_r, [&](uint32_t j) {
            if (j <= i) return;
            Creature& b = creatures_[j];
            const Vec2 d = b.pos - a.pos;
            const float min_d = a.radius + b.radius;
            const float d2 = d.len2();
            if (d2 >= min_d * min_d) return;
            const float dist = std::sqrt(d2);
            const Vec2 n = dist > 1e-6f ? d * (1.0f / dist) : Vec2{1.0f, 0.0f};
            const float push = (min_d - dist) * 0.5f;
            // Heavier bodies get pushed less.
            const float ma = body_size(a) * body_size(a), mb = body_size(b) * body_size(b);
            const float wa = mb / (ma + mb), wb = ma / (ma + mb);
            a.pos = clamp_to_world(a.pos - n * (2.0f * push * wa), a.radius, nullptr);
            b.pos = clamp_to_world(b.pos + n * (2.0f * push * wb), b.radius, nullptr);
            a.bumped = b.bumped = true;
        });
    }
    // Wolves are solid too: they shove creatures aside (a wolf counts as a
    // heavy body) and each other.
    for (size_t i = 0; i < wolves_.size(); ++i) {
        Wolf& w = wolves_[i];
        creature_hash_.query(w.pos, cfg_.wolf_radius + max_r, [&](uint32_t j) {
            Creature& c = creatures_[j];
            const Vec2 d = c.pos - w.pos;
            const float min_d = cfg_.wolf_radius + c.radius;
            const float d2 = d.len2();
            if (d2 >= min_d * min_d) return;
            const float dist = std::sqrt(d2);
            const Vec2 n = dist > 1e-6f ? d * (1.0f / dist) : Vec2{1.0f, 0.0f};
            const float overlap = min_d - dist;
            const float mc = body_size(c) * body_size(c), mw = 2.0f;
            w.pos = clamp_to_world(w.pos - n * (overlap * mc / (mc + mw)), cfg_.wolf_radius, nullptr);
            c.pos = clamp_to_world(c.pos + n * (overlap * mw / (mc + mw)), c.radius, nullptr);
            c.bumped = true;
        });
        for (size_t j = i + 1; j < wolves_.size(); ++j) {
            Wolf& o = wolves_[j];
            const Vec2 d = o.pos - w.pos;
            const float min_d = 2.0f * cfg_.wolf_radius;
            const float d2 = d.len2();
            if (d2 >= min_d * min_d) continue;
            const float dist = std::sqrt(d2);
            const Vec2 n = dist > 1e-6f ? d * (1.0f / dist) : Vec2{1.0f, 0.0f};
            const float push = (min_d - dist) * 0.5f;
            w.pos = clamp_to_world(w.pos - n * push, cfg_.wolf_radius, nullptr);
            o.pos = clamp_to_world(o.pos + n * push, cfg_.wolf_radius, nullptr);
        }
    }
    bodies_meet_solids();
}

void World::metabolize(Creature& c, float dt) {
    const Genome& g = c.genome;
    const bool resting = c.act[out::kRest] > 0.5f;
    // Winter torpor / deep rest (v22): sustained rest while sheltered, warmed
    // by fire, or wrapped in insulation drops metabolic burn sharply.
    const bool sheltered_rest = cfg_.torpor && resting && c.pain <= 0.3f &&
                                (c.enclosure >= 0.35f || c.fire_heat >= 0.15f || worn_insulation(c) >= 0.35f);
    if (sheltered_rest) c.torpor = std::min(1.0f, c.torpor + dt / std::max(1.0f, cfg_.torpor_ramp_s));
    else c.torpor = c.pain > 0.3f ? 0.0f : std::max(0.0f, c.torpor - dt / 5.0f);
    const float bs = body_size(c);
    const float rest_mult = resting ? (cfg_.rest_factor + (cfg_.torpor_factor - cfg_.rest_factor) * c.torpor) : 1.0f;
    float cost = cfg_.base_metabolism * std::pow(bs, 1.5f) * rest_mult;
    if (cfg_.seasons && !cfg_.temperature) {
        // Winter cold raises the cost of just being alive; a hard winter
        // bites twice as hard.
        const float cold = chill() * cfg_.winter_cold * curriculum() * (year_event_ == 2 ? 2.0f : 1.0f);
        cost *= 1.0f + cold;
    }
    cost += cfg_.neuron_cost * static_cast<float>(g.hidden) + cfg_.synapse_cost * static_cast<float>(g.n_links);
    cost += vision_upkeep(g);
    cost += cfg_.move_cost * std::fabs(c.act[out::kThrust]) * g.speed * g.speed * bs;
    // Biting's effort eases in over the curriculum (v15): a new world's random
    // brains chomp at nothing much of the time, and the full price starved them.
    if (c.act[out::kBite] > 0.5f) cost += cfg_.bite_cost * (0.2f + 0.8f * curriculum());
    if (c.act[out::kSignal] > 0.5f) cost += cfg_.call_cost * c.act[out::kSignal] * cfg_.call_cost_factor(c.act[out::kPitch]);
    if (c.health < c.max_health && c.hydration > 0.0f) {  // no healing while parched
        const float regen = std::min(c.max_health - c.health, cfg_.health_regen * (resting ? 2.0f : 1.0f) * dt);
        c.health += regen;
        c.energy -= regen * cfg_.regen_energy_cost;
    }
    c.pain = std::max(0.0f, c.pain - 2.0f * dt);
    // A young species burns a little less while it finds its feet.
    if (const float m = species_margin(c.species); m > 0.0f) cost *= 1.0f - m;
    c.energy -= cost * dt;
    body_upkeep(c, dt);
    if (cfg_.place_memory) update_place(c, dt);
    c.age_s += dt;
    if (c.parent_id != 0 && c.age_s <= cfg_.maturity_days * cfg_.seconds_per_day + dt) grow(c);
    c.repro_cooldown_s = std::max(0.0f, c.repro_cooldown_s - dt);
    if (c.energy <= 0.0f || c.health <= 0.0f || c.age_s > cfg_.lifespan_days * cfg_.seconds_per_day) c.alive = false;
}

// ---------------------------------------------------------------------------
// Hall of fame and reseeding
// ---------------------------------------------------------------------------

void World::consider_hall_of_fame(const Creature& c) {
    if (!cfg_.heredity || cfg_.hall_of_fame_size <= 0) return;
    const float score = static_cast<float>(c.food_eaten) + 20.0f * static_cast<float>(c.children);
    if (static_cast<int>(hall_of_fame_.size()) < cfg_.hall_of_fame_size) {
        hall_of_fame_.push_back({score, c.generation, c.genome});
        return;
    }
    auto worst = std::min_element(hall_of_fame_.begin(), hall_of_fame_.end(),
                                  [](const auto& a, const auto& b) { return a.score < b.score; });
    if (score > worst->score) *worst = {score, c.generation, c.genome};
}

void World::reseed_if_needed() {
    if (!cfg_.reseed || static_cast<int>(creatures_.size()) >= cfg_.min_creatures) return;
    // At most one per tick, so a crash refills gently.
    Genome g;
    uint32_t gen = 0;
    if (cfg_.heredity && !hall_of_fame_.empty() && rng_.chance(0.85f)) {
        const auto& e = hall_of_fame_[static_cast<size_t>(rng_.below(static_cast<int>(hall_of_fame_.size())))];
        g = e.genome.mutated(rng_, cfg_, next_node_id_);
        gen = e.generation + 1;
    } else {
        g = Genome::random(rng_, cfg_, next_node_id_);
    }
    const float s = cfg_.world_size;
    add_creature(g, {rng_.range(2.0f, s - 2.0f), rng_.range(2.0f, s - 2.0f)}, rng_.range(-kPi, kPi), 0.6f, gen);
    ++win_reseeds_;
    ++total_reseeds_;
}

// ---------------------------------------------------------------------------
// Stats and hashing
// ---------------------------------------------------------------------------

void World::record_stats() {
    // Stats only look: nothing moves while they are taken, so shelter can
    // share one set of wedged flags.
    struct Window {
        World& w;
        explicit Window(World& world) : w(world) { w.wedged_window_ = true; w.wedged_ok_ = false; }
        ~Window() { w.wedged_window_ = false; }
    } window(*this);
    StatsSample s;
    s.tick = tick_;
    s.day = day();
    s.population = static_cast<int>(creatures_.size());
    s.food = static_cast<int>(food_.size());
    s.births = win_births_;
    s.grazers = static_cast<int>(grazers_.size());
    s.grazers_caught = win_grazers_caught_;
    s.grazers_hunted = win_grazers_hunted_;
    win_grazers_caught_ = win_grazers_hunted_ = 0;
    s.food_rate = food_rate();
    s.light = light();
    s.thirst_deaths = win_thirst_deaths_;
    s.throws = win_throws_;
    s.stone_hits = win_stone_hits_;
    s.meat_eaten = win_meat_eaten_;
    win_thirst_deaths_ = win_throws_ = win_stone_hits_ = win_meat_eaten_ = 0;
    s.sprouted = win_sprouted_;
    win_sprouted_ = 0;
    s.trees_died = win_trees_died_;
    win_trees_died_ = 0;
    s.drops = win_drops_;
    s.cold_deaths = win_cold_deaths_;
    win_drops_ = win_cold_deaths_ = 0;
    // Childhood (v15).
    s.juvenile_deaths = win_juvenile_deaths_;
    s.nursed = win_nursed_;
    win_juvenile_deaths_ = 0;
    win_nursed_ = 0.0f;
    {
        int juv = 0, huddled = 0;
        for (const auto& c : creatures_) {
            if (growth(c) >= 1.0f) continue;
            ++juv;
            bool kin = false;
            for (const auto& o : creatures_) {
                if (o.id == c.id) continue;
                const float r = c.radius + o.radius + 0.3f;
                if ((o.pos - c.pos).len2() < r * r && c.genome.kinship(o.genome) >= cfg_.nurse_kinship) { kin = true; break; }
            }
            if (kin) ++huddled;
        }
        s.juveniles = juv;
        s.juvenile_huddle_share = juv ? static_cast<float>(huddled) / static_cast<float>(juv) : -1.0f;
        int young = 0;
        for (const auto& sp : species_) young += species_margin(sp.id) > 0.0f ? 1 : 0;
        s.young_species = young;
    }
    if (cfg_.shelter) {
        // Shelter of creatures feeling the cold, against the shelter found at
        // fixed scattered spots (what chance alone would give).
        double sh = 0.0, ft = 0.0;
        int cold = 0;
        for (const auto& c : creatures_) {
            ft += c.felt_temp;
            if (ambient_temp(c.pos) < -0.2f) { ++cold; sh += 0.5 * (c.windbreak + c.enclosure); }
        }
        s.cold_creatures = cold;
        s.shelter = cold ? static_cast<float>(sh / cold) : 0.0f;
        if (!creatures_.empty()) s.mean_felt_temp = static_cast<float>(ft / static_cast<double>(creatures_.size()));
        double base = 0.0;
        int n = 0;
        for (int i = 1; i <= 64; ++i) {
            // Halton (2, 3) points: evenly scattered, no random numbers used.
            auto halton = [](int k, int b) { float f = 1.0f, r = 0.0f; while (k > 0) { f /= static_cast<float>(b); r += f * static_cast<float>(k % b); k /= b; } return r; };
            const Vec2 p{halton(i, 2) * cfg_.world_size, halton(i, 3) * cfg_.world_size};
            if (in_water(p)) continue;
            const ShelterHere h = shelter_at(p);
            base += 0.5 * (h.windbreak + h.enclosure);
            ++n;
        }
        s.shelter_baseline = n ? static_cast<float>(base / n) : 0.0f;
    }
    s.trees = static_cast<int>(trees_.size());
    s.wind = wind_strength_;
    // Fire and seeds (v14).
    s.cells_ignited = win_cells_ignited_;
    s.lightning_fires = win_lightning_fires_;
    s.spark_fires = win_spark_fires_;
    s.sparks = win_sparks_;
    s.burn_deaths = win_burn_deaths_;
    s.cooked_eaten = win_cooked_eaten_;
    s.seeds_carried = win_seeds_carried_;
    s.nuts_roasted = win_nuts_roasted_;
    win_cells_ignited_ = win_lightning_fires_ = win_spark_fires_ = win_sparks_ = 0;
    win_burn_deaths_ = win_cooked_eaten_ = win_seeds_carried_ = win_nuts_roasted_ = 0;
    s.near_fire_cold_share = -1.0f;
    if (fire_n_) {
        double fu = 0.0;
        for (size_t i = 0; i < flame_.size(); ++i) { s.burning_cells += flame_[i] > 0.0f; fu += fuel_[i]; }
        s.mean_fuel = static_cast<float>(fu / static_cast<double>(flame_.size()));
        int near = 0, cold = 0, cold_near = 0;
        for (const auto& c : creatures_) {
            const bool warm = c.fire_heat > 0.05f;
            near += warm;
            if (ambient_temp(c.pos) < -0.2f) { ++cold; cold_near += warm; }
            if (c.held != 0)
                for (const auto& o : objects_)
                    if (o.id == c.held) { s.torches += o.fuel_s > 0.0f && o.heat >= 0.6f; break; }
        }
        if (!creatures_.empty()) s.near_fire_share = static_cast<float>(near) / static_cast<float>(creatures_.size());
        if (cold) s.near_fire_cold_share = static_cast<float>(cold_near) / static_cast<float>(cold);
    }
    {
        double cal = 0.0, hardy = 0.0;
        int n = 0;
        for (const auto& t : trees_) {
            hardy += t.plant[plant::kHardiness];
            if (t.kind == tree::kFruitTree) { cal += t.plant[plant::kCalories]; ++n; }
        }
        s.fruit_trees = n;
        s.mean_fruit_calories = n ? static_cast<float>(cal / n) : 0.0f;
        s.mean_tree_hardiness = trees_.empty() ? 0.0f : static_cast<float>(hardy / static_cast<double>(trees_.size()));
    }
    if (soil_n_) {
        double m = 0, f = 0;
        for (size_t i = 0; i < moisture_.size(); ++i) { m += moisture_[i]; f += fertility_[i]; }
        s.mean_moisture = static_cast<float>(m / static_cast<double>(moisture_.size()));
        s.mean_fertility = static_cast<float>(f / static_cast<double>(fertility_.size()));
    }
    {
        double h = 0;
        int n = 0;
        for (const auto& t : trees_)
            if (t.kind == tree::kNutTree) { h += t.plant[plant::kHardness]; ++n; }
        s.mean_nut_hardness = n ? static_cast<float>(h / n) : 0.0f;
    }
    s.nuts_cracked = win_nuts_cracked_;
    s.nuts_smashed = win_nuts_smashed_;
    s.fruit_knocked = win_fruit_knocked_;
    win_nuts_cracked_ = win_nuts_smashed_ = win_fruit_knocked_ = 0;
    for (const auto& sp : species_) s.species += sp.members >= 2;
    for (const auto& c : creatures_)
        if (c.family >= 1 && c.family <= 4) ++s.family_pop[c.family - 1u];
    if (!creatures_.empty()) {
        double hy = 0, bt = 0, ft = 0, co = 0, di = 0, pl = 0, le = 0;
        for (const auto& c : creatures_) {
            hy += c.hydration;
            bt += c.body_temp;
            ft += c.fat / std::max(1.0f, cfg_.fat_share * c.capacity);
            co += c.genome.coat;
            di += c.genome.diet;
            pl += c.genome.plasticity;
            le += c.brain.learned_amount(c.genome);
            s.holding += c.held != 0;
        }
        const double n = static_cast<double>(creatures_.size());
        s.mean_hydration = static_cast<float>(hy / n);
        s.mean_body_temp = static_cast<float>(bt / n);
        s.mean_fat = static_cast<float>(ft / n);
        s.mean_coat = static_cast<float>(co / n);
        s.mean_diet = static_cast<float>(di / n);
        s.mean_plasticity = static_cast<float>(pl / n);
        s.mean_learned = static_cast<float>(100.0 * le / n);
    }
    s.warmth = warmth();
    s.year_event = year_event_;
    s.two_parent_share = win_births_ ? static_cast<float>(win_two_parent_births_) / static_cast<float>(win_births_) : 0.0f;
    s.deaths = win_deaths_;
    s.reseeds = win_reseeds_;
    if (win_creature_ticks_ > 0) {
        const double minutes = static_cast<double>(win_creature_ticks_) / (cfg_.ticks_per_second * 60.0);
        s.food_per_creature_min = static_cast<float>(static_cast<double>(win_eaten_) / minutes);
    }
    if (!creatures_.empty()) {
        double gen = 0, hid = 0, size = 0, spd = 0, vis = 0, en = 0, links = 0, max_links = 0;
        for (const auto& c : creatures_) {
            gen += c.generation;
            hid += c.genome.hidden;
            links += c.genome.n_links;
            max_links = std::max(max_links, static_cast<double>(c.genome.n_links));
            size += c.genome.size;
            spd += c.genome.speed;
            vis += c.genome.vision;
            en += c.energy / c.capacity;
            s.max_generation = std::max(s.max_generation, c.generation);
        }
        const double n = static_cast<double>(creatures_.size());
        s.mean_generation = static_cast<float>(gen / n);
        s.mean_hidden = static_cast<float>(hid / n);
        s.mean_links = static_cast<float>(links / n);
        double intent = 0.0, replayed = 0.0, lived = 0.0, cur = 0.0;
        for (const auto& c : creatures_) {
            for (float v : c.brain.z) intent += std::fabs(v);
            replayed += c.brain.replays;
            lived += c.age_s / cfg_.seconds_per_day;
            cur += c.brain.curious;
        }
        s.mean_intent = static_cast<float>(intent / (n * kIntents));
        s.replays_per_day = lived > 0.0 ? static_cast<float>(replayed / lived) : 0.0f;
        s.curiosity = static_cast<float>(1000.0 * cur / n);
        s.max_links = static_cast<float>(max_links);
        s.mean_size = static_cast<float>(size / n);
        s.mean_speed = static_cast<float>(spd / n);
        s.mean_vision = static_cast<float>(vis / n);
        s.mean_energy_frac = static_cast<float>(en / n);
        double fov = 0, mem = 0, slow = 0, neurons = 0;
        for (const auto& c : creatures_) {
            fov += c.genome.fov;
            double cm = 0;
            for (int j = 0; j < c.genome.hidden; ++j) {
                const float m = c.genome.memory_s(j, cfg_.ticks_per_second);
                cm += m;
                slow += m > 1.0f;
            }
            mem += c.genome.hidden > 0 ? cm / c.genome.hidden : 0.0;
            neurons += c.genome.hidden;
        }
        s.mean_fov = static_cast<float>(fov / n);
        s.mean_memory_s = static_cast<float>(mem / n);
        s.slow_neuron_share = neurons > 0 ? static_cast<float>(slow / neurons) : 0.0f;
    }
    s.wolves = static_cast<int>(wolves_.size());
    s.wolf_kills = win_wolf_kills_;
    s.wolves_killed = win_wolves_killed_;
    if (!wolves_.empty()) {
        double g = 0;
        for (const auto& w : wolves_) g += w.generation;
        s.wolf_mean_generation = static_cast<float>(g / static_cast<double>(wolves_.size()));
        double belly = 0.0;
        int dens = 0, near = 0;
        for (const auto& w : wolves_) {
            belly += w.stomach;
            if (w.home[2] <= 0.0f) continue;
            ++dens;
            near += (Vec2{w.home[0], w.home[1]} - w.pos).len2() < 30.0f * 30.0f;
        }
        s.wolf_stomach = static_cast<float>(belly / static_cast<double>(wolves_.size()));
        s.wolves_near_home = dens ? static_cast<float>(near) / static_cast<float>(dens) : -1.0f;
    }
    s.wolf_reseeds = win_wolf_reseeds_;
    win_wolf_reseeds_ = 0;
    if (creatures_.size() > 1) {
        creature_hash_.build(creatures_.size(), [&](size_t i) { return creatures_[i].pos; });
        double total = 0.0, kin = 0.0;
        for (size_t i = 0; i < creatures_.size(); ++i) {
            float best = 400.0f;  // cap at 20 units
            size_t best_j = i;
            creature_hash_.query(creatures_[i].pos, 20.0f, [&](uint32_t j) {
                if (j == i) return;
                const float d2 = (creatures_[j].pos - creatures_[i].pos).len2();
                if (d2 < best) { best = d2; best_j = j; }
            });
            total += std::sqrt(best);
            if (best_j != i) kin += creatures_[i].genome.kinship(creatures_[best_j].genome);
        }
        s.mean_neighbor_dist = static_cast<float>(total / static_cast<double>(creatures_.size()));
        s.mean_neighbor_kinship = static_cast<float>(kin / static_cast<double>(creatures_.size()));
    }
    s.calling_near_wolf_share = -1.0f;
    if (!creatures_.empty()) {
        int calling = 0, near = 0, near_calling = 0;
        double pitch = 0.0, near_pitch = 0.0, tone = 0.0, near_tone = 0.0;
        // Tone is charted 0 smooth .. 1 harsh, like pitch 0 deep .. 1 shrill.
        auto tone01 = [](const Creature& c) { return 0.5 * (1.0 + static_cast<double>(c.act[out::kTone])); };
        for (const auto& c : creatures_) {
            const bool calls = c.act[out::kSignal] > 0.5f;
            calling += calls;
            if (calls) { pitch += c.act[out::kPitch]; tone += tone01(c); }
            bool sees = false;
            for (const auto& w : wolves_) sees |= (w.pos - c.pos).len2() < c.genome.vision * c.genome.vision;
            if (sees) {
                ++near;
                near_calling += calls;
                if (calls) { near_pitch += c.act[out::kPitch]; near_tone += tone01(c); }
            }
        }
        s.mean_call_tone = calling ? static_cast<float>(tone / calling) : -1.0f;
        s.near_wolf_call_tone = near_calling ? static_cast<float>(near_tone / near_calling) : -1.0f;
        // How much of each call the surroundings swallow (v18): from every
        // caller to 8 spots around it at half its call's range, split by
        // whether the caller sits in an enclosure.
        double muf[2] = {0.0, 0.0};
        int mufn[2] = {0, 0};
        for (const auto& c : creatures_) {
            if (c.act[out::kSignal] <= 0.5f) continue;
            const int k = c.enclosure >= 0.5f ? 1 : 0;
            for (int a = 0; a < 8; ++a) {
                const float reach = 0.5f * cfg_.call_range(c.act[out::kPitch]);
                const Vec2 to = c.pos + Vec2::from_angle(static_cast<float>(a) * 0.785398f) * reach;
                if (to.x < 0 || to.y < 0 || to.x > cfg_.world_size || to.y > cfg_.world_size) continue;
                muf[k] += 1.0 - sound_transmission(c.pos, to, c.act[out::kPitch], c.id, 0);
                ++mufn[k];
            }
        }
        s.exposed_call_muffling = mufn[0] ? static_cast<float>(muf[0] / mufn[0]) : -1.0f;
        s.sheltered_call_muffling = mufn[1] ? static_cast<float>(muf[1] / mufn[1]) : -1.0f;
        s.calling_share = static_cast<float>(calling) / static_cast<float>(creatures_.size());
        // -1 when nobody was near a wolf: no sample, not "nobody called".
        s.calling_near_wolf_share = near ? static_cast<float>(near_calling) / static_cast<float>(near) : -1.0f;
        s.mean_call_pitch = calling ? static_cast<float>(pitch / calling) : -1.0f;
        s.near_wolf_call_pitch = near_calling ? static_cast<float>(near_pitch / near_calling) : -1.0f;
    }
    // Wolves within earshot of any call now (v17).
    s.wolves_hearing_share = -1.0f;
    if (!wolves_.empty()) {
        int hearing = 0;
        for (const auto& w : wolves_) {
            bool hears = false;
            for (const auto& c : creatures_)
                if (!hears && c.act[out::kSignal] > 0.5f)
                    hears = heard_loudness_at(c.act[out::kSignal], c.act[out::kPitch], c.pos, w.pos, c.id, 0) > 0.0f;
            hearing += hears;
        }
        s.wolves_hearing_share = static_cast<float>(hearing) / static_cast<float>(wolves_.size());
    }
    win_wolf_kills_ = win_wolves_killed_ = 0;
    // Renewable materials and wearing (v20).
    for (size_t i = 0; i < objects_.size(); ++i) {
        const Object& o = objects_[i];
        if (!o.alive) continue;
        if (o.kind == obj::kBranch && o.held_by == 0) ++s.branches;
        if (o.kind == obj::kPelt) ++s.pelts;
        if (o.kind == obj::kFiber) ++s.fibers;
        if (o.kind == obj::kStone && o.held_by == 0 && wedged_at(i)) ++s.stones_in_piles;
    }
    s.pelts_dropped = win_pelts_dropped_;
    win_pelts_dropped_ = 0;
    {
        int wearing = 0;
        double ins = 0.0;
        for (const auto& c : creatures_)
            if (c.worn != 0) { ++wearing; ins += worn_insulation(c); }
        s.wearing_share = creatures_.empty() ? 0.0f : static_cast<float>(wearing) / static_cast<float>(creatures_.size());
        s.mean_worn_insulation = wearing ? static_cast<float>(ins / wearing) : -1.0f;
    }
    s.coat_band = coat_band_now();
    // Place memory and social learning (v21).
    {
        int known = 0, home = 0, near = 0, danger = 0;
        double imit = 0.0, age_days = 0.0;
        const float near2 = cfg_.place_near * cfg_.place_near;
        for (const auto& c : creatures_) {
            for (int k = 0; k < place::kSlots; ++k) known += c.place[static_cast<size_t>(3 * k + 2)] > 0.1f;
            if (c.place[3 * place::kHome + 2] > 0.1f) {
                ++home;
                const Vec2 d = Vec2{c.place[3 * place::kHome], c.place[3 * place::kHome + 1]} - c.pos;
                near += d.len2() <= near2;
            }
            danger += c.place[3 * place::kDanger + 2] > 0.1f;
            imit += c.imitated;
            age_days += c.age_s / cfg_.seconds_per_day;
        }
        const float n = creatures_.empty() ? 1.0f : static_cast<float>(creatures_.size());
        s.places_known = static_cast<float>(known) / n;
        s.home_known_share = static_cast<float>(home) / n;
        s.near_home_share = home ? static_cast<float>(near) / static_cast<float>(home) : -1.0f;
        s.danger_known_share = static_cast<float>(danger) / n;
        s.imitation_rate = age_days > 0.0 ? static_cast<float>(imit / age_days) : 0.0f;
        s.mean_lifespan_days = win_deaths_ ? static_cast<float>(win_death_age_s_ / win_deaths_ / cfg_.seconds_per_day) : -1.0f;
        win_death_age_s_ = 0.0;
    }
    if (!creatures_.empty() && !boulders_.empty()) {
        int in_alcove = 0;
        for (const auto& c : creatures_) {
            for (const auto& b : boulders_) {
                if (!b.overhang) continue;
                const float r = b.radius + 2.8f;
                if ((b.pos - c.pos).len2() < r * r) { ++in_alcove; break; }
            }
        }
        s.alcove_share = static_cast<float>(in_alcove) / static_cast<float>(creatures_.size());
    }
    s.rain = rain_;
    if (!creatures_.empty()) {
        double wet = 0.0;
        for (const auto& c : creatures_) wet += c.wetness;
        s.mean_wetness = static_cast<float>(wet / static_cast<double>(creatures_.size()));
    }
    if (!trampling_.empty()) {
        double tr = 0.0;
        for (float v : trampling_) tr += v;
        s.mean_trampling = static_cast<float>(tr / static_cast<double>(trampling_.size()));
    }
    {
        double sh = 0.0;
        int tools = 0;
        for (const auto& o : objects_) {
            if (!o.alive) continue;
            if (o.kind == obj::kStone || o.kind == obj::kBranch) { sh += o.sharpness; ++tools; }
            if ((o.kind == obj::kMeat || o.kind == obj::kFruit || o.kind == obj::kTuber) && o.cure >= 0.5f) ++s.cured_food;
        }
        s.mean_sharpness = tools ? static_cast<float>(sh / tools) : 0.0f;
        s.knaps = win_knaps_;
        s.butchered = win_butchered_;
        s.tubers_dug = win_tubers_dug_;
        win_knaps_ = win_butchered_ = win_tubers_dug_ = 0;
    }
    if (!creatures_.empty()) {
        int torpid = 0;
        for (const auto& c : creatures_) torpid += c.torpor >= 0.5f;
        s.torpor_share = static_cast<float>(torpid) / static_cast<float>(creatures_.size());
    }
    s.creature_fights = win_creature_fights_;
    s.creature_kills = win_creature_kills_;
    win_creature_fights_ = win_creature_kills_ = 0;
    stats_.push_back(s);
    win_eaten_ = 0;
    win_creature_ticks_ = 0;
    win_births_ = win_deaths_ = win_reseeds_ = win_two_parent_births_ = 0;
}

uint64_t World::hash() const {
    Fnv f;
    f.add(tick_);
    f.add(next_id_);
    f.add(rng_.state());
    for (const auto& c : creatures_) {
        f.add(c.id);
        f.add(c.pos.x);
        f.add(c.pos.y);
        f.add(c.heading);
        f.add(c.energy);
        f.bytes(c.brain.h.data(), sizeof(float) * c.brain.h.size());
    }
    for (const auto& w : wolves_) {
        f.add(w.id);
        f.add(w.pos.x);
        f.add(w.pos.y);
        f.add(w.energy);
        f.add(w.health);
    }
    for (const auto& z : grazers_) {
        f.add(z.id);
        f.add(z.pos.x);
        f.add(z.pos.y);
        f.add(z.energy);
    }
    for (const auto& fd : food_) {
        f.add(fd.pos.x);
        f.add(fd.pos.y);
    }
    for (const auto& c : creatures_) {
        f.add(c.hydration);
        f.add(c.body_temp);
        f.add(c.fat);
        f.add(c.held);
    }
    for (const auto& o : objects_) {
        f.add(o.id);
        f.add(o.pos.x);
        f.add(o.pos.y);
    }
    for (const auto& t : trees_) f.add(t.hanging);
    for (float v : fertility_) f.add(v);
    for (float v : flame_) f.add(v);
    for (float v : fuel_) f.add(v);
    for (const auto& o : objects_) f.add(o.heat);
    f.add(wind_angle_);
    // v20: what is worn, and how cured and worn out pelts and fibre are.
    for (const auto& c : creatures_) f.add(c.worn);
    for (const auto& o : objects_) {
        f.add(o.cure);
        f.add(o.condition);
        f.add(o.sharpness);
    }
    for (const auto& b : boulders_) {
        f.add(b.pos.x);
        f.add(b.pos.y);
    }
    for (const auto& pd : ponds_) f.add(pd.radius);
    for (const auto& c : creatures_) { f.add(c.wetness); f.add(c.torpor); }
    for (float v : trampling_) f.add(v);
    f.add(rain_);
    return f.h;
}

}  // namespace veldt
