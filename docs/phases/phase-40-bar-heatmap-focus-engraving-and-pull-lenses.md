# Phase 40: Bar Mastery Heatmap, Focus Re-Engraving & Pull-Based Contextual Lenses

**Status:** `[x] Complete` (Depends on Phase 39 — Track E: Self-Directed Studio Bench Redesign)  
**Goal:** Give every built-in and imported piece an interactive `ImDrawList` **Bar Mastery Heatmap Strip** (click to jump, click-and-drag to bar-snap loop), Soundslice-style **Focus Mode Re-Engraving** for isolated 4–8 bar slices at 70–90 cm viewing distance, and **Active Piece as Gravity Well** pull-based lenses (90-second piece-derived warm-up, trouble-bar flashcards, piece-key sight-reading etudes, and A/B trouble-spot interleaving).

**Required Skills:** `spec-phase-workflow`, `cpp23-tdd`, `apple-hig-imgui`, `music-notation-imgui`, `self-directed-learning-ux`, `verification-and-review`  
**Design Reference:** [`docs/ux-sdl-research.md`](../ux-sdl-research.md) (Sections 1.3, 2.2, 4.3, 4.5)

---

## 1. Why This Matters (Research & Benchmark Evidence)

- **Bar-Level Visual Truth (Piano Marvel + Soundslice + Flowkey):** Adults quickly see through fake XP and percentages; seeing every bar `1..N` colored by honest mastery (*Unplayed -> Wait-Cleared -> Slow Clean -> Fluent at Tempo*) answers *"Where are my weak bars?"* in 0.5 seconds and lets them drag-to-loop any 2–4 bar seam directly—eliminating the 6-click nested dropdown cemetery (`lesson_view.cpp:956-974`).
- **Focus Re-Engraving at 70–90 cm (Soundslice):** Because Selfano renders notation procedurally via `ImDrawList` + Bravura SMuFL, hiding non-loop bars and scaling `staff_space` up for an isolated 4-bar loop makes dense Chopin or anime scores effortlessly legible from the piano bench.
- **Active Piece as Gravity Well (Knowles, Garrison, Carter & Grahn 2016):** Pulling a 90-second warm-up in C# minor, a 30-second flashcard drill from Bars 13–14's missed accidentals, or an A/B interleave between two trouble spots turns drills from disconnected chores into high-transfer superpowers tied visibly to the music on the stand.

---

## 2. Deliverables & Vertical Slices

### Slice 40.1 — Per-Bar Mastery Tracking & Pure Piece-Derived Pull Engines (`src/core/lesson_engine.hpp/.cpp`, `src/core/lesson_progress.cpp`, `src/core/warmup_engine.hpp/.cpp`, `src/core/flashcard_engine.hpp/.cpp`, `src/core/etude_engine.hpp/.cpp`, `src/core/profile_store.hpp/.cpp`, `tests/`)
- **Per-Bar Mastery Model (`src/core/lesson_engine.hpp`, `src/core/lesson_progress.cpp`, `src/core/profile_store.cpp`):**
  - Add `enum class BarMasteryLevel : std::uint8_t { Unplayed = 0, WaitClean = 1, SlowClean = 2, FluentAtTempo = 3 };`
  - Add `struct BarMasteryRecord { BarMasteryLevel level{BarMasteryLevel::Unplayed}; double best_clean_bpm{0.0}; };`
  - Store `std::vector<BarMasteryRecord> bar_mastery;` on `LessonProgress` (indexed by measure index, backward-compatible `profile.json` v1 serialization; absent field defaults cleanly to empty).
  - Update `apply_run_to_progress` so every clean bar in a completed run promotes `bar_mastery[bar_idx]` monotonically (`WaitClean` on clean `WaitForNote`, `SlowClean` on clean `Steady`/`Rubato` `< 95%` target BPM, `FluentAtTempo` on clean `>= 95%` target BPM) and tracks `best_clean_bpm`.
