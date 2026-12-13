// Grazers: herd animals on a small brain. See veldt/grazer.hpp.

#include <algorithm>
#include <cmath>

#include "veldt/world.hpp"

namespace veldt {

namespace {

constexpr float kPi = 3.14159265358979f;
constexpr float kTwoPi = 6.28318530718f;
constexpr float kHerdRange = 15.0f;
constexpr float kDangerRange = 20.0f;

float wrap(float a) {
    while (a > kPi) a -= kTwoPi;
    while (a < -kPi) a += kTwoPi;
    return a;
}

template <size_t N>
void fill_normal(std::array<float, N>& a, Rng& rng, float scale) {
    for (auto& w : a) w = rng.normal() * scale;
}

// Distance along a heading to the arena edge, as 1 (touching) .. 0 (8+ away).
float wall_ahead(Vec2 p, Vec2 fwd, float size) {
    float t = 1e9f;
    if (fwd.x > 1e-4f) t = std::min(t, (size - p.x) / fwd.x);
    if (fwd.x < -1e-4f) t = std::min(t, -p.x / fwd.x);
    if (fwd.y > 1e-4f) t = std::min(t, (size - p.y) / fwd.y);
    if (fwd.y < -1e-4f) t = std::min(t, -p.y / fwd.y);
    return std::max(0.0f, 1.0f - t / 8.0f);
}

}  // namespace

WolfGenome grazer_instinct(Rng& rng) {
    WolfGenome g;
    fill_normal(g.w_in, rng, 0.2f);
    fill_normal(g.w_rec, rng, 0.2f);
    fill_normal(g.b_hidden, rng, 0.2f);
    fill_normal(g.w_out, rng, 0.2f);
    fill_normal(g.w_direct, rng, 0.2f);
    fill_normal(g.b_out, rng, 0.2f);
    for (size_t r = 0; r < g.w_in.size() / kWolfInputs; ++r)
        for (int i = kWolfUsedInputs; i < kWolfInputs; ++i) g.w_in[r * kWolfInputs + static_cast<size_t>(i)] = 0.0f;
    for (size_t r = 0; r < g.w_direct.size() / kWolfInputs; ++r)
        for (int i = kWolfUsedInputs; i < kWolfInputs; ++i) g.w_direct[r * kWolfInputs + static_cast<size_t>(i)] = 0.0f;
    auto direct = [&](int o, int i) -> float& { return g.w_direct[static_cast<size_t>(o * kWolfInputs + i)]; };
    // Sector 0 is the far right, 4 the far left; positive turn is left.
    const float steer[kWolfSectors] = {-2.0f, -1.0f, 0.0f, 1.0f, 2.0f};
    for (int s = 0; s < kWolfSectors; ++s) direct(wout::kTurn, gin::kFoodSector0 + s) += steer[s];
    direct(wout::kTurn, gin::kHerdLeft) += 0.8f;
    direct(wout::kTurn, gin::kHerdRight) -= 0.8f;
    direct(wout::kTurn, gin::kDangerLeft) -= 4.0f;
    direct(wout::kTurn, gin::kDangerRight) += 4.0f;
    direct(wout::kThrust, gin::kDangerLeft) += 3.0f;
    direct(wout::kThrust, gin::kDangerRight) += 3.0f;
    direct(wout::kThrust, gin::kHurt) += 3.0f;
    direct(wout::kTurn, gin::kWall) += 2.0f;
    g.b_out[wout::kThrust] += 0.3f;
    return g;
}

bool World::grazers_active() const { return cfg_.grazers_enabled && day() >= cfg_.grazers_from_day; }

uint64_t World::add_grazer(const WolfGenome& g, Vec2 pos, float heading, uint32_t generation, uint64_t parent_id) {
    Grazer z;
    z.id = next_id_++;
    z.parent_id = parent_id;
    z.generation = generation;
    z.genome = g;
    z.pos = clamp_to_world(pos, cfg_.grazer_radius, nullptr);
    z.heading = wrap(heading);
    z.energy = cfg_.grazer_start_energy;
    z.health = cfg_.grazer_health;
    grazers_.push_back(z);
    return z.id;
}

void World::think_grazer(Grazer& z) {
    std::array<float, kWolfInputs> x{};
    const Vec2 fwd = Vec2::from_angle(z.heading);
    const Vec2 left{-fwd.y, fwd.x};
    const float half = cfg_.grazer_fov * 0.5f;
    const float vision = cfg_.grazer_vision * (1.0f - (1.0f - cfg_.night_vision) * (1.0f - light()) * feature_fade());
    food_hash_.query(z.pos, vision, [&](uint32_t idx) {
        const Food& f = food_[idx];
        if (!f.alive) return;
        const Vec2 d = f.pos - z.pos;
        const float d2 = d.len2();
        if (d2 >= vision * vision) return;
        const float ang = std::atan2(d.dot(left), d.dot(fwd));
        if (std::fabs(ang) >= half) return;
        const int s = std::min(kWolfSectors - 1, static_cast<int>((ang + half) / cfg_.grazer_fov * kWolfSectors));
        float& slot = x[static_cast<size_t>(gin::kFoodSector0 + s)];
        slot = std::max(slot, 1.0f - std::sqrt(d2) / vision);
    });
    // Herd and danger: by side, from any direction, nearer counts more.
    auto side_of = [&](Vec2 d, float dist) { return dist > 1e-4f ? d.dot(left) / dist : 0.0f; };
    float hl = 0.0f, hr = 0.0f, dl = 0.0f, dr = 0.0f;
    grazer_hash_.query(z.pos, kHerdRange, [&](uint32_t idx) {
        const Grazer& o = grazers_[idx];
        if (o.id == z.id) return;
        const Vec2 d = o.pos - z.pos;
        const float dist = std::sqrt(d.len2());
        if (dist >= kHerdRange) return;
        const float w = 1.0f - dist / kHerdRange, s = side_of(d, dist);
        hl += w * 0.5f * (1.0f + s);
        hr += w * 0.5f * (1.0f - s);
    });
    auto danger = [&](Vec2 p, float range) {
        const Vec2 d = p - z.pos;
        const float dist = std::sqrt(d.len2());
        if (dist >= range) return;
        const float w = 1.0f - dist / range, s = side_of(d, dist);
        dl += w * 0.5f * (1.0f + s);
        dr += w * 0.5f * (1.0f - s);
    };
    for (const auto& w : wolves_) danger(w.pos, kDangerRange);
    creature_hash_.query(z.pos, 8.0f, [&](uint32_t idx) {
        const Creature& c = creatures_[idx];
        if (c.act[out::kBite] > 0.5f) danger(c.pos, 8.0f);
    });
    x[gin::kHerdLeft] = std::tanh(hl);
    x[gin::kHerdRight] = std::tanh(hr);
    x[gin::kDangerLeft] = std::tanh(2.0f * dl);
    x[gin::kDangerRight] = std::tanh(2.0f * dr);
    x[gin::kHurt] = z.pain;
    x[gin::kEnergy] = z.energy / cfg_.grazer_capacity;
    x[gin::kSpeed] = z.speed / cfg_.grazer_max_speed;
    x[gin::kNoise] = rng_.range(-1.0f, 1.0f);
    x[gin::kBias] = 1.0f;
    x[gin::kWall] = wall_ahead(z.pos, fwd, cfg_.world_size);
    const auto& raw = z.brain.step(z.genome, x);
    z.act[wout::kThrust] = std::clamp(std::tanh(raw[wout::kThrust]), -0.3f, 1.0f);
    z.act[wout::kTurn] = std::tanh(raw[wout::kTurn]);
    z.act[wout::kBite] = 0.0f;
}

void World::act_grazer(Grazer& z, float dt) {
    if (!z.alive) return;
    z.heading = wrap(z.heading + z.act[wout::kTurn] * cfg_.grazer_turn_rate * dt);
    const float target = z.act[wout::kThrust] * cfg_.grazer_max_speed * (in_water(z.pos) ? cfg_.wade_factor : 1.0f) *
                         slope_factor(z.pos, Vec2::from_angle(z.heading));
    z.speed += (target - z.speed) * std::min(1.0f, 4.0f * dt);
    Vec2 fwd = Vec2::from_angle(z.heading);
    bool hit = false;
    z.pos = clamp_to_world(z.pos + fwd * (z.speed * dt), cfg_.grazer_radius, &hit);
    if (cfg_.trampling && std::fabs(z.speed) > 0.3f) trample(z.pos, std::fabs(z.speed) * dt * 0.5f);
    if (hit) {
        // Bounce off walls, as wolves do.
        const float lo = cfg_.grazer_radius, hi = cfg_.world_size - cfg_.grazer_radius;
        if ((z.pos.x <= lo && fwd.x < 0.0f) || (z.pos.x >= hi && fwd.x > 0.0f)) fwd.x = -fwd.x;
        if ((z.pos.y <= lo && fwd.y < 0.0f) || (z.pos.y >= hi && fwd.y > 0.0f)) fwd.y = -fwd.y;
        z.heading = std::atan2(fwd.y, fwd.x);
        z.speed *= 0.7f;
    }

    // Graze: eat a pellet that the muzzle touches.
    z.ate = false;
    if (z.energy < cfg_.grazer_capacity - cfg_.food_energy * 0.5f) {
        const Vec2 mouth = z.pos + fwd * cfg_.grazer_radius;
        const float reach = 0.6f;
        int best_idx = -1;
        float best = reach * reach;
        food_hash_.query(mouth, reach, [&](uint32_t idx) {
            const Food& f = food_[idx];
            if (!f.alive) return;
            const float d2 = (f.pos - mouth).len2();
            if (d2 < best) { best = d2; best_idx = static_cast<int>(idx); }
        });
        if (best_idx >= 0) {
            food_[static_cast<size_t>(best_idx)].alive = false;
            z.energy = std::min(cfg_.grazer_capacity, z.energy + cfg_.food_energy);
            z.ate = true;
            ++z.food_eaten;
        }
    }

    const float day_s = cfg_.seconds_per_day;
    // Herds calve only in the warm half of the year, so they thin out over
    // winter, when wolves and hunger take the weak.
    const bool calving = !cfg_.seasons || warmth() > 0.0f;
    if (calving && z.energy >= cfg_.grazer_repro_energy && z.age_s >= cfg_.grazer_maturity_days * day_s &&
        z.repro_cooldown_s <= 0.0f && static_cast<int>(grazers_.size() + grazer_births_.size()) < cfg_.max_grazers) {
        z.energy -= cfg_.grazer_child_energy;
        z.repro_cooldown_s = cfg_.grazer_repro_cooldown_s;
        ++z.children;
        Grazer kid;
        kid.id = next_id_++;
        kid.parent_id = z.id;
        kid.generation = z.generation + 1;
        kid.genome = z.genome.mutated(rng_, cfg_);
        kid.pos = clamp_to_world(z.pos - fwd * (2.0f * cfg_.grazer_radius), cfg_.grazer_radius, nullptr);
        kid.heading = rng_.range(-kPi, kPi);
        kid.energy = cfg_.grazer_child_energy * 0.9f;
        kid.health = cfg_.grazer_health;
        grazer_births_.push_back(kid);
    }
}

void World::metabolize_grazer(Grazer& z, float dt) {
    if (!z.alive) return;
    z.energy -= (cfg_.grazer_metabolism + cfg_.grazer_move_cost * std::fabs(z.act[wout::kThrust])) * dt;
    z.health = std::min(cfg_.grazer_health, z.health + 0.5f * dt);
    if (fire_n_) {  // caught in flames: burns, and dies leaving its carcass
        const float f = flames_at(z.pos, cfg_.grazer_radius);
        if (f > 0.15f) { z.health -= cfg_.burn_dps * f * dt; z.pain = 1.0f; }
        if (z.health <= 0.0f) { z.alive = false; z.killed_by_creature = true; return; }
    }
    z.age_s += dt;
    z.pain = std::max(0.0f, z.pain - 2.0f * dt);
    z.repro_cooldown_s = std::max(0.0f, z.repro_cooldown_s - dt);
    if (z.energy <= 0.0f || z.age_s > cfg_.grazer_lifespan_days * cfg_.seconds_per_day) z.alive = false;
}

void World::consider_grazer_hall_of_fame(const Grazer& z) {
    if (cfg_.grazer_hall_of_fame_size <= 0) return;
    const float score = static_cast<float>(z.food_eaten) + 20.0f * static_cast<float>(z.children) +
                        z.age_s / cfg_.seconds_per_day;
    if (static_cast<int>(grazer_hall_of_fame_.size()) < cfg_.grazer_hall_of_fame_size) {
        grazer_hall_of_fame_.push_back({score, z.generation, z.genome});
        return;
    }
    auto worst = std::min_element(grazer_hall_of_fame_.begin(), grazer_hall_of_fame_.end(),
                                  [](const auto& a, const auto& b) { return a.score < b.score; });
    if (score > worst->score) *worst = {score, z.generation, z.genome};
}

void World::reseed_grazers(float dt) {
    if (!grazers_active() || static_cast<int>(grazers_.size()) >= cfg_.min_grazers) {
        grazer_reseed_timer_ = 0.0f;
        return;
    }
    grazer_reseed_timer_ -= dt;
    if (grazer_reseed_timer_ > 0.0f) return;
    grazer_reseed_timer_ = 2.0f;
    WolfGenome g;
    uint32_t gen = 0;
    if (!grazer_hall_of_fame_.empty() && rng_.chance(0.8f)) {
        const auto& e = grazer_hall_of_fame_[static_cast<size_t>(rng_.below(static_cast<int>(grazer_hall_of_fame_.size())))];
        g = e.genome.mutated(rng_, cfg_);
        gen = e.generation + 1;
    } else {
        g = grazer_instinct(rng_);
    }
    // Arrive at a fertile patch, as a small group would.
    Vec2 p{rng_.range(0.0f, cfg_.world_size), rng_.range(0.0f, cfg_.world_size)};
    if (!patches_.empty()) {
        const auto& patch = patches_[static_cast<size_t>(rng_.below(static_cast<int>(patches_.size())))];
        p = patch.center + Vec2{rng_.normal(), rng_.normal()} * 3.0f;
    }
    add_grazer(g, p, rng_.range(-kPi, kPi), gen);
}

void World::drop_meat(Vec2 at, int pellets) {
    const float food_life = cfg_.food_lifetime_days * cfg_.seconds_per_day;
    const float rot_after = 0.5f * cfg_.seconds_per_day;
    for (int i = 0; i < pellets; ++i) {
        const float a = rng_.range(-kPi, kPi), r = 1.5f * std::sqrt(rng_.uniform());
        Food f;
        f.pos = clamp_to_world(at + Vec2::from_angle(a) * r, 0.2f, nullptr);
        f.age_s = std::max(0.0f, food_life - rot_after);
        f.kind = 1;
        food_.push_back(f);
    }
}

}  // namespace veldt
