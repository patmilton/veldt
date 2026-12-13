# Veldt Roadmap

Veldt is a calm, one-click Mac sandbox where nothing is scripted. Creatures have bodies, local senses and a handful of muscles. Foraging, sheltering, tool use, group defense and fire use should come out of physics and evolution, not out of rules.

Repository: https://github.com/patmilton/veldt

---

## Guiding principles

1. **No named behaviors.** Creatures only get continuous actuators (`thrust`, `turn`, `bite`, `grab`, `signal`, `rest`, `reproduce`). Anything interesting must be a physical consequence.
2. **Local senses only.** No creature reads world truth. Everything it knows comes from vision, scent, sound, touch, temperature and its own body.
3. **Problems before solutions.** A behavior only evolves if the world poses a problem that the behavior solves. Every emergence goal below is paired with the pressure that makes it pay off.
4. **Deterministic core.** Fixed timestep and seeded random streams. The same seed and settings give the same world, tick for tick — enabling replays, reproducible tests and compact save/load.
5. **Measure, don't guess.** Every emergence goal has a metric. Highlights and benchmarks run on metrics, not hand-written story rules.
6. **Cool by default.** One or two threads while watching. Multi-core runs only on explicit fast-forward.

## Targets

| What | Target |
| :--- | :--- |
| Main creatures | 100 to 300 alive at once |
| Wildlife | up to 1,000 animals on small cheap brains |
| World | 160 × 160 units, continuous 2D + heightmap |
| Sim rate | 30 ticks per simulated second, fixed dt |
| Watching budget | 1 to 2 cores at 1× to 5× |
| Fast-forward | at least 100× real time, headless |

---

## Phase 0 & 0.5 — Headless core, replay & live 2D view (done)

- Deterministic C++20 core (`veldt_core`), headless runner (`veldt_headless`), multi-seed benchmark tool (`veldt_bench`), unit test suite (`veldt_tests`, 108+ tests), and self-contained HTML replays.
- Live 2D viewer (`veldt_live` + `viewer/`) with Play/Pause, 1×/5×/20×/Max speed, creature inspector, live brain view, tabbed charts, metric-based Highlights, on-demand foraging skill test, world backups, *Allow extinction* switch, *Lifetime learning* and *Fire* toggles, and founding families.
- Native Mac app wrapper (`Veldt.app`, built via `tools/mac/build_app.sh` with `WKWebView`, no Xcode required).

---

## Phase 1 — Living world and playable v1 (mostly done)

**Done:**
- **Environment:** Terrain heightmap hills, valley ponds, day/night cycle, seasons with droughts and hard winters, 32×32 soil moisture & fertility grid, wandering wind carrying scent downwind and chilling hilltops.
- **Bodies & genes:** Full homeostasis (energy, fat, hydration, body temperature, health, stamina, age), evolvable body genes (`size`, `speed`, `vision`, `coat`, `diet`, `plasticity`, `hidden` neuron count), huddling warmth, watch-or-eat tradeoff, costly biting with head-down speed penalty.
- **Ecosystem & social:** Neural wolves and grazers with guardrails, group defense & meat carcasses, sexual reproduction with mate choice, directional calls, kin scent, species census.

**Still left in Phase 1:**
- **3D Three.js diorama viewer** (with 2D/3D toggle in the live view and Mac app, built on the existing heightmap, trees, ponds, objects, fire and frames).
- **Protection for young species** so innovative lineages aren't immediately wiped out before stabilizing.
- **Evolvable sensory cone (FOV)** gene.
- **Optional:** Diffused bilinear scent grids (currently direct distance + wind drift) and embedding `veldt_core` directly in the Swift app instead of running `veldt_live` as a child process.

---

## Phase 2 — Shelter, fire, tools and learning (physics built; tuning & deeper emergence next)

