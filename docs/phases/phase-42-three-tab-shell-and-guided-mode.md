# Phase 42: 3-Tab Shell (`Today`, `Course`, `Studio`), Journey Dashboard & Calm `Guided Mode`

**Status:** `[x] Complete` (Depends on Phase 41 — Track F: Guided Piano Journey & Onboarding)  
**Verified:** 2026-12-24 — `native-debug` 0 warnings, `ctest` 154/154 passed, `web-release` 0 warnings, `src/core/` purity 0 matches, `clang-format --dry-run --Werror` clean, Light/Dark screenshots at `1360x860` & `980x710` verified (`Today`, `Course`, `Studio`, `Guided Mode`, `Studio Tools`), headless Chromium CDP passed with 0 console/JS/HTTP errors + `IDBFS` reload persistence (`schema_version=2`, `show_piano_remote_hints`, `my_pieces_studio_tools`).  
**Goal:** Replace the overlapping 5-tab sidebar and 12-button default practice cockpit with Selfano's clear 3-tab structure (**`Today`**, **`Course`**, **`Studio`**), surface the 4-Pillar **My Piano Journey** dashboard and **Concert List** inside `Course`, move `My Pieces` and `Free Tools` cleanly into `Studio`, and default the practice screen to a calm **Guided Mode** with 1-click **`Studio Tools`** expansion.

**Required Skills:** `spec-phase-workflow`, `cpp23-tdd`, `apple-hig-imgui`, `better-layout`, `better-writing`, `verification-and-review`  
**Design Reference:** [`docs/ux-guided-journey-spec.md`](../ux-guided-journey-spec.md) (Sections 3 & 8)

---

## 1. Deliverables & Vertical Slices

### Slice 42.1 — Clean `profile.json` Schema v2 & Core Journey Snapshot (`src/core/profile_store.hpp/.cpp`, `src/core/journey_summary.hpp/.cpp`, `tests/`)
- Upgrade cleanly to **`kProfileSchemaVersion = 2`** (no legacy v1 user migration needed; older/unrecognized schema versions fall back cleanly to a fresh `v2` profile):
  - Add `OnboardingState` (`completed`, `is_beginner_path`, `reading_level`, `harmony_level`, `pinned_refresher_ids`), `JourneyProgress` (`mastered_key_indices`, `reading_streak_for_promotion`, `step4_rotation_counter`, `seen_technique_checkpoints`), and clean `UserPreferences` (`show_piano_remote_hints = false`, `my_pieces_studio_tools = false`, `daily_budget_minutes = 30`).
  - Drop confusing legacy front-stage flags (`sync_weekly_key_to_lesson`, `autopilot_repertoire_first`).
- Add pure C++23 `JourneySummary` & `ConcertPieceEntry` (`src/core/journey_summary.hpp/.cpp`):
  - `compute_journey_summary(const UserProfile&, const LessonLibrary&, std::int64_t today_epoch_day)` computing:
    - `reading_level` (1..5) and average flashcard reaction time (`avg_rt_ms`)
    - `keys_mastered_count` (0..24) and mastered key names
    - `current_course_tier`, `completed_lessons`, `total_lessons`
    - `concert_list` (every mastered piece with memory freshness: `Fresh`, `Due`, `Rusty`)
- Catch2 TDD (`tests/profile_store_tests.cpp`, `tests/journey_summary_tests.cpp`): verify clean `v2` round-trips, safe fallback on legacy `v1` files, and deterministic Journey/Concert List computation.

### Slice 42.2 — 3-Tab Shell Navigation (`Today`, `Course`, `Studio`) (`src/ui/app_shell_chrome.hpp/.cpp`, `src/ui/course_view.hpp/.cpp`, `src/ui/studio_view.hpp/.cpp`, `src/app/app_controller.cpp`)
- Collapse sidebar from 5 items (`Bench`, `My Pieces`, `Curriculum`, `Skill Lab`, `Guided`) to **3 unmistakable items**:
  1. **`Today`** (default landing screen)
  2. **`Course`** (full-page Roadmap + 4-Pillar Journey Strip + Concert List + `Re-run Check-In` button)
  3. **`Studio`** (`My Pieces` tab + `Free Tools` tab launching Warm-Up, Sight-Reading, Flashcards, Ear, Companion, Review)
- Wire `show_piano_remote_hints` preference into `design_system` so key badges (`C8`, `E7`, `A7`, `G#7`) are hidden by default and toggleable in Settings / Piano Remote overlay.
- Keep existing `--tab` CLI flags backward-compatible for automated smoke tests (`--tab home|today`, `--tab course|lessons`, `--tab studio|my-pieces`).

### Slice 42.3 — Calm `Guided Mode` Default Practice Screen vs. 1-Click `Studio Tools` (`src/ui/lesson_view.hpp/.cpp`, `src/app/app_controller.cpp`)
- Add `bool studio_tools_open_{false};` to `LessonView`:
  - **Guided Mode (`!studio_tools_open_`):** Clean breadcrumb header + `[ Studio Tools ]` toggle; single plain-English instruction line (*"Right Hand · Take your time—I'll wait for each note"*) + 3 essentials (`Listen`, `Restart`, `Tempo ▾`); Grand Staff occupies `>= 72%` viewport height; hides Bar Heatmap, `LH/RH/Both`, `Wait/Steady/Rubato/Chord Map`, `Loop`, `Ramp`, `Accomp`, `Focus`, `Speed Lab`, and `Memory Fade` until expanded.
  - **Studio Tools (`studio_tools_open_`):** Smoothly expands the existing full direct control dock, Bar Mastery Heatmap, `Study Brief`, and settings popover.
  - **Context memory:** `Today`/`Course` always enter in Guided Mode; `Studio → My Pieces` initializes from and persists `profile.preferences.my_pieces_studio_tools`.

---

## 2. Exit Gate (Verification Criteria)

1. `cmake --build --preset native-debug && ctest --preset native-debug --output-on-failure` compiles with **0 warnings** and passes 100% of Catch2 tests.
2. `emcmake cmake --preset web-release && cmake --build --preset web-release` compiles cleanly with **0 warnings**.
3. `src/core/` purity grep returns **0 matches**; `clang-format --dry-run --Werror` clean on all modified files.
4. Light & Dark screenshots at `1360x860` and `980x710` verify:
   - 3-tab sidebar (`Today`, `Course`, `Studio`) with zero `C8`/`A7` clutter by default.
   - `Course` displays the 4-Pillar Journey Strip, Roadmap, and Concert List cleanly.
   - `Studio` cleanly hosts `My Pieces` and `Free Tools`.
   - Practice view opens in calm `Guided Mode` and expands cleanly on `Studio Tools`.
5. Live headless Chromium CDP check passes with 0 console/JS/HTTP errors and `IDBFS` reload persistence of `my_pieces_studio_tools` and `show_piano_remote_hints`.
