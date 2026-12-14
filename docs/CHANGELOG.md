# Veldt Changelog & Development History

Chronological log of features, balance passes, and early experiments from Phase 0 through v23 Cognitive Core (newest first).

---

## v23 Stage 2 tuning after the gate (Dec 14, still save format v23)

Gemini's 150-day gate on `510279a` (`docs/v23-stage2-gate-review.md`, `reseed=0`, seeds 101/202/303/404) failed: 1/4 alive at day 150 (Stage 1: 2/4), mean 63.8 days, assay 1.5 pellets/min, thirst deaths up to 31.5%, late-run drops ~100× Stage 1, learned changes 4–6× larger. Wins: plasticity evolved up (1.40 vs 0.26), lifespans nearly doubled, shelter ratio 1.47–1.87. Likely cause: a curiosity reward of 0.03 divided by a surprise floor of 0.02 counted about half as much as a meal, and normalized steps let lifetime learning swamp evolution.

- **Retuned (no new mechanism):** `curiosity_gain` and `curiosity_max` 0.03 → 0.005 (a tie-breaker), `td_norm_floor` 0.02 → 0.1 (tiny rewards are no longer blown up), `td_norm_clip` 3 → 2, `td_norm_learn_max` 2 → 1.5, `intent_rate` 0.1 → 0.03 (at 0.1 unrewarded intent units drifted nearly as far as rewarded ones, over 12 seeds).
- **Bench:** a `stage2:` line (mean intent strength, replays per creature-day, curiosity ×1000, learned, drops per 100 creature-days) and overrides for the Stage 2 knobs.
- **8-day check (`reseed=0`, seeds 101/202/303):** alive 121 / 28 / 200, births 839 / 454 / 945; learned 2.5–4.1 (was 7.7, Stage 1 ~3.3). Stage 1 rules: 108 / 33 / 82 (births 505 / 288 / 404). One switch at a time (before the `intent_rate` change) every switch alone mostly beat all-off; all on had the most births. Early drops are high in every setting (Stage 1 too), so an 8-day run cannot show whether the late drop spike is gone: only a long run can.
- **Tests:** 200, updated for the new limits (a tiny reward teaches no more than under the Stage 1 rule; intent learning checked over 12 seeds on average).

---

## v23 Stage 2 review fixes (Dec 14, still save format v23)

Gemini's pre-gate review (`docs/v23-stage2-review.md`) found four real bugs; all fixed:

- **Slow intentions really are slow:** each unit's try now drifts as an Ornstein-Uhlenbeck walk on the unit's own timescale (was fresh noise every half second, which the 12–60 s units averaged away to ~0.05), scaled by the plasticity gene like fast tries. Credit traces last as long as the unit (at least `intent_trace_s`) as a running average, and learned drives fade by `intent_forget` 0.003 per update (new, appended to Config) so chance credit drifts back. The test now rewards what the fast brain senses (`z`), checks the 60 s unit moves and holds a direction, and averages over 6 seeds.
- **Watching kin** (`Brain::imitate`) no longer clips learned changes to 1 when `normalized_td` allows 2.
- **Curiosity never fills replay slots:** `wonder()` returns its reward and `learn(..., intrinsic)` adds it to the reward, but only real food, water, warmth, children or pain can be kept as a moment.
- **Viewer:** negative slow intentions show their size with a − sign instead of a negative bar. The brain panel's value guess leaves out the critic when *Richer expectations* is off.
- **Tests:** 200. **8-day check (seeds 101/202/303, all on):** alive 178 / 55 / 47, births 657 / 326 / 321 (before the fixes 138 / 65 / 63; all five off 108 / 33 / 82).

---

## v23 Cognitive Core, Stage 2: the learning mind (Dec 14, still save format v23)

Patrick's go on Dec 14. Five mechanisms from the plan, each behind its own `Config` switch (all on by default; live page *Mind* group; `veldt_bench` overrides). None names a goal or scripts an action: they only change how a brain learns from what it feels. Stage 1 saves load (missing fields take defaults).

- **Steady learning steps (`normalized_td`):** the actor's step uses the TD error divided by its running size (`td_var`, over `td_norm_tau_s` 30 s, floor `td_norm_floor` 0.02, clipped at ±3) instead of `tanh(10·δ)`, and a learned change may reach ±2 (`td_norm_learn_max`; was `learn_max` 1), so lifetime learning can outweigh a founder weight (σ 1).
- **Richer expectations (`nonlinear_critic`):** 16 tanh units over the value features (neurons + senses) added to the linear value guess, trained by the same TD(λ) error with their own traces (`critic_rate` 0.1, fixed pseudo-random start `critic_init` 0.3, output weights start at 0).
- **Slow intentions (`slow_intent`):** 4 slow units per creature (time constants 5, 12, 26, 60 s) that the fast brain senses as new inputs `in::kIntent0..3` (slots 101–104; `kUsedInputs` 105). Twice a second each moves toward `tanh(learned drive + exploration)`; the drive (a learned weighting of the senses plus a resting bias) learns by REINFORCE from the surprise that follows the slow try (`intent_rate` 0.1, `intent_trace_s` 3 s). Links to the intents evolve like any sense; with the switch off no link is drawn from them (`sense_count(cfg)`). The plan also halved the fast 30 Hz tries (`intent_fast_explore`); in 4-day checks that starved fast learning badly, so it is 1.0 (kept).
- **Replay while resting (`rest_replay`):** a moment with real reward or hurt and a normalized surprise above 2 is kept (16 slots per creature: the state before, the TD target, the strongest 48 action-link traces). While resting, one moment per second is relived (value moved toward its target, the actions that led to it pushed again by `replay_gain` 0.5 of the lesson), up to 3 times each.
- **Curiosity (`curiosity`):** every half second a creature predicts how 8 of its own senses will change (energy, thirst, body temperature, health, held hardness/edibility/length, worn insulation) from 21 nearby/held senses and its actions, in units of each channel's typical change. Reward = learning progress: slow error minus fast error, above a chance margin, ÷ √(1 + experience), at most 0.03 per update (`curiosity_gain` 0.03). A channel that only flickers gives no progress.
- **Plumbing:** exploration draws are `World::Draws` (10 action + 4 intent normals, drawn the same way on 1 or 4 threads); new brain fields are tagged save fields (critic stored per unit as neuron part + sense part). Brains are ~33 KB larger: a fresh 380-creature world saves at ~13 MB. All on costs ~18% more time per sim day.
- **Stats/viewer:** `mean_intent`, `replays_per_day`, `curiosity` (Learning chart, extra lines); the brain panel lists strong slow intentions.
- **Tests:** 198 (`tests/test_mind.cpp`: normalized steps learn past the old limit and stay quiet without reward, the critic learns an XOR value a line cannot, intents move only twice a second and learn which try pays, replay only while resting, curiosity rewards a learnable channel over noise, switches off leave intents silent).
- **Quick check (8 days, `reseed=0`, seeds 101/202/303, one core):** all on: alive 138 / 65 / 63, births 789 / 372 / 443. All five off (Stage 1 rules): 108 / 33 / 82, births 505 / 288 / 404. Learning off: 79 / 5 / 4, births 240 / 41 / 84. 4-day one-at-a-time checks (seeds 101/303) put replay as the clearest single help (213/173 alive vs 110/88). The 150-day gate has not been run (Patrick decides).

