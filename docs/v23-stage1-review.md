# v23 Cognitive Core — Stage 1 Review & 150-Day Multi-Seed Gate

- **Reviewed commits:** `9d1973a` (Step 0 world safety) + `7085d49` (v23 Stage 1) on `claude/project-thread-rexprz`
- **Build & unit tests:** Clean Ninja Release build; `veldt_tests` passed **190 tests, 0 failed checks** (2m37s), including 1-vs-4 thread determinism for growing sparse brains, chunked save/load & resume, `.vfam` v3 renumbering, and wolf belly/den/edge-interval tests.
- **Stage 1 gate verdict:** **FAIL — do not start Stage 2 yet.** Patrick wants **real organic `reseed=0` runs only** for gating (no artificial `reseed=1` refilling propping dead worlds up to Day 150). On `reseed=0`, only **1 of 4** seeds survived to Day 150 (dipping to `6` creatures on day 53.6 and reaching only `8.4` pellets/min vs. the `15–20` target, with `14.8%` thirst deaths). Zero hidden-neuron saturation and ecological wolves both look strong, and one real toggle bug (`cfg.knapping`) was found in code review.

---

## 1. Code Review Findings

### What is solid
- **Sparse growing brains (`core/include/veldt/genome.hpp`, `core/src/genome.cpp`, `core/src/brain.cpp`):** Clean sorted `(dst, src)` link list, fixed-capacity plain-block `Creature` layout, deterministic single-threaded `World::next_node_id_` numbering (verified bit-exact 1-vs-4 threads), and clean 2-pass `Brain::step` (hidden-to-hidden reads previous tick, output links read current tick).
- **Chunked save format (`core/src/serial.hpp`, `core/src/snapshot.cpp`, `core/src/family.cpp`):** Clean named chunks, prefix-copied POD structs, tagged genome/brain records, split `v_wh`/`v_wx` and `v_eh`/`v_ex` critic arrays (safe against future `kMaxHidden`/`kInputs` changes), `wolf_brain_layout` guardrail, and fresh per-family hidden ID renumbering in `World::founded`.
- **World safety (`apps/live/main.cpp`, `tools/mac/VeldtApp.swift`):** `--new` writes a unique `<world>-before-new[-N].veldt` backup and aborts on failure; in-app `new_world` / `load_world` refuse to replace a living world if backup copy fails; `Veldt.app` offers `Start a new world` on unreadable saves.
- **Ecological wolves (`core/include/veldt/wolf.hpp`, `core/src/wolf.cpp`, `core/src/world.cpp`):** Stomach slowdown/burn/digestion, den place memory, and the `180 s` always-ticking edge-arrival interval work cleanly.

### Bugs to fix
1. **`cfg.knapping = false` does not disable melee knapping (`core/src/world.cpp:1149-1164`):**
   - `cfg_.knapping` is checked for thrown stones in `core/src/body.cpp:545`, but melee stone-on-stone flaking (`world.cpp:1149`) and sharp-stone-on-branch spear sharpening (`world.cpp:1156`) never check `cfg_.knapping`.
   - As a result, creatures still sharpen stones/spears, receive `tool_reward * 0.6f`, and increment `win_knaps_` even with `knapping = false`.
   - Note: `tests/test_overhaul.cpp:199` (`stone_knapping_and_carcass_butchering_and_tubers`) currently passes without setting `cfg.knapping = true` because of this bug; it will need `cfg.knapping = true` once fixed, plus a negative test in `tests/test_core23.cpp`.
2. **Off-by-one link-cap check on split (`core/src/genome.cpp:317`):**
   - `c.n_links + 1 < kMaxLinks` blocks splitting at `n_links == 399`, even though splitting removes 1 link and adds 2 (net `+1`, so `399 -> 400` fits). Should be `c.n_links < kMaxLinks`.

### Calibration & design issues
3. **`Genome::distance()` vs `Config::species_distance = 0.35` (`core/src/genome.cpp:369`, `core/include/veldt/config.hpp:118`):**
   - `topo = apart / max(n_links, o.n_links, 1)` sums non-shared links from *both* genomes, so `topo` ranges up to `2.0` (standard NEAT excess+disjoint ratio).
   - `species_distance` stayed at the v22 dense-weight L1 value (`0.35f`). Two 30-link genomes differing by just 6 links each (`apart = 12`) already have `topo = 0.40 > 0.35`.
   - In the 150-day runs, `young_species` averaged `10.7–16.3` continuously, meaning lineages fracture frequently and `species_protect_margin` discounts apply widely. Recalibrate `species_distance` for the `0..2` topology scale (e.g. `0.8–1.0`).
4. **Slow structural discovery & retention (`core/src/genome.cpp`, `core/include/veldt/config.hpp`, `core/src/brain.cpp`):**
   - Detailed in Section 3 below: `25–30` founder links across `101 × 10 = 1,010` uniform pairs, `mut_add_link_prob = 0.25` vs `mut_drop_link_prob = 0.15`, `50%` disjoint-link drop in `Genome::cross()`, and lifetime learning restricted to existing links combine to stall brain growth at `31–40` links and keep foraging assay at `3.0–12.6` pellets/min after 150 days.

