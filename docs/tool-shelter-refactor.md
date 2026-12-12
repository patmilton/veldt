# Phase 2 Refactor Plan: Property-Based Physics, Tool Senses & Living Plants

This refactor clears the main structural blockers preventing **emergent tool use**, **living plant evolution**, and **future shelter building** from emerging in Veldt, while staying strictly faithful to the guiding principles (*no scripted behaviors, local physical senses only, deterministic core, backward-compatible saves*).

---

## Goals & Scope

1. **Replace kind-based object senses and tool recipes with shared physical properties** (Bilateral L/R vision + held-object touch + property-driven physics).
2. **Allow gentle object placement** (separate *setting down* from *throwing*) and **object-object separation** so objects can form physical piles for future shelter work.
3. **Unblock plant evolution** by giving trees lifespan and drought mortality so forests turn over instead of freezing at `max_trees = 40`.
4. **Improve multi-step learning credit assignment** and **fix the `near wolf %` chart artifact**.

Out of scope for this pass (save for the next milestone): wind/heat attenuation from piled objects, fire, social learning, and 3D rendering.

---

## Step 0 — Freeze Save Format v11 First

Because this refactor widens `kInputs` (changing `Genome` and `Brain` layout) and adds fields to `Tree` and `Config`:

1. **Before modifying any serialized struct**, run:
   ```bash
   python3 tools/freeze_structs.py 11
   ```
   to generate `core/src/snapshot_v11.hpp`.
2. Bump `kVersion` from `11` to `12` in `core/src/snapshot.cpp`, add `layout_v12()`, and write the v11 → v12 converter:
   - Copy existing input columns `0..53`, `55` (`kAltitude`), and `56` (`kSlopeAhead`) directly.
   - Zero-initialize the replaced/new input columns (`54`, `57..kInputs-1`) in `w_in`, `w_direct`, `dw_direct`, and `e_direct` so loaded worlds keep all existing foraging/wolf/mating skills intact while starting fresh on the new property senses.
   - Stagger `age_s` across existing v11 trees (deterministically from index/position) so all 40 existing trees do not die simultaneously on load.
3. Update `core/src/family.cpp` so `.vfam` files saved with `v11::Genome` (and `v8::Genome`) still load cleanly into the new `Genome` layout.

---

## Part 1 — Property-Based Object Physics & Bilateral L/R Senses

### 1.1 Shared physical properties (`core/include/veldt/world.hpp`, `core/src/body.cpp`, `core/src/world.cpp`)

Introduce a small helper struct (no extra serialized bloat required — derived cleanly from `Object` state and `plant` genes, or stored lightly):

```cpp
struct PhysicalProps {
    float hardness = 0.0f;  // 0 soft .. 1 rock-hard (drives impact / bite force)
    float length   = 0.0f;  // 0 compact .. 1 long reach (branches, sticks)
    float mass     = 0.0f;  // 0 light .. 1 heavy (impact & momentum)
    float edible   = 0.0f;  // 0 inedible .. 1 calorie-rich (fruit, nuts)
};
```

Default mapping via `object_props(const Object& o)`:
- `kStone`: `{hardness: 1.0, length: 0.15, mass: 1.0, edible: 0.0}`
- `kBranch`: `{hardness: 0.35, length: 1.0, mass: 0.5, edible: 0.0}`
- `kFruit`: `{hardness: 0.1, length: 0.1, mass: 0.25, edible: 0.8}`
- `kNut`: `{hardness: o.plant[plant::kHardness], length: 0.1, mass: 0.35, edible: std::clamp(o.plant[plant::kCalories] / 60.0f, 0.2f, 1.0f)}`

Replace hard-coded `if (kind == kStone / kBranch)` checks in physics with continuous property formulas:
- **Bite force & nut cracking (`world.cpp`):** Plain bite force = `cfg_.soft_shell` (~0.35). With a held object, effective cracking force = `cfg_.soft_shell + held.hardness * (0.4f + 0.6f * held.mass)`. A nut cracks whenever `force >= nut.plant[plant::kHardness]`. (A stone cracks any nut up to 1.0; a branch can crack moderately soft shells; a soft fruit adds almost nothing.)
- **Thrown impact (`body.cpp`):** Damage and nut-cracking threshold scale with `props.hardness * props.mass * (speed / cfg_.throw_speed)` rather than `o.kind == obj::kStone`.
- **Combat (`world.cpp`):** Held bite damage multiplier scales with `1.0f + (cfg_.held_stone_bite - 1.0f) * held.hardness * held.mass`; extra bite reach scales with `cfg_.branch_reach * held.length`.
- **Knocking hanging fruit (`world.cpp`):** Reach past canopy scales with `cfg_.knock_reach * held.length`, requiring `held.length >= 0.4f` (so any long tool works, not just `kBranch`).

