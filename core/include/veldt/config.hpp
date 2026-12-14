#pragma once
// Every tunable number of the simulation lives here, so experiments are just
// different Config values. Units: world units, seconds, energy points.

#include <cstdint>

namespace veldt {

struct Config {
    uint64_t seed = 1;

    // --- Time -------------------------------------------------------------
    float ticks_per_second = 30.0f;   // fixed timestep, dt = 1 / ticks_per_second
    float seconds_per_day = 120.0f;   // one simulated "day"

    // --- World ------------------------------------------------------------
    // Since v20 fresh worlds are 220 x 220 (1.9x the area of the old 160
    // map). Every count and rate tied to area below was scaled with it
    // (patches, ponds, food, stones, branches, trees, wolves, grazers, soil
    // and fire grids) so encounter rates stay as they were; founders and the
    // population cap were raised a little less, to keep the cost per tick
    // down. Saved worlds keep the values they were made with.
    float world_size = 220.0f;        // square arena with walls (160 before v20; saved worlds keep theirs)

    // --- Food -------------------------------------------------------------
    // Food grows in fertile patches that drift around and wax and wane, so a
    // fixed route never stays good. A small share falls anywhere.
    int   patch_count = 13;
    float patch_radius = 12.0f;
    float patch_drift = 0.25f;        // max drift speed of a patch centre
    float season_days = 4.0f;         // period of each patch's richness cycle
    float background_food_share = 0.15f;
    // Curriculum: plenty of food at first so random brains survive long
    // enough for selection to start, then scarcer.
    float food_rate_start = 76.0f;    // pellets per second at day 0
    float food_rate_end = 36.0f;      // pellets per second after the curriculum (22 before v14; 19 on the 160 map before v20)
    float curriculum_days = 8.0f;
    float food_energy = 12.0f;
    float food_lifetime_days = 1.5f;
    int   initial_food = 2800;
    int   max_food = 5700;

    // --- Seasons ------------------------------------------------------------
    // A year of spring, summer, autumn and winter. Food grows fastest in
    // summer and slowest in winter, and winter cold burns extra energy. Some
    // years bring a drought (a poor summer) or a hard winter. Averaged over a
    // year the food supply is unchanged, so seasons add booms and crashes,
    // not a poorer world.
    bool  seasons = true;
    float year_days = 10.0f;
    float season_strength = 0.45f;    // food: x(1 + this) in midsummer, x(1 - this) in midwinter
    float winter_cold = 0.15f;        // extra metabolism share in midwinter
    float hard_year_chance = 0.3f;    // each year: chance of a drought or a hard winter
    float hard_year_factor = 0.5f;    // food multiplier on top during a drought summer or hard winter

    // --- Water, day and night, body temperature ------------------------------
    // Features added after a world began fade in over feature_fade_days from
    // the day they arrived, so an old world's creatures can adapt.
    float feature_fade_days = 8.0f;
    bool  water = true;
    int   pond_count = 13;
    float pond_radius_min = 5.0f;
    float pond_radius_max = 9.0f;
    float thirst_days = 1.0f;         // full to empty hydration, before food moisture
    float plant_moisture = 0.03f;     // hydration from one plant pellet (fruit: 15x)
    float drink_rate = 0.6f;          // hydration per second while drinking
    float dehydration_dps = 1.5f;     // health lost per second when dry
    float wade_factor = 0.5f;         // speed multiplier in water (wolves too)
    bool  day_night = true;
    float night_vision = 0.45f;       // creatures' and grazers' sight at darkest, as a share
    float wolf_night_vision = 0.85f;  // wolves see better in the dark
    bool  temperature = true;
    float body_heat_rate = 0.06f;     // how fast body temperature follows its target, per second
    float huddle_warmth = 0.15f;      // per touching neighbour, up to 3
    float cold_cost = 0.35f;          // extra metabolism share per unit of chill below -0.3
    float heat_thirst = 2.0f;         // extra thirst share per unit of heat above 0.5

    // --- Terrain ----------------------------------------------------------------
    // Rolling hills made from the world seed (so an old world gets the same
    // hills every time it loads). Climbing is slow, high ground is colder
    // and grows less food, ponds lie in the valleys.
    bool  terrain = true;
    float terrain_cell = 45.0f;       // typical hill spacing
    float hill_height = 6.0f;         // height of the tallest hills, in world units
    float climb_factor = 0.6f;        // speed lost per unit of slope (gained going down)
    float altitude_cold = 0.35f;      // outside temperature drop at the top
    float altitude_barren = 0.5f;     // share of food that fails to grow at the top

    // --- Fat and stamina ------------------------------------------------------
    float fat_share = 0.6f;           // fat store size as a share of energy capacity
    float fat_store_above = 0.9f;     // energy share above which surplus turns to fat
    float fat_rate = 2.0f;            // energy per second moved into or out of fat
    float fat_burn_below = 0.3f;      // energy share below which fat is burned
    float sprint_bonus = 0.15f;       // extra top speed while stamina lasts
    float stamina_drain = 0.25f;      // per second at full sprint
    float stamina_regen = 0.12f;      // per second when not sprinting (double when resting)

    // --- Diet -------------------------------------------------------------------
    // The diet gene runs from 0 (plants only) to 1 (meat only). Plant energy
    // x (1.1 - 0.5 diet), meat energy x (0.3 + 0.7 diet).
    float meat_energy = 24.0f;        // a meat pellet, before the diet factor

