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
// Brains are laid out for kInputs senses, of which kUsedInputs exist today.
// The spare columns stay zero and are skipped, so a future sense can be
// added without changing the save format.
// Widened from 96 to 128 in save format v22 (overhaul), leaving ample room
// for bilateral fire glow, wind direction, held insulation/sharpness, wetness,
// torpor, and future experiments.
constexpr int kInputs = 128;
constexpr int kUsedInputs = 101;
// 8 since save format v17 (call pitch), 9 since v18 (call tone), 10 since
// v20 (wear).
constexpr int kOutputs = 10;
// Raised from 24 to 40 in save format v16 (neurons are cheap since neuron_cost 0.004).
constexpr int kMaxHidden = 40;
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
constexpr int kHearLeft = 27;                 // calls heard by the left ear
constexpr int kHearRight = 28;                // calls heard by the right ear
constexpr int kKin = 29;                      // how related the nearest creature is (0..1)
constexpr int kKinCall = 30;                  // loudest call heard from a relative
constexpr int kMateNear = 31;                 // closeness of the nearest creature ready and willing to breed
constexpr int kMateCondition = 32;            // how well fed that creature is
constexpr int kSeason = 33;                   // +1 midsummer, -1 midwinter
constexpr int kGrazerSector0 = 34;            // 34..38: closeness of nearest grazer per sector
constexpr int kThirst = 39;                   // 0 just drunk, 1 parched
constexpr int kWaterLeft = 40;                // water nearby, by side
constexpr int kWaterRight = 41;
constexpr int kInWater = 42;
constexpr int kLight = 43;                    // 0 night, 1 full day
constexpr int kBodyTemp = 44;                 // -1 freezing, 0 comfortable, +1 overheating
constexpr int kFat = 45;                      // share of the fat store filled
constexpr int kStamina = 46;
constexpr int kMeatScentLeft = 47;
constexpr int kMeatScentRight = 48;
constexpr int kObjectSector0 = 49;            // 49..53: closeness of nearest loose object per sector
// What the held object feels like (0 when the mouth is empty). Before v12
// slot 54 told the held object's kind; 57..62 told each kind in sight.
constexpr int kHeldHardness = 54;
constexpr int kAltitude = 55;                 // 0 valley floor, 1 hilltop
constexpr int kSlopeAhead = 56;               // + uphill ahead, - downhill
constexpr int kHeldLength = 57;
constexpr int kHeldEdible = 58;
// Physical properties of loose objects in sight, by side: the strongest of
// closeness x property over the objects on that side (0..1).
constexpr int kHardLeft = 59;
constexpr int kHardRight = 60;
constexpr int kLongLeft = 61;
constexpr int kLongRight = 62;
constexpr int kEdibleObjLeft = 63;
constexpr int kEdibleObjRight = 64;
constexpr int kHighFoodLeft = 65;             // fruit hanging in a tree, out of reach
constexpr int kHighFoodRight = 66;
// Shelter (v13): the temperature felt at this spot after windbreaks and
// enclosure (-1 freezing .. +1 hot), and the wind felt here (0 calm .. 1).
constexpr int kAmbientTemp = 67;
constexpr int kLocalWind = 68;
// The nearest creature in sight (v13): what it holds (same properties as
// one's own held object), whether it just ate, whether it is resting.
constexpr int kNeighborHeldHard = 69;
constexpr int kNeighborHeldLong = 70;
constexpr int kNeighborHeldEdible = 71;
constexpr int kNeighborAte = 72;
constexpr int kNeighborResting = 73;
// Fire (v14): smoke smelled by side (carried downwind), radiant heat felt
// here, the glow of fire in sight, and how hot the held object is.
constexpr int kSmokeLeft = 74;
constexpr int kSmokeRight = 75;
constexpr int kRadiantHeat = 76;
constexpr int kFireGlowLeft = 77;
constexpr int kFireGlow = kFireGlowLeft;      // alias for legacy call sites
constexpr int kHeldHeat = 78;
// Acoustics (v17): the pitch of the loudest call heard, -1 the deepest,
// +1 the shrillest, 0 when nothing is heard (or the call is mid-pitched).
// Since v18 it fades with the call's loudness (barely heard calls tell
// little), and so does the tone (v18): -1 smooth .. +1 harsh.
constexpr int kHearPitch = 79;
constexpr int kHearTone = 80;
// Wearing (v20): soft, insulating loose things in sight by side (closeness
// x insulation, like hard/long/edible), the insulation of what one wears on
// the body, and of what the nearest creature in sight wears (0..1).
constexpr int kSoftLeft = 81;
constexpr int kSoftRight = 82;
constexpr int kWornInsulation = 83;
constexpr int kNeighborWorn = 84;
// Place memory (v21): three spots a creature remembers from its own life
// (World::update_place). Each gives its bearing by side (salience x lean,
// like water) and how close it is (salience / (1 + distance / place_near)).
// Slot 0 home (warm, sheltered rest; the spot it was born), 1 a good meal or
// drink, 2 where it got hurt. Zero while nothing is remembered.
constexpr int kPlace0 = 85;                   // 85..93: [slot][left, right, near]
constexpr int kHomeLeft = 85;
constexpr int kHomeRight = 86;
constexpr int kHomeNear = 87;
constexpr int kMealPlaceLeft = 88;
constexpr int kMealPlaceRight = 89;
constexpr int kMealPlaceNear = 90;
constexpr int kDangerLeft = 91;
constexpr int kDangerRight = 92;
constexpr int kDangerNear = 93;
// Overhaul (v22): bilateral fire glow (right paired with 77 left), wind
// direction felt on the skin, held softness & sharpness, wetness, and torpor.
constexpr int kFireGlowRight = 94;
constexpr int kWindLeft = 95;
constexpr int kWindRight = 96;
constexpr int kHeldInsulation = 97;
constexpr int kHeldSharpness = 98;
constexpr int kWetness = 99;
constexpr int kTorpor = 100;
}  // namespace in

