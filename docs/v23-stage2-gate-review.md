# v23 Cognitive Core — Stage 2 Fix Verification & 150-Day `reseed=0` Gate

- **Reviewed commit:** `510279a` (Stage 2 review fixes) on `claude/project-thread-rexprz`
- **Build & unit tests:** Clean Ninja Release build; `veldt_tests` passed **200 tests, 0 failed checks** (3m59s, run solo).
- **Gate run mode:** **Strict `reseed=0` only**, 4 seeds (`101, 202, 303, 404`), run **2 seeds at a time** (respecting M4 Air thermals; total ~7m11s wall time).
- **Stage 2 gate verdict:** **FAIL — regressed vs. Stage 1 (`be4c866`), with a clear smoking gun.** All four pre-gate bugs in `510279a` are cleanly fixed, and Stage 2 shows genuine wins (`plasticity` evolved upward to `1.40` instead of collapsing to `0.26`, individual lifespan nearly doubled to `2.48` days, shelter ratio hit `1.47–1.87`, `species_distance = 0.62` landed right in the sweet spot). **However**, `reseed=0` survival regressed from `2/4` (mean `103.5 d`, `29.8k` births) to **`1/4` (mean `63.8 d`, `11.0k` births)**, thirst deaths spiked to **`31.5%`** on Seed 101 (`19.1%` on 303), foraging assay collapsed from `8.8 / 16.1` to **`1.5` pellets/min**, and **`drops/100cd` exploded 100×** (e.g. `2.73 -> 277.15` on Seed 101 Third 3; `787.6` on Seed 202 Third 3) — classic **`curiosity` + `normalized_td` wireheading** plus Baldwin-shielding from `learned` jumping 4–6×.

---

## 1. Code Verification of `510279a`
All four bugs + minor nit from `docs/v23-stage2-review.md` were fixed cleanly:
- `slow_intent`: per-unit OU drift on `z_try`, scaled by `min(1, g.plasticity)`, per-unit normalized EMA traces, plus `intent_forget = 0.003f` appended safely at the end of `Config`. `test_mind.cpp` now rewards `b.z[0]` over 6 seeds and verifies `b.z[3]` (60 s) moves (`RMS > 0.25`) and holds direction (`flips < 30`).
- `Brain::imitate`: clamps at `td_norm_learn_max` when `normalized_td` is on; verified by `watching_kin_does_not_cut_back_a_strong_learned_weight`.
- `curiosity` vs `rest_replay`: `wonder()` returns `curious` cleanly to `learn(..., intrinsic)`; replay gates strictly on `real != 0.0f`; verified by `curiosity_alone_is_never_kept_for_replay`.
- Viewer & inspector: signed `+`/`−` bars in `viewer/veldt-view.js:730`, and `Brain::value(g, cfg_.nonlinear_critic)` in `World::inspect_brain`.

---

## 2. 150-Day `reseed=0` Gate Results (Stage 1 `be4c866` vs. Stage 2 `510279a`)

| Seed | Stage 1 (`be4c866`) | Stage 2 (`510279a`) | S2 End Pop (Min) | S2 Births | S2 Assay (p/min) | S2 Thirst | S2 `drops/100cd` (thirds) | S2 `learned` (thirds) | S2 `plast` (end) | S2 `deathAge` (thirds) | S2 Shelter ratio |
|---|---|---|---:|---:|---:|---:|---|---|---:|---|---:|
| **101** | **Alive d150** (100 pop, **8.8** p/m, 13.0% thirst) | **Alive d150** | 22 (11 @ d119) | 6,868 | **1.5** (95%) | **31.5%** | **456.8 / 358.3 / 277.2** *(S1: 63.6/1.8/2.7)* | 6.51 / 8.40 / 6.87 | **1.40** *(S1: 0.26)* | **1.58 / 2.39 / 2.48** | **1.13 / 1.42 / 1.47** |
| **202** | Extinct d93 (5,848 births, 9.1% thirst) | **Extinct d19** | 0 | 395 | — | 6.6% | 57.8 / 67.1 / **787.6** | 8.06 / 8.97 / 7.29 | 1.16 | 1.23 / 1.79 / 2.46 | 1.07 / 1.27 / 1.87 |
| **303** | **Alive d150** (61 pop, **16.1** p/m, 14.1% thirst) | **Extinct d63** | 0 | 2,896 | — | **19.1%** | 135.1 / 122.2 / 173.2 | 5.93 / 4.63 / 5.33 | **1.10** | 1.43 / 1.56 / 1.78 | **1.17 / 1.44 / 1.53** |
| **404** | Extinct d21 (1,265 births, 10.8% thirst) | **Extinct d23** | 0 | 870 | — | 9.3% | 70.0 / 18.0 / 8.4 | 8.57 / 10.05 / 6.34 | 0.95 | 1.31 / 1.46 / 1.48 | 1.07 / 1.32 / 0.99 |
| **Summary** | **2/4 d150, mean 103.5 d, 29.8k births, assay 8.8 & 16.1** | **1/4 d150, mean 63.8 d, 11.0k births, assay 1.5** | — | **11,029** | **1.5** | **16.6%** (31.5% on 101) | **100× drop spike** | **~6–10** *(S1: ~1.5–2)* | **1.15 avg** | **up to 2.48 d** *(S1: ~1.4 d)* | **1.47–1.87** |