    // --- Loose objects --------------------------------------------------------
    bool  objects = true;
    int   stone_count = 170;
    int   branch_count = 75;
    float fruit_rate = 0.15f;         // fruit falling per second, near water
    int   max_fruit = 75;
    float fruit_energy = 30.0f;       // plant energy in one fruit
    float carry_cost = 0.15f;         // energy per second while holding something
    float throw_speed = 6.0f;         // added to the thrower's own speed
    float stone_hit_damage = 12.0f;   // at throw speed
    float held_stone_bite = 2.0f;     // bite damage multiplier holding a stone
    float branch_reach = 1.2f;        // extra bite reach holding a branch
    float head_down_hearing = 0.3f;   // share of wolf sense behind you while eating

    // --- Species ----------------------------------------------------------------
    float species_distance = 0.62f;    // genome distance that splits a species (link-topology part ranges 0..2)
    int   census_every_ticks = 900;   // every 30 simulated seconds

    // --- Population -------------------------------------------------------
    int  initial_creatures = 380;
    int  min_creatures = 45;          // below this, reseed from the hall of fame
    bool reseed = true;               // false: no refilling, so the creatures can die out
    // Founding families of a world started from saved families (up to 4),
    // shown by name. Empty names: a normal world.
    char family_names[4][32] = {};
    int  max_creatures = 700;         // reproduction fails above this
    bool heredity = true;             // false = control run: offspring get random brains
    int  hall_of_fame_size = 48;

    // --- Body -------------------------------------------------------------
    float max_speed = 5.0f;           // units/s at speed gene 1
    float turn_rate = 3.5f;           // rad/s at full turn
    float base_radius = 0.8f;         // at size gene 1
    float energy_capacity = 100.0f;   // at size gene 1 (scales with size^2)
    float base_metabolism = 1.0f;     // energy/s at size 1 (scales with size^1.5)
    float neuron_cost = 0.004f;       // energy/s per active hidden neuron (was 0.015)
    // v23: every link in the brain costs a little upkeep, so links that do
    // nothing useful are pruned by selection rather than by a decay rule.
    float synapse_cost = 0.0015f;     // energy/s per link
    float vision_cost = 0.01f;        // energy/s per unit of vision range
    float move_cost = 0.8f;           // energy/s at full thrust, size 1, speed 1
    float bite_cost = 0.30f;          // energy/s while biting (0.1, then 0.55 until v16); biting also slows you
    float rest_factor = 0.5f;         // metabolism multiplier while resting
    // A full year (10 days) since v21 (5 before) and a longer childhood (1 day,
    // 0.5 before): a creature lives through a winter, and there is time to
    // learn from elders. Worlds on the old values move to these on load.
    float lifespan_days = 10.0f;
    float maturity_days = 1.0f;
    float fov = 2.4f;                 // radians, split into kSectors vision sectors
    float scent_range = 20.0f;

    // --- Health ------------------------------------------------------------
    float health_capacity = 100.0f;   // at size 1 (scales with size^2)
    float health_regen = 2.0f;        // health/s (doubled while resting)
    float regen_energy_cost = 0.5f;   // energy per point of health regrown
    float creature_bite_dps = 12.0f;  // damage per second a biting creature deals to a wolf (scales with size)

    // --- Calls ---------------------------------------------------------------
    // A creature can call (the signal actuator). Others hear calls with two
    // ears, so they can tell the direction, and sense whether the caller is
    // family. Calling costs energy, so it only lasts if it pays.
    float call_cost = 0.3f;           // energy/s at full loudness (x the pitch factor since v17)
    // Reserved: unused since v17 (calls carry by pitch, call_range_*), kept
    // only so the saved Config layout stays the same.
    float hearing_range = 30.0f;

    // --- Wolves -------------------------------------------------------------
    // Background predators on small brains. They arrive once the creatures
    // have had a few days to get going, and the hall of fame keeps at least
    // min_wolves around so neither side wipes the other out for good.
    bool  wolves_enabled = true;
    float wolves_from_day = 3.0f;
    // v23 ecological wolves: only a small floor comes in from the edge, and
    // slowly; any more must be born to wolves that hunted well.
    int   min_wolves = 2;
    int   max_wolves = 22;
    float wolf_reseed_interval_s = 180.0f;  // 1.5 days (was 5 s)
    float wolf_radius = 1.1f;
    float wolf_max_speed = 5.5f;      // creatures top out near 5, so a chase is close
    float wolf_turn_rate = 2.5f;      // but wolves turn more slowly
    float wolf_vision = 16.0f;
    float wolf_fov = 3.0f;
    float wolf_capacity = 300.0f;
    float wolf_start_energy = 200.0f;
    float wolf_metabolism = 0.6f;     // energy/s
    float wolf_move_cost = 0.6f;      // energy/s at full thrust
    float wolf_health = 100.0f;
    float wolf_regen = 1.0f;
    float wolf_bite_damage = 30.0f;
    float wolf_bite_cooldown_s = 0.7f;
    float wolf_bite_cost = 0.5f;
    float wolf_kill_energy = 90.0f;   // at prey size 1 (scales with size^2)
    float wolf_repro_energy = 240.0f;
    float wolf_child_energy = 100.0f;
    float wolf_repro_cooldown_days = 1.0f;
    float wolf_maturity_days = 1.0f;
    float wolf_lifespan_days = 8.0f;
    float wolf_mutation_scale = 0.5f; // guardrail: wolves evolve at half the step size
    int   wolf_think_every = 6;       // ticks between wolf brain updates (5 per second)
    int   wolf_hall_of_fame_size = 16;

