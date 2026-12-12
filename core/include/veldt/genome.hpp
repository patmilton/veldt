#pragma once
// A creature's heritable description: brain weights plus body genes.
// Weights are stored for the maximum brain size. Only the first `hidden`
// neurons are active; the rest are latent and drift neutrally.

#include <array>
#include <cstdint>

#include "veldt/config.hpp"
#include "veldt/rng.hpp"

namespace veldt {

constexpr int kSectors = 5;      // vision sectors across the field of view
constexpr int kInputs = 27;
constexpr int kOutputs = 7;
constexpr int kMaxHidden = 24;
constexpr int kMinHidden = 1;

// Sense layout (see World::think).
namespace in {
constexpr int kFoodSector0 = 0;               // 0..4: closeness of nearest food per sector
constexpr int kCreatureSector0 = kSectors;    // 5..9: closeness of nearest creature per sector
constexpr int kScentLeft = 10;
constexpr int kScentRight = 11;
constexpr int kEnergy = 12;
constexpr int kAge = 13;
constexpr int kSpeed = 14;
constexpr int kBump = 15;
constexpr int kAte = 16;
constexpr int kClock = 17;
constexpr int kNoise = 18;
constexpr int kBias = 19;
constexpr int kWolfSector0 = 20;              // 20..24: closeness of nearest wolf per sector
constexpr int kHealth = 25;                   // share of full health
constexpr int kHurt = 26;                     // 1 just after being bitten, fading over half a second
}  // namespace in

// The 7 physical actuators from the blueprint.
namespace out {
constexpr int kThrust = 0;
constexpr int kTurn = 1;
constexpr int kBite = 2;
constexpr int kGrab = 3;       // reserved: no loose objects yet (Phase 1)
constexpr int kSignal = 4;     // reserved: no sound field yet (Phase 1)
constexpr int kRest = 5;
constexpr int kReproduce = 6;
}  // namespace out

struct Genome {
    std::array<float, kMaxHidden * kInputs> w_in{};     // [hidden][input]
    std::array<float, kMaxHidden * kMaxHidden> w_rec{};  // [hidden][hidden]
    std::array<float, kMaxHidden> b_hidden{};
    std::array<float, kOutputs * kMaxHidden> w_out{};    // [output][hidden]
    std::array<float, kOutputs * kInputs> w_direct{};    // [output][input]
    std::array<float, kOutputs> b_out{};

    int hidden = 8;        // active hidden neurons
    float size = 1.0f;     // body scale: radius, capacity, metabolism
    float speed = 1.0f;    // leg gene: top speed vs movement cost
    float vision = 14.0f;  // sight range, costs energy
    float hue = 0.0f;      // neutral marker in [0,1), drifts; shows lineages

    static Genome random(Rng& rng, int hidden = 8);
    Genome mutated(Rng& rng, const Config& cfg) const;
    // Mean absolute difference over active weights and body genes.
    float distance(const Genome& other) const;
};

}  // namespace veldt
