# Veldt Roadmap

Veldt is a calm, one-click Mac sandbox where nothing is scripted. Creatures have bodies, local senses and a handful of muscles. Foraging, sheltering, tool use, group defense and fire use should come out of physics and evolution, not out of rules.

This roadmap merges the original design blueprint with the ideas from our follow-up discussion. Items marked **(rec)** are recommendations that came out of that discussion and have not been formally approved yet. They are easy to drop or reorder.

---

## Guiding principles

1. **No named behaviors.** Creatures only get continuous actuators (thrust, turn, bite, grab, signal, rest, reproduce). Anything interesting must be a physical consequence.
2. **Local senses only.** No creature reads world truth. Everything it knows comes from rays, scent, sound, touch and its own body.
3. **Problems before solutions.** A behavior only evolves if the world poses a problem that the behavior solves. Every emergence goal below is paired with the pressure that makes it pay off.
4. **Deterministic core (rec).** Fixed timestep and seeded random streams. The same seed and settings give the same world, tick for tick. That gives us replays, reproducible bugs and cheap save/load.
5. **Measure, don't guess (rec).** Every emergence goal has a metric. Highlights fire on metrics, not on hand-written story rules.
6. **Cool by default.** One or two threads while watching. All-core runs only on explicit fast-forward.

## Targets (rec)

| What | Target |
| :--- | :--- |
| Main creatures | 100 to 300 alive at once |
| Wildlife | up to 1,000 animals on small cheap brains |
| World | 160 × 160 units, continuous 2D |
| Sim rate | 30 ticks per simulated second, fixed dt |
| Watching budget | 1 to 2 cores at 1× to 5× |
| Fast-forward | at least 100× real time, headless |

---

## Phase 0 — Headless core and debug view (rec, done: see README for results)

**Goal:** prove that creatures can evolve to forage before any 3D, Mac app or networking work starts.

- C++20 core built as a library (`veldt_core`), with a headless command line runner.
- Deterministic: fixed dt, seeded PCG random streams, stable iteration order, a world hash for tests.
- Continuous 2D world with a spatial hash.
- Plants as fertile patches that drop food pellets. Patches drift with the seasons, so a fixed route never stays good.
- Creatures with energy, age, health, size and speed genes.
- Recurrent neural brain with an evolvable hidden-unit count and a metabolic cost per neuron (rec).
- Senses: vision rays, bilateral food scent, body state, and a memory of the last actions.
- Actuators: all 7 slots wired. Grab and signal are present but have no effect yet.
- Asexual reproduction with mutation. Hall-of-fame reseeding when the population collapses.
- Curriculum (rec): start with plenty of food and make it scarcer over the first simulated days, so random brains survive long enough for evolution to get going.
- Stats over time: population, births, deaths, mean generation, food eaten per creature, brain size.
- 2D top-down debug view: a single HTML page that replays a recorded run (no install needed).
- Unit tests for determinism, spatial hash, brain and lifecycle.

**Done when:** a run from random brains reliably ends with creatures that eat clearly more food per lifetime than random brains do, and the same seed gives the same result every time.

## Phase 0.5 — Live view (done)

Patrick preferred watching the world in real time over picking moments from a replay, so this came forward from Phase 1.

- `veldt_live` runs the world nonstop on one simulation thread and serves a live 2D view on `127.0.0.1` from a tiny built-in web server. The page polls about 10 times a second and glides creatures between frames.
- Play/Pause, 1×, 5×, 20× and Max speed, follow-a-creature inspector, live charts, on-demand skill test.
- The world autosaves every 2 minutes and on quit, and carries on next time.
- The Phase 1 Mac app shows this same page in a `WKWebView`, so the page carries forward. The app can then link the core directly instead of going through the local server.

## Phase 1 — Living world and playable v1

**Done so far:** neural wolves with guardrails, creature health and fighting back, meat from dead wolves, longer lives, calls with directional hearing, family scent, old saves converting forward (see README for results). mate choice, wolves that smell prey and avoid walls, seasons with droughts and hard winters, grazers that wolves and creatures can hunt, water and thirst, day and night, body temperature with a coat gene and huddling, fat and stamina, a plant/meat diet gene, loose stones, branches and fruit that can be carried and thrown, a watch-or-eat tradeoff, and species. terrain hills. Also added at Patrick's request: an *allow extinction* switch, a *new world* button, and saving families or species to start new worlds with, several side by side. The Mac app is a small window (tools/mac) around the live page, built without Xcode. **Left in Phase 1:** wind and scent fields on grids.

