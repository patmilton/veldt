# v23 Cognitive Core — Stage 2 Pre-Gate Code Review

- **Reviewed commits:** `d918cbb` (Gate 2 follow-ups) + `a73f0cd` (v23 Stage 2) on `claude/project-thread-rexprz`
- **Build & unit tests:** Clean Ninja Release build (`Veldt.app` freshly rebuilt); `veldt_tests` passed **198 tests, 0 failed checks** (3m47s).
- **Status:** **Held the 150-day `reseed=0` gate.** Four real bugs directly affect 4 of the 5 Stage 2 mechanisms (`slow_intent`, `normalized_td`, `rest_replay`, `curiosity`), plus a viewer bar bug. Fixing these before running the 150-day gate ensures the gate actually tests the intended Stage 2 design.

---

## 1. What Looks Solid
- **Clean architecture & isolation:** All 5 mechanisms sit cleanly behind `Config` switches (`normalized_td`, `nonlinear_critic`, `slow_intent`, `rest_replay`, `curiosity`), wired to `World::set_mind_switch`, `veldt_bench`, and the live page *Mind* controls.
- **Determinism & serialization:** `World::draw_exploration()` draws all `kOutputs + kIntents` normals in creature index order so 1-vs-4 thread execution stays bit-exact; `serial::brain()` saves all Stage 2 fields as tagged records with layout guards (`critic_nh/nx`, `intent_nx`, `moment_size`), keeping Stage 1 saves loadable.
- **Nonlinear critic & curiosity math:** The 16-unit tanh critic learns XOR cleanly (`test_mind.cpp`), and the curiosity learning-progress math (`err_slow - err_fast - chance`, scaled by `1 / sqrt(1 + cur_n)` and channel variance) is well-designed and bounded.
- **Replay sizing:** Replaying rare surprising moments 3× at `replay_gain = 0.5` gives a clean `+1.5×` amplification of the original single-tick actor lesson without drowning ongoing learning.

---

## 2. Bugs to Fix Before Running the Stage 2 Gate

### 1. `slow_intent` exploration cancels itself out and forgets credit too fast (`core/src/brain.cpp:343-362`)
**What happens today:**
- Every `0.5 s` (`intent_hz = 2.0`), `z_try[k]` draws fresh i.i.d. white noise `N(0, 1)` (`z_try[kk] = learn ? cfg.intent_explore * tries[kk] : 0.0f`).
- Meanwhile `z[k]` integrates `tanh(drive + z_try[k])` with `1 - exp(-0.5 / tau)` for `tau = 5, 12, 26, 60 s`.
- Averaging i.i.d. white noise over 10–120 steps shrinks steady-state `std(z[k])` by $\sqrt{\text{period\_s} / (2\tau)}$:
  - `tau = 5 s`: `std(z[0]) ≈ 0.14`
  - `tau = 12 s`: `std(z[1]) ≈ 0.09`
  - `tau = 26 s`: `std(z[2]) ≈ 0.06`
  - `tau = 60 s`: `std(z[3]) ≈ 0.04`
- As a result, the slower intent units barely move from exploration and never hold a multi-second commitment.
- Worse, `ibe[k]` and `ie[k]` all decay with a fixed `intent_trace_s = 3.0 s` — 20× shorter than the 60 s unit's timescale — so a slow intent cannot receive credit for rewards arriving 10–60 s later.
- Also note `z_try` is not scaled by `std::min(1.0f, g.plasticity)` (unlike fast exploration `amp`), so low-plasticity creatures still get full exploration noise on intents.
- *(Why the existing unit test passed:* `tests/test_mind.cpp:111` rewards `b.z_try[0] > 0.0f` directly rather than `b.z[0]` — the fast brain only ever senses `b.z`, never `b.z_try`.)

**Suggested fix (no save-format change needed — `z_try`, `ibe`, `ie` are already serialized):**
1. Give `z_try[k]` a slow Ornstein-Uhlenbeck drift matched to each unit's timescale (e.g. `tau_try = 0.5f * tau` or `tau`):
   ```cpp
   const float a_try = std::exp(-period_s / tau);
   const float b_try = std::sqrt(std::max(0.0f, 1.0f - a_try * a_try));
   const float amp = cfg.intent_explore * std::min(1.0f, g.plasticity);
   z_try[kk] = learn ? a_try * z_try[kk] + b_try * amp * tries[kk] : 0.0f;
   ```
   Now `z_try[k]` holds a correlated try over `~tau` seconds, so `z[k]` moves with `O(0.4–0.5)` amplitude and genuinely holds 5–60 s commitments.