    // --- Grazers -------------------------------------------------------------
    // Herds of small plant eaters on wolf-sized brains. They compete with the
    // creatures for food, wolves hunt them, and creatures can hunt them for
    // meat. The world keeps between min and max of them.
    bool  grazers_enabled = true;
    float grazers_from_day = 2.0f;
    int   min_grazers = 15;
    int   max_grazers = 22;
    float grazer_radius = 0.6f;
    float grazer_max_speed = 3.6f;
    float grazer_turn_rate = 3.0f;
    float grazer_vision = 10.0f;
    float grazer_fov = 3.0f;
    float grazer_capacity = 60.0f;
    float grazer_start_energy = 40.0f;
    float grazer_metabolism = 0.12f;  // energy/s; they need little
    float grazer_move_cost = 0.08f;   // energy/s at full thrust
    float grazer_health = 25.0f;
    float grazer_repro_energy = 48.0f;
    float grazer_child_energy = 22.0f;
    float grazer_repro_cooldown_s = 60.0f;
    float grazer_maturity_days = 0.5f;
    float grazer_lifespan_days = 6.0f;
    float grazer_kill_energy = 45.0f;  // what a wolf gets from one
    int   grazer_meat_pellets = 6;     // what creatures get from one
    int   grazer_hall_of_fame_size = 16;

    // --- Reproduction -----------------------------------------------------
    // Fewer, better-fed children: a parent must be well fed, gives most of
    // its energy away, and waits between litters. This makes each life last
    // longer (about 2 minutes on average instead of 40 s), so dangers met
    // during a life, like wolves, matter to who gets to breed.
    float repro_energy_fraction = 0.85f; // need this share of capacity to breed
    float child_energy_share = 0.6f;     // share of parent's energy given away
    float repro_efficiency = 0.85f;      // share of that which reaches the child
    float repro_cooldown_s = 40.0f;
    // Mate choice: two creatures that both want to breed and touch have a
    // child together. Each pays half the usual cost, and the child mixes both
    // brains. Breeding alone still works, at full cost. Who to court, and
    // whether to bother, is up to each creature's brain.
    bool  sexual = true;
    float mate_reach = 2.5f;            // gap between bodies that still counts as touching
    float mate_energy_fraction = 0.5f;  // a partner pays half, so it needs only this share of capacity

    // --- Mutation ---------------------------------------------------------
    float mut_weight_prob = 0.05f;    // wolves' and grazers' weights; time constants (per neuron)
    float mut_weight_sigma = 0.3f;
    float mut_weight_reset_prob = 0.005f;
    float mut_body_sigma = 0.05f;
    // Sparse growing brains (v23). Per child: each existing link and bias is
    // nudged with mut_link_prob (sigma mut_weight_sigma); then, each with its
    // own chance, one new link between any sense or neuron and any neuron or
    // action, one link split by a new hidden neuron, one link dropped.
    float mut_link_prob = 0.2f;
    float mut_add_link_prob = 0.45f;
    float mut_split_prob = 0.06f;
    float mut_drop_link_prob = 0.10f;
    float mut_new_link_sigma = 0.5f;  // weight of a new link
    // Founders (v23): uniform random links, no sense or action favoured.
    int   founder_links_min = 25;
    int   founder_links_max = 30;
    int   founder_hidden = 0;          // hidden neurons a founder starts with
    float founder_weight_sigma = 1.0f;
    float founder_bias_sigma = 0.6f;   // output biases (0.3 for the dense v22 brains)

    // --- Stats ------------------------------------------------------------
    int stats_interval_ticks = 300;   // one sample every 10 simulated seconds

    // --- Lifetime learning (save format v9) ---------------------------------
    // Reward-modulated Hebbian learning on the links into the actions. A
    // learner adds small random variations to its actions, and each link
    // keeps a fading trace of "this sense or thought was active while this
    // action was pushed up (or down)". Eating, drinking and having a child
    // feel good, and losing health (a bite, thirst, cold) hurts. Recent
    // traces are strengthened after something better than usual and weakened
    // after something worse. What is learned is not inherited. New fields go
    // at the end of Config.
    bool  learning = true;
    float learn_rate = 2.0f;      // x the plasticity gene
    float learn_trace = 0.985f;   // trace kept per tick (about 2 seconds at 30 Hz; 0.95 before v12)
    float learn_gain = 10.0f;     // how hard a reward counts
    float learn_forget = 0.0002f; // learned changes fade by this share per tick
    float learn_max = 1.0f;       // largest learned change to one link
    float learn_explore = 0.3f;   // size of the random variations a learner tries
    float learn_birth_reward = 0.3f;  // wellbeing felt on having a child

    // --- Trees, nuts and fruit up high (save format v10) --------------------
    // Fruit grows high in trees near water. A little falls by itself; a
    // creature holding a branch can knock more down by biting at the tree.
    // Nut trees drop nuts with hard shells: rich food, but a bite alone does
    // not crack them. Biting with a stone in the mouth does, and so does a
    // thrown stone. (Replaces fruit simply falling near water.)
    bool  trees = true;
    int   fruit_trees = 19;
    int   nut_trees = 15;
    float fruit_grow_rate = 0.04f;    // fruit ripening per tree per second
    int   max_hanging = 6;
    float fruit_drop_rate = 0.0025f;  // chance per hanging fruit per second of falling by itself
    float knock_reach = 1.6f;         // how far past the canopy edge a branch reaches
    float knock_cooldown_s = 0.4f;
    float nut_drop_rate = 0.02f;      // nuts per tree per second
    int   max_nuts_per_tree = 6;      // lying under it
    float nut_energy = 45.0f;         // plant energy in one nut
    float nut_hardness = 0.7f;        // average shell
    float soft_shell = 0.35f;         // force of a plain bite (x body size); cracking odds per strike rise with force over shell hardness
    float nut_life_days = 6.0f;

