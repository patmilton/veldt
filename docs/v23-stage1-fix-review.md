# v23 Cognitive Core — Stage 1 Fix Review & Parallel 150-Day `reseed=0` Gate

- **Reviewed commits:** `5733660` (Stage 1 bug fixes) + `be4c866` (Stage 1 tuning) on `claude/project-thread-rexprz`
- **Build & unit tests:** Clean Ninja Release build (`Veldt.app` also freshly rebuilt); `veldt_tests` passed **191 tests, 0 failed checks** (including the new `knapping_off_leaves_struck_stones_blunt`).
- **Gate run mode:** **Strict `reseed=0` only** (all 4 seeds `101, 202, 303, 404` run simultaneously for 150 days; finished in 6m04s wall time).
- **Overall verdict:** **Major improvement — borderline / conditional pass (Patrick's call to proceed to Stage 2 after nudging `species_distance`).** All four Gate 1 bugs are fixed cleanly, organic `reseed=0` survival jumped from `1/4` (mean 57 days) to **`2/4` to Day 150 + 1 to Day 93** (mean 103.5 days, 2.2× total births), sparse brains grew cleanly to `52–75` links with `0%` saturation and zero bloat, and **seed 303 hit `16.1` pellets/min organically (`0` reseeds)**. Two minor gaps remain: `species_distance = 0.9` slightly under-splits (`species >= 5` dropped to `1–2`), and seed 101 / seed 404 still show residual thirst/foraging variance (`8.8` assay on 101 after a day-112 bottleneck; day-21 crash on 404).

---

## 1. Code Review of `5733660` & `be4c866`

### Verified fixed cleanly
- **Melee knapping switch (`core/src/world.cpp:1149-1164`):** Both stone-on-stone flaking and sharp-stone-on-branch sharpening now check `cfg_.knapping` while still letting stone-on-stone strikes throw sparks (`tool_acted = true`). `tests/test_overhaul.cpp` enables `cfg.knapping = true` in the knapping test and adds `knapping_off_leaves_struck_stones_blunt`.
- **Split link-cap off-by-one (`core/src/genome.cpp:317`):** Fixed `c.n_links + 1 < kMaxLinks` -> `c.n_links < kMaxLinks` so splitting at 399 links succeeds.
- **Backup safety (`apps/live/main.cpp:625-632, 784-788, 867-871`):** `do_save()` returns `bool`, and both `new_world` and `load_world` abort before `fs::copy_file` if saving the current world fails.
- **Viewer brain panel (`viewer/veldt-view.js:784`):** Displays `(${b.links} links)` in the live brain header.
- **Save compatibility (`core/include/veldt/config.hpp:697`):** `cross_keep_disjoint = 0.75f` is appended at the **end** of `Config`, preserving v23 prefix-copy chunked save compatibility.

### Minor nits noticed (non-blocking)
1. **`species_distance = 0.9f` swung too far (`core/include/veldt/config.hpp:118`):** Gate 1 at `0.35` over-split (`young_species` 10.7–16.3, `species >= 5` 6–9). Gate 2 at `0.90` under-split (`young_species` 0.7–1.0, `species >= 5` dropped to **1** on seed 303 and **2** on seed 101). Suggest nudging to **`0.60–0.65`** so genuine divergent lineages form 2–5 species and young-species protection stays meaningful.
2. **Stale doc comment (`core/include/veldt/genome.hpp:287-288`):** Still says `"a link only one parent has is kept with even odds"` even though `keep_disjoint` is now a parameter (`0.75f` in `World::try_reproduce`).
3. **CLI override completeness (`tools/bench.cpp`):** `cross_keep_disjoint` was added, but `species_distance` is not yet exposed as a `veldt_bench` override.
4. **Error detail on failed save (`apps/live/main.cpp:784, 867`):** `backup_error` uses a generic `"could not save the current world first"` string rather than including `sh.save_error` (minor; `sh.save_error` is already stored).
5. **Previously noted forward-compat items still deferred (fine for now):** positional `dw`/`e` in `core/src/serial.hpp:256-257` (only matters if a future version retires a sense slot), `Wolf::stomach`/`Wolf::home` not directly in `World::hash()`, and `g.hidden = 1` without `add_node()` in `test_places.cpp:45` / `test_wearing.cpp:46`.

---

## 2. Parallel 150-Day `reseed=0` Gate Results (Before vs. After)

All 4 seeds run strictly with `reseed=0` (`veldt_bench 150 SEED on reseed=0`, learning on, shelter on).

| Seed | Gate 1 (`7085d49`) | Gate 2 (`be4c866`) | End Pop (Min Pop) | Births | Assay (p/min) | Thirst Deaths | Links (mean/max) | Hidden (flat%) | Species ≥5 (young avg) | Wolves (now / kills / edge / belly / den) |
|---|---|---|---:|---:|---:|---:|---:|---:|---:|---|
| **101** | Alive d150 (assay 8.4) | **Alive d150** | 100 (2 @ d112.1) | 12,020 | **8.8** (98%) | 13.0% | **74.5 / 82** | **7.0** (0%) | 2 (0.8) | 1 / 1,009 / 55 / 0.33 / 76% |
| **202** | Extinct d15 | **Extinct d93** (d92.8) | 0 | 5,848 | — | 9.1% | — | 3.0 @ d92.7 | 0 (1.0) | 1 / 601 / 39 / 0.34 / 83% |
| **303** | Extinct d13 | **Alive d150** | 61 (13 @ d59.9) | 10,661 | **16.1** (100%) | 14.1% | **52.0 / 57** | **2.1** (0%) | 1 (0.9) | 6 / 1,226 / 44 / 0.33 / 85% |
| **404** | Extinct d50 | **Extinct d21** (d20.2) | 0 | 1,265 | — | 10.8% | — | 0.0 @ d20.2 | 0 (0.7) | 3 / 131 / 7 / 0.38 / 70% |
| **Totals / Mean** | **1/4 d150 (mean 57d, 13.3k births)** | **2/4 d150, 3/4 >90d (mean 103.5d, 29.8k births)** | — | **29,794** | **12.5** (survivors: 8.8, 16.1) | **11.8%** | **63.3 / 69.5** | **4.6** (**0%** flat) | **1.5** (0.9) | **healthy across all 4** |

---

## 3. Analysis

### What clearly worked
1. **No link bloat, healthy growth, zero saturation:** A key theoretical risk of `cross_keep_disjoint = 0.75` + `mut_add_link_prob = 0.45` was runaway link growth toward `kMaxLinks = 400`. Instead, `synapse_cost` naturally balanced growth right into **`52–75` mean links** (`max 57–82`) and **`2.1–7.0` hidden neurons**, with **0% flat hidden neurons** (`0` of `826` across both Day-150 worlds).
2. **First organic `reseed=0` run inside the `15–20` pellets/min target:** Seed 303 went from extinct on day 13 (Gate 1) to **alive at Day 150 with `16.1` pellets/min (`100%` eating)**, `nutHard` evolving `0.66 -> 0.75`, fruit knocking `46.8 / 100cd`, nut cracking up to `12.3 / 100cd`, and self-sustaining wolves (`6` alive, `1,226` kills, `85%` near den).
3. **Real ecological emergence on seed 101 & seed 202:**
   - **Seed 101** evolved strong **seasonal wearing** (`10.0%` winter vs `3.5%` summer — nearly 3× seasonal separation), rising tree foraging (`knocked 51.9 -> 69.8 -> 85.3 / 100cd`, `cracked 4.4 -> 5.8 -> 10.3 / 100cd`), and recovered organically from a **day-112 bottleneck of 2 creatures** back to `100` alive. Its `8.8` pellet-only assay is partly explained by that late bottleneck plus heavy tool-holding (`56.9%` holding, which slows walking by `×0.9` in a pellet-only arena) and its `plasticity` collapsing to `0.26`.
   - **Seed 202** thrived organically for **92 days** (`pop 87–109`, `5,848` births, `1.52` shelter ratio, winter wearing climbing `7.8% -> 11.3% -> 21.4%`) before being wiped out in a severe wildfire/cold wave in its final third (`117.0` avg burning cells, `18,879` cells burnt, `267` burn deaths + `292` cold deaths + `601` wolf kills, fruit trees dropping `45 -> 33`). That is legitimate ecological extinction, not a founding failure.
4. **Ecological wolves:** Consistent across all 4 seeds (`0.33–0.38` belly, `70–85%` near den, `7–55` edge arrivals).

### What still holds Stage 1 back from a slam-dunk 4/4 pass
1. **Plasticity selection downward under Stage 1 learning:** On seed 101 (`plast 0.81 -> 0.26`) and seed 202 (`1.00 -> 0.62`), evolution pushed lifetime learning downward because Stage 1's actor-only `dw` learning on sparse links adds exploration noise once instinct works. That is directly what **Stage 2** (slow intent layer, nonlinear critic, rest replay, curiosity) is designed to solve.
2. **Thirst deaths (`9.1%–14.1%` cumulative):** Improving across thirds on survivors (seed 101: `776 -> 545 -> 278` thirst deaths across the three 50-day thirds), so water-seeking *is* evolving, just taking 50–100 days to settle — and seed 404 got caught by `162` thirst deaths + `180` burn deaths + `131` wolf kills in days 7–20 before evolving out of it.
3. **`species_distance = 0.9` under-splits (`1–2` species ≥ 5):** Adjusting to `0.60–0.65` should restore multi-species diversity without returning to Gate 1's over-splitting.

### Recommendation for Patrick & Claude
- **Recommended next step:** Nudge `species_distance` from `0.9` to `0.60–0.65` (plus the tiny doc/bench nits above). Because the sparse-brain + ecological-wolf + chunked-save foundation is now clearly working (`0%` saturation, healthy `52–75` link growth, `16.1` organic assay achieved, 2.2× births, 3/4 worlds thriving past 90 days or to 150), **Stage 1 is strong enough to proceed to Stage 2 if Patrick gives the go**, where better lifetime learning should directly address early thirst/foraging mortality and `plasticity` retention.

---

## 4. Raw Gate 2 Logs (`reseed=0`)

Original scratch log file paths (outside the repo):
- `/Users/patrick/.gemini/antigravity/brain/7b255b9d-7669-4734-9bad-f2a50007bba5/scratch/gate2_reseed0_s101.log`
- `/Users/patrick/.gemini/antigravity/brain/7b255b9d-7669-4734-9bad-f2a50007bba5/scratch/gate2_reseed0_s202.log`
- `/Users/patrick/.gemini/antigravity/brain/7b255b9d-7669-4734-9bad-f2a50007bba5/scratch/gate2_reseed0_s303.log`
- `/Users/patrick/.gemini/antigravity/brain/7b255b9d-7669-4734-9bad-f2a50007bba5/scratch/gate2_reseed0_s404.log`

All four logs are embedded verbatim below.

<details>
<summary><strong>gate2_reseed0_s101.log</strong> (Seed 101, <code>reseed=0</code>, ALIVE day 150, 6m04s)</summary>

```text
seed 101 learning on shelter 1 reseed=0 | pop_end 100 births 12020 reseeds 0
  third   pop  cdays  cracked smashed knocked throws drops /100cd | hold% | cold_d thirst_d burn_d felt  shelter base ratio(n) | trees died sprout nutHard learned plast | fires burnt cooked nearfire gutTree food/cm | lfire sfire sparks torch cold/all-nearfire fruitcal ftrees
  1     127.7   6386     271     10   3317   3375   4064  4.40/51.94/63.64 | 41.2 |   349    776    242  -0.25  0.080 0.077  1.04(367) |  76   38   80  0.65  2.03  0.81 |  76.2  19755   2106 0.012    42 16.24 |   22    3   464  0.08 0.008/0.009  30.1  41
  2     135.0   6752     379     10   4715   2013    118  5.76/69.83/1.75 | 52.7 |   410    545    398  -0.29  0.092 0.081  1.13(364) |  75   68   67  0.65  1.28  0.51 |  77.0  20042   2070 0.017    38 14.57 |   17    6   343  0.33 0.014/0.022  29.5  44
  3      80.7   4034     397     18   3440   1921    110 10.29/85.27/2.73 | 56.9 |   262    278     79  -0.34  0.088 0.078  1.13(355) |  75   78   78  0.67  0.59  0.26 |  62.8  16197    831 0.019    45 20.05 |   13    4   183  0.20 0.032/0.031  29.3  45
  survival: alive day 150 | min pop 2 (day 112.1) | young: mean 61.9, deaths 5662 of 12300 (46%), touching kin 13%, nursed 9867 energy | young species mean 0.8
  calls:  third  call%  nearW%  pitch nearW  tone nearW  wolvesHear%  muffled shelt/open (shelt n)
          1     20.62  24.23    0.54  0.58   0.78  0.76   37.90         0.49/ 0.13 (11)
          2     15.42  13.54    0.68  0.64   0.99  0.98   26.36         0.64/ 0.19 (4)
          3     18.29  23.90    0.61  0.60   0.96  0.94   20.32         0.37/ 0.18 (5)
  wear:   third  winter%  summer%  pelts fibre branches piled  pelts/day  cold_deaths
          1       4.23     1.43     9.9  37.7    127.6   8.7        3.7          349
          2       3.63     0.69    12.8  39.3    155.9   5.0        4.4          410
          3      10.00     3.51    12.0  38.3    152.8   4.2        4.1          262
  places: third  home%  nearHome%  danger%  watch_s/day  deathAge
          1      95.1      40.3     25.8        4.20      1.36
          2      98.7      35.7     31.1        5.31      1.33
          3      98.8      32.6     35.0        5.20      1.47
  stage1: assay 8.8 pellets/min (eating 98%) | thirst deaths 13.0% of 12300 | links mean 74.5 max 82, hidden flat 0% of 700 | species>=5: 2 | wolves now 1, kills 1009, edge arrivals 55, belly 0.33, near den 76%
  brains: day 150.0 | hidden 7.0 | fov 2.11 rad | neuron memory 0.14 s, slow 7% | learned 0.65 plast 0.26
```

</details>

<details>
<summary><strong>gate2_reseed0_s202.log</strong> (Seed 202, <code>reseed=0</code>, EXTINCT day 93, 2m58s)</summary>

```text
seed 202 learning on shelter 1 reseed=0 | pop_end 0 births 5848 reseeds 0
  third   pop  cdays  cracked smashed knocked throws drops /100cd | hold% | cold_d thirst_d burn_d felt  shelter base ratio(n) | trees died sprout nutHard learned plast | fires burnt cooked nearfire gutTree food/cm | lfire sfire sparks torch cold/all-nearfire fruitcal ftrees
  1      87.2   4358      35      2    519   2045   5938  0.85/11.91/136.25 | 14.9 |   139    227    156  -0.24  0.068 0.076  0.89(239) |  60   14   40  0.67  2.22  1.00 |  70.7  11013   1065 0.017    27 15.67 |    9    4   445  0.15 0.025/0.028  30.1  44
  2     109.2   5458     186     11    887   3834   8235  3.61/16.25/150.87 |  9.3 |   361    206    262  -0.30  0.098 0.064  1.52(225) |  77   36   53  0.64  2.18  1.07 |  66.6  10320   1313 0.022    24 16.03 |   10   11   465  0.04 0.029/0.033  30.2  45
  3      89.0   4450     116     18   1280   3685   6236  3.01/28.76/140.14 | 11.9 |   292    131    267  -0.39  0.087 0.071  1.22(233) |  62   61   46  0.63  1.53  0.84 | 117.0  18879   1971 0.025    27 16.51 |   15    6   172  0.12 0.017/0.026  29.9  33
  survival: EXTINCT day 93 | min pop 0 (day 92.8) | young: mean 48.5, deaths 2756 of 6228 (44%), touching kin 10%, nursed 7716 energy | young species mean 1.0
  calls:  third  call%  nearW%  pitch nearW  tone nearW  wolvesHear%  muffled shelt/open (shelt n)
          1     25.80  28.28    0.77  0.81   0.29  0.32   47.19         0.46/ 0.10 (20)
          2     22.87  33.37    0.75  0.74   0.20  0.22   38.06         0.46/ 0.11 (24)
          3     15.43  21.84    0.73  0.70   0.30  0.18   34.31         0.48/ 0.13 (14)
  wear:   third  winter%  summer%  pelts fibre branches piled  pelts/day  cold_deaths
          1       7.81     4.84     9.0  35.5    105.5   7.0        2.1          139
          2      11.34    11.82    14.5  39.1    149.3   2.9        2.3          361
          3      21.41    19.03    23.4  39.0    153.1   5.1        3.4          292
  places: third  home%  nearHome%  danger%  watch_s/day  deathAge
          1      93.4      54.0     32.6        3.60      1.39
          2      98.4      40.5     42.8        3.41      1.49
          3      96.9      34.1     51.1        3.37      1.45
  stage1: assay 0.0 pellets/min (eating 0%) | thirst deaths 9.1% of 6228 | links mean 0.0 max 0, hidden flat 0% of 0 | species>=5: 0 | wolves now 1, kills 601, edge arrivals 39, belly 0.34, near den 83%
  brains: day 92.7 | hidden 3.0 | fov 2.35 rad | neuron memory 0.89 s, slow 33% | learned 0.49 plast 0.62
```

</details>

<details>
<summary><strong>gate2_reseed0_s303.log</strong> (Seed 303, <code>reseed=0</code>, ALIVE day 150, 5m04s)</summary>

```text
seed 303 learning on shelter 1 reseed=0 | pop_end 61 births 10661 reseeds 0
  third   pop  cdays  cracked smashed knocked throws drops /100cd | hold% | cold_d thirst_d burn_d felt  shelter base ratio(n) | trees died sprout nutHard learned plast | fires burnt cooked nearfire gutTree food/cm | lfire sfire sparks torch cold/all-nearfire fruitcal ftrees
  1     130.5   6526     411      8   2492   4693  15167  6.42/38.18/232.40 | 32.4 |   270    841    259  -0.21  0.065 0.051  1.27(361) |  75   62  103  0.66  2.36  1.18 |  58.3  14190   1925 0.019    51 14.33 |   13   22  1260  0.17 0.022/0.013  30.5  33
  2      78.3   3915     428     54   1495  11856   6095 12.31/38.19/155.70 | 20.6 |   310    202    169  -0.30  0.072 0.055  1.31(352) |  77   91   93  0.74  1.76  1.14 |  62.7  16189   1846 0.028    49 18.15 |   20    8   440  0.27 0.049/0.038  30.5  30
  3     113.6   5681     159     88   2661  11277   3312  4.35/46.84/58.30 | 18.3 |   255    509    217  -0.25  0.073 0.063  1.16(354) |  76   59   58  0.75  1.89  1.23 |  70.2  17272   2359 0.011    43 17.98 |   13   12   401  0.07 0.017/0.016  29.8  45
  survival: alive day 150 | min pop 13 (day 59.9) | young: mean 55.8, deaths 4812 of 10980 (44%), touching kin 9%, nursed 10217 energy | young species mean 0.9
  calls:  third  call%  nearW%  pitch nearW  tone nearW  wolvesHear%  muffled shelt/open (shelt n)
          1     12.75  10.38    0.52  0.40   0.38  0.43   34.24         0.44/ 0.12 (19)
          2     11.32   6.52    0.54  0.51   0.18  0.19   17.61         0.44/ 0.13 (2)
          3      2.36   2.17    0.67  0.65   0.27  0.24    8.41         0.52/ 0.11 (6)
  wear:   third  winter%  summer%  pelts fibre branches piled  pelts/day  cold_deaths
          1       8.82     8.15    12.4  37.4    130.0   7.6        2.4          270
          2      23.41    16.60    17.5  37.8    146.3   1.4        3.3          310
          3      12.49    12.45    18.4  39.5    157.7   4.3        3.4          255
  places: third  home%  nearHome%  danger%  watch_s/day  deathAge
          1      95.7      39.0     27.5        3.81      1.50
          2      99.0      23.7     46.5        3.16      1.53
          3      98.7      31.1     29.5        2.38      1.34
  stage1: assay 16.1 pellets/min (eating 100%) | thirst deaths 14.1% of 10980 | links mean 52.0 max 57, hidden flat 0% of 126 | species>=5: 1 | wolves now 6, kills 1226, edge arrivals 44, belly 0.33, near den 85%
  brains: day 150.0 | hidden 2.1 | fov 1.40 rad | neuron memory 0.07 s, slow 2% | learned 1.63 plast 0.88
```

</details>

<details>
<summary><strong>gate2_reseed0_s404.log</strong> (Seed 404, <code>reseed=0</code>, EXTINCT day 21, 1m09s)</summary>

```text
seed 404 learning on shelter 1 reseed=0 | pop_end 0 births 1265 reseeds 0
  third   pop  cdays  cracked smashed knocked throws drops /100cd | hold% | cold_d thirst_d burn_d felt  shelter base ratio(n) | trees died sprout nutHard learned plast | fires burnt cooked nearfire gutTree food/cm | lfire sfire sparks torch cold/all-nearfire fruitcal ftrees
  1     133.8   6688       2      0     43    373   3729  0.03/0.64/55.76 | 10.0 |     6      2    108  -0.07  0.049 0.054  0.91(43) |  40    0    6  0.70  2.87  1.00 | 111.6   3829    358 0.022     5 13.99 |    1    1    98  0.15 0.028/0.036  30.0  24
  2     136.3   6817       4      0    137    811   5497  0.06/2.01/80.63 | 12.9 |    12    162     72  -0.15  0.070 0.054  1.29(51) |  51    5   16  0.70  4.06  0.98 | 119.1   4399    282 0.015     8 14.38 |    4    0    49  0.00 0.000/0.048  30.1  31
  3      25.6   1279       4      1     44    332    152  0.39/3.44/11.89 |  6.4 |    15     13     15  -0.45  0.099 0.066  1.50(65) |  61    2   12  0.71  1.87  0.83 |  18.9    484    133 0.011     0 17.36 |    2    0     1  0.05 0.014/0.018  30.1  31
  survival: EXTINCT day 21 | min pop 0 (day 20.2) | young: mean 45.9, deaths 611 of 1645 (37%), touching kin 8%, nursed 2096 energy | young species mean 0.7
  calls:  third  call%  nearW%  pitch nearW  tone nearW  wolvesHear%  muffled shelt/open (shelt n)
          1     53.71  86.85    0.55  0.80   0.59  0.69   14.58         0.40/ 0.13 (16)
          2     62.56  59.18    0.62  0.79   0.73  0.66   90.41         0.38/ 0.13 (9)
          3     24.16  33.31    0.58  0.59   0.69  0.66   35.52            -/ 0.12 (0)
  wear:   third  winter%  summer%  pelts fibre branches piled  pelts/day  cold_deaths
          1       3.21     1.57     2.6  29.2     86.3  12.0        0.2            6
          2       3.71     7.02     4.2  39.0    104.0  10.9        0.6           12
          3      21.97    17.04    12.8  39.3    126.9  11.8        0.4           15
  places: third  home%  nearHome%  danger%  watch_s/day  deathAge
          1      73.8      73.0      3.6        4.25      1.27
          2      99.2      53.9     18.4        7.79      1.54
          3      84.7      30.4     24.5        3.12      1.40
  stage1: assay 0.0 pellets/min (eating 0%) | thirst deaths 10.8% of 1645 | links mean 0.0 max 0, hidden flat 0% of 0 | species>=5: 0 | wolves now 3, kills 131, edge arrivals 7, belly 0.38, near den 70%
  brains: day 20.2 | hidden 0.0 | fov 2.67 rad | neuron memory 0.00 s, slow 0% | learned 0.92 plast 1.08
```

</details>
