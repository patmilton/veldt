# Veldt Roadmap

Veldt is a calm, one-click Mac sandbox where nothing is scripted. Creatures have bodies, local senses and a handful of muscles. Foraging, sheltering, tool use, group defense and fire use should come out of physics and evolution, not out of rules.

Repository: https://github.com/patmilton/veldt

---

## Guiding principles

1. **No named behaviors.** Creatures only get continuous actuators (`thrust`, `turn`, `bite`, `grab`, `signal`, `rest`, `reproduce`, call `pitch` and `tone`, `wear`). Anything interesting must be a physical consequence.
2. **Local senses only.** No creature reads world truth. Everything it knows comes from vision, scent, sound, touch, temperature and its own body.
3. **Problems before solutions.** A behavior only evolves if the world poses a problem that the behavior solves. Every emergence goal below is paired with the pressure that makes it pay off.
4. **Deterministic core.** Fixed timestep and seeded random streams. The same seed and settings give the same world, tick for tick — enabling replays, reproducible tests and compact save/load.
5. **Measure, don't guess.** Every emergence goal has a metric. Highlights and benchmarks run on metrics, not hand-written story rules.
6. **Cool by default.** One thread while watching. Multi-core (deterministic, same world bit for bit) only when switched on.

## Targets

| What | Target |
| :--- | :--- |
| Main creatures | 100 to 300 alive at once |
| Wildlife | up to 1,000 animals on small cheap brains |
| World | 220 × 220 units (160 × 160 in v1–v19), continuous 2D + heightmap |
| Sim rate | 30 ticks per simulated second, fixed dt |
| Watching budget | 1 to 2 cores at 1× to 5× |
| Fast-forward | at least 100× real time, headless |

---

## Milestone 1 — The Living Physics Sandbox (100% done, v14)

- **Core & tooling:** Deterministic C++20 core (`veldt_core`), headless runner (`veldt_headless`), multi-seed benchmark (`veldt_bench`), 109 unit tests (`veldt_tests`), live 2D viewer (`veldt_live` + `viewer/`), and native Mac app (`Veldt.app` via `tools/mac/build_app.sh`).
- **World & climate:** 160×160 continuous arena with heightmap hills, valley ponds, day/night cycle, seasons with droughts and hard winters, 32×32 soil moisture & fertility grid, wandering wind (carrying scent downwind and chilling hilltops).
- **Bodies, genetics & social:** Full homeostasis (energy, fat, hydration, body temperature, health, stamina, age), evolvable body genes (`size`, `speed`, `vision`, `coat`, `diet`, `plasticity`, `hidden`), costly biting with speed penalty, sexual reproduction with mate choice, directional calls, kin scent, species census, social senses of nearest neighbour's held properties/eating/resting, lifetime Hebbian plasticity (~2 s eligibility traces, cheaper neurons).
- **Ecosystem & living plants:** Neural wolves and grazers with guardrails, group defense & carcasses, aging nut & fruit trees (old age, drought, fire), steeper nut-shell hardness selection, and gut-dispersed fruit seeds with a dedicated fruit-tree cap.
- **Property-based tools, shelter & fire:** Shared physical properties (`hardness`, `length`, `mass`, `edibility`) with bilateral L/R vision and held-object touch; gentle drops vs. throws; wedged piles that resist accidental shoving; solid stone/branch/trunk barriers for wolves (with creature-only narrow gaps); windbreak & enclosure shelter physics; wildfire/lightning/sparks/torches/cooking and stone firebreaks/hearths.
- **UI & controls:** Tabbed live charts, live brain inspector, metric-based Highlights, on-demand foraging skill test, *Allow extinction*, *Lifetime learning*, *Fire* and *Lightning* controls, world backup loader, and founding families.

---

## Milestone 2 — Deeper Emergence *(current — closes out the simulation core)*

Four sequential passes to unlock complex multi-step behaviors (deliberate sheltering, stone rings/hearths, fire warming, alarm calls) without adding a single scripted rule:

- [~] **2.1 — Childhood, nesting & speciation survival** *(v15: childhood, nursing and young-species protection done; fresh `reseed=0` survival still open)*
  - Offspring are born physically small and cold-sensitive, growing to adult size over `maturity_days`; staying near a parent or sheltered nook/hearth keeps them alive and warm, giving families a genuine evolutionary reason to anchor to a spot and invest in shelter.
  - Young-species protection so novel lineages (e.g. early tool/shelter experimenters) aren't wiped out before stabilizing.
  - Smooth the founding-food-to-first-winter transition so fresh random-brain worlds with *Allow extinction* (`reseed=0`) survive reliably past Day 60. *(Done: 15-day food fade, bite effort eased in over the curriculum. Worlds now last to day 28–45, but 0 of 4 reach day 60; see docs/HANDOFF.md.)*
- [x] **2.2 — Longer-horizon brain hardware *(still zero hardcoding)*** *(v16: leaky neurons with evolvable time constants, TD value learning, `kMaxHidden` 40, evolvable sight cone; see docs/CHANGELOG.md)*
  - Multi-timescale (leaky) recurrent neurons with evolvable time constants so brains can hold working memory for 10–120 s instead of overwriting state every tick.
  - A simple learned value / dopamine predictor (TD error on raw hidden state) so multi-step chains (pick up stone → crack nut; gather stones → warm night) get immediate credit assignment.
  - Higher hidden-neuron cap (e.g. `24 → 48`) and evolvable sensory cone (FOV) gene.
- [x] **2.3 — Acoustics & communication** *(v17: call pitch actuator, pitch-dependent range and cost, heard-pitch sense, wolves hearing calls by side; plus the two 2.2 fixes: value guess ignores noise and fades gently, mostly-fast founder neurons)*
  - Call pitch / loudness physics paired with **wolf hearing** — low loud calls travel far (reaching distant mates and kin, but alerting wolves), while high soft calls stay local.
- [x] **2.3b — Call tone & sound through obstacles** *(v18: tone actuator and heard-tone sense, property-based occlusion by objects, wedged piles, trunks, canopies, hills and bodies with pitch-dependent diffraction, smooth fade of heard pitch/tone, no learning on silent call qualities, deep calls 58 units vs 40-unit wolf scent, callers list. See docs/CHANGELOG.md)*
- [x] **2.3c — Shade, smooth shelter, felt relief, safe founding years** *(v19)*
- [ ] **2.4 — Long-run emergence benchmark (300–500 days)** *(deferred, Dec 13: enough v19 multi-seed data and a Day 200+ live run for now)*
  - Run multi-seed 300–500 day benchmarks to measure nut-shell arms races, fruit-calorie evolution, deliberate sheltering/piling, winter fire warming/torches, and alarm calls.
- [x] **Engine speed & backup UX** *(Dec 13, still v19, same worlds bit for bit)*
  - Optional deterministic **multi-core think** (`World::set_threads`, live *Multi-core* checkbox, `--threads N`, `threads=N`): bit-for-bit the same world as one thread; about 2.5× faster on a fresh 150-creature world and 1.3–1.5× on a mature ~80–100 world (the rest of the tick stays on one core). Off by default.
  - Shared per-tick wedged flags for shelter and sound, reusable sound-grid buffers.
  - *Worlds & backups:* **Save backup** of the running world, **Delete** per backup (never the active `world.veldt`), and no automatic backup of a world that has died out.

**Emergence scorecard:**
- *Achieved:* 48× foraging skill, wolf-fighting & body-size arms races, 25–30% mate choice, herbivore diet optimization, upward evolution of lifetime learning (`plasticity`), living plant hardiness evolution, held-tool nut cracking.
- *Target for Milestone 2:* deliberate shelter-seeking & wedged piles/stone rings, fruit knocking, winter fire warming & torches, meaningful alarm/mate calls.

---

## Milestone 2.5 — Viewer, Charts & Speed UX Polish *(done Dec 13, still v19; see docs/CHANGELOG.md)*

Viewer-only polish before the 3D milestone (no simulation changes):

- [x] **Charts:** declutter and simplify the live charts: fewer lines per chart, clearer default tabs, consistent smoothing and units, and hide series that have no data yet.
- [x] **Speed controls:** smoother, more intuitive speed choices with a target speed and live feedback on the speed actually reached, instead of jumpy *Max* swings; make clear when *Multi-core* would help.
- [x] **General viewer polish:** tidier controls and cards, clearer notices, and small quality-of-life fixes found while watching long runs.

---

## Milestone 2.6 — Early Hominid Hardware & Living Resources *(Pass 1 done in v20, Pass 2 in v21)*