**Done (through save format v14):**
- **Property-based objects & directional senses (v12):** Shared physical properties (`hardness`, `length`, `mass`, `edibility`) drive nut cracking, fruit knocking, thrown impact and held-object combat — no object-kind rules. Bilateral L/R property senses + held-object feel (`kInputs = 80`, 79 used).
- **Gentle drops, wedged piles & solid barriers (v12–v14):** Letting go while slow sets an object down gently instead of throwing; loose objects separate into piles; stones/branches wedged against 2+ objects or trunks resist accidental shoving; wolves collide with stones, branches and trunks (so narrow gaps admit creatures while keeping wolves out).
- **Shelter physics (v13–v14):** Upwind stones, branches, hills and tree trunks block wind chill; clustered objects/hills trap body heat; harsher winter nights and frost make cold a real pressure; felt-temperature and felt-wind senses; shelter & drops metrics.
- **Fire, stone firebreaks & cooking (v14):** Fuel/flame/heat grid, summer/autumn/cold-spell lightning, stone-on-stone sparks, wind-driven spread, burning branches (torches), smoldering wood in winter, ash enriching soil, cooked meat & roasted nuts, wolves avoiding heat, stones smothering grass and acting as firebreaks/hearths, lightning god-button.
- **Living, evolving plants (v11–v14):** Nut trees and fruit trees age and die (old age, drought, fire); uneaten nuts sprout mutated nut trees with steeper shell-hardness selection; eaten fruit passes seeds through creature guts to sprout mutated fruit trees under a dedicated fruit-tree cap.
- **Lifetime learning & social senses (v9, v12–v13):** Reward-modulated Hebbian plasticity with ~2 s eligibility traces (`learn_trace = 0.985`), small tool-use reward, lower `neuron_cost` (`0.004`), and social senses of the nearest neighbour's held properties, eating and resting.

**Still left in Phase 2:**
- **First-winter survival for fresh no-reseed worlds:** Smooth the founding-food cliff into the first winter so random-brain worlds with *Allow extinction* survive reliably without refills.
- **Childhood & parental care:** Offspring born small and cold-sensitive near parents, giving families a genuine evolutionary reason to anchor to one spot and build shelters or tend fires.
- **Longer-horizon brain hardware (still zero hardcoding):** Multi-timescale (leaky) recurrent neurons for 10–120 s working memory, a simple learned value/dopamine predictor (TD error on hidden state) for multi-step credit assignment, and a higher hidden-neuron cap.
- **Tool sharpness & flaking (stretch):** Sharpness speeds up carcass eating; stone-on-stone strikes can chip a sharp flake.
- **Longer benchmarks (300–500 days):** Measure whether nut-shell arms races, fruit-calorie evolution, deliberate sheltering, stone rings/firebreaks and winter fire-warming emerge over many plant and creature generations.

**Emergence scorecard:**
- *Achieved:* 48× foraging skill, wolf-fighting & body-size arms races, 25–30% mate choice, diet specialization, upward evolution of lifetime learning (`plasticity`), living plant hardiness evolution, held-tool nut cracking.
- *In progress / hard:* deliberate shelter-seeking & wedged piles, fruit knocking, winter fire warming & torches, alarm calls, tool making.

---

## Phase 3 — Analytics, fast-forward and god tools (partly done)

**Done:** Tabbed live charts (Overview, Predators & social, Bodies & genes, Tools & species, Shelter, Fire & plants), Hall-of-fame recovery & *Allow extinction*, world backup loader, founding families, lightning god-button.

**Still left:**
- **Analytics view:** Trait-distribution histograms and lineage / speciation tree.
- **100× headless fast-forward** (explicit multi-core mode for long evolutionary runs).
- **Full god tools:** Drop food, stones or branches, trigger cold snap / warm front / drought, sculpt terrain.

---

## Phase 4 — Acoustics, polish and tuning

- **Acoustics & communication:** Call pitch / loudness physics paired with **wolf hearing** — low loud calls carry far (reaching distant mates/kin, but alerting wolves), while high soft calls stay local.
- **Pheromone / scent polish.**
- **Visual polish:** 3D animation, water reflections, fire/smoke particles, data overlays.
- **M4 Air thermal tuning.**