// The remembered places (v21), in Creature::place.
namespace place {
constexpr int kHome = 0;
constexpr int kMeal = 1;
constexpr int kDanger = 2;
constexpr int kSlots = 3;
}  // namespace place

// The physical actuators: the blueprint's 7, plus call pitch (v17) and call
// tone (v18).
namespace out {
constexpr int kThrust = 0;
constexpr int kTurn = 1;
constexpr int kBite = 2;
constexpr int kGrab = 3;       // above 0.5 picks up / keeps holding; letting go throws
constexpr int kSignal = 4;     // call: above 0.5 the creature calls, louder the higher
constexpr int kRest = 5;
constexpr int kReproduce = 6;
// Pitch of the call (v17), 0 deep .. 1 shrill. A deep call carries far and
// costs more; a shrill one fades fast and costs less (Config "Acoustics").
constexpr int kPitch = 7;
// Tone of the call (v18), -1 smooth whistle .. +1 harsh, pulsed call. It has
// no effect on range or cost: free for calls to differ in meaning at the
// same distance.
constexpr int kTone = 8;
// Wear (v20), sigmoid: above 0.5 the body holds something. Turning it on
// moves what the mouth holds onto the body (or, with an empty mouth, picks
// up a loose thing at the feet); turning it off lets it fall. Whatever is
// worn insulates by its own insulation and weighs by its mass.
constexpr int kWear = 9;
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
    // Family scent: a neutral marker that drifts fast enough to tell close
    // relatives from distant ones. Others sense it as kinship.
    std::array<float, 3> kin_tag{};
    float coat = 0.3f;     // insulation: warm in winter, hot in summer
    float diet = 0.2f;     // 0 plants only .. 1 meat only
    // How strongly experience reshapes this brain during its life (x the
    // world's learn_rate). 0 is pure instinct. Added in save format v9.
    float plasticity = 1.0f;
    // Save format v16. Each hidden neuron's blend rate per tick, in (0, 1]:
    // h = (1 - leak) h + leak tanh(a). 1 is an instant neuron (the pre-v16
    // brain); small values hold state for many seconds (time constant about
    // 1 / (leak x ticks_per_second)). Evolves in log space.
    std::array<float, kMaxHidden> leak = filled_leak();
    // Width of the sight cone in radians. A wider cone spreads the same eyes
    // thinner: it sees a little less far (see Config "Evolvable sight cone").
    float fov = 2.4f;

    static constexpr std::array<float, kMaxHidden> filled_leak() {
        std::array<float, kMaxHidden> a{};
        for (auto& v : a) v = 1.0f;
        return a;
    }
    // Time constant of hidden neuron j in seconds.
    float memory_s(int j, float ticks_per_second) const {
        return 1.0f / (leak[static_cast<size_t>(j)] * ticks_per_second);
    }

    static Genome random(Rng& rng, int hidden = 8);
    // A child of two parents: each hidden neuron (with all its links), each
    // output's direct links, and each body gene comes whole from one parent
    // or the other. The family scent is the average of both. Not mutated.
    static Genome cross(const Genome& a, const Genome& b, Rng& rng);
    Genome mutated(Rng& rng, const Config& cfg) const;
    // Mean absolute difference over active weights and body genes.
    float distance(const Genome& other) const;
    // 1 for identical family scent, about 0.8 for siblings, near 0 for
    // creatures more than about 15 generations apart.
    float kinship(const Genome& other) const;
};

}  // namespace veldt
