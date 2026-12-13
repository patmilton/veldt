// Place memory (Milestone 2.6 Pass 2, save format v21).
//
// Each creature remembers three spots from its own life: home (where it
// rested warm and sheltered, at first where it was born), a meal (where it
// last ate, or drank while thirsty) and danger (where it was bitten, burnt
// or frostbitten). A spot is kept as a place in the world, which amounts to
// path integration: it moves with the body exactly. On top, it drifts a
// little with every step taken, in a direction that wanders every few
// seconds (a hash of creature, slot and time, so the world's random stream
// is untouched), and its salience fades unless the experience repeats.
// What the brain does with the senses (in::kPlace0) is up to evolution and
// learning: no rule sends anyone home.

#include <algorithm>
#include <cmath>

#include "veldt/world.hpp"

namespace veldt {

namespace {

uint64_t mix(uint64_t z) {
    z += 0x9e3779b97f4a7c15ull;
    z = (z ^ (z >> 30)) * 0xbf58476d1ce4e5b9ull;
    z = (z ^ (z >> 27)) * 0x94d049bb133111ebull;
    return z ^ (z >> 31);
}

// Strength of each experience (0..1). A stronger one moves the spot further
// toward here and leaves it at least this salient.
constexpr float kRestWarm = 0.5f;   // per tick of sheltered or fireside rest
constexpr float kMeal = 0.5f;
constexpr float kDrink = 0.4f;      // drinking while thirsty
constexpr float kBitten = 1.0f;
constexpr float kBurnt = 1.0f;
constexpr float kFrost = 0.6f;
constexpr float kForgotten = 0.02f; // below this a memory is gone
constexpr float kTwoPi = 6.28318530718f;

}  // namespace

void World::imprint(Creature& c, int slot, float strength) {
    float* p = &c.place[static_cast<size_t>(3 * slot)];
    const float sal = p[2];
    const float w = sal <= 0.0f ? 1.0f : strength / (sal + strength);
    p[0] += (c.pos.x - p[0]) * w;
    p[1] += (c.pos.y - p[1]) * w;
    p[2] = std::max(sal, strength);
}

void World::remember_place(uint64_t id, int slot, Vec2 spot, float salience) {
    if (slot < 0 || slot >= place::kSlots) return;
    if (Creature* c = find_creature(id)) {
        c->place[static_cast<size_t>(3 * slot)] = spot.x;
        c->place[static_cast<size_t>(3 * slot + 1)] = spot.y;
        c->place[static_cast<size_t>(3 * slot + 2)] = salience;
    }
}

void World::update_place(Creature& c, float dt) {
    // Fading and drift.
    const float keep = std::exp(-dt / std::max(1.0f, cfg_.place_fade_days * cfg_.seconds_per_day));
    const float walked = std::fabs(c.speed) * dt;
    const uint64_t epoch = tick_ / static_cast<uint64_t>(std::max(1.0f, 4.0f * cfg_.ticks_per_second));
    for (int s = 0; s < place::kSlots; ++s) {
        float* p = &c.place[static_cast<size_t>(3 * s)];
        if (p[2] <= 0.0f) continue;
        p[2] *= keep;
        if (p[2] < kForgotten) { p[0] = p[1] = p[2] = 0.0f; continue; }
        if (walked > 0.0f && cfg_.place_drift > 0.0f) {
            const uint64_t h = mix(c.id * 8u + static_cast<uint64_t>(s) + mix(epoch));
            const float a = static_cast<float>(h >> 40) * (kTwoPi / 16777216.0f);
            const Vec2 step = Vec2::from_angle(a) * (cfg_.place_drift * walked);
            p[0] += step.x;
            p[1] += step.y;
        }
    }
    // Experiences.
    const bool resting = c.act[out::kRest] > 0.5f;
    if (resting && (c.enclosure >= 0.4f || (c.fire_heat > 0.15f && c.felt_temp < 0.0f))) imprint(c, place::kHome, kRestWarm);
    if (c.ate) imprint(c, place::kMeal, kMeal);
    else if (c.drank && c.hydration < 0.7f) imprint(c, place::kMeal, kDrink);
    if (c.in_fire) imprint(c, place::kDanger, kBurnt);
    else if (c.pain > 0.9f) imprint(c, place::kDanger, kBitten);
    else if (cfg_.shelter && c.body_temp < cfg_.frost_temp) imprint(c, place::kDanger, kFrost);
}

}  // namespace veldt
