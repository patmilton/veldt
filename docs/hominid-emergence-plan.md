# Early Hominid Emergence Plan (Milestone 2.6 — Biological Cognitive Scaffolding)

*Updated Dec 13, 2026 — incorporates Patrick's vision and Claude's engineering review. Goal: human-like creatures that reach deeper spatial, tool, clothing, and cultural behaviors while keeping **zero scripted rules, zero crafting menus, and zero tile-grid pathfinders**.*

---

## Guiding Vision & Pacing

- **Stay strictly bottom-up:** No `build_shelter()`, `wear_clothes()`, `go_home()`, or A* planner. Every new capability comes from either **world physics** (materials, insulation, renewable wood, geography) or **biological hardware** that real mammals/hominids have (place memory, two-slot carrying, social imitation, longer childhood).
- **Human-like thermoregulation:** Instead of evolving into woolly bears, Veldtlings have minimal genetic body hair and must solve winter cold behaviorally — through shelters, fires, huddling, and insulating coverings (pelts, plant fibers).
- **Patience, not instant magic:** Target **day 50–150** for proto-behaviors to begin emerging and **day 200–400+** for families/tribes to take full advantage of them.
- **Toggleable & measurable:** Every major mechanic gets an on/off switch in `Config` (like `learning`) paired with explicit stats/chart metrics so `veldt_bench` can separate real emergence from noise.
- **Two-pass rollout with clean save-format bumps:**
  - **Step 0 (prerequisite, still v19):** Diagnose and fix the fresh-world (`reseed=0`) day ~20 die-off before making winter harder.
  - **Pass 1 (`2.6a + 2.6b`, save format `v20`):** Object spatial speed-up → `220 × 220` zoned landscape, renewable wood, rocky outcrops, pelts/fibers, narrow body hair, hand+body carry → **playtest and steer**.
  - **Pass 2 (`2.6c + 2.6d`, save format `v21` — or reserved `v20` fields if Pass-1 playtest saves should stay on `v20`):** Biological place memory, longer lives/childhood, social imitation, multi-timescale learning traces, and `grab`/`wear` exploration tuning. *(Note: bumping Pass 1 → `v20` and Pass 2 → `v21` is preferred over guessing Pass-2 `Creature`/`Brain` struct fields upfront, so Pass-1 playtest saves load cleanly into Pass 2 via the standard converter.)*

---

## Step 0 — Prerequisite: Diagnose & Fix Fresh-World Survival (`reseed=0`)

Before narrowing genetic hair in 2.6b, understand why fresh random-brain worlds with *Allow extinction* still die out around day 20:
- Run a short multi-seed diagnostic on current `v19` (`reseed=0`) breaking down deaths by cause (starvation, cold, thirst, wolves, juvenile deaths) and timing (first winter vs. food transition).
- Report back to Patrick before changing balance knobs.
- Fix the root cause cleanly (e.g., smoothing the early curriculum/founding window without hand-holding late winters) so fresh worlds reliably survive long enough for pelts, shelters, and camps to evolve.

---

## Pass 1 — Landscape, Renewable Materials & Wearable Insulation (`2.6a + 2.6b`, save `v20`)

### 2.6a — Object Speed-Up, Zoned `220 × 220` Landscape & Renewable Materials

1. **Object spatial speed-up first (verify bit-for-bit hash match on current `v19` before adding objects)**
   - `act_hands` (grab & shove scans) and `separate_objects` are already the hottest single-core loop in mature worlds; doubling/tripling loose objects on a larger map requires a fast spatial index for loose objects first.
   - Verify identical `World::hash()` against the brute-force scans before landing new objects.

2. **Slightly larger, zoned world (`160 → 220` for fresh worlds)**
   - Keep `world_size` in `Config` so existing `160 × 160` v19 saves load unchanged; fresh worlds default to `220 × 220`.
   - Give the new landscape/material mechanics clean on/off switches (`Config::renewable_wood` and `Config::stone_outcrops`, alongside `world_size`) so Pass 1's survival impact can be A/B-tested in `veldt_bench`.
   - Distinct natural zones from the heightmap & soil:
     - **Rocky highlands:** higher, windier, cooler ridges where stones cluster naturally in outcrops ("quarries").
     - **Valley ponds & fruit groves:** fertile low ground with water and hanging fruit.
     - **Upland nut groves & open grassland:** dry summer fuel, grazing herds, and hard-shelled nut trees.
   - Scale `soil_cells`, `fire_n_`, and world resource/ecosystem counts (ponds, food patches, trees, initial food, and founding density) proportionally for `220 × 220` (~1.9× area) so encounter rates, mating, huddling, and water access don't silently thin out — while keeping valleys richer so populations naturally cluster into settlements.

