# Veldt

An emergent artificial-life sandbox. Creatures have bodies, local senses and a handful of muscles; everything else has to evolve. See [ROADMAP.md](ROADMAP.md) for the plan.

**Status: Phase 1 under way.** A deterministic C++20 core in which creatures evolve to forage and now face wolves, a live 2D view in the browser, and replay files for comparing runs.

![Live view](docs/live-view.jpg)


Picking the project up fresh? Start with [docs/HANDOFF.md](docs/HANDOFF.md).

## Build and test

Needs CMake 3.20+ and a C++20 compiler (Apple clang from the Command Line Tools is fine).

```bash
cmake -S . -B build -G Ninja
cmake --build build
./build/veldt_tests
```

## Watch it live

```bash
cd ~/Veldt
cmake --build build
./build/veldt_live
```

This opens the live view in your browser at http://127.0.0.1:8080. The world runs nonstop: pause it, run it at 1×, 5×, 20× or as fast as one core allows, click a creature to follow it, and run the skill test whenever you like. Charts update as it goes.

The world is `out/world.veldt`. It saves itself every 2 minutes and when you press Ctrl-C in Terminal, so the next `./build/veldt_live` carries on where you left off. `./build/veldt_live --new --seed 7` starts a fresh world and keeps the old one as `out/world.veldt.bak`. The page only listens on this Mac.

At 1× it uses about 2% of one core. One simulated day is 2 minutes at 1×.

## Mac app

```sh
tools/mac/build_app.sh
```

builds `Veldt.app` and puts it in `~/Applications`, so you can open Veldt from Launchpad or Spotlight. It needs only the Command Line Tools (`swiftc`), not Xcode. The app runs `veldt_live` on your world (`out/world.veldt` in this folder) in its own window, and quitting the app saves the world. If `veldt_live` is already running from Terminal, the app shows that one instead. Run the script again after pulling changes.

## Childhood and young species (Milestone 2.1, save format v15)

