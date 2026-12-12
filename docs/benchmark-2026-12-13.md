# Benchmark: shelter, social senses, learning on vs off (Dec 13, 2026)

Three fresh worlds (seeds 101, 202, 303), 60 days each, default settings
(save format v13: shelter and social senses on, refilling on), once with
lifetime learning on and once off. Each run is split into thirds of 20 days;
a behaviour that climbs from the first third to the last is spreading
(evolving or learned), one that stays flat or fades is accidental.

Rerun with:

```bash
for s in 101 202 303; do for l in on off; do ./build/veldt_bench 60 $s $l; done; done
```

## Findings

- **Population: no clear winner.** Mean population over 60 days, learning on vs off: 91 vs 44 (seed 101), 58 vs 85 (202), 43 vs 56 (303). Averages 64 vs 62. Refills (random newcomers when numbers fall to the floor) swing the same way, run by run. Three seeds is too few to call it.
- **Tool use is genuinely spreading, and by evolution, not learning.** Nuts cracked with a held tool rose from the first third to the last in all 6 runs. In the last third, worlds without learning cracked more: 70, 20 and 29 per 100 creature-days, against 15, 8 and 14 with learning. Lifetime learning's random exploration seems to get in the way of a held grip.
- **Knocking fruit down is accidental.** It is highest in the first third (random young brains flailing) and fades to almost nothing in 5 of 6 runs.
- **Setting things down is mostly accidental.** 2 to 9 per creature per day: creatures flick grab on and off and drop whatever they hold. No piles have been seen forming yet.
- **Shelter: a little better than chance, not yet purposeful.** In 14 of 18 thirds, creatures feeling the cold were more sheltered than fixed scattered spots (ratio 0.9 to 2.3). Without learning the last-third ratio was 1.6, 1.6, 1.1; with learning 1.2, 1.1, 0.9. Much of this is likely trees near food and water breaking the wind, not creatures seeking shelter.
- **Cold now matters.** 70 to 240 creatures froze per 20 days, as many as or more than died of thirst. Winter nights are a real pressure, so shelter-seeking has something to gain.
- **Nut trees are not evolving in one direction yet.** Shell hardness drifted to 0.63–0.93 depending on the world, with no common trend: a held stone cracks any shell, so hardness is barely selected.

## What it suggests next

- Learning: try a lower exploration noise (`learn_explore`) or switch exploration off for the grab output, then rerun this benchmark.
- Nut evolution: make cracking depend on force against hardness more steeply (a stone cracks soft shells easily, hard ones only sometimes), so hard shells survive more often and can spread.
- Shelter: run the same benchmark with `shelter` off as a control; if creatures in shelter-on worlds end up more sheltered than in shelter-off worlds, seeking is emerging.

## Raw output