### Minor polish & forward-compatibility notes
5. **Positional `dw`/`e` in `serial::brain` (`core/src/serial.hpp:256-257`):**
   - `dw` and `e` are stored by link index (`0..g.n_links-1`), not keyed by `(src, dst)`. Round-trip is exact today, but if a future version retires a sense slot and `Genome::index()` drops links on load (as noted in `docs/HANDOFF.md`), `dw` and `e` will silently shift onto the wrong links. Keying or migrating them before ever dropping a sense slot avoids silent corruption.
6. **Unchecked `do_save()` before backup copy (`apps/live/main.cpp:781-785, 858-863`):**
   - `new_world` and `load_world` call `do_save()` without checking if saving succeeded before calling `fs::copy_file(o.world_path, backup, ...)`. If the save fails (e.g. disk full), the copy may back up an older on-disk file instead of aborting.
7. **Minor leftovers:**
   - `World::hash()` (`core/src/world.cpp:2357-2363`) does not directly hash `Wolf::stomach` or `Wolf::home` (though subsequent ticks diverge if they differ).
   - `viewer/veldt-view.js:784` (`brainHTML`) does not show `b.links` even though `apps/common/encode.hpp:456` already sends it (the creature card on line 623 does show it).
   - `tests/test_places.cpp:45` and `tests/test_wearing.cpp:46` still set `g.hidden = 1` without calling `add_node()` (leaving `nodes[0].id == 0`; harmless only because no links touch hidden 0).
   - `prune_orphans` (`core/src/genome.cpp:52-62`) retains hidden neurons that have only an incoming link and no outgoing link (minor — costs upkeep, though can serve as a stepping stone for a later `add_link`).

---

## 2. 150-Day Multi-Seed Gate Summary

Ran single-core sequential (`veldt_bench 150 SEED on`, seeds `101, 202, 303, 404`).