Strictly biological cognitive & physical upgrades to unlock camp-anchoring, clothing, toolmaking, and cultural continuity over 50–300+ days — still zero scripted rules, menus, or pathfinders. Each major part gets an on/off toggle and clear emergence metrics:

- [x] **Step 0 — Fresh-world survival diagnosis:** *(done: starvation amid food, winter halving, then fire/wolves finish tiny populations; food now keeps longer in the cold; option 3 still open)* Diagnose and fix the `reseed=0` day ~20 die-off before making winter harder with less genetic hair.
- [x] **Pass 1 (`2.6a + 2.6b`, save `v20`) — Object speed-up, zoned `220 × 220` landscape & wearable insulation:** Build the loose-object spatial index first (bit-for-bit verified); expand fresh worlds to `220 × 220` (with proportionally scaled ponds/patches/trees/food) with rocky outcrops, renewable forest branches (fixing post-wildfire stick depletion), physical `insulation` + pelts (from kills only; raw pelts rot in ~1.5 days, cured ones last seasons) & plant fibers, narrow human-like body hair, a second body/drape carry slot (`out::kWear`), and clear 2D viewer visuals + winter-vs-summer wearing chart. Playtest before Pass 2.
- [x] **Pass 2 (`2.6c + 2.6d`, save `v21`) — Place memory & cultural continuity:** 3 personal path-integrated spots (home/comfort initialized at birth, resource, danger — fits inside 96 inputs without widening the brain), grab/wear exploration stability + `tool_reward` tuning, juvenile-weighted social imitation nudges, multi-timescale eligibility traces, and longer lifespan tested on its own.

---

## Milestone 2.7 — v22 Overhaul: Alcoves, Weather, Trails, Toolmaking & Torpor *(done Dec 14, save format v22; see docs/CHANGELOG.md)*

Clean overhaul (`kInputs = 128`, `kUsedInputs = 101`, 179 tests) plus `Veldt.app` Pause and Speed-slider reliability fixes:

- [x] **Alcoves, firelight & hearth embers:** Commutable 3-boulder ledges (`Boulder`), night-vision firelight, slower-smouldering hearths, ember rekindling, tinder-first sparks, consistent tool/torch combat on grazers, gentle drops while resting.
- [x] **Desire paths & weather:** Footstep trampling (faster trails + grass-fuel firebreaks), rainstorms, physical wetness & cured-pelt waterproofing, sheltered fires surviving rain, drought-shrinking ponds.
- [x] **Toolmaking, carcasses & tubers:** Stone flaking & spear sharpening (`sharpness`), heavy butcherable carcasses (`kCarcass`), carryable meat (`kMeat`), smoke/dry curing, and diggable buried roots (`kTuber`).
- [x] **Play, torpor, imitation & optional territorial conflict:** Juvenile play exploration (`play_explore_tau`), sheltered winter torpor, sheltered-rest & juvenile vocal-dialect imitation, and toggleable non-kin combat (`creature_combat`, off by default).

---

## Milestone 3 — 3D Diorama World *(the showcase milestone)*

- **Three.js 3D diorama viewer** inside `live.html` and `Veldt.app` with a clean **2D / 3D toggle** (zero simulation changes — driven by the existing heightmap and live frame stream):
  - Rolling terrain heightmap, ponds, soil moisture/ash tint, winter frost and drought ground.
  - Fruit trees (with visible hanging fruit) and nut trees, loose stones/branches/nuts/wedged piles.
  - Live flames, glowing torches, smoke, cooked food, day/night sun/moon lighting.
  - Creatures scaled by size/coat/fat/age (including small juveniles), wolves and grazers, with smooth orbit and follow-creature camera.
- **Visual & Mac polish:** Smooth animation, water & fire overlays, M4 Air thermal tuning.

---

## Milestone 4 — Lab, God Tools & Stretch Goals *(optional extras)*

- **Full god tools:** Drop food, stones or branches, trigger cold snap / warm front / drought, raise or lower terrain (expanding on the existing Lightning button).
- **Deep analytics:** Trait-distribution histograms and a lineage / speciation tree view.
- **100× headless fast-forward:** Explicit multi-core mode for 1,000-day evolutionary experiments.
- **Stretch physics & internals:** Separate `Use` vs `Bite` actuator experiment, diffused bilinear scent grids, embedding `veldt_core` directly in the Swift app.
