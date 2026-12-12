// Water, light, temperature, body upkeep, loose objects and species.

#include <algorithm>
#include <cmath>

#include "veldt/world.hpp"

namespace veldt {

namespace {

constexpr float kPi = 3.14159265358979f;
constexpr float kTwoPi = 6.28318530718f;
constexpr float kObjectRadius[4] = {0.45f, 0.55f, 0.4f, 0.3f};  // stone, branch, fruit, nut
constexpr float kObjectMass[4] = {0.8f, 0.4f, 0.3f, 0.2f};

}  // namespace

// ---------------------------------------------------------------------------
// The world around a body
// ---------------------------------------------------------------------------

float World::feature_fade() const {
    if (cfg_.feature_fade_days <= 0.0f) return 1.0f;
    const float since = std::clamp((day() - features_from_day_) / cfg_.feature_fade_days, 0.0f, 1.0f);
    // A brand-new world also waits for its curriculum.
    return features_from_day_ <= 0.0f ? std::min(since, curriculum()) : since;
}

float World::light() const {
    if (!cfg_.day_night) return 1.0f;
    const float d = day();
    const float s = std::sin(kTwoPi * (d - std::floor(d)));  // dawn at 0, noon at 0.25
    return std::clamp(0.5f + 0.8f * s, 0.0f, 1.0f);
}

float World::ambient_temp(Vec2 at) const {
    float t = 0.5f * warmth() + 0.3f * (light() - 0.5f);
    if (year_event_ == 2 && warmth() < 0.0f) t -= 0.3f;
    if (in_water(at)) t -= 0.2f;
    t -= cfg_.altitude_cold * altitude(at);
    if (cfg_.wind) t -= cfg_.wind_chill * wind_strength_ * exposure(at);
    return std::clamp(t, -1.2f, 1.2f);
}

bool World::in_water(Vec2 p) const {
    for (const auto& pd : ponds_)
        if ((p - pd.center).len2() < pd.radius * pd.radius) return true;
    return false;
}

void World::place_ponds() {
    ponds_.clear();
    if (!cfg_.water) return;
    const float s = cfg_.world_size;
    for (int i = 0; i < cfg_.pond_count; ++i) {
        // Water collects low: of a dozen clear spots, take the lowest.
        Pond best{{0, 0}, -1.0f};
        float best_h = 1e9f;
        for (int attempt = 0; attempt < 60; ++attempt) {
            const float r = rng_.range(cfg_.pond_radius_min, cfg_.pond_radius_max);
            const Vec2 c{rng_.range(r + 10.0f, s - r - 10.0f), rng_.range(r + 10.0f, s - r - 10.0f)};
            bool clear = true;
            for (const auto& o : ponds_) clear &= (o.center - c).len() > o.radius + r + 15.0f;
            if (!clear) continue;
            const float h = altitude(c);
            if (h < best_h) { best_h = h; best = {c, r}; }
            if (attempt >= 12 && best.radius > 0.0f) break;
        }
        if (best.radius > 0.0f) ponds_.push_back(best);
    }
}

uint64_t World::add_object(uint8_t kind, Vec2 pos) {
    Object o;
    o.id = next_id_++;
    o.kind = kind;
    o.pos = clamp_to_world(pos, kObjectRadius[kind], nullptr);
    if (kind == obj::kNut) {
        o.plant[plant::kCalories] = cfg_.nut_energy;
        o.plant[plant::kHardness] = cfg_.nut_hardness;
        o.plant[plant::kGrowth] = 1.0f;
        o.plant[plant::kHardiness] = 0.5f;
    }
    objects_.push_back(o);
    return o.id;
}

void World::scatter_objects() {
    if (!cfg_.objects) return;
    const float s = cfg_.world_size;
    auto dry_spot = [&]() {
        Vec2 p;
        for (int k = 0; k < 20; ++k) {
            p = {rng_.range(1.0f, s - 1.0f), rng_.range(1.0f, s - 1.0f)};
            if (!in_water(p)) break;
        }
        return p;
    };
    // Stones lie in loose clusters; branches are spread about.
    for (int i = 0; i < cfg_.stone_count;) {
        const Vec2 c = dry_spot();
        const int n = 1 + static_cast<int>(rng_.below(5));
        for (int k = 0; k < n && i < cfg_.stone_count; ++k, ++i) add_object(obj::kStone, c + Vec2{rng_.normal(), rng_.normal()} * 2.0f);
    }
    for (int i = 0; i < cfg_.branch_count; ++i) add_object(obj::kBranch, dry_spot());
}

// ---------------------------------------------------------------------------
// Trees: fruit trees by the water, nut trees on open ground
// ---------------------------------------------------------------------------

void World::add_tree(Vec2 pos, uint8_t kind) {
    Tree t;
    t.pos = pos;
    t.kind = kind;
    t.hanging = static_cast<float>(cfg_.max_hanging);
    t.plant[plant::kCalories] = kind == tree::kNutTree ? cfg_.nut_energy * (0.8f + 0.4f * rng_.uniform()) : cfg_.fruit_energy;
    t.plant[plant::kHardness] = kind == tree::kNutTree ? std::clamp(cfg_.nut_hardness + 0.15f * rng_.normal(), 0.0f, 1.0f) : 0.0f;
    t.plant[plant::kGrowth] = 0.8f + 0.4f * rng_.uniform();
    t.plant[plant::kHardiness] = rng_.uniform();
    trees_.push_back(t);
}

void World::place_trees() {
    trees_.clear();
    if (!cfg_.trees || !cfg_.objects) return;
    const float s = cfg_.world_size;
    auto clear_of = [&](Vec2 p) {
        if (in_water(p)) return false;
        for (const auto& t : trees_)
            if ((t.pos - p).len2() < 36.0f) return false;
        return true;
    };
    for (int i = 0; i < cfg_.fruit_trees && !ponds_.empty(); ++i)
        for (int k = 0; k < 30; ++k) {
            const Pond& p = ponds_[static_cast<size_t>(rng_.below(static_cast<int>(ponds_.size())))];
            const Vec2 at = p.center + Vec2::from_angle(rng_.range(-kPi, kPi)) * (p.radius + rng_.range(2.5f, 7.0f));
            if (at.x < 3 || at.y < 3 || at.x > s - 3 || at.y > s - 3 || !clear_of(at)) continue;
            add_tree(at, tree::kFruitTree);
            break;
        }
    for (int i = 0; i < cfg_.nut_trees; ++i)
        for (int k = 0; k < 30; ++k) {
            const Vec2 at{rng_.range(8.0f, s - 8.0f), rng_.range(8.0f, s - 8.0f)};
            if (!clear_of(at)) continue;
            bool far = true;  // nut trees grow away from the water's edge
            for (const auto& p : ponds_) far &= (p.center - at).len() > p.radius + 10.0f;
            if (!far) continue;
            add_tree(at, tree::kNutTree);
            break;
        }
}

void World::update_trees(float dt) {
    if (trees_.empty()) return;
    const float season = 0.6f + 0.4f * std::max(0.0f, warmth());
    for (auto& t : trees_) {
        t.knock_cooldown_s = std::max(0.0f, t.knock_cooldown_s - dt);
        const float growth = t.plant[plant::kGrowth] * season * dt;
        if (t.kind == tree::kFruitTree) {
            t.hanging = std::min(static_cast<float>(cfg_.max_hanging), t.hanging + cfg_.fruit_grow_rate * growth);
            // Now and then a ripe fruit falls by itself.
            if (t.hanging >= 1.0f && rng_.chance(cfg_.fruit_drop_rate * std::floor(t.hanging) * dt)) {
                t.hanging -= 1.0f;
                add_object(obj::kFruit, t.pos + Vec2::from_angle(rng_.range(-kPi, kPi)) * rng_.range(0.5f, t.radius + 1.0f));
            }
        } else if (rng_.chance(cfg_.nut_drop_rate * growth)) {
            int lying = 0;
            for (const auto& o : objects_)
                if (o.kind == obj::kNut && (o.pos - t.pos).len2() < 64.0f) ++lying;
            if (lying >= cfg_.max_nuts_per_tree) continue;
            const uint64_t id = add_object(obj::kNut, t.pos + Vec2::from_angle(rng_.range(-kPi, kPi)) * rng_.range(0.5f, t.radius + 1.5f));
            Object& n = objects_.back();
            (void)id;
            n.plant = t.plant;
            n.plant[plant::kHardness] = std::clamp(t.plant[plant::kHardness] + 0.05f * rng_.normal(), 0.0f, 1.0f);
        }
    }
}

void World::smash_nut(Object& nut) {
    nut.alive = false;
    // The kernel falls out in pieces, as plant food.
    const int pieces = std::max(1, static_cast<int>(std::lround(nut.plant[plant::kCalories] / cfg_.food_energy)));
    for (int k = 0; k < pieces; ++k) add_food(nut.pos + Vec2{rng_.normal(), rng_.normal()} * 0.4f, 0);
}

void World::add_new_features() {
    features_from_day_ = std::max(day(), 1e-3f);
    if (ponds_.empty()) place_ponds();
    if (objects_.empty()) scatter_objects();
    if (trees_.empty()) place_trees();
    if (moisture_.empty()) init_soil();
    for (auto& c : creatures_) {
        c.hydration = 1.0f;
        c.body_temp = 0.0f;
        c.fat = 0.0f;
        c.stamina = 1.0f;
        c.held = 0;
        c.species = 0;
    }
    census();
}

Object* World::find_object(uint64_t id) {
    for (auto& o : objects_)
        if (o.id == id) return &o;
    return nullptr;
}

float World::food_energy_for(const Creature& c, uint8_t food_kind) const {
    const float d = c.genome.diet;
    return food_kind == 1 ? cfg_.meat_energy * (0.3f + 0.7f * d) : cfg_.food_energy * (1.1f - 0.5f * d);
}

// ---------------------------------------------------------------------------
// Objects: physics, fruit fall, carrying and throwing
// ---------------------------------------------------------------------------

void World::update_objects(float dt) {
    if (!cfg_.objects) return;
    update_trees(dt);
    // Without trees, fruit simply falls near water.
    if (!ponds_.empty() && !cfg_.trees) {
        int fruit = 0;
        for (const auto& o : objects_) fruit += o.kind == obj::kFruit;
        fruit_accumulator_ += cfg_.fruit_rate * dt * (0.6f + 0.4f * std::max(0.0f, warmth()));
        while (fruit_accumulator_ >= 1.0f) {
            fruit_accumulator_ -= 1.0f;
            if (fruit >= cfg_.max_fruit) continue;
            const Pond& p = ponds_[static_cast<size_t>(rng_.below(static_cast<int>(ponds_.size())))];
            const float a = rng_.range(-kPi, kPi), r = p.radius + rng_.range(1.0f, 6.0f);
            add_object(obj::kFruit, p.center + Vec2::from_angle(a) * r);
            ++fruit;
        }
    }
    const float fruit_life = cfg_.seconds_per_day;
    for (auto& o : objects_) {
        o.age_s += dt;
        if (o.kind == obj::kFruit && o.age_s > fruit_life && o.held_by == 0) o.alive = false;
        if (o.kind == obj::kNut && o.age_s > cfg_.nut_life_days * cfg_.seconds_per_day && o.held_by == 0) {
            o.alive = false;
            // An uneaten nut on good ground may grow into a tree like its
            // parent, give or take a little.
            bool room = static_cast<int>(trees_.size()) < cfg_.max_trees && !in_water(o.pos);
            for (const auto& t : trees_) room &= (t.pos - o.pos).len2() > 36.0f;
            if (room && rng_.chance(cfg_.sprout_chance * lushness(o.pos))) {
                Tree t;
                t.pos = o.pos;
                t.kind = tree::kNutTree;
                t.plant = o.plant;
                for (auto& gene : t.plant) gene += rng_.normal() * cfg_.plant_mutation * std::max(0.1f, std::fabs(gene));
                t.plant[plant::kHardness] = std::clamp(t.plant[plant::kHardness], 0.0f, 1.0f);
                t.plant[plant::kGrowth] = std::clamp(t.plant[plant::kGrowth], 0.2f, 2.0f);
                t.plant[plant::kHardiness] = std::clamp(t.plant[plant::kHardiness], 0.0f, 1.0f);
                t.plant[plant::kCalories] = std::clamp(t.plant[plant::kCalories], 5.0f, 120.0f);
                trees_.push_back(t);
                ++win_sprouted_;
            }
        }
        if (o.held_by != 0) continue;
        if (o.vel.len2() < 1e-4f) { o.vel = {}; continue; }
        bool hit = false;
        o.pos = clamp_to_world(o.pos + o.vel * dt, kObjectRadius[o.kind], &hit);
        if (hit) o.vel = o.vel * -0.3f;
        // In flight a throw barely slows; on the ground objects soon stop.
        const float drag = in_water(o.pos) ? 6.0f : o.thrown_by != 0 ? 0.8f : 3.0f;
        o.vel = o.vel * std::max(0.0f, 1.0f - drag * dt);
        // A throw in flight hurts the first wolf or grazer it meets.
        if (o.thrown_by != 0) {
            const float sp = o.vel.len();
            if (sp < 2.0f) { o.thrown_by = 0; continue; }
            const float dmg = cfg_.stone_hit_damage * (o.kind == obj::kStone ? 1.0f : 0.4f) * sp / cfg_.throw_speed;
            for (auto& w : wolves_) {
                const float r = cfg_.wolf_radius + kObjectRadius[o.kind];
                if (!w.alive || (w.pos - o.pos).len2() > r * r) continue;
                w.health -= dmg;
                w.pain = 1.0f;
                if (w.health <= 0.0f) { w.alive = false; ++win_wolves_killed_; ++total_wolves_killed_; }
                o.vel = o.vel * -0.2f;
                o.thrown_by = 0;
                ++win_stone_hits_;
                break;
            }
            if (o.thrown_by == 0) continue;
            // A thrown stone cracks a nut it lands on.
            if (o.kind == obj::kStone)
                for (auto& n : objects_) {
                    if (n.kind != obj::kNut || !n.alive || n.held_by != 0) continue;
                    const float r = kObjectRadius[obj::kStone] + kObjectRadius[obj::kNut];
                    if ((n.pos - o.pos).len2() > r * r) continue;
                    smash_nut(n);
                    ++win_nuts_smashed_;
                    o.vel = o.vel * 0.3f;
                    o.thrown_by = 0;
                    break;
                }
            if (o.thrown_by == 0) continue;
            for (auto& z : grazers_) {
                const float r = cfg_.grazer_radius + kObjectRadius[o.kind];
                if (!z.alive || (z.pos - o.pos).len2() > r * r) continue;
                z.health -= dmg;
                z.pain = 1.0f;
                if (z.health <= 0.0f) {
                    z.alive = false;
                    z.killed_by_creature = true;
                    ++win_grazers_hunted_;
                    ++total_grazers_hunted_;
                }
                o.vel = o.vel * -0.2f;
                o.thrown_by = 0;
                ++win_stone_hits_;
                break;
            }
        }
    }
    std::erase_if(objects_, [](const Object& o) { return !o.alive; });
}

// Grab, carry, throw; and the body pushing loose objects aside.
void World::act_hands(Creature& c, const Vec2& fwd) {
    if (!cfg_.objects) { c.held = 0; return; }
    const Vec2 mouth = c.pos + fwd * (c.radius + 0.35f);
    const bool grab = c.act[out::kGrab] > 0.5f;
    if (c.held != 0) {
        Object* o = find_object(c.held);
        if (!o) { c.held = 0; return; }
        if (grab) {
            o->pos = clamp_to_world(mouth, kObjectRadius[o->kind], nullptr);
            o->vel = {};
            return;
        }
        // Letting go throws it forward, harder the faster you run.
        o->held_by = 0;
        o->vel = fwd * (cfg_.throw_speed * std::max(0.2f, c.act[out::kThrust]) + std::max(0.0f, c.speed));
        if (o->vel.len() > 2.0f) { o->thrown_by = c.id; ++win_throws_; }
        c.held = 0;
        return;
    }
    if (grab) {
        Object* best = nullptr;
        float best_d2 = 1e9f;
        for (auto& o : objects_) {
            // Do not immediately re-grab an object we just threw while it is still in flight.
            if (o.held_by != 0 || o.thrown_by == c.id) continue;
            const float r = kObjectRadius[o.kind] + 0.5f;
            const float d2 = (o.pos - mouth).len2();
            if (d2 < r * r && d2 < best_d2) { best_d2 = d2; best = &o; }
        }
        if (best) {
            best->held_by = c.id;
            best->thrown_by = 0;
            c.held = best->id;
        }
    }
    // Shove loose objects out of the way.
    for (auto& o : objects_) {
        if (o.held_by != 0) continue;
        const float min_d = c.radius + kObjectRadius[o.kind];
        const Vec2 d = o.pos - c.pos;
        const float d2 = d.len2();
        if (d2 >= min_d * min_d || d2 < 1e-8f) continue;
        const float dist = std::sqrt(d2);
        const Vec2 n = d * (1.0f / dist);
        const float body = c.genome.size * c.genome.size;
        o.pos = clamp_to_world(o.pos + n * (min_d - dist), kObjectRadius[o.kind], nullptr);
        o.vel = o.vel + n * (std::max(0.0f, c.speed) * body / (body + kObjectMass[o.kind]));
    }
}

// ---------------------------------------------------------------------------
// Body upkeep: thirst, temperature, fat, stamina
// ---------------------------------------------------------------------------

void World::body_upkeep(Creature& c, float dt) {
    const float fade = feature_fade();
    const Genome& g = c.genome;
    const bool resting = c.act[out::kRest] > 0.5f;

    // Fat: store surplus, burn it when hungry.
    const float fat_cap = cfg_.fat_share * c.capacity;
    if (c.energy > cfg_.fat_store_above * c.capacity && c.fat < fat_cap) {
        const float move = std::min({cfg_.fat_rate * dt, c.energy - cfg_.fat_store_above * c.capacity, fat_cap - c.fat});
        c.energy -= move;
        c.fat += move * 0.8f;
    } else if (c.energy < cfg_.fat_burn_below * c.capacity && c.fat > 0.0f) {
        const float move = std::min(cfg_.fat_rate * dt, c.fat);
        c.fat -= move;
        c.energy += move;
    }

    // Stamina: sprinting (thrust above 0.6) wears it down.
    const float thrust = c.act[out::kThrust];
    if (thrust > 0.6f && c.stamina > 0.0f) c.stamina -= cfg_.stamina_drain * (thrust - 0.6f) / 0.4f * dt;
    else c.stamina += cfg_.stamina_regen * (resting ? 2.0f : 1.0f) * dt;
    c.stamina = std::clamp(c.stamina, 0.0f, 1.0f);

    // Body temperature follows the weather, warmed by coat, fat, effort and
    // the bodies huddled against it.
    float extra_cost = 0.0f;
    if (cfg_.temperature) {
        int touching = 0;
        creature_hash_.query(c.pos, c.radius + 2.0f * cfg_.base_radius + 0.3f, [&](uint32_t idx) {
            const Creature& o = creatures_[idx];
            if (o.id == c.id) return;
            const float r = c.radius + o.radius + 0.3f;
            if ((o.pos - c.pos).len2() < r * r) ++touching;
        });
        const float fat_frac = fat_cap > 0.0f ? c.fat / fat_cap : 0.0f;
        const float target = ambient_temp(c.pos) + (g.coat - 0.3f) + 0.3f * fat_frac + 0.2f * std::fabs(thrust) +
                             cfg_.huddle_warmth * static_cast<float>(std::min(touching, 3));
        c.body_temp += (target - c.body_temp) * std::min(1.0f, cfg_.body_heat_rate * dt);
        c.body_temp = std::clamp(c.body_temp, -1.5f, 1.5f);
        if (c.body_temp < -0.3f) extra_cost += cfg_.cold_cost * (-0.3f - c.body_temp) * fade;
    }

    // Thirst, worse when hot.
    if (cfg_.water && !ponds_.empty()) {
        float rate = 1.0f / (cfg_.thirst_days * cfg_.seconds_per_day);
        if (cfg_.temperature && c.body_temp > 0.5f) rate *= 1.0f + cfg_.heat_thirst * (c.body_temp - 0.5f);
        c.hydration = std::max(0.0f, c.hydration - rate * fade * dt);
        if (c.hydration <= 0.0f) c.health -= cfg_.dehydration_dps * fade * dt;
    } else {
        c.hydration = 1.0f;
    }

    // Carrying is work.
    if (c.held != 0) extra_cost += cfg_.carry_cost / std::max(0.1f, cfg_.base_metabolism);
    // Returned as a share of base metabolism.
    c.energy -= extra_cost * cfg_.base_metabolism * std::pow(g.size, 1.5f) * dt;
}

// ---------------------------------------------------------------------------
// Species: creatures within species_distance of a species' representative
// belong to it. Children carry their parent's species until the next census.
// ---------------------------------------------------------------------------

void World::census() {
    for (auto& s : species_) s.members = 0;
    std::vector<double> hue_x(species_.size(), 0.0), hue_y(species_.size(), 0.0);
    auto index_of = [&](uint32_t id) -> int {
        for (size_t i = 0; i < species_.size(); ++i)
            if (species_[i].id == id) return static_cast<int>(i);
        return -1;
    };
    for (auto& c : creatures_) {
        int at = index_of(c.species);
        // Stay put while still close to your own species (a little slack).
        if (at < 0 || c.genome.distance(species_[static_cast<size_t>(at)].rep) > 1.2f * cfg_.species_distance) {
            at = -1;
            float best = cfg_.species_distance;
            for (size_t i = 0; i < species_.size(); ++i) {
                const float d = c.genome.distance(species_[i].rep);
                if (d < best) { best = d; at = static_cast<int>(i); }
            }
            if (at < 0) {
                Species s;
                s.id = next_species_++;
                s.born_day = day();
                s.rep = c.genome;
                species_.push_back(s);
                hue_x.push_back(0.0);
                hue_y.push_back(0.0);
                at = static_cast<int>(species_.size()) - 1;
            }
        }
        auto& s = species_[static_cast<size_t>(at)];
        c.species = s.id;
        ++s.members;
        hue_x[static_cast<size_t>(at)] += std::cos(kTwoPi * c.genome.hue);
        hue_y[static_cast<size_t>(at)] += std::sin(kTwoPi * c.genome.hue);
    }
    for (size_t i = 0; i < species_.size(); ++i) {
        float h = static_cast<float>(std::atan2(hue_y[i], hue_x[i]) / kTwoPi);
        species_[i].hue = h - std::floor(h);
    }
    // Drop extinct species; refresh each living one's representative to a
    // current member, so a species can drift without splitting needlessly.
    std::erase_if(species_, [](const Species& s) { return s.members == 0; });
    for (auto& s : species_) {
        uint32_t pick = rng_.below(static_cast<int>(s.members)), k = 0;
        for (const auto& c : creatures_) {
            if (c.species != s.id) continue;
            if (k++ == pick) { s.rep = c.genome; break; }
        }
    }
}

}  // namespace veldt