    // --- Soil and wind (save format v11) ------------------------------------
    // A coarse grid of soil moisture and fertility. Ground near water is
    // wet, hilltops and summers dry it, droughts more so. Fertility is spent
    // by plants growing and returned by dung (where creatures eat) and by
    // food rotting. Plants grow best on wet, fertile ground. A nut that lies
    // uneaten long enough may sprout into a new nut tree with its seed genes,
    // slightly changed: plants evolve too. Wind blows scent downwind and
    // chills exposed ground (hilltops most).
    bool  soil = true;
    int   soil_cells = 44;            // per side
    float soil_update_s = 1.0f;
    float moisture_rate = 0.02f;      // how fast moisture follows the weather, per second
    float pond_wetting = 12.0f;       // how far from a pond the ground stays wet
    float fertility_base = 0.5f;
    float fertility_return = 0.003f;  // drift back toward the base, per second
    float growth_drain = 0.004f;      // fertility a new pellet takes from its cell
    float dung_fertility = 0.003f;    // fertility a meal returns where it is eaten
    float rot_fertility = 0.006f;     // fertility a rotting pellet returns
    int   soil_tries = 3;             // places a plant tries before it gives up
    float sprout_chance = 0.5f;       // for an uneaten nut on ideal ground
    int   max_trees = 75;
    float plant_mutation = 0.05f;
    bool  wind = true;
    float wind_chill = 0.25f;         // body cooling at full wind on a hilltop
    float wind_scent = 4.0f;          // how far scent is carried downwind at full wind

    // --- Tools by physical property, gentle drops, tree turnover (save format v12)
    // Letting go while barely pushing forward and moving slowly sets the
    // object down instead of throwing it.
    float drop_thrust_threshold = 0.35f;
    float drop_speed_threshold = 1.5f;
    // Trees age: past their lifespan each day brings a growing chance of
    // dying. Droughts and very dry soil kill some too; hardy trees resist.
    float tree_lifespan_days = 50.0f;
    float tree_drought_death_rate = 0.03f;  // per day, for a tree with no hardiness
    // Fallen fruit nobody eats may sprout into a fruit tree, while there are
    // fewer fruit trees than the world started with.
    float fruit_sprout_chance = 0.05f;
    // A small immediate reward when a tool works (fruit knocked down, nut
    // smashed by a throw), so learning can link the tool to the meal.
    float tool_reward = 0.2f;   // 0.12 before v21 (worlds on 0.12 move on load)

    // --- Shelter (save format v13) --------------------------------------------
    // Nothing here builds shelter: stones, branches, trees and hills simply
    // block wind on their downwind side, and things close around a body on
    // several sides hold its heat in. Winter nights are colder, winter wind
    // bites harder, and a body that gets too cold loses health.
    bool  shelter = true;
    float windbreak_range = 4.0f;     // how far upwind a blocker shelters
    float enclosure_range = 2.5f;     // how close things must be to enclose
    float enclosure_warmth = 0.28f;   // body warmth added when fully enclosed (0.2 before v19; fades out in hot weather since v19)
    float heat_trap = 0.6f;           // share of cooling slowed when fully enclosed
    float night_cold = 0.25f;         // extra cold at midnight in midwinter
    float winter_wind_chill = 0.3f;   // extra wind chill in midwinter
    float frost_temp = -0.8f;         // body temperature below which cold hurts
    float frost_dps = 3.0f;           // health lost per second per unit below frost_temp

    // --- Exploration that lasts (save format v14) -----------------------------
    // A learner's random variation on each action now drifts smoothly and
    // lasts about this long, instead of being drawn fresh every tick. Fresh
    // noise each tick flicked grab on and off and dropped whatever was held;
    // a lasting variation is a real "try holding on a bit longer". 0 gives
    // the old fresh-each-tick noise.
    float learn_explore_tau = 0.0f;   // seconds
    // Exploration fades as a creature ages and has learned more: young ones
    // try things, old ones mostly do what works. Share kept at the end of life.
    float learn_explore_old = 1.0f;

    // --- Fire (save format v14) -------------------------------------------------
    // Fire is physics, not a rule. Ground carries fuel (dry grass and litter)
    // on a fine grid. Lightning in summer storms, and sparks from a hard
    // object struck on a stone, light dry fuel. Fire spreads to dry, fuelled
    // neighbours, faster downwind, eats its fuel and dies out; wet ground
    // does not burn. Branches burn long, trees can catch and die (hardy
    // ones may survive), stones heat up and stay warm a while. Fire gives off
    // radiant warmth and smoke (carried downwind), burns bodies standing in
    // it, cooks food lying in it (cooked food gives more energy), roasts
    // nuts open, and leaves ash that feeds the soil.
    bool  fire = true;
    int   fire_cells = 88;            // per side (2.5 units each)
    float fire_update_s = 0.25f;
    float fuel_regrow = 0.002f;       // per second toward full, on lush ground (about a year to grow back)
    float fuel_burn_rate = 0.07f;     // fuel burnt per second at full fire (a full cell burns about 14 s)
    float fire_spread = 0.15f;         // how readily flames jump to a neighbour (x flame x tinder^2)
    float fire_wind = 2.5f;           // extra spread downwind at full wind
    float fire_dry_moisture = 0.4f;   // soil moisture at and above which the ground will not burn
    float lightning_rate = 0.015f;    // strikes per second in midsummer storms, x2 in a drought (autumn storms 0.4x, cold spells 0.1x)
    float strike_spark_chance = 0.04f;// per tick a held hard object is struck on a stone
    float spark_ignite = 0.3f;        // chance a spark lights tinder, x dryness x fuel
    float branch_burn_s = 120.0f;     // how long a branch burns in summer heat (about 2.5x longer in midwinter)
    float tree_burn_s = 60.0f;        // how long a burning tree burns in summer heat (longer in the cold)
    float fire_heat_range = 5.0f;     // radiant heat reach
    float fire_warmth = 0.9f;         // felt temperature added at full radiant heat
    float burn_dps = 30.0f;           // health lost per second in full fire
    float ash_fertility = 0.25f;      // fertility returned per unit of fuel burnt
    float smoke_range = 35.0f;
    float stone_cool_s = 240.0f;      // a fire-heated stone cools over about this long
    bool  cooking = true;             // food lying in fire gets cooked
    float cooked_bonus = 0.5f;        // cooked food gives this much more energy, and meat suits plant eaters better
    float burn_up_rate = 0.04f;       // chance per second that food in fire burns to ash

