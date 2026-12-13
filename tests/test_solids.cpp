// Solid things (still save format v14): stones as firebreaks and hearths,
// wolves held back by piles, gaps and trunks, wedged piles that stay put,
// and the cost of keeping the mouth open.

#include <algorithm>
#include <cmath>

#include "test.hpp"
#include "veldt/world.hpp"

using namespace veldt;

namespace {

Config solid_arena(bool fire) {
    Config cfg;
    cfg.initial_creatures = 0;
    cfg.initial_food = 0;
    cfg.min_creatures = 0;
    cfg.food_rate_start = cfg.food_rate_end = 0.0f;
    cfg.wolves_enabled = false;
    cfg.min_wolves = 0;
    cfg.grazers_enabled = false;
    cfg.seasons = false;
    cfg.day_night = false;
    cfg.pond_count = 0;
    cfg.stone_count = cfg.branch_count = 0;
    cfg.fruit_rate = 0.0f;
    cfg.curriculum_days = 0.0f;
    cfg.feature_fade_days = 0.0f;
    cfg.terrain = false;
    cfg.learning = false;
    cfg.fruit_trees = cfg.nut_trees = 0;
    cfg.fruit_drop_rate = 0.0f;
    cfg.nut_drop_rate = 0.0f;
    cfg.fire = fire;
    if (fire) {  // bone-dry, still ground, as in the fire tests
        cfg.soil = false;
        cfg.wind = false;
        cfg.fire_dry_moisture = 0.9f;
        cfg.lightning_rate = 0.0f;
    }
    return cfg;
}

Genome doing(float thrust, bool bite, bool grab) {
    Genome g;
    g.hidden = 1;
    for (int o = 0; o < kOutputs; ++o) g.b_out[o] = -10.0f;
    g.b_out[out::kThrust] = std::atanh(std::clamp(thrust, -0.29f, 0.999f));
    g.b_out[out::kTurn] = 0.0f;
    g.b_out[out::kBite] = bite ? 10.0f : -10.0f;
    g.b_out[out::kGrab] = grab ? 10.0f : -10.0f;
    return g;
}

WolfGenome running_wolf() {
    WolfGenome g;  // all zero: no senses matter
    g.b_out[wout::kThrust] = 10.0f;
    g.b_out[wout::kBite] = -10.0f;
    return g;
}

const Creature* by_id(const World& w, uint64_t id) {
    for (const auto& c : w.creatures())
        if (c.id == id) return &c;
    return nullptr;
}

const Object* obj_by_id(const World& w, uint64_t id) {
    for (const auto& o : w.objects())
        if (o.id == id) return &o;
    return nullptr;
}

int burning(const World& w) {
    int n = 0;
    for (float f : w.flame_grid()) n += f > 0.0f;
    return n;
}

// Fire cells east of x that ever burned (fuel eaten).
int burnt_east_of(const World& w, float x, const std::vector<float>& fuel0) {
    const int n = w.fire_cells();
    const float cell = w.config().world_size / static_cast<float>(n);
    int burnt = 0;
    for (int j = 0; j < n; ++j)
        for (int i = 0; i < n; ++i) {
            if ((static_cast<float>(i) + 0.5f) * cell < x) continue;
            const size_t k = static_cast<size_t>(j * n + i);
            burnt += w.flame_grid()[k] > 0.0f || w.fuel_grid()[k] < fuel0[k] - 0.05f;
        }
    return burnt;
}

// Three stones touching in a triangle, the corner nearest the gap at y0
// (pointing up or down).
void stone_triangle(World& w, float x, float y0, float dir) {
    const float s = 0.92f;
    w.add_object(obj::kStone, {x, y0});
    w.add_object(obj::kStone, {x, y0 + dir * s});
    w.add_object(obj::kStone, {x + 0.866f * s, y0 + dir * 0.5f * s});
}

}  // namespace

TEST(a_line_of_stones_is_a_firebreak) {
    // The wall sits in one column of fire cells, from top to bottom.
    auto run = [](bool wall) {
        World w(solid_arena(true));
        const float cell = w.config().world_size / static_cast<float>(w.fire_cells());
        const float x = (40.0f + 0.5f) * cell;
        if (wall)
            for (float y = 0.5f; y < w.config().world_size; y += 0.92f) w.add_object(obj::kStone, {x, y});
        w.run_ticks(30);  // grass under the stones is smothered
        const std::vector<float> fuel0 = w.fuel_grid();
        w.ignite({80, 80});
        w.run_ticks(30 * 300);
        return burnt_east_of(w, x + cell, fuel0);
    };
    CHECK(run(false) > 20);  // without it the fire sweeps east
    CHECK(run(true) == 0);
}

TEST(a_ring_of_stones_is_a_safe_hearth) {
    // A lone burning branch sets the dry grass alight...
    {
        World w(solid_arena(true));
        const uint64_t b = w.add_object(obj::kBranch, {80, 80});
        CHECK(w.light_object(b));
        w.run_ticks(30 * 60);
        CHECK(burning(w) > 0);
    }
    // ...but ringed with stones it burns on its own, still warming and
    // cooking, and the grass outside never catches.
    World w(solid_arena(true));
    const float r = 2.0f;
    for (int k = 0; k < 13; ++k)
        w.add_object(obj::kStone, Vec2{80, 80} + Vec2::from_angle(6.2831853f * static_cast<float>(k) / 13.0f) * r);
    const uint64_t b = w.add_object(obj::kBranch, {80, 80});
    const uint64_t fruit = w.add_object(obj::kFruit, {80, 81});
    const uint64_t c = w.add_creature(doing(0, false, false), {80, 83.6f}, 0.0f, 0.8f);
    w.run_ticks(10);
    CHECK(w.light_object(b));
    int most = 0;
    bool cooked = false;
    for (int s = 0; s < 60; ++s) {
        w.run_ticks(30);
        most = std::max(most, burning(w));
        const Object* f = obj_by_id(w, fruit);  // (left too long it chars away)
        cooked |= f && f->cooked;
    }
    CHECK(most == 0);
    const Object* o = obj_by_id(w, b);
    CHECK(o && o->heat >= 0.6f);  // still burning
    CHECK(cooked);
    const Creature* cr = by_id(w, c);
    CHECK(cr && cr->fire_heat > 0.0f && !cr->in_fire);
}

