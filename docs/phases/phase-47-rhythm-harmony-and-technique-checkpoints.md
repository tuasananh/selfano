# Phase 47: Interactive Rhythm Tap, Play-the-Chord Theory & Technique Checkpoints

**Status:** `[x] Complete` (Depends on Phase 46 — Track F: Guided Piano Journey & Onboarding)  
**Goal:** Turn passive music theory and physical technique guidance into short, active **2-minute bench drills** that slot automatically into **`Today` Step 1** right before a new concept appears in the Course (and remain manually accessible in `Studio → Free Tools`).

**Required Skills:** `spec-phase-workflow`, `cpp23-tdd`, `music-notation-imgui`, `apple-hig-imgui`, `verification-and-review`  
**Design Reference:** [`docs/ux-guided-journey-spec.md`](../ux-guided-journey-spec.md) (Sections 3.2, 7.2 & 7.3)

---

## 1. Deliverables & Vertical Slices

### Slice 47.1 — Pure `RhythmTapEngine` & `HarmonyChallengeEngine` (`src/core/rhythm_tap_engine.hpp/.cpp`, `src/core/harmony_challenge_engine.hpp/.cpp`, `tests/`)
- **`RhythmTapEngine` (`src/core/rhythm_tap_engine.hpp/.cpp`):**
  - Pitch-off rhythm trainer graded purely on onset timing (`±tolerance_ms` scaled by BPM).
  - Supports **Single-Key Mode** (any key taps dotted quarters, `6/8` compound sway, eighth-note syncopation, triplets) and **Two-Key Polyrhythm Mode** (any note `< C4` = LH, any note `>= C4` = RH — specifically training Chopin `3:2` and `4:3` cross-rhythms before adding pitch complexity!).
  - Curated preset bank tied to Course tiers (`T1` quarter/half/eighth, `T2` dotted quarters & ties, `T4` `6/8` compound & 16ths, `T8/T9` `3:2` polyrhythm).
- **`HarmonyChallengeEngine` (`src/core/harmony_challenge_engine.hpp/.cpp`):**
  - Interactive *"Play this harmony on your piano"* prompts tied to Course milestones (`T1` `I–IV–V7–I`, `T2` 1st/2nd inversions `I6`/`I6/4`, `T4` secondary dominant `V7/V → V`, `T6` Neapolitan `bII6 → V7 → i`).
  - Uses pitch-class + bass-note verification (checking bass pitch class when an inversion is requested!) with instant audio resolution preview and plain-English hints.
- Catch2 TDD (`tests/rhythm_tap_tests.cpp`, `tests/harmony_challenge_tests.cpp`): verify onset grading, 2-key `3:2` polyrhythm separation, inversion bass checks, and non-punitive feedback.

### Slice 47.2 — Physical Technique Checkpoints & Post-Drill Comfort Check (`src/core/technique_checkpoints.hpp/.cpp`, `src/ui/technique_checkpoint_card.hpp/.cpp`)
- Pure data + trigger matcher (`src/core/technique_checkpoints.hpp/.cpp`) mapping key mechanical milestones to 5 concise, non-annoying checkpoints (shown once per milestone in `Today` Step 1 and revisit-able in `Course`):
  1. **Tier 1:** *Thumb-Under Crossing* (relaxed horizontal glide, no elbow chicken-wing)
  2. **Tier 2:** *Forearm Rotation* (Alberti bass & broken chords without finger strain)
  3. **Tier 5:** *Arm-Weight Melody Voicing* (leaning gently toward pinky side for singing soprano)
  4. **Tier 5 / Tier 8:** *Wide LH Stride Arc* (silent touch-and-sweep rather than rigid jumping)
  5. **Tier 9:** *Relaxed Octaves & Wrist Bounce* (drop-bounce release on repeated octaves)
- Add a tiny, optional 1-tap **Comfort Check** pill (`Hands felt: [Relaxed] [A bit tense]`) on fast/Speed-Lab post-run cards: tapping `A bit tense` calmly drops tempo by `-10%` and shows a 1-line wrist-release cue (zero guilt).

### Slice 47.3 — UI Views & `Today` / `Studio` Integration (`src/ui/rhythm_tap_view.hpp/.cpp`, `src/ui/harmony_challenge_view.hpp/.cpp`, `src/core/daily_plan.cpp`, `src/ui/studio_view.cpp`)
- Build clean, Apple HIG interactive views for Rhythm Tap (visual beat lane + live tap hits/early-late dots + count syllables) and Harmony Challenge (Grand Staff chord prompt + plain-English explanation + `"Hear Example"`).
- Wire milestone triggers into `DailyPlanEngine` Step 1 and add `Rhythm Tap` & `Harmony Lab` tiles inside `Studio → Free Tools`.

---

## 2. Exit Gate (Verification Criteria)

1. `cmake --build --preset native-debug && ctest --preset native-debug --output-on-failure` compiles with **0 warnings** and passes 100% of Catch2 tests.
2. `emcmake cmake --preset web-release && cmake --build --preset web-release` compiles cleanly with **0 warnings**.
3. `src/core/` purity grep returns **0 matches**; `clang-format --dry-run --Werror` clean on all modified files.
4. Light & Dark screenshots verify Rhythm Tap (single-key & 2-key `3:2` lane), Harmony Challenge (`V7/V → V`), Technique Checkpoint card (`Thumb-Under`), and Comfort Check feedback.
5. Persisted `seen_technique_checkpoints` survives `--profile` relaunch cleanly without re-triggering already-seen checkpoints.
