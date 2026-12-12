#include "veldt/world.hpp"

#include <algorithm>
#include <cmath>
#include <cstring>

namespace veldt {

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
      creature_hash_(cfg.world_size, 10.0f) {
    const float s = cfg_.world_size;
    for (int i = 0; i < cfg_.patch_count; ++i) {
        FoodPatch p;
        p.center = {rng_.range(cfg_.patch_radius, s - cfg_.patch_radius),
                    rng_.range(cfg_.patch_radius, s - cfg_.patch_radius)};
        p.phase = rng_.range(0.0f, kTwoPi);
        patches_.push_back(p);
    }
    update_patches(0.0f);
    for (int i = 0; i < cfg_.initial_food; ++i) add_food(random_food_position());
    for (int i = 0; i < cfg_.initial_creatures; ++i) {
        const Genome g = Genome::random(rng_);
        add_creature(g, {rng_.range(2.0f, s - 2.0f), rng_.range(2.0f, s - 2.0f)},
                     rng_.range(-kPi, kPi), 0.6f);
    }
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
    c.energy = c.capacity * std::clamp(energy_fraction, 0.0f, 1.0f);
    c.pos = clamp_to_world(pos, c.radius, nullptr);
    c.heading = wrap_angle(heading);
    creatures_.push_back(c);
    return c.id;
}

void World::add_food(Vec2 pos) {
    Food f;
    f.pos = clamp_to_world(pos, kFoodRadius, nullptr);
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

    // 2. Every creature senses and decides from the same snapshot.
    for (auto& c : creatures_) think(c);

    // 3. Act in a fixed order (eating conflicts resolve by index order).
    for (auto& c : creatures_) act(c, dt);

    // 4. Bodies push each other apart.
    resolve_collisions();

    // 5. Metabolism, ageing, death.
    for (auto& c : creatures_) metabolize(c, dt);
    win_creature_ticks_ += creatures_.size();
    for (const auto& c : creatures_) {
        if (!c.alive) {
            consider_hall_of_fame(c);
            ++win_deaths_;
        }
    }
    std::erase_if(creatures_, [](const Creature& c) { return !c.alive; });

    // 6. Newborns join at the end, keeping iteration order stable.
    for (auto& b : births_) creatures_.push_back(std::move(b));
    births_.clear();

    // 7. Food.
    update_patches(dt);
    spawn_food(dt);
    const float food_life = cfg_.food_lifetime_days * cfg_.seconds_per_day;
    for (auto& f : food_) {
        f.age_s += dt;
        if (f.age_s > food_life) f.alive = false;
    }
    std::erase_if(food_, [](const Food& f) { return !f.alive; });

    // 8. Never let the world go empty.
    reseed_if_needed();

    ++tick_;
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

void World::spawn_food(float dt) {
    const float t = cfg_.curriculum_days > 0.0f ? std::clamp(day() / cfg_.curriculum_days, 0.0f, 1.0f) : 1.0f;
    const float rate = cfg_.food_rate_start + (cfg_.food_rate_end - cfg_.food_rate_start) * t;
    food_accumulator_ += rate * dt;
    while (food_accumulator_ >= 1.0f) {
        food_accumulator_ -= 1.0f;
        const Vec2 p = random_food_position();
        if (static_cast<int>(food_.size()) < cfg_.max_food) add_food(p);
    }
}

// ---------------------------------------------------------------------------
// Creatures
// ---------------------------------------------------------------------------

void World::think(Creature& c) {
    std::array<float, kInputs> x{};
    const Genome& g = c.genome;
    const Vec2 fwd = Vec2::from_angle(c.heading);
    const Vec2 left{-fwd.y, fwd.x};
    const float half_fov = cfg_.fov * 0.5f;
    const float vision = g.vision;
    const float vision2 = vision * vision;
    const float scent2 = cfg_.scent_range * cfg_.scent_range;

    auto sector_of = [&](Vec2 d, float* dist_out) -> int {
        const float d2 = d.len2();
        if (d2 >= vision2) return -1;
        const float ang = std::atan2(d.dot(left), d.dot(fwd));
        if (std::fabs(ang) >= half_fov) return -1;
        *dist_out = std::sqrt(d2);
        return std::min(kSectors - 1, static_cast<int>((ang + half_fov) / cfg_.fov * kSectors));
    };

    // Food: sight sectors plus two nostrils for a smell gradient.
    const Vec2 nose_l = c.pos + fwd * (c.radius * 0.5f) + left * (c.radius * 0.7f);
    const Vec2 nose_r = c.pos + fwd * (c.radius * 0.5f) - left * (c.radius * 0.7f);
    float scent_l = 0.0f, scent_r = 0.0f;
    food_hash_.query(c.pos, std::max(vision, cfg_.scent_range), [&](uint32_t idx) {
        const Food& f = food_[idx];
        const Vec2 d = f.pos - c.pos;
        if (d.len2() < scent2) {
            scent_l += 1.0f / (1.0f + 0.25f * (f.pos - nose_l).len2());
            scent_r += 1.0f / (1.0f + 0.25f * (f.pos - nose_r).len2());
        }
        float dist = 0.0f;
        const int s = sector_of(d, &dist);
        if (s >= 0) {
            float& slot = x[static_cast<size_t>(in::kFoodSector0 + s)];
            slot = std::max(slot, 1.0f - dist / vision);
        }
    });

    // Other creatures: sight sectors only.
    creature_hash_.query(c.pos, vision, [&](uint32_t idx) {
        const Creature& o = creatures_[idx];
        if (o.id == c.id) return;
        float dist = 0.0f;
        const int s = sector_of(o.pos - c.pos, &dist);
        if (s >= 0) {
            float& slot = x[static_cast<size_t>(in::kCreatureSector0 + s)];
            slot = std::max(slot, 1.0f - dist / vision);
        }
    });

    x[in::kScentLeft] = std::tanh(scent_l * 0.25f);
    x[in::kScentRight] = std::tanh(scent_r * 0.25f);
    x[in::kEnergy] = c.energy / c.capacity;
    x[in::kAge] = c.age_s / (cfg_.lifespan_days * cfg_.seconds_per_day);
    x[in::kSpeed] = c.speed / (cfg_.max_speed * g.speed);
    x[in::kBump] = c.bumped ? 1.0f : 0.0f;
    x[in::kAte] = c.ate ? 1.0f : 0.0f;
    x[in::kClock] = std::sin(kTwoPi * day());
    x[in::kNoise] = rng_.range(-1.0f, 1.0f);
    x[in::kBias] = 1.0f;

    const auto& raw = c.brain.step(g, x);
    c.act[out::kThrust] = std::clamp(std::tanh(raw[out::kThrust]), -0.3f, 1.0f);
    c.act[out::kTurn] = std::tanh(raw[out::kTurn]);
    c.act[out::kBite] = sigmoid(raw[out::kBite]);
    c.act[out::kGrab] = sigmoid(raw[out::kGrab]);
    c.act[out::kSignal] = sigmoid(raw[out::kSignal]);
    c.act[out::kRest] = sigmoid(raw[out::kRest]);
    c.act[out::kReproduce] = sigmoid(raw[out::kReproduce]);
}

void World::act(Creature& c, float dt) {
    const Genome& g = c.genome;
    const bool resting = c.act[out::kRest] > 0.5f;
    float thrust = resting ? 0.0f : c.act[out::kThrust];
    float turn = c.act[out::kTurn] * (resting ? 0.3f : 1.0f);
    c.act[out::kThrust] = thrust;  // store what was actually applied (for metabolism)

    c.heading = wrap_angle(c.heading + turn * cfg_.turn_rate * dt);
    const float target = thrust * cfg_.max_speed * g.speed;
    c.speed += (target - c.speed) * std::min(1.0f, 6.0f * dt);
    const Vec2 fwd = Vec2::from_angle(c.heading);
    bool hit = false;
    c.pos = clamp_to_world(c.pos + fwd * (c.speed * dt), c.radius, &hit);
    c.bumped = hit;
    if (hit) c.speed *= 0.5f;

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
            food_[static_cast<size_t>(best_idx)].alive = false;
            c.energy = std::min(c.capacity, c.energy + cfg_.food_energy);
            c.ate = true;
            ++c.food_eaten;
            ++win_eaten_;
        }
    }