---

## v23 Stage 1 review fixes and tuning (Dec 14, still save format v23)

Gemini's review (`docs/v23-stage1-review.md`) ran the 150-day gate on Stage 1: it failed on foraging (assay 3.0–12.6, mean 7.3 pellets/min vs 15–20) and `reseed=0` survival (1/4 to day 150, same as v19–v22). Hidden neurons never saturated and the wolves held up. Most founders had no food-sense link at all, and new links were lost again through crossover, drops and upkeep.

- **Bugs fixed:** `knapping = false` now also stops melee stone-on-stone flaking and spear sharpening (`world.cpp`; new test `knapping_off_leaves_struck_stones_blunt`). A split is allowed at 399 links (net +1 fits). *Start new world* and *Load* refuse when saving the current world fails, before copying the backup. The live brain panel shows the link count.
- **Tuning (no sense bias, nothing scripted):** `initial_creatures` 220 → 380 (the agreed fallback), `mut_add_link_prob` 0.25 → 0.45, `mut_split_prob` 0.03 → 0.06, `mut_drop_link_prob` 0.15 → 0.10, new `cross_keep_disjoint` 0.75 (a link only one parent has is kept 75% of the time; was 0.5), `species_distance` 0.35 → 0.9 (the link part of `Genome::distance` runs 0..2).
- **Quick check (8 days, `reseed=0`, seeds 101/202/303, one core):** alive 198 / 65 / 95 (before: 143 / 2 / 25), day-1 low 51 / 47 / 56 (before ~35), assay 5.6 / 3.0 / 3.0 pellets/min (before 1.5 / 0 / 1.5), thirst deaths 0–5.5%, links mean ~30 (max 45–51). The 150-day gate has not been re-run (Patrick decides).
- **Tests:** 191.
- **Gate 2 (Gemini, `docs/v23-stage1-fix-review.md`, 150 days, `reseed=0`):** 2/4 seeds alive at day 150 (101, 303; 202 to day 92, 404 to day 20), mean 103.5 days vs 57, assay 8.8 and 16.1 on the survivors, links 52–75 with no saturated neurons. `species_distance` 0.9 under-split (1–2 species), so it is now **0.62**; `species_distance` is a `veldt_bench` override; the save-failure notice includes the reason. 8-day check at 0.62: alive 244 / 64 / 126, assay 9.4 / 6.7 / 2.5.

---

## v23 Cognitive Core, Stage 1: sparse growing brains, chunked saves, ecological wolves (save format v23)

Plan agreed by Patrick (with Gemini and Claude) on Dec 14: keep the physics, replace the brain, evolution and wolf ecology in three gated stages. This is Step 0 plus Stage 1. v22 saves and families do not load (the dense brains are gone); the v22 code is tagged `backup-v22`.

- **Step 0, world safety (`apps/live/main.cpp`):** normal startup still refuses an unreadable `world.veldt`. `--new` now copies the old file to a unique `<world>-before-new.veldt` (then `-2`, `-3`, ...; never overwrites) and stops with an error if the copy fails. The page's *Start new world* and *Load* refuse to replace a living world when its backup copy fails. `Veldt.app` shows a **Start a new world** button when the world file cannot be read.
- **Sparse, growing brains (`genome.hpp/.cpp`, `brain.hpp/.cpp`):**
  - A brain is a sorted list of links keyed by (source id, target id), NEAT style. Senses have ids 0..127, actions 128..137, hidden neurons 256 and up. A hidden neuron's id comes from `World::next_node_id_` (saved), handed out in creature order during the single-threaded reproduction pass, so 1 and 4 threads number neurons identically.
  - Links: sense or neuron → neuron or action. Neuron → neuron links read the last tick (recurrence), so any topology runs in one pass. Fixed capacities (`kMaxHidden` 40, `kMaxLinks` 400) keep `Creature` a plain block; only real links are evaluated, saved and mutated.
  - Mutation per child: each link and bias nudged with `mut_link_prob` 0.2 (σ 0.3); then one new link (`mut_add_link_prob` 0.25, uniform over all possible pairs), one split by a new neuron (`mut_split_prob` 0.03; in at weight 1, out at the old weight; mostly instant, sometimes a 1–30 s memory) and one dropped link (`mut_drop_link_prob` 0.15). Neurons no link touches are pruned. `mut_hidden_prob` is gone.
  - **Crossover** lines links and neurons up by id: a link both parents have comes whole from either; a link only one has is kept with even odds.
  - **Upkeep:** `synapse_cost` 0.0015 energy/s per link, on top of `neuron_cost`. There is no decay rule on weights: selection prunes.
  - **Founders:** 25–30 uniform random links (`founder_links_min/max`), no hidden neurons (`founder_hidden` 0), weights σ 1.0 (`founder_weight_sigma`), output biases σ 0.6 (`founder_bias_sigma`, was 0.3). No sense or action is favoured.
  - **Species census:** `Genome::distance` is now NEAT-like: share of links not shared + 0.4 × mean weight gap on shared links + 0.2 × output-bias gap + body genes.
  - **Lifetime learning** works on the links into the actions (`Brain::dw`, `e` per link) plus a learned change on each action's drive (`dw_b`, `e_b`). A sense with no link can no longer be learned onto an action within a lifetime; Stage 2 revisits learning. Value critic unchanged (dense over neurons and senses).