- **Children are born small.** A newborn has 55% of its adult size and grows smoothly to full size over `maturity_days` (half a day). A small body has less reach, a weaker bite, 70% of the top speed, a smaller energy store and much less health (a wolf bite kills it). The map draws children at their real size. Creatures a world starts with are born grown.
- **Children feel the cold.** A small body runs colder and follows the weather faster, so a lone child chills quickly. A touching body warms it as before, and a touching relative (close family scent) counts up to twice as much.
- **Nursing is physical.** A child biting at a still, well-fed relative suckles from it; a well-fed adult biting at a hungry child of its kin feeds it. Energy moves from one body to the other with 20% lost, and only from what the adult has above half full. No rule makes anyone do it: it pays only where kin who do it leave more grandchildren.
- **Young species get breathing room.** A species that has just split off (after the world's first census) and is still small (15 or fewer) burns up to 12% less energy, fading to nothing over its first 10 days.
- **Founding food fades slower.** In new worlds the founding food eases from 40 to 19 pellets a second over 15 days instead of 8, and the effort of biting eases in over the curriculum (a random brain chomps at nothing much of the time, and the full price starved new worlds before their first winter). Running worlds keep their own food clock.
- **Charts:** *Shelter from the cold* shows growing young, young deaths, how many touch kin and the energy nursed; *Tools, objects, meat and species* shows young (protected) species.
- **Still open:** fresh worlds with *Allow extinction* now last much longer (four test worlds died on days 8, 28, 29 and 45; with childhood alone, three died by day 6), but none of four reached day 60. Details in docs/HANDOFF.md.
- Save format is now v15. v14 worlds load unchanged.

## Lifetime learning (Phase 2, step 1)

Each creature's brain now changes during its life. A learner adds small random variations to its actions. Eating, drinking and having a child feel good; losing health (a bite, thirst, cold) hurts. Links that were active when a variation was followed by something better than usual get stronger; those followed by something worse get weaker. This is reward-modulated Hebbian learning with eligibility traces, on the links into the actions. What a creature learns dies with it; only the **learning gene** (plasticity, starting at 1.0) is inherited, so evolution decides how much learning is worth.

- Switch it off with **Lifetime learning** under the map to compare with pure instinct.
- The inspector shows a creature's learning gene and how much it has learned. The *Bodies* chart shows both averaged.
- Moving costs energy, but learners do not feel that as pain: in a first version they quickly learned to stand still.
- First comparison (6 seeds, 40 days each, plus your world for 30 days): learners eat about 20% more food per creature and forage 2–5% better alone, but the population is not larger and the learning gene drifts down a little. So far, instinct is nearly as good in this world.
- Save format is now v9. v8 worlds and saved families load, with the learning gene at 1.0.

## Tools that pay off (Phase 2, step 2)

- **Fruit trees** grow by the water, with ripe fruit up high (red dots on the canopy). Some falls by itself. A creature that bites at the tree with a **branch** in its mouth knocks one down.
- **Nut trees** grow on open ground and drop **nuts** (brown). A nut is worth more than a fruit, but a plain bite does not crack its shell. Biting it with a **stone** held in the mouth does, and so does a **thrown stone** that lands on it (the kernel falls out as food).
- Creatures now **see what things are**: separate senses for stones, branches, fruit and nuts in view, and for fruit trees and nut trees. Before, every loose object looked the same until picked up.
- Nuts are seeds: each carries genes from its tree (food value, shell hardness, growth, hardiness), ready for plants that sprout and evolve later.
- The *Tools* chart counts nuts cracked with a stone, nuts hit by a thrown stone and fruit knocked down. So far these happen by accident a few times a day; they will show up more if creatures evolve or learn them.
- Save format is now v10. Older worlds load and get trees.

## Balance and physics pass (still save format v14)

- **Trees are only half a shelter.** A tree's canopy takes out some wind (a moderate windbreak under it and just downwind), and its trunk closes the one or two sides it fills. Standing under a tree no longer counts as fully enclosed: trapped heat needs stones, branches or a hillside close around the other sides, so piles and nooks matter.
- **Milder first winters.** In a new world the cold of winter (colder air, bitter nights, winter wind, frost damage, winter hunger) grows from about a third to full strength over the first three years, so the first creatures have time to evolve coats, fat and sheltering. Worlds older than three years are unaffected.
- **Wolves follow their prey.** The wolf floor (wolves brought back when few are left) now follows the same rule as wolf births: at most one wolf per 12 creatures and grazers. Before, a handful of surviving creatures in a world with *Allow extinction* were hunted down by wolves that kept arriving.
- **Still open:** fresh worlds with *Allow extinction* mostly still die out. With the two changes above, 1 of 4 test worlds lived to day 60 (before: none past day 20). Most deaths are starvation when the rich founding food ends just as the first winter comes.
- **Fire in the cold season.** Burning wood smoulders slowly in cold air (a branch glows about five minutes in midwinter, two in summer), a burnt-out tree drops two burning limbs, dry autumn storms and the odd cold-spell storm bring lightning, and a spark beside a dead branch lights it more readily in any season. So a cold creature can now meet a fire when its warmth pays.
- **Shells can evolve.** Cracking is a matter of chance per strike that falls steeply as the shell gets harder: a held stone cracks an average shell (0.7) about 60% of the time, a hard one (0.9) about 15%, the hardest under 10%. A failed strike sends the nut skidding off. Bigger bodies bite harder, and a thrown stone strikes like a held one at full speed. Hard shells keep water out, so they sprout a little less often. So hardness pays only where creatures crack nuts: an arms race can start.

## Structure, containment and effort (still save format v14)

- **Stones are firebreaks and hearths.** Grass is thinner under stones, and flames cannot creep from one patch of ground to the next across a stone, so a row of touching stones stops a grass fire. A burning branch ringed by stones can't reach the grass at all: it burns on as a hearth, still warming and cooking what's beside it.
- **Wolves are solid against things.** Wolves push loose stones and branches aside by weight, but they are stopped by tree trunks and by stones or branches wedged into a pile. A wolf (2.2 wide) cannot squeeze through a gap a creature (1.6 wide) slips through. Trunks are solid for creatures too. Fruit and nuts are underfoot.
- **Piles stay put.** A stone or branch touching two others, or a tree trunk, is wedged: walking into it barely shifts it and the body is held back, so walls, rings and windbreaks last. It can still be picked up.
- **Biting is effort.** Biting costs 0.55 energy/s (was 0.1) and slows you to 75% of top speed (head down, chomping), so an always-open mouth is expensive.
- **Room for brains.** Each hidden neuron costs 0.004 energy/s (was 0.015), so new neurons survive long enough for evolution to wire them up.
- Saved worlds still on the old bite and neuron costs move to the new ones when loaded.

## Fire, cooking and seeds that travel (save format v14)

- **Fire comes from physics, not rules.** The ground carries fuel (grass and litter) that regrows slowly. Fire starts two ways: lightning in dry, warm weather (summer droughts most), and sparks when a creature strikes a hard object against another stone (a thrown stone landing on a stone, or a bite with a held stone at a stone). Sparks only catch on dry fuel.
- **Spread and burn-out.** Fire spreads to neighbouring dry fuel, fastest downwind, slower on damp ground near ponds, and goes out when the fuel is spent or the ground is wet. Winter grass fires barely start, but burning wood smoulders on (see above). Burnt ground is dark ash and is a little more fertile when plants regrow.
- **What burns.** Branches burn for a while (a creature can carry a burning branch: a torch), trees catch from fire below and can die (hardy trees survive more often), stones in a fire stay hot for minutes, food in or near flames cooks and then burns away.
- **Heat and harm.** Radiant heat warms bodies nearby, which matters on winter nights. Standing in flames burns: creatures, wolves and grazers can die in a fire, and grazers killed by it leave meat that the fire cooks.
- **Cooking (`cooking`, on by default).** Cooked food gives 50% more energy (meat a little less for plant-eaters), and a nut lying in a fire roasts open by itself. Turn `cooking` off in `config.hpp` to keep meat raw.
- **New senses (79 of 80 in use):** smoke scent left and right (it drifts downwind), radiant heat on the body, fire glow in view, and the heat of what the creature holds. Wolves sense heat left and right and are born with a pull away from it.
- **Seeds travel in guts.** A creature that eats fruit may swallow its seed and drop it 40 to 200 seconds later wherever it has wandered; on good ground it can grow into a new fruit tree with slightly mutated genes (food value, growth, hardiness). Rich fruit costs its tree longer ripening. So trees whose fruit creatures like get carried further, which is the start of plants evolving under use.
- **Scarcer food and room for fruit trees.** New worlds get about 15% less food (`food_rate_end` 19, was 22; saved worlds keep theirs). Fruit trees no longer lose their room to nut trees, and a carried seed sprouts more readily, so fruit trees hold their numbers instead of dying out.
- **On the live page:** flames, ash and torches on the map; a *Fire* checkbox and a *Strike lightning* button under the map; a *Fire & plants* chart tab (fires by lightning and by sparks, burnt and cooked counts, creatures near a fire, cold creatures near a fire, seeds carried, fruit food value); highlights for fires, sparks, burns, first cooked meals and roasted nuts, torches and fireside gatherings.
- **Benchmark:** `./build/veldt_bench DAYS SEED on|off [key=value ...]` now takes overrides such as `fire=0`, `cooking=0` or `food_rate_end=16`. Results: [docs/benchmark-2026-12-13b.md](docs/benchmark-2026-12-13b.md).
- Save format v14. v13 and older worlds and saved families load; an old world gets fresh fuel on its first load.

## Shelter and watching others (save format v13)

- **Windbreaks.** Stones, branches, trees and higher ground block the wind on their downwind side. Nothing builds shelter on purpose; it is just where things lie.
- **Trapped heat.** Things close around a body on several sides (stones, branches, a tree trunk, a hillside) keep it warmer and slow its cooling.
- **Harsher winters.** Winter nights are colder and winter wind bites harder. A body that gets too cold loses health and can freeze to death.
- **New senses** (74 of 80 in use then): the temperature and the wind felt at this spot, after shelter. And from the nearest creature in sight: what it holds (hard, long, edible), whether it just ate, and whether it is resting. So a lucky find or a sheltered nook can catch on nearby.
- **Charts and highlights:** a *Shelter from the cold* chart (shelter of creatures feeling cold, against what chance alone gives at scattered spots; felt temperature; how many froze), a *set down / d* line, and highlights for gentle set-downs, shelter and freezing.
- **Benchmark tool:** `./build/veldt_bench DAYS SEED on|off` runs a fresh world with learning on or off and summarises it in thirds. Results from 3 seeds x 60 days: [docs/benchmark-2026-12-13.md](docs/benchmark-2026-12-13.md).
- Save format v13. v12, v11 and older worlds and saved families load.

## Tools by physical property, piles and tree turnover (save format v12)

- **Objects have properties, not kinds.** Stones, branches, fruit and nuts differ in hardness, length, weight and food value, and tools work through those: anything hard and heavy held in the mouth helps crack a nut (a stone cracks most, the hardest shells only now and then; a branch only soft ones), anything long knocks fruit from a tree, and a thrown object hits as hard as it is hard, heavy and fast.
- **New senses** (80 now, 67 in use): what the held object feels like (hard, long, edible), and hard, long and edible objects in sight and fruit up high, each by side (left/right). They replace the old "this is a stone / nut" senses. Older brains start with these at zero.
- **Setting down vs throwing.** Letting go while standing still and not pushing forward sets the object down; otherwise it is thrown. Loose objects no longer overlap: they push apart, so set-down stones can form piles.
- **Trees age and die** after about 50 days (hardy trees last longer), and some die in droughts or on parched ground. Nut trees are replaced by sprouting nuts; fallen fruit nobody eats can grow a new fruit tree while there are fewer than the world started with. The last few trees are spared.
- **Learning** traces last about 2 seconds (were under 1), and knocking fruit down or smashing a nut with a throw gives a small reward on the spot.
- The **near-wolf call** line now only counts moments when somebody is near a wolf.
- Save format v12. v11 worlds and saved families still load: senses that kept their meaning keep their weights; old trees get spread-out ages.

## Soil, wind and plants that evolve (Phase 2, step 3)

- **Soil.** A coarse grid of moisture and fertility (greener ground on the map is wet and rich, tan is dry). Ground near ponds stays wet; hills, summers and droughts dry it. Plants spend fertility as they grow; dung (where creatures eat) and rotting food put it back. Plants take root best on wet, fertile ground, so food follows the soil.
- **Wind** wanders in direction and strength (arrow in the map's top right, stronger in winter). It carries scent downwind, so a creature downwind of food smells it from further away, and it chills exposed hilltops.
- **Plants evolve.** A nut nobody eats can sprout into a new nut tree where the soil is good. The tree inherits the nut's genes (food value, shell hardness, growth, hardiness), slightly changed. If creatures learn to crack soft nuts, harder shells should spread over time. The *Land* chart tracks soil, trees, sprouting, average shell hardness and wind.
- Save format is now v11. Older worlds load and get soil.

## Extinction, new worlds and saved families

- **Allow extinction** (checkbox under the map). Normally a world that falls below 30 creatures is refilled from its best past creatures. Tick this and it never is, so your creatures can die out. When they do, the world pauses and says on which day.
- **Save its family / Save its species** (under the selected creature). Saves that creature and its close relatives (about ten generations back), or every living member of its species, to `out/families/NAME.vfam`.
- **New world** card. Pick a map seed, tick up to four saved families, and start. Each family settles in its own corner and gets a coloured ring on the map, and the *Founding families* chart shows how many descendants each one has, so you can see who copes best. With no family ticked, the world starts from random brains. The world you leave is kept as `out/world-before-day-N.veldt`.

## Run headless and make replays

```bash
./build/veldt_headless --days 30 --seed 1 --save out/world.veldt --html out/run.html
open out/run.html
```

This prints one line of stats per simulated day, then a summary and a foraging assay. `out/run.html` is a self-contained replay page. It plays clips from the start, middle and end of the run. You can click any creature to follow it and see what it is doing, zoom in on it, and read charts that explain themselves. Hover a chart to read values.

### Continue a world into later generations

`--save` keeps the world at the end of a run, and `--load` continues it:

```bash
./build/veldt_headless --load out/world.veldt --days 30 --save out/world.veldt --html out/run.html
```

`--days` then means "days to add". The charts show the world's whole history. A continued run is bit-for-bit identical to one long run (`snapshot_resume_matches_uninterrupted_run` tests this).

`--control` runs a new world without heredity: offspring get random brains. That is the baseline evolution has to beat. `--help` lists every option.

The runner is single-threaded, so it stays cool. A 30-day run takes about 20 to 30 seconds on an M4.

## Wolves (Phase 1, step 1)

Wolves are background predators on a small brain of their own (12 senses, 8 hidden neurons, 3 muscles: run, turn, bite). They see creatures through the spatial hash instead of vision rays and think 5 times a second, so they cost almost nothing. They evolve too, at half the creatures' mutation step.

- Wolves arrive on day 3 of a new world, or straight away in an older saved world. The world keeps at least 4 and at most 12.
- New wolves start with a hunting instinct (turn toward prey, run, bite when it is close ahead), which evolution can reshape. The main creatures still start with nothing.
- A wolf bite takes 30 health. Creatures have health that heals slowly (faster when resting) at a cost in energy.
- Creatures can see wolves (5 more vision sectors) and feel their own health and pain. They fight back with the same bite they eat with. One creature biting a wolf loses; four biting together kill it. Nothing tells them to group up or flee: that has to evolve.
- Creatures sense wolves all the way round (beside and behind them too, as if by hearing or smell), not only in their forward view.
- A wolf that is being bitten flinches and bites at half the rate, so biting back pays off for the biter, not only for the group.
- A dead wolf leaves meat: 20 food pellets that rot in about half a day. The creatures that killed it are standing right there.
- Wolves cannot breed past one wolf per 12 creatures, so a wolf boom cannot wipe out the prey.
- Old saves load: creatures from before wolves get the new senses with zero weights, so they behave exactly as before until evolution finds a use for them.

First results, 40 days from a new world, seeds 1 and 2:

| | With wolves | Without wolves |
| :--- | ---: | ---: |
| Creatures alive at day 40 | 99, 105 | 138, 132 |
| Caught by wolves in 40 days | 654, 1058 | – |
| Wolves killed by creatures | 54, 23 | – |
| Body size at day 40 (start = 1.0) | 0.70, 0.77 | 0.59, 0.62 |
| Skill test score at day 40 | 21.7, 32.0 | 14.4, 23.9 |

Wolves keep the population lower, keep bodies bigger (a bigger body has more health), and the foraging skill came out higher in both seeds. Wolf numbers swing between 4 and 12 in predator-prey cycles. Brains have not grown yet, and creatures do not huddle closer together yet (mean distance to the nearest neighbour is about 4 units either way).

**Do they learn to fear wolves?** A little. In the day-90 world, after the all-round sensing was added, creatures near a wolf move away from it at about a third of the strength of a hand-written flee reflex, and catches fell. A test where half the creatures get a hand-written reflex shows that fear pays: that half grows from 50% to about 75% of the population in 4 days. But fear stops growing at a mild level. Wolves cause only about 1 death in 10, because most creatures starve within a few minutes of being born, so a stronger fear buys little. Fighting back shows no measurable change yet.

**Longer lives (save version 3).** Creatures used to live about 40 seconds on average: parents bred as soon as they were half fed, so most children were born nearly starving. Now a parent must be 85% fed, gives 60% of its energy to the child, waits 40 s between children, and a child matures at half a day. Lives last about 2 minutes on average, and births fell from about 350 a day to about 90. Older saves switch to these numbers when they load, unless someone changed them by hand.

Seed 1, 40 days from a new world, before and after the longer lives and the meat:

| | Before | After |
| :--- | ---: | ---: |
| Creatures caught by wolves | 654 | 278 |
| Wolves killed by creatures | 54 | 96 |
| Body size at day 40 (start = 1.0) | 0.70 | 0.77 |
| Skill test score at day 40 | 21.7 | 23.7 |

In the day-90 world, bodies grew from 0.68 to 0.86 within 25 days (a bigger body has more health and a stronger bite) and catches fell. Running from wolves is still mild.

## Calls and family (Phase 1, step 2)

- **Calls.** The signal output now works: above 0.5 the creature calls, and it costs energy. Others hear calls within 30 units through two ears, so they can tell which side a call came from. On the map, a calling creature has pulsing rings.
- **Family scent.** Each genome carries a small neutral family marker that drifts every generation. Creatures sense how related their nearest neighbour is, and whether a call came from a relative (about 0.8 for a sibling, near 0 after 15 or so generations apart).
- **Room for new senses.** Brains now have 40 input slots, of which 31 are in use. Spare slots stay at zero, so the next new senses will not change the save format. Older saves (v1 to v3) convert, with the new senses switched off.

First results after 40 to 60 days in fresh worlds and 30 more days in the day-112 world: calls have not come to mean "wolf". Creatures near a wolf call about as often as everyone else. In some worlds calling dies out because it costs energy; in others most creatures call all the time. A useful alarm call needs both sides to evolve together, so it is expected to be slow; the chart "Calls and family" shows it if it happens. Relatives do stay close: the nearest neighbour is typically a close relative (closeness about 0.5), because children are born next to their parents.

## Mate choice and better wolf senses (Phase 1, step 3)

- **Mates.** When two creatures that both want to breed touch, they have one child together. Each pays half the usual cost, and the child takes each brain neuron (with its links) and each body gene whole from one parent or the other; its family scent is the average of both. Breeding alone still works at full cost. Creatures sense the nearest creature that is ready to mate and how well fed it is, so choosing a mate can evolve.
- **Wolves.** Wolves could only see prey 16 units ahead in a 170° cone and had no sense of walls: in a day-400 world prey was within 40 units of a wolf 91% of the time, but in sight only half of that, and wolves spent 15% of their time against a wall. Now they smell prey within 40 units from any direction (left and right nostril), sense a wall ahead, and bounce off walls. Wolves already in a saved world get these instincts when it loads. After the change, in the same world, wolves had prey in sight 53% of the time (from 47%), spent 10% of their time at walls, and caught 127 creatures in 10 days instead of 77.

First results: in the day-400 world, 5 to 17% of births had two parents within 20 days. In fresh worlds it stays under about 10% so far.

## Seasons (Phase 1, step 4)

- A year lasts 10 days (20 minutes at 1×). Food grows 45% faster in midsummer and 45% slower in midwinter, so the yearly total is unchanged. Winter cold also raises the cost of being alive by up to 15%.
- Each year has a 30% chance of a drought (summer food halved) or a hard winter (winter food halved, cold doubled).
- Creatures sense the season (+1 midsummer, -1 midwinter).
- In a new world, seasons and hard years fade in over the first 8 days, and breeding needs less energy at first, so the first random brains can found families before the first winter.
- The live page shows the season and year, tints the map frosty in winter and parched in a drought, and plots how fast food is growing.

In the day-400 world, the population now swings between about 60 in winter and 140 in summer, with no reseeding. Fresh worlds swing between about 30 and 110 and sometimes hit the reseed floor in a hard winter.

## Grazers (Phase 1, step 5)

- Up to 12 grazers live in the world from day 2: small tan herd animals with a white tail, on the same small brain as wolves. They eat the same food as the creatures, keep near the herd, run from wolves (and from creatures that are biting), and calve only in summer, so herds thin out over winter.
- Wolves see, smell and catch grazers as well as creatures.
- Creatures can see grazers (5 new sight inputs) and bite them. A grazer killed by creatures leaves 6 meat pellets. Whether creatures learn to hunt is up to evolution; so far they rarely do.
- Over 8 new worlds, grazers cost the creatures about 5% of their numbers.
- The live page draws grazers and charts how many are alive, caught by wolves and hunted by creatures.

## Water, night, bodies, objects and species (Phase 1, step 6)

- **Water.** 7 ponds. Creatures get thirsty, drink by biting with their mouth in a pond, and get a little moisture from plant food and more from fruit. Running dry stops healing and slowly hurts. Everyone wades at half speed, wolves too. Creatures smell water by side.
- **Day and night.** One night per simulated day. In the dark creatures and grazers see 45% as far, wolves 85%.
- **Body temperature.** Weather (season, time of day, a hard winter, being in water) sets the outside temperature. A body is warmed by its coat gene, fat, effort, and up to three creatures touching it. Cold raises the cost of living; heat makes thirst faster. This replaces the old flat winter cost.
- **Fat and stamina.** Energy above 90% turns into fat (a store 60% the size of the energy tank), burned when energy falls below 30%. Fat is heavy and warm. Sprinting above 0.6 thrust gives up to 15% more speed and wears out stamina.
- **Diet gene.** From plants only (0) to meat only (1), starting at 0.2. Meat comes from dead wolves and grazers.
- **Loose objects.** 60 stones, 40 branches, and fruit that falls near water. Creatures push them by walking into them. The grab output picks one up and carries it; letting go throws it, harder the faster the thrust. A thrown stone hurts the wolf or grazer it hits; a held stone doubles bite damage on wolves; a held branch adds reach.
- **Watch or eat.** While biting, a creature senses wolves beside and behind it at 30%.
- **Species.** Every 30 seconds creatures are grouped by how different their genes are.
- **16 new senses:** thirst, water left/right, in water, light, body temperature, fat, stamina, meat scent left/right, 5 object sectors, and what it is holding.
- These features arrive in an old world on the day it is loaded and fade in over 8 days. A new world fades them in over its curriculum.
- Old saves (v1 to v7) load; the save format is now v8.
- **Hills.** Made from the world seed, so a world always has the same ones. Climbing is slower and running downhill faster, hilltops are colder and grow less food, and new worlds put their ponds in valleys. Creatures sense their height and the slope ahead.

Early results: in your day-400 world the population averaged about 60 over 30 days once everything arrived (it was about 95 before), with 5 days at the reseed floor. New worlds average 40 to 65. Drinking has not clearly evolved yet in 80 days.

## What's in the core

| Part | Where |
| :--- | :--- |
| All tunable numbers | `core/include/veldt/config.hpp` |
| PCG32 random generator | `core/include/veldt/rng.hpp` |
| Spatial hash (counting sort, deterministic order) | `core/include/veldt/spatial_hash.hpp` |
| Genome: brain weights plus body genes, mutation | `core/src/genome.cpp` |
| Recurrent brain with direct input-output links | `core/src/brain.cpp` |
| World tick: sense, think, act, collide, metabolize, breed | `core/src/world.cpp` |
| Foraging assay (standard skill test) | `core/src/assay.cpp` |
| Wolves: genome, brain, starting instinct | `core/src/wolf.cpp` |
| Save and load, plus conversion of older saves | `core/src/snapshot.cpp`, `core/src/snapshot_v1.hpp` |
| Headless runner and replay writer | `apps/headless/main.cpp` |
| Live server (simulation thread + tiny localhost web server) | `apps/live/main.cpp` |
| Frame and stats encoding shared by both | `apps/common/encode.hpp` |
| Live page, replay page, shared drawing code and styles | `viewer/` |

**Creatures** sense food, other creatures and wolves in 5 vision sectors each, smell food with two nostrils, and feel their energy, health, pain, age, speed, bumps, a day clock and a noise input hear calls with two ears, and sense family (31 inputs). They drive 7 actuators: thrust, turn, bite, grab, signal, rest and reproduce. Grab and signal are wired but do nothing until Phase 1 adds objects and sound.

**Evolution**: asexual reproduction with mutation. Brain size (1 to 24 hidden neurons), body size, leg speed and vision range are all genes, and each costs energy. A newly grown neuron starts silent, so growing a brain is neutral until it is useful. A hall of fame reseeds the world if the population ever falls below 30.

**World**: a 160 × 160 walled arena. Food grows in 7 fertile patches that drift and wax and wane over a 4-day cycle. Food starts plentiful and gets scarcer over the first 8 days (the curriculum), so random brains survive long enough for selection to start.

**Determinism**: fixed 30 Hz timestep, one seeded random stream, stable iteration order, no fast-math. The same seed gives the same world hash every run; `world_same_seed_is_deterministic` tests it.

## Phase 0 result (before wolves)

The foraging assay drops each creature alone into a standard arena with 500 evenly scattered pellets for 60 seconds, 3 times, and counts pellets eaten. Everyone gets the same arenas, so scores compare directly.

Mean pellets eaten after 30 simulated days:

| Seed | Evolved | Control (no heredity) | Random brains |
| :--- | ---: | ---: | ---: |
| 1 | 8.0 | 1.0 | 1.0 |
| 2 | 18.2 | 1.3 | 1.0 |
| 3 | 15.2 | 0.5 | 1.0 |

Evolved creatures forage 8 to 18 times better than random brains, and the control run stays at the random level. Evolution keeps going: continuing seed 1 to day 60 raises its score from 8.0 to 27.9. Pellets eaten per creature in the live world look flat after day 4. That is expected: the population grows until food runs short, so the live rate reflects how much food there is, not how skilled the creatures are. That's why the assay exists.