    if (c.act[out::kReproduce] > 0.5f) try_reproduce(c);
}

void World::try_reproduce(Creature& c) {
    const float maturity_s = cfg_.maturity_days * cfg_.seconds_per_day;
    if (c.age_s < maturity_s || c.repro_cooldown_s > 0.0f) return;
    if (c.energy < cfg_.repro_energy_fraction * c.capacity) return;
    if (static_cast<int>(creatures_.size() + births_.size()) >= cfg_.max_creatures) return;

    const float gift = c.energy * cfg_.child_energy_share;
    c.energy -= gift;
    c.repro_cooldown_s = cfg_.repro_cooldown_s;
    ++c.children;

    Genome child_genome = cfg_.heredity ? c.genome.mutated(rng_, cfg_) : Genome::random(rng_);
    Creature child;
    child.id = next_id_++;
    child.parent_id = c.id;
    child.generation = c.generation + 1;
    child.radius = cfg_.base_radius * child_genome.size;
    child.capacity = cfg_.energy_capacity * child_genome.size * child_genome.size;
    child.energy = std::min(child.capacity, gift * cfg_.repro_efficiency);
    const Vec2 back = Vec2::from_angle(c.heading) * -(c.radius + child.radius);
    child.pos = clamp_to_world(c.pos + back + Vec2{rng_.range(-0.3f, 0.3f), rng_.range(-0.3f, 0.3f)},
                               child.radius, nullptr);
    child.heading = rng_.range(-kPi, kPi);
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
            const float ma = a.genome.size * a.genome.size, mb = b.genome.size * b.genome.size;
            const float wa = mb / (ma + mb), wb = ma / (ma + mb);
            a.pos = clamp_to_world(a.pos - n * (2.0f * push * wa), a.radius, nullptr);
            b.pos = clamp_to_world(b.pos + n * (2.0f * push * wb), b.radius, nullptr);
            a.bumped = b.bumped = true;
        });
    }
}