- **Chunked save format (`snapshot.cpp`, `serial.hpp`):** magic, version, then named chunks (`[u16 name][u64 length][payload]`) until `end`. Unknown chunks are skipped, missing ones keep their defaults. Plain structs (Config, Object, Tree, StatsSample, Wolf, ...) carry their size and load by prefix copy, so fields appended at the END of a struct load at defaults from older saves. Genomes and brains are tagged records, link by link. A creature is its `CreatureState` block (everything but genome and brain) + genome + brain. Wolves keep their small dense brains; a `wolf_brain_layout` chunk makes a mismatch fail loudly. Families (`.vfam`) are version 3 with the same genome records; `World::founded` gives each family's neurons fresh ids.
- **Ecological wolves (`world.cpp`, `wolf.hpp/.cpp`):**
  - `min_wolves` 2 (was 7) and at most one edge wolf per `wolf_reseed_interval_s` 180 s (was 5 s). More wolves must be born to wolves that hunted well.
  - **Full belly, as physics:** a kill fills `Wolf::stomach` (`wolf_stomach_size` 150 energy = full). Top speed × (1 − 0.45 × fullness) (`wolf_full_slow`), running cost × (1 + fullness) (`wolf_full_burn`), emptying over `wolf_digest_s` 90 s. No rule stops a full wolf hunting; it senses its belly (`win::kStomach` 19).
  - **Loose den:** `Wolf::home` (x, y, salience) with the creatures' place-memory math: a pup's den is where it was born, each kill pulls it there, it fades over `wolf_home_fade_days` 4. Senses `win::kHomeLeft/Right/Near` (20–22); `kWolfInputs` 24 (23 used). New wolves get a weak home-pull instinct (`add_home_instinct`, turn ±1.2, weaker than scent).
- **v22 extras off by default:** `rain`, `tubers`, `carcasses`, `trampling`, `torpor` and the new `knapping` switch (stone-on-stone sharpening). Their code is unchanged.
- **Stats and viewer:** `mean_links`, `max_links`, `wolf_stomach`, `wolf_reseeds`, `wolves_near_home`; the Bodies chart shows brain links; the wolves chart has edge arrivals, belly and den lines (hidden by default); the creature card shows links and neurons. `veldt_bench` prints a `stage1:` line (assay pellets/min, thirst-death share, links, saturated neurons, species with ≥ 5 members, wolf kills, edge arrivals, belly, near den) and accepts the new knobs.
- **Tests:** 190 (`tests/test_core23.cpp` plus rewritten brain, memory and sound tests): sparse evaluation, founders uniform, mutation invariants, split, add/drop, NEAT crossover alignment, link upkeep, 1-vs-4-thread brain growth, chunked save round trip and resume, missing-chunk defaults, refusal of v22 saves, family round trip with fresh ids, full-belly slowdown and digestion, den pull, edge-wolf interval.
- **Quick check (8 days, `reseed=0`, seeds 101/202/303, single core):** v23 kept all three alive at day 8 (143, 2 and 25 creatures). v22 (`backup-v22`) lost two of three by day 8 (0, 104, 0). Both crash from 220 to about 35 creatures on day 1. At day 8 v23 brains hold ~27 links (max 31), no saturated neurons, and the assay is 0–1.5 pellets/min: the Stage 1 gate (15–20 pellets/min over 150 days) has not been tested.

---

## v22 Overhaul: alcoves, weather, trails, toolmaking, torpor & viewer fixes (save format v22)

Clean overhaul breaking backward compatibility with pre-v22 saves (v14–v21 converters and fixtures retired; the full v21 state remains on the `backup-v21` git branch). `tools/freeze_structs.py` is kept up to date (including `Boulder`) for future v22+ migrations.

- **Viewer & `Veldt.app` UI fixes (`viewer/live.html`):** Fixed flaky Pause button via diff-guarded DOM updates (`setText`/`setHTML`), fixed `#play` button width, and a monotonic `controlSeq` stale-poll guard; fixed the Speed slider with `speedDragging` pointer/mouse/touch tracking and debounced live `input`.
- **Wider brains (`kInputs` 96 → 128, `kUsedInputs` 101):** Added bilateral fire glow (`kFireGlowLeft` 77, `kFireGlowRight` 94), felt wind direction (`kWindLeft`/`kWindRight` 95–96), held insulation (`97`), held sharpness (`98`), physical wetness (`99`), and torpor depth (`100`). 27 spare columns remain for future senses without another widening.
- **Rocky alcoves, firelight & hearth embers:**
  - Shallow 3-boulder hillside ledges (`Boulder`, `rock_alcoves`, `alcoves = 4`, commutable ~20–35u from ponds, `enc ≈ 0.45–0.55`) provide natural windbreak, overhead shade/rain cover, wolf-blocking terrain, and are visible in `kObjectSector` and `kHardLeft/Right` so creatures can orient toward or expand them with stones.
  - Nearby flames and held torches lift local night darkness (`fire_light_boost` 0.85); wood in a stone/boulder hearth smoulders slower (`hearth_smoulder_factor` 0.5); hot hearth stones can rekindle dry branches or fibre laid beside them (`ember_rekindle_heat` 0.45); stone-on-stone `World::spark()` lights nearby loose tinder (`kFiber`/`kBranch`) first before bone-dry grass so campfires don't immediately ignite wildfires.
  - Held stones, branches, sharp tools and burning torches apply consistently to grazers as well as wolves (`torch_burn_dps` 18); releasing `grab` while resting always drops gently.
- **Desire paths (`trampling`):** Repeated footsteps wear down a trampling grid (`trample_rate` 0.025, `trample_regrow` 0.007), clearing grass fuel (natural camp firebreaks) and granting up to `+18%` speed (`trail_speed_bonus`).
- **Rainstorms, wetness & shrinking ponds (`rain`):** Passing storms (`rain_rate` 0.6/day, `rain_duration_s` 35 s) soak exposed creatures (`wet_chill` 0.35, `wet_heat_loss` 0.8) until dried by sun, wind or fire; cured pelts shed rain; exposed ground fires damp out (`rain_fire_damp` 0.45) while fires under alcove overhangs or tree cover survive; storms refill soil moisture and droughts shrink pond radii (`drought_pond_shrink` 0.32).
- **Toolmaking, carcasses, smoke-curing & buried tubers:**
  - Striking stones against stones flakes sharp edges (`sharpness`, `sharp_bite_bonus` 0.9); striking sharp stones against branches sharpens spears (knap rate `0.08`).
  - Killed wolves and grazers leave heavy butcherable carcasses (`obj::kCarcass`, `carcass_rot_days` 1.2) that can be bitten directly or butchered with hard/sharp tools into carryable meat haunches (`obj::kMeat`, `meat_chunk_energy` 55).
  - Heat/smoke near fire dry-cures meat, fruit and tubers (`cure_days` 15) for winter stockpiling.
  - Striking lush, fertile soil (`lush ≥ 0.55`, `fert ≥ 0.55`) with a long stick or hard stone unearths buried roots (`obj::kTuber`, `dig_rate` 0.06, `tuber_energy` 35, `tuber_cook_bonus` 0.7), draining `-0.15` soil fertility.
