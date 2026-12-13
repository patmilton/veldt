# Veldt handoff (Dec 13, 2026)

Read this first if you are a new Claude picking up Veldt. Then read README.md
(what the sim does, by feature) and ROADMAP.md (phases, done vs next).

## Who and how

- **Owner:** Patrick. He watches the world live in the Mac app and steers the big direction. He sometimes has Gemini make changes or write plans (e.g. `docs/tool-shelter-refactor.md`).
  - Never overwrite Gemini's work. Review it, commit it as its own commit, and build on top of it.
- **Standing rules:**
  - Commit locally on `main` as you go. There is no remote: don't push or create remotes without asking.
  - Ask before installing system-wide tools (Homebrew, Xcode components).
  - Keep the Mac cool. Use single-threaded runs, `nice`, one after another, and no long all-core jobs.
  - Stop only the programs you started. Patrick's Veldt.app may be running on port 8080. Use another port (e.g. 8099) and scratch copies of his world for testing.
- **Patrick's preferences:**
  - Strictly emergent: no scripted behaviours, local senses only, a deterministic core.
  - No forced balancing: extinction must be possible.
  - Cooking: he first said "raw meat stays raw"; the agreed fire plan (Dec 13 night) added cooking as a physical effect of fire, behind `cooking` (default on). Turn it off if he objects.
  - Childhood was skipped for now.
  - He's happy for you to "continue where it makes most sense".
  - Long-term: scarcer food, seeds that sprout, soil enrichment, and plants with a tiny mutating genome, so that selective breeding can emerge from physics, not farming rules.
- **Backward compatibility:** Patrick said it is "not a dealbreaker" to break it. Every format so far still loads, and it's cheap to keep that up with the freeze/converter routine below.

## Build, test, run