void World::metabolize(Creature& c, float dt) {
    const Genome& g = c.genome;
    const bool resting = c.act[out::kRest] > 0.5f;
    float cost = cfg_.base_metabolism * std::pow(g.size, 1.5f) * (resting ? cfg_.rest_factor : 1.0f);
    cost += cfg_.neuron_cost * static_cast<float>(g.hidden);
    cost += cfg_.vision_cost * g.vision;
    cost += cfg_.move_cost * std::fabs(c.act[out::kThrust]) * g.speed * g.speed * g.size;
    if (c.act[out::kBite] > 0.5f) cost += cfg_.bite_cost;
    c.energy -= cost * dt;
    c.age_s += dt;
    c.repro_cooldown_s = std::max(0.0f, c.repro_cooldown_s - dt);
    if (c.energy <= 0.0f || c.age_s > cfg_.lifespan_days * cfg_.seconds_per_day) c.alive = false;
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
    if (static_cast<int>(creatures_.size()) >= cfg_.min_creatures) return;
    // At most one per tick, so a crash refills gently.
    Genome g;
    uint32_t gen = 0;
    if (cfg_.heredity && !hall_of_fame_.empty() && rng_.chance(0.85f)) {
        const auto& e = hall_of_fame_[static_cast<size_t>(rng_.below(static_cast<int>(hall_of_fame_.size())))];
        g = e.genome.mutated(rng_, cfg_);
        gen = e.generation + 1;
    } else {
        g = Genome::random(rng_);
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
    StatsSample s;
    s.tick = tick_;
    s.day = day();
    s.population = static_cast<int>(creatures_.size());
    s.food = static_cast<int>(food_.size());
    s.births = win_births_;
    s.deaths = win_deaths_;
    s.reseeds = win_reseeds_;
    if (win_creature_ticks_ > 0) {
        const double minutes = static_cast<double>(win_creature_ticks_) / (cfg_.ticks_per_second * 60.0);
        s.food_per_creature_min = static_cast<float>(static_cast<double>(win_eaten_) / minutes);
    }
    if (!creatures_.empty()) {
        double gen = 0, hid = 0, size = 0, spd = 0, vis = 0, en = 0;
        for (const auto& c : creatures_) {
            gen += c.generation;
            hid += c.genome.hidden;
            size += c.genome.size;
            spd += c.genome.speed;
            vis += c.genome.vision;
            en += c.energy / c.capacity;
            s.max_generation = std::max(s.max_generation, c.generation);
        }
        const double n = static_cast<double>(creatures_.size());
        s.mean_generation = static_cast<float>(gen / n);
        s.mean_hidden = static_cast<float>(hid / n);
        s.mean_size = static_cast<float>(size / n);
        s.mean_speed = static_cast<float>(spd / n);
        s.mean_vision = static_cast<float>(vis / n);
        s.mean_energy_frac = static_cast<float>(en / n);
    }
    stats_.push_back(s);
    win_eaten_ = 0;
    win_creature_ticks_ = 0;
    win_births_ = win_deaths_ = win_reseeds_ = 0;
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
    for (const auto& fd : food_) {
        f.add(fd.pos.x);
        f.add(fd.pos.y);
    }
    return f.h;
}

}  // namespace veldt