- **Play, torpor, social imitation & territorial conflict:**
  - Safe, well-fed juveniles get sustained exploration drift (`play_explore_tau` 2.0 s) so they experiment with objects and tools.
  - Sheltered/warm resting ramps into winter torpor (`torpor`, `torpor_factor` 0.18, `torpor_ramp_s` 8 s) with low burn, slower wake-up, and dulled awareness.
  - `World::imitate()` adds sheltered/fireside rest imitation and juvenile vocal pitch/tone dialect imitation (reading only non-`decide` fields to preserve 1-vs-4 thread determinism).
  - Non-kin territorial biting (`creature_combat = false` by default, `combat_kinship` 0.35) is available as a live toggle.
- **Viewer, charts & tests:** 2D rendering for boulders/overhangs, worn trails, rain, carcasses/meat/tubers, sharpness glints and torpor; new charts and *Rain* / *Territorial conflict* live checkboxes; `tests/test_overhaul.cpp` (179 tests total, bit-exact 1-vs-4 threads). First live `seed=1` (`reseed=0`) run survived organically to Day 100 (`0` reseeds, 127 alive).

## Pass 1 playtest fixes (still save format v21)

From the Dec 13 Pass 1 playtest; Patrick picked the first three (pelts stay kills only). Constants, no Config or format change.

- **Only soft, limp things drape** (`drapes()`, `kDrapeHardness` 0.08 in `world.hpp`): hardness ≤ 0.08 and not edible, so pelts and fibre can be worn but stones, branches, nuts and fruit cannot. Wear with a stone in the mouth leaves it there; a stiff thing already worn in an older world slides off on the next tick. In the day-195 playtest ~85–90% of worn things had no insulation.
- **Deadwood rots** (`kBranchRotDays` 30): loose branches lose condition at (0.6 + 0.8 × soil moisture) / 30 a day and vanish at 0, returning a little fertility. Held or flying ones don't rot. Loose branches had reached 258 against `max_branches` 150 because deadwood ignores the cap.
- **A narrow sight cone is no cheaper** (`World::vision_upkeep`): upkeep × max(1, fov / fov_base)^`fov_cost_exp`. Narrow still sees further, wide still costs more. Evolution had pushed fov to the 0.8 floor ("spinning radar"), getting both longer range and cheaper eyes.
- Tests: 3 new in `tests/test_places.cpp`; `the_sight_cone_gene_...` now expects equal upkeep for a narrow cone.

## Milestone 2.6 Pass 2: place memory, learning by watching, longer lives (save format v21)

Patrick's choices: only two new switches (`place_memory`, `social_learning`); lifespan and `tool_reward` are plain settings; 3 memory slots, not inherited, fading; short tests only.

- **Place memory** (`place_memory`, `core/src/place.cpp`). `Creature::place` holds three spots (x, y, salience): **home** (slot 0: resting with enclosure ≥ 0.4, or by a fire while cold; a newborn starts with its birthplace at `place_birth_salience` 0.6), **meal** (slot 1: eating, or drinking while thirsty), **danger** (slot 2: burnt, freshly bitten, or below frost temperature). An experience pulls the spot toward here by strength / (salience + strength) and lifts salience to at least its strength. Spots are kept in world coordinates, so they move with the body exactly (path integration); they drift `place_drift` 0.03 units per unit walked in a direction that wanders every 4 s (a hash, not the world RNG), and fade with time constant `place_fade_days` 3 (forgotten below 0.02). Never inherited.
- **Senses 85–93 (94 of 96 used):** per slot left, right (salience × side lean, behind counts fully on its side, like water) and near (salience / (1 + distance / `place_near` 10)). The brain decides what to do with them.
- **Learning by watching** (`social_learning`, `World::imitate`, `Brain::imitate`). A learner whose nearest seen creature is within `social_range` 8 and related: if that one eats while holding something and the watcher holds nothing, the watcher's links into *grab* are pushed toward "on" in its own present context (Hebbian, normalized by the context's size, `social_rate` 0.2 per second watched; a meal counts as half a second); if it wears something and is warmer than the (cold) watcher by 0.15, or eats, the same for *wear*. × kinship × plasticity × age weight (1 until maturity, fading to `social_adult` 0.25 at twice that). It reads only state that deciding does not write, so 1 vs 4 threads stay identical. `Creature::imitated` counts seconds watched.
- **Multi-timescale traces** (`trace_leak_match` 1, `trace_slowest_s` 20): a hidden neuron's learning trace lasts as long as its own memory (1 / leak ticks), at least `learn_trace` and at most 20 s (`trace_keep()` in `brain.cpp`). Direct sense links keep `learn_trace`. Gentle plasticity on `w_in`/`w_rec` was left out: it would add ~22 KB of learned weights per creature and a second learning pass per tick.
- **Steady grip** (`explore_while_holding` 0): no random exploration on *grab* while holding something, nor on *wear* while wearing something, so learners stop dropping working tools by chance. Empty-handed they explore as before.
- **Longer lives:** `lifespan_days` 5 → 10 (a full year), `maturity_days` 0.5 → 1, `tool_reward` 0.12 → 0.2. Loaded worlds still on the old values move to the new ones.
- **Stats and charts:** `places_known`, `home_known_share`, `near_home_share` (of creatures with a home, share within 10 units of it: the camp-return signal), `danger_known_share`, `imitation_rate`, `mean_lifespan_days` (new window counter `win_death_age_s_`). New chart *Places and learning by watching* (Social tab); the brain inspector shows the remembered places. Live page: *Place memory* and *Learning by watching* checkboxes. `veldt_bench` takes `place_memory`, `social_learning` and the new knobs as overrides.
- **Not built:** Patrick's "maybe" (fewer fire and wolf deaths in tiny populations). Fire spread already depends on fuel, dryness and wind; any version that looks at population size would be balancing, not physics, so it stays open.
- **Save format v21.** `snapshot_v20.hpp` freezes v20; Config, StatsSample and Creature gained fields at the end (prefix copy), Genome and Brain are unchanged (mutation keeps spare sense columns at zero). Fixture `tests/data/world_v20.veldt`. Tests: `tests/test_places.cpp`; three older tests pin `maturity_days` 0.5 because their scripted creatures cannot wait a full day without food.