Seed 101 Day-150 brain & ecology details:
- `links mean 58.2, max 65`, `hidden 5.3`, **`0%` flat** (`0` of `117`), `neuron memory 1.42 s`, `slow 28%`.
- `species >= 5: 2`, `young species mean 1.8` (`species_distance = 0.62` worked great!).
- `wolves now 1, kills 210, edge arrivals 89, belly 0.08, near den 84%`.
- `nearHome%`: **`57.1 -> 67.5 -> 61.2%`** (vs `32–40%` in Stage 1); nursing `20,282` energy on `6,868` births (~3× more nursing per birth than Stage 1).

---

## 3. Root-Cause Diagnosis

### The positive signal (Stage 2 really does make creatures learn!)
Unlike Stage 1 (where `plasticity` decayed down to `0.26`), Stage 2 selected **strongly upward for `plasticity` (`0.88 -> 1.16 -> 1.40`)**, nearly **doubled individual lifespan (`deathAge` `1.4 -> 2.48` days)**, cut juvenile mortality (`46% -> 32%`), raised shelter ratio to `1.47–1.87`, tripled nursing per birth, and kept `nearHome%` at `61–68%`.

### Why population, foraging assay, and thirst deaths collapsed
1. **Smoking gun — `curiosity` + `normalized_td` wireheading (`drops/100cd` exploded 100×!):**
   - Look at `drops/100cd`: on Seed 101 Third 3 it jumped from **`2.73`** (Stage 1) to **`277.15`** (Stage 2); on Seed 202 Third 3 it hit **`787.60`**.
   - Mechanism: `Brain::wonder()` predicts held-object channels (`kHeldHardness`, `kHeldEdible`, `kHeldLength`, `kWornInsulation`) from actions including `out::kGrab`. Picking up and dropping objects creates large, easily-learnable changes on `kHeld*`, yielding `+0.03` curiosity every `0.5 s`.
   - When `normalized_td` is on, `scale = sqrt(td_var) + td_norm_floor` (`td_norm_floor = 0.02`). During calm periods between meals, `scale ≈ 0.02–0.03`, so a supposedly tiny **`+0.03` curiosity pulse becomes `m = d / scale ≈ +1.5`** — **half as large as the `±3.0` clip for eating a whole meal or getting mauled by a wolf!**
   - Creatures learn to sit near home (`nearHome% = 67.5%`) obsessively grabbing and dropping objects for cheap normalized-TD dopamine while failing to range to ponds (**`31.5%` thirst deaths** on 101, **`19.1%`** on 303) and starving/failing to breed (`6,868` births vs `12,020` in Stage 1).