> **Note for Claude (Patrick's preference):** The real Stage 1 gate is **`reseed=0` only**. The `reseed=1` runs below were only included as a diagnostic after 3 of 4 `reseed=0` seeds died early, and they clearly show why `reseed=1` is not a valid gate: seeds `303` (`4,225` reseeds vs. `3,938` births) and `404` (`1,731` reseeds) were just artificially propped up at the `45`-creature floor to Day 150. Future gates should pass cleanly on `reseed=0`.

### A. Real Gate: Organic survival (`reseed=0`)
| Seed | Outcome | End Pop | Min Pop (Day) | Births | Assay (p/min) | Thirst Deaths | Links (mean/max) | Hidden (flat%) | Species ≥5 | Wolves (now / kills / edge / belly / den) |
|---|---|---:|---:|---:|---:|---:|---:|---:|---:|---|
| 101 | **Alive d150** | 162 | 6 (d53.6) | 10,925 | **8.4** (100%) | 14.8% | 32.5 / 38 | 4.2 (0%) | 9 | 1 / 354 / 87 / 0.16 / 63% |
| 202 | Extinct d15 | 0 | 0 (d14.1) | 121 | — | 0.0% | — | — | 0 | 2 / 34 / 6 / 0.18 / 46% |
| 303 | Extinct d13 | 0 | 0 (d12.4) | 186 | — | 7.1% | — | — | 0 | 2 / 22 / 5 / 0.23 / 63% |
| 404 | Extinct d50 | 0 | 0 (d49.9) | 2,112 | — | 4.2% | — | 1.3 (d49.8) | 0 | 4 / 889 / 3 / 0.48 / 69% |

### B. Diagnostic only — Default refilling (`reseed=1`, not a passing gate)
| Seed | End Pop | Births | Reseeds | Assay (p/min) | Thirst Deaths | Links (mean/max) | Hidden (flat%) | Memory / Slow% | Species ≥5 (young avg) | Wolves (now / kills / edge / belly / den) |
|---|---:|---:|---:|---:|---:|---:|---:|---:|---:|---|
| 101 | 96 | 7,880 | 3,178 | **12.6** (100%) | 4.4% | 31.1 / 37 | 0.6 (0%) | 0.31s / 16% | 7 (13.7) | 9 / 2,679 / 19 / 0.51 / 76% |
| 202 | 101 | 9,786 | 597 | **3.0** (100%) | 25.3% | 35.5 / 42 | 2.1 (0%) | 6.48s / 34% | 6 (16.3) | 1 / 220 / 87 / 0.12 / 68% |
| 303 | 45 | 3,938 | 4,225 | **8.7** (95%) | 5.9% | 32.3 / 36 | 0.0 (0%) | 0.00s / 0% | 3 (11.8) | 4 / 2,622 / 7 / 0.53 / 72% |
| 404 | 45 | 7,951 | 1,731 | **4.9** (95%) | 18.0% | 39.6 / 44 | 2.6 (0%) | 3.10s / 20% | 3 (10.7) | 3 / 2,096 / 39 / 0.37 / 76% |
| **Mean** | **71.8** | **7,389** | **2,433** | **7.3** | **13.4%** | **34.6 / 39.8** | **1.3 (0%)** | — | **4.8 (13.1)** | **4.3 / 1,904 / 38 / 0.38 / 73%** |

---

## 3. Gate Diagnosis & Recommended Stage 1 Tuning

### What passed
- **Hidden-neuron saturation:** `0%` flat across all 5 Day-150 runs (`0` of `1,076` total hidden neurons).
- **Ecological wolves:** When hunting succeeds (`101/303 reseed=1`, `404 reseed=0`), wolves self-sustain with only `3–19` edge arrivals over 150 days, `0.37–0.53` mean belly fullness, and `63–76%` near den. When creatures kill them off (`101 reseed=0`, `202 reseed=1`), edge arrivals stay bounded at `~87` over 150 days (~1 every 1.7 days).
- **Emergent signals visible on surviving worlds:** On seed 101 `reseed=0`, shelter ratio rose `1.14 -> 1.49 -> 1.43`, calls shifted shrill (`pitch 0.68 -> 0.95`) and quiet (`17.8% -> 0.58%`), fruit knocking reached `56–67 / 100 cd`, nut cracking rose `3.25 -> 3.97 / 100 cd`, and nut shell hardness crept `0.67 -> 0.72`.

### Why foraging & survival failed
1. **Combinatorial search bottleneck:** With `101 × 10 = 1,010` uniform `(sense -> action)` pairs and only ~14 direct food-foraging links (`5 food sectors + 2 scent -> turn/thrust/bite`), a founder with `25–30` random links gets on average only `~0.35` foraging wires (most have zero). Because `Brain::learn` only adapts *existing* links, unlinked creatures cannot learn foraging within a lifetime either.
2. **Stalled net topology growth:** Over 150 days (~100+ generations), mean links only grew from `25–30` to `31.1–39.6` (`0.0–4.2` hidden neurons). At `mut_add_link_prob = 0.25`, a birth has only a `~0.35%` chance of adding any food-foraging link; meanwhile `mut_drop_link_prob = 0.15`, `synapse_cost`, and `Genome::cross()` dropping unshared links `50%` of the time (`genome.cpp:256-260`) frequently shed newly discovered rare links during sexual reproduction before they can fixate.
3. **Thirst deaths (`14.8%` on `reseed=0` 101; up to `25.3%` on `reseed=1` 202):** The same wiring bottleneck makes water-finding (`kWaterLeft/Right`, `kThirst -> turn/bite`) slow to assemble.
4. **Heavy `reseed=1` crutch:** All 4 `reseed=1` seeds needed `597–4,225` hall-of-fame refills, and seeds 303 & 404 finished pinned at the `45`-creature floor.

### Concrete next steps before re-gating Stage 1
1. **Fix bugs first:**
   - Gate melee knapping (`world.cpp:1149-1164`) behind `cfg_.knapping`, update `test_overhaul.cpp:199`, and add a `knapping = false` check to `test_core23.cpp`.
   - Fix `c.n_links + 1 < kMaxLinks` -> `c.n_links < kMaxLinks` in `genome.cpp:317`.
   - Check `do_save()` return value before `fs::copy_file` in `apps/live/main.cpp`.
2. **Tune Stage 1 search/survival (still zero sense bias, zero scripting):**
   - Raise `initial_creatures` to `350–400` (agreed fallback in `docs/HANDOFF.md` for the Day-1 crash).
   - Increase structural discovery and retention: test higher `mut_add_link_prob` (`0.40–0.50`) and `mut_split_prob` (`0.05–0.08`), and revisit the `50%` disjoint-link drop in `Genome::cross()` (e.g., inherit disjoint links from the fitter/higher-energy parent or raise retention above `0.5` so rare beneficial links survive mating).
   - Recalibrate `species_distance` (e.g. `0.8–1.0`) for the `0..2` NEAT topology distance.
3. **Re-run the 150-day 4-seed gate with `reseed=0` only (`101, 202, 303, 404`)** to confirm organic survival, `15–20` pellets/min assay, and low thirst deaths before moving to Stage 2.

---

## 4. Raw Gate Logs

Original scratch log file paths (outside the repo):
- `/Users/patrick/.gemini/antigravity/brain/7b255b9d-7669-4734-9bad-f2a50007bba5/scratch/gate_v23_reseed0.log`
- `/Users/patrick/.gemini/antigravity/brain/7b255b9d-7669-4734-9bad-f2a50007bba5/scratch/gate_v23_reseed1.log`

Both logs are included verbatim below for convenience.

<details>
<summary><strong>gate_v23_reseed0.log</strong> (4 seeds × 150 days, <code>reseed=0</code>, duration 4m50s)</summary>

```text
=== SEED 101 (reseed=0) ===
seed 101 learning on shelter 1 reseed=0 | pop_end 162 births 10925 reseeds 0
  third   pop  cdays  cracked smashed knocked throws drops /100cd | hold% | cold_d thirst_d burn_d felt  shelter base ratio(n) | trees died sprout nutHard learned plast | fires burnt cooked nearfire gutTree food/cm | lfire sfire sparks torch cold/all-nearfire fruitcal ftrees
  1      93.1   4653     151      0   1849    667   5611  3.25/39.74/120.58 | 42.2 |   263    279    141  -0.25  0.087 0.076  1.14(365) |  71   33   70  0.67  1.65  0.81 |  63.1  15707   1307 0.008    37 14.91 |   13    1   520  0.07 0.009/0.012  30.3  41
  2     112.3   5617     185     13   3780   2917    518  3.53/67.30/9.22 | 48.2 |   425    549    208  -0.25  0.106 0.071  1.49(357) |  76   69   74  0.69  0.79  0.41 |  69.2  18044   1557 0.018    44 14.11 |   10    3   600  0.08 0.022/0.018  30.1  45
  3     111.4   5568     211     10   3129   2372    153  3.97/56.19/2.75 | 27.7 |   471    793    208  -0.32  0.109 0.076  1.43(356) |  74   65   63  0.72  0.85  0.44 |  65.2  16555   1491 0.011    37 12.68 |   15    4   362  0.10 0.013/0.010  30.5  44
  survival: alive day 150 | min pop 6 (day 53.6) | young: mean 56.6, deaths 5029 of 10983 (46%), touching kin 15%, nursed 19421 energy | young species mean 12.3
  calls:  third  call%  nearW%  pitch nearW  tone nearW  wolvesHear%  muffled shelt/open (shelt n)
          1     17.77  19.45    0.68  0.57   0.61  0.52   15.36         0.52/ 0.13 (8)
          2      1.22   2.24    0.84  0.86   0.77  0.76    2.00         0.43/ 0.15 (3)
          3      0.58   0.58    0.95  0.93   0.62  0.82    1.60            -/ 0.18 (0)
  wear:   third  winter%  summer%  pelts fibre branches piled  pelts/day  cold_deaths
          1       0.20     0.12     8.2  37.8    122.2  10.1        2.4          263
          2       0.14     0.05    10.0  38.7    149.1  11.2        2.5          425
          3       0.39     0.28     7.4  39.3    156.8   7.9        2.9          471
  places: third  home%  nearHome%  danger%  watch_s/day  deathAge
          1      95.1      53.1     24.9        3.45      1.54
          2      98.9      45.7     32.4        1.67      1.49
          3      99.0      42.9     34.4        1.16      1.32
  stage1: assay 8.4 pellets/min (eating 100%) | thirst deaths 14.8% of 10983 | links mean 32.5 max 38, hidden flat 0% of 688 | species>=5: 9 | wolves now 1, kills 354, edge arrivals 87, belly 0.16, near den 63%
  brains: day 150.0 | hidden 4.2 | fov 0.87 rad | neuron memory 3.57 s, slow 23% | learned 1.29 plast 0.83
=== SEED 202 (reseed=0) ===
seed 202 learning on shelter 1 reseed=0 | pop_end 0 births 121 reseeds 0
  third   pop  cdays  cracked smashed knocked throws drops /100cd | hold% | cold_d thirst_d burn_d felt  shelter base ratio(n) | trees died sprout nutHard learned plast | fires burnt cooked nearfire gutTree food/cm | lfire sfire sparks torch cold/all-nearfire fruitcal ftrees
  1      45.4   2269       2      0     11     84   1947  0.09/0.48/85.80 | 13.3 |     0      0      6   0.06  0.063 0.087  0.72(21) |  31    3    0  0.70  1.95  1.03 | 150.7   3966    177 0.036     0 13.59 |    3    0    64  0.00 0.097/0.114  30.0  19
  2       7.5    372       0      0     42      3     89  0.00/11.28/23.89 | 62.1 |     0      0      0  -0.42  0.092 0.090  1.02(41) |  33    0    2  0.69  3.58  1.16 |   6.1     78      5 0.002     0 18.73 |    0    0    12  0.00 0.038/0.009  30.0  19
  3       2.1    107       0      0      8     11     71  0.00/7.50/66.56 | 57.2 |     0      0      0   0.14  0.000 0.000  0.00(0) |  30    4    1  0.68  2.08  0.84 | 178.5   4599      0 0.000     0  9.89 |    3    0   143  0.00 0.000/0.000  30.0  19
  survival: EXTINCT day 15 | min pop 0 (day 14.1) | young: mean 5.4, deaths 70 of 341 (21%), touching kin 7%, nursed 113 energy | young species mean 0.1
  calls:  third  call%  nearW%  pitch nearW  tone nearW  wolvesHear%  muffled shelt/open (shelt n)
          1     38.34  39.65    0.48  0.33   0.42  0.33   97.92         0.43/ 0.11 (5)
          2     19.02   4.34    0.56  0.42   0.37  0.10    9.72         0.37/ 0.15 (3)
          3     34.78  50.00    0.64  0.62   0.42  0.39   11.67         0.55/ 0.18 (1)
  wear:   third  winter%  summer%  pelts fibre branches piled  pelts/day  cold_deaths
          1       0.00     3.08     5.2  26.1     87.5  13.2        0.4            0
          2       5.75     0.00     2.8  37.0     84.5  16.0        0.1            0
          3       0.00     0.00     8.1  30.1     98.6  17.5        0.6            0
  places: third  home%  nearHome%  danger%  watch_s/day  deathAge
          1      68.5      72.8     12.0        2.21      1.00
          2     100.0      71.3     41.0        5.68      1.30
          3      80.0      46.8     17.8        0.65      1.32
  stage1: assay 0.0 pellets/min (eating 0%) | thirst deaths 0.0% of 341 | links mean 0.0 max 0, hidden flat 0% of 0 | species>=5: 0 | wolves now 2, kills 34, edge arrivals 6, belly 0.18, near den 46%
  brains: day 14.0 | hidden 1.0 | fov 2.16 rad | neuron memory 0.03 s, slow 0% | learned 0.80 plast 1.00
=== SEED 303 (reseed=0) ===
seed 303 learning on shelter 1 reseed=0 | pop_end 0 births 186 reseeds 0
  third   pop  cdays  cracked smashed knocked throws drops /100cd | hold% | cold_d thirst_d burn_d felt  shelter base ratio(n) | trees died sprout nutHard learned plast | fires burnt cooked nearfire gutTree food/cm | lfire sfire sparks torch cold/all-nearfire fruitcal ftrees
  1      51.2   2560       0      0     16     23   2669  0.00/0.63/104.27 |  7.5 |     0      0      0   0.19  0.057 0.047  1.23(9) |  34    0    0  0.66  1.37  1.00 |   0.0      0      0 0.000     0 10.00 |    0    0    33  0.00 0.000/0.000  30.0  19
  2      33.8   1692       2      0     34     51   1348  0.12/2.01/79.65 | 18.6 |     2      7      0  -0.33  0.093 0.049  1.91(43) |  37    1    4  0.65  2.57  0.99 |  41.4    867      0 0.000     1 12.30 |    1    0     3  0.00 0.000/0.000  30.1  20
  3      12.3    613       4      0      4     16    152  0.65/0.65/24.78 | 51.9 |     0     22      0  -0.00  0.105 0.052  2.00(14) |  36    1    0  0.65  1.76  0.84 | 107.4   2419      0 0.000     0  6.01 |    3    0     0  0.00 0.000/0.000  30.1  20
  survival: EXTINCT day 13 | min pop 0 (day 12.4) | young: mean 11.5, deaths 76 of 406 (19%), touching kin 19%, nursed 146 energy | young species mean 0.4
  calls:  third  call%  nearW%  pitch nearW  tone nearW  wolvesHear%  muffled shelt/open (shelt n)
          1     46.46  81.25    0.37  0.29   0.51  0.53   62.50         0.27/ 0.08 (2)
          2     47.51  67.23    0.41  0.36   0.44  0.51   40.38         0.58/ 0.10 (1)
          3     46.14  23.94    0.62  0.61   0.37  0.31   29.81         0.47/ 0.07 (1)
  wear:   third  winter%  summer%  pelts fibre branches piled  pelts/day  cold_deaths
          1       0.00     2.03     0.3  22.8     89.5  13.8        0.0            0
          2       3.36     4.29     3.0  38.5    116.9  14.5        0.2            2
          3       0.67     0.00     2.9  37.5    137.4  20.0        0.3            0
  places: third  home%  nearHome%  danger%  watch_s/day  deathAge
          1      61.3      71.2      0.3        0.95      1.04
          2      97.9      69.5     13.6        3.24      1.57
          3      84.6      41.5     41.4        1.48      1.82
  stage1: assay 0.0 pellets/min (eating 0%) | thirst deaths 7.1% of 406 | links mean 0.0 max 0, hidden flat 0% of 0 | species>=5: 0 | wolves now 2, kills 22, edge arrivals 5, belly 0.23, near den 63%
  brains: day 12.3 | hidden 0.0 | fov 2.13 rad | neuron memory 0.00 s, slow 0% | learned 0.84 plast 1.09
=== SEED 404 (reseed=0) ===
seed 404 learning on shelter 1 reseed=0 | pop_end 0 births 2112 reseeds 0
  third   pop  cdays  cracked smashed knocked throws drops /100cd | hold% | cold_d thirst_d burn_d felt  shelter base ratio(n) | trees died sprout nutHard learned plast | fires burnt cooked nearfire gutTree food/cm | lfire sfire sparks torch cold/all-nearfire fruitcal ftrees
  1      77.7   3883       5      4     87    565  11107  0.23/2.24/286.08 |  7.5 |    20     34     71  -0.13  0.070 0.054  1.29(95) |  46    4   16  0.74  2.57  0.94 |  65.5   4900    571 0.029     9 15.94 |    4    4   554  0.04 0.046/0.048  30.2  27
  2      30.8   1540       0      0      1     50     10  0.00/0.06/0.65 |  0.0 |    12     28     23  -0.28  0.066 0.046  1.45(117) |  46   15   15  0.71  1.95  1.03 |  33.9   2789    397 0.006     9 22.78 |    2    0     0  0.00 0.020/0.018  29.9  27
  3      51.2   2562       0      0     20     96      1  0.00/0.78/0.04 |  0.2 |    91     35     42  -0.41  0.077 0.059  1.31(138) |  53   21   28  0.69  2.27  1.27 |  67.0   5023    611 0.013    20 21.66 |    3    0     8  0.00 0.019/0.042  29.6  32
  survival: EXTINCT day 50 | min pop 0 (day 49.9) | young: mean 29.3, deaths 1172 of 2332 (50%), touching kin 8%, nursed 1629 energy | young species mean 3.6
  calls:  third  call%  nearW%  pitch nearW  tone nearW  wolvesHear%  muffled shelt/open (shelt n)
          1     36.93  29.35    0.65  0.82   0.62  0.44   34.42         0.51/ 0.14 (52)
          2     12.38  10.47    0.85  0.83   0.62  0.56   11.66         0.70/ 0.07 (1)
          3      8.65   6.95    0.84  0.81   0.74  0.70   16.53         0.48/ 0.10 (6)
  wear:   third  winter%  summer%  pelts fibre branches piled  pelts/day  cold_deaths
          1      16.20    13.97    15.0  33.9    105.9  12.0        2.9           20
          2      16.37    18.06     9.8  38.3    142.5  26.5        1.3           12
          3      10.45    12.84     8.5  39.0    142.3  27.1        1.4           91
  places: third  home%  nearHome%  danger%  watch_s/day  deathAge
          1      90.3      41.5     13.2        5.06      1.19
          2      99.8      16.1     24.7        2.69      1.18
          3      98.1      24.0     41.8        1.36      1.21
  stage1: assay 0.0 pellets/min (eating 0%) | thirst deaths 4.2% of 2332 | links mean 0.0 max 0, hidden flat 0% of 0 | species>=5: 0 | wolves now 4, kills 889, edge arrivals 3, belly 0.48, near den 69%
  brains: day 49.8 | hidden 1.3 | fov 2.33 rad | neuron memory 18.02 s, slow 75% | learned 1.90 plast 1.33
```

</details>

<details>
<summary><strong>gate_v23_reseed1.log</strong> (4 seeds × 150 days, default <code>reseed=1</code>, duration 13m14s)</summary>

```text
=== SEED 101 (reseed=1) ===
seed 101 learning on shelter 1 | pop_end 96 births 7880 reseeds 3178
  third   pop  cdays  cracked smashed knocked throws drops /100cd | hold% | cold_d thirst_d burn_d felt  shelter base ratio(n) | trees died sprout nutHard learned plast | fires burnt cooked nearfire gutTree food/cm | lfire sfire sparks torch cold/all-nearfire fruitcal ftrees
  1      85.0   4251      59     41   1024   7608   7685  2.35/24.09/180.79 |  7.6 |   207    143    230  -0.23  0.087 0.066  1.32(355) |  54   67   87  0.68  1.55  0.67 |  76.8  19417   3500 0.017    37 22.58 |   16    3   419  0.06 0.014/0.009  29.8  30
  2      80.4   4018      31     59    640   9977   2733  2.24/15.93/68.02 |  6.1 |   336    290    246  -0.26  0.079 0.063  1.26(359) |  82   75  103  0.64  0.81  0.51 |  56.5  15024   2270 0.016    42 18.91 |   23    2    78  0.06 0.000/0.006  28.6  38
  3      57.8   2892      25     28   1011   5833   1304  1.83/34.96/45.10 |  5.9 |   281     64    162  -0.24  0.101 0.081  1.24(350) |  72   92   82  0.55  0.83  0.44 |  73.0  20651   2708 0.020    38 19.86 |   30    1    74  0.02 0.006/0.012  28.8  35
  survival: alive day 150 | min pop 45 (day 0.8) | young: mean 35.9, deaths 4507 of 11182 (40%), touching kin 7%, nursed 5681 energy | young species mean 13.7
  calls:  third  call%  nearW%  pitch nearW  tone nearW  wolvesHear%  muffled shelt/open (shelt n)
          1     53.59  55.25    0.33  0.33   0.52  0.56   78.26         0.42/ 0.11 (76)
          2     22.90  25.31    0.36  0.30   0.56  0.49   44.14         0.37/ 0.11 (17)
          3     20.25  22.80    0.34  0.32   0.48  0.53   38.18         0.44/ 0.14 (6)
  wear:   third  winter%  summer%  pelts fibre branches piled  pelts/day  cold_deaths
          1       9.10     8.53     9.9  37.1    124.6   6.7        3.5          207
          2       5.60     6.10     8.6  37.0    143.9   9.4        3.3          336
          3       7.93    10.51    11.7  38.6    145.3   9.8        5.0          281
  places: third  home%  nearHome%  danger%  watch_s/day  deathAge
          1      70.7      35.6     21.3        5.77      0.98
          2      73.8      31.5     27.8        3.17      0.94
          3      75.7      35.1     28.6        2.91      0.92
  stage1: assay 12.6 pellets/min (eating 100%) | thirst deaths 4.4% of 11182 | links mean 31.1 max 37, hidden flat 0% of 55 | species>=5: 7 | wolves now 9, kills 2679, edge arrivals 19, belly 0.51, near den 76%
  brains: day 150.0 | hidden 0.6 | fov 1.97 rad | neuron memory 0.31 s, slow 16% | learned 1.67 plast 0.82
=== SEED 202 (reseed=1) ===
seed 202 learning on shelter 1 | pop_end 101 births 9786 reseeds 597
  third   pop  cdays  cracked smashed knocked throws drops /100cd | hold% | cold_d thirst_d burn_d felt  shelter base ratio(n) | trees died sprout nutHard learned plast | fires burnt cooked nearfire gutTree food/cm | lfire sfire sparks torch cold/all-nearfire fruitcal ftrees
  1     110.7   5534     220      1    986    932   5349  3.99/17.82/96.66 | 26.8 |   287   1052    508  -0.28  0.070 0.075  0.92(379) |  40   55   61  0.67  1.72  0.98 |  87.1  22364   1865 0.030    26 11.84 |   16   18  1524  0.26 0.043/0.050  29.1  20
  2     114.5   5724     357      6   2234   1610   4624  6.34/39.03/80.79 | 36.7 |   514   1086    368  -0.32  0.106 0.076  1.40(370) |  45   67   72  0.63  3.43  1.02 |  71.6  18603   1663 0.033    41 11.95 |   11   11   911  0.58 0.077/0.074  29.0  34
  3     113.2   5661     416      3   3724   1680   4992  7.40/65.79/88.19 | 34.6 |   376    515    311  -0.33  0.104 0.080  1.30(381) |  67   54   76  0.55  2.25  0.98 |  56.6  14360   1587 0.023    47 14.95 |   18    2   286  0.33 0.021/0.026  28.2  45
  survival: alive day 150 | min pop 45 (day 0.8) | young: mean 54.7, deaths 3710 of 10502 (35%), touching kin 10%, nursed 14675 energy | young species mean 16.3
  calls:  third  call%  nearW%  pitch nearW  tone nearW  wolvesHear%  muffled shelt/open (shelt n)
          1     15.08  14.12    0.74  0.73   0.58  0.55   14.98         0.37/ 0.12 (6)
          2     34.79  16.99    0.86  0.81   0.83  0.72    9.24         0.52/ 0.15 (31)
          3      7.12  14.80    0.86  0.89   0.66  0.86    5.74         0.39/ 0.15 (6)
  wear:   third  winter%  summer%  pelts fibre branches piled  pelts/day  cold_deaths
          1       1.39     2.01     5.5  35.3    115.9   7.9        2.7          287
          2       5.57     4.97    10.2  37.3    137.6   5.8        3.5          514
          3      12.76     8.26    12.8  38.9    147.9   8.7        3.2          376
  places: third  home%  nearHome%  danger%  watch_s/day  deathAge
          1      87.3      62.3     29.9        2.86      1.49
          2      89.3      60.7     38.6        7.71      1.52
          3      97.3      56.5     41.7        5.84      1.84
  stage1: assay 3.0 pellets/min (eating 100%) | thirst deaths 25.3% of 10502 | links mean 35.5 max 42, hidden flat 0% of 217 | species>=5: 6 | wolves now 1, kills 220, edge arrivals 87, belly 0.12, near den 68%
  brains: day 150.0 | hidden 2.1 | fov 3.41 rad | neuron memory 6.48 s, slow 34% | learned 2.40 plast 0.76
=== SEED 303 (reseed=1) ===
seed 303 learning on shelter 1 | pop_end 45 births 3938 reseeds 4225
  third   pop  cdays  cracked smashed knocked throws drops /100cd | hold% | cold_d thirst_d burn_d felt  shelter base ratio(n) | trees died sprout nutHard learned plast | fires burnt cooked nearfire gutTree food/cm | lfire sfire sparks torch cold/all-nearfire fruitcal ftrees
  1      49.1   2456      84      4    933   1348  14990  3.58/37.99/610.32 | 28.5 |   436    215     91  -0.30  0.073 0.059  1.24(362) |  55   34   55  0.68  1.57  0.96 |  61.4  15270    626 0.015    22 13.00 |   14    8   342  0.05 0.030/0.027  30.2  24
  2      46.2   2311     245     44    578   4062   1827 12.51/25.01/79.06 | 39.8 |   209     99    110  -0.27  0.064 0.065  0.99(351) |  76   64   85  0.70  1.81  1.02 |  58.8  14723   1691 0.016    12 19.11 |   19    8   435  0.07 0.029/0.024  28.7  13
  3      59.1   2954     606     22    449   1811    783 21.26/15.20/26.51 | 52.6 |   362    182    120  -0.28  0.068 0.060  1.12(348) |  76   79   79  0.69  1.91  1.10 |  71.0  18060   1897 0.020    15 19.86 |   12    8   536  0.14 0.012/0.022  30.4  15
  survival: alive day 150 | min pop 45 (day 0.8) | young: mean 17.7, deaths 2314 of 8338 (28%), touching kin 7%, nursed 1911 energy | young species mean 11.8
  calls:  third  call%  nearW%  pitch nearW  tone nearW  wolvesHear%  muffled shelt/open (shelt n)
          1     57.20  47.28    0.48  0.47   0.45  0.42   75.99         0.51/ 0.09 (58)
          2     69.56  49.68    0.55  0.54   0.36  0.37   66.96         0.45/ 0.10 (54)
          3     53.16  38.84    0.53  0.52   0.48  0.52   68.97         0.45/ 0.11 (36)
  wear:   third  winter%  summer%  pelts fibre branches piled  pelts/day  cold_deaths
          1       4.91     4.23     4.4  36.1    128.9  10.1        2.4          436
          2       8.85     8.90     8.9  37.8    137.9   3.8        4.4          209
          3       7.34     7.78     9.9  38.1    144.2   7.0        3.5          362
  places: third  home%  nearHome%  danger%  watch_s/day  deathAge
          1      55.6      49.2     24.5        2.52      0.99
          2      51.3      23.8     28.4        3.89      0.85
          3      62.7      24.2     34.3        4.35      0.98
  stage1: assay 8.7 pellets/min (eating 95%) | thirst deaths 5.9% of 8338 | links mean 32.3 max 36, hidden flat 0% of 1 | species>=5: 3 | wolves now 4, kills 2622, edge arrivals 7, belly 0.53, near den 72%
  brains: day 150.0 | hidden 0.0 | fov 2.04 rad | neuron memory 0.00 s, slow 0% | learned 0.69 plast 1.08
=== SEED 404 (reseed=1) ===
seed 404 learning on shelter 1 | pop_end 45 births 7951 reseeds 1731
  third   pop  cdays  cracked smashed knocked throws drops /100cd | hold% | cold_d thirst_d burn_d felt  shelter base ratio(n) | trees died sprout nutHard learned plast | fires burnt cooked nearfire gutTree food/cm | lfire sfire sparks torch cold/all-nearfire fruitcal ftrees
  1      88.5   4424      30      5    270   2453  11955  0.79/6.10/270.23 |  5.2 |   338    856    280  -0.28  0.063 0.053  1.20(364) |  46   34   46  0.67  1.82  1.04 |  76.2  18644    973 0.013    16 12.09 |   17    1   345  0.01 0.007/0.015  29.9  17
  2      82.8   4141      15      7    187   1983   5259  0.53/4.52/126.99 |  2.0 |   502    727    238  -0.35  0.070 0.060  1.16(361) |  59   54   67  0.71  2.08  1.24 |  62.0  15168   1175 0.010    13 16.83 |   13    3   195  0.00 0.022/0.016  29.6  14
  3      57.3   2867       4      2     34    899   1949  0.21/1.19/67.98 |  0.7 |   401    191    145  -0.28  0.070 0.064  1.11(360) |  44   66   51  0.64  2.81  1.37 |  85.7  21730   1701 0.013     4 21.42 |   19    0    21  0.01 0.010/0.011  30.2   5
  survival: alive day 150 | min pop 45 (day 0.8) | young: mean 37.4, deaths 4265 of 9857 (43%), touching kin 7%, nursed 11407 energy | young species mean 10.7
  calls:  third  call%  nearW%  pitch nearW  tone nearW  wolvesHear%  muffled shelt/open (shelt n)
          1     19.20  15.10    0.52  0.56   0.51  0.55   25.93         0.52/ 0.15 (47)
          2     16.89  17.60    0.73  0.73   0.52  0.49   30.82         0.52/ 0.10 (16)
          3     39.51  41.61    0.84  0.83   0.71  0.69   44.93         0.45/ 0.09 (37)
  wear:   third  winter%  summer%  pelts fibre branches piled  pelts/day  cold_deaths
          1       1.17     1.03     3.6  36.6    122.8   5.5        2.3          338
          2       0.09     0.16     6.0  38.5    145.8   7.1        3.8          502
          3       0.11     0.20     7.8  33.9    129.7  10.4        5.2          401
  places: third  home%  nearHome%  danger%  watch_s/day  deathAge
          1      88.5      63.1     30.8        2.46      1.43
          2      79.6      55.7     36.0        1.55      1.05
          3      70.5      48.2     32.7        3.15      0.92
  stage1: assay 4.9 pellets/min (eating 95%) | thirst deaths 18.0% of 9857 | links mean 39.6 max 44, hidden flat 0% of 115 | species>=5: 3 | wolves now 3, kills 2096, edge arrivals 39, belly 0.37, near den 76%
  brains: day 150.0 | hidden 2.6 | fov 2.52 rad | neuron memory 3.10 s, slow 20% | learned 3.21 plast 1.54
```

</details>
