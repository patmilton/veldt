#pragma once
// Grazers: small herd animals that eat plant food. Background wildlife on
// the same small, cheap brain as wolves (WolfGenome / WolfBrain), with their
// own senses: food ahead, the herd, and danger from any side. Wolves hunt
// them, and creatures can too: a grazer killed by creatures leaves meat.

#include <array>
#include <cstdint>

#include "veldt/rng.hpp"
#include "veldt/vec2.hpp"
#include "veldt/wolf.hpp"

namespace veldt {

namespace gin {
constexpr int kFoodSector0 = 0;  // 0..4: closeness of nearest food per sector
constexpr int kHerdLeft = 5;     // other grazers to the left / right
constexpr int kHerdRight = 6;
constexpr int kDangerLeft = 7;   // wolves (and biting creatures) to the left / right, any direction
constexpr int kDangerRight = 8;
constexpr int kHurt = 9;
constexpr int kEnergy = 10;
constexpr int kSpeed = 11;
constexpr int kNoise = 12;
constexpr int kBias = 13;
constexpr int kWall = 14;
}  // namespace gin
static_assert(gin::kWall < kWolfUsedInputs);

// Outputs use wout::kThrust and wout::kTurn; grazers eat whatever they touch.

// Starting instinct for grazers: head for food, stay near the herd, run from
// danger, turn off walls. Evolution can reshape all of it.
WolfGenome grazer_instinct(Rng& rng);

struct Grazer {
    uint64_t id = 0;
    uint64_t parent_id = 0;
    uint32_t generation = 0;
    WolfGenome genome;
    WolfBrain brain;

    Vec2 pos;
    float heading = 0.0f;
    float speed = 0.0f;
    float energy = 0.0f;
    float health = 0.0f;
    float age_s = 0.0f;
    float repro_cooldown_s = 0.0f;
    float pain = 0.0f;

    std::array<float, kWolfOutputs> act{};
    bool ate = false;
    uint32_t food_eaten = 0;
    uint32_t children = 0;
    bool alive = true;
    bool killed_by_creature = false;
};

}  // namespace veldt
