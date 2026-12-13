# Benchmark: Milestone 2.3 (save v17), fresh worlds without refills

`veldt_bench 60 SEED on reseed=0`, seeds 101/202/303/404, learning on, run once each (no tuning).
Defaults of commit "Milestone 2.3": call pitch and wolf hearing, value guess ignoring noise with weight fade,
mostly-fast founder neurons (~80% instant).

| Seed | v15 (2.1) | v16 (2.2) | v17 (2.3) |
|---|---|---|---|
| 101 | extinct day 45 | extinct day 7 | extinct day 15 (778 births) |
| 202 | extinct day 29 | extinct day 16 | extinct day 13 (802 births) |
| 303 | extinct day 28 | extinct day 37 | extinct day 42 (1,667 births) |
| 404 | extinct day 8 | extinct day 20 | extinct day 16 (1,191 births) |
| mean | 27.5 | 20 | 21.5 |

Last sample before extinction: hidden 7–9, slow-neuron share 12–14% (33% on seed 404), sight cone 1.3–3.0 rad.

## Reading

- 0 of 4 reach day 60. The two 2.2 fixes did not measurably help fresh-world survival: mean extinction day 21.5
  vs 20 for v16 (within seed noise). Slow founders and value-noise flicker were not the main founding killers.
- Population peaks in the first third (81–119) and falls through the second, as in v15 and v16: the founding food
  fading out, with thirst and cold deaths rising in the first winters (e.g. seed 303: 160+ thirst deaths per third).
- Untried next checks (from HANDOFF): a gentler winter ramp, a longer `curriculum_days` now that food has its
  own clock, lower `juvenile_cold`, or `bite_cost` lower for good.
- Patrick's long-running v14 world (`out/world.veldt`, day 124.6) and backup (`out/world-before-day-258.veldt`)
  load as v17 and run (read-only check on copies).
