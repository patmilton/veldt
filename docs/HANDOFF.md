# Veldt handoff (Dec 14, 2026, v23 Cognitive Core Stage 1)

Read this first if you are a new Claude picking up Veldt. Then read README.md
(what the sim does, by feature) and ROADMAP.md (phases, done vs next).

## Who and how

- **Owner:** Patrick. He watches the world live in the Mac app and steers the big direction. He sometimes has Gemini make changes or write plans.
  - Never overwrite Gemini's work. Review it, commit it as its own commit, and build on top of it.
- **Standing rules:**
  - Commit locally on `main` as you go. Remote `origin` is `https://github.com/patmilton/veldt` — don't push without asking.
  - Keep `README.md` concise (high-level overview only); log detailed per-feature release notes in `docs/CHANGELOG.md` instead.
  - Ask before installing system-wide tools (Homebrew, Xcode components).
  - Keep the Mac cool. Use single-threaded runs, `nice`, one after another, and no long all-core jobs.
  - Stop only the programs you started. Patrick's Veldt.app may be running on port 8080. Use another port (e.g. 8099) and scratch copies of his world for testing.
- **Patrick's preferences:**
  - Strictly emergent: no scripted behaviours, local senses only, a deterministic core.
  - No forced balancing: extinction must be possible.
  - Cooking: he first said "raw meat stays raw"; the agreed fire plan (Dec 13 night) added cooking as a physical effect of fire, behind `cooking` (default on). Turn it off if he objects.
  - Childhood is in (Milestone 2.1, v15), as physics only: small newborns, cold, kin warmth, suckling/feeding by biting.
  - He's happy for you to "continue where it makes most sense".
  - Long-term: scarcer food, seeds that sprout, soil enrichment, and plants with a tiny mutating genome, so that selective breeding can emerge from physics, not farming rules.
- **Backward compatibility:** v23 dropped v22 saves and families (the dense brains are gone; v22 is tagged `backup-v22`, v21 is the `backup-v21` branch). From v23 the save is chunked and tagged (see "Save format"), so most future changes need no converter at all.
- **v23 plan (agreed Dec 14):** three gated stages. Stage 1 (this) = sparse growing brains + chunked saves + ecological wolves, v22 extras off. Stage 2 = slow intent layer, small nonlinear critic, rest replay, curiosity as learning progress on the creature's own body and held things, each behind its own switch. Stage 3 = turn the v22 extras back on one at a time. **Each stage is gated on a multi-seed 150-day run: ask Patrick every time before running it** (he decides then), and do not start the next stage without his go.

## Build, test, run

```bash
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release   # once
cmake --build build && ./build/veldt_tests                 # 200 tests today (about 5 min)
./build/veldt_live --world out/world.veldt --port 8080     # live page (the app does this)
./build/veldt_headless --load FILE --days 1 --assay 0      # read-only smoke test (no --save)
./build/veldt_headless --seed 4242 --days 2 --assay 0      # fresh world (add --threads 4 for multi-core, same world)
./build/veldt_bench 60 SEED on|off [shelter 1|0] [key=value ...]  # benchmark in thirds; overrides e.g. fire=0 food_rate_end=16, threads=4
tools/mac/build_app.sh                                     # rebuilds ~/Applications/Veldt.app (swiftc, no Xcode)
```

Rebuild the app after any core or viewer change, and tell Patrick to reopen it.

## Layout

- `core/include/veldt/`: public headers.
  - `config.hpp`: every tunable, grouped by feature, with the save version noted.
  - `genome.hpp`: the sense layout `in::`, outputs `out::`, and kInputs/kUsedInputs.
  - `brain.hpp`: network plus lifetime learning.
  - `world.hpp`: Creature, Object, Tree, StatsSample, and the World API.
  - Also `family.hpp`, `wolf.hpp`, `grazer.hpp`, `assay.hpp`.
- `core/src/`:
  - `world.cpp`: tick order, senses (`World::sense`), actions (`act`), reproduction, and stats (`World::stats` sampling).
  - `body.cpp`: ponds, objects, trees (ageing, sprouting, fruit), thrown objects, hands (grab, set down, throw), body upkeep (temperature, frost, thirst, fat).
  - `soil.cpp`: soil grid and wind.
  - `shelter.cpp`: windbreak, enclosure (smooth per-side curve since v19), shade (v19), felt temperature.
  - `terrain.cpp`: hills.
  - `parallel.cpp/.hpp`: the process-wide thread pool behind `World::set_threads` (`parallel_for`).
  - `object_index.cpp/.hpp`: exact 4-unit loose-object spatial grid (v20).
  - `place.cpp`: place memory (v21): `update_place`, `imprint`, `remember_place`.
  - `acoustics.cpp`: sound through obstacles (v18): the per-tick obstacle grid, `sound_transmission()`, `heard_loudness_at()`.
  - `fire.cpp`: fire grid (fuel, flames, derived heat), ignition (lightning, sparks), spread, burning objects and trees, cooking, fire senses, gut-seed sprouting.
  - `brain.cpp`, `genome.cpp`, `wolf.cpp`, `grazer.cpp`, `family.cpp` (.vfam saved families).
  - `snapshot.cpp` + `serial.hpp`: chunked save/load (v23), tagged genome and brain records (also used by `family.cpp`).
- `apps/live/main.cpp`: HTTP server, live commands, and the highlights tracker. Refuses to start if `world.veldt` fails to load (never silently renames or overwrites a save).
- `apps/common/encode.hpp`: JSON frames and stats series for the page.
- `apps/headless/main.cpp`: the headless runner.
- `viewer/`:
  - `live.html` plus `veldt-view.js`: map drawing, charts (`charts()` defs keyed by ids), and the brain inspector's sense labels.
  - `replay.html`.
- `tools/`:
  - `freeze_structs.py`: a v22-era helper that froze raw struct layouts for converters. Not needed for v23 chunked saves (kept for reference).
  - `bench.cpp`: the benchmark.
  - `mac/`: the app wrapper.
