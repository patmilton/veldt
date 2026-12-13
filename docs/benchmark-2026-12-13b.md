# Benchmark: learning, fire and scarcer food (night of Dec 13, 2026)

Save format v14. Four fresh worlds (seeds 101, 202, 303, 404), 60 days each,
split into thirds of 20 days. Every number below is an average over the four
worlds unless a range is given. Population is chaotic, so differences smaller
than the seed-to-seed spread are noise.

Rerun with, for example:

```bash
for s in 101 202 303 404; do for l in on off; do
  ./build/veldt_bench 60 $s $l fire=1
  ./build/veldt_bench 60 $s $l fire=0
  ./build/veldt_bench 60 $s $l food_rate_end=16
done; done
```

## 1. Does lifetime learning hurt? No, the earlier result was noise

The first benchmark (3 seeds) had learning-off worlds cracking 2–5× more nuts.
Tonight's checks say that was luck of the seeds, not a real cost of learning.

| | learning on | learning off |
|---|---|---|
| mean population, fire off | 68 | 56 |
| mean population, fire on | 57 | 50 |
| nuts cracked /100 creature-days, last third, fire off | 30 | 21 |
| same, fire on | 27 | 8 |
| same, scarce food | 30 | 31 |
| refills (random newcomers), fire on | 531 | 940 |

- Across seeds the cracking rate ranges from 2 to 56 in either condition: the world, not the learning switch, decides most of it.
- **Branch test** (6 seeds): evolve 40 days, copy the world, then run 8 more days with learning on and with it off. Switching learning on or off in the same population changed cracking by −30 to +15 per 100 creature-days (median about +1). Populations that had evolved with learning cracked about as much as those without (29 vs 25), not less.
- **One thing does hurt:** lasting, smoothly drifting exploration noise (tried as `learn_explore_tau=1`) cut cracking roughly in half and let learned weights grow 5× larger. It stays off by default (`learn_explore_tau=0`, the old per-tick noise). The option remains in `config.hpp` for experiments.
- Verdict: learning is kept on by default. It does not measurably hurt and slightly raises population.

## 2. Fire

Fire on vs off, learning on (learning off in brackets):

- **Fires happen as weather, mostly.** Per 60 days: 9 (14) fires started by lightning and 5.5 (2.8) by creature sparks, out of 208 (170) sparks struck. Fires are summer and drought events and die out in winter.
- **Fire is a real hazard:** 116 (109) creatures burned to death per 60 days, about a quarter as many as froze. Mean population drops from 68 to 57 (56 to 50), and the world needs more refills.
- **Cooking happens by accident:** 1,156 (1,119) cooked meals per 60 days, mostly grazer meat and fruit that lay near a fire.
- **No fire use yet.** Torches (creatures carrying a burning branch) are near zero. Cold creatures are not more often near a fire than everyone else (shares 0–0.15 vs 0–0.13, no pattern). Spark fires are accidents of stone throwing, not a habit. All of this is expected so early: it is the raw material evolution would need, not the result.

## 3. Scarcer food (`food_rate_end` 22 → 16)

- Mean population falls to 39–41 and refills jump to 1,200–1,500 per 60 days: the population keeps hitting the floor and random newcomers swamp evolution. Too harsh as a default.
- Nut cracking in the last third is high (30 per 100 creature-days, with and without learning): scarcity pushes tool use, as hoped.
- See section 5 for a milder setting.

## 4. Seeds carried by creatures, and a bug it uncovered

- Creatures do swallow fruit seeds and drop them elsewhere, but only 3–7 trees per 60 days grew from them, and fruit-tree numbers fell from 10 to 2–7 in every world, with or without fire.
- Cause: all trees shared one cap (`max_trees` 40), and nut trees sprouting from uneaten nuts filled it by mid-run, leaving no room for fruit trees at all. Fruit food value could not evolve with so few trees.
- Fix: seeds that pass through a gut now only compete with other fruit trees (`max_fruit_trees` 24) and need open ground (no tree within 6 units).

## 5. After the fix: choosing the new defaults

Same four seeds, 60 days, learning and fire on, with the tree fix in.

| setting | mean pop | refills | trees grown from carried seeds | fruit trees at the end | cracked /100cd, last third | burned |
|---|---|---|---|---|---|---|
| old food (22), sprout 0.12 | 55 | 524 | 6 | 5 | 27 | 116 |
| food 19 | 51 | 892 | 6 | 5 | 19 | 98 |
| sprout 0.3 | 61 | 344 | 21 | 16 | 15 | 134 |
| **food 19 + sprout 0.3 (new default)** | 50 | 746 | 20 | 18 | 20 | 110 |

- A carried seed now sprouts with chance 0.3 (was 0.12) on ideal ground. That alone triples the trees grown from carried seeds and keeps fruit trees from dying out.
- New worlds get `food_rate_end` 19 (was 22): about 10% fewer creatures, more pressure. Saved worlds keep the value they were made with (Patrick's world stays at 22); change it in `config.hpp` for a harsher world.
- Fruit food value has not moved yet (about 30 in every run). Trees live about 50 days, so 60 days is under two tree generations. Plant evolution needs runs of several hundred days to show.

## What to watch next

- Long runs (300+ days) for fruit calories and tree hardiness drifting under use, now that fruit trees survive.
- Whether cold creatures start to gather at fires in winter (the *cold ones by a fire* line on the *Fire & plants* chart), and whether torches persist.
- Nut cracking is high under scarcity: a steeper shell-hardness rule could now let shells evolve.
