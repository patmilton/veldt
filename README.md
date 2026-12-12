# Veldt

An emergent artificial-life sandbox. Creatures have bodies, local senses and a handful of muscles; everything else has to evolve. See [ROADMAP.md](ROADMAP.md) for the plan.

**Status: Phase 0** — a deterministic, headless C++20 core plus a 2D replay viewer, built to prove that creatures can evolve to forage before any 3D or Mac app work.

![Phase 0 replay viewer](docs/phase0-replay.jpg)

## Build and test

Needs CMake 3.20+ and a C++20 compiler (Apple clang from the Command Line Tools is fine).

```bash
cmake -S . -B build -G Ninja
cmake --build build
./build/veldt_tests
```

## Run

```bash
./build/veldt_headless --days 30 --seed 1 --save out/world.veldt --html out/run.html
open out/run.html
```

This prints one line of stats per simulated day, then a summary and a foraging assay. `out/run.html` is a self-contained replay page. It plays clips from the start, middle and end of the run. You can click any creature to follow it and see what it is doing, zoom in on it, and read charts that explain themselves. Hover a chart to read values.

### Continue a world into later generations

`--save` keeps the world at the end of a run, and `--load` continues it:

```bash
./build/veldt_headless --load out/world.veldt --days 30 --save out/world.veldt --html out/run.html
```

`--days` then means "days to add". The charts show the world's whole history. A continued run is bit-for-bit identical to one long run (`snapshot_resume_matches_uninterrupted_run` tests this).

`--control` runs a new world without heredity: offspring get random brains. That is the baseline evolution has to beat. `--help` lists every option.

The runner is single-threaded, so it stays cool. A 30-day run takes about 20 to 30 seconds on an M4.

## What's in Phase 0

| Part | Where |
| :--- | :--- |
| All tunable numbers | `core/include/veldt/config.hpp` |
| PCG32 random generator | `core/include/veldt/rng.hpp` |
| Spatial hash (counting sort, deterministic order) | `core/include/veldt/spatial_hash.hpp` |
| Genome: brain weights plus body genes, mutation | `core/src/genome.cpp` |
| Recurrent brain with direct input-output links | `core/src/brain.cpp` |
| World tick: sense, think, act, collide, metabolize, breed | `core/src/world.cpp` |
| Foraging assay (standard skill test) | `core/src/assay.cpp` |
| Save and load | `core/src/snapshot.cpp` |
| Headless runner and replay writer | `apps/headless/main.cpp` |
| Replay viewer template | `viewer/viewer.html` |

**Creatures** sense food and other creatures in 5 vision sectors, smell food with two nostrils, and feel their energy, age, speed, bumps, a day clock and a noise input (20 inputs). They drive 7 actuators: thrust, turn, bite, grab, signal, rest and reproduce. Grab and signal are wired but do nothing until Phase 1 adds objects and sound.

**Evolution**: asexual reproduction with mutation. Brain size (1 to 24 hidden neurons), body size, leg speed and vision range are all genes, and each costs energy. A newly grown neuron starts silent, so growing a brain is neutral until it is useful. A hall of fame reseeds the world if the population ever falls below 30.

**World**: a 160 × 160 walled arena. Food grows in 7 fertile patches that drift and wax and wane over a 4-day cycle. Food starts plentiful and gets scarcer over the first 8 days (the curriculum), so random brains survive long enough for selection to start.

**Determinism**: fixed 30 Hz timestep, one seeded random stream, stable iteration order, no fast-math. The same seed gives the same world hash every run; `world_same_seed_is_deterministic` tests it.

## Phase 0 result

The foraging assay drops each creature alone into a standard arena with 500 evenly scattered pellets for 60 seconds, 3 times, and counts pellets eaten. Everyone gets the same arenas, so scores compare directly.

Mean pellets eaten after 30 simulated days:

| Seed | Evolved | Control (no heredity) | Random brains |
| :--- | ---: | ---: | ---: |
| 1 | 8.0 | 1.0 | 1.0 |
| 2 | 18.2 | 1.3 | 1.0 |
| 3 | 15.2 | 0.5 | 1.0 |

Evolved creatures forage 8 to 18 times better than random brains, and the control run stays at the random level. Evolution keeps going: continuing seed 1 to day 60 raises its score from 8.0 to 27.9. Pellets eaten per creature in the live world look flat after day 4. That is expected: the population grows until food runs short, so the live rate reflects how much food there is, not how skilled the creatures are. That's why the assay exists.
