# Veldt

An emergent artificial-life sandbox. Creatures have bodies, local senses and a handful of muscles; everything else has to evolve. See [ROADMAP.md](ROADMAP.md) for the plan.

**Status: Phase 0 done, plus a live view.** A deterministic C++20 core in which creatures evolve to forage, a live 2D view in the browser, and replay files for comparing runs.

![Live view](docs/live-view.jpg)

## Build and test

Needs CMake 3.20+ and a C++20 compiler (Apple clang from the Command Line Tools is fine).

```bash
cmake -S . -B build -G Ninja
cmake --build build
./build/veldt_tests
```

## Watch it live

```bash
cd ~/Veldt
cmake --build build
./build/veldt_live
```

This opens the live view in your browser at http://127.0.0.1:8080. The world runs nonstop: pause it, run it at 1×, 5×, 20× or as fast as one core allows, click a creature to follow it, and run the skill test whenever you like. Charts update as it goes.

The world is `out/world.veldt`. It saves itself every 2 minutes and when you press Ctrl-C in Terminal, so the next `./build/veldt_live` carries on where you left off. `./build/veldt_live --new --seed 7` starts a fresh world and keeps the old one as `out/world.veldt.bak`. The page only listens on this Mac.

At 1× it uses about 2% of one core. One simulated day is 2 minutes at 1×.

## Run headless and make replays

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
| Live server (simulation thread + tiny localhost web server) | `apps/live/main.cpp` |
| Frame and stats encoding shared by both | `apps/common/encode.hpp` |
| Live page, replay page, shared drawing code and styles | `viewer/` |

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