- `tests/`:
  - `test_*.cpp` (a tiny `TEST`/`CHECK` framework in `test.hpp`, including `test_overhaul.cpp` for v22).
- `out/`: Patrick's live world (`world.veldt`) and named backups (`seed-1-day-99.veldt`, etc.). Never delete or overwrite anything here.

## Save format and versioning (current: v23)

- **File:** magic `VELDTSNP`, u32 version (23), then chunks `[u16 name length][name][u64 length][payload]` until a chunk named `end`. `World::load` reads all chunks into a table, then looks up what it knows by name; unknown chunks are skipped, missing ones keep the defaults of a `World(cfg, NoInit{})`.
- **World scalars and plain vectors:** listed once in the `VELDT_WORLD_SCALARS` / `VELDT_WORLD_VECTORS` macros at the top of `snapshot.cpp`. A new counter or grid: add it to the right macro. That's all.
- **Plain structs** (Config, CreatureState, Object, Tree, Pond, Boulder, Food, FoodPatch, StatsSample, Wolf, Grazer, WolfHallOfFameEntry) are stored with their size and loaded by prefix copy into a default-constructed value. **Rule: add new fields only at the END of these structs**; older saves then load them at their defaults. Reordering, removing or resizing a field in the middle needs a version check and a small converter in `World::load`.
- **Creatures:** `Creature` = `CreatureState` (everything but the brain; prefix-copied) + `Genome` + `Brain`, both saved as tagged records in `serial.hpp` (field name, length, bytes). A new gene or brain field: add a named field to `serial::genome` / `serial::brain` (write and read); old saves leave it at its default.
- **Wolves and grazers** still embed their small dense `WolfGenome`/`WolfBrain`; the `wolf_brain_layout` chunk makes a changed wolf brain fail loudly. To change it, give Wolf the same treatment as Creature (a `WolfState` block + tagged genome).
- **Families (`.vfam` v3):** a header plus tagged genome records. `World::founded` renumbers each family's hidden neurons so ids from different worlds never collide.
- **Version bump:** raise `kVersion` only for a change old saves cannot express; `World::load` refuses versions below 23 and above the current one.
- **Senses:** `kInputs` is 128 and `kUsedInputs` is 101, leaving 27 spare slots. A new sense: bump `kUsedInputs`, fill it in `World::sense`. Founders and mutation pick links only from used senses. Changing what an existing slot means should drop links from it on load.
- **Hidden-neuron ids:** inputs 0..127, outputs 128..137 (`kOutputId0`), hidden 256+ (`kHiddenId0`), from `World::next_node_id_`. Only hand ids out in single-threaded code, in a fixed order (today: reproduction, refills, founding).

### Sense map (indices)

| Slots | Meaning |
|---|---|
| 0–4 | food sectors |
| 5–9 | creature sectors |
| 10–11 | plant scent L/R |
| 12–19 | energy, age, speed, bump, ate, clock, noise, bias |
| 20–24 | wolf sectors |
| 25–26 | health, hurt |
| 27–28 | hearing L/R |
| 29–30 | kin, kin call |
| 31–32 | mate near, mate condition |
| 33 | season |
| 34–38 | grazer sectors |
| 39 | thirst |
| 40–41 | water L/R |
| 42–46 | in water, light, body temperature, fat, stamina |
| 47–48 | meat scent L/R |
| 49–53 | object sectors |
| 54, 57, 58 | held object's hardness, length, edibility |
| 55–56 | altitude, slope ahead |
| 59–66 | hard / long / edible objects and high fruit, each L/R |
| 67–68 | felt temperature, felt wind |
| 69–73 | nearest visible neighbour: held hardness, length, edibility; ate; resting |
| 74–75 | smoke scent L/R (drifts downwind) |
| 76 | radiant heat on the body |
| 77 | fire glow in left field of view (`kFireGlowLeft`, paired with 94 since v22) |
| 78 | held object's heat (burning branch, hot stone) |
| 79 | pitch of the loudest call heard (-1 deep, +1 shrill, 0 none), × min(1, 2 × loudness) since v18 |
| 80 | tone of the loudest call heard (-1 smooth, +1 harsh), × min(1, 2 × loudness) (v18) |
| 81–82 | soft (insulating) loose things in sight L/R (v20) |
| 83 | own worn insulation (v20) |
| 84 | nearest seen creature's worn insulation (v20) |
| 85–87 | remembered home: left, right, near (v21) |
| 88–90 | remembered meal spot: left, right, near (v21) |
| 91–93 | remembered danger: left, right, near (v21) |
| 94 | fire glow in right field of view (`kFireGlowRight`, v22) |
| 95–96 | felt wind direction L/R (`kWindLeft`/`kWindRight`, v22) |
| 97 | held object's insulation (`kHeldInsulation`, v22) |
| 98 | held object's sharpness (`kHeldSharpness`, v22) |
| 99 | body wetness (`kWetness`, v22) |
| 100 | torpor depth (`kTorpor`, v22) |
| 101–127 | spare (zero, skipped) |

Wolves have 24 inputs, 23 used: 15–16 are heat L/R (their instinct turns away from heat), 17–18 are creature calls heard L/R (v17; their instinct turns toward calls a little), 19 belly fullness, 20–22 den left, right, near (v23; weak home-pull instinct). Grazers reuse the wolf brain layout but leave 15–22 at zero.

Fire is a 64×64 grid (`fire_cells`) over the world: `fuel_` regrows slowly, `flame_` burns it down; `heat_`, `fire_src_` and `smoke_src_` are derived and rebuilt every tick and on load (they must not be saved state, or resume breaks determinism). Food kind bits: `food::kMeat`, `food::kCooked`.