2. **`normalized_td` over-amplification (`td_norm_clip = 3.0`, `td_norm_floor = 0.02`, `td_norm_learn_max = 2.0`) & Baldwin masking:**
   - `mean_learned` jumped **4–6×** (`1.5–2.0` in Stage 1 -> `6.5–10.0` in Stage 2).
   - Because `m` ranges to `±3.0` (effectively **3× higher learning rate** than `tanh(10·δ) ∈ [-1, 1]`) and `dw`/`dw_b` can reach `±2.0` (twice founder σ), lifetime learning completely overrides mediocre innate weights (shielding poor genomes from selection so the 60-second blank-brain `assay` collapses from `8.8–16.1` to **`1.5` pellets/min**), while also compressing the ratio between tiny rewards (`0.03` curiosity / `0.01` thermal relief) and existential rewards (`0.3` meal / `-0.5` dehydration or wolf bite).
3. **Diagnostic blind spot in `tools/bench.cpp`:**
   - `veldt_bench` does not yet print `mean_intent`, `replays_per_day`, or `curiosity` in its summary output — adding a `stage2:` summary line (like `stage1:`) will make ablations immediately legible.

---

## 4. Recommended Next Steps for Claude

1. **Add a `stage2:` line to `tools/bench.cpp`** printing mean `mean_intent`, `replays_per_day`, `curiosity`, and `mean_learned` so every experiment directly shows what the 5 mechanisms are doing.
2. **Fix the `curiosity` + `normalized_td` interaction & scale `normalized_td` gently:**
   - **Never let `curiosity` get amplified by `normalized_td`'s tiny floor** (or raise `td_norm_floor` substantially, e.g. `0.08–0.12`, and cap `td_norm_clip` around `1.5–2.0`, OR apply `normalized_td` only to real rewards / keep `curiosity_gain` & `curiosity_max` much smaller like `0.005–0.01` relative to `td_norm_floor` so curiosity stays a gentle tie-breaker, never competing with food/water/pain!).
   - Watch `drops/100cd`, `mean_learned`, and `thirst deaths`: if `drops/100cd` stays near Stage 1 levels and `mean_learned` sits around `2.5–4.5` instead of `8–10`, lifetime learning can *help* survival without wireheading or erasing innate foraging evolution.
   - Revisit `td_norm_learn_max` (e.g. `1.25–1.5` vs `2.0`) so strong learned habits help without completely shielding zero-foraging genomes from selection.