TEST(wolves_are_held_back_by_a_stone_wall_and_by_trunks) {
    World w(solid_arena(false));
    for (float y = 60.0f; y < 100.0f; y += 0.92f) w.add_object(obj::kStone, {70, y});
    w.add_wolf(running_wolf(), {60, 80}, 0.0f);
    w.run_ticks(30 * 4);
    CHECK(w.wolves()[0].pos.x < 70.0f - w.config().wolf_radius);
    for (const auto& o : w.objects()) CHECK(std::fabs(o.pos.x - 70.0f) < 0.3f);  // the wall held

    World t(solid_arena(false));
    t.add_tree({70, 80}, tree::kNutTree);
    t.add_wolf(running_wolf(), {60, 80}, 0.0f);
    t.run_ticks(30 * 4);
    CHECK((t.wolves()[0].pos - Vec2{70, 80}).len() > kTrunkRadius + t.config().wolf_radius - 0.05f);
    CHECK(t.wolves()[0].pos.x < 70.0f);
}

TEST(a_lone_stone_is_pushed_aside_by_a_wolf) {
    World w(solid_arena(false));
    const uint64_t s = w.add_object(obj::kStone, {65, 80.3f});
    w.add_wolf(running_wolf(), {60, 80}, 0.0f);
    w.run_ticks(30 * 2);
    CHECK(w.wolves()[0].pos.x > 68.0f);
    const Object* o = obj_by_id(w, s);
    CHECK(o && (o->pos - Vec2{65, 80.3f}).len() > 1.0f);
}

TEST(a_creature_slips_through_a_gap_a_wolf_cannot) {
    // Two wedged piles 1.9 apart: a creature (1.6 wide) fits, a wolf (2.2) does not.
    auto build = [](World& w) {
        stone_triangle(w, 70, 80 + 0.95f + 0.45f, 1.0f);
        stone_triangle(w, 70, 80 - 0.95f - 0.45f, -1.0f);
    };
    World a(solid_arena(false));
    build(a);
    const uint64_t c = a.add_creature(doing(1.0f, false, false), {62, 80}, 0.0f, 0.8f);
    a.run_ticks(30 * 4);
    CHECK(by_id(a, c) && by_id(a, c)->pos.x > 75.0f);

    World b(solid_arena(false));
    build(b);
    b.add_wolf(running_wolf(), {62, 80}, 0.0f);
    b.run_ticks(30 * 4);
    CHECK(b.wolves()[0].pos.x < 70.0f);
}

TEST(a_wedged_pile_resists_shoving_but_can_be_picked_up) {
    World w(solid_arena(false));
    // A lone stone, and a pile of three, each straight ahead of a walker.
    const uint64_t lone = w.add_object(obj::kStone, {65, 40});
    w.add_creature(doing(1.0f, false, false), {60, 40}, 0.0f, 0.8f);
    stone_triangle(w, 65, 120, 1.0f);
    std::vector<Vec2> pile0;
    for (const auto& o : w.objects())
        if (o.pos.y > 100) pile0.push_back(o.pos);
    w.add_creature(doing(1.0f, false, false), {60, 120.46f}, 0.0f, 0.8f);
    w.run_ticks(30 * 3);
    const Object* l = obj_by_id(w, lone);
    CHECK(l && (l->pos - Vec2{65, 40}).len() > 1.0f);  // kicked along
    size_t k = 0;
    for (const auto& o : w.objects())
        if (o.pos.y > 100) { CHECK(k < pile0.size() && (o.pos - pile0[k]).len() < 0.3f); ++k; }
    CHECK(k == 3);

    // It still comes away in a grabbing hand.
    World g(solid_arena(false));
    stone_triangle(g, 65, 80, 1.0f);
    const uint64_t c = g.add_creature(doing(0.0f, false, true), {65 - 0.8f - 0.35f - 0.3f, 80}, 0.0f, 0.8f);
    g.run_ticks(5);
    CHECK(by_id(g, c) && by_id(g, c)->held != 0);
}

TEST(biting_costs_energy_and_slows_you_down) {
    World w(solid_arena(false));
    const uint64_t walker = w.add_creature(doing(1.0f, false, false), {40, 60}, 0.0f, 0.8f);
    const uint64_t biter = w.add_creature(doing(1.0f, true, false), {40, 100}, 0.0f, 0.8f);
    w.run_ticks(30 * 2);
    const Creature* a = by_id(w, walker);
    const Creature* b = by_id(w, biter);
    CHECK(a && b);
    if (!a || !b) return;
    CHECK(std::fabs(b->speed - kBitingSpeed * a->speed) < 0.05f * a->speed);
    CHECK(a->energy - b->energy > 0.9f * w.config().bite_cost * 2.0f);
}