    // --- Seeds carried by creatures (save format v14) ----------------------------
    // A fruit eaten whole carries its seed in the gut; it comes out a while
    // later wherever the creature has wandered, in dung, and may grow into a
    // fruit tree like its parent. So trees whose fruit gets eaten spread.
    // Rich fruit costs its tree more to ripen.
    bool  seed_carrying = true;
    float seed_gut_chance = 0.8f;     // share of eaten fruit seeds that survive the gut
    float gut_min_s = 40.0f;
    float gut_max_s = 200.0f;
    float seed_sprout_chance = 0.3f;  // for a seed in dung on ideal ground
    int   max_fruit_trees = 45;
    float rich_fruit_cost = 0.5f;     // ripening slows by (calories/30)^this

    // --- Childhood (save format v15) ---------------------------------------------
    // A child is born small and grows to its adult body over maturity_days. A
    // small body has less reach, less bite, less speed and less to lose, and
    // it cools and warms faster, so a cold child chills quickly unless it is
    // pressed against others; a relative's warmth counts double for it. A
    // child that bites at a resting or still, well-fed relative suckles, and
    // a well-fed adult that bites at a hungry child of its kin feeds it: the
    // energy passes from body to body with some lost on the way. Nothing
    // makes either of them do it. Creatures a world starts with (and
    // refills) are born grown.
    float juvenile_size = 0.55f;      // newborn body size as a share of the adult's
    float juvenile_speed = 0.7f;      // newborn top speed as a share
    float juvenile_cold = 0.15f;      // a newborn's body runs this much colder
    float juvenile_heat_loss = 1.0f;  // a newborn's temperature follows the weather this much faster (share)
    float kin_huddle = 1.0f;          // extra warmth share a child gets from each touching relative
    float nurse_rate = 3.0f;          // energy per second drawn by a suckling child
    float nurse_efficiency = 0.8f;    // share that reaches the child
    float nurse_keep = 0.5f;          // an adult gives only energy above this share of its capacity
    float nurse_kinship = 0.5f;       // family scent closeness needed (milk only flows for kin)
    // A newborn species (a census split, still small) gets breathing room: its
    // members burn a little less energy, fading out over its first days, so
    // a new lineage has a few generations to settle before it competes head
    // on with established ones.
    float species_protect_days = 10.0f;
    int   species_protect_members = 15;
    float species_protect_margin = 0.12f;  // metabolism discount for a brand-new species
    // Founding food eases down to food_rate_end over this many days (linear),
    // separately from the curriculum, so a new world's founding boom does not
    // crash into its first winter. 0: follow the curriculum (worlds made
    // before v15 keep the curriculum).
    float food_fade_days = 15.0f;

    // --- Longer-horizon brains (save format v16) ----------------------------------
    // Learned value (a dopamine-like signal): each learner keeps a linear
    // guess V of how good things are about to be, read from its own raw
    // hidden state and senses. Its surprise, delta = r + gamma V_now - V_prev,
    // replaces the old running-average reward in the Hebbian updates, so a
    // step that makes good things likelier (picking up a stone, turning
    // toward warmth) is credited at once. V starts at 0 at birth and is
    // never inherited. Trained by TD(lambda) along its own trace.
    float value_gamma = 0.997f;   // discount per tick (horizon about 11 s at 30 Hz)
    float value_lambda = 0.95f;   // value trace kept per tick (x gamma)
    float value_rate = 0.05f;     // step size, divided by 1 + |features|^2 (normalized)
    float value_max = 10.0f;      // V is clamped to +-this
    float value_w_max = 4.0f;     // each value weight is clamped to +-this
    // Evolvable sight cone (Genome::fov). The same eyes spread over a wider
    // cone see less far: range = vision x (fov_base / fov)^fov_range_exp, and
    // the eyes' upkeep grows with the ground covered: cost = vision_cost x
    // vision x max(1, fov / fov_base)^fov_cost_exp (a cone narrower than
    // fov_base is no cheaper since v21). At fov_base both are as before.
    float fov_base = 2.4f;
    float fov_min = 0.8f;
    float fov_max = 4.5f;
    float fov_range_exp = 0.25f;
    float fov_cost_exp = 0.25f;
    // Hidden-neuron time constants (Genome::leak). New random brains get a
    // log-spread mix from instant to about 30 s (Genome::random); mutation
    // moves leak in log space, never slower than leak_slowest_s.
    float leak_slowest_s = 60.0f;
    float mut_leak_sigma = 0.3f;   // log-space step (on mut_weight_prob of neurons)

