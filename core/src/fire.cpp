// Fire (save format v14): ground fuel and flames on a fine grid, lightning,
// sparks, spread with wind and dryness, burning branches and trees, hot
// stones, cooking, roasting, ash, radiant heat and smoke.
//
// Nothing here is a behaviour. Fire is a physical process; whatever
// creatures do with it (keep away, warm up beside it, eat what it cooked,
// carry a burning branch) is up to their brains.

#include <algorithm>
#include <cmath>

#include "veldt/world.hpp"

namespace veldt {

namespace {
constexpr float kIgnite = 0.6f;    // an object this hot catches fire if it can burn
constexpr float kNewFlame = 0.3f;  // a freshly lit cell
constexpr int kSmokeBlock = 4;     // smoke and glow are summed over blocks of 4 x 4 cells
constexpr float kTwoPi = 6.28318530718f;
constexpr float kAutumnStorms = 0.4f;  // dry autumn storms, relative to midsummer
constexpr float kColdStorms = 0.1f;    // a rare dry storm in a cold spell
constexpr int kFallingLimbs = 2;
constexpr float kStoneCover = 0.15f;   // share of a fire cell's grass one stone lying in it smothers
constexpr float kStoneBlock = 0.6f;    // flames do not pass this close to a stone (radius 0.45)
constexpr int kHearthRays = 16;        // directions a burning branch's flames can lick out along
constexpr float kHearthReach = 2.5f;   // how far they reach

// Is the way from p along direction a blocked by a loose stone or boulder?
bool stone_on_ray(const std::vector<Object>& objects, const std::vector<Boulder>& boulders, Vec2 p, Vec2 dir) {
    for (const auto& o : objects) {
        if (o.kind != obj::kStone || o.held_by != 0 || !o.alive) continue;
        const Vec2 d = o.pos - p;
        const float along = d.dot(dir);
        if (along <= 0.0f || along > kHearthReach) continue;
        const float off = d.x * dir.y - d.y * dir.x;
        if (std::fabs(off) < 0.45f + 0.1f) return true;  // stone radius plus a little
    }
    for (const auto& b : boulders) {
        const Vec2 d = b.pos - p;
        const float along = d.dot(dir);
        if (along <= 0.0f || along > kHearthReach + b.radius) continue;
        const float off = d.x * dir.y - d.y * dir.x;
        if (std::fabs(off) < b.radius + 0.1f) return true;
    }
    return false;
}
}  // namespace

// Grass cannot grow under stones or boulders: each stone lying loose in a fire
// cell smothers part of its fuel, so a row of stones is a firebreak.
std::vector<float> World::stone_cover() const {
    std::vector<float> cover(static_cast<size_t>(fire_n_ * fire_n_), 0.0f);
    for (const auto& o : objects_)
        if (o.kind == obj::kStone && o.held_by == 0 && o.alive) {
            float& c = cover[static_cast<size_t>(fire_cell_of(o.pos))];
            c = std::min(1.0f, c + kStoneCover);
        }
    for (const auto& b : boulders_) {
        float& c = cover[static_cast<size_t>(fire_cell_of(b.pos))];
        c = std::min(1.0f, c + 0.6f);
    }
    return cover;
}

// Share of the ground around a burning thing its flames can reach: stones or
// boulders all round (a hearth / alcove) keep them off the grass.
float World::hearth_open(Vec2 p) const {
    int open = 0;
    for (int k = 0; k < kHearthRays; ++k)
        open += !stone_on_ray(objects_, boulders_, p, Vec2::from_angle(kTwoPi * (static_cast<float>(k) + 0.5f) / kHearthRays));
    return static_cast<float>(open) / kHearthRays;
}

// Wood burns fast in warm, dry air and smoulders slowly in the cold: a
// branch that burns two minutes in summer glows for about five in winter.
float World::smoulder_rate() const { return 0.4f + 0.6f * std::clamp(0.5f + 0.5f * warmth(), 0.0f, 1.0f); }

void World::init_fire() {
    fuel_.clear();
    flame_.clear();
    heat_.clear();
    fire_src_.clear();
    smoke_src_.clear();
    fire_n_ = 0;
    fire_timer_ = 0.0f;
    if (!cfg_.fire) return;
    fire_n_ = std::max(8, cfg_.fire_cells);
    const size_t n = static_cast<size_t>(fire_n_ * fire_n_);
    fuel_.assign(n, 0.0f);
    flame_.assign(n, 0.0f);
    const float cell = cfg_.world_size / static_cast<float>(fire_n_);
    for (int j = 0; j < fire_n_; ++j)
        for (int i = 0; i < fire_n_; ++i) {
            const Vec2 c{(static_cast<float>(i) + 0.5f) * cell, (static_cast<float>(j) + 0.5f) * cell};
            // Grass and litter: thickest on lush ground, none in water.
            fuel_[static_cast<size_t>(j * fire_n_ + i)] = in_water(c) ? 0.0f : 0.3f + 0.7f * lushness(c);
        }
    rebuild_fire_sources();
}

void World::set_fire(bool on) {
    cfg_.fire = on;
    if (!on) {
        init_fire();  // clears everything
        for (auto& o : objects_) o.heat = 0.0f;
        for (auto& t : trees_) t.burning_s = 0.0f;
    } else if (!fire_n_) {
        init_fire();
    }
}

int World::fire_cell_of(Vec2 p) const {
    if (!fire_n_) return -1;
    const float cell = cfg_.world_size / static_cast<float>(fire_n_);
    const int i = std::clamp(static_cast<int>(p.x / cell), 0, fire_n_ - 1);
    const int j = std::clamp(static_cast<int>(p.y / cell), 0, fire_n_ - 1);
    return j * fire_n_ + i;
}

float World::dryness(Vec2 p) const {
    // Dry soil burns; wet soil does not. Winter is damp.
    const float m = moisture(p);
    const float wet = cfg_.fire_dry_moisture;
    float d = std::clamp((wet - m) / 0.3f, 0.0f, 1.0f);
    d *= 1.0f - 0.5f * std::max(0.0f, -warmth());
    return d;
}

float World::fire_heat_at(Vec2 p) const {
    if (!fire_n_ || heat_.empty()) return 0.0f;
    // Bilinear between cell centres.
    const float cell = cfg_.world_size / static_cast<float>(fire_n_);
    const float gx = std::clamp(p.x / cell - 0.5f, 0.0f, static_cast<float>(fire_n_ - 1) - 1e-3f);
    const float gy = std::clamp(p.y / cell - 0.5f, 0.0f, static_cast<float>(fire_n_ - 1) - 1e-3f);
    const int i = static_cast<int>(gx), j = static_cast<int>(gy);
    const float fx = gx - static_cast<float>(i), fy = gy - static_cast<float>(j);
    auto at = [&](int a, int b) { return heat_[static_cast<size_t>(b * fire_n_ + a)]; };
    const float top = at(i, j) + (at(i + 1, j) - at(i, j)) * fx;
    const float bot = at(i, j + 1) + (at(i + 1, j + 1) - at(i, j + 1)) * fx;
    return std::clamp(top + (bot - top) * fy, 0.0f, 1.0f);
}

bool World::ignite(Vec2 p) {
    if (!fire_n_) return false;
    // A tree is the tallest thing around: lightning finds it first.
    for (auto& t : trees_) {
        if (t.burning_s > 0.0f || (t.pos - p).len2() > t.radius * t.radius) continue;
        t.burning_s = cfg_.tree_burn_s;
        return true;
    }
    const int k = fire_cell_of(p);
    if (k < 0 || in_water(p) || fuel_[static_cast<size_t>(k)] * dryness(p) < 0.02f) return false;
    if (flame_[static_cast<size_t>(k)] < kNewFlame) flame_[static_cast<size_t>(k)] = kNewFlame;
    return true;
}

bool World::spark(Vec2 p) {
    ++win_sparks_;
    if (!fire_n_) return false;
    // Tinder first (v22 tuning): a stone spark readily lights dry fibre or
    // dead wood right beside it (creating a localized campfire on damp ground,
    // trampled dirt, or inside a hearth/alcove) rather than instantly setting
    // whole grass cells ablaze.
    for (auto& o : objects_) {
        if (!o.alive || o.fuel_s <= 0.0f || o.heat >= kIgnite || (o.pos - p).len2() > 1.2f * 1.2f) continue;
        if (in_water(o.pos)) continue;
        const float p_catch = (o.kind == obj::kFiber ? 0.55f : 0.35f) * curriculum();
        if (rng_.chance(p_catch)) {
            o.heat = 1.0f;
            ++win_spark_fires_;
            return true;
        }
        break;
    }
    // Bare ground grass only catches directly from a spark when bone-dry
    // (midsummer / drought), keeping wildfires real without turning every
    // stone strike into a blaze.
    const int k = fire_cell_of(p);
    if (k >= 0 && !in_water(p) && flame_[static_cast<size_t>(k)] <= 0.0f) {
        const float dry = dryness(p);
        const float tinder = fuel_[static_cast<size_t>(k)] * dry * curriculum();
        if (dry > 0.55f && tinder > 0.1f && rng_.chance(cfg_.spark_ignite * 0.25f * tinder * tinder)) {
            flame_[static_cast<size_t>(k)] = kNewFlame;
            ++win_spark_fires_;
            return true;
        }
    }
    return false;
}

bool World::light_object(uint64_t id) {
    Object* o = find_object(id);
    if (!fire_n_ || !o || o->fuel_s <= 0.0f || in_water(o->pos)) return false;
    o->heat = 1.0f;
    return true;
}

void World::update_fire(float dt) {
    if (!fire_n_) return;
    const float cell = cfg_.world_size / static_cast<float>(fire_n_);
    auto centre = [&](int i, int j) { return Vec2{(static_cast<float>(i) + 0.5f) * cell, (static_cast<float>(j) + 0.5f) * cell}; };
    // 0. Grass under stones/boulders and along heavily trodden desire paths is
    //    smothered, so stone rows and worn camps act as firebreaks.
    std::vector<float> cover = stone_cover();
    if (trail_n_ == fire_n_ && trampling_.size() == cover.size())
        for (size_t k = 0; k < cover.size(); ++k) cover[k] = std::max(cover[k], trampling_[k] * 0.85f);
    for (size_t k = 0; k < fuel_.size(); ++k) fuel_[k] = std::min(fuel_[k], 1.0f - cover[k]);
    std::vector<int> first(fuel_.size(), -1), next_stone;
    std::vector<Vec2> stones;
    for (const auto& o : objects_)
        if (o.kind == obj::kStone && o.held_by == 0 && o.alive) {
            const size_t k = static_cast<size_t>(fire_cell_of(o.pos));
            stones.push_back(o.pos);
            next_stone.push_back(first[k]);
            first[k] = static_cast<int>(stones.size()) - 1;
        }
    auto stone_between = [&](int i, int j, Vec2 a, Vec2 b) {
        const Vec2 ab = b - a;
        const float len2 = ab.len2();
        for (const auto& br : boulders_) {
            const float t = std::clamp((br.pos - a).dot(ab) / len2, 0.0f, 1.0f);
            const float r = br.radius + 0.15f;
            if ((a + ab * t - br.pos).len2() < r * r) return true;
        }
        if (stones.empty()) return false;
        for (int cj = std::max(0, j - 1); cj <= std::min(fire_n_ - 1, j + 1); ++cj)
            for (int ci = std::max(0, i - 1); ci <= std::min(fire_n_ - 1, i + 1); ++ci)
                for (int s = first[static_cast<size_t>(cj * fire_n_ + ci)]; s >= 0; s = next_stone[static_cast<size_t>(s)]) {
                    const Vec2 p = stones[static_cast<size_t>(s)];
                    const float t = std::clamp((p - a).dot(ab) / len2, 0.0f, 1.0f);
                    if ((a + ab * t - p).len2() < kStoneBlock * kStoneBlock) return true;
                }
        return false;
    };

    // 1. Lightning: mostly summer storms, more in a drought, and some dry
    //    autumn storms as the year turns cold. Now and then even a dry cold
    //    spell brings one. Held back while a new world's first creatures
    //    find their feet.
    {
        const float phase = kTwoPi * year_phase();
        const float autumn = cfg_.seasons ? std::max(0.0f, -std::cos(phase)) * std::max(0.0f, 1.0f + std::sin(phase)) : 0.0f;
        const float storm = (std::max(0.0f, warmth()) * (year_event_ == 1 ? 2.0f : 1.0f) + kAutumnStorms * autumn + kColdStorms * std::max(0.0f, -warmth())) * curriculum();
        if (storm > 0.0f && rng_.chance(cfg_.lightning_rate * storm * dt)) {
            const Vec2 p{rng_.range(0.0f, cfg_.world_size), rng_.range(0.0f, cfg_.world_size)};
            bool lit = false;
            for (auto& t : trees_)
                if (t.burning_s <= 0.0f && (t.pos - p).len2() <= t.radius * t.radius) {
                    if (rng_.chance(0.6f * (1.0f - 0.5f * std::clamp(t.plant[plant::kHardiness], 0.0f, 1.0f)))) {
                        t.burning_s = cfg_.tree_burn_s;
                        lit = true;
                    }
                    break;
                }
            const int k = fire_cell_of(p);
            if (!lit && !in_water(p) && rng_.chance(std::min(1.0f, 2.0f * fuel_[static_cast<size_t>(k)] * dryness(p)))) {
                flame_[static_cast<size_t>(k)] = std::max(flame_[static_cast<size_t>(k)], kNewFlame);
                lit = true;
            }
            if (lit) ++win_lightning_fires_;
        }
    }

    // 2. Burning objects and trees light the ground under them.
    for (const auto& o : objects_) {
        if (o.fuel_s <= 0.0f || o.heat < kIgnite) continue;
        const int k = fire_cell_of(o.pos);
        if (flame_[static_cast<size_t>(k)] > 0.0f || in_water(o.pos)) continue;
        const float tinder = fuel_[static_cast<size_t>(k)] * dryness(o.pos);
        if (tinder <= 0.02f) continue;
        const float open = hearth_open(o.pos);
        if (open > 0.0f && rng_.chance(std::min(1.0f, 0.3f * tinder * open * open * dt))) {
            flame_[static_cast<size_t>(k)] = kNewFlame;
            ++win_cells_ignited_;
        }
    }
    for (const auto& t : trees_) {
        if (t.burning_s <= 0.0f) continue;
        const int k = fire_cell_of(t.pos);
        if (flame_[static_cast<size_t>(k)] <= 0.0f && fuel_[static_cast<size_t>(k)] > 0.05f) {
            flame_[static_cast<size_t>(k)] = kNewFlame;
            ++win_cells_ignited_;
        }
    }

    // 3. Flames eat fuel, leave ash and spread to dry, fuelled neighbours,
    //    readily downwind and hardly upwind. Computed into a copy so the
    //    sweep order does not bias the spread.
    const Vec2 wv = wind();
    std::vector<float> next = flame_;
    for (int j = 0; j < fire_n_; ++j)
        for (int i = 0; i < fire_n_; ++i) {
            const size_t k = static_cast<size_t>(j * fire_n_ + i);
            const float f = flame_[k];
            const Vec2 c = centre(i, j);
            if (f <= 0.0f) {
                // Grass grows back, fastest on lush ground.
                fuel_[k] = std::min(1.0f - cover[k], fuel_[k] + cfg_.fuel_regrow * lushness(c) * (1.0f - fuel_[k]) * dt);
                if (in_water(c)) fuel_[k] = 0.0f;
                continue;
            }
            const float burnt = std::min(fuel_[k], cfg_.fuel_burn_rate * f * dt);
            fuel_[k] -= burnt;
            enrich(c, cfg_.ash_fertility * burnt);
            const float dry = dryness(c);
            if (fuel_[k] <= 0.02f || dry <= 0.02f) { next[k] = 0.0f; continue; }  // burnt out, or too damp to go on
            // Rain damps exposed flames, while fires sheltered under alcoves or
            // tight enclosures survive the storm (v22).
            float nf = std::clamp(std::min(1.0f, 2.5f * fuel_[k]) * (0.4f + 0.6f * dry), 0.15f, 1.0f);
            if (rain_ > 0.05f) {
                const float cover_here = shelter_at(c).rain_cover;
                if (cover_here < 0.45f) {
                    nf = std::max(0.0f, f - cfg_.rain_fire_damp * rain_ * (1.0f - cover_here) * dt);
                    if (nf < 0.08f) { next[k] = 0.0f; continue; }
                }
            }
            next[k] = nf;
            for (int dj = -1; dj <= 1; ++dj)
                for (int di = -1; di <= 1; ++di) {
                    if (!di && !dj) continue;
                    const int ni = i + di, nj = j + dj;
                    if (ni < 0 || nj < 0 || ni >= fire_n_ || nj >= fire_n_) continue;
                    const size_t nk = static_cast<size_t>(nj * fire_n_ + ni);
                    if (flame_[nk] > 0.0f || next[nk] > 0.0f) continue;
                    const Vec2 nc = centre(ni, nj);
                    const float tinder = fuel_[nk] * dryness(nc);
                    if (tinder < 0.05f || stone_between(i, j, c, nc)) continue;
                    const float diag = (di && dj) ? 0.7f : 1.0f;
                    const Vec2 dir = Vec2{static_cast<float>(di), static_cast<float>(dj)} * (diag < 1.0f ? 0.70710678f : 1.0f);
                    const float along = dir.dot(wv);
                    const float wf = std::max(0.1f, 1.0f + cfg_.fire_wind * std::max(0.0f, along) - 1.5f * std::max(0.0f, -along));
                    if (rng_.chance(std::min(1.0f, cfg_.fire_spread * f * tinder * tinder * 2.0f * wf * diag * dt))) {
                        next[nk] = kNewFlame;
                        ++win_cells_ignited_;
                    }
                }
        }
    flame_.swap(next);

    // 4. Objects heat up in fire and cool after. Branches catch and burn
    //    away; stones hold their heat (and glowing hearth stones can rekindle
    //    dry wood laid beside them); fruit cooks; nuts roast open.
    std::vector<Vec2> burning;
    std::vector<Vec2> hot_stones;
    for (const auto& o : objects_) {
        if (!o.alive) continue;
        if (o.fuel_s > 0.0f && o.heat >= kIgnite) burning.push_back(o.pos);
        else if (o.kind == obj::kStone && o.held_by == 0 && o.heat >= cfg_.ember_rekindle_heat) hot_stones.push_back(o.pos);
    }
    for (auto& t : trees_)
        if (t.burning_s > 0.0f) burning.push_back(t.pos);
    for (auto& o : objects_) {
        if (!o.alive) continue;
        float around = flame_[static_cast<size_t>(fire_cell_of(o.pos))];
        for (const Vec2& b : burning) {
            const float d2 = (b - o.pos).len2();
            if (d2 > 1e-6f && d2 < 1.3f * 1.3f) around = std::max(around, 0.8f);
        }
        if (o.fuel_s > 0.0f) {
            for (const Vec2& hs : hot_stones) {
                if ((hs - o.pos).len2() < 1.25f * 1.25f) around = std::max(around, 0.72f);
            }
        }
        const bool wet = in_water(o.pos);
        const bool rained_on = !wet && rain_ > 0.25f && shelter_at(o.pos).rain_cover < 0.45f;
        if (wet) around = 0.0f;
        if (o.fuel_s > 0.0f) {  // wood or fibre
            if (o.heat >= kIgnite && !wet) {
                if (rained_on && rng_.chance(std::min(1.0f, cfg_.rain_fire_damp * rain_ * dt))) {
                    o.heat = 0.3f;  // rain douses an exposed burning branch
                    continue;
                }
                o.heat = 1.0f;
                const float hearth = (o.held_by == 0 && hearth_open(o.pos) < 0.75f) ? cfg_.hearth_smoulder_factor : 1.0f;
                o.fuel_s -= dt * smoulder_rate() * hearth;
                if (o.fuel_s <= 0.0f) {
                    o.alive = false;  // burnt to ash
                    enrich(o.pos, 0.05f);
                    release_object(o);
                }
            } else {
                o.heat = wet ? 0.0f : o.heat + (around - o.heat) * std::min(1.0f, dt / 4.0f);
            }
            continue;
        }
        // Everything else warms toward the fire around it and cools slowly
        // (stones slowest).
        if (around > o.heat) o.heat += (around - o.heat) * std::min(1.0f, dt / (o.kind == obj::kStone ? 20.0f : 5.0f));
        else o.heat -= o.heat * std::min(1.0f, dt / (wet ? 5.0f : o.kind == obj::kStone ? cfg_.stone_cool_s : 30.0f));
        if ((o.kind == obj::kFruit || o.kind == obj::kMeat || o.kind == obj::kTuber || o.kind == obj::kCarcass) &&
            o.heat > 0.5f && cfg_.cooking) {
            o.cooked = 1;
        }
        // Gentle fireside warmth (not directly burning in flames) smoke-cures
        // meat chunks, fruit and tubers so they last through winter (v22).
        if ((o.kind == obj::kMeat || o.kind == obj::kFruit || o.kind == obj::kTuber) &&
            around < 0.35f && (o.heat >= 0.2f || fire_heat_at(o.pos) >= 0.15f)) {
            o.cure = std::min(1.0f, o.cure + dt / (0.15f * cfg_.seconds_per_day));
        }
        if (o.kind == obj::kNut && o.heat > 0.5f && o.held_by == 0) {
            // The shell splits in the heat and the kernel falls out roasted.
            const size_t before = food_.size();
            smash_nut(o);
            if (cfg_.cooking)
                for (size_t k = before; k < food_.size(); ++k) food_[k].kind |= food::kCooked;
            ++win_nuts_roasted_;
            continue;
        }
        if ((o.kind == obj::kFruit || o.kind == obj::kMeat || o.kind == obj::kTuber) &&
            around > 0.3f && o.held_by == 0 && rng_.chance(cfg_.burn_up_rate * around * dt)) {
            o.alive = false;
        }
    }

    // 5. Trees catch from flames below; a burning tree burns out and dies,
    //    unless it is hardy (and lucky).
    for (auto& t : trees_) {
        const int k = fire_cell_of(t.pos);
        const float f = flame_[static_cast<size_t>(k)];
        const float hardy = std::clamp(t.plant[plant::kHardiness], 0.0f, 1.0f);
        if (t.burning_s <= 0.0f) {
            if (f > 0.4f && rng_.chance(std::min(1.0f, 0.15f * f * (1.0f - 0.6f * hardy) * (0.3f + 0.7f * dryness(t.pos)) * dt)))
                t.burning_s = cfg_.tree_burn_s;
            continue;
        }
        t.burning_s -= dt * smoulder_rate();
        t.hanging = 0.0f;
        if (t.burning_s <= 0.0f) {
            t.burning_s = 0.0f;
            // Its dead limbs come down still burning, and glow on as embers.
            if (cfg_.objects)
                for (int limb = 0; limb < kFallingLimbs; ++limb) {
                    const Vec2 at = t.pos + Vec2::from_angle(rng_.range(-3.14159265f, 3.14159265f)) * rng_.range(0.3f, t.radius);
                    if (in_water(at)) continue;
                    add_object(obj::kBranch, at);
                    objects_.back().heat = 1.0f;
                    objects_.back().fuel_s = 0.5f * cfg_.branch_burn_s;
                }
            if (rng_.chance(1.0f - 0.7f * hardy)) {
                t.alive = false;
                enrich(t.pos, 0.2f);
                ++win_trees_died_;
            }
        }
    }
    std::erase_if(trees_, [](const Tree& t) { return !t.alive; });

    // 6. Food lying in flames cooks, and some burns away.
    for (auto& fd : food_) {
        if (!fd.alive) continue;
        const float f = flame_[static_cast<size_t>(fire_cell_of(fd.pos))];
        if (f <= 0.1f) continue;
        if (cfg_.cooking && !(fd.kind & food::kCooked) && rng_.chance(std::min(1.0f, 0.5f * f * dt))) fd.kind |= food::kCooked;
        if (rng_.chance(cfg_.burn_up_rate * f * dt)) fd.alive = false;
    }

}

void World::rebuild_fire_sources() {
    fire_src_.clear();
    smoke_src_.clear();
    if (!fire_n_) return;
    const float cell = cfg_.world_size / static_cast<float>(fire_n_);
    for (int j = 0; j < fire_n_; ++j)
        for (int i = 0; i < fire_n_; ++i) {
            const float f = flame_[static_cast<size_t>(j * fire_n_ + i)];
            if (f > 0.0f) fire_src_.push_back({{(static_cast<float>(i) + 0.5f) * cell, (static_cast<float>(j) + 0.5f) * cell}, f});
        }
    for (const auto& o : objects_) {
        if (!o.alive || o.heat < 0.05f) continue;
        // A burning branch is a small fire; a hot stone a gentle stove.
        fire_src_.push_back({o.pos, o.fuel_s > 0.0f && o.heat >= kIgnite ? 0.8f : 0.4f * o.heat});
    }
    for (const auto& t : trees_)
        if (t.burning_s > 0.0f) fire_src_.push_back({t.pos, 1.5f});

    // Radiant heat at each cell centre.
    heat_.assign(static_cast<size_t>(fire_n_ * fire_n_), 0.0f);
    const float R = cfg_.fire_heat_range;
    const int reach = static_cast<int>(std::ceil(R / cell)) + 1;
    for (const auto& s : fire_src_) {
        const int ci = static_cast<int>(s.pos.x / cell), cj = static_cast<int>(s.pos.y / cell);
        for (int j = std::max(0, cj - reach); j <= std::min(fire_n_ - 1, cj + reach); ++j)
            for (int i = std::max(0, ci - reach); i <= std::min(fire_n_ - 1, ci + reach); ++i) {
                const Vec2 c{(static_cast<float>(i) + 0.5f) * cell, (static_cast<float>(j) + 0.5f) * cell};
                const float d = (c - s.pos).len();
                if (d >= R) continue;
                const float k = 1.0f - d / R;
                heat_[static_cast<size_t>(j * fire_n_ + i)] += s.heat * k * k;
            }
    }
    // Smoke and glow: flames summed over coarse blocks, so a big fire costs
    // the senses no more than a small one.
    const int nb = (fire_n_ + kSmokeBlock - 1) / kSmokeBlock;
    std::vector<float> sum(static_cast<size_t>(nb * nb), 0.0f);
    std::vector<Vec2> at(static_cast<size_t>(nb * nb));
    for (const auto& s : fire_src_) {
        if (s.heat < 0.15f) continue;  // a warm stone gives no smoke
        const int bi = std::clamp(static_cast<int>(s.pos.x / (cell * kSmokeBlock)), 0, nb - 1);
        const int bj = std::clamp(static_cast<int>(s.pos.y / (cell * kSmokeBlock)), 0, nb - 1);
        const size_t b = static_cast<size_t>(bj * nb + bi);
        at[b] += s.pos * s.heat;
        sum[b] += s.heat;
    }
    for (size_t b = 0; b < sum.size(); ++b)
        if (sum[b] > 0.0f) smoke_src_.push_back({at[b] * (1.0f / sum[b]), sum[b]});
}

void World::fire_senses(const Creature& c, std::array<float, kInputs>& x) const {
    if (!fire_n_) return;
    x[in::kRadiantHeat] = std::clamp(c.fire_heat, 0.0f, 1.0f);
    if (c.held != 0)
        for (const auto& o : objects_)
            if (o.id == c.held) { x[in::kHeldHeat] = std::clamp(o.heat, 0.0f, 1.0f); break; }
    if (smoke_src_.empty()) return;
    const Vec2 fwd = Vec2::from_angle(c.heading);
    const Vec2 left{-fwd.y, fwd.x};
    // Smoke drifts downwind: smelled as if from further downwind than the
    // flames themselves.
    const Vec2 drift = wind() * (3.0f * cfg_.wind_scent);
    const float R = cfg_.smoke_range;
    const float glow_range = 2.0f * sight_range(c.genome);
    const float half_fov = c.genome.fov * 0.5f;
    float sl = 0.0f, sr = 0.0f, gl = 0.0f, gr = 0.0f;
    for (const auto& s : smoke_src_) {
        const Vec2 d = s.pos + drift - c.pos;
        const float dist = std::sqrt(d.len2());
        if (dist < R) {
            const float strength = s.heat * (1.0f - dist / R);
            const float side = dist > 1e-4f ? d.dot(left) / dist : 0.0f;
            const float ahead = dist > 1e-4f ? d.dot(fwd) / dist : 1.0f;
            const float lean = ahead > 0.0f ? side : (side >= 0.0f ? 1.0f : -1.0f);
            sl += strength * 0.5f * (1.0f + lean);
            sr += strength * 0.5f * (1.0f - lean);
        }
        // Flames glow: seen ahead by side (bilateral since v22), from twice as
        // far as ordinary sight, by night as well as by day.
        const Vec2 g = s.pos - c.pos;
        const float gd = std::sqrt(g.len2());
        if (gd < glow_range && std::fabs(std::atan2(g.dot(left), g.dot(fwd))) < half_fov) {
            const float v = std::min(1.0f, s.heat) * (1.0f - gd / glow_range);
            const float side = gd > 1e-4f ? std::clamp(g.dot(left) / gd, -1.0f, 1.0f) : 0.0f;
            gl = std::max(gl, v * 0.5f * (1.0f + side));
            gr = std::max(gr, v * 0.5f * (1.0f - side));
        }
    }
    x[in::kSmokeLeft] = std::tanh(0.5f * sl);
    x[in::kSmokeRight] = std::tanh(0.5f * sr);
    x[in::kFireGlowLeft] = gl;
    x[in::kFireGlowRight] = gr;
}

float World::flames_at(Vec2 p, float r) const {
    if (!fire_n_) return 0.0f;
    float f = flame_[static_cast<size_t>(fire_cell_of(p))];
    for (const auto& o : objects_)
        if (o.held_by == 0 && o.fuel_s > 0.0f && o.heat >= kIgnite && (o.pos - p).len2() < (r + 0.6f) * (r + 0.6f)) f = std::max(f, 0.6f);
    for (const auto& t : trees_)
        if (t.burning_s > 0.0f && (t.pos - p).len2() < t.radius * t.radius) f = std::max(f, 1.0f);
    return f;
}

void World::sprout_gut_seed(Creature& c) {
    c.gut_s = 0.0f;
    const auto seed = c.gut_seed;
    c.gut_seed = {};
    enrich(c.pos, cfg_.dung_fertility);
    if (!cfg_.trees || seed[plant::kGrowth] <= 0.0f || in_water(c.pos)) return;
    int fruit_trees = 0;
    for (const auto& t : trees_) {
        if ((t.pos - c.pos).len2() < 36.0f) return;
        fruit_trees += t.kind == tree::kFruitTree;
    }
    // Fruit trees compete for room with each other, not with the nut trees
    // of the open ground (which can fill max_trees by themselves).
    if (fruit_trees >= cfg_.max_fruit_trees) return;
    if (!rng_.chance(cfg_.seed_sprout_chance * lushness(c.pos))) return;
    trees_.push_back(seedling(c.pos, tree::kFruitTree, seed));
    ++win_sprouted_;
    ++win_seeds_carried_;
}

}  // namespace veldt