2. Match each unit's trace decay `tdecay` to its own `tau` (at least `cfg.intent_trace_s`), and use a **normalized EMA** (`(1 - tdecay)`) so slow units' traces stay `O(1)` rather than growing `~tau / period_s` times larger than fast units (same pattern as `Brain::trace()`):
   ```cpp
   const float tau_e = std::max(cfg.intent_trace_s, tau);
   const float tdecay = std::exp(-period_s / tau_e);
   const float ntdecay = 1.0f - tdecay;
   ibe[kk] = tdecay * ibe[kk] + ntdecay * z_try[kk];
   for (int i = 0; i < n_ctx; ++i)
       t[i] = tdecay * t[i] + (value_feature(i) ? ntdecay * z_try[kk] * x[static_cast<size_t>(i)] / norm : 0.0f);
   ```
   *(Note: because `ntdecay` scales the trace by `~period_s / tau_e` compared to the unnormalized sum before, check `intent_rate` scale so learning speed stays responsive in `test_mind.cpp` — e.g. multiplying the REINFORCE step by `1 / (1 - exp(-period_s / intent_trace_s))` or tuning `intent_rate`.)*
3. Update `tests/test_mind.cpp:111` (`slow_intent_holds_a_try_and_learns_which_pays`) to reward **`b.z[0]`** (what the fast brain actually senses) and verify that `b.z[3]` (the 60 s unit) actually reaches meaningful amplitude (`|z[3]| > 0.25`) and holds sign across multiple 0.5 s ticks.

---

### 2. `Brain::imitate()` chops `normalized_td` weights back to `1.0` (`core/src/brain.cpp:469`)
- `Brain::learn()` (line 212) and `Brain::replay()` (line 300) clamp `dw` / `dw_b` to:
  ```cpp
  const float lim = cfg.normalized_td ? cfg.td_norm_learn_max : cfg.learn_max;
  ```
- `Brain::imitate()` (line 469) still hardcodes `lim = cfg.learn_max` (`1.0`). Whenever a creature watches a relative eat, stay warm, rest, or call, `std::clamp(..., -1.0f, 1.0f)` immediately truncates any weight/drive learned past `1.0` under `normalized_td` back down to `1.0`.
- **Fix:** Use `const float lim = cfg.normalized_td ? cfg.td_norm_learn_max : cfg.learn_max;` in `Brain::imitate()`, and add a check in `test_mind.cpp` that imitating does not clip a weight already at `1.5`.

---

### 3. Curiosity pulses can trigger `rest_replay` storage (`core/src/world.cpp:760-763`, `core/src/brain.cpp:228, 410`)
- In `World::decide()`, `c.brain.wonder(cfg_)` runs right before `c.brain.learn(...)` and does `pleasure += curious;` (`<= 0.03`).
- Inside `Brain::learn()`, `const float r = pleasure + 2.0f * hurt;` is therefore non-zero on every curiosity tick, allowing tiny curiosity blips (`<= 0.03`) to pass the `if (r != 0.0f && sal > cfg.replay_threshold)` check and occupy or overwrite the 16 `rest_replay` slots intended for real food/water/pain events.
- **Fix:** Check for real external reward/hurt before adding curiosity — e.g. either pass `float extra_reward = 0.0f` (`const float cur = c.brain.wonder(cfg_); c.brain.learn(..., cur);` where `wonder` returns `curious` without mutating `pleasure`, and replay gates on `real_r != 0.0f`), or track `bool real_event = (pleasure - curious) != 0.0f || hurt != 0.0f` (taking care to zero `curious` on non-wonder ticks). Add a check in `test_mind.cpp` that curiosity alone does not store a replay moment.

---

### 4. Negative slow intentions break in the live brain inspector (`viewer/veldt-view.js:730`)
- Line 730 currently reads:
  ```js
  for (let k = 0; k < 4; k++) if (Math.abs(v(101 + k)) > 0.15) push({ label: `Slow intention ${k + 1} (${['5 s', '12 s', '26 s', '60 s'][k]})`, val: v(101 + k), color: '#2f7f9a' });
  ```
- Because `z[k]` is in `[-1, +1]`, passing signed `val: v(101 + k)` causes negative intentions (e.g. `-0.85`) to sort to the bottom of `topSenses` and render with invalid negative CSS width (`width: -85%`).
- **Fix:** Pass `val: Math.abs(v(101 + k))` and indicate sign in the label/color (e.g. `+` / `−`, matching pitch, tone, and body temperature in the same function).

---

## 3. Minor Non-Blocking Nit
- **`Brain::value(g)` ignores `cfg.nonlinear_critic` when toggled off mid-run (`core/src/brain.cpp:111-115`):** `Brain::learn()` checks `cfg.nonlinear_critic && critic_ready`, whereas `Brain::value(g)` (used by `World::inspect_brain`) only checks `critic_ready`. Passing `cfg` (or zeroing `c_v` / clearing `critic_ready` if disabled) keeps the live inspector consistent when toggling *Richer expectations* off mid-run.

---

## 4. Next Step Once Fixed
- Rebuild (`cmake --build build && tools/mac/build_app.sh`), run `veldt_tests` solo, and then run the **150-day 4-seed `reseed=0` gate (`101, 202, 303, 404`) at 2 seeds at a time** (respecting the M4 Air's 4-P-core thermal budget).