## Milestone 2.6 Pass 1: bigger zoned land, renewable materials and wearing (save format v20)

Step 0 (diagnosis, run on v19 before any change; 4 fresh `reseed=0` worlds to day 45): three of four died out (days 9, 33, 33). About 75–80% of deaths were starvation (a quarter of them children) while 600–3,000 pellets lay about; each winter halved the population or worse, and a summer wildfire or a few wolf kills finished off the 15–25 left. No deaths were from frost itself (cold shows up as faster starvation). Patrick picked "food keeps in the cold" (below); a small, physical version of "fewer fire and wolf deaths in tiny populations" is still open.

- **Object spatial index (committed first, hash-identical to v19).** A 4-unit grid of object indices kept exact while objects move (`object_index.cpp/.hpp`, `World::objects_near`). Grab, shove, separation, wolves against piles, `wedged()`, `shelter_at`, the object senses and the nut/spark loops query it; candidates come back in index order where order matters, and the movers fall back to the plain scan if a body is pushed more than 1 unit mid-loop, so results are bit for bit the same. `find_object` is a binary search by id. `World::set_object_index(false)` runs the old scans (`tests/test_object_index.cpp`). Checked against the v19 build on Patrick's day-200 world (4 days), a day-131 world (2 days) and fresh seed 77 (6 days): same hashes, ~20% faster on mature worlds.
- **220 × 220 fresh worlds.** `Config::world_size` 220 (saved worlds keep 160). Area-tied counts scaled ×1.9: patches 13, ponds 13, food rates 76 → 36 a second, initial/max food 2,800/5,700, stones 170, branches 75, fruit and nut trees 19/15 (max 75, fruit 45), wolves 7–22, grazers 15–22, soil grid 44, fire grid 88. Founders 220 and the cap 700 (raised less, to keep ticks cheap).
- **Food keeps in the cold** (`food_cold_keep` 0.6): pellets age ×(1 − 0.6 × chill), so in midwinter they last about 2.5× longer.
- **Stone outcrops** (`stone_outcrops`, `outcrops` 9, `outcrop_share` 0.7): most stones lie in clusters on the highest of several candidate spots, 30+ units apart.
- **Renewable wood** (`renewable_wood`): grown trees shed branches (`windfall_rate` 0.25 a day × (0.5 + wind)), only while fewer than `windfall_cap` 3 lie within 6 units and fewer than `max_branches` 150 lie about; a tree that dies of age or drought leaves 2–4 branches. Fire still burns them.
- **Insulation** (`PhysicalProps::insulation`), **pelts** (`obj::kPelt`, 0.85) and **fibre** (`obj::kFiber`, 0.45). Pelts drop only from kills: a wolf killed by creatures, a grazer killed by creatures or by wolves (not from starving or old age). A raw pelt rots in `pelt_rot_days` 1.5 lying about (half as fast in use); worn or carried it cures over `pelt_cure_days` 1; a cured pelt wears out over `pelt_wear_days` 25 in use or `pelt_cured_days` 18 on the ground (×0.6–1.4 with soil moisture). Fibre is shed near trees (`fiber_rate` 0.5 a tree a day × lushness, max 40), burns like tinder (20 s) and crumbles in 3 days (6 in use). `Object::cure` and `Object::condition` are saved.
- **Narrow coat** (`coat_band` 0.25, `coat_band_days` 30): the coat gene's warmth is scaled from the old full band down to a quarter over the first 30 days (the 3-year winter ramp); a world from before v20 starts easing in the day it is loaded (`coat_band_from_day`).
- **Wearing** (`wearing`, `out::kWear`, 10th output). Wear on with something in the mouth moves it onto the body; with an empty mouth it takes up the nearest loose thing at the feet; off drops it behind. Worn things follow the body (`held_by` stays the wearer, `Creature::worn` holds the id), cost `wear_cost` 0.15 × mass energy a second, add `wear_warmth` 0.45 × insulation to the body's target temperature and slow heat loss by up to `wear_heat_hold` 0.5. The same warmth makes summer hotter and thirstier. Live page: *Wearing* checkbox.
- **Senses (85 of 96 used):** 81–82 soft (insulating) loose things in sight by side, 83 own worn insulation, 84 the nearest seen creature's worn insulation.
- **Stats and charts:** `branches`, `pelts`, `fibers`, `stones_in_piles`, `pelts_dropped`, `wearing_share`, `mean_worn_insulation`, `coat_band`. New chart *Wearing and materials* (Tools & land) with wearing split into winter and summer; `veldt_bench` prints a `wear:` block and takes the new knobs as overrides.
- **Viewer:** pelts (brown hides), fibre (pale tufts), and a coloured cloak ring around a creature wearing something; the brain inspector shows the new senses and the Wear output.
- **Save format v20.** `snapshot_v19.hpp` freezes v19; `convert_v19.hpp` widens genomes and brains to 10 outputs with a wear bias of −2 (converted creatures wear nothing until mutation or learning finds it) and zero weights on the new sense columns. v14–v19 worlds and v15–v19 families still load. Fixtures `tests/data/world_v19.veldt`, `family_v19.vfam`. Tests: `tests/test_wearing.cpp`, `tests/test_object_index.cpp` (165 in all).

## Viewer, charts and speed polish (Milestone 2.5, still save format v19)

Viewer and live-server only. No change to physics, difficulty, determinism or the save format (151 tests pass unchanged; the sim thread still calls `World::step()` the same way, only how many ticks it runs per wall-clock slice changed).