### 1.2 Bilateral L/R property senses + held-object feel (`core/include/veldt/genome.hpp`, `core/src/world.cpp`)

Widen `kInputs` from `64` to `80` (keeping spare room for shelter/fire/social-learning senses).

Keep inputs `0..53` and `55..56` (`kAltitude`, `kSlopeAhead`) at their **exact existing indices** so v11 worlds transfer cleanly. Replace slot `54` (`kHolding`) and slots `57..62` (`kStoneSeen..kNutTree`) with:

- **Held-object physical feel (3 inputs):**
  - `54`: `kHeldHardness` (`0` if empty, else held `props.hardness`)
  - `57`: `kHeldLength` (`0` if empty, else held `props.length`)
  - `58`: `kHeldEdible` (`0` if empty, else held `props.edible`)
- **Bilateral L/R object & canopy properties in sight (8 inputs):**
  - `59`, `60`: `kHardLeft`, `kHardRight` — closeness × `props.hardness` weighted to left/right side of heading (from unheld loose objects in FOV)
  - `61`, `62`: `kLongLeft`, `kLongRight` — closeness × `props.length`
  - `63`, `64`: `kEdibleObjLeft`, `kEdibleObjRight` — closeness × `props.edible`
  - `65`, `66`: `kHighFoodLeft`, `kHighFoodRight` — closeness of fruit trees with `hanging >= 1.0f` weighted left/right (represents visible food high up out of reach)
- Update `kUsedInputs = 67`.
- Keep `kObjectSector0..4` (`49..53`) as peripheral proximity of loose objects.

*How to weight L/R:* Same bilateral convention as water/hearing (`side = d.dot(left) / dist`; `l_weight = 0.5f * (1.0f + side)`, `r_weight = 0.5f * (1.0f - side)`), taking the `std::max` over visible objects so a close tool isn't drowned out by distant clutter.

### 1.3 Live Brain Inspector (`viewer/veldt-view.js`)

Update the brain sense labels around line 481 of `viewer/veldt-view.js` to display the new held-object properties (`Held: hard / long / edible`) and bilateral object properties (`Hard L/R`, `Long L/R`, `Edible obj L/R`, `High fruit L/R`) instead of the old `v(54)` kind thresholds.

---

## Part 2 — Gentle Drop vs. Throw & Object-Object Separation

### 2.1 Gentle drop (`core/src/body.cpp` — `World::act_hands`)

Currently, releasing `grab` always throws with velocity `>= 0.2 * throw_speed`. Change release behavior:
- If `c.act[out::kThrust] < cfg_.drop_thrust_threshold` (default `0.35f`) **and** `c.speed < cfg_.drop_speed_threshold` (default `1.5f`):
  - **Set the object down gently** at `mouth` with `o->vel = {}`, `o->thrown_by = 0` (do not increment `win_throws_`).
- Otherwise, throw it forward as before (`o->vel = fwd * ...`, `o->thrown_by = c.id`, `++win_throws_`).

### 2.2 Object-object separation (`core/src/body.cpp` — `World::update_objects`)

Add pairwise separation for unheld loose objects (small count ~100–150, so a simple loop or distance check is cheap):
- When two unheld objects overlap (`dist < r_a + r_b`), push them apart proportionally to inverse mass (`kObjectMass`) and damp slightly.
- This ensures pushed/dropped stones and branches form physical clusters/piles rather than stacking invisibly on a single coordinate — ready for wind/heat shelter physics next.

---

## Part 3 — Tree Aging & Drought Mortality (Unblock Plant Evolution)

In the current Day-178 world, trees hit `max_trees = 40` on Day 23.6 and stopped evolving forever because trees never die.

- Add `float age_s = 0.0f;` and `bool alive = true;` to `Tree` (`core/include/veldt/world.hpp`).
- Add to `Config` (`core/include/veldt/config.hpp`):
  - `float tree_lifespan_days = 50.0f;`
  - `float tree_drought_death_rate = 0.03f;` (per day, scaled down by `plant::kHardiness`)
