# Benchmark: Milestone 2.2 (save v16), fresh worlds without refills

`veldt_bench 60 SEED on|off reseed=0`, seeds 101/202/303/404, run once each (no tuning).
Defaults of commit "Milestone 2.2": leaky neurons, TD value learning, kMaxHidden 40, fov gene, bite_cost 0.30.

| Seed | learning on | learning off |
|---|---|---|
| 101 | extinct day 7 (56 births) | extinct day 6 (19 births) |
| 202 | extinct day 16 (849 births) | extinct day 36 (2,281 births) |
| 303 | extinct day 37 (1,299 births) | extinct day 49 (1,823 births) |
| 404 | extinct day 20 (744 births) | extinct day 15 (232 births) |

Last sample before extinction (genes):

| Seed / learning | hidden | fov (rad) | neuron memory (s) | slow share | learned |
|---|---|---|---|---|---|
| 101 on | 8 | 2.71 | 1.8 | 38% | 0.13 |
| 101 off | 8 | 2.43 | 5.5 | 50% | 0 |
| 202 on | 8 | 2.34 | 1.7 | 38% | 0.34 |
| 202 off | 7 | 3.81 | 4.6 | 57% | 0 |
| 303 on | 8 | 2.87 | 2.6 | 38% | 0.65 |
| 303 off | 8 | 2.52 | 1.7 | 38% | 0 |
| 404 on | 7 | 2.94 | 3.9 | 43% | 0.22 |
| 404 off | 9 | 2.86 | 5.1 | 56% | 0 |

## Reading

- 0 of 8 worlds reach day 60. Mean extinction day: learning on 20, off 26.5 (chaotic, 4 seeds: not a clear learning effect).
  Milestone 2.1 (v15, learning on) died on days 45/29/28/8, so fresh founding got worse on average, despite bite_cost 0.30.
- Likely suspects (untested): random founders now have about half their neurons slow (log-spread time constants), which
  makes the initial random behaviour sluggish; and the TD error starts from a zero value guess, so early learning
  signals are bigger than the old running-average baseline.
- The sight cone tends to widen (2.3–3.8 rad from 2.4) in most runs, and slow neurons are kept (38–57%) rather than lost.
- Patrick's long-running v14 world (`out/world.veldt`, day 124.6, 90 creatures) loads as v16 and runs (read-only check on a copy).