- **Speed: a target, and feedback on what is reached.**
  - The 1× / 5× / 20× / Max buttons became a **speed slider** with steps 1, 2, 3, 5, 10, 20, 30, 50, 100, 200× and Max. Keys: `[` or `-` slower, `]` or `+` faster, space pauses.
  - Under it, a small meter and one line say what is happening: *Keeping up: 20× · a day takes 6 s*, or *Reaching 45× of the 50× asked for*, or *Max: about 140× right now*.
  - The server measures the speed reached over half-second windows and smooths it over a few seconds (`achieved_speed`), and also measures how fast the computer could go right now from the time spent stepping (`capacity_speed`, plus `ms_per_tick`). Both start afresh when the target changes or the world pauses, so Max no longer swings from frame to frame.
  - **No lurching when the computer can't keep up.** A target-speed slice now runs at most ~50 ms of ticks before publishing a frame, owes at most a tenth of a second of backlog (older backlog is dropped, not raced through later) and skips its rest while ticks are still owed. Before, a target above what one core could do ran 0.25 s of ticks in one go and published 2–4 frames a second.
  - **When Multi-core helps:** a hint appears only when the computer is the limit (Max, or the reached speed falls short of the target) and Multi-core is off, and suggests turning Multi-core off when one core would easily keep up (≤20× with 4× headroom). On a copy of a day-131 world (about 50–75 creatures) one core reached ~91× and four ~126×.
- **Charts: fewer lines, clearer tabs.**
  - Tabs are now *Overview*, *Survival*, *Social*, *Bodies*, *Tools & land*, *Fire & plants* and *All*. The chosen tab is remembered in the browser.
  - Overloaded charts were split: calls into *Calls* and *How calls sound*; family, mates and species into their own chart; learning out of the body chart; growing young out of shelter; fire into *Fire in the land* and *Living with fire*.
  - New: **Births and deaths** (Overview) and **What creatures die of** (Survival: wolves, cold, thirst, fire, and hunger/age/wounds as the remainder of all deaths).
  - Each chart opens with at most 4–5 main lines. Lines marked extra start hidden (greyed-out pill, one click shows it); what you show or hide is remembered per chart, and *Reset* returns to the main lines.
  - Lines with no data yet (all empty or zero) are left out and named under *Nothing yet*.
  - One rule for units and smoothing: counts of things alive are drawn raw, events are totals over the last simulated day ("a day"), and shares and averages are smoothed over one window that widens on long runs (±6 samples, or about n/240 on longer histories). Labels say %, "a day" or "×100"; *feeling cold* is now a share of the population so it no longer squashes the shelter lines.
  - Charts on hidden tabs are not redrawn every 2 s, and hover finds the nearest sample by binary search, which keeps long runs light.
- **General viewer polish.** Controls grouped into *Watch* and *World* rows; notices (family saved, backup saved, world loaded) also pop up briefly at the bottom of the page instead of only in the Worlds card; the browser tab title shows the day and how many are alive; `Z` zooms on the selected creature and `Esc` clears it. The replay page uses the same charts.

## Engine speed and backup UX (Dec 13, still save format v19)

