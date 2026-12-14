// Water, light, temperature, body upkeep, loose objects and species.

#include <algorithm>
#include <cmath>

#include "object_index.hpp"
#include "veldt/world.hpp"

namespace veldt {

namespace {

constexpr float kPi = 3.14159265358979f;
constexpr float kTwoPi = 6.28318530718f;
constexpr float kObjectMass[obj::kKinds] = {0.8f, 0.4f, 0.3f, 0.2f, 0.45f, 0.08f, 1.2f, 0.25f, 0.28f};
float drop_lifespan_noise(int i) {  // deterministic 0..1 spread from an index
    const float v = static_cast<float>(i) * 0.6180339887f;
    return v - std::floor(v);
}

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
    const float w = warmth(), winter = chill();
    float t = 0.5f * (w > 0.0f ? w : -winter) + 0.3f * (light() - 0.5f);
    if (year_event_ == 2 && w < 0.0f) t -= 0.3f * winter_ramp();
    if (in_water(at)) t -= 0.2f;
    t -= cfg_.altitude_cold * altitude(at);
    if (cfg_.wind) {
        t -= (cfg_.wind_chill + (cfg_.shelter ? cfg_.winter_wind_chill * winter : 0.0f)) * wind_strength_ * exposure(at);
    }
    // Winter nights are bitter.
    if (cfg_.shelter && cfg_.day_night) t -= cfg_.night_cold * (1.0f - light()) * winter;
    return std::clamp(t, -1.5f, 1.2f);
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
            if (h < best_h) { best_h = h; best = {c, r, r}; }
            if (attempt >= 12 && best.radius > 0.0f) break;
        }
        if (best.radius > 0.0f) ponds_.push_back(best);
    }
}

void World::place_alcoves() {
    boulders_.clear();
    if (!cfg_.rock_alcoves || !cfg_.terrain || cfg_.alcoves <= 0) return;
    const float s = cfg_.world_size;
    std::vector<Vec2> centres;
    for (int k = 0; k < cfg_.alcoves; ++k) {
        Vec2 best{};
        float best_score = -1e9f;
        for (int attempt = 0; attempt < 48; ++attempt) {
            const Vec2 p{rng_.range(12.0f, s - 12.0f), rng_.range(12.0f, s - 12.0f)};
            if (in_water(p)) continue;
            float min_pond = 1e9f;
            for (const auto& pd : ponds_) min_pond = std::min(min_pond, std::max(0.0f, (pd.center - p).len() - pd.radius));
            bool clear = min_pond > 8.0f;
            for (const Vec2& q : centres) clear &= (q - p).len2() > 35.0f * 35.0f;
            if (!clear) continue;
            // Commutable valley-edge slopes: far enough from ponds (~20-35u)
            // that building closer to water still pays off, but close enough
            // to commute without dehydrating.
            const float h = altitude(p);
            const float pond_term = ponds_.empty() ? 0.0f : -std::fabs(min_pond - 24.0f) * 0.04f;
            const float score = -std::fabs(h - 0.50f) + pond_term;
            if (score > best_score) { best_score = score; best = p; }
        }
        if (best_score <= -1e8f) continue;
        centres.push_back(best);
        // Face the open side roughly downhill (or random on flat ground).
        const Vec2 grad = altitude_gradient(best);
        const float open_ang = grad.len2() > 1e-6f ? std::atan2(-grad.y, -grad.x) : rng_.range(-kPi, kPi);
        const float back_ang = open_ang + kPi;
        // Shallower 3-boulder rock ledge (~0.45-0.55 natural enclosure) so
        // plugging the open front with 2-3 carried stones/branches genuinely
        // doubles warmth and keeps wolves out.
        constexpr float kArcRadius = 2.15f;
        constexpr float kBoulderR = 0.95f;
        constexpr float kAngles[3] = {-0.85f, 0.0f, 0.85f};
        for (int b = 0; b < 3; ++b) {
            const Vec2 bp = best + Vec2::from_angle(back_ang + kAngles[b]) * kArcRadius;
            if (!in_water(bp)) boulders_.push_back({clamp_to_world(bp, kBoulderR, nullptr), kBoulderR, true});
        }
    }
    occl_built_for_ = ~0ull;
}

