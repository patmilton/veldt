# Early Hominid Emergence Plan (Biological Cognitive Scaffolding)

*Drafted Dec 13, 2026 — aligns Veldt's next simulation milestones with Patrick's vision: human-like creatures that reach deeper spatial, tool, clothing, and cultural behaviors while keeping **zero scripted rules, zero crafting menus, and zero tile-grid pathfinders**.*

---

## Guiding Vision & Pacing

- **Stay strictly bottom-up:** No `build_shelter()`, `wear_clothes()`, `go_home()`, or A* planner. Every new capability comes from either **world physics** (materials, insulation, renewable wood, geography) or **biological hardware** that real mammals/hominids have (place memory, two-slot carrying, social imitation, longer childhood).
- **Human-like thermoregulation:** Instead of evolving into woolly bears, Veldtlings have minimal genetic body hair and must solve winter cold behaviorally — through shelters, fires, huddling, and insulating coverings (pelts, plant fibers).
- **Patience, not instant magic:** Target **day 50–150** for proto-behaviors to begin emerging and **day 200–400+** for families/tribes to take full advantage of them.
- **Deterministic & measurable:** Every phase preserves bit-for-bit determinism, snapshot migration (freeze + converter), and pairs each mechanic with explicit metrics and unit tests.

---

## Phase A — Living Landscape & Renewable Materials (`220 × 220`)

Fixes the current material scarcity (wildfires permanently wiping out sticks; 60 stones too sparse to build) and gives travel & spatial memory a real landscape to reward.

1. **Slightly larger, zoned world (`160 → 220` for fresh worlds)**
   - Keep `world_size` in `Config` so existing `160 × 160` v19 saves load unchanged; new worlds default to `220 × 220`.
   - Distinct natural zones emerging from the heightmap & soil:
     - **Rocky highlands:** higher, windier, cooler ridges where stones cluster naturally in outcrops ("quarries").
     - **Valley ponds & fruit groves:** fertile low ground with water and hanging fruit.
     - **Upland nut groves & open grassland:** dry summer fuel, grazing herds, and hard-shelled nut trees.
   - Scale `soil_cells` and `fire_n_` proportionally to keep cell resolution consistent.

2. **Renewable wood (natural forest deadwood cycle)**
   - **Windfall:** Living mature trees occasionally shed dry branches (rate rises in strong wind), capped locally per tree so forests don't flood the ground.
   - **Natural tree death:** Trees dying of old age or drought leave 2–4 dry branches behind (today they vanish with zero wood).
   - **Wildfires still matter:** Fire burns ground branches to ash, creating genuine temporary scarcity after a big blaze, but surviving and regrowing forests replenish sticks naturally over time.

3. **Richer stones & `insulation` material property**
   - Increase `stone_count` (e.g. `60 → 150–180` on `220 × 220`), biased toward rocky hillside clusters so gathering 6–8 stones for a shelter ring or hearth is physically viable.
   - Add **`insulation` (`0..1`)** to `PhysicalProps` (alongside `hardness`, `length`, `mass`, `edible`):
     - **Pelts (`obj::kPelt`):** Dropped when a wolf or grazer is killed/carcassed — high insulation (`~0.85`), soft (`hardness 0.05`), medium weight, slowly wears/decays over several simulated days.
     - **Plant fibers / dry bark (`obj::kFiber`):** Shed occasionally near trees/lush ground — moderate insulation (`~0.45`), very light, catches fire readily as tinder.

4. **Engine companion optimization**
   - Add a lightweight spatial index (or cell list) for loose objects in `act_hands` / `separate_objects` so ~300+ objects on `220 × 220` stay fast and cool at `1×` and snappy in multi-core fast-forward.

**Metrics & tests:** `branches_alive`, `pelts_alive`, `stones_in_piles`; unit tests confirming wood recovers after wildfire, stones cluster on hills, and `220 × 220` stays deterministic across 1 vs 4 threads.

---

## Phase B — Human-Like Temperature & Hand + Body Carrying

Removes the "free woolly fur" shortcut and lets Veldtlings wear insulating materials while keeping a hand free for tools or torches.

