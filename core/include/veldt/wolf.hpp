#pragma once
// Wolves: background predators on a deliberately small, cheap brain.
// They see prey through the spatial hash (no rays), think 5 times a second,
// have no plasticity, and evolve more slowly than the main creatures so they
// cannot run away with the arms race.

#include <array>
#include <cstdint>

#include "veldt/config.hpp"
#include "veldt/rng.hpp"
#include "veldt/vec2.hpp"

namespace veldt {

constexpr int kWolfSectors = 5;
// Laid out for kWolfInputs senses, kWolfUsedInputs in use; spare columns
// stay zero so a later sense needs no save-format change.
// 24 since v23 (stomach and home), 4 more than v22.
constexpr int kWolfInputs = 24;
constexpr int kWolfUsedInputs = 23;
constexpr float kWolfScentRange = 40.0f;  // prey scent carries further than sight
constexpr int kWolfHidden = 8;
constexpr int kWolfOutputs = 3;

namespace win {
constexpr int kPreySector0 = 0;  // 0..4: closeness of nearest creature per sector
constexpr int kCrowd = 5;        // how many creatures are close by (danger of a mob)
constexpr int kEnergy = 6;
constexpr int kHealth = 7;
constexpr int kHurt = 8;
constexpr int kSpeed = 9;
constexpr int kNoise = 10;
constexpr int kBias = 11;
constexpr int kScentLeft = 12;   // smell of prey on the left / right, from any
constexpr int kScentRight = 13;  // direction within kWolfScentRange
constexpr int kWall = 14;        // 1 when a wall is right ahead, 0 when none within 8 units
constexpr int kHeatLeft = 15;    // radiant heat of fire by side (v14)
constexpr int kHeatRight = 16;
constexpr int kHearLeft = 17;    // creature calls heard by side (v17), same carry as creatures hear
constexpr int kHearRight = 18;
// Ecological wolves (v23): how full the belly is (0 empty .. 1 gorged; a full
// belly slows the wolf and makes running dearer, fading as it digests), and
// the den it remembers (bearing by side and closeness, place-memory math).
constexpr int kStomach = 19;
constexpr int kHomeLeft = 20;
constexpr int kHomeRight = 21;
constexpr int kHomeNear = 22;
}  // namespace win

namespace wout {
constexpr int kThrust = 0;
constexpr int kTurn = 1;
constexpr int kBite = 2;
}  // namespace wout

struct WolfGenome {
    std::array<float, kWolfHidden * kWolfInputs> w_in{};
    std::array<float, kWolfHidden * kWolfHidden> w_rec{};
    std::array<float, kWolfHidden> b_hidden{};
    std::array<float, kWolfOutputs * kWolfHidden> w_out{};
    std::array<float, kWolfOutputs * kWolfInputs> w_direct{};
    std::array<float, kWolfOutputs> b_out{};

    static WolfGenome random(Rng& rng);
    // A starting instinct for new wolves: turn toward the nearest prey, run,
    // and bite when it is close and straight ahead, plus random variation.
    // Evolution can reshape all of it. Wolves are background wildlife, so
    // unlike the main creatures they are allowed to start with a hunting prior.
    static WolfGenome instinct(Rng& rng);
    // Adds the scent-following and wall-avoiding part of the instinct.
    static void add_scent_instinct(WolfGenome& g);
    // Adds turning away from fire's heat (v14).
    static void add_fire_instinct(WolfGenome& g);
    // Adds a small pull toward calls heard (v17).
    static void add_hearing_instinct(WolfGenome& g);
    // Adds a weak pull toward the remembered den (v23), weaker than scent:
    // wolves range around home unless prey draws them off.
    static void add_home_instinct(WolfGenome& g);
    WolfGenome mutated(Rng& rng, const Config& cfg) const;
};

struct WolfBrain {
    std::array<float, kWolfHidden> h{};
    std::array<float, kWolfOutputs> raw{};
    const std::array<float, kWolfOutputs>& step(const WolfGenome& g, const std::array<float, kWolfInputs>& x);
};

struct Wolf {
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
    float bite_cooldown_s = 0.0f;
    float repro_cooldown_s = 0.0f;
    float pain = 0.0f;   // 1 when just bitten, fades

    std::array<float, kWolfOutputs> act{};  // thrust, turn, bite (after activation)
    bool bit = false;                       // landed a bite this tick (for the viewer)
    uint32_t kills = 0;
    uint32_t children = 0;
    bool alive = true;
    // v23 (new fields go at the end).
    float stomach = 0.0f;               // belly fullness 0..1, digests over Config::wolf_digest_s
    std::array<float, 3> home{};        // den: x, y, salience (0 = none yet)
};

struct WolfHallOfFameEntry {
    float score = 0.0f;
    uint32_t generation = 0;
    WolfGenome genome;
};

}  // namespace veldt
