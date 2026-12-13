# Pass 1 (`v20`, 2.6a + 2.6b) Playtest Notes — Seed 9086 (Day 195.7)

*Reviewed Dec 13, 2026 from `out/world.veldt` (Seed `9086`, `reseed=0`, Day `195.7`, `220×220`), founded from two v19 saved families (`Day 200 species.vfam` + `Day 27 species.vfam`). Written as actionable input for **Pass 2 (`2.6c + 2.6d`, `v21`)** — both Pass 1 (`2.6a + 2.6b`) follow-up fixes to fold in alongside the `v21` bump, and evidence shaping `2.6c + 2.6d` — while keeping Veldt strictly bottom-up (no scripted behaviours).*

---

## Run Summary

* **Survival:** Strong improvement over v19 (`reseed=0` survived **195.7 days**, `28,592` births, `0` reseeds; `137` alive).
* **Lineages:** `Day 27` died out by **Day 5.92** (pure starvation under rapid food depletion and `Day 200`'s faster startup + sexual reproduction; 3 late hybrids all died before Day 6). `Day 200` diverged into two distinct living species (**Sp#291**, `n=15`, and **Sp#304**, `n=122`; inter-species distance `0.433`, both `~0.74` from their `Day 200` ancestor) with a third split brewing inside `Sp#304` (max internal distance `0.417` vs `0.42` slack).
* **Working well:** Fruit knocking (`4,392`), nut cracking/smashing (`345` / `216`), stone hits (`1,080`), wolf kills by creatures (`1,013`), cooked meals (`9,757`), gut-dispersed fruit trees (`177`), nursing (`33,312` energy), and mouth-carried pelt curing (`14/26` pelts on the map are cured).
* **Still flat:** Shelter (`0.08` vs `0.08` baseline), stone piles (`2–5`), cold fire-warming (`0–2%`), wolf-alarm calls, and sustained winter pelt-wearing.

---

## Issues Observed & Potential Fixes

### 1. Wearing (`2.6b`): Summer wearing exceeded winter wearing, with low insulation (`0.10–0.19`)

* **What happened:**
  * Wearing peaked at **15–24.5%** during Days `50–90` (and revived to `15.4%` in Days `160–170`), but averaged **12.7–15.5% in summer vs 2.1–6.5% in winter**, with mean worn insulation only `0.10–0.19` (vs `0.45` fibre, `0.85` pelt).
  * `act_body()` (`core/src/body.cpp:826–870`) lets `out::kWear` equip *any* loose object. Because non-insulating objects (stones, branches, nuts, fruit) outnumber pelts + fibre roughly **10:1** (`635` vs `66` at Day 195.7), activating `wear` puts a `0.0`-insulation item on the body ~85–90% of the time. In summer that's harmless (no overheating, surplus food pays `wear_cost × mass`); in winter it's pure drag without warmth, so selection strips it out.
  * Encouragingly, even after the Day 168.6 crash, **both** living species evolved a negative `body_temp → wear` direct weight (`-0.91` and `-1.09` — wear rises when cold, falls when hot), but it hasn't cleared the `-1.65` bias left over from the `v19 → v20` `-2.0` starting bias.
* **Potential fixes (strictly physical / property-based):**
  1. **Physical drape constraint on the body slot:** Require an item to be physically drapeable/flexible (e.g., low `hardness` — say `hardness <= 0.25` — or `insulation > 0`, or rigid high-`hardness` items slip off the body when moving). Keeps everything property-based (no item-kind checks) while stopping stones, branches, and hard nuts from drowning out pelts/fibre 10:1.
  2. **Less punitive initial `wear` bias on conversion / random init:** Start `v19 → v20` converted brains at `b_out[kWear] = -1.0` (instead of `-2.0`) so modest evolved/learned `body_temp → wear` weights can actually cross `0.5` in winter instead of staying silently sub-threshold for 150+ days.
  3. **Pelt availability during small-population winters (links to Issue #3):** Currently pelts drop *only* from kills (`world.cpp`), whereas `hominid-emergence-plan.md` originally proposed dropping pelts from *any* grazer/wolf carcass (including natural deaths). When populations dip in winter and wolf-killing stops, pelt supply dries up just when insulation matters most. Allowing natural-death carcasses to drop pelts (or slightly longer winter persistence for dry fibre/bark) prevents a chicken-and-egg winter bottleneck.
  4. **In `2.6d`:** Dampen `wear` exploration noise while already wearing an insulating item so learners don't accidentally drop their pelt mid-winter.

---

### 2. Renewable Wood (`2.6a`): Loose branches creep past `max_branches` (`258` vs `150`)

* **What happened:**
  * Windfall respects `max_branches = 150`, but dying trees drop `2–4` branches unconditionally (`core/src/body.cpp:247–250`), and branches never decay unless burned. By Day 195.7, loose branches reached **258** (`37%` of all loose objects).
* **Potential fixes:**
  1. **Natural deadwood rot (most physical):** Give unburned loose branches a very slow rot (`condition` decaying over e.g. `25–40` days, faster on wet soil, returning a pinch of fertility via `enrich()`), matching how pelts and fibre already work and keeping wood genuinely renewable without unbounded clutter.
  2. **Or a simple cap:** Skip deadwood drops (or drop fewer) when loose branches already exceed `max_branches`.

---

### 3. Severe Hard-Winter Bottlenecks (`2.6a/b`): Near-extinction wipes out complex adaptations

* **What happened:**
  * Hard Winters (`event=2`) crashed the population to **14** (Year 4), **8** (Year 6), **26** (Year 13), **5** (Year 16, Day 168.6), and **24** (Year 18).
  * The **Day 168.6 crash to 5 survivors** was an evolutionary reset: it erased **40 days of evolved slow working memory** (`mean_memory_s` fell from `2.42 s` to `0.12 s`, `0%` slow neurons today), wiped out the second wearing wave (`15.4% → 0.2%`), and drove `plasticity` down (`1.4–1.8 → 0.50–0.69`).
  * Notice the final blow at Day 168.58: with only `9` creatures left in midwinter, wolves killed **4** in a single sample window, dropping the world to `5`.
* **Potential fixes:**
  1. **Make winter behavioural survival reachable before Hard Winters hit full bite:** Fixing Issue #1 (drapeable insulation + natural carcass pelts) directly gives creatures a real winter lever once `coat_band` drops to `0.25`.
  2. **Revisit the open Step 0 item ("fewer wolf/fire deaths in tiny populations"):** In `220×220`, when prey drops below ~15, wolves still converge tightly via 40-unit scent / 58-unit deep-call hearing. Even a small physical adjustment (e.g., wolf metabolism or hunting satiety/cooldown when prey is scarce, or slightly gentler Hard Winter severity) would keep winter crashes in the `25–40` range instead of `5` — preserving genetic/cognitive diversity across winters.

---

### 4. Narrow Sight Cone (`fov`) Exploit: "Rotating Radar" Collapse to `fov_min = 0.80`

* **What happened:**
  * Both surviving species collapsed `fov` from `1.98 rad` (113°) all the way to **`0.82–1.03 rad`** (right against `fov_min = 0.80`).
  * In `sight_range()` and `vision_upkeep()` (`core/src/world.cpp:386–392`), narrowing `fov` gives a **double free lunch**: *longer* sight range (`(fov_base/fov)^0.25`) AND *lower* eye upkeep (`(fov/fov_base)^0.25`).
  * Evolution exploited this cleanly: constant clockwise spinning (`trn` bias `+0.84..+1.23`) turns the narrow beam into a 360° long-range radar dish, paired with a `-6.4` left-food snap reflex — pushing solo foraging assay from `3.85` to **`19.4` (top 25%: `26.3`)**.
  * **Downside:** Tunnel-vision spinning makes it harder to keep track of peripheral landmarks (ponds, wolves, kin, shelter walls) and crowds out slower, broader-context brains. (Right now `Sp#291` at `fov=0.82` is stranded off-pond at `26%` hydration.)
* **Potential fixes:**
  1. **Make `fov` a true tradeoff, not a double discount:** Remove or flatten `fov_cost_exp` below `fov_base` (a high-acuity telephoto eye isn't cheaper than a normal eye — keep `vision_upkeep` proportional to `vision`, or only penalize extra-wide `fov > fov_base`, or reduce `fov_range_exp` from `0.25 → 0.15`).
  2. **Raise `fov_min` slightly** (e.g. `0.80 → 1.1–1.2 rad`) if narrow-beam radar still dominates after fixing the cost curve.

---

### 5. Validation for Pass 2 (`2.6c` Place Memory & `2.6d` Longer Lives / Social Imitation)

This run directly confirms why **2.6c** and **2.6d** are the exact right next levers:
* **Why `2.6c` (Place Memory) is essential:** Without remembered locations, `Sp#291` drifted `10–31` units from ponds (`26%` hydration, 3 adults at `0%`), shelter stayed at random baseline (`0.08/0.08`), and cold fire-seeking stayed near `0%`. Personal fading slots for comfort/resource/danger give creatures a way to *return* to ponds, stone nooks, and fires instead of wandering off and starting over every season.
* **Why `2.6d` (Multi-timescale Traces + Grab/Wear Stability + Social Imitation) is essential:**
  * Plasticity drifted down (`1.81 → 0.50–0.69`) and slow memory (`2.42 s`) couldn't survive the bottleneck. Pairing eligibility trace decay with each neuron's `leak` time constant should finally let slow-memory neurons earn real lifetime-learning payoff.
  * Dampening `grab`/`wear` exploration while already holding/wearing will stop learners from dropping working stones, torches, and pelts mid-use.
  * Note on `2.6d` lifespan testing: keep `lifespan_days`/`maturity_days` A/B-isolated as planned — shorter lives (`~1 day` mean age here) drove fast foraging evolution (`3.85 → 19.4` in 195 days), so longer lives will visibly trade evolutionary speed for lifetime/cultural accumulation.

---

### 6. Minor Notes / Edge Cases

* **Solo assay vs live competition:** `Saved Day 27` beat `Saved Day 200` in the 60 s solo assay (`6.2–8.6` vs `3.9–4.7`), yet `Day 200` crushed `Day 27` in 5.9 days due to fast reflex startup, herbivore `diet` efficiency, and 2-parent mating. Worth keeping in mind when interpreting assay scores alone.
* **Cross-family mating tag:** `child.family = c.family` (`core/src/world.cpp:1457`) always assigns the initiating parent's family tag on hybrids (no impact here since all 3 hybrids died, but worth noting if multi-family runs ever interbreed heavily).