3. **Renewable wood (natural forest deadwood cycle)**
   - **Windfall:** Living mature trees occasionally shed dry branches (rate rises in strong wind), capped locally per tree so forests don't flood the ground.
   - **Natural tree death:** Trees dying of old age or drought leave 2–4 dry branches behind (today they vanish with zero wood).
   - **Wildfires still matter:** Fire burns ground branches to ash, creating genuine temporary scarcity after a big blaze, while surviving and regrowing forests replenish sticks naturally over time.

4. **Richer stones & `insulation` material property**
   - Increase `stone_count` (e.g. `60 → 150–180` on `220 × 220`), biased toward rocky hillside clusters so gathering 6–8 stones for a shelter ring or hearth is physically viable.
   - Add **`insulation` (`0..1`)** to `PhysicalProps` (alongside `hardness`, `length`, `mass`, `edible`):
     - **Pelts (`obj::kPelt`):** Dropped from **any** wolf or grazer carcass (killed by creatures, killed by wolves, or dying of old age) — avoiding a chicken-and-egg trap for early herbivores while still rewarding hunting with fresh pelts on demand. High insulation (`~0.85`), soft (`hardness 0.05`), medium weight, slowly wears/decays over several simulated days.
     - **Plant fibers / dry bark (`obj::kFiber`):** Shed occasionally near trees/lush ground — moderate insulation (`~0.45`), very light, catches fire readily as tinder; gives an easy early baseline covering before scavenged/hunted pelts.

### 2.6b — Human-Like Temperature & Hand + Body Carrying

1. **On/off switch (`Config::wearing` / `Config::pelts`)**
   - Toggleable for clean A/B benchmarks (`veldt_bench`), alongside live/chart metrics.