3. **Run quick 30–50 day `reseed=0` single-switch ablations** (remember `HANDOFF.md:318`: *"Compare them one at a time, and with learning off, before believing any of them"*) — especially testing:
   - `curiosity=0` vs `curiosity=1`
   - `normalized_td=0` vs `normalized_td=1`
   - `rest_replay=1` alone (which already looked strongest in Claude's 4-day check!)
   - `nonlinear_critic=1` and `slow_intent=1` individually
4. **Re-run the 150-day 4-seed `reseed=0` gate (2 seeds at a time)** once the culprit(s) are fixed/tuned — target: beating Stage 1's `2/4` survival, keeping `assay` at or above `15–20` pellets/min, keeping thirst deaths low (`< 10%`), and keeping `plasticity` healthy without wireheading.

---

## 5. Raw Stage 2 Gate Logs (`reseed=0`)

Original scratch log file paths (outside the repo):
- `/Users/patrick/.gemini/antigravity/brain/7b255b9d-7669-4734-9bad-f2a50007bba5/scratch/stage2_reseed0_s101.log`
- `/Users/patrick/.gemini/antigravity/brain/7b255b9d-7669-4734-9bad-f2a50007bba5/scratch/stage2_reseed0_s202.log`
- `/Users/patrick/.gemini/antigravity/brain/7b255b9d-7669-4734-9bad-f2a50007bba5/scratch/stage2_reseed0_s303.log`
- `/Users/patrick/.gemini/antigravity/brain/7b255b9d-7669-4734-9bad-f2a50007bba5/scratch/stage2_reseed0_s404.log`

All four logs are embedded verbatim below.

<details>
<summary><strong>stage2_reseed0_s101.log</strong> (Seed 101, <code>reseed=0</code>, ALIVE day 150, 7m11s)</summary>

```text
seed 101 learning on shelter 1 reseed=0 | pop_end 22 births 6868 reseeds 0
  third   pop  cdays  cracked smashed knocked throws drops /100cd | hold% | cold_d thirst_d burn_d felt  shelter base ratio(n) | trees died sprout nutHard learned plast | fires burnt cooked nearfire gutTree food/cm | lfire sfire sparks torch cold/all-nearfire fruitcal ftrees
  1     121.2   6061     124     11   2029   5269  27688  2.23/33.47/456.79 | 22.4 |   302   1077    245  -0.25  0.084 0.074  1.13(372) |  80   35   81  0.64  6.51  0.88 |  62.1  16077    918 0.009    41 12.68 |   19    1   472  0.01 0.009/0.011  30.6  41
  2      82.9   4147     228      5   1963   1917  14858  5.62/47.34/358.30 | 22.9 |   109    749    165  -0.26  0.091 0.064  1.42(348) |  77   76   73  0.61  8.40  1.16 |  71.5  18090    734 0.018    38 12.47 |   16    1   179  0.08 0.033/0.031  30.4  44
  3      73.5   3675     390      2   2160   1649  10186 10.67/58.77/277.15 | 34.5 |   155    449     84  -0.29  0.104 0.071  1.47(338) |  56   74   53  0.60  6.87  1.14 |  67.5  17354   1459 0.021    18 15.69 |   12    4    99  0.06 0.028/0.031  30.3  20
  survival: alive day 150 | min pop 11 (day 119.2) | young: mean 39.7, deaths 2346 of 7226 (32%), touching kin 14%, nursed 20282 energy | young species mean 1.8
  calls:  third  call%  nearW%  pitch nearW  tone nearW  wolvesHear%  muffled shelt/open (shelt n)
          1     31.20  34.00    0.52  0.50   0.39  0.47   51.79         0.40/ 0.15 (24)
          2     49.21  13.19    0.48  0.51   0.43  0.41    4.47         0.38/ 0.24 (27)
          3     31.44  33.26    0.56  0.59   0.34  0.38   17.09         0.46/ 0.20 (36)
  wear:   third  winter%  summer%  pelts fibre branches piled  pelts/day  cold_deaths
          1       0.78     1.55     4.5  37.0    129.2  10.3        1.7          302
          2       0.04     0.21     6.0  38.4    148.3  10.6        2.5          109
          3       0.36     0.52     4.8  37.4    139.8   7.9        2.9          155
  places: third  home%  nearHome%  danger%  watch_s/day  deathAge
          1      94.0      57.1     30.1        3.27      1.58
          2      95.1      67.5     40.9        7.56      2.39
          3      94.4      61.2     44.0        4.14      2.48
  stage1: assay 1.5 pellets/min (eating 95%) | thirst deaths 31.5% of 7226 | links mean 58.2 max 65, hidden flat 0% of 117 | species>=5: 2 | wolves now 1, kills 210, edge arrivals 89, belly 0.08, near den 84%
  brains: day 150.0 | hidden 5.3 | fov 2.12 rad | neuron memory 1.42 s, slow 28% | learned 3.27 plast 1.40
```

</details>

<details>
<summary><strong>stage2_reseed0_s202.log</strong> (Seed 202, <code>reseed=0</code>, EXTINCT day 19, 22s)</summary>

```text
seed 202 learning on shelter 1 reseed=0 | pop_end 0 births 395 reseeds 0
  third   pop  cdays  cracked smashed knocked throws drops /100cd | hold% | cold_d thirst_d burn_d felt  shelter base ratio(n) | trees died sprout nutHard learned plast | fires burnt cooked nearfire gutTree food/cm | lfire sfire sparks torch cold/all-nearfire fruitcal ftrees
  1      88.5   4424       1      0     73    117   2557  0.02/1.65/57.79 | 10.0 |     5      0     43  -0.01  0.084 0.079  1.07(33) |  31    4    1  0.68  8.06  0.98 | 141.1   4559    247 0.018     1 11.16 |    1    1   153  0.00 0.000/0.030  29.9  20
  2      33.9   1695       0      0     55     20   1137  0.00/3.24/67.06 | 20.8 |    10     43      0  -0.24  0.102 0.080  1.27(44) |  35    0    4  0.69  8.97  1.02 |  24.1    967      0 0.000     1 10.21 |    2    0     1  0.00 0.000/0.000  29.9  21
  3       4.4    221       0      0     21      0   1741  0.00/9.50/787.60 | 36.7 |     1      8      0  -0.20  0.143 0.077  1.87(31) |  33    3    1  0.69  7.29  1.08 | 101.5   3198      0 0.000     1  7.02 |    1    0     0  0.00 0.000/0.000  29.9  22
  survival: EXTINCT day 19 | min pop 0 (day 18.4) | young: mean 16.6, deaths 176 of 775 (23%), touching kin 22%, nursed 1177 energy | young species mean 0.4
  calls:  third  call%  nearW%  pitch nearW  tone nearW  wolvesHear%  muffled shelt/open (shelt n)
          1     37.07  25.79    0.53  0.64   0.54  0.78   33.75         0.46/ 0.11 (5)
          2     18.76  25.85    0.53  0.55   0.33  0.51   31.43            -/ 0.08 (0)
          3      3.62      -    0.74     -   0.75     -    0.00            -/ 0.15 (0)
  wear:   third  winter%  summer%  pelts fibre branches piled  pelts/day  cold_deaths
          1       0.35     0.46     5.5  28.0     71.6  12.6        0.5            5
          2       0.00     0.00     0.4  36.0     88.8  12.3        0.1           10
          3       0.00     0.00     5.3  37.0     94.7  12.0        0.4            1
  places: third  home%  nearHome%  danger%  watch_s/day  deathAge
          1      73.0      77.3      4.5        2.85      1.23
          2      98.9      77.6     21.1        3.63      1.79
          3      82.7      90.9     16.5        1.75      2.46
  stage1: assay 0.0 pellets/min (eating 0%) | thirst deaths 6.6% of 775 | links mean 0.0 max 0, hidden flat 0% of 0 | species>=5: 0 | wolves now 1, kills 29, edge arrivals 8, belly 0.07, near den 70%
  brains: day 18.3 | hidden 1.0 | fov 2.84 rad | neuron memory 0.03 s, slow 0% | learned 2.13 plast 1.16
```

</details>

<details>
<summary><strong>stage2_reseed0_s303.log</strong> (Seed 303, <code>reseed=0</code>, EXTINCT day 63, 2m32s)</summary>

```text
seed 303 learning on shelter 1 reseed=0 | pop_end 0 births 2896 reseeds 0
  third   pop  cdays  cracked smashed knocked throws drops /100cd | hold% | cold_d thirst_d burn_d felt  shelter base ratio(n) | trees died sprout nutHard learned plast | fires burnt cooked nearfire gutTree food/cm | lfire sfire sparks torch cold/all-nearfire fruitcal ftrees
  1      80.6   4030      16      3     74    831   5444  0.47/1.84/135.08 |  5.4 |    20    193     11  -0.15  0.068 0.058  1.17(146) |  47    3   16  0.61  5.93  0.96 |  36.6   3333     83 0.003     3 12.12 |    4    0    95  0.02 0.009/0.008  29.8  22
  2      81.5   4077      43      5    227   1834   4982  1.18/5.57/122.19 |  9.3 |    80    237     32  -0.20  0.072 0.050  1.44(139) |  38   42   33  0.55  4.63  0.87 |  67.6   7135    123 0.016     3 14.94 |    5    0    32  0.02 0.000/0.000  29.6   9
  3      72.0   3601      57      0    230   1508   6236  1.58/6.39/173.16 | 11.8 |    75    197     26  -0.29  0.083 0.054  1.53(131) |  47   27   36  0.53  5.33  0.97 | 106.2  11334    463 0.013    11 16.42 |   10    0    37  0.06 0.000/0.000  28.7  12
  survival: EXTINCT day 63 | min pop 0 (day 62.1) | young: mean 37.9, deaths 1283 of 3276 (39%), touching kin 12%, nursed 3738 energy | young species mean 1.4
  calls:  third  call%  nearW%  pitch nearW  tone nearW  wolvesHear%  muffled shelt/open (shelt n)
          1     33.56  43.95    0.48  0.57   0.63  0.42   13.29         0.44/ 0.13 (4)
          2     39.85  23.82    0.55  0.52   0.71  0.63   14.64         0.36/ 0.15 (5)
          3     64.19  69.45    0.52  0.54   0.72  0.77   20.13         0.44/ 0.16 (4)
  wear:   third  winter%  summer%  pelts fibre branches piled  pelts/day  cold_deaths
          1       1.37     1.05     0.9  34.6    119.1  16.7        0.2           20
          2       1.92     2.64     5.3  36.1    123.6  14.7        1.1           80
          3       1.04     1.41     3.8  38.1    139.1  13.6        1.5           75
  places: third  home%  nearHome%  danger%  watch_s/day  deathAge
          1      89.7      58.1      8.8        3.62      1.43
          2      97.3      60.5     34.8        6.71      1.56
          3      87.8      53.5     44.2        7.01      1.78
  stage1: assay 0.0 pellets/min (eating 0%) | thirst deaths 19.1% of 3276 | links mean 0.0 max 0, hidden flat 0% of 0 | species>=5: 0 | wolves now 0, kills 81, edge arrivals 34, belly 0.06, near den 77%
  brains: day 62.0 | hidden 3.5 | fov 3.20 rad | neuron memory 0.04 s, slow 0% | learned 12.36 plast 1.10
```

</details>

<details>
<summary><strong>stage2_reseed0_s404.log</strong> (Seed 404, <code>reseed=0</code>, EXTINCT day 23, 47s)</summary>

```text
seed 404 learning on shelter 1 reseed=0 | pop_end 0 births 870 reseeds 0
  third   pop  cdays  cracked smashed knocked throws drops /100cd | hold% | cold_d thirst_d burn_d felt  shelter base ratio(n) | trees died sprout nutHard learned plast | fires burnt cooked nearfire gutTree food/cm | lfire sfire sparks torch cold/all-nearfire fruitcal ftrees
  1     103.8   5191       3      4     81    538   3635  0.13/1.56/70.03 |  9.1 |     1     15      6  -0.13  0.064 0.059  1.07(49) |  35    4    5  0.75  8.57  0.99 |  48.5   1853     25 0.002     2 10.98 |    2    0   104  0.00 0.003/0.004  30.2  21
  2      77.1   3855       2      2     77    515    695  0.10/2.00/18.03 |  8.1 |     7     97      0  -0.09  0.077 0.058  1.32(44) |  46    0   11  0.73 10.05  0.97 |   0.1      2      1 0.001     8 14.76 |    0    1    71  0.00 0.000/0.000  30.2  29
  3      17.9    893       0      1     30    148     75  0.11/3.36/8.40 |  3.9 |    31      4     11  -0.35  0.060 0.061  0.99(59) |  49    8   11  0.75  6.34  0.83 | 142.4   4885      5 0.058     3 14.85 |    3    0     7  0.00 0.000/0.000  30.1  29
  survival: EXTINCT day 23 | min pop 0 (day 22.5) | young: mean 29.0, deaths 429 of 1250 (34%), touching kin 11%, nursed 1121 energy | young species mean 0.8
  calls:  third  call%  nearW%  pitch nearW  tone nearW  wolvesHear%  muffled shelt/open (shelt n)
          1     49.22  59.29    0.53  0.51   0.30  0.13   85.12         0.42/ 0.10 (12)
          2     70.92  66.58    0.60  0.51   0.10  0.11   70.29         0.54/ 0.13 (6)
          3     88.76  87.14    0.56  0.55   0.12  0.07   43.66         0.39/ 0.09 (3)
  wear:   third  winter%  summer%  pelts fibre branches piled  pelts/day  cold_deaths
          1       4.38     1.02     0.4  30.9     89.3   8.6        0.0            1
          2       2.74     3.89     1.1  37.2    121.4   9.6        0.1            7
          3       0.17     0.59     6.7  38.5    150.3   8.4        0.7           31
  places: third  home%  nearHome%  danger%  watch_s/day  deathAge
          1      76.2      69.5      3.0        3.48      1.31
          2      98.3      44.9      9.4        8.65      1.46
          3      91.7      33.2     29.8        5.46      1.48
  stage1: assay 0.0 pellets/min (eating 0%) | thirst deaths 9.3% of 1250 | links mean 0.0 max 0, hidden flat 0% of 0 | species>=5: 0 | wolves now 1, kills 107, edge arrivals 2, belly 0.20, near den 78%
  brains: day 22.4 | hidden 1.0 | fov 2.37 rad | neuron memory 0.03 s, slow 0% | learned 3.19 plast 0.95
```

</details>
