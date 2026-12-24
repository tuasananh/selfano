# Phase 43: Goal-Based 4-Step `Today` Daily Planner & Transparent Confirm/Override

**Status:** `[x] Complete` (Depends on Phase 42 — Track F: Guided Piano Journey & Onboarding)  
**Verified:** 2026-12-24 — `native-debug` 0 warnings, `ctest` 157/157 passed, `web-release` 0 warnings, `src/core/` purity 0 matches, `clang-format --dry-run --Werror` clean, Light/Dark screenshots at `1360x860` & `980x710` verified (`Today` single-card 4-step plan, Step Complete + Reading Promotion banners, Clean & Imperfect Coach Confirm/Override cards), `--profile` round-trip verified `reading_level`, `mastered_key_indices`, `step4_rotation_counter`, and `daily_budget_minutes`.  
**Goal:** Replace the multi-card dashboard and stressful countdown-only Autopilot with a single calm, goal-based 4-step **`Today`** daily plan (`15m / 30m / 45m`), decouple **Reading Level** from **Course Tier**, track **24-Key Mastery**, and ship transparent **"Coach Suggests, You Confirm/Override"** verdicts so learners never feel trapped or rushed prematurely.

**Required Skills:** `spec-phase-workflow`, `cpp23-tdd`, `self-directed-learning-ux`, `behavioral-design`, `apple-hig-imgui`, `verification-and-review`  
**Design Reference:** [`docs/ux-guided-journey-spec.md`](../ux-guided-journey-spec.md) (Sections 3.2, 6 & 8)

---

## 1. Deliverables & Vertical Slices

### Slice 43.1 — Pure `DailyPlanEngine` & Decoupled Reading/Key Progression (`src/core/daily_plan.hpp/.cpp`, `src/core/profile_store.hpp/.cpp`, `tests/daily_plan_tests.cpp`)
- Extend `UserProfile` backward-compatibly with:
  - `int reading_level{1};` (`1..5`, independent of Course Tier)
  - `int reading_streak_for_promotion{0};`
  - `std::vector<int> mastered_key_indices{};` (`0..23`)
  - `std::uint32_t step4_rotation_counter{0};`
  - `std::vector<std::string> pinned_refresher_ids{};`
- Build pure `DailyPlanEngine` (`src/core/daily_plan.hpp/.cpp`):
  - `build_daily_plan(const UserProfile&, const LessonLibrary&, std::int64_t today_epoch_day)` producing 4 concrete, goal-based `DailyStep` items scaled cleanly to `15m / 30m / 45m`:
    1. **Step 1 (Arrive & Unlock):** Next pinned refresher/concept micro-lesson if any, otherwise Key Warm-Up matched to today's Course lesson key (`15m`: 1 refresher *or* 1-octave scale + cadence; `30m`: 1 refresher/concept *or* full circuit; `45m`: 1 concept + full circuit).
    2. **Step 2 (Sight-Reading Gym):** Calibrated strictly to `reading_level` (`15m`: 4 flashcards + 1 4-bar passage; `30m`: 8 flashcards + 2 passages; `45m`: 10 flashcards + 3 passages).
    3. **Step 3 (Course Lesson):** Active Course lesson (folding any due trouble spot for that piece into the opening rep) with `1` (`15m`), `2–3` (`30m`), or `3–4` (`45m`) guided milestones.
    4. **Step 4 (Lock It In):** Rotates across `Memory Recall` → `Ear & Harmony` → `Mini-Performance` (`15m`: 2 ear / 1 memory / 1 short take; `30m`: 3–4 ear / 1–2 memory / 1 mini-performance; `45m`: Memory + Ear or full recorded Mini-Performance).
  - Pure completion helpers + Reading Level promotion check (3 clean fast sessions → suggests `Level Up` with user opt-in/decline) + 24-Key mastery registration on clean Warm-Up circuits.
- Catch2 TDD (`tests/daily_plan_tests.cpp`, `tests/profile_store_tests.cpp`): verify budget scaling (`15m/30m/45m`), independent Reading Level vs. Course Tier, Step 4 rotation, pinned refresher prioritization, and `profile.json` v1 round-trips.

### Slice 43.2 — Calm `Today` Screen & Goal-Based Session Runner (`src/ui/home_dashboard.hpp/.cpp`, `src/ui/today_runner_bar.hpp/.cpp`, `src/app/app_controller.cpp`)
- Redesign `Today` (`home_dashboard.cpp`) around **one clean plan card + one primary CTA (`Start Today's Practice`)**:
  - Compact `15m | 30m | 45m` selector + Weekly Rhythm pill in header.
  - 4 clickable step rows with plain-English rationale (*"Matches today's lesson key"*, *"Reading Level 1"*) and live green checkmarks (`✓`) as completed.
  - Quiet footer link: *"Want to play a song you like instead? [Open My Pieces →]"*.
- Replace abrupt countdown-cut transitions during `Today` with a calm top progress breadcrumb (`Step 2 of 4 · Sight-Reading · 1 of 2 passages`) and a non-interrupting **"Step Complete"** completion card (`[ Next: Course Lesson → ]` / `[ Do one more round ]`).

### Slice 43.3 — Transparent Coach Verdicts & Bidirectional Human Override (`src/ui/lesson_view.cpp`, `src/ui/warmup_view.cpp`, `src/ui/etude_view.cpp`)
- Standardize end-of-rep Coach Verdicts across `Today` and `Course`:
  - Always display plain evidence (`"96% notes · steady timing"` or `"Bar 3 had 2 missed notes in LH"`).
  - Clean pass: Primary **`Next: <Step> →`** + 1-click **`Repeat once more`** (veto if feeling shaky).
  - Below threshold: Primary **`Loop Bar X slower`** + 1-click **`Move on anyway →`** (veto if grader was picky—never trapped).
- Add non-blocking Reading Level promotion offer after Step 2 (`[ Level Up to Level 2 ]` / `[ Stay here a bit longer ]`).

---

## 2. Exit Gate (Verification Criteria)

1. `cmake --build --preset native-debug && ctest --preset native-debug --output-on-failure` compiles with **0 warnings** and passes 100% of Catch2 tests.
2. `emcmake cmake --preset web-release && cmake --build --preset web-release` compiles cleanly with **0 warnings**.
3. `src/core/` purity grep returns **0 matches**; `clang-format --dry-run --Werror` clean on all modified files.
4. Light & Dark screenshots at `1360x860` and `980x710` verify the single-card `Today` plan, goal-based step completion banner, and bidirectional Confirm/Override Coach cards.
5. Headless `--profile` round-trip verifies `reading_level`, `mastered_key_indices`, `step4_rotation_counter`, and `daily_budget_minutes` persist cleanly across relaunch.