    // --- Acoustics (save format v17) ------------------------------------------
    // Every call has a pitch (out::kPitch, 0 deep .. 1 shrill). A deep call
    // carries far but takes more breath; a shrill one fades fast and is cheap.
    // Range and cost blend linearly with pitch; a mid-pitched call carries
    // and costs about what every call did before v17. Wolves hear calls by
    // the same physics, so a call that reaches distant kin reaches distant
    // wolves too.
    // 58 since v18 (46 before; worlds on 46 move to 58 on load), well past the
    // 40 units wolves smell prey at, so a deep call gives a caller away to
    // wolves that could not have smelled it.
    float call_range_low = 58.0f;   // units a deepest call carries
    float call_range_high = 14.0f;  // units a shrillest call carries
    float call_cost_low = 1.4f;     // x call_cost at the deepest pitch
    float call_cost_high = 0.6f;    // x call_cost at the shrillest pitch
    float call_range(float pitch) const { return call_range_low + (call_range_high - call_range_low) * pitch; }
    float call_cost_factor(float pitch) const { return call_cost_low + (call_cost_high - call_cost_low) * pitch; }

    // --- Sound through obstacles (save format v18) ---------------------------
    // A call is muffled by what lies on the straight line from caller to
    // listener: heard loudness x exp(-damping x diffraction(pitch)). Damping
    // adds up from each obstacle the line passes through:
    //   loose objects: occl_object x mass x (0.4 + 0.6 hardness) x (1 + 0.5 length),
    //     x occl_wedged when wedged into a pile (stones: ~1.1, fruit ~0.1);
    //   tree trunks: occl_trunk; canopies (line within the crown): occl_canopy;
    //   other creatures' bodies: occl_body;
    //   ground: occl_hill per unit of height a crest rises above the line
    //     between the two heads (both occl_ear_height above the ground).
    // Deep sound bends round obstacles, shrill sound does not: the damping
    // is scaled from occl_deep (pitch 0) to occl_shrill (pitch 1). Creatures,
    // wolves and the stats all hear through World::heard_loudness_at().
    bool  occlusion = true;
    float occl_object = 1.0f;      // damping of one stone-like object
    float occl_wedged = 1.8f;      // x for an object wedged into a pile
    float occl_trunk = 1.4f;       // damping of a tree trunk
    float occl_canopy = 0.15f;     // damping of passing through a crown
    float occl_body = 0.15f;       // damping of another creature's body
    float occl_hill = 0.6f;        // damping per unit of terrain above the line
    float occl_ear_height = 0.6f;  // head height above the ground, world units
    float occl_deep = 0.35f;       // damping scale at pitch 0 (diffracts round)
    float occl_shrill = 1.6f;      // damping scale at pitch 1 (blocked)
    float occl_diffraction(float pitch) const { return occl_deep + (occl_shrill - occl_deep) * pitch; }

    // --- Shade, thermal comfort and safe founding years (save format v19) ----
    // Things overhead and close around a body shade it (World::ShelterHere::
    // shade, 0..1): a tree crown most, a trunk or stones close by a little,
    // an enclosure more. In warm daylight shade cools what a body feels:
    // felt -= shade_cooling x shade x light x max(0, ambient). At night and
    // in cold weather it does nothing. An enclosure's trapped warmth fades
    // out as the air warms (full at ambient <= 0, none at 0.5 and up).
    float shade_cooling = 0.7f;
    // A thermally stressed body (body temperature below -0.3 or above 0.5)
    // feels this much x the stress it just lost (or, negative, gained) each
    // tick: stepping into shade, out of the wind or toward a fire is felt as
    // relief. Small next to a meal; 0 turns it off.
    float thermal_comfort_reward = 0.5f;
    // Hard Winters and Droughts are only rolled from this year on (year 3 =
    // day 30 at 10-day years, when the winter ramp reaches full strength),
    // so a founding world is not hit by one while its founding food fades.
    int   hard_year_from_year = 3;

    // --- Early hominid, Pass 1 (save format v20) -------------------------
    // Food keeps in the cold: pellets age this much slower in midwinter
    // (x chill), so an autumn surplus lasts into winter.
    float food_cold_keep = 0.6f;
    // Renewable wood: living trees shed dry branches now and then (more in
    // wind), and a tree that dies leaves its wood behind. Fire still burns
    // them to ash. Off: the old fixed stock of branches.
    bool  renewable_wood = true;
    float windfall_rate = 0.25f;      // branches a tree sheds per day at average wind
    int   windfall_cap = 3;           // loose branches within 6 units of a tree that stop it shedding
    int   max_branches = 150;         // no windfall above this many loose branches
    int   deadwood_min = 2;           // branches a dying tree leaves
    int   deadwood_max = 4;
    // Stone outcrops: most stones lie in clusters on high, rocky ground.
    // Off: stones scattered evenly, as before v20.
    bool  stone_outcrops = true;
    int   outcrops = 9;
    float outcrop_share = 0.7f;       // share of stones placed in outcrops
    // Wearing (out::kWear): a second carry slot on the body. What is worn
    // insulates by its insulation and weighs by its mass. Off: the output
    // does nothing.
    bool  wearing = true;
    float wear_warmth = 0.45f;        // body warmth added by full insulation
    float wear_heat_hold = 0.5f;      // share of heat loss slowed by full insulation
    float wear_cost = 0.15f;          // energy/s per unit of mass worn
    // Pelts drop only from kills (a wolf or grazer killed by creatures, a
    // grazer killed by wolves). A raw pelt rots in pelt_rot_days on the
    // ground; worn or carried it cures over pelt_cure_days, and a cured
    // pelt wears out over pelt_wear_days in use or pelt_cured_days lying
    // about (faster on damp ground).
    float pelt_rot_days = 1.5f;
    float pelt_cure_days = 1.0f;
    float pelt_wear_days = 25.0f;
    float pelt_cured_days = 18.0f;
    // Plant fibre and dry bark: shed near trees on lush ground, light,
    // moderately warm, quick to catch fire; crumbles in fiber_rot_days
    // (twice that in use).
    float fiber_rate = 0.5f;          // tufts per tree per day on ideal ground
    int   max_fibers = 40;
    float fiber_rot_days = 3.0f;
    // Narrow, human-like coat: genes give only coat_band of the old coat
    // warmth once eased in over coat_band_days from coat_band_from_day
    // (worlds from before v20 start easing in the day they load).
    float coat_band = 0.25f;
    float coat_band_from_day = 0.0f;
    float coat_band_days = 30.0f;

