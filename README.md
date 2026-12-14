# Veldt

An emergent artificial-life sandbox in C++20. Creatures have bodies, local physical senses and ten continuous actuators — everything else has to evolve.

![Veldt live view](docs/live-view.jpg)

---

## Philosophy

Nothing in Veldt is scripted for the main creatures. There are no `forage()`, `flee()`, `build_shelter()`, or `crack_nut()` commands — only ten continuous actuators (`thrust`, `turn`, `bite`, `grab`, `signal`, `rest`, `reproduce`, call `pitch` and `tone`, `wear`) driven by a small evolved recurrent brain that grows its own wiring. Foraging, mate choice, group defense, tool use, sheltering, and fire use must all emerge as physical consequences of evolution and lifetime learning.

## How the world works

* **Bodies, brains & childhood:** Creatures evolve morphology (`size`, `speed`, `vision`, sight-cone width, `coat`, `diet`, `plasticity`) and a sparse, growing brain (v23): founders start with 25–30 random links and no hidden neurons; evolution adds and drops links and splits links with new leaky neurons (instant reflexes to ~60 s memory), each link costing a little energy. Neurons carry ids, so two parents' brains line up when they mate. Stage 2 adds five switchable learning aids: surprise-normalized learning steps, a small nonlinear critic, four slow intention units, replay of surprising moments while resting, and curiosity about its own body. Lifetime learning is reward-modulated Hebbian, gated by a learned TD value signal (dopamine-like surprise) on each creature's own hidden state and senses. Creatures live a full year (`10` days) and grow up over a day: offspring start small (`55%` adult size), chill faster when alone, and can warm up or nurse physically from close kin. Each creature remembers three places from its own life (home, a good meal, where it got hurt) and senses which way they lie; young ones also pick up habits by watching close kin succeed (eating with a tool, keeping warm in a pelt). Both have on/off switches on the live page.
* **Living landscape & plants:** A deterministic `220 × 220` continuous arena (older saves keep `160 × 160`) at `30 Hz` with heightmap hills, valley ponds, day/night light, seasons with droughts and hard winters, a `32 × 32` soil moisture & fertility grid, and wandering wind. Nut trees and fruit trees age, die, and evolve — uneaten nuts sprout mutated nut trees with harder or softer shells, and eaten fruit passes seeds through creature guts to sprout mutated fruit trees.
* **Property-based tools, shelter & fire:** Stones (clustered on rocky outcrops), branches (shed by trees, rotting slowly on the ground, so wood regrows after fires), fruit, nuts, pelts (from kills) and plant fibre interact through shared physical properties (`hardness`, `length`, `mass`, `edibility`, `insulation`) sensed bilaterally (left/right) and by touch when held — no kind-based recipes. Letting go while slow sets an object down gently; clusters wedge together into persistent piles that block wind chill, trap body heat, cast shade in summer (as do tree crowns), keep wider wolves out of narrow gaps, and act as stone firebreaks and hearths. Anything soft and limp (pelts, fibre) can be worn on the body (`wear`) for warmth, at a cost in energy and summer heat; body hair now covers only a narrow range. Lightning and stone-on-stone sparks ignite dry grass and wood, producing radiant warmth, torches, smoke, ash, and cooked food.
* **Ecosystem & social life:** Neural wolves and grazers roam the arena (wolves keep a loose den, a full belly slows them, and only two at a time drift in from the edge, slowly); creatures share directional calls with evolvable pitch (deep calls carry far but also reach wolves, shrill calls stay local) and tone (free to carry meaning), muffled by stones, piles, trunks, hills and bodies in the way (shrill calls far more than deep ones), kin scent, mate choice (sexual crossover), species census with young-species breathing room, and social senses of their nearest neighbour's held item, eating, and resting.
* **Deterministic & measurable:** Fixed timestep, single seeded PCG32 stream, world state hashes, standalone foraging skill assays, metric-based Highlights, and a multi-seed headless benchmark (`veldt_bench`).

## Observed emergence so far

* **Foraging:** Evolved populations eat **20–23 pellets/min** alone in the 60 s skill assay (`100%` eating) vs. `0.4–0.9` for random brains (~25–50× improvement).
* **Predator-prey arms races:** Body size and speed co-adapt with wolf pressure, flipping kill ratios from wolf dominance to group defense and wolf-killing.
* **Mating, diet & plasticity:** Two-parent births rise from `<10%` to `25–30%`, herbivore diet specializes down to `~0.05`, and lifetime learning (`plasticity`) evolves upward in richer worlds (`1.8×`).
* **Tool use & living plants:** Held-tool nut cracking spreads across generations (`15–70` cracks per 100 creature-days in multi-seed runs), and tree hardiness evolves upward under natural turnover (`+29%` over 125 days).
* **Still hard / in progress:** Deliberate shelter piling, fruit knocking, winter fire warming/torches, and alarm calls — see [ROADMAP.md](ROADMAP.md) (Milestone 2 & 3, including the upcoming 3D diorama viewer).

---

## Quick start

Requires CMake 3.20+, Ninja, and a C++20 compiler (macOS Command Line Tools is enough).

```bash
# Build and run unit tests (198 tests)
cmake -S . -B build -G Ninja
cmake --build build
./build/veldt_tests

# Watch a world live in your browser (http://127.0.0.1:8080)
./build/veldt_live
```

At `1×`, one simulated day takes 2 minutes and uses ~2% of one CPU core. The live world autosaves to `out/world.veldt` every 2 minutes and on quit (`--new --seed 7` starts a fresh world). The *Multi-core* checkbox (or `--threads N` headless) spreads thinking over up to 4 cores for faster fast-forward, with the exact same world; *Worlds & backups* saves, loads and deletes named backups.

### Mac app (`Veldt.app`)

```bash
tools/mac/build_app.sh
```

Builds a lightweight native `WKWebView` wrapper (via `swiftc`, no Xcode required) and installs `Veldt.app` into `~/Applications`.

### Headless replays & benchmarks

```bash
# Run 30 simulated days headlessly and export a self-contained HTML replay
./build/veldt_headless --days 30 --seed 1 --save out/world.veldt --html out/run.html

# Multi-seed controlled benchmark (learning on/off, optional config overrides)
./build/veldt_bench 60 101 on fire=1
```

---

## Project layout

| Path | What's inside |
| :--- | :--- |
| `core/include/veldt/` | Public headers (`config.hpp`, `genome.hpp`, `brain.hpp`, `world.hpp`, wildlife, assay) |
| `core/src/` | C++20 simulation engine (world tick, brain, genome, body, soil, shelter, fire, terrain, snapshots) |
| `apps/live/` | Local HTTP server, live controls, and Highlights detector (`veldt_live`) |
| `apps/headless/` | Headless simulation runner and HTML replay generator (`veldt_headless`) |
| `viewer/` | Live 2D canvas, interactive tabbed charts, and live brain inspector |
| `tools/` | Multi-seed benchmark (`bench.cpp`), Mac app builder (`tools/mac/`) |
| `tests/` | Deterministic unit test suite (`veldt_tests`, 198 tests) |
| `docs/` | [Changelog](docs/CHANGELOG.md) and [dev handoff](docs/HANDOFF.md) |

## Further reading

* [ROADMAP.md](ROADMAP.md) — Current milestones (Deeper Emergence → 3D Diorama → Lab & God Tools)
* [docs/CHANGELOG.md](docs/CHANGELOG.md) — Full chronological development log & save-format history (v1–v23)
* [docs/HANDOFF.md](docs/HANDOFF.md) — Architecture map, sense indices, and contributor / AI session guide