- Terrain heightmap (done: hills from the world seed), water (done: ponds), temperature (done), day/night (done) and seasons (done).
- Environmental fields on bilinear grids: temperature, wind, moisture, and 4 scent channels (plant, meat, smoke, social pheromone). Not yet: scent is computed directly from nearby things for now (plant, meat, water, prey).
- Loose physical objects: fruit and seeds, wood and branches, stones, meat and carcasses. Each has mass, radius, friction, flammability and nutrition. (Done: stones, branches and fruit that can be pushed, carried and thrown; meat as pellets. Flammability waits for fire in Phase 2.)
- Full body homeostasis: energy, fat, hydration, body temperature, health, stamina, age. (Done.)
- Evolvable body genes: size, leg/speed ratio, coat insulation, plant/meat digestion, sensory cone, plasticity rate. (Done except sensory cone and plasticity rate.)
- Sexual reproduction with mate choice (rec), so useful traits from two lineages can merge.
- Speciation by genetic distance, with protection for young species (rec). (Done: species census every 30 seconds; no protection for young species yet.)
- Kin scent (rec): relatives smell alike, so helping family can evolve.
- **Neural wildlife (rec):** grazers and wolves on tiny nets (about 12 inputs, 8 hidden, 3 outputs). Cheap senses from the spatial hash instead of rays, brain updates about 5 times a second, no plasticity. Guardrails: cap wolf mutation rate and reseed wolves or grazers when numbers crash, so neither side wipes the other out.
- **Group defense as physics (rec):** bites from several attackers stack, wolves pay a real cost when attacked, and the signal actuator carries sound. Mobbing and alarm calls can then evolve on their own.
- **Watchfulness tradeoff (rec):** looking around (wide vision) and eating (head down) compete, so groups can share watch duty. (Done: while biting, wolves beside and behind are sensed at 30%.)
- Core embedded in the Swift app as a library, called directly (rec). This replaces the child process and local WebSocket from the blueprint. The headless runner stays for fast-forward and experiments.
- Mac app: Swift shell with `WKWebView`, Three.js diorama at 30 fps, Play/Pause/Speed, 3-card sidebar (Vitals, Inspector, Highlights).

**Emergence goals:** foraging, fleeing wolves, grouping. **Metrics:** food per lifetime, wolf kills per 1,000 creature-days, mean nearest-neighbour distance when a wolf is near.

## Phase 2 — Shelter, fire, tools and learning

- **Soil and wind grid (done, v11):** a 32 x 32 grid of soil moisture (wet by ponds, dry on hills, in summers and droughts) and fertility (spent by plants, returned by dung and rot). Plants grow best on wet, fertile ground. Wind wanders, carries scent downwind and chills hilltops.
- **Plant evolution, first step (done, v11):** an uneaten nut on good ground can sprout into a new nut tree with its seed genes slightly mutated (food value, shell hardness, growth, hardiness). Next: fruit seeds, trees that age and die in drought, seeds carried and dropped by creatures, and less food overall so plants are worth tending.
- **Object senses by property, not by kind (done, v12 — see [docs/tool-shelter-refactor.md](docs/tool-shelter-refactor.md)):** objects have shared physical properties (hardness, length, mass, edibility) and tools work through them; creatures sense hard, long and edible objects and fruit up high by side, and feel what they hold. Senses widened to 80. Letting go while still sets an object down; loose objects push apart into piles. Trees age and die (old age, drought); fallen fruit can regrow fruit trees. Learning traces last about 2 s, and a working tool gives a small reward. The near-wolf call chart skips samples with nobody near a wolf.
- Wind attenuation by piled objects and terrain. Trapped body heat. Shelter becomes a warm, calm spot, with no build rule. (Done, v13: windbreaks from objects, trees and hills; enclosure keeps heat in; harsher winter nights and frost. Felt-temperature and felt-wind senses.)
- **Social learning senses (done, v13):** creatures see what their nearest neighbour holds (hardness, length, edibility), whether it just ate and whether it rests. No copying rule; anything learned from watching is learned through ordinary learning and evolution.
- **Benchmark (Dec 13, v13):** 3 seeds x 60 days, learning on vs off ([docs/benchmark-2026-12-13.md](docs/benchmark-2026-12-13.md)). Tool cracking spreads by evolution (rises in all runs, more without learning); fruit knocking and set-downs are accidental; shelter is a little above chance; cold is a major killer. Next: tune learning exploration, steeper shell-hardness selection, a shelter-off control.
- Heat and fire: ignition, spread, radiant warmth, cooking meat, wolves avoid heat. (Done, v14: lightning in dry summers and stone-on-stone sparks; spread by fuel, wind and moisture; burning branches (torches), trees and food; hot stones; radiant warmth and burns; smoke, heat and glow senses; wolves sense heat and shy from it; cooking behind the `cooking` switch. See README.)
- **Seeds carried in guts (done, v14):** eaten fruit seeds are dropped 40–200 s later and can grow into mutated fruit trees; rich fruit ripens more slowly. Fruit trees no longer lose their room to nut trees.
- **Benchmark (Dec 13 night, v14):** [docs/benchmark-2026-12-13b.md](docs/benchmark-2026-12-13b.md). Learning does not hurt after all (earlier result was seed noise); fire kills and cooks but is not used yet; much scarcer food floods the world with refills.
- **Balance and physics pass (Dec 13, still v14):** trees shelter by trunk only (enclosure needs piles or hills), fire smoulders and starts in autumn and winter too, shell hardness can evolve (cracking is a chance per strike), new worlds' first three winters are milder, and the wolf floor follows the prey. **Open:** fresh worlds with *Allow extinction* still mostly die out (1 of 4 reached day 60); the crash is starvation when founding food ends at the first winter. See docs/HANDOFF.md.
- **Next for fire (rec):** watch for fire use to emerge (cold creatures near fires, carried torches, sparks struck on purpose). If nothing appears in long runs, consider making warmth more valuable (longer, colder winters) rather than adding any rule.
- **Lifetime plasticity** as reward-modulated Hebbian learning with eligibility traces, driven by drops in homeostatic need. (Done, save format v9: learners try small random variations on their actions; food, water and children reward them, getting hurt punishes them; a plasticity gene sets how much. Learned changes are not inherited.)
- **Plasticity toggle (rec):** run with and without it on the same seeds and compare, so we know whether learning helps. (Done: "Lifetime learning" switch on the live page. First result: learners forage a little better alone, about 2–5%, and eat about 20% more in the world, but populations are no larger yet and the learning gene drifts slightly down. Expect learning to matter more once the world changes faster than genes can follow.)
- **Held-object physics for tools (rec):**
  - Hardness and mass of a held object multiply bite force.
  - Hard-shelled nuts that are rich in calories but only crack above a force threshold. (Done, v10: nut trees drop nuts that only crack when bitten with a held stone or hit by a thrown stone. Nuts carry seed genes for later plant evolution.)
  - Length extends reach. Some fruit hangs out of reach without a stick. (Done: fruit trees by the water; a branch knocks fruit down. Creatures now see each kind of object, and fruit and nut trees, separately.)
  - Sharpness speeds up eating carcasses.
  - Push as well as grab, since pushing is easier for evolution to find than carrying.
  - Release with force, so a thrown stone deals damage. Useful against wolves too.
  - Tool making stays physically possible (striking stone on stone chips off a sharp flake) but is a stretch goal. Expect it to be rare.