1. **Narrow, human-like body hair (`coat`)**
   - Recalibrate `coat` to a narrow human-like thermal band (e.g., max genetic warmth ~25% of today's full coat).
   - Genetics alone can handle mild nights, not hard winters — putting real evolutionary pressure on **pelts/fibers, shelters, fire, and huddling**.

2. **Body / drape carry slot (`body_held` + `out::kWear`)**
   - Add a second physical carry slot on the creature's body alongside its hand (`held`), controlled by one continuous actuator (`out::kWear`, threshold `0.5`).
   - **Pure physics, zero item-kind rules:**
     - Activating `wear` while holding an object transfers it to the body slot (or picks up a loose object at the feet if the hand is empty); turning `wear` off drops it gently.
     - Whatever is on the body moves with the creature without blocking its hand, pays carry weight by `mass`, and insulates the body strictly by its **`insulation`** property.
     - High insulation reduces cold loss in winter *and* traps heat in midsummer (raising summer thirst), creating natural seasonal pressure to wear pelts in winter and drop them in summer.
     - Putting a stone on the body adds weight with zero warmth; wearing a pelt while holding a stone or burning torch works naturally.

3. **Senses**
   - Bilateral `insulation` sight sense (`in::kSoftLeft`, `in::kSoftRight`) so pelts/fibers are distinguishable from stones and fruit.
   - Own worn insulation (`in::kWornInsulation`) and nearest neighbour's worn insulation (`in::kNeighborWorn`) so social learning can observe it.

**Metrics & tests:** `wearing_share` split by winter vs summer, `cold_deaths` with pelts available vs absent, summer drop rate; unit tests for heat-trapping, summer overheating, and hand+body simultaneous carry.

---

## Phase C — Biological Place Memory (Path-Integration Hippocampus)

The single biggest cognitive bridge toward ACS — giving creatures a sense of *home*, *resources*, and *danger* without a global map or pathfinder.

1. **3–4 personal remembered spots (never inherited, reset at birth)**
   - Fixed-size biological memory slots updated purely by the creature's own experience:
     - **Comfort / camp slot:** imprinted/refreshed on strong thermal relief, sheltered rest, or fireside warmth.
     - **Resource slot:** imprinted/refreshed on eating a rich meal or drinking while thirsty.
     - **Danger slot:** imprinted/refreshed on pain (wolf bite, burn, frost damage).
     - **Family / home slot:** imprinted at birth (location of parent/nest) and refreshed when nursing or mating.
   - Each slot stores only a **relative vector `(dx, dy)`** and a **salience (`0..1`)**.
   - Every tick, `(dx, dy)` updates by `-creature_displacement` (path integration) with tiny cumulative angular/distance drift and slow decay over days if unvisited.

2. **Local egocentric senses (fits within `kInputs = 96`)**
   - Each memory slot exposes **left/right bearing + closeness** (the same geometry already used for water and hearing — 3 floats per slot, 12 inputs total; with `kUsedInputs = 81` today, slots 81..95 already have room, or widen cleanly on a version bump).
   - No scripted "go to camp" or "flee danger" rule: the neural network evolves and learns how to combine *cold + comfort-spot-left → turn left* or *hurt + danger-spot-ahead → turn away*.

3. **Why this unlocks ACS-like spatial life**
   - Creatures can leave a valley shelter to fetch stones from a rocky ridge or fruit from a grove and actually **navigate back** to their hearth, pile, or juvenile.
   - Wolf territories become remembered danger zones instead of forgotten the moment the wolf leaves sight.

**Metrics & tests:** Home-range stability (mean distance from birth/shelter spot), return-to-camp after foraging/carrying, wolf-site avoidance after surviving a bite; unit tests verifying path integration, drift, decay, and zero inheritance of personal memories.

---

## Phase D — Longer Lives, Deeper Plasticity & Social Imitation

Lets useful tricks survive longer than a single 5-day lifetime and slowly spread through families over 100–300+ days.

1. **Longer lifespan & childhood**
   - Stretch `lifespan_days` (e.g. `5 → 12–15` days) and `maturity_days` (`0.5 → 1.5–2` days), tuning reproduction cooldowns so population stays balanced.
   - Individuals now experience multiple seasonal swings, have time to learn winter survival, and overlap long enough with their offspring for social learning to matter.

2. **Social imitation bias (mirror-neuron style, no copy script)**
   - Today a creature senses what its nearest visible neighbour holds, eats, or rests, but nothing connects observing a successful neighbour to the observer's own learning.
   - Add a mild **observational trace nudge** (strongest in juveniles, fading with age): when a creature watches nearby kin perform an action (holding/using an object, wearing insulation, resting in shelter) closely followed by that neighbour eating or warming up, its own eligibility traces for those motor outputs get a gentle positive nudge in its current sensory context.
   - Still zero forced imitation — just faster discovery of habits already working in the family, allowing cultural traditions to emerge gradually over 50–300 days.

3. **Multi-timescale learning traces & mild hidden plasticity**
   - Match each hidden neuron's eligibility trace decay to its evolved `leak` time constant (so slow working-memory neurons keep longer credit traces than fast reflex neurons), and allow gentle bounded plasticity on `w_in`/`w_rec` (not just `dw_out`/`dw_direct`).
   - Bridges 10–60 s multi-step chains (*grab stone → walk to nut tree → crack*; *carry branch → drop at hearth*).

**Metrics & tests:** Parent-offspring / within-family habit similarity (above genetic control), multi-seed 200–400 day `veldt_bench` comparisons with social learning on vs off; unit tests for trace timescales and juvenile-weighted social nudges.

---

## Recommended Sequencing

1. **Milestone 2.5 (Viewer, Charts & Speed UX Polish)** — keep viewer clean first (or interleave).
2. **Phase A (Landscape `220 × 220`, renewable wood, rocky outcrops, pelts/fibers, object spatial index)** — immediate quality-of-life fix for the dead-sticks problem and foundation for everything else.
3. **Phase B (Human-like body hair + Hand/Body carry & insulation)** — creates the real winter pressure and wearable coverings.
4. **Phase C (Biological place memory)** — unlocks spatial anchoring, camp/shelter building, and danger memory.
5. **Phase D (Longer lives, multi-timescale traces & social imitation)** — lets multi-step habits take root and spread culturally over 100–300+ days.
6. **Milestone 3 (3D Diorama World)** — showcases the zoned `220 × 220` landscape, rocky outcrops, pelt-wearing hominids, shelters, and campfires in 3D (can also start earlier once Phase A terrain/objects are settled).