- In `World::update_trees(float dt)` (`core/src/body.cpp`):
  - Increment `t.age_s += dt`.
  - When `t.age_s > cfg_.tree_lifespan_days * cfg_.seconds_per_day`, give it an increasing per-second chance of dying of old age (modulated by `t.plant[plant::kHardiness]`).
  - During droughts (`year_event_ == 1`) or very dry local soil (`moisture(t.pos) < 0.15f`), add a small mortality chance scaled by `(1.0f - 0.7f * t.plant[plant::kHardiness])`.
  - Protect a tiny minimum floor (e.g., do not kill the very last fruit tree or nut tree if `trees_.size() <= 4`, or allow rare natural re-sprouting) so trees don't vanish permanently before sprouting catches up.
  - Erase dead trees (`std::erase_if(trees_, ...)`), and enrich the soil slightly where a tree dies (`enrich(t.pos, 0.15f)`).
  - Stagger `age_s` on `place_trees()` in new worlds (uniform `0..0.6 * lifespan`) so trees turn over smoothly rather than dying in a wave.

---

## Part 4 — Multi-Step Learning & Chart Accuracy

### 4.1 Better credit assignment for tool use (`core/include/veldt/config.hpp`, `core/src/world.cpp`, `core/src/body.cpp`)

- Raise `learn_trace` default from `0.95f` (~0.67s time constant) to `0.985f` (~2.2s time constant at 30 Hz) so actions like grabbing/carrying remain eligible for reinforcement when the creature finishes cracking a nut or reaching a tree.
- Add a small immediate `c.brain.feel(0.12f)` when a creature knocks fruit out of a tree (`world.cpp`), and when a creature's thrown stone smashes a nut (`body.cpp` — look up thrower by `o.thrown_by`), so the tool action itself is rewarded rather than only the later bite.
- Apply new `learn_trace` default in v11 → v12 conversion only if the saved world still has the exact old default `0.95f` (matching the existing `apply_v3_balance` pattern).

### 4.2 Fix `calling_near_wolf_share` chart bias (`core/src/world.cpp`, `apps/common/encode.hpp`, `viewer/veldt-view.js`)

Currently `world.cpp:1308` records `0.0f` when `near == 0` (no creature near a wolf at sample time), which drags the smoothed red line artificially below overall calling.

- When `near == 0`, store `-1.0f` in `StatsSample::calling_near_wolf_share` (encoded as `-1` or `null` in JSON).
- Update `smooth()` in `viewer/veldt-view.js` to ignore `null` / `< 0` entries (skipping them in the moving average, and skipping breaks in `lineChart` if all entries in a window are missing). That makes the red `near wolf %` line a true conditional probability!

---

## Verification Checklist

1. **Build & full test suite:**
   ```bash
   cmake --build build
   ./build/veldt_tests
   ```
2. **New unit tests to add** (in `tests/test_body.cpp` and `tests/test_snapshot.cpp`):
   - **Property-based tool physics:** A hard held object cracks a hard nut; a soft held object does not; a long held object knocks fruit from a fruit tree; a short held object does not.
   - **Bilateral L/R property senses:** A stone to the left lights up `kHardLeft > kHardRight`; a branch to the right lights up `kLongRight > kLongLeft`; holding a stone lights up `kHeldHardness` and not `kHeldLength`.
   - **Gentle drop vs. throw:** Releasing `grab` while stationary drops the object with zero velocity and does not count as a throw; releasing while thrusting throws it.
   - **Object-object separation:** Two overlapping unheld objects separate over a few ticks.
   - **Tree turnover:** Trees age and die, freeing slots below `max_trees` so new nuts sprout and `nut_hardness` can evolve.
   - **Snapshot & family backward compatibility:** Loading an existing v11 world (`out/world.veldt` or a saved test snapshot) and existing `.vfam` files succeeds and steps deterministically.
   - **Alarm-call metric:** When no creature is near a wolf, `calling_near_wolf_share` is `< 0` (not `0.0`).
3. **Smoke test against the live save (read-only — do NOT pass `--save`):**
   ```bash
   ./build/veldt_headless --load out/world.veldt --days 1 --assay 0
   ```
   Confirm it loads Day 177.9 cleanly, steps 1 full day without errors, and keeps the population healthy.