```
seed 101 learning on shelter 1 | pop_end 117 births 5609 reseeds 50
  third   pop  cdays  cracked smashed knocked throws drops /100cd | cold_d thirst_d felt  shelter base ratio(coldsamples) | trees died sprout nutHard learned plast
  1      51.0   1019      16      2     47    497   4991  1.77/4.61/489.59 |   148     78  -0.20  0.096 0.074  1.30(138) |  20    0    2  0.72  0.38  1.01
  2     102.3   2046     139     14      0   1806   3925  7.48/0.00/191.81 |   157    228  -0.21  0.092 0.095  0.97(139) |  40    8   28  0.64  0.29  0.63
  3     121.2   2424     359      8     11   3224   5765 15.14/0.45/237.81 |   182    358  -0.20  0.119 0.100  1.19(140) |  40    9    9  0.63  0.41  0.87
seed 101 learning off shelter 1 | pop_end 37 births 1958 reseeds 676
  third   pop  cdays  cracked smashed knocked throws drops /100cd | cold_d thirst_d felt  shelter base ratio(coldsamples) | trees died sprout nutHard learned plast
  1      45.3    905     117      0     95    501   2987 12.92/10.49/329.93 |   134      8  -0.24  0.092 0.080  1.14(144) |  29    0   11  0.71  0.00  0.82
  2      50.0    999     248      3     76    487   3893 25.12/7.61/389.62 |   118     32  -0.21  0.124 0.087  1.42(135) |  37    8   16  0.67  0.00  0.68
  3      37.0    741     521      1     28    846   5260 70.48/3.78/710.17 |   117     12  -0.23  0.145 0.093  1.57(139) |  40   12   15  0.66  0.00  0.85
seed 202 learning on shelter 1 | pop_end 45 births 2639 reseeds 728
  third   pop  cdays  cracked smashed knocked throws drops /100cd | cold_d thirst_d felt  shelter base ratio(coldsamples) | trees died sprout nutHard learned plast
  1      67.0   1339      64      1      9    320  12501  4.85/0.67/933.32 |    71    302  -0.27  0.111 0.049  2.28(147) |  23    0    5  0.80  0.35  1.02
  2      57.7   1153      88      4      0    377  10860  7.98/0.00/941.82 |    98    228  -0.26  0.098 0.069  1.41(137) |  23   11   11  0.80  0.34  1.00
  3      48.6    972      75      3      0    506   8690  8.02/0.00/893.88 |    90     90  -0.27  0.079 0.072  1.10(149) |  22   11   10  0.81  0.30  0.99
seed 202 learning off shelter 1 | pop_end 110 births 4238 reseeds 7
  third   pop  cdays  cracked smashed knocked throws drops /100cd | cold_d thirst_d felt  shelter base ratio(coldsamples) | trees died sprout nutHard learned plast
  1      79.1   1583      81      3      2   2380   7800  5.31/0.13/492.76 |   146    160  -0.29  0.070 0.070  0.99(142) |  33    1   16  0.90  0.00  0.91
  2      86.2   1724     266     11     14   4025   6641 16.07/0.81/385.28 |    60    313  -0.26  0.117 0.052  2.26(142) |  40   10   17  0.92  0.00  0.72
  3      90.7   1814     355     10      0   4156   4623 20.12/0.00/254.89 |    53    345  -0.23  0.143 0.088  1.61(143) |  40    9    9  0.93  0.00  0.47
seed 303 learning on shelter 1 | pop_end 30 births 1679 reseeds 1392
  third   pop  cdays  cracked smashed knocked throws drops /100cd | cold_d thirst_d felt  shelter base ratio(coldsamples) | trees died sprout nutHard learned plast
  1      53.5   1070      19      0     44    611   7114  1.78/4.11/664.76 |   227     20  -0.36  0.101 0.067  1.50(157) |  27    0    9  0.75  0.30  0.99
  2      34.3    686      63      1     13    629   4193  9.33/1.89/611.15 |   240     19  -0.38  0.085 0.074  1.14(146) |  40   11   24  0.77  0.25  0.97
  3      40.6    813     115      2     23    900   7195 14.40/2.83/885.45 |   121     97  -0.30  0.082 0.090  0.91(143) |  40    7    7  0.77  0.36  1.01
seed 303 learning off shelter 1 | pop_end 40 births 2823 reseeds 551
  third   pop  cdays  cracked smashed knocked throws drops /100cd | cold_d thirst_d felt  shelter base ratio(coldsamples) | trees died sprout nutHard learned plast
  1      60.6   1212      85      5     60   1190   2449  7.43/4.95/202.15 |   149     16  -0.31  0.058 0.064  0.89(151) |  30    0   12  0.72  0.00  0.97
  2      62.0   1239     196     12     34   2653   2890 16.78/2.74/233.17 |   142     88  -0.30  0.100 0.076  1.32(151) |  40   11   21  0.75  0.00  1.34
  3      45.9    918     264      5      5   4137   5460 29.31/0.54/594.83 |   127     12  -0.32  0.088 0.078  1.14(147) |  37   16   13  0.76  0.00  1.18
```