There are 10 outputs: thrust, turn, bite, grab, signal, rest, reproduce, pitch (v17), tone (v18, tanh -1 smooth .. +1 harsh, no effect on range or cost), wear (v20, sigmoid > 0.5 = wear: puts the held thing on the body, or takes up the nearest loose thing at the feet; < 0.5 drops it). Releasing grab while still and slow sets the object down; otherwise it is thrown. A call is signal > 0.5; its pitch (0 deep .. 1 shrill) sets how far it carries (`Config::call_range`, 58 → 14 units since v18) and its cost factor (`call_cost_factor`, 1.4 → 0.6). `World::heard_loudness_at()` (open-air `heard_loudness()` × `sound_transmission()`) is the one rule creatures, wolves and the stats hear by.

## Gotchas hit so far

- Population is chaotic. Compare any balance change over several seeds (3–8), never one.
- The world is deterministic (`World::hash()`). A save, then load, then continue must equal an uninterrupted run; tests check this. Don't use `rng_` for diagnostics (the shelter baseline uses Halton points for this reason).
- The first learning reward taught creatures to stand still (moving costs energy) and to stop breeding. Now only food, water, children and pain count.
- With `learn_trace` raised to 0.985, credit for an immediate reward is weaker. The brain test pins 0.95 for that case.
- Since v16 `Brain::learn` runs right AFTER `Brain::step` (the TD error needs the value of the state just entered). Tests that drive a Brain by hand must call step, then learn.
- Tests that check a child's exact body depend on the mutation stream: any new gene changes which mutations land. Pin `mut_body_sigma = 0` when a test needs a known child size.
- Body-arena tests: `body_arena()` in `tests/test_body.cpp` turns most features off. New features that spawn things, or that change temperature, may need switching off there.
- The live page's `smooth()` and `lineChart` treat `null` and negative values as missing. The stats encoder emits `null` for "no sample" (near-wolf calls, shelter).
- macOS `sed -i ''` and BSD tools differ from GNU. Multi-line edits are safer done with a small Python script that asserts each anchor occurs exactly once.

## Where things stand (historical v14 benchmark)

4 seeds × 60 days each: learning on/off × fire on/off × scarce food, then the new defaults.

- **Learning does not hurt.** The earlier "learning-off cracks 2–5× more" was seed noise. With 4 seeds learning-on worlds have slightly larger populations and crack as much or more. Lasting (smoothly drifting) exploration noise did hurt, so `learn_explore_tau` stays 0.
- **Fire** starts mostly from summer lightning, a few times from creature sparks; ~110 burn deaths and ~1,100 accidental cooked meals per 60 days. No purposeful fire use yet (torches ≈ 0, cold creatures not drawn to fires).
- **Trees:** nut trees used to fill the shared `max_trees` cap and starve fruit trees out. Gut-carried seeds now only compete with fruit trees; with `seed_sprout_chance` 0.3 fruit trees hold at ~18.
- **Food:** new worlds use `food_rate_end` 19 (was 22). 16 was too harsh (refills swamp evolution). Saved worlds keep their own value.
- Fruit calories haven't moved in 60 days; plant evolution needs runs of hundreds of days.
- Earlier (v13) findings still hold: cold is a major killer, shelter only slightly above chance, fruit knocking and set-downs accidental.

## Balance pass (Dec 13 morning, still v14)

Done (see README, "Balance and physics pass"): trees shelter only by trunk (1–2 sides) plus a 0.4 canopy windbreak (`shelter.cpp`); a 3-year winter ramp for new worlds (`World::winter_ramp()`, `chill()`); wolf floor capped at 1 per 12 prey (`reseed_wolves`); cold-season fire (`smoulder_rate()`, burning limbs from burnt-out trees, autumn and cold-spell lightning, easier dead-wood sparks, constants at the top of `fire.cpp`); per-strike nut cracking (`crack_chance()` in `world.cpp`, constants in `world.hpp`; failed strikes skid the nut; bite force × body size; hard shells sprout less). No Config or format change. Tests: 108.

**Still open: fresh worlds with `reseed=0` die out.** What we learned (diagnostic runs, 4 seeds × 60 days, `reseed=0`):

- Before this pass all 4 died by day ~18. With the winter ramp, 1 of 4 reached day 60; adding the wolf-floor fix, still 1 of 4 (seed 202, min pop 14).
- Cold is no longer the main killer (frost deaths fell to ~0–130 per run). Starvation is: the population booms on the founding food (`food_rate_start` 40) and crashes when the curriculum ends (day 8) right as the first winter starts. Thirst and burns add up in summer.
- Things that did not fix it alone (single runs, noisy): `food_rate_end` 22, `frost_dps` 0, `curriculum_days` 20 (bigger boom, worse crash), `food_rate_start` 24 (no boom, but the population dwindles), `season_strength` 0.25 (1 of 3 survived).
- Patrick does NOT want refills, not even founding-day ones (tried and removed).
- Next things to try: end the curriculum away from the first winter (e.g. at day 4–5, or ease food down over a whole year), soften the food drop (e.g. curriculum ending at 22 and easing to 19 over the first years like the winter ramp), and check reproduction economics (lifespan 5 days is shorter than a half-year of 5 days, so each summer cohort meets winter starving). `veldt_bench` now accepts `curriculum_days`, `frost_dps`, `frost_temp`, `season_strength`, `winter_cold`, `night_cold`, `winter_wind_chill`.

## Structure, containment and effort pass (Dec 13, still v14)

No Config layout or format change. Tests: 115 (`tests/test_solids.cpp`).