- **Piece-Derived Pull Generators (Pure C++23):**
  - `WarmupEngine::configure_for_piece(const LessonScore& score)` (`src/core/warmup_engine.hpp/.cpp`): builds a concise **90-second Key & Hand Prime** (1-octave parallel scale + `I/i` tonic arpeggio + voice-led cadence in `score.meta.key`) without overwriting `profile.weekly_key`.
  - `FlashcardEngine::seed_from_score_bars(const LessonScore& score, std::size_t start_bar, std::size_t end_bar)` (`src/core/flashcard_engine.hpp/.cpp`): extracts unique pitch/interval/chord shapes from the trouble-spot bar window (deduplicated, capped cleanly at 6–12 prompts) for a 30-second targeted reading drill.
  - `EtudeEngine::configure_for_piece(const LessonScore& score)` (`src/core/etude_engine.hpp/.cpp`): generates an 8-bar sight-reading etude matching `score.meta.key` and `score.meta.time_signature`.
  - **A/B Trouble-Spot Interleaving (`src/core/lesson_engine.hpp/.cpp`):** add `std::optional<std::pair<std::pair<std::size_t, std::size_t>, std::pair<std::size_t, std::size_t>>> interleave_bar_ranges;` on `LessonConfig` that alternates between Trouble Spot A and Trouble Spot B every 2 clean looped passes (implementing Carter & Grahn contextual interference).
- **Catch2 TDD (`tests/`):**
  - Test monotonic bar mastery promotion, `profile.json` v1 round-trip + backward compatibility, `configure_for_piece` across major/minor keys, `seed_from_score_bars` extraction, and A/B interleave switching after 2 clean passes.

### Slice 40.2 — Interactive `ImDrawList` Bar Mastery Heatmap Strip & Focus Mode Re-Engraving (`src/ui/lesson_view.hpp/.cpp`, `src/ui/staff_renderer.hpp/.cpp`)
- **Bar Mastery Heatmap Strip (`draw_bar_heatmap_strip` in `src/ui/lesson_view.cpp`):**
  - Pin a sleek horizontal bar-tile strip directly below the Grand Staff (`ImDrawList::AddRectFilled`, 4px radius, subtle phrase group dividers):
    - *Unplayed:* muted surface hairline
    - *Wait-Cleared:* soft accent blue
    - *Slow Clean:* warm amber/teal
    - *Fluent at Tempo:* emerald green
  - **Direct Manipulation:**
    - **Single click** on bar `B`: jumps playhead / opens the phrase containing bar `B`.
    - **Click-and-drag** from bar `A` to bar `B`: draws a translucent blue loop bracket snapping to full bar boundaries and immediately sets `custom_bar_range = {A, B}` + `loop_phrase = true` (zero dropdowns!).
    - **Hover tooltip:** `"Bar 13 · Best clean: 76 BPM · Slow Clean"`.
    - Also support `[` / `]` keyboard shortcuts to set loop start/end at the active bar.
- **Focus Mode Re-Engraving (`src/ui/staff_renderer.cpp`, `src/ui/lesson_view.cpp`):**
  - Add **`[Focus]`** (`F` key) toggle on the direct control dock whenever a phrase or custom bar loop (`<= 8` bars) is active.
  - When Focus Mode is active, hide the "Upcoming" system and compute an expanded `staff_space` (clamped safely to viewport bounds, e.g., `17–21px` vs. default `15px`) so the isolated 2–8 bars fill the full width with generous horizontal notehead breathing room for 70–90 cm legibility.
  - Render a quiet breadcrumb above the staff (`Whole > Phrase 2 (mm. 9–16) > Loop (mm. 13–14)`) with 1-click zoom-out to Phrase or Whole.

### Slice 40.3 — Pull-Based Contextual Lenses Strip & Return-to-Piece Breadcrumb (`src/ui/lesson_view.cpp`, `src/ui/warmup_view.cpp`, `src/ui/flashcard_view.cpp`, `src/ui/etude_view.cpp`, `src/app/app_controller.cpp`)
- Add a calm, single-row **Pull Lenses** strip at the bottom of the practice canvas (collapsible/auto-dimming during active MIDI play):
  1. **`90s {Key} Warm-Up`** → launches `WarmupView` configured via `configure_for_piece(score)` with a prominent top return pill **`← Back to {Piece Title}`**.
  2. **`Drill Missed Shapes (30s)`** *(highlighted when a trouble spot exists)* → launches `FlashcardView` seeded via `seed_from_score_bars(...)` with **`← Back to {Piece Title}`**.
  3. **`Sight-Read in {Key}`** → launches `EtudeView` configured via `configure_for_piece(score)` with **`← Back to {Piece Title}`**.
  4. **`Ear / Audiation`** → offers 1-click `Hear Phrase` or launches veiled-staff motif recall for the current phrase.
  5. **`Alternate 2 Focus Spots`** *(shown when active piece has `>= 2` saved trouble spots)* → starts A/B interleaved looping directly on the Grand Staff.