    // --- Early hominid, Pass 2 (save format v21) -------------------------
    // Place memory (in::kPlace0): three spots each creature remembers from its
    // own life, never inherited. Home: where it rested warm and sheltered
    // (enclosed, or by a fire while cold), or, at first, where it was born.
    // Meal: where it last ate or drank while thirsty. Danger: where it was
    // bitten, burnt or frostbitten. The spot moves with the body (path
    // integration), drifts place_drift units per unit walked, and fades over
    // place_fade_days unless refreshed. Nothing tells a creature what to do
    // with them. Off: senses read zero and nothing is remembered.
    bool  place_memory = true;
    float place_fade_days = 3.0f;      // time constant of forgetting
    float place_drift = 0.03f;         // drift per unit walked
    float place_near = 10.0f;          // distance at which the closeness sense halves
    float place_birth_salience = 0.6f; // how strongly a newborn remembers where it was born
    // Social learning: a learner that watches a close relative (nearest in
    // sight, within social_range) eat while holding something, or stay warm
    // in something worn while it is itself colder, has the links into that
    // action (grab, wear) gently strengthened in its own present context, as
    // if it had tried it. Strongest in children (full until maturity, fading
    // to social_adult by twice that age), x kinship x plasticity. Off: none.
    bool  social_learning = true;
    float social_rate = 0.2f;          // output push per second watched (normalized by the context's size)
    float social_range = 8.0f;
    float social_adult = 0.25f;
    // Multi-timescale learning traces: the trace on a hidden neuron's link
    // lasts as long as the neuron's own memory (x trace_leak_match), at least
    // as long as learn_trace and at most trace_slowest_s. Slow neurons can so
    // take credit for rewards that come later. 0: one trace length for all.
    float trace_leak_match = 1.0f;
    float trace_slowest_s = 20.0f;
    // Exploration on grab and wear is kept at this share while something is
    // already held or worn, so a learner does not drop a working tool by a
    // random try (1 = the pre-v21 behaviour). Empty-handed it tries fully.
    float explore_while_holding = 0.0f;

    // --- Overhaul (save format v22) ---------------------------------------
    // Natural rocky alcoves: U-shaped hillside boulder hollows giving natural
    // windbreak, enclosure, overhead cover and wolf-narrowing as a stepping
    // stone toward stone piling.
    bool  rock_alcoves = true;
    int   alcoves = 4;
    // Firelight & hearth embers: nearby fire and held torches lift night
    // darkness locally; wood in a stone/boulder hearth smoulders slower, and
    // hot hearth stones can rekindle dry branches/fibre laid beside them.
    float fire_light_boost = 0.85f;
    float hearth_smoulder_factor = 0.5f;
    float ember_rekindle_heat = 0.45f;
    float torch_burn_dps = 18.0f;
    // Desire paths (trampling): repeated footsteps clear grass fuel (camp
    // firebreaks) and give faster footing along worn trails.
    bool  trampling = false;   // v23: off by default (v22 extra)
    float trample_rate = 0.025f;      // wear added per unit walked
    float trample_regrow = 0.007f;    // recovery per second on lush ground
    float trail_speed_bonus = 0.18f;  // top-speed boost on fully worn trails
    // Rain, storms and physical wetness: storms wet exposed creatures (raising
    // chill until dried by sun, wind or fire), damp exposed flames while
    // sheltered/alcove fires survive, refill soil moisture, and cured pelts
    // shed rain. Droughts shrink ponds.
    bool  rain = false;   // v23: off by default (v22 extra)
    float rain_rate = 0.6f;           // expected storms per simulated day
    float rain_duration_s = 35.0f;    // mean storm length, seconds
    float wet_chill = 0.35f;          // target temp drop when soaked in wind
    float wet_heat_loss = 0.8f;       // extra heat-loss rate when soaked
    float rain_fire_damp = 0.45f;     // how fast heavy rain damps exposed flames
    float drought_pond_shrink = 0.32f; // share of pond radius lost in droughts
    // Toolmaking (sharpness), carcasses, smoke-curing and buried tubers (v22).
    float sharp_bite_bonus = 0.9f;     // extra melee/thrown damage share at full sharpness
    bool  carcasses = false;           // kills leave a heavy butcherable carcass (v23: off by default)
    float carcass_rot_days = 1.2f;     // how long an unbutchered carcass lasts
    float meat_chunk_energy = 55.0f;   // carryable meat haunch energy (before diet/cooking)
    float cure_days = 15.0f;           // lifespan of smoke/dry-cured meat, fruit and tubers
    bool  tubers = false;   // v23: off by default (v22 extra)               // fertile ground hides diggable roots
    float dig_rate = 0.06f;            // tubers unearthed per second with a digging tool on rich soil
    float tuber_energy = 35.0f;        // raw tuber plant calories
    float tuber_cook_bonus = 0.7f;     // extra calorie share when roasted
    // Biological play, winter torpor and non-kin conflict (v22).
    float play_explore_tau = 2.0f;     // sustained exploration drift (s) for safe, well-fed juveniles (0 = off)
    bool  torpor = false;   // v23: off by default (v22 extra)               // deep rest when sheltered/warm: low burn, slow wake-up & dulled awareness
    float torpor_factor = 0.18f;       // metabolism share at full torpor (vs rest_factor 0.5)
    float torpor_ramp_s = 8.0f;        // seconds of sheltered rest to reach full torpor
    bool  creature_combat = false;     // off by default: low-kinship biting deals damage & knockback
    float combat_kinship = 0.35f;      // kinship below which biting hurts an unrelated creature