2. **Narrow, human-like body hair (`coat`)**
   - Recalibrate `coat` to a narrow human-like thermal band (e.g., max genetic warmth ~25% of today's full coat), easing in via the existing curriculum so Year 1–2 isn't an instant freeze while mature winters genuinely demand **pelts/fibers, shelters, fire, and huddling**.

3. **Body / drape carry slot (`body_held` + `out::kWear`)**
   - Add a second physical carry slot on the creature's body alongside its hand (`held`), controlled by one continuous actuator (`out::kWear`, threshold `0.5`).
   - **Pure physics, zero item-kind rules:**
     - Activating `wear` while holding an object transfers it to the body slot (or picks up a loose object at the feet if the hand is empty); turning `wear` off drops it gently.
     - Whatever is on the body moves with the creature without blocking its hand, pays carry weight by `mass`, and insulates the body strictly by its **`insulation`** property.
     - High insulation reduces cold loss in winter *and* traps heat in midsummer (raising summer thirst), creating natural seasonal pressure to wear pelts in winter and drop them in summer.
     - Putting a stone on the body adds weight with zero warmth; wearing a pelt while holding a stone or burning torch works naturally.

4. **Senses & 2D viewer visibility**
   - Bilateral `insulation` sight sense (`in::kSoftLeft`, `in::kSoftRight`), own worn insulation (`in::kWornInsulation`), and nearest neighbour's worn insulation (`in::kNeighborWorn`).
   - Draw pelts, plant fibers, rocky outcrops, and a clear visual cue on creatures currently wearing an item (e.g., a wrap/cloak ring) in the 2D viewer, alongside the winter-vs-summer wearing chart.

**Pass 1 metrics & tests:**
- **Watch metrics:** `branches_alive`, `pelts_alive`, `stones_in_piles`, **`winter_wear_share` vs. `summer_wear_share`** (the key emergence signal: wearing more in winter than in summer), `cold_deaths` with wearing on vs. off.
- **Tests:** Object spatial index matches brute force bit-for-bit; wood recovers after wildfire; stones cluster on hills; heat-trapping in winter vs. overheating in summer; simultaneous hand + body carry; `v19 → v20` snapshot migration and 1-vs-4 thread determinism.

*→ Playtest Pass 1 before starting Pass 2.*

---

## Pass 2 — Biological Place Memory & Cultural Continuity (`2.6c + 2.6d`, save `v21`)

### 2.6c — Biological Place Memory (Path-Integration Hippocampus)

1. **On/off switch (`Config::place_memory`)**
   - Toggleable for A/B benchmarks against non-spatial controls.

2. **3 personal remembered spots (never inherited, reset at birth — fits inside `kInputs = 96`)**
   - Using 3 slots (9 inputs) keeps total used inputs at `81 + 4 (Pass 1) + 9 = 94 ≤ 96`, avoiding a genome/brain array widening migration in `v21`.
   - Fixed-size biological memory slots updated purely by the creature's own experience:
     - **Home / comfort slot:** initialized at birth to the parent/nest spot, then refreshed on strong thermal relief, sheltered rest, fireside warmth, or nursing.
     - **Resource slot:** imprinted/refreshed on eating a rich meal or drinking while thirsty.
     - **Danger slot:** imprinted/refreshed on pain (wolf bite, burn, frost damage).
   - Each slot stores only a **relative vector `(dx, dy)`** and a **salience (`0..1`)**, updated every tick by `-creature_displacement` (path integration) with tiny cumulative drift and slow decay over days if unvisited.

3. **Local egocentric senses**
   - Each memory slot exposes **left/right bearing + closeness** (same geometry as water and hearing — 3 floats per slot, 9 inputs total).
   - No scripted "go to camp" or "flee danger" rule: the neural network evolves and learns how to combine *cold + comfort-spot-left → turn left* or *hurt + danger-spot-ahead → turn away*.

### 2.6d — Longer Lives, Deeper Plasticity, Grab Stability & Social Imitation

1. **On/off switch (`Config::social_learning`)**
   - Toggleable so we can measure whether skills genuinely spread by watching others vs. independent discovery.

2. **Grab / wear exploration stability & `tool_reward` tuning (from handoff notes)**
   - Random motor exploration on `grab` (and `wear`) currently causes learners to accidentally drop working tools mid-use, and `tool_reward` is currently very small.
   - **Important nuance:** Completely zeroing exploration on `grab` even when empty-handed could prevent lifetime learners from ever trying to pick up a stone or pelt in the first place. Prefer **suppressing (or heavily dampening) `grab`/`wear` exploration *while already holding/wearing*** — and A/B-test both that vs. full `grab_explore=0`, alongside tuning `tool_reward`, behind `Config` knobs in `veldt_bench`.

3. **Longer lifespan & childhood (tested separately from imitation)**
   - Longer lives slow down evolutionary generation turnover (especially on a larger map), so **keep `lifespan_days` / `maturity_days` at their defaults while first testing social imitation**, and A/B-test longer lives (e.g., `5 → 10–12` days, `maturity_days` `0.5 → 1.0–1.5` days) on their own via `Config` overrides so the two effects aren't confounded.

4. **Social imitation bias (mirror-neuron style, no copy script)**
   - Add a mild **observational trace nudge** (strongest in juveniles, fading with age): when a creature watches nearby kin perform an action (holding/using an object, wearing insulation, resting in shelter) closely followed by that neighbour eating or warming up, its own eligibility traces for those motor outputs get a gentle positive nudge in its current sensory context.
   - Zero forced imitation — just faster discovery of habits already working in the family, allowing cultural traditions to emerge over 50–300+ days.

5. **Multi-timescale learning traces & mild hidden plasticity**
   - Match each hidden neuron's eligibility trace decay to its evolved `leak` time constant (so slow working-memory neurons hold longer credit traces than fast reflex neurons), and allow gentle bounded plasticity on `w_in`/`w_rec`.

**Pass 2 metrics & tests:**
- **Watch metrics:** **Camp-return / home-range metric** (how often creatures return near their remembered comfort/shelter spot after foraging), wolf-site avoidance after a bite, **social-spread metric** (within-family habit similarity / adoption rate with `social_learning` on vs. off), tool-use rate with grab-explore tuning.
- **Tests:** Path integration, drift, decay, and zero inheritance of personal memories; grab-hold stability; trace timescales & juvenile-weighted social nudges; `v20 → v21` snapshot migration and 1-vs-4 thread determinism.

---

## Sequencing Alongside Milestone 3 (3D Diorama)

1. **Milestone 2.5 (Viewer, Charts & Speed UX Polish)** — *Done (`3e092d3`).*
2. **Step 0:** Diagnose & fix fresh-world (`reseed=0`) day ~20 die-off.
3. **Pass 1 (`2.6a + 2.6b`, `v20`):** Object spatial index → `220 × 220` zoned landscape, renewable wood, outcrops, pelts/fibers, narrow body hair, hand+body carry → playtest & steer.
4. **Pass 2 (`2.6c + 2.6d`, `v21`):** Place memory, grab-explore fix, longer lives, social imitation & multi-timescale traces → playtest & benchmark.
5. **Milestone 3 (3D Diorama World)** — showcases the zoned `220 × 220` landscape, rocky outcrops, pelt-wearing Veldtlings, shelters, and campfires in 3D (can also begin right after Pass 1 if desired).