- **Delayed Visual Key Hint (No Crutch):** In `Wait` mode, if stalled `> 1.5 s` on a note/chord, show a subtle non-intrusive pitch cue near the target notehead (e.g., `G#4`) that fades out immediately once struck.

---

## 3. Non-Goals / Guardrails

- Never force any Pull Lens automatically—every lens must be 100% learner-initiated and return to the exact active bar/hand/tempo in 1 click.
- Do not break existing `staff_renderer` regression tests (`tests/` renderer checks for `t1_01`, `t6_04`, fingerings, slurs, harmony hitboxes).
- Keep Focus Mode `staff_space` clamping strictly safe against narrow viewports (`980×710`) so zero glyphs or fingerings clip.

---

## 4. Exit Gate (Verification Criteria)

1. `cmake --build --preset native-debug && ctest --preset native-debug --output-on-failure` compiles with **0 warnings** under `-Wall -Wextra -Wpedantic` and passes 100% of Catch2 tests (including bar mastery tracking, piece-derived warm-up/flashcard/etude generators, A/B interleave, and renderer regressions).
2. `emcmake cmake --preset web-release && cmake --build --preset web-release` compiles cleanly with **0 warnings**.
3. `src/core/` purity check returns **0** matches; `clang-format --dry-run --Werror` clean on all modified files.
4. Headless Light & Dark screenshots at `1360×860` and `980×710` verify:
   - Bar Mastery Heatmap strip with mixed Unplayed/Wait/Slow/Fluent bars and active drag-loop highlight bracket.
   - Focus Mode re-engraving on a 4-bar slice (`--bar-range 8-11 --focus-loop` CLI smoke flag) with enlarged crisp SMuFL notation and `Whole > Phrase > Loop` breadcrumb.
   - Pull Lenses strip and `← Back to {Piece}` round-trip back to the exact active bar.
   - Live Chromium CDP check on `web-release` confirms 0 console/JS/HTTP errors and smooth click-drag loop selection on canvas.

---

## 5. Verification Evidence (Completed 2026-12-24)

- **Native Build & Unit Tests:** `cmake --build --preset native-debug` compiled with **0 warnings** (`-Wall -Wextra -Wpedantic`); `ctest --preset native-debug --output-on-failure` passed **152/152** test cases (including monotonic `BarMasteryLevel` promotion, `profile.json` v1 `bar_mastery` round-trip & backward compatibility, `LessonEngine` A/B trouble-spot interleaving, `WarmUpEngine::configure_for_piece`, `FlashcardEngine::seed_from_score_bars`, and `EtudeEngine::configure_for_piece`).
- **Emscripten WebGUI Build:** `emcmake cmake --preset web-release && cmake --build --preset web-release` compiled with **0 project warnings**, producing `selfano.html`, `selfano.js`, `selfano.wasm`, and `selfano.data`.
- **Architecture Purity & Formatting:** `src/core/` purity grep returned **0** matches; `clang-format --dry-run --Werror` clean on all Phase 40 files.
- **Visual Inspection:** Headless Light & Dark screenshots inspected at `1360×860` and `980×710` (`t6_04 --seed-bar-mastery`, `--bar-range 4-7`, `--focus-loop`) verified Unplayed/Wait/Slow/Fluent Bar Mastery Heatmap strip with translucent loop bracket, enlarged crisp Focus Mode Re-Engraving clamped cleanly to viewport width & height, clickable `Whole > Phrase > Loop` breadcrumb, and single-row Pull Lenses strip.
- **Live Browser Verification (Headless Chromium CDP):** Served `build/web-release` over HTTP and verified **0 console errors**, **0 JS/WASM exceptions**, **0 HTTP errors**, smooth canvas click-drag dispatch, and `IDBFS` `/persist/profile.json` reload persistence of `bar_mastery` across `Page.reload({ ignoreCache: true })`.