No change to physics, difficulty or the save format; every world runs bit for bit as before (checked by `World::hash()` on a fresh seed-1008 world and a copy of Patrick's day-200 world, 1,500–3,000 ticks each).

- **Optional multi-core think (`World::set_threads(n)`, runtime only, not in Config).** With n > 1 and at least 16 creatures, the think phase runs on a small persistent thread pool (`core/src/parallel.cpp`, no threads created per tick):
  - the obstacle grid for sound (and its wedged flags) is built first, so sensing only reads the world;
  - each creature's sense noise and, for learners, its 9 exploration draws are taken from `rng_` first, in creature order, exactly as the one-thread loop takes them;
  - sensing runs for everyone at once; `sound_transmission()` keeps its visit stamps per thread (`thread_local`), so nothing shared is written;
  - deciding (brain step, learning, outputs) runs in waves: the one sense that reads another creature's fresh decision (whether the nearest creature in sight rests: an earlier creature in the list has already decided this tick, a later one has not) is honoured by letting a creature decide in the wave after the creature it saw.
  - **Result:** the same world as one thread, bit for bit (`tests/test_threads.cpp`: 360 ticks of a busy 150-creature world with learning, wolves from day 0, fire, shelter, stone rings and calls at 1 vs 4 threads; a v18 fixture at 3 threads; save at 4 threads and resume at 1).
  - **Speed (M-series MacBook, short runs):** fresh 150-creature world (seed 1008, first 1,500 ticks) 1.24 → ~0.5 ms/tick (≈2.5×); a copy of Patrick's day-200 world (72 → 97 creatures, 3,000 ticks) 0.52 → ~0.35–0.40 ms/tick (≈1.3–1.5×). Little gain past 3–4 threads: acting, collisions and body upkeep stay on one core.
  - **Where:** the live page's **Multi-core** checkbox (off by default; uses up to 4 cores), `veldt_headless --threads N`, `veldt_bench ... threads=N`.
- **Shared wedged flags.** `World::refresh_wedged()` computes `World::wedged` for every object with one sweep along x. Sound's obstacle grid uses it every tick, and `shelter_at()` uses it during the metabolism pass and stats (where nothing moves), instead of a scan over all objects and trees per nearby stone. Shoving and collisions still ask `wedged()` live, because objects move during those passes. On today's worlds this barely shows (few stones lie within enclosure range of a body); the main single-core cost found in a profile is the grab/shove scans in `act_hands`.
- **Reusable sound buffers.** `build_occluders()` keeps its wedged, cursor and stamp buffers between ticks instead of allocating them every tick.
- **Backups (live page, *Worlds & backups*):**
  - **Save backup** writes a snapshot of the running world under a name you choose (default `seed-<seed>-day-<day>`) as a new `.veldt` file next to `world.veldt`; it never overwrites a file and the world keeps running.
  - **Delete** next to each backup, after a confirmation. The server only deletes plain `.veldt`/`.veldt.bak` file names in the world's folder and never the active `world.veldt`.
  - **No backups of dead worlds.** *Start new world* and *Load* keep the current world as `world-before-day-N.veldt` only if anyone is alive in it; a world that has died out is discarded. The confirmation dialog and the notice say which will happen.
- 149 tests.

## Shade, smooth shelter, felt relief and safe founding years (Milestone 2.3c, save format v19)

Driven by a 12-seed `reseed=0` check on v18: 0/12 reached day 100 (10-seed mean 22.6 days), 0/12 ever built an enclosure, and every lineage was pinned between thin coats (freezing in Hard Winters) and thick coats (overheating → 3× summer thirst). Pure physics fixes; wolves, food rates, the thirst clock and normal winters are untouched.

- **Real shade in summer (`shelter.cpp`).** `World::ShelterHere` gains `shade` (0..1): a tree crown shades 0.65 underneath, fading out over 1.5 units past its edge; a trunk within enclosure range adds 0.15; an enclosure adds up to 0.6 (combined as shares of sun let through). `felt_temp` subtracts `shade_cooling` (0.7) × shade × light × max(0, ambient), so shade cools only in warm daylight and never makes a cold night colder. Midsummer noon under a crown feels ~0.3 cooler. Creatures already feel this through `in::kAmbientTemp` (felt temperature), so no new sense was needed.
- **Enclosure warmth only when it's cool.** An enclosure's trapped warmth is full at ambient ≤ 0 and fades to nothing at 0.5, so a stone nook helps year-round instead of baking its occupant in midsummer. `enclosure_warmth` 0.2 → 0.28 (worlds on 0.2 move on load).
- **Smooth enclosure curve.** Each of the 8 sides is now closed by a share: a loose stone or branch closes 0.85 of each side its body reaches into (one, or two when it straddles a boundary), one wedged into a pile or against a trunk closes all of it, a trunk closes its one or two sides fully. Enclosure = min(1, (closed sides / 7)^1.3): one loose stone ≈ 0.07, two ≈ 0.16, four ≈ 0.4, a full loose ring ≈ 0.96. (Before: `(n − 2) / 5` over whole sides, zero for one or two.) The `sheltered_call_muffling` split stays at enclosure ≥ 0.5 (about 4 closed sides, 4.5 before).
- **Felt relief for learners (`body.cpp`).** A thermally stressed body (below −0.3 or above 0.5) feels `thermal_comfort_reward` (0.5) × the stress it just lost each tick through `brain.feel()`, negative when it gets worse, zero while comfortable. Recovering from a full 0.5 of stress is worth about 0.25 in total, spread over tens of seconds: far below a meal per tick, but enough for plastic brains to discover shade, windbreaks and fires within a life.
- **No hard years while founding (`world.cpp`).** Hard Winters and Droughts are only rolled from `hard_year_from_year` (3, i.e. day 30, when the winter ramp reaches full strength), not from year 1.
- **2.3b nitpicks.** The `Sound through obstacles` comment in `config.hpp` shows the real multiplicative damping formula. `add_object`, `add_tree` and `add_creature` invalidate the sound obstacle grid, so `sound_transmission()` sees them on the same tick. *Sheltered calls muffled %* has its own colour (teal) on the *Calls, family and mates* chart. `veldt_bench` prints `exposed_call_muffling` with `%5.2f` and takes `shade_cooling`, `thermal_comfort_reward`, `enclosure_warmth`, `heat_trap` and `hard_year_from_year` overrides.
- **Speed:** about 8% slower per tick on a 58-creature world (stones near a body now check whether they are wedged).
- **Save format v19:** only Config grew (`shade_cooling`, `thermal_comfort_reward`, `hard_year_from_year` at the end), so v18 worlds convert by prefix copy; v14–v17 chain through as before. Genome and Brain are unchanged, so family files need nothing. Fixture `tests/data/world_v18.veldt`. 146 tests (`tests/test_shade.cpp`). Not benchmarked (Patrick runs his own 10-seed sweep).

## Call tone and sound through obstacles (Milestone 2.3b, save format v18)

- **Calls have a tone.** A 9th actuator, `tone` (tanh, −1 smooth whistle .. +1 harsh, pulsed call), sets every call's timbre. Tone has no effect on range or cost, so calls are free to evolve different meanings (say "wolf!" vs "where are you?") at the same distance. Listeners hear it through a new sense `in::kHearTone` (slot 80, `kUsedInputs` 81). Converted brains start with zero tone weights: their calls sit at neutral tone 0 and they ignore heard tone until mutation or learning finds it.
- **Sound is muffled by what lies in the way.** Every heard call (creatures, wolves and the stats share `World::heard_loudness_at()`) is multiplied by `exp(−damping × diffraction(pitch))`, with damping summed along the straight line from caller to listener:
  - loose objects by their physical properties (`mass × (0.4 + 0.6 hardness) × (1 + 0.5 length)`, so a stone ≈ 1, a branch ≈ 0.5, a fruit ≈ 0.1), ×1.8 when wedged into a pile;
  - tree trunks 1.4, passing under a crown 0.15;
  - other creatures' bodies 0.15 each (the caller's and listener's own don't count);
  - hills: 0.6 per unit a crest rises above the line between the two heads (0.6 units above the ground).
  - **Pitch-dependent diffraction:** the damping is scaled from 0.35 for the deepest call to 1.6 for the shrillest. One stone between caller and listener lets ~70% of a deep call through but ~18% of a shrill one. A shrill call inside a ring of touching stones reaches kin inside at full loudness, and a wolf 9 units outside hears about 5% of what it would hear in the open. All knobs live in Config "Sound through obstacles" (`occlusion`, `occl_*`).