uint64_t World::add_object(uint8_t kind, Vec2 pos) {
    Object o;
    o.id = next_id_++;
    o.kind = kind;
    o.pos = clamp_to_world(pos, kObjectRadius[kind], nullptr);
    if (kind == obj::kStone) o.sharpness = 0.10f;
    if (kind == obj::kBranch) { o.fuel_s = cfg_.branch_burn_s; o.sharpness = 0.05f; }
    if (kind == obj::kFiber) o.fuel_s = kFiberBurnS;
    if (kind == obj::kFruit) {  // a fruit's seed; trees overwrite this with their own genes
        o.plant[plant::kCalories] = cfg_.fruit_energy;
        o.plant[plant::kGrowth] = 1.0f;
        o.plant[plant::kHardiness] = 0.5f;
    }
    if (kind == obj::kNut) {
        o.plant[plant::kCalories] = cfg_.nut_energy;
        o.plant[plant::kHardness] = cfg_.nut_hardness;
        o.plant[plant::kGrowth] = 1.0f;
        o.plant[plant::kHardiness] = 0.5f;
    }
    objects_.push_back(o);
    objg_added();
    occl_built_for_ = ~0ull;  // the obstacle grid for sound is stale now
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
    // Rocky outcrops (v20): most stones lie in a few clusters on high
    // ground, where gathering enough for a ring or a wall is easy.
    int placed = 0;
    if (cfg_.stone_outcrops && cfg_.outcrops > 0) {
        const int in_outcrops = static_cast<int>(std::lround(cfg_.outcrop_share * static_cast<float>(cfg_.stone_count)));
        std::vector<Vec2> centres;
        for (int k = 0; k < cfg_.outcrops; ++k) {
            Vec2 best{};
            float best_h = -1.0f;
            for (int t = 0; t < 16; ++t) {
                const Vec2 p = dry_spot();
                bool clear = p.x > 8.0f && p.y > 8.0f && p.x < s - 8.0f && p.y < s - 8.0f;
                for (const Vec2& q : centres) clear &= (q - p).len2() > 30.0f * 30.0f;
                const float h = altitude(p) + (clear ? 1.0f : 0.0f);
                if (h > best_h) { best_h = h; best = p; }
            }
            centres.push_back(best);
        }
        for (int i = 0; i < in_outcrops; ++i) {
            const Vec2 c = centres[static_cast<size_t>(i) % centres.size()];
            Vec2 p = c + Vec2{rng_.normal(), rng_.normal()} * 3.0f;
            if (in_water(p)) p = c;
            add_object(obj::kStone, p);
        }
        placed = in_outcrops;
    }
    // The rest lie in loose clusters; branches are spread about.
    for (int i = placed; i < cfg_.stone_count;) {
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
    occl_built_for_ = ~0ull;  // the obstacle grid for sound is stale now
}

PhysicalProps object_props(const Object& o) {
    switch (o.kind) {
        case obj::kStone: return {1.0f, 0.15f, 1.0f, 0.0f, 0.0f, o.sharpness};
        case obj::kBranch: return {0.35f, 1.0f, 0.5f, 0.0f, 0.0f, o.sharpness};
        case obj::kFruit:  // richer fruit looks and smells richer (30 calories: 0.8, as before v14)
            return {0.1f, 0.1f, 0.25f, o.plant[plant::kCalories] > 0.0f ? std::clamp(o.plant[plant::kCalories] / 37.5f, 0.2f, 1.0f) : 0.8f, 0.0f, 0.0f};
        case obj::kNut:
            return {std::clamp(o.plant[plant::kHardness], 0.0f, 1.0f), 0.1f, 0.35f,
                    std::clamp(o.plant[plant::kCalories] / 60.0f, 0.2f, 1.0f), 0.0f, 0.0f};
        case obj::kPelt: return {0.05f, 0.3f, 0.45f, 0.0f, 0.85f, 0.0f};
        case obj::kFiber: return {0.02f, 0.2f, 0.08f, 0.0f, 0.45f, 0.0f};
        case obj::kCarcass: return {0.25f, 0.35f, 1.0f, 0.9f, 0.0f, 0.0f};
        case obj::kMeat: return {0.08f, 0.12f, 0.25f, 0.95f, 0.0f, 0.0f};
        case obj::kTuber: return {0.25f, 0.12f, 0.3f, 0.75f, 0.0f, 0.0f};
        default: return {};
    }
}

void World::stagger_tree_ages(bool random) {
    const float span = cfg_.tree_lifespan_days * cfg_.seconds_per_day;
    for (size_t i = 0; i < trees_.size(); ++i)
        trees_[i].age_s = 0.6f * span * (random ? rng_.uniform() : drop_lifespan_noise(static_cast<int>(i) + 1));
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
    stagger_tree_ages(true);
}

void World::update_trees(float dt) {
    if (trees_.empty()) return;
    const float season = 0.6f + 0.4f * std::max(0.0f, warmth());
    // Trees age and die: of old age past their lifespan, and some in
    // droughts or on parched ground. Hardy trees last longer. The last tree
    // of a kind, and the last few trees, are spared so the land never goes
    // bare before seeds catch up.
    const float day = cfg_.seconds_per_day;
    const float lifespan = cfg_.tree_lifespan_days * day;
    int fruit_trees = 0, nut_trees = 0;
    for (const auto& t : trees_) (t.kind == tree::kFruitTree ? fruit_trees : nut_trees) += 1;
    for (auto& t : trees_) {
        t.age_s += dt;
        const float hardy = std::clamp(t.plant[plant::kHardiness], 0.0f, 1.0f);
        float per_day = 0.0f;
        if (lifespan > 0.0f && t.age_s > lifespan) per_day += 2.0f * (t.age_s - lifespan) / lifespan * (1.0f - 0.5f * hardy);
        if (year_event_ == 1 || (soil_n_ && moisture(t.pos) < 0.15f))
            per_day += cfg_.tree_drought_death_rate * (1.0f - 0.7f * hardy);
        int& kin = t.kind == tree::kFruitTree ? fruit_trees : nut_trees;
        if (per_day > 0.0f && kin > 1 && fruit_trees + nut_trees > 4 && rng_.chance(per_day * dt / day)) {
            t.alive = false;
            --kin;
            enrich(t.pos, 0.15f);
            ++win_trees_died_;
            // A dead tree leaves its wood (v20).
            if (cfg_.renewable_wood && cfg_.objects) {
                const int n = cfg_.deadwood_min + static_cast<int>(rng_.below(std::max(1, cfg_.deadwood_max - cfg_.deadwood_min + 1)));
                for (int k = 0; k < n; ++k)
                    add_object(obj::kBranch, t.pos + Vec2::from_angle(rng_.range(-kPi, kPi)) * rng_.range(0.8f, t.radius + 1.0f));
            }
        }
    }
    std::erase_if(trees_, [](const Tree& t) { return !t.alive; });
    // Renewable materials (v20): grown trees shed dry branches (more in
    // wind) and fibre and bark (more on lush ground), up to what lies about.
    int branches = 0, fibers = 0;
    if (cfg_.objects && (cfg_.renewable_wood || cfg_.fiber_rate > 0.0f))
        for (const auto& o : objects_) {
            if (!o.alive) continue;
            branches += o.kind == obj::kBranch && o.held_by == 0;
            fibers += o.kind == obj::kFiber;
        }
    for (auto& t : trees_) {
        if (!cfg_.objects) break;
        const bool grown = t.age_s > 0.1f * lifespan;
        if (cfg_.renewable_wood && grown && branches < cfg_.max_branches &&
            rng_.chance(cfg_.windfall_rate * (0.5f + wind_strength_) * dt / day)) {
            int near = 0;
            objects_near(t.pos, 6.0f, false, [&](size_t i) {
                const Object& o = objects_[i];
                near += o.kind == obj::kBranch && o.alive && o.held_by == 0 && (o.pos - t.pos).len2() < 36.0f;
            });
            if (near < cfg_.windfall_cap) {
                add_object(obj::kBranch, t.pos + Vec2::from_angle(rng_.range(-kPi, kPi)) * rng_.range(0.8f, t.radius + 1.5f));
                ++branches;
            }
        }
        if (cfg_.fiber_rate > 0.0f && fibers < cfg_.max_fibers && rng_.chance(cfg_.fiber_rate * lushness(t.pos) * dt / day)) {
            add_object(obj::kFiber, t.pos + Vec2::from_angle(rng_.range(-kPi, kPi)) * rng_.range(0.6f, t.radius + 1.0f));
            ++fibers;
        }
    }
    for (auto& t : trees_) {
        t.knock_cooldown_s = std::max(0.0f, t.knock_cooldown_s - dt);
        const float growth = t.plant[plant::kGrowth] * season * dt;
        if (t.kind == tree::kFruitTree) {
            // Rich fruit costs the tree more: it ripens more slowly.
            const float cost = t.plant[plant::kCalories] > 0.0f
                                   ? std::pow(std::max(0.2f, t.plant[plant::kCalories] / 30.0f), cfg_.rich_fruit_cost) : 1.0f;
            t.hanging = std::min(static_cast<float>(cfg_.max_hanging), t.hanging + cfg_.fruit_grow_rate * growth / cost);
            // Now and then a ripe fruit falls by itself.
            if (t.hanging >= 1.0f && rng_.chance(cfg_.fruit_drop_rate * std::floor(t.hanging) * dt)) {
                t.hanging -= 1.0f;
                add_object(obj::kFruit, t.pos + Vec2::from_angle(rng_.range(-kPi, kPi)) * rng_.range(0.5f, t.radius + 1.0f));
                objects_.back().plant = t.plant;  // the fruit's seed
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

Tree World::seedling(Vec2 at, uint8_t kind, const std::array<float, 4>& seed) {
    Tree t;
    t.pos = at;
    t.kind = kind;
    t.plant = seed;
    for (auto& gene : t.plant) gene += rng_.normal() * cfg_.plant_mutation * std::max(0.1f, std::fabs(gene));
    t.plant[plant::kHardness] = kind == tree::kFruitTree ? 0.0f : std::clamp(t.plant[plant::kHardness], 0.0f, 1.0f);
    t.plant[plant::kGrowth] = std::clamp(t.plant[plant::kGrowth], 0.2f, 2.0f);
    t.plant[plant::kHardiness] = std::clamp(t.plant[plant::kHardiness], 0.0f, 1.0f);
    t.plant[plant::kCalories] = std::clamp(t.plant[plant::kCalories], 5.0f, 120.0f);
    return t;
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
    if (fuel_.empty()) init_fire();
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

// Objects only ever join at the end with a fresh (larger) id and leave
// without reordering, so objects_ is sorted by id: a binary search finds
// one. The plain scan stays as a fallback in case that ever stops holding.
const Object* World::find_object(uint64_t id) const {
    if (id == 0) return nullptr;
    const auto it = std::lower_bound(objects_.begin(), objects_.end(), id, [](const Object& o, uint64_t v) { return o.id < v; });
    if (it != objects_.end() && it->id == id) return &*it;
    for (const auto& o : objects_)
        if (o.id == id) return &o;
    return nullptr;
}

Object* World::find_object(uint64_t id) {
    return const_cast<Object*>(static_cast<const World*>(this)->find_object(id));
}

float World::food_energy_for(const Creature& c, uint8_t food_kind) const {
    const float d = c.genome.diet;
    // Cooking unlocks more of the food, and makes meat easier on a plant
    // eater's gut.
    if (food_kind & food::kCooked)
        return (1.0f + cfg_.cooked_bonus) * ((food_kind & food::kMeat) ? cfg_.meat_energy * (0.6f + 0.4f * d)
                                                                       : cfg_.food_energy * (1.1f - 0.5f * d));
    return (food_kind & food::kMeat) ? cfg_.meat_energy * (0.3f + 0.7f * d) : cfg_.food_energy * (1.1f - 0.5f * d);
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
        if (!o.alive) continue;  // eaten, roasted or burnt this tick
        o.age_s += dt;
        if (o.kind == obj::kPelt || o.kind == obj::kFiber) {
            age_soft_object(o, dt);
            if (!o.alive) continue;
        }
        // Deadwood rots on the ground (v21 playtest fix), faster where damp.
        if (o.kind == obj::kBranch && o.held_by == 0 && o.thrown_by == 0) {
            o.condition -= (0.6f + 0.8f * moisture(o.pos)) * dt / (kBranchRotDays * cfg_.seconds_per_day);
            if (o.condition <= 0.0f) {
                o.alive = false;
                enrich(o.pos, 0.01f);
                release_object(o);
                continue;
            }
        }
        // Carcasses, meat chunks and tubers age & rot (slower in winter cold,
        // much slower when smoke/dry-cured for winter storage).
        if (o.kind == obj::kCarcass || o.kind == obj::kMeat || o.kind == obj::kTuber) {
            const float cold_keep = std::max(0.15f, 1.0f - cfg_.food_cold_keep * chill());
            const float base_days = o.kind == obj::kCarcass ? cfg_.carcass_rot_days
                                  : o.kind == obj::kMeat    ? 1.0f
                                                            : 8.0f;
            const float life_days = base_days + (cfg_.cure_days - base_days) * o.cure;
            o.condition -= cold_keep * dt / (std::max(0.1f, life_days) * cfg_.seconds_per_day);
            if (o.condition <= 0.0f) {
                o.alive = false;
                enrich(o.pos, o.kind == obj::kCarcass ? 0.08f : 0.02f);
                release_object(o);
                continue;
            }
        }
        const float effective_fruit_life = fruit_life * (1.0f + (cfg_.cure_days - 1.0f) * o.cure);
        if (o.kind == obj::kFruit && o.age_s > effective_fruit_life && o.held_by == 0) {
            o.alive = false;
            // Fallen fruit nobody ate may grow into a fruit tree, while there
            // are fewer than the world started with. Fruit from before v12
            // carries no seed genes and does not sprout.
            int fruit_trees = 0;
            for (const auto& t : trees_) fruit_trees += t.kind == tree::kFruitTree;
            bool room = cfg_.trees && o.plant[plant::kGrowth] > 0.0f && fruit_trees < cfg_.fruit_trees &&
                        static_cast<int>(trees_.size()) < cfg_.max_trees && !in_water(o.pos);
            for (const auto& t : trees_) room = room && (t.pos - o.pos).len2() > 36.0f;
            if (room && rng_.chance(cfg_.fruit_sprout_chance * lushness(o.pos))) {
                trees_.push_back(seedling(o.pos, tree::kFruitTree, o.plant));
                ++win_sprouted_;
            }
        }
        if (o.kind == obj::kNut && o.age_s > cfg_.nut_life_days * cfg_.seconds_per_day && o.held_by == 0) {
            o.alive = false;
            // An uneaten nut on good ground may grow into a tree like its
            // parent, give or take a little.
            bool room = static_cast<int>(trees_.size()) < cfg_.max_trees && !in_water(o.pos);
            for (const auto& t : trees_) room &= (t.pos - o.pos).len2() > 36.0f;
            // A thick shell keeps water out: hard nuts sprout less often.
            const float coat = 1.3f - 0.6f * std::clamp(o.plant[plant::kHardness], 0.0f, 1.0f);
            if (room && rng_.chance(cfg_.sprout_chance * coat * lushness(o.pos))) {
                trees_.push_back(seedling(o.pos, tree::kNutTree, o.plant));
                ++win_sprouted_;
            }
        }
        if (o.held_by != 0) continue;
        if (o.vel.len2() < 1e-4f) { o.vel = {}; continue; }
        bool hit = false;
        o.pos = clamp_to_world(o.pos + o.vel * dt, kObjectRadius[o.kind], &hit);
        objg_moved(static_cast<size_t>(&o - objects_.data()));
        if (hit) o.vel = o.vel * -0.3f;
        // In flight a throw barely slows; on the ground objects soon stop.
        const float drag = in_water(o.pos) ? 6.0f : o.thrown_by != 0 ? 0.8f : 3.0f;
        o.vel = o.vel * std::max(0.0f, 1.0f - drag * dt);
        // A throw in flight hurts the first wolf or grazer it meets.
        if (o.thrown_by != 0) {
            const float sp = o.vel.len();
            if (sp < 2.0f) { o.thrown_by = 0; continue; }
            // Impact grows with how hard/sharp and heavy the object is and how fast it flies.
            const PhysicalProps props = object_props(o);
            const float edge = std::max(props.hardness, props.sharpness);
            const float impact = edge * props.mass * (1.0f + cfg_.sharp_bite_bonus * props.sharpness) * sp / cfg_.throw_speed;
            const float dmg = cfg_.stone_hit_damage * impact;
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
            // Stone thrown on stone can strike a spark and chip a sharp edge.
            if (props.hardness >= 0.7f && props.mass >= 0.6f)
                for (auto& t : objects_) {
                    if (&t == &o || t.held_by != 0 || !t.alive || t.kind != obj::kStone) continue;
                    const float r = kObjectRadius[o.kind] + kObjectRadius[t.kind];
                    if ((t.pos - o.pos).len2() > r * r) continue;
                    if (fire_n_ && rng_.chance(0.3f * std::min(1.0f, impact))) spark(o.pos);
                    if (cfg_.knapping && o.sharpness < 0.95f && rng_.chance(0.35f * std::min(1.0f, impact))) {
                        o.sharpness = std::min(0.95f, o.sharpness + 0.15f);
                        ++win_knaps_;
                    }
                    o.vel = o.vel * -0.3f;
                    o.thrown_by = 0;
                    break;
                }
            if (o.thrown_by == 0) continue;
            // A thrown object cracks a nut it lands on if it hits harder
            // than the shell.
            for (auto& n : objects_) {
                    if (n.kind != obj::kNut || !n.alive || n.held_by != 0 || &n == &o) continue;
                    const float r = kObjectRadius[o.kind] + kObjectRadius[obj::kNut];
                    if ((n.pos - o.pos).len2() > r * r) continue;
                    if (!rng_.chance(crack_chance(kThrowForce * impact, n.plant[plant::kHardness]))) {
                        n.vel += o.vel * 0.3f;  // it bounces off the shell
                        o.vel = o.vel * 0.3f;
                        o.thrown_by = 0;
                        break;
                    }
                    smash_nut(n);
                    ++win_nuts_smashed_;
                    if (Creature* thrower = find_creature(o.thrown_by)) thrower->brain.feel(cfg_.tool_reward);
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
    if (std::erase_if(objects_, [](const Object& o) { return !o.alive; }) > 0) objg_ok_ = false;
    separate_objects();
}

// Grab, carry, throw; and the body pushing loose objects aside.
// Loose objects do not overlap: two that touch are pushed apart, the lighter
// one more, so set-down stones and branches form piles instead of stacking on
// one spot.
void World::separate_objects() {
    const size_t n = objects_.size();
    // With the index, each object looks only at later objects near where it
    // started; if it gets pushed further than kDrift on the way, the rest
    // of the row falls back to the plain scan, so the result is the same.
    constexpr float kDrift = 1.0f;
    for (size_t i = 0; i < n; ++i) {
        Object& a = objects_[i];
        if (a.held_by != 0) continue;
        const Vec2 start = a.pos;
        size_t next = i + 1;   // the first j not yet visited
        bool drifted = false;
        auto pair = [&](size_t j) {
            Object& b = objects_[j];
            if (b.held_by != 0) return;
            const float min_d = kObjectRadius[a.kind] + kObjectRadius[b.kind];
            Vec2 d = b.pos - a.pos;
            float d2 = d.len2();
            if (d2 >= min_d * min_d) return;
            if (d2 < 1e-8f) {  // exactly on top: split along a fixed direction
                d = Vec2::from_angle(static_cast<float>((a.id * 7 + b.id) % 628) * 0.01f) * 1e-3f;
                d2 = d.len2();
            }
            const float dist = std::sqrt(d2);
            const Vec2 nrm = d * (1.0f / dist);
            const float overlap = min_d - dist;
            // A stone wedged into a pile barely gives; the newcomer moves.
            const float ma = shove_mass(a), mb = shove_mass(b);
            a.pos = clamp_to_world(a.pos - nrm * (overlap * mb / (ma + mb)), kObjectRadius[a.kind], nullptr);
            b.pos = clamp_to_world(b.pos + nrm * (overlap * ma / (ma + mb)), kObjectRadius[b.kind], nullptr);
            objg_moved(i);
            objg_moved(j);
            a.vel = a.vel * 0.9f;
            b.vel = b.vel * 0.9f;
        };
        if (objg_use_) {
            objects_near(start, 2.0f * kMaxObjectRadius + kDrift, true, [&](size_t j) {
                if (j <= i || drifted) return;
                if ((a.pos - start).len2() > kDrift * kDrift) { drifted = true; return; }
                pair(j);
                next = j + 1;
            });
            if (!drifted && (a.pos - start).len2() <= kDrift * kDrift) continue;
        }
        for (size_t j = next; j < n; ++j) pair(j);
    }
    // Keep loose objects outside immovable boulders.
    if (!boulders_.empty()) {
        for (size_t i = 0; i < n; ++i) {
            Object& o = objects_[i];
            if (o.held_by != 0) continue;
            for (const auto& b : boulders_) {
                const float min_d = kObjectRadius[o.kind] + b.radius;
                const Vec2 d = o.pos - b.pos;
                const float d2 = d.len2();
                if (d2 >= min_d * min_d) continue;
                const float dist = std::sqrt(d2);
                const Vec2 nrm = dist > 1e-6f ? d * (1.0f / dist) : Vec2{1.0f, 0.0f};
                o.pos = clamp_to_world(b.pos + nrm * min_d, kObjectRadius[o.kind], nullptr);
                o.vel = o.vel * 0.3f;
                objg_moved(i);
            }
        }
    }
}

bool World::wedged(const Object& o) const {
    if (o.held_by != 0 || o.thrown_by != 0 || (o.kind != obj::kStone && o.kind != obj::kBranch)) return false;
    const float r = kObjectRadius[o.kind];
    for (const auto& t : trees_) {
        const float d = r + kTrunkRadius + kTouching;
        if ((t.pos - o.pos).len2() < d * d) return true;
    }
    for (const auto& b : boulders_) {
        const float d = r + b.radius + kTouching;
        if ((b.pos - o.pos).len2() < d * d) return true;
    }
    int touching = 0;
    objects_near(o.pos, r + kMaxObjectRadius + kTouching, false, [&](size_t j) {
        const Object& p = objects_[j];
        if (touching >= 2 || &p == &o || !p.alive || p.held_by != 0 || (p.kind != obj::kStone && p.kind != obj::kBranch)) return;
        const float d = r + kObjectRadius[p.kind] + kTouching;
        if ((p.pos - o.pos).len2() < d * d) ++touching;
    });
    return touching >= 2;
}

// World::wedged for every object at once: a sweep along x over the unheld
// stones and branches, then trunks for the rest. Gives exactly what
// World::wedged(objects_[i]) gives for each i (dead and thrown objects
// included), so it can stand in for it wherever nothing moves in between.
void World::refresh_wedged() const {
    const size_t n = objects_.size();
    wedged_.assign(n, 0);
    wedged_objects_ = n;
    wedged_trees_ = trees_.size();
    wedged_ok_ = wedged_window_;
    auto solid_kind = [](const Object& o) { return o.held_by == 0 && (o.kind == obj::kStone || o.kind == obj::kBranch); };
    auto asks = [](const Object& o) { return o.thrown_by == 0; };   // World::wedged's own object
    auto counts = [](const Object& o) { return o.alive; };          // a neighbour that counts
    std::vector<uint32_t>& order = wedged_order_;
    order.clear();
    for (size_t i = 0; i < n; ++i)
        if (solid_kind(objects_[i])) order.push_back(static_cast<uint32_t>(i));
    if (order.empty()) return;
    std::sort(order.begin(), order.end(), [&](uint32_t a, uint32_t b) {
        return objects_[a].pos.x < objects_[b].pos.x || (objects_[a].pos.x == objects_[b].pos.x && a < b);
    });
    // wedged_ counts touching neighbours (capped at 2) first, then becomes the flag.
    const float reach = 2.0f * kObjectRadius[obj::kBranch] + kTouching;
    for (size_t a = 0; a < order.size(); ++a) {
        const Object& p = objects_[order[a]];
        for (size_t b = a + 1; b < order.size(); ++b) {
            const Object& q = objects_[order[b]];
            if (q.pos.x - p.pos.x >= reach) break;
            const float d = kObjectRadius[p.kind] + kObjectRadius[q.kind] + kTouching;
            if ((q.pos - p.pos).len2() >= d * d) continue;
            uint8_t& cp = wedged_[order[a]];
            uint8_t& cq = wedged_[order[b]];
            if (counts(q) && cp < 2) ++cp;
            if (counts(p) && cq < 2) ++cq;
        }
    }
    for (uint32_t i : order) {
        const Object& o = objects_[i];
        if (!asks(o)) { wedged_[i] = 0; continue; }
        bool stuck = wedged_[i] >= 2;
        for (size_t t = 0; !stuck && t < trees_.size(); ++t) {
            const float d = kObjectRadius[o.kind] + kTrunkRadius + kTouching;
            stuck = (trees_[t].pos - o.pos).len2() < d * d;
        }
        for (size_t b = 0; !stuck && b < boulders_.size(); ++b) {
            const float d = kObjectRadius[o.kind] + boulders_[b].radius + kTouching;
            stuck = (boulders_[b].pos - o.pos).len2() < d * d;
        }
        wedged_[i] = stuck ? 1 : 0;
    }
}

bool World::wedged_at(size_t i) const {
    if (!wedged_window_) return wedged(objects_[i]);
    if (!wedged_ok_ || wedged_objects_ != objects_.size() || wedged_trees_ != trees_.size()) refresh_wedged();
    return wedged_[i] != 0;
}

float World::shove_mass(const Object& o) const {
    return kObjectMass[o.kind] * (wedged(o) ? kWedgedResist : 1.0f);
}

// Wolves and creatures against the solid things on the ground. Trunks never
// move. A loose stone or branch gives way to a wolf by weight; one wedged
// into a pile hardly gives at all, so the wolf is the one held back. A wolf
// is wider than a creature, so a gap a creature slips through can stop it.
// (Fruit and nuts are underfoot: wolves step over them.)
void World::bodies_meet_solids() {
    auto off_trunks = [&](Vec2& pos, float r) {
        bool hit = false;
        for (const auto& t : trees_) {
            const float min_d = r + kTrunkRadius;
            const Vec2 d = pos - t.pos;
            const float d2 = d.len2();
            if (d2 >= min_d * min_d) continue;
            const float dist = std::sqrt(d2);
            const Vec2 n = dist > 1e-6f ? d * (1.0f / dist) : Vec2{1.0f, 0.0f};
            pos = clamp_to_world(t.pos + n * min_d, r, nullptr);
            hit = true;
        }
        for (const auto& b : boulders_) {
            const float min_d = r + b.radius;
            const Vec2 d = pos - b.pos;
            const float d2 = d.len2();
            if (d2 >= min_d * min_d) continue;
            const float dist = std::sqrt(d2);
            const Vec2 n = dist > 1e-6f ? d * (1.0f / dist) : Vec2{1.0f, 0.0f};
            pos = clamp_to_world(b.pos + n * min_d, r, nullptr);
            hit = true;
        }
        return hit;
    };
    for (auto& w : wolves_) {
        if (!w.alive) continue;
        if (cfg_.objects) {
            // Same pattern as separate_objects: near the wolf's starting
            // spot, then the plain scan for the rest if it is pushed far.
            constexpr float kDrift = 1.0f;
            const Vec2 start = w.pos;
            size_t next = 0;
            bool drifted = false;
            auto meet = [&](size_t i) {
                Object& o = objects_[i];
                if (o.held_by != 0 || !o.alive || (o.kind != obj::kStone && o.kind != obj::kBranch)) return;
                const float min_d = cfg_.wolf_radius + kObjectRadius[o.kind];
                const Vec2 d = o.pos - w.pos;
                const float d2 = d.len2();
                if (d2 >= min_d * min_d) return;
                const float dist = std::sqrt(d2);
                const Vec2 n = dist > 1e-6f ? d * (1.0f / dist) : Vec2{1.0f, 0.0f};
                const float overlap = min_d - dist;
                const bool stuck = wedged(o);
                const float m = kObjectMass[o.kind] * (stuck ? kWedgedResist : 1.0f);
                const float give = kWolfMass / (kWolfMass + m);  // share the object moves
                o.pos = clamp_to_world(o.pos + n * (overlap * give), kObjectRadius[o.kind], nullptr);
                objg_moved(i);
                if (!stuck) o.vel = o.vel + n * (std::max(0.0f, w.speed) * give);  // a pile holds by friction
                w.pos = clamp_to_world(w.pos - n * (overlap * (1.0f - give)), cfg_.wolf_radius, nullptr);
                w.speed *= 1.0f - 0.5f * (1.0f - give);
            };
            if (objg_use_) {
                objects_near(start, cfg_.wolf_radius + kMaxObjectRadius + kDrift, true, [&](size_t i) {
                    if (drifted) return;
                    if ((w.pos - start).len2() > kDrift * kDrift) { drifted = true; return; }
                    meet(i);
                    next = i + 1;
                });
                if ((w.pos - start).len2() > kDrift * kDrift) drifted = true;
            }
            if (!objg_use_ || drifted)
                for (size_t i = next; i < objects_.size(); ++i) meet(i);
        }
        if (off_trunks(w.pos, cfg_.wolf_radius)) w.speed *= 0.5f;
    }
    for (auto& c : creatures_)
        if (c.alive && off_trunks(c.pos, c.radius)) c.bumped = true;
}

Creature* World::find_creature(uint64_t id) {
    if (id == 0) return nullptr;
    for (auto& c : creatures_)
        if (c.id == id) return c.alive ? &c : nullptr;
    return nullptr;
}

void World::act_hands(Creature& c, const Vec2& fwd) {
    if (!cfg_.objects) { c.held = 0; return; }
    const Vec2 mouth = c.pos + fwd * (c.radius + 0.35f);
    const bool grab = c.act[out::kGrab] > 0.5f;
    if (c.held != 0) {
        Object* o = find_object(c.held);
        if (!o) { c.held = 0; return; }
        const size_t oi = static_cast<size_t>(o - objects_.data());
        if (grab) {
            o->pos = clamp_to_world(mouth, kObjectRadius[o->kind], nullptr);
            objg_moved(oi);
            o->vel = {};
            return;
        }
        o->held_by = 0;
        c.held = 0;
        // Letting go while resting, or while still and barely pushing, sets it down gently.
        if (c.act[out::kRest] > 0.5f ||
            (c.act[out::kThrust] < cfg_.drop_thrust_threshold && c.speed < cfg_.drop_speed_threshold)) {
            o->pos = clamp_to_world(mouth, kObjectRadius[o->kind], nullptr);
            objg_moved(oi);
            o->vel = {};
            o->thrown_by = 0;
            ++win_drops_;
            return;
        }
        // Otherwise it is thrown forward, harder the faster you run.
        o->vel = fwd * (cfg_.throw_speed * std::max(0.2f, c.act[out::kThrust]) + std::max(0.0f, c.speed));
        if (o->vel.len() > 2.0f) { o->thrown_by = c.id; ++win_throws_; }
        return;
    }
    if (grab) {
        Object* best = nullptr;
        float best_d2 = 1e9f;
        objects_near(mouth, kMaxObjectRadius + 0.5f, true, [&](size_t i) {
            Object& o = objects_[i];
            // Do not immediately re-grab an object we just threw while it is still in flight.
            if (o.held_by != 0 || o.thrown_by == c.id) return;
            const float r = kObjectRadius[o.kind] + 0.5f;
            const float d2 = (o.pos - mouth).len2();
            if (d2 < r * r && d2 < best_d2) { best_d2 = d2; best = &o; }
        });
        if (best) {
            best->held_by = c.id;
            best->thrown_by = 0;
            c.held = best->id;
        }
    }
    // Shove loose objects out of the way. Near the body's starting spot,
    // then (if a pile pushed the body far) the plain scan for the rest.
    constexpr float kDrift = 1.0f;
    const Vec2 start = c.pos;
    size_t next = 0;
    bool drifted = false;
    auto shove = [&](size_t i) {
        Object& o = objects_[i];
        if (o.held_by != 0) return;
        const float min_d = c.radius + kObjectRadius[o.kind];
        const Vec2 d = o.pos - c.pos;
        const float d2 = d.len2();
        if (d2 >= min_d * min_d || d2 < 1e-8f) return;
        const float dist = std::sqrt(d2);
        const Vec2 n = d * (1.0f / dist);
        const float body = body_size(c) * body_size(c);
        if (wedged(o)) {
            // Wedged into a pile: it hardly gives, and the body is held back.
            const float m = kObjectMass[o.kind] * kWedgedResist;
            const float give = body / (body + m);
            o.pos = clamp_to_world(o.pos + n * ((min_d - dist) * give), kObjectRadius[o.kind], nullptr);
            objg_moved(i);
            c.pos = clamp_to_world(c.pos - n * ((min_d - dist) * (1.0f - give)), c.radius, nullptr);
            c.bumped = true;
            return;
        }
        o.pos = clamp_to_world(o.pos + n * (min_d - dist), kObjectRadius[o.kind], nullptr);
        objg_moved(i);
        o.vel = o.vel + n * (std::max(0.0f, c.speed) * body / (body + kObjectMass[o.kind]));
    };
    if (objg_use_) {
        objects_near(start, c.radius + kMaxObjectRadius + kDrift, true, [&](size_t i) {
            if (drifted) return;
            if ((c.pos - start).len2() > kDrift * kDrift) { drifted = true; return; }
            shove(i);
            next = i + 1;
        });
        if ((c.pos - start).len2() > kDrift * kDrift) drifted = true;
    }
    if (!objg_use_ || drifted)
        for (size_t i = next; i < objects_.size(); ++i) shove(i);
}

// ---------------------------------------------------------------------------
// Wearing (v20): a second carry slot on the body
// ---------------------------------------------------------------------------

void World::release_object(Object& o) {
    if (o.held_by != 0)
        for (auto& c : creatures_)
            if (c.id == o.held_by) {
                if (c.held == o.id) c.held = 0;
                if (c.worn == o.id) c.worn = 0;
            }
    o.held_by = 0;
}

// The body slot is pure physics: no rule knows what a pelt is for. Wear on
// with something in the mouth moves it onto the body; wear on with an empty
// mouth takes up the nearest loose thing at the feet; wear off lets it fall
// behind. Whatever is worn rides along (held_by stays the wearer, so
// nothing else treats it as loose), weighs by its mass and warms by its
// insulation (body_upkeep).
void World::act_body(Creature& c, const Vec2& fwd) {
    const bool on = cfg_.objects && cfg_.wearing && c.act[out::kWear] > 0.5f;
    if (c.worn != 0) {
        Object* o = find_object(c.worn);
        if (!o || !o->alive || o->held_by != c.id) { c.worn = 0; return; }
        const size_t oi = static_cast<size_t>(o - objects_.data());
        o->vel = {};
        if (on && drapes(object_props(*o))) {
            o->pos = clamp_to_world(c.pos, kObjectRadius[o->kind], nullptr);
        } else {
            o->held_by = 0;
            o->thrown_by = 0;
            o->pos = clamp_to_world(c.pos - fwd * (c.radius + kObjectRadius[o->kind]), kObjectRadius[o->kind], nullptr);
            c.worn = 0;
        }
        objg_moved(oi);
        return;
    }
    if (!on) return;
    if (c.held != 0) {
        Object* o = find_object(c.held);
        if (!o || !drapes(object_props(*o))) return;  // a stone stays in the mouth
        c.worn = c.held;
        c.held = 0;
        o->pos = clamp_to_world(c.pos, kObjectRadius[o->kind], nullptr);
        o->vel = {};
        objg_moved(static_cast<size_t>(o - objects_.data()));
        return;
    }
    Object* best = nullptr;
    float best_d2 = 1e9f;
    objects_near(c.pos, c.radius + kMaxObjectRadius, true, [&](size_t i) {
        Object& o = objects_[i];
        if (!o.alive || o.held_by != 0 || o.thrown_by != 0 || !drapes(object_props(o))) return;
        const float r = c.radius + kObjectRadius[o.kind];
        const float d2 = (o.pos - c.pos).len2();
        if (d2 < r * r && d2 < best_d2) { best_d2 = d2; best = &o; }
    });
    if (!best) return;
    best->held_by = c.id;
    best->vel = {};
    best->pos = clamp_to_world(c.pos, kObjectRadius[best->kind], nullptr);
    objg_moved(static_cast<size_t>(best - objects_.data()));
    c.worn = best->id;
}

void World::drop_pelt(Vec2 at) {
    if (!cfg_.objects) return;
    add_object(obj::kPelt, at + Vec2{rng_.normal(), rng_.normal()} * 0.3f);
    ++win_pelts_dropped_;
}

float World::coat_band_now() const {
    const float ease = cfg_.coat_band_days > 0.0f ? std::clamp((day() - cfg_.coat_band_from_day) / cfg_.coat_band_days, 0.0f, 1.0f) : 1.0f;
    return 1.0f + (cfg_.coat_band - 1.0f) * ease;
}

float World::worn_insulation(const Creature& c) const {
    if (c.worn == 0) return 0.0f;
    const Object* o = find_object(c.worn);
    return o ? object_props(*o).insulation * std::clamp(0.5f + 0.5f * o->condition, 0.0f, 1.0f) : 0.0f;
}

// A raw pelt rots fast unless used: worn or carried it dries and cures, and
// a cured one only wears out slowly, in use or lying about (faster on damp
// ground), so it can be put down for the summer and outlast its maker.
void World::age_soft_object(Object& o, float dt) {
    const float day = cfg_.seconds_per_day;
    const bool used = o.held_by != 0;
    float per_day;
    if (o.kind == obj::kPelt) {
        if (used && cfg_.pelt_cure_days > 0.0f) o.cure = std::min(1.0f, o.cure + dt / (cfg_.pelt_cure_days * day));
        const float raw = 1.0f / std::max(0.01f, cfg_.pelt_rot_days) * (used ? 0.5f : 1.0f);
        const float cured = used ? 1.0f / std::max(0.01f, cfg_.pelt_wear_days)
                                 : (0.6f + 0.8f * moisture(o.pos)) / std::max(0.01f, cfg_.pelt_cured_days);
        per_day = (1.0f - o.cure) * raw + o.cure * cured;
    } else {
        per_day = 1.0f / (std::max(0.01f, cfg_.fiber_rot_days) * (used ? 2.0f : 1.0f));
    }
    o.condition -= per_day * dt / day;
    if (o.condition <= 0.0f) {
        o.alive = false;
        enrich(o.pos, 0.01f);
        release_object(o);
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
        // A growing child loses and gains heat faster (a small body) and
        // runs colder; a relative pressed against it warms it more.
        const float young = 1.0f - growth(c);
        int touching = 0;
        float huddle = 0.0f;
        creature_hash_.query(c.pos, c.radius + 2.0f * cfg_.base_radius + 0.3f, [&](uint32_t idx) {
            const Creature& o = creatures_[idx];
            if (o.id == c.id) return;
            const float r = c.radius + o.radius + 0.3f;
            if ((o.pos - c.pos).len2() >= r * r) return;
            ++touching;
            huddle += young > 0.0f ? 1.0f + cfg_.kin_huddle * young * g.kinship(o.genome) : 1.0f;
        });
        if (young <= 0.0f) huddle = static_cast<float>(std::min(touching, 3));
        else if (touching > 3) huddle *= 3.0f / static_cast<float>(touching);
        const float fat_frac = fat_cap > 0.0f ? c.fat / fat_cap : 0.0f;
        const ShelterHere sh = shelter_at(c.pos);
        c.windbreak = sh.windbreak;
        c.enclosure = sh.enclosure;
        c.felt_temp = felt_temp(c.pos, sh);
        // A fire's radiant heat warms whoever is near it.
        if (fire_n_) {
            c.fire_heat = fire_heat_at(c.pos);
            c.felt_temp += cfg_.fire_warmth * c.fire_heat;
        }
        // The coat gene gives only a narrow band of warmth since v20 (eased
        // in); what is worn adds its insulation and holds the body's heat in.
        const float worn = worn_insulation(c);
        // Physical wetness (v22): rain and pond-wading soak exposed bodies;
        // cured pelts shed rain while raw fibre gets soggy; sun, wind and
        // fires dry the body.
        float waterproof = 0.0f;
        if (c.worn != 0)
            if (const Object* wo = find_object(c.worn)) {
                if (wo->kind == obj::kPelt) waterproof = 0.4f + 0.45f * wo->cure;
                else if (wo->kind == obj::kFiber) waterproof = 0.10f;
            }
        const float rain_exp = (cfg_.rain && rain_ > 0.0f) ? rain_ * (1.0f - sh.rain_cover) : 0.0f;
        const float wet_gain = (c.in_water ? 0.5f : 0.0f) + 0.14f * rain_exp * (1.0f - waterproof);
        const float dry_rate = (0.02f + 0.05f * light() + 0.04f * wind_strength_ + 0.35f * c.fire_heat) * (1.0f - 0.8f * rain_exp);
        c.wetness = std::clamp(c.wetness + (wet_gain - dry_rate) * dt, 0.0f, 1.0f);
        const float local_wind = cfg_.wind ? std::clamp(wind_strength_ * exposure(c.pos) * (1.0f - sh.windbreak), 0.0f, 1.0f) : 0.0f;
        const float wet_drop = cfg_.wet_chill * c.wetness * (0.4f + 0.6f * local_wind);
        const float target = c.felt_temp - wet_drop + (g.coat - 0.3f) * coat_band_now() + 0.3f * fat_frac + 0.2f * std::fabs(thrust) +
                             cfg_.huddle_warmth * huddle - cfg_.juvenile_cold * young + cfg_.wear_warmth * worn;
        float rate = cfg_.body_heat_rate * (1.0f + cfg_.juvenile_heat_loss * young);
        // Enclosed, a body loses its heat more slowly; so does a wrapped one.
        // Being wet speeds heat loss.
        if (target < c.body_temp)
            rate *= (1.0f - cfg_.heat_trap * sh.enclosure) * (1.0f - cfg_.wear_heat_hold * worn) * (1.0f + cfg_.wet_heat_loss * c.wetness);
        // How far outside comfort the body is: below -0.3 it pays extra to
        // keep warm, above 0.5 it thirsts faster.
        auto stress = [](float bt) { return std::max(0.0f, -0.3f - bt) + std::max(0.0f, bt - 0.5f); };
        const float stress_before = stress(c.body_temp);
        c.body_temp += (target - c.body_temp) * std::min(1.0f, rate * dt);
        c.body_temp = std::clamp(c.body_temp, -1.5f, 1.5f);
        // Relief is felt (v19): a stressed body that warms or cools toward
        // comfort feels a little good, one that gets worse a little bad. Only
        // lifetime learning uses it, so a learner can find shade, a windbreak
        // or a fire within its life. Zero while comfortable.
        if (cfg_.thermal_comfort_reward != 0.0f) {
            const float eased = stress_before - stress(c.body_temp);
            if (eased != 0.0f) c.brain.feel(cfg_.thermal_comfort_reward * eased);
        }
        if (c.body_temp < -0.3f) extra_cost += cfg_.cold_cost * (-0.3f - c.body_temp) * fade * (1.0f - 0.6f * c.torpor);
        // Too cold for too long hurts.
        if (cfg_.shelter && c.body_temp < cfg_.frost_temp) c.health -= cfg_.frost_dps * (cfg_.frost_temp - c.body_temp) * fade * winter_ramp() * dt;
    }

    // Flames burn.
    c.in_fire = false;
    if (fire_n_) {
        const float f = flames_at(c.pos, c.radius);
        if (f > 0.15f) {
            c.in_fire = true;
            c.health -= cfg_.burn_dps * f * dt;
            c.pain = 1.0f;
            if (cfg_.temperature) c.body_temp = std::min(1.5f, c.body_temp + f * dt);
        }
    }
    // A seed eaten with a fruit passes after a while, wherever the creature is.
    if (c.gut_s > 0.0f) {
        c.gut_s -= dt;
        if (c.gut_s <= 0.0f) sprout_gut_seed(c);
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
    if (c.worn != 0)
        if (const Object* o = find_object(c.worn)) extra_cost += cfg_.wear_cost * object_props(*o).mass / std::max(0.1f, cfg_.base_metabolism);
    // Returned as a share of base metabolism.
    c.energy -= extra_cost * cfg_.base_metabolism * std::pow(body_size(c), 1.5f) * dt;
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