```bash
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release   # once
cmake --build build && ./build/veldt_tests                 # 103 tests today
./build/veldt_live --world out/world.veldt --port 8080     # live page (the app does this)
./build/veldt_headless --load FILE --days 1 --assay 0      # read-only smoke test (no --save)
./build/veldt_headless --seed 4242 --days 2 --assay 0      # fresh world
./build/veldt_bench 60 SEED on|off [shelter 1|0] [key=value ...]  # benchmark in thirds; overrides e.g. fire=0 food_rate_end=16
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
  - `shelter.cpp`: windbreak, enclosure, felt temperature.
  - `terrain.cpp`: hills.
  - `fire.cpp`: fire grid (fuel, flames, derived heat), ignition (lightning, sparks), spread, burning objects and trees, cooking, fire senses, gut-seed sprouting.
  - `brain.cpp`, `genome.cpp`, `wolf.cpp`, `grazer.cpp`, `family.cpp` (.vfam saved families).
  - `snapshot.cpp`: save/load plus all converters.
  - `snapshot_vN.hpp`: frozen old layouts. `genome_convert.hpp` converts v8/v11 genomes, for worlds and families.
- `apps/live/main.cpp`: HTTP server, live commands, and the highlights tracker.
- `apps/common/encode.hpp`: JSON frames and stats series for the page.
- `apps/headless/main.cpp`: the headless runner.
- `viewer/`:
  - `live.html` plus `veldt-view.js`: map drawing, charts (`charts()` defs keyed by ids), and the brain inspector's sense labels.
  - `replay.html`.
- `tools/`:
  - `freeze_structs.py`: freezes the current structs as an old version.
  - `bench.cpp`: the benchmark.
  - `mac/`: the app wrapper.
- `tests/`:
  - `test_*.cpp` (a tiny `TEST`/`CHECK` framework in `test.hpp`).
  - `tests/data/world_v11.veldt`, `world_v12.veldt`, `world_v13.veldt`: small fixtures saved by the old builds.
- `out/`: Patrick's data. Never delete or overwrite anything here.
  - `world.veldt`: his live world, day ~178, still in v11 format until the app next saves it as v13.
  - `world-before-v12.veldt`: a backup copy.
  - `world-before-day-*.veldt`: backups the app made.
  - `families/*.vfam`: 7 saved families.

## Save format and versioning (current: v14)

- Each save holds a header with the version and a layout fingerprint (sizes of key structs), then binary dumps of trivially copyable structs.
- **Before changing any saved struct** (Config, Creature, Genome, Brain, Object, Tree, StatsSample, Species, ...):
  1. Run `python3 tools/freeze_structs.py N`, where N is the current version. This writes `core/src/snapshot_vN.hpp` and refuses to overwrite.
  2. Fix the frozen file. Replace default initializers that use namespaces (`obj::kStone`, `tree::kFruitTree`) with `0`.
  3. Bump `kVersion`, add `layout_vN+1()`, and make `layout_vN()` use the `vN::` types.
  4. Write converters. When new fields go at the END of a struct, `prefix_copy(new, old, offsetof(New, first_new_field))` is enough. This works for Creature too, as long as Genome and Brain did not change size.
  5. In `World::load`, read old versions into `vN::` vectors, then convert them.
  6. Append any new World counters to `save()`, and read them only `if (version >= N+1)`.
  7. Add a fixture: build the previous commit in the scratchpad (`git archive HEAD | tar -x -C dir`, cmake, link a small program that runs seed 77 to day 0.6 and saves). Copy the file to `tests/data/world_vN.veldt`, then add a load-and-determinism test.
- **Senses:** kInputs is 80 and 79 are used (`kUsedInputs`). Adding a sense in a spare slot needs no format change: bump `kUsedInputs`, then fill it in `World::sense`. Changing the meaning of an existing slot means zeroing its weights on load (see `genome_convert.hpp`, which does this for v11 slots 54 and 57–62).
- **Families:** `family.cpp` accepts genomes of v8 size, v11 size (64 senses) or the current size.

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
| 77 | fire glow in the field of view |
| 78 | held object's heat (burning branch, hot stone) |

Wolves have 20 inputs, 17 used: 15–16 are heat L/R, and their instinct turns away from heat.

Fire is a 64×64 grid (`fire_cells`) over the world: `fuel_` regrows slowly, `flame_` burns it down; `heat_`, `fire_src_` and `smoke_src_` are derived and rebuilt every tick and on load (they must not be saved state, or resume breaks determinism). Food kind bits: `food::kMeat`, `food::kCooked`.

There are 7 outputs: thrust, turn, bite, grab, signal, rest, reproduce. Releasing grab while still and slow sets the object down; otherwise it is thrown.

## Gotchas hit so far

- Population is chaotic. Compare any balance change over several seeds (3–8), never one.
- The world is deterministic (`World::hash()`). A save, then load, then continue must equal an uninterrupted run; tests check this. Don't use `rng_` for diagnostics (the shelter baseline uses Halton points for this reason).
- The first learning reward taught creatures to stand still (moving costs energy) and to stop breeding. Now only food, water, children and pain count.
- With `learn_trace` raised to 0.985, credit for an immediate reward is weaker. The brain test pins 0.95 for that case.
- Body-arena tests: `body_arena()` in `tests/test_body.cpp` turns most features off. New features that spawn things, or that change temperature, may need switching off there.
- The live page's `smooth()` and `lineChart` treat `null` and negative values as missing. The stats encoder emits `null` for "no sample" (near-wolf calls, shelter).
- macOS `sed -i ''` and BSD tools differ from GNU. Multi-line edits are safer done with a small Python script that asserts each anchor occurs exactly once.

## Where things stand (benchmark, docs/benchmark-2026-12-13b.md)

4 seeds × 60 days each: learning on/off × fire on/off × scarce food, then the new defaults.

- **Learning does not hurt.** The earlier "learning-off cracks 2–5× more" was seed noise. With 4 seeds learning-on worlds have slightly larger populations and crack as much or more. Lasting (smoothly drifting) exploration noise did hurt, so `learn_explore_tau` stays 0.
- **Fire** starts mostly from summer lightning, a few times from creature sparks; ~110 burn deaths and ~1,100 accidental cooked meals per 60 days. No purposeful fire use yet (torches ≈ 0, cold creatures not drawn to fires).
- **Trees:** nut trees used to fill the shared `max_trees` cap and starve fruit trees out. Gut-carried seeds now only compete with fruit trees; with `seed_sprout_chance` 0.3 fruit trees hold at ~18.
- **Food:** new worlds use `food_rate_end` 19 (was 22). 16 was too harsh (refills swamp evolution). Saved worlds keep their own value.
- Fruit calories haven't moved in 60 days; plant evolution needs runs of hundreds of days.
- Earlier (v13) findings still hold: cold is a major killer, shelter only slightly above chance, fruit knocking and set-downs accidental.

## Open ideas (not started)

- Learning reward for using a tool (other than food) is small (`tool_reward`); try exploration off on grab only.
- Steeper shell selection, e.g. a cracking probability from force minus hardness.
- A benchmark control with `shelter 0`, to see whether shelter-seeking is emerging.
- Long runs (300+ days) to see fruit genomes evolve under use (Patrick's selective-breeding idea): done as mechanics, not yet measured.
- Fire use emerging: watch cold-near-fire share and torches in long runs. Colder winters would make fire more valuable.
- A 3D or more immersive view (Patrick liked his dad's ACS Three.js view).