- **Childhood (rec):** offspring are born small and weak, parents can feed and guard them. A longer childhood gives more time to learn.
- **Social learning (rec):** creatures sense what nearby creatures are doing and eating. Copying a successful neighbour spreads a discovery without waiting for genes.
- **Unpredictable world (rec):** food patches move each season, plus occasional droughts and cold years. Instinct wins in a stable world, learning wins in a changing one.
- Live neural firing graph in the Inspector. (Done: live brain view.)
- Highlights detector built on metrics (rec), for example:
  - Time spent near objects when cold
  - Objects carried per creature-day
  - First nut cracked with a held stone
  - Share of wolf encounters that end with a group attack

**Emergence goals, honestly ranked:** resting behind rocks to keep warm (likely, early), simple tool use like cracking nuts (plausible), carrying objects to build shelter (hard), tending fire (hard), making tools (stretch).

- **Structure, containment and effort pass (Dec 13, still v14):** stones smother grass and block fire spread (firebreaks, ring hearths); wolves collide with stones, branches and trunks and cannot pass gaps creatures can; wedged stones and branches (touching 2+ others or a trunk) resist shoving but can be grabbed; biting costs 0.55/s and slows to 0.75× speed; neuron cost 0.004. **Watch:** whether piles, rings and hearths start to appear, and whether hidden-neuron counts rise.

## Phase 3 — Analytics, fast-forward and god tools

- Analytics view: population and wildlife curves, trait distributions, lineage and speciation tree.
- 100× headless fast-forward (all cores, explicit only).
- Hall-of-fame auto-recovery and Harsh Mode.
- Save/load slots. Determinism makes these small: seed, settings and a snapshot.
- God tools: drop food, wood or stones, spark fire, cold snap or warm front, raise or lower terrain.

## Phase 4 — Polish and tuning

- Acoustic and pheromone communication polish.
- Visual polish: animation, water, overlays.
- M4 Air thermal tuning.

---

## Open questions for Patrick

1. Are the **(rec)** items in? In particular: Phase 0 before the app, core as an in-process library, and wildlife on small neural nets.
2. Population target of 100 to 300 creatures: right ballpark?
3. Should the repo go on GitHub? Then other threads can build pieces in parallel.