- **Fire (`fire.cpp`):** `stone_cover()` smothers 15% of a fire cell's fuel per loose stone (fuel is capped, including regrowth). Spread from cell to cell is refused when a stone lies within `kStoneBlock` (0.6) of the line between the two cell centres, so a row of touching stones is a firebreak. A burning object lights the ground under it with chance × `hearth_open(p)`², the share of 16 rays from it not hitting a stone within 2.5, so a stone ring is a hearth. `light_object(id)` is a test/god helper.
- **Solids (`body.cpp`, constants in `world.hpp`):** `wedged(o)`: an unheld, not-flying stone or branch touching 2+ stones/branches (gap < `kTouching` 0.1) or a trunk (`kTrunkRadius` 0.5, moved here from shelter.cpp). Wedged objects count as `kWedgedResist` (400) times heavier and take no shove velocity (friction). `bodies_meet_solids()` runs at the end of `resolve_collisions()`: wolves vs stones/branches by mass (wolf `kWolfMass` 2), then wolves and creatures off trunks. Creatures walking into a wedged object are held back in `act_hands` (and feel a bump); lone objects still get kicked aside as before. `separate_objects()` uses the wedged mass too, so a newcomer moves, not the pile. Grazers are not blocked by anything yet.
- **Effort:** `bite_cost` 0.55 (was 0.1), `kBitingSpeed` 0.75 on top speed, `neuron_cost` 0.004 (was 0.015). `World::load` moves a world still on the exact old values to the new ones (like the learn_trace migration).
- Not benchmarked (only a 3-day smoke run). Things to watch: whether bite use drops to eating moments, hidden counts rise, and whether wolves now get stuck on trees or piles.

## Milestone 2.1: childhood and young species (v15)

Config fields (end of Config): `juvenile_size` 0.55, `juvenile_speed` 0.7, `juvenile_cold` 0.15, `juvenile_heat_loss` 1.0, `kin_huddle` 1.0, `nurse_rate` 3, `nurse_efficiency` 0.8, `nurse_keep` 0.5, `nurse_kinship` 0.5, `species_protect_days` 10, `species_protect_members` 15, `species_protect_margin` 0.12, `food_fade_days` 15 (converted v14 worlds get 0 = follow the curriculum). StatsSample: `juveniles`, `juvenile_deaths`, `nursed`, `young_species`, `juvenile_huddle_share`. Tests in `tests/test_childhood.cpp`, fixture `tests/data/world_v14.veldt` (24 creatures, small hall of fame, made with commit 063078a).

- **Growth (`world.cpp`):** `growth(c)` is 0 at birth to 1 at `maturity_days`, only for creatures with a parent (founders and refills are grown), and fades in with `curriculum()`. `body_size(c)` (size gene × 0.55..1) replaces `genome.size` for metabolism, move cost, bite and crack force, collision mass, shove and wolf kill energy; for grown creatures it is exactly `genome.size`, so adults behave bit-for-bit as before. `grow(c)` sets radius, capacity (∝ scale, so the birth gift fits) and max health (∝ scale², health keeps its share: growing is not an injury; an earlier version charged regrowth and starved children).
- **Cold (`body.cpp`):** heat rate × (1 + `juvenile_heat_loss` × youth), target − `juvenile_cold` × youth, each touching neighbour warms × (1 + `kin_huddle` × youth × kinship).
- **Nursing (`World::nurse`):** a biting mouth on a relative's body (kinship ≥ 0.5). Child → still (speed < 1) grown adult: suckles; grown adult → child under 80% full: feeds. Rate 3/s, 80% arrives, adult keeps half its capacity. The taker's brain feels the energy as food.
- **Young species:** `species_margin()` discounts metabolism for species born after the world's first census with ≤ 15 members, fading over 10 days.
- **Founding:** food fades over `food_fade_days` linearly (its own clock); bite cost × (0.2 + 0.8 × curriculum). Neither affects running worlds (curriculum long over).

**reseed=0 survival is still open.** `veldt_bench 60 SEED on reseed=0`, seeds 101/202/303/404:

| Run | 101 | 202 | 303 | 404 |
|---|---|---|---|---|
| HEAD before 2.1 (8 days, seed 101 only) | died day ~6 | | | |
| Try 1: childhood + food fade | died day 5 | died day 6 | alive day 60 (min pop 1) | died day 5 |
| Try 2: + childhood fades in, bite effort eased in, health grows with body | died day 45 | died day 29 | died day 28 | died day 8 |

- The bite-cost rise to 0.55 (structure pass, 8d5818b) is what broke founding: random brains bite much of the time. With `bite_cost=0.1` all three tested seeds lived to day 8; with 0.55 two of three died before day 8.
- Children die a lot: 16–30% of all deaths are children; only 10–16% of children touch kin at a sample (42% in the dwindling world), so parental huddling hasn't evolved in 60 days. Nursing moves ~2,000–2,900 energy per run (about 100–150 pellets' worth): mostly accidental.
- Deaths now come in years 3–4, when the winter ramp reaches full strength (day 30), and from slow dwindling after the founding food ends.
- Not tried (Patrick asked for no long tuning rounds): no-childhood control at 60 days, a longer `curriculum_days` now that food has its own clock, a gentler winter ramp, lower `juvenile_cold`, `bite_cost` lower for good.

## Milestone 2.2: longer-horizon brains (v16)

- **Genome:** `leak[kMaxHidden]` (per-tick blend, 1 = instant; `memory_s(j, tps)` gives seconds) and `fov` appended at the end; `kMaxHidden` is 40. `Genome::random` log-spreads leak from 1 to 1/900 with golden-ratio steps so any active prefix is mixed. Converted genomes: leak 1, fov = the world's old `cfg.fov`.
- **Brain:** `reward_base` gone; `v_w`, `v_e` (kMaxHidden + kInputs each), `v_prev`, `delta`. `learn()` is called after `step()` in `World::think`. Config "Longer-horizon brains" block at the end of Config (`value_*`, `fov_*`, `leak_slowest_s`, `mut_leak_sigma`).
- **Sight:** `World::sight_range(g)` and `World::vision_upkeep(g)`; `cfg.fov` is now only the converted-genome default and the page's fallback.
- **bite_cost** 0.30; 0.55 and 0.1 migrate on load.
- **Tests:** `tests/test_memory.cpp` (slow vs fast neurons, value predictor anticipates a delayed reward and stays bounded, fov changes sectors/range/upkeep, v15 world and family fixtures `tests/data/world_v15.veldt`, `family_v15.vfam`).
- **Bench (v16):** 0/8 reach day 60; on 7/16/37/20, off 6/36/49/15. Worse than v15's 45/29/28/8. Untested suspects: half of founders' neurons are slow (sluggish random behaviour); the value guess starts at 0 so early surprises are larger than the old baseline. Cheap next checks: founders with all-instant neurons (only mutation adds slow ones), or a lower `learn_gain` early in life.

