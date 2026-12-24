# Phase 41: Peak-End Session Closure, Weekly Rhythm & Lapse Recovery

**Status:** `[x] Complete` (Depends on Phase 40 — Track E: Self-Directed Studio Bench Redesign)  
**Goal:** Complete Selfano's intrinsic daily return loop without cheap gamification by shipping a calm **Peak-End Musical Gains Closure Card** (with optional 30-second Musical Encore, before/after Bar Mastery Heatmap delta, and 1-click **"Tomorrow's First Bar"** Zeigarnik bookmark), a voluntary post-Session-2 **Practice Ritual** (Implementation Intention), and warm **Fresh Start** lapse recovery after multi-day breaks.

**Required Skills:** `spec-phase-workflow`, `cpp23-tdd`, `apple-hig-imgui`, `self-directed-learning-ux`, `behavioral-design`, `better-writing`, `verification-and-review`  
**Design Reference:** [`docs/ux-sdl-research.md`](../ux-sdl-research.md) (Section 1.4, 5-Point Behavioral Ethics Audit, Section 2.1–2.2, 4.3, 4.5)

---

## 1. Why This Matters (Behavioral Science & Ethics)

- **Peak-End Rule (Kahneman et al., 1993):** Currently, Free Practice sessions end with an abrupt tab switch or window close—zero closure, zero sense of musical gain. Ending on an optional 30-second clean phrase ("Musical Encore") followed by concrete musical deltas (`Bars 9–12: 64 -> 76 BPM`, `3 bars turned emerald`) encodes a rewarding memory trace that drives voluntary return.
- **Benign Zeigarnik Effect & Pre-Commitment:** Staging tomorrow's exact starting bar (`"Tomorrow's first 60s: Stitch Bars 9–16 at 72 BPM"`) turns next-day launch into a 1-action entry rather than an energy-draining decision.
- **Fresh Start Effect & Anti-Shame Continuity (Dai, Milkman & Riis, 2014; Deci, Koestner & Ryan, 1999):** Replacing brittle daily streak tombstones with **Weekly Practice Rhythm** + permanent cumulative **Bar Mastery Heatmaps** + warm recovery after `>= 4` missed days eliminates the *"What-the-Hell" abandonment spiral*.

---

## 2. Deliverables & Vertical Slices

### Slice 41.1 — Core `SessionGainsSummary`, `PracticeRitual` & `FreshStartState` (`src/core/profile_store.hpp/.cpp`, `src/core/lesson_progress.cpp`, `tests/profile_store_tests.cpp`, `tests/lesson_engine_tests.cpp`)
- **Musical Gains Snapshot (`src/core/profile_store.hpp/.cpp`):**
  - Add `struct SessionGainsSummary`:
    - `std::string lesson_id{};`
    - `std::string lesson_title{};`
    - `int focused_minutes{0};`
    - `std::vector<BarMasteryLevel> bars_before{};`
    - `std::vector<BarMasteryLevel> bars_after{};`
    - `int bars_upgraded{0};`
    - `double bpm_delta{0.0};` (`best_clean_bpm` improvement during this session)
    - `std::string musicality_highlight{};` (e.g., `"Melody voicing balanced over left hand"` or `"Clean damper pedal lifts"`, omitted gracefully on virtual input)
    - `std::optional<std::size_t> encore_phrase_index{};` (cleanest phrase played today for optional 30-second Musical Encore)
    - `NextSessionBookmark suggested_next_bookmark{};`
  - Add pure helper `compute_session_gains(const LessonScore& score, const LessonProgress& before, const LessonProgress& after, int focused_sec, std::string_view musicality_highlight)` and `suggest_next_session_bookmark(const LessonScore& score, const LessonProgress& progress, const LessonConfig& last_cfg)`.
- **Voluntary Practice Ritual & Fresh Start Detector (`src/core/profile_store.hpp/.cpp`):**
  - Add `struct PracticeRitual { std::string cue_text{}; int target_minutes{10}; bool dismissed_prompt{false}; };` to `UserProfile` (backward-compatible `profile.json` v1).
  - Pure predicate `should_offer_practice_ritual(const UserProfile& profile) noexcept`: returns `true` only when `practice_history.size() >= 2`, `practice_ritual.cue_text.empty()`, and `!practice_ritual.dismissed_prompt` (never interrupts onboarding!).
  - Pure predicate `is_fresh_start_return(const UserProfile& profile, std::int64_t today_epoch_day) noexcept`: returns `true` when the user has prior history and `days_since_last_session >= 4`.