- **Pitch and tone fade with loudness.** The heard pitch and tone are scaled by `min(1, 2 × loudness)`, so a call at the edge of hearing fades smoothly to 0 instead of snapping between ±1 and 0 (and no longer tops the inspector's strongest senses).
- **No learning on silent call qualities.** While a creature isn't calling, its pitch and tone exploration noise lays down no learning traces, so unrelated rewards don't drift pitch or tone weights.
- **Deep calls give you away.** `call_range_low` 46 → 58 units, well past the 40 units wolves smell prey at; worlds still on 46 move to 58 on load. (Survival and difficulty defaults are otherwise unchanged.)
- **Faster hearing.** A list of this tick's callers replaces the hash scan over mostly silent creatures, and the distance is computed once per heard call. Obstacles sit in a 4-unit grid rebuilt once per tick (derived, never saved) and each call walks only the cells its line crosses. With occlusion on, a 116-creature world runs about 25% slower per tick than v17.
- **Small fixes.** `Brain::learned_amount()` averages over the senses that exist (`kUsedInputs`), not spare zero columns. `Config::hearing_range` is marked reserved (unused since v17, kept for the save layout).
- **Stats and viewer.** `mean_call_tone`, `near_wolf_call_tone` (0 smooth .. 1 harsh, −1 no sample), `sheltered_call_muffling` and `exposed_call_muffling` (share of a call lost to obstacles at half its range, for callers in an enclosure vs not). The *Calls, family and mates* chart adds tone, tone near wolves and sheltered muffling. Call rings are solid for smooth calls and broken, shimmering dashes for harsh ones; the inspector shows the tone output and "Heard a smooth/harsh call"; the creature card says how it is calling. `replay.html`'s legend and chart copy now match `live.html`. `veldt_bench` takes acoustics overrides (`call_*`, `occl_*`, `occlusion=0`) and prints a `calls:` table per third.
- **Save format v18:** v17, v16, v15 and v14 worlds load (v14 → v15 → v16 → v17 → v18), and v17, v16 and v15 family files convert. Fixtures `tests/data/world_v17.veldt`, `family_v17.vfam`. 138 tests (`tests/test_sound.cpp`).

## Acoustics and communication (Milestone 2.3, save format v17)

- **Calls have a pitch.** A new 8th actuator, `pitch` (0 deep .. 1 shrill), sets every call's pitch continuously. A deep call carries up to 46 units and costs 1.4× the call price; a shrill call fades out by 14 units and costs 0.6×. Loudness falls off linearly to the pitch's range. A mid-pitched call carries 30 units at the old price, so converted brains (whose pitch weights start at zero, i.e. mid pitch) behave as before.
- **Listeners hear the pitch.** New sense `in::kHearPitch` (slot 79): the pitch of the loudest call heard, −1 deepest to +1 shrillest, 0 when nothing is heard. Ears by side, kin-call and the rest of hearing are unchanged. Senses widened to 96 columns (80 used) to leave room for later senses.
- **Wolves hear calls.** Wolves use two spare inputs (`win::kHearLeft/Right`) and hear creature calls by side under the exact same pitch and range rule (`World::heard_loudness`). New wolves start with a small pull toward calls (turn ±2.5, a little more pace), which loaded wolves also get. A deep call that reaches distant kin also reaches distant wolves; a shrill one only reaches wolves that are already close. Nothing tells a creature when to call or at which pitch.
- **Brain fixes from 2.2.** The learned value guess no longer reads the per-tick noise sense (it made the surprise signal flicker), and its weights fade gently (`learn_forget`) like the learned actor links. Random founders are now about 80% instant neurons, with the rest spread from 1 s to 30 s memories (was about half slow), so Day-0 brains aren't sluggish.
- **Viewer:** call rings are tinted and shaped by pitch (wide, slow, amber rings for deep calls; tight, quick, violet rings for shrill ones). The *Calls, family and mates* chart adds mean call pitch, pitch of calls near wolves, and the share of wolves hearing a call. The brain inspector shows the pitch output and the heard pitch.
- **Save format v17:** v16, v15 and v14 worlds load (genomes and brains widened to 8 outputs and 96 senses); v16 and v15 family files convert. 128 tests.
- **Benchmark:** fresh `reseed=0` worlds still die out (days 13–42, mean 21.5 vs 20 for v16); the two brain fixes made no measurable difference to founding survival.

## Longer-horizon brains (Milestone 2.2, save format v16)

- **Leaky, multi-timescale neurons.** Each hidden neuron has an evolvable blend rate `leak` in (0, 1]: `h = (1 - leak) h + leak tanh(a)`. Leak 1 is the old instant neuron; small leaks hold their state for seconds (time constant ≈ 1 / (leak × 30 Hz), down to 60 s). New random brains get a log-spread mix from instant to ~30 s; leak mutates in log space (`mut_leak_sigma` 0.3). Converted worlds keep leak 1, so their brains behave as before.
- **Learned value (dopamine-like surprise).** The running-average reward baseline in `Brain::learn()` is replaced by a linear value guess `V(h, x)` over the creature's own raw hidden state and senses, trained online by TD(λ) (`value_gamma` 0.997, `value_lambda` 0.95, normalized step `value_rate` 0.05, V clamped to ±10, weights to ±4, NaN-guarded). The surprise `delta = r + γ V_now − V_prev` gates the Hebbian change to `dw_out`/`dw_direct` via `tanh(delta × learn_gain)`, so a step that makes food likelier is credited when it happens. V starts at 0 at birth and is never inherited. Learning now runs just after each brain step.
- **Room to grow.** `kMaxHidden` 24 → 40.
- **Evolvable sight cone.** `Genome::fov` (start 2.4 rad, 0.8–4.5). The same eyes over a wider cone see less far: range = vision × (2.4 / fov)^0.25, and upkeep = vision_cost × vision × (fov / 2.4)^0.25. Narrow, far-seeing hunters and wide, short-sighted watchers can both evolve. Fire glow uses the creature's own cone.
- **Biting eased.** `bite_cost` 0.55 → 0.30 (the 0.75× biting speed stays); worlds still on 0.55 (or 0.1) migrate on load.
- **Stats & viewer:** `mean_fov`, `mean_memory_s`, `slow_neuron_share` in stats; *Bodies & genes* chart adds sight cone and neuron memory; the creature card shows sight range, cone and neuron memory; the live brain inspector shows each neuron's time constant (outlined if slower than 1 s), the value guess and the current surprise. The selected creature's wedge uses its own cone and range.
- **Save format v16:** v15 and v14 worlds load (genomes and brains re-laid out for 40 neurons); v15 family files convert on load. `veldt_bench` prints a `brains:` line.
- **Benchmark:** fresh `reseed=0` worlds still die out (day 6–49, 0 of 8 reach day 60), worse on average than v15; cause not yet isolated.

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
- **Viewer & benchmarks:** Flames, ash, torches, *Fire* toggle, *Strike lightning* button, *Fire & plants* chart tab, and multi-seed learning/fire benchmarks.

## Shelter and watching others (save format v13)

- **Windbreaks & trapped heat:** Upwind stones, branches, trees, and hills cut wind chill; nearby objects/hills closing multiple sides slow cooling and trap warmth.
- **Harsher winters:** Colder winter nights and frost damage make cold a real selective pressure.
- **Senses (74/80 used):** Felt temperature and felt wind where standing; nearest visible neighbour's held properties (hardness, length, edibility), eating, and resting.
- **Benchmark:** Added `veldt_bench` for multi-seed runs.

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