## Milestone 2.3: acoustics, plus two 2.2 fixes (v17)

- **Brain fixes (`brain.cpp`, `genome.cpp`):** the value guess skips `in::kNoise` (in `value()`, its trace and the trace norm) and its weights fade by `learn_forget` per tick like the actor's. `Genome::random` makes ~80% of neurons instant and log-spreads the rest from 1 s to 30 s (was half slow).
- **Pitch (`world.cpp`):** `out::kPitch` (sigmoid). `call_pitch_` sits beside `call_loud_` (derived each tick, not saved). Hearing queries the longest range, then `heard_loudness()` per caller; `in::kHearPitch` is the loudest heard call's pitch as 2p − 1. Metabolism: `call_cost × loudness × call_cost_factor(pitch)`.
- **Wolves (`World::think_wolf`, `wolf.cpp`):** `win::kHearLeft/Right` sum heard loudness by side (behind counts fully on its side, like scent); `WolfGenome::add_hearing_instinct` (turn ±2.5, thrust +0.3 each) is in `instinct()` and is added on load to v16 wolves and the wolf hall of fame.
- **Converted brains** have zero pitch weights, so they call at mid pitch (0.5): 30 units, cost × 1.0, as before v17.
- **Stats:** `mean_call_pitch`, `near_wolf_call_pitch`, `wolves_hearing_share` (−1 = no sample), charted on *Calls, family and mates*; frames carry `pitch100`; rings are amber/wide for deep calls and violet/tight for shrill.
- **Tests:** `tests/test_acoustics.cpp` (value ignores noise and fades, pitch range and cost, heard pitch, wolves turn toward deep calls and miss distant shrill ones, v16 world and family fixtures).
- **Bench (v17):** reseed=0 still 0/4 reach day 60 (15/13/42/16, mean 21.5 vs v16's 20). The brain fixes didn't move founding survival; thirst and cold deaths after the founding food fades are the likelier cause.

## Milestone 2.3b: call tone and sound through obstacles (v18)

- **Tone:** `out::kTone` (tanh), `in::kHearTone` (slot 80). `call_tone_` beside `call_loud_`/`call_pitch_`; `callers_` lists the creatures calling at the start of the tick (creature hearing and wolf hearing iterate it instead of the hash).
- **Occlusion (`acoustics.cpp`):** `build_occluders()` gathers loose objects (damping from `PhysicalProps`, × `occl_wedged` if wedged, computed with an x-sweep that mirrors `World::wedged`), trunks, canopies and creature bodies into a 4-unit grid. It is mutable derived state, rebuilt lazily whenever `tick_` has moved on since the last build (`occl_built_for_`), so save/load and the live inspector stay deterministic. `sound_transmission(from, to, pitch, skip_a, skip_b)` adds terrain rise above the head-to-head line (sampled every 4 units), walks the grid cells on the line (DDA, stamps to visit each obstacle once) and returns `exp(-damping × occl_diffraction(pitch))`. Config knobs: "Sound through obstacles" at the end of Config.
- **Fades and learning:** heard pitch and tone × `min(1, 2 × loudest)`; `World::think` zeroes the pitch and tone wobble while not calling, so no trace builds on them.
- **`call_range_low` 58** (46 migrates on load). Wolf scent stays 40.
- **Stats:** `mean_call_tone`, `near_wolf_call_tone` (stored 0..1, -1 no sample), `sheltered_call_muffling` / `exposed_call_muffling` (8 probe spots at half the call's range, split by caller enclosure ≥ 0.5).
- **Speed:** about 25% slower per tick than v17 on Patrick's 116-creature world (0.55 vs 0.44 ms/tick). Hot spots: `sound_transmission` and `build_occluders`. If it matters, skip occlusion for calls already below a loudness floor, or cache per caller.
- **Tests:** `tests/test_sound.cpp` (tone independent of pitch and free, smooth fade, stones/piles/fruit, trunks/canopies/bodies, hill shadow, stone ring vs wolf and kin, muffling stats, silent traces, `learned_amount`, v17 world and family fixtures).
- Not benchmarked (Patrick is playtesting a 300+ day run himself). Milestone 2.4 (long-run benchmarks and the `reseed=0` die-out diagnostic) is next.

## Milestone 2.3c: shade, smooth shelter, felt relief, safe founding years (v19)

Prompted by Patrick's 12-seed `reseed=0` check on v18: 0/12 reached day 100 (mean 22.6 days, best 82), 0/12 built an enclosure, every lineage stuck between freezing thin coats and overheating thick ones. Physics only; wolves, food rates, thirst clock and normal winters untouched.

- **Shade (`shelter.cpp`):** `ShelterHere::shade`: crown 0.65 (fading 1.5 units past the edge), trunk within enclosure range 0.15, enclosure up to 0.6, combined as sun let through. `felt_temp` subtracts `shade_cooling` × shade × light × max(0, ambient): no effect at night or in the cold. Enclosure warmth × (1 − clamp(ambient / 0.5)), `enclosure_warmth` 0.28 (0.2 migrates on load).
- **Enclosure curve:** per-side closure (loose stone/branch 0.85 per side it reaches into, wedged 1, trunk 1), `min(1, (n / 7)^1.3)`. Constants at the top of `shelter.cpp`. `shelter_at` now calls `wedged()` for objects within enclosure range.
- **Felt relief (`body.cpp`, body upkeep):** `brain.feel(thermal_comfort_reward × (stress_before − stress_after))`, stress = distance outside −0.3..0.5.
- **Hard years:** rolled only from `year() >= hard_year_from_year` (3).
- **Sound grid:** `add_object`/`add_tree`/`add_creature` reset `occl_built_for_`.
- **Tests:** `tests/test_shade.cpp` (shade in sun vs night, body in shade, smooth curve, wedged > loose, relief, no hard years before year 3, same-tick sound grid, v18 fixture). `a_tree_alone_is_a_small_enclosure_...` in `test_body.cpp` now expects a small nonzero enclosure next to a trunk.
- Not benchmarked: Patrick runs a 10-seed sweep himself next. Things to look for: `mufN > 0` (sheltered callers), shelter ratio vs baseline in summer, thirst deaths in summer, coat spread, and how many worlds pass day 30.

## Engine speed and backup UX (Dec 13, still v19)

Patrick skipped the slow Milestone 2.4 sweep (enough v19 data plus his own day 200+ live run) in favour of speed and backup polish. No physics, difficulty or format change; hashes unchanged (checked against the previous build on seed 1008 and a copy of his day-200 world).

- **Multi-core think:** `World::set_threads(n)` (runtime only, default 1, not saved). `World::think_creatures()` in `world.cpp`: builds the sound grid, pre-draws noise and exploration normals from `rng_` in creature order, senses everyone in parallel (`sense(..., &seen_idx)`), then decides (`World::decide`) in waves so the one cross-creature read (`in::kNeighborResting`, the nearest seen creature's *fresh* rest output if it comes earlier in the list) matches the sequential loop. `sound_transmission()` keeps visit stamps `thread_local`, keyed by `occl_gen_`. Anything new read in `sense()` must stay read-only, or be added to the wave rule if it reads another creature's state that `decide()` writes. `tests/test_threads.cpp` catches violations (verified by breaking the wave rule: it fails).
- **Speed:** fresh 150-creature world ≈2.5× at 4–6 threads; a mature ~80–100 world ≈1.3–1.5× (acting, collisions and upkeep stay single-core). Biggest single-core cost left in a mature world: the grab and shove loops over all objects in `act_hands` (they call `wedged()` live because objects move during the act pass). A spatial index that stays exact while objects move would be the next step.
- **Wedged flags:** `refresh_wedged()` (body.cpp) equals `wedged()` for every object. Trusted by `wedged_at(i)` only inside `wedged_window_` (the metabolism loop and `record_stats`) and rebuilt if the object or tree count changed; elsewhere `wedged_at` calls `wedged()`.
- **Live page:** *Multi-core* checkbox (`cmd=multicore&on=1`, up to 4 cores, kept across new/loaded worlds, off at startup). *Worlds & backups*: **Save backup** (`cmd=save_backup&name=`; unique file next to `world.veldt`, never overwrites), **Delete** (`cmd=delete_backup&file=`; `is_safe_filename`, `.veldt`/`.veldt.bak` only, never the active world file), and *Start new world* / *Load* skip the `world-before-day-N` copy when the current world has 0 alive (dialog and notice say so).
- **Docs:** ROADMAP gains Milestone 2.5 (viewer, charts and speed UX polish) before Milestone 3; 2.4 is deferred.

## Viewer, charts and speed polish (Milestone 2.5, Dec 13, still v19)

Viewer and `apps/live/main.cpp` only; worlds and hashes unchanged.

- **Speed loop (`simulate()` in `apps/live/main.cpp`):** a target speed runs owed ticks in slices of at most ~50 ms, caps the backlog at 0.1 s of ticks, and sleeps 8 ms only when nothing is owed. Status JSON adds `capacity_speed` (ticks / time spent stepping, smoothed) and `ms_per_tick`; `achieved_speed` is now smoothed (0.5 s windows, ease 0.3) and both restart when the target changes or the world pauses. At low targets `capacity_speed` reads low (the CPU idles between slices), so the page only trusts it to say "computer is the limit" or "plenty of headroom".
- **Page (`viewer/live.html`):** `SPEEDS` slider steps (0 = Max), `showSpeed()` writes the meter, text and Multi-core hint; `setSpeed()` keeps the slider where the user put it until the server reports the new target. Keyboard: space, `[`/`]` (or `-`/`+`), `Z`, `Esc`. `toast()` shows new notices.
- **Charts (`charts()` in `viewer/veldt-view.js`):** declared with `def(id, s => [line(name, values, color, unit, {extra, fmt})])`. Helpers: `avg()` (smoothed, half-window `K` = max(6, n/240)), `perDay()` (trailing day total, samples per day from `s.day`), `raw()`. `extra` lines start hidden; choices persist in `localStorage` as `veldt.lines.<canvas id>`, the tab as `veldt.tab`. All-null/zero lines are dropped and listed as "Nothing yet". To add a chart: a `chart-block` with `data-tab` and a `.legend` in `live.html`, its key in the `ids` list in `start()`, and a `def`.

## Review fixes & Early Hominid plan (Dec 13, Gemini)

- **Review fixes (`947e8a5`, still v19, 151 tests):** `save_backup` now uses atomic `save_world()` (creates parent dir + `.tmp` rename) and strips trailing `.veldt`; `is_safe_filename()` rejects embedded NUL bytes; `POST /api/control` checks `Origin` when present; `World::set_threads()` capped to 1..64 and `Pool::run()` clamps helpers + uses an RAII waiter; `think_creatures()` reuses `par_cursor_`; added multi-hop resting wave-chain and thread-clamp tests in `tests/test_threads.cpp`.
- **Early Hominid emergence plan (Milestone 2.6 in `ROADMAP.md`):** Patrick wants Veldtlings to evolve toward early-hominid behaviors (proto-behaviors around day 50–150, maturing over 200–400+ days) while staying strictly zero-scripted. Four phases: (A) `220 × 220` zoned landscape, renewable forest branches (fixing post-wildfire stick extinction), denser rocky hill stone outcrops, `insulation` property + pelts/fibers, loose-object spatial index; (B) narrow human-like body hair + second body/drape carry slot (`out::kWear`); (C) 3–4 personal path-integrated place-memory spots (no global map or A*); (D) longer lives/childhood, juvenile-weighted observational trace nudges, and multi-timescale eligibility traces.

## Milestone 2.6 Pass 1: object index, 220 map, materials and wearing (v20)

- **Step 0 finding (v19, 4 fresh `reseed=0` seeds to day 45):** three died out (days 9, 33, 33). 75–80% of deaths are starvation amid hundreds to thousands of pellets; each winter halves the population; then a wildfire or a few wolf kills finish off 15–25 survivors. No direct frost deaths. Patrick chose option 1 (`food_cold_keep`, done) and "maybe" option 3 (fewer fire/wolf deaths in tiny populations): only in a small physical form (e.g. fire spread tied to fuel/density, never a population check), and propose it to him before building if no clean physical version exists. Not started.
- **Object spatial index (`object_index.cpp/.hpp`, commit a7e7b11):** a 4-unit cell grid of object indices. Rule: every write to an object's `pos` calls `objg_moved(i)`, every append `objg_added()`; `erase_if` on objects invalidates it (rebuilt lazily by `objg_ensure()`, which `think_creatures` calls before the parallel sense). `objects_near(p, r, sorted, fn)` visits candidates; pass `sorted=true` wherever the loop's order or early exit affects the result. Loops whose subject moves during the loop (shove, separation, wolves vs piles) query with a 1.0 drift margin and fall back to the brute-force remainder if the subject drifts further; keep that pattern or hashes change. Scratch lists are a thread_local deque (a vector of vectors dangled on nested queries). `set_object_index(false)` = old scans, for checks.
- **Fresh worlds are 220 × 220** with area-tied counts ×1.9 (see `config.hpp` comment); loaded worlds keep their size. Several old tests pin `world_size = 160`.
- **Materials:** `obj::kPelt` (4) and `obj::kFiber` (5), `kKinds` 6, `PhysicalProps::insulation`. Pelts drop only from kills (wolf killed by creatures; grazer killed by creatures or wolves). `age_soft_object()` handles cure and condition; a worn/held pelt cures, a cured one decays slowly even on the ground. Renewable wood (windfall + deadwood) and stone outcrops are in `body.cpp` (`update_trees`, `scatter_objects`).
- **Wearing:** `Creature::worn` (object id; the object's `held_by` is the wearer too, so grab code must skip worn things), `act_body()`, `worn_insulation()`, `body_upkeep` uses it. `coat_band_now()` narrows the coat gene's warmth range over `coat_band_days` from `coat_band_from_day` (set to the load day for converted worlds).
- **Format v20:** `snapshot_v19.hpp`, `convert_v19.hpp` (adds the wear row with bias −2, zeroes sense columns 81–84). Chain: v14 → … → v19 → v20.
- **Quick survival check on the 220 map (v20, `reseed=0`, 40 days):** seeds 101/202/303/404 died out on days 28, 8, alive at 40 (63–77 creatures), 15. Same 1-in-4 as v19. Deaths are mostly starvation with food near its cap, then wolves (~10–15%), fire small. Up to ~20 creatures wear something by chance in the first days; pelts 5–15 lie about. This is the same Step 0 problem, not something Pass 1 introduced or fixed.

## Milestone 2.6 Pass 2: place memory, learning by watching, longer lives (v21)

Details in docs/CHANGELOG.md. Pointers for the next Claude:

- **Place memory** lives in `core/src/place.cpp`, called from `metabolize` (single-threaded). Spots are world coordinates (exact path integration) plus a hash-driven drift, so the world RNG stream is not touched. Senses in `World::sense` (read-only). `World::remember_place` is a test/god helper.
- **Learning by watching** is `World::imitate`, called from `decide` with the index of the nearest seen creature. It may read only fields that `decide` does not write (held, worn, ate, body_temp, genome, pos, age) — reading the neighbour's `act` would break the 1-vs-4-thread rule (see the wave note under Engine speed). `Brain::imitate` writes only the watcher's own `dw_*`.
- **Traces:** `trace_keep(g, j, cfg)` in `brain.cpp`. **Grip:** `explore_while_holding` in `decide`.
- **Longer lives:** defaults 10 / 1 days; v20 and older worlds on 5 / 0.5 move on load (as does `tool_reward` 0.12). Old tests whose scripted creatures wait for maturity without food pin `maturity_days = 0.5`.
- **Not measured yet** (Patrick asked for short tests only): whether creatures return to their home (`near_home_share` above chance), avoid bite sites, or spread grab/wear habits faster with `social_learning` on. An 8-day `reseed=0` smoke run is in the commit notes. Hidden-weight plasticity (`w_in`/`w_rec`) was left out (memory and speed).
- Patrick's "maybe" (fewer fire/wolf deaths in tiny populations) is still not built: no clean physical version found.
- **Playtest fixes (same v21 format):** only drapeable things are worn (`drapes()`), loose branches rot over ~30 days (`kBranchRotDays`), narrow sight cones are no cheaper than the base cone. Patrick declined natural-death pelts: pelts stay kills only.

## v22 Overhaul (Dec 14, Gemini)

Clean save-format break (`kVersion = 22`, `kInputs = 128`, `kUsedInputs = 101`, 179 tests, `tests/test_overhaul.cpp`). Details in `docs/CHANGELOG.md`. Key notes for future work:

- **Format & safety:** Legacy v14–v21 converters and fixtures were removed (`backup-v21` keeps v21). `tools/freeze_structs.py` includes `Boulder` and is ready for `v22 → v23`. `apps/live/main.cpp` refuses to start if `world.veldt` fails to load (never renames/overwrites saves).
- **Determinism pitfalls fixed in v22:** `World::sense()` uses `objects_near(..., sorted=true)` for meat scent sums so object-index order matches plain scans bit-for-bit; `World::act()` uses `reach + kMaxObjectRadius` so large `kCarcass` (`0.70`) objects aren't clipped; `World::imitate()` reads only non-`decide` fields (`enclosure`, `fire_heat`, `speed`, `body_temp`, start-of-tick `call_loud_`/`call_pitch_`/`call_tone_`) so 1-vs-4 threads match bit-for-bit.
- **Tuning pass (`24ce3cd`):** Boulders are sensed in `kObjectSector` and `kHardLeft/Right`; alcoves are shallower 3-boulder ledges (`enc ≈ 0.45–0.55`) placed 20–35u from ponds; `World::spark()` lights nearby loose tinder (`kFiber`/`kBranch`) first before bone-dry grass; rebalanced tubers (`dig_rate = 0.06`, `lush & fert ≥ 0.55`, `-0.15` fertility), knapping (`0.08`), trail regrowth (`0.007`), and torpor ramp (`8 s`).
- **First live run (`seed=1`, `reseed=0`):** Survived organically to Day 100 (`0` reseeds, 127 alive, 3 species, 329 wolves killed vs 321 wolf kills), with evolved weights on `HomeLeft/Right → Turn`, `HeldSharpness → Bite`, `Torpor → Rest`, and `WindLeft → Turn`, plus net stone accumulation inside alcoves.
- **Built-in nudges (Patrick's choice):** v22 extended `tool_reward` to knapping (`0.6×`), carcass butchering (`1×`), and tuber digging (`1×`), and extended `World::imitate()` to sheltered/fireside rest and juvenile vocal pitch/tone. Patrick chose to keep them for now; revisit if he wants purer food/pain/thermal-only learning.
- **Hands vs. Bite:** Patrick noted he'd eventually like to experiment with a separate `Use` vs `Bite` actuator, but intentionally left `out::kBite` (10 actuators) unchanged for now.

## v23 Cognitive Core, Stage 1 (Dec 14)

Details in docs/CHANGELOG.md. Pointers:

- **Brain:** `Genome` holds sorted `nodes` (hidden neurons by id) and `links` (by target, then source) with derived slots (`LinkGene::s`, `d`) from `Genome::index()`. Any edit of nodes or links must end with `index()`; the helpers `set_link`, `set_direct`, `remove_link`, `add_node`, `clear_links` do. `Brain::step` makes two passes over the links (into neurons with last tick's hidden state, then into actions with this tick's). Learning arrays are per link index (`Brain::dw`, `e`) plus per-action drive (`dw_b`, `e_b`).
- **Tests:** a test creature that "always does X" is `Genome g; g.b_out[...] = ±10` (no links). Wire a sense with `g.set_direct(out::kX, in::kY, w)`.
- **Mutation and ids:** `Genome::mutated(rng, cfg, next_node)` and `Genome::random(rng, cfg, next_node)` take the world's counter. `Genome::random(rng)` (no counter) is for assay controls and tests.
- **Wolves:** `World::wolf_ate()` fills the belly and pulls the den; `World::feed_wolf()` is the test/god helper. Edge wolves: the timer always counts down; a wolf arrives when below the floor and the timer is 0.
- **Quick check:** v23 kept 3/3 seeds alive at day 8 vs v22's 1/3, but both lose ~85% of founders on day 1, and day-8 assays are 0–1.5 pellets/min. The day-1 crash is the next thing to look at if the 150-day gate fails; the agreed fallback is a larger founder pool (350–400), not a sense bias.
- **Gate 1 (Gemini, `docs/v23-stage1-review.md`):** failed on foraging (mean 7.3 pellets/min) and `reseed=0` survival (1/4). Fixes and tuning followed (380 founders, add-link 0.45, split 0.06, drop 0.10, `cross_keep_disjoint` 0.75, `species_distance` 0.9, then 0.62 after Gate 2); 8-day checks improved on all three seeds. Gate 2 (`docs/v23-stage1-fix-review.md`): 2/4 to day 150, Gemini rates it a conditional pass. Re-running the 150-day gate is Patrick's call each time; Stage 2 waits for his go.

## v23 Cognitive Core, Stage 2 (Dec 14)

Details in docs/CHANGELOG.md. Pointers:

- **Switches:** `normalized_td`, `nonlinear_critic`, `slow_intent`, `rest_replay`, `curiosity` (Config, all on; `World::set_mind_switch(name, on)`; live page *Mind*; bench `name=0`). Compare them one at a time, and with learning off, before believing any of them.
- **Where:** all in `core/src/brain.cpp` (`Brain::learn` for normalized TD, critic and storing moments; `Brain::replay`; `Brain::intend`; `Brain::wonder` + `Brain::predict` for curiosity). `World::decide` calls wonder → learn → (actions) → trace → intend → predict. `World::draw_exploration` draws the normals (keep 1- and 4-thread draws identical).
- **Intent senses:** `in::kIntent0..3` = slots 101–104, `kUsedInputs` 105; `sense_count(cfg)` (101 when `slow_intent` is off) bounds where founders and add-link mutations draw from.
- **Gotcha:** halving the fast tries when intents are on (`intent_fast_explore` 0.5, as planned) cut births by half or more in 4-day checks; it is 1.0.
- **Review fixes (`docs/v23-stage2-review.md`):** intent tries are OU walks per unit, traces per unit timescale, `intent_forget`; imitation respects `td_norm_learn_max`; curiosity passes through `learn(..., intrinsic)` and is never stored for replay.
- **Gate 1 for Stage 2 failed** (`docs/v23-stage2-gate-review.md`): curiosity × normalized TD over-rewarded grab/drop loops and lifetime learning swamped evolution. Retuned (curiosity 0.005, `td_norm_floor` 0.1, clip 2, cap 1.5, `intent_rate` 0.03). Watch `stage2:` drops/100cd and learned over long runs.
- **Not done:** re-running the Stage 2 150-day gate after the retune (Patrick decides when); Stage 3 (turning the v22 extras back on one at a time).

## Open ideas (not started)

- Learning reward for using a tool (other than food) is small (`tool_reward`); try exploration off on grab only.
- Shell hardness can now evolve (per-strike crack chance): watch `nutHard` in long runs.
- A benchmark control with `shelter 0`, to see whether shelter-seeking is emerging.
- Long runs (300+ days) to see fruit genomes evolve under use (Patrick's selective-breeding idea): done as mechanics, not yet measured.
- Fire use emerging: watch cold-near-fire share and torches in long runs. Colder winters would make fire more valuable.
- A 3D or more immersive view (Patrick liked his dad's ACS Three.js view).
