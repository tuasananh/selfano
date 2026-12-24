# Phase 44: 4-Screen Interactive Onboarding & 2-Minute Bench Check-In

**Status:** `[x] Complete` (Depends on Phase 43 — Track F: Guided Piano Journey & Onboarding)  
**Verified:** 2026-12-24 — `native-debug` 0 warnings, `ctest` 159/159 passed, `web-release` 0 warnings, `src/core/` purity 0 matches, `clang-format --dry-run --Werror` clean, Light/Dark screenshots of Screens 1–4 at `1360x860` & `980x710` verified (`Meet Your Piano`, `Starting Point`, `Bench Check-In`, `Plan Ready`), and `--profile` round-trip verified completed onboarding writes `reading_level`, `active_lesson_id`, `pinned_refresher_ids`, and `daily_budget_minutes` and lands directly on `Today` on relaunch.  
**Goal:** Give Selfano a welcoming 2–3 minute interactive first-run Onboarding flow that verifies MIDI/audio/pedal hardware, branches Brand New learners cleanly into Unit 0, and gives self-taught players a coarse, transparent **2-Minute Bench Check-In** with manual overrides and optional basics refreshers.

**Required Skills:** `spec-phase-workflow`, `cpp23-tdd`, `self-directed-learning-ux`, `behavioral-design`, `apple-hig-imgui`, `verification-and-review`  
**Design Reference:** [`docs/ux-guided-journey-spec.md`](../ux-guided-journey-spec.md) (Section 4 & 8)

---

## 1. Deliverables & Vertical Slices

### Slice 44.1 — Pure `OnboardingEngine` & Placement Logic (`src/core/onboarding.hpp/.cpp`, `tests/onboarding_tests.cpp`)
- Uses `OnboardingState` from `profile.json` `v2` (fresh profiles always launch directly into Onboarding; `Course → Re-run Check-In` re-opens anytime).
- Build pure `OnboardingEngine` (`src/core/onboarding.hpp/.cpp`) with zero UI/clock/hardware dependencies:
  - **Step 1 (Piano Handshake state):** tracks `midi_key_seen`, `audio_confirmed`, `pedal_seen`, `using_virtual_fallback`.
  - **Step 2 (Path Choice):** `BrandNew` vs. `PlayedBefore` vs. `SkipToManualPick`.
  - **Step 3 (Coarse 2-Minute Bench Check-In):**
    - *Check 1 — Sight-Reading Speed:* 8 deterministic Grand Staff prompts (4 landmark/near-landmark notes, 2 intervals, 2 triads); records correctness + elapsed ms → maps to `Reading Level 1 / 2 / 3` (`<75%` or `>2500ms` → L1; `>=75%` & `1200..2500ms` → L2; `>=85%` & `<1200ms` → L3).
    - *Check 2 — Playing Feel:* Adaptive 1–2 short 4-bar Wait-mode snippets (Tier 2 Alberti snippet → if `>=85%`, Tier 4 hands-independent snippet) + `"Feels hard"` quick-exit → maps to `Course Tier 1 / 3 / 5`.
    - *Check 3 — Basic Chords:* 3 pitch-class prompts (`C`, `Am`, `G7`) → maps to `harmony_level` (`1` vs. `2`).
    - *Check 4 — "Did I miss any basics?" Checklist:* Maps checked items to `pinned_refresher_ids` (`u0_01`..`u0_06`).
  - **Step 4 (Editable Snapshot):** Produces human-readable rationale string, supports `nudge_reading_level(±1)` and `nudge_course_tier(±1)`, and `apply_to_profile(UserProfile&)`.
- Catch2 TDD (`tests/onboarding_tests.cpp`): verify deterministic placement across all branches, fast/slow RT thresholds, snippet early-exit, manual nudges, and `profile.json` v1 migration.

### Slice 44.2 — 4-Screen Interactive `OnboardingView` (`src/ui/onboarding_view.hpp/.cpp`, `src/app/app_controller.cpp`, `src/app/cli_options.hpp/.cpp`)
- Full-viewport calm Apple HIG card flow (sidebar collapsed cleanly during onboarding):
  - **Screen 1 (Meet Your Piano):** Live interactive Virtual Piano strip lighting on MIDI IN, detected device badge, `Play Test Chord` button (MIDI OUT / AudioSynth selector), Sustain Pedal indicator, and `"Use Virtual Piano / QWERTY"` fallback.
  - **Screen 2 (Where Are You Starting?):** Two clear cards (`Brand new` vs. `Played before`) + `"Skip & pick my level"` link.
  - **Screen 3 (2-Minute Bench Check-In):** Crisp Grand Staff rendering for Reading Speed, Playing Snippets, and Chord Check + clean 6-item refresher checkboxes + progress bar (`1/4`..`4/4`) + `"Too hard / Skip"` anytime.
  - **Screen 4 (Your Plan Ready):** `15m / 30m / 45m` daily budget picker, transparent Starting Snapshot with `Easier` / `Harder` nudge buttons, and **`Start Day 1 →`**.
- Wire `Course → Re-run Check-In` and CLI `--onboarding` flag for deterministic headless screenshot verification.

---

## 2. Exit Gate (Verification Criteria)

1. `cmake --build --preset native-debug && ctest --preset native-debug --output-on-failure` compiles with **0 warnings** and passes 100% of Catch2 tests.
2. `emcmake cmake --preset web-release && cmake --build --preset web-release` compiles cleanly with **0 warnings**.
3. `src/core/` purity grep returns **0 matches**; `clang-format --dry-run --Werror` clean on all modified files.
4. Light & Dark screenshots (`--onboarding`, Screens 1–4 at `1360x860` and `980x710`) verify crisp typography, live keyboard handshake, Grand Staff check-in, and zero clipping/scroll issues.
5. End-to-end `--profile` persistence round-trip verifies completed onboarding writes `reading_level`, `active_lesson_id`, `pinned_refresher_ids`, and `daily_budget_minutes` and lands directly on `Today` upon relaunch.
