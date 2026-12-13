# Veldt Changelog & Development History

Chronological log of features, balance passes, and early experiments from Phase 0 through Milestone 2.1 (newest first).

---

## Childhood and young species (Milestone 2.1, save format v15)

- **Children are born small.** A newborn has 55% of its adult size and grows smoothly to full size over `maturity_days` (half a day). A small body has less reach, a weaker bite, 70% of the top speed, a smaller energy store and much less health (a wolf bite kills it). The map draws children at their real size. Creatures a world starts with are born grown.
- **Children feel the cold.** A small body runs colder and follows the weather faster, so a lone child chills quickly. A touching body warms it as before, and a touching relative (close family scent) counts up to twice as much.
- **Nursing is physical.** A child biting at a still, well-fed relative suckles from it; a well-fed adult biting at a hungry child of its kin feeds it. Energy moves from one body to the other with 20% lost, and only from what the adult has above half full. No rule makes anyone do it: it pays only where kin who do it leave more grandchildren.
- **Young species get breathing room.** A species that has just split off (after the world's first census) and is still small (15 or fewer) burns up to 12% less energy, fading to nothing over its first 10 days.
- **Founding food fades slower.** In new worlds the founding food eases from 40 to 19 pellets a second over 15 days instead of 8, and the effort of biting eases in over the curriculum.
- **Charts:** *Shelter from the cold* shows growing young, young deaths, how many touch kin and the energy nursed; *Tools, objects, meat and species* shows young (protected) species.
- **Save format v15:** v14 worlds load cleanly.

## Structure, containment and effort (save format v14)

- **Stones are firebreaks and hearths.** Grass is thinner under stones, and flames cannot creep from one patch of ground to the next across a stone, so a row of touching stones stops a grass fire. A burning branch ringed by stones can't reach the grass at all: it burns on as a hearth, still warming and cooking what's beside it.
- **Wolves are solid against things.** Wolves push loose stones and branches aside by weight, but they are stopped by tree trunks and by stones or branches wedged into a pile. A wolf (2.2 wide) cannot squeeze through a gap a creature (1.6 wide) slips through. Trunks are solid for creatures too.
- **Piles stay put.** A stone or branch touching two others, or a tree trunk, is wedged: walking into it barely shifts it and the body is held back, so walls, rings and windbreaks last. It can still be picked up.
- **Biting is effort.** Biting costs 0.55 energy/s (was 0.1) and slows you to 75% of top speed (head down, chomping), so an always-open mouth is expensive.
- **Room for brains.** Each hidden neuron costs 0.004 energy/s (was 0.015), so new neurons survive long enough for evolution to wire them up.

## Balance and physics pass (save format v14)

- **Trees are only half a shelter.** A tree's canopy takes out some wind (0.4 windbreak) and its trunk closes only the 1–2 sides it fills; full trapped heat requires stones, branches, or a hillside.
- **Milder first winters.** Winter severity ramps from about a third to full strength over the first three years of a new world.
- **Wolves follow their prey.** The wolf floor follows the same 1-per-12-prey cap as wolf births.
- **Fire in the cold season.** Burning wood smoulders longer in cold air (~5 minutes in midwinter vs. 2 in summer), burnt-out trees drop burning limbs, dry autumn/cold-spell lightning can strike, and sparks light dead branches more readily in any season.
- **Shells can evolve.** Nut cracking is probabilistic per strike and falls steeply with shell hardness (~60% at 0.7, ~15% at 0.9, <10% at 1.0); failed strikes skid the nut away; hard shells sprout slightly less often.

## Fire, cooking and seeds that travel (save format v14)

- **Fire from physics:** 64×64 ground fuel/flame/heat grid; lightning in dry weather and stone-on-stone sparks ignite dry fuel; spread follows wind and dryness; burnt ground leaves fertile ash.
- **Burning & cooking:** Branches burn as carryable torches; trees catch and burn; stones stay hot; radiant heat warms bodies while flames burn; cooked food gives 50% more energy (`cooking`, on by default) and nuts in fire roast open.
- **Senses (79/80 used):** Smoke scent L/R, radiant heat, fire glow in view, held-object heat; wolves sense heat L/R and shy away.
- **Gut-dispersed fruit seeds:** Eaten fruit seeds pass through the gut (40–200 s) and sprout mutated fruit trees under a dedicated fruit-tree cap (`max_fruit_trees = 24`). Rich fruit ripens more slowly.
- **Scarcer food:** New worlds default to `food_rate_end = 19` (was 22).
- **Viewer & benchmarks:** Flames, ash, torches, *Fire* toggle, *Strike lightning* button, *Fire & plants* chart tab, and [benchmark-2026-12-13b.md](benchmark-2026-12-13b.md).

## Shelter and watching others (save format v13)

- **Windbreaks & trapped heat:** Upwind stones, branches, trees, and hills cut wind chill; nearby objects/hills closing multiple sides slow cooling and trap warmth.
- **Harsher winters:** Colder winter nights and frost damage make cold a real selective pressure.
- **Senses (74/80 used):** Felt temperature and felt wind where standing; nearest visible neighbour's held properties (hardness, length, edibility), eating, and resting.
- **Benchmark:** Added `veldt_bench` and [benchmark-2026-12-13.md](benchmark-2026-12-13.md).

## Tools by physical property, piles and tree turnover (save format v12)

- **Objects have properties, not kinds:** Shared physical properties (`hardness`, `length`, `mass`, `edibility`) drive nut cracking, fruit knocking, thrown impact, and combat.
- **Senses widened to 80 (67 used):** Held-object feel (`hardness`, `length`, `edibility`) and bilateral L/R senses for hard, long, edible objects and high hanging fruit replaced the old kind senses.
- **Gentle drops & piles:** Releasing `grab` while slow sets objects down gently; loose objects separate instead of overlapping.
- **Living tree turnover:** Trees age and die (~50 days, modulated by hardiness and drought); fallen fruit can regrow fruit trees.
- **Learning & charts:** Eligibility traces lengthened to ~2 s (`learn_trace = 0.985`), small immediate tool reward added, and `near wolf %` skips samples when nobody is near a wolf.

## Soil, wind and plants that evolve (save format v11)

- **Soil:** 32×32 moisture and fertility grid; ponds keep ground wet, hills/summers/droughts dry it; growth drains fertility while dung and rotting food replenish it.
- **Wind:** Wanders in direction and strength, carries scent downwind, and chills hilltops.
- **Plant genetics:** Uneaten nuts sprout into new nut trees inheriting mutated genes (calories, shell hardness, growth, hardiness).

## Trees and nuts (save format v10)

- Added fruit trees by water (high hanging fruit knocked down with a branch) and nut trees on open ground (hard-shelled nuts cracked with a stone).

## Lifetime learning (save format v9)

- Added reward-modulated Hebbian learning with eligibility traces on output links, driven by food, water, children, and pain, controlled by an evolvable `plasticity` gene and live toggle.

## Water, night, bodies, objects, hills and species (save format v8)

- Added 7 valley ponds and thirst, day/night cycle, body temperature with coat gene and huddling, fat and stamina, plant/meat diet gene, loose stones/branches/fruit with grab/throw, watch-or-eat tradeoff, terrain heightmap hills, species census, *Allow extinction*, and founding families.

## Earlier Phase 1 milestones (v2–v7)

- **Grazers (v7):** Herd prey animals on small brains; wolves hunt them and creatures can hunt them for meat.
- **Seasons (v6):** 10-day years with summer/winter food cycles, droughts, and hard winters.
- **Mate choice & wolf scent (v5):** Two-parent sexual reproduction with neuron-level crossover; wolves smell prey and bounce off walls.
- **Calls & family scent (v4):** Directional two-ear hearing and neutral drifting kin tags.
- **Longer lives (v3):** Higher breeding threshold (85%), 60% energy gift, 40 s cooldown, 0.5-day maturity.
- **Wolves (v2):** Neural background predators, creature health/wounds, fighting back in groups, and wolf meat carcasses.

## Phase 0 (v1)

- Deterministic C++20 core, spatial hash, recurrent neural brain with direct links, drifting food patches, foraging assay (8–18× better than random after 30 days, 27.9 by day 60), HTML replay viewer, and live 2D server (`veldt_live`).