- **Catch2 TDD (`tests/profile_store_tests.cpp`, `tests/lesson_engine_tests.cpp`):**
  - Test `compute_session_gains` (bar upgrade count, BPM delta, encore phrase selection), `suggest_next_session_bookmark` (stitching next phrase or revisiting highest-priority trouble spot), `should_offer_practice_ritual` (false on sessions 0–1, true on session 2+, false once set or dismissed), `is_fresh_start_return` (3 days = false, 4+ days = true), and full `profile.json` v1 round-trip.

### Slice 41.2 — Peak-End Musical Gains Closure Card & Optional 30s Encore (`src/ui/autopilot_chrome.hpp/.cpp` or new `src/ui/session_closure_modal.hpp/.cpp`, `src/app/app_controller.cpp`, `src/app/profile_sync.cpp`)
- Capture a lightweight `LessonProgress` session-start snapshot whenever a pianist begins practicing a piece in `AppController`.
- Trigger the calm, centered Apple HIG **Session Closure Card** (`max_width = 560px`, `16px` radius) on `End Session` (`Esc` button/shortcut in Practice) or Guided Session completion (when `>= 1` phrase run or `>= 60 s` played):
  1. **Optional 30-Second Musical Encore Banner** *(if `encore_phrase_index` exists and user hasn't played an encore yet)*: *"Lock it in: play Phrase X once cleanly to finish on a high note"* with **`[Play Encore]`** / **`[Skip]`** (neutral, zero guilt).
  2. **Honest Musical Gains Deltas:** Focused play time, BPM improvement (`+12 BPM`), bars leveled up (`3 bars upgraded`), and musicality highlight (if hardware MIDI).
  3. **Before / After `ImDrawList` Mini Bar Heatmap Strip:** Subtle visual transition highlighting newly upgraded bars in emerald/teal.
  4. **Tomorrow's First Bar (Zeigarnik Bookmark):** Preview row (`Next session: Phrase 2 (Bars 9–16) · 72 BPM`) with 1-click **`Save & Finish [Enter]`** and secondary **`One More Loop [R]`**.
- Persist the confirmed `NextSessionBookmark` and log the session via `record_practice_activity` (flushing to desktop `profile.json` and Emscripten `IDBFS`).

### Slice 41.3 — Weekly Rhythm Strip, Voluntary Practice Ritual & Warm Fresh Start Card (`src/ui/home_dashboard.cpp`)
- **Weekly Practice Rhythm (`src/ui/home_dashboard.cpp`):**
  - Replace the brittle consecutive-day streak counter as the headline metric with a calm **Weekly Practice Rhythm** pill (`● ● ● ○ · 3 of 4 days this week`) + editable weekly goal (`2–7 days`) in a quiet popover. Never display `"0-day streak lost"` or punitive red styling.
- **Warm Fresh Start Welcome (`is_fresh_start_return == true`):**
  - Replace guilt/empty-streak copy with a warm, respectful banner above the Hero card:
    > *"Welcome back — fresh week. Want a 90-second confidence warm-up on Bars 1–8 you already know?"*  
    > `[90s Familiar Phrase]` · `[Jump Straight In]`
- **Voluntary Practice Ritual Card (`should_offer_practice_ritual == true`):**
  - Show a subtle, single-line dismissible card after Session 2+: *"Set a bench ritual (optional): When do you usually play? [After dinner / Morning coffee] · [10 min] [Save] [Not now]"*. Once saved, display quietly in the Bench header (zero nagging alerts).

---

## 3. Mandatory Behavioral Ethics Verification Checklist (Hard Gate)

Before marking Phase 41 complete, verify every UI string and state transition passes all 5 ethical checks from [`docs/ux-sdl-research.md`](../ux-sdl-research.md#mandatory-5-point-behavioral-ethics-audit):
- [x] **Zero cheap gamification:** No XP, coins, hearts, lootboxes, leaderboards, or streak-freeze mechanics anywhere.
- [x] **Zero confirmshaming:** Every skip/dismiss button uses neutral, respectful copy (`"Skip"`, `"Not now"`, `"Done"`).
- [x] **Zero streak-loss shame:** Missed days never render red warnings, tombstones, or "streak broken" messaging.
- [x] **Full reversibility & autonomy:** Encore, Practice Ritual, Bookmark, and Fresh Start warm-up are all 1-click skippable and editable.
- [x] **Honest musical telemetry:** Gains reflect real MIDI performance (`bars_upgraded`, `best_clean_bpm`, musicality cues), never inflated vanity metrics.

---

## 4. Exit Gate (Verification Criteria)

1. `cmake --build --preset native-debug && ctest --preset native-debug --output-on-failure` compiles with **0 warnings** under `-Wall -Wextra -Wpedantic` and passes 100% of Catch2 tests (including `SessionGainsSummary`, `suggest_next_session_bookmark`, `PracticeRitual`, `FreshStartState`, and backward-compatible `profile.json` v1 tests).
2. `emcmake cmake --preset web-release && cmake --build --preset web-release` compiles cleanly with **0 warnings**.
3. `src/core/` purity check returns **0** matches; `clang-format --dry-run --Werror` clean on all modified files.
4. Headless Light & Dark screenshots verify:
   - Peak-End Session Closure Card (`--simulate-closure` CLI flag) with Encore option, before/after mini bar heatmap, musical deltas, and Tomorrow's First Bar preview.
   - Studio Bench Home showing Weekly Rhythm dots (`3/4`), Fresh Start welcome (`--simulate-lapse-days 5`), and optional Practice Ritual prompt.
5. Live Chromium CDP verification on `build/web-release` confirms 0 console/JS/HTTP errors and `NextSessionBookmark` + `PracticeRitual` persistence across `Page.reload({ ignoreCache: true })` via `IDBFS`.

---

## 5. Verification Evidence (Completed 2026-12-24)

- **Native Build & Unit Tests:** `cmake --build --preset native-debug` compiled with **0 warnings** (`-Wall -Wextra -Wpedantic`); `ctest --preset native-debug --output-on-failure` passed **153/153** test cases (including `SessionGainsSummary`, `suggest_next_session_bookmark`, `PracticeRitual`, `should_offer_practice_ritual`, `is_fresh_start_return`, and backward-compatible `profile.json` v1 round-trips).
- **Emscripten WebGUI Build:** `emcmake cmake --preset web-release && cmake --build --preset web-release` compiled with **0 project warnings**, producing `selfano.html`, `selfano.js`, `selfano.wasm`, and `selfano.data`.
- **Architecture Purity & Formatting:** `src/core/` purity grep returned **0** matches; `clang-format --dry-run --Werror` clean on all Phase 41 files.
- **5-Point Behavioral Ethics Audit:** Audited all Track E UI surfaces and strings (`src/ui/`); verified zero XP/coins/leaderboards, zero confirmshaming (`Skip` / `Not now` / `Done`), zero streak-loss shaming, full 1-click reversibility (`Clear` ritual, skippable Encore, editable bookmark), and honest MIDI-grounded musical deltas.
- **Visual Inspection:** Headless Light & Dark screenshots inspected at `1360×860` and `980×710` (`--simulate-closure`, `--simulate-lapse-days 5`) verified Peak-End Closure modal (Encore banner, gain tiles, Before→After mini Bar Mastery Heatmap strip, editable Tomorrow's First Bar), Fresh Start welcome banner, Weekly Rhythm pill, and post-Session-2 Practice Ritual card with zero clipping or overlap.
- **Live Browser Verification (Headless Chromium CDP):** Served `build/web-release` over HTTP and verified **0 console errors**, **0 JS/WASM exceptions**, **0 HTTP errors**, and full `IDBFS` `/persist/profile.json` reload persistence of both `NextSessionBookmark` (`t6_04`, `Phrase B`) and `PracticeRitual` (`After dinner`, `15 min`) across `Page.reload({ ignoreCache: true })`.