    // --- Cognitive Core, Stage 1 (save format v23) ------------------------
    // v22 extras behind switches (all default OFF in v23 until the new brains
    // beat the core sandbox): rain, tubers, carcasses (above), trampling,
    // torpor, and knapping (stone-on-stone sharpening).
    bool  knapping = false;
    // Ecological wolves: a kill fills the belly (wolf_stomach_size energy is
    // a full belly). A full belly slows the wolf (top speed x (1 -
    // wolf_full_slow x fullness)) and makes running dearer (move cost x (1 +
    // wolf_full_burn x fullness)); it empties over wolf_digest_s. No rule
    // tells a wolf to stop hunting: it can sense its belly (win::kStomach).
    float wolf_stomach_size = 150.0f;
    float wolf_digest_s = 90.0f;
    float wolf_full_slow = 0.45f;
    float wolf_full_burn = 1.0f;
    // A loose home: a wolf remembers a den (where it was born, pulled toward
    // where it kills), fading over wolf_home_fade_days unless refreshed.
    float wolf_home_fade_days = 4.0f;
    float wolf_home_near = 15.0f;       // distance at which the closeness sense halves
    float wolf_birth_salience = 0.6f;
    float wolf_kill_salience = 0.5f;
    // Crossover: chance to keep a link only one parent has (NEAT uses 0.5).
    float cross_keep_disjoint = 0.75f;

    // --- v23 Stage 2: the learning mind ------------------------------------
    // Five mechanisms, each with its own switch so they can be compared.
    // None names a goal; they change only how a brain learns from what it
    // feels.
    //
    // Normalized surprise: the learning step uses the TD error divided by
    // its own running size, so a lesson counts the same in a calm life and
    // a hard one, and a learned change can grow past the evolved weight.
    bool  normalized_td = true;
    float td_norm_tau_s = 30.0f;      // how long the running size remembers
    float td_norm_floor = 0.1f;       // smallest size divided by (0.02 let tiny rewards count like meals)
    float td_norm_clip = 2.0f;        // largest normalized surprise
    float td_norm_learn_max = 1.5f;   // largest learned change per link (learn_max otherwise)
    // A small nonlinear critic: 16 tanh units over the brain's neurons and
    // senses, added to the linear value guess, trained by the same surprise.
    bool  nonlinear_critic = true;
    float critic_rate = 0.1f;         // step size, divided by 1 + |features|^2
    float critic_init = 0.3f;         // size of the first-layer starting weights
    // Slow intent: 4 slow units (time constants intent_tau_min..max) that the
    // fast brain senses as inputs (in::kIntent0..3; links to them evolve like
    // any sense). Every 1/intent_hz seconds each unit moves toward
    // tanh(learned drive + exploration), so a "try" holds for seconds instead
    // of flickering at 30 Hz; the drive (from the senses) learns from the
    // surprise that follows. Fast exploration is kept (intent_fast_explore 1;
    // halving it starved the fast learning in short runs).
    bool  slow_intent = true;
    float intent_hz = 2.0f;
    float intent_tau_min = 5.0f;
    float intent_tau_max = 60.0f;
    float intent_explore = 1.0f;      // exploration size on the slow units
    float intent_rate = 0.03f;        // learning rate of the drive (x plasticity; 0.1 drifted nearly as much on unrewarded units)
    float intent_trace_s = 3.0f;      // how long an intent keeps credit
    float intent_fast_explore = 1.0f; // fast (30 Hz) exploration kept, as a share (0.5 starved fast learning)
    // Replay during rest: moments of large surprise with a real reward or
    // hurt are kept (16 at most) and replayed while resting, one per
    // replay_period_s, up to replay_uses times each.
    bool  rest_replay = true;
    float replay_threshold = 2.0f;    // normalized surprise needed to keep a moment
    float replay_period_s = 1.0f;
    int   replay_uses = 3;
    float replay_gain = 0.5f;         // share of the original lesson relearned per replay
    // Curiosity as learning progress: each creature predicts how its own body
    // (energy, thirst, warmth, health) and what it holds or wears will change
    // over the next half second, from its senses and actions. When its
    // prediction errors are shrinking it feels a small reward, fading
    // with experience (1 / sqrt(1 + n)). Unlearnable flicker gives no
    // progress, so it holds no attention.
    bool  curiosity = true;
    float curiosity_period_s = 0.5f;
    float curiosity_rate = 0.2f;      // predictor step, divided by 1 + |inputs|^2
    float curiosity_gain = 0.005f;    // reward per unit of progress (a tie-breaker, far below food or pain)
    float curiosity_max = 0.005f;     // largest reward per update
    // Learned intent drives fade by this share per slow update (about a
    // 2-minute half-life at 2 Hz), so credit that was only chance drifts back.
    float intent_forget = 0.003f;

    float dt() const { return 1.0f / ticks_per_second; }
    float ticks_per_day() const { return ticks_per_second * seconds_per_day; }
};

}  // namespace veldt
