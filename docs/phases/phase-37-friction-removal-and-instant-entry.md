# Phase 37: Emergency Friction Removal & Instant Musical Entry

**Status:** `[x] Complete` (Depends on Phase 36 — Track E: Self-Directed Studio Bench Redesign)  
**Goal:** Eliminate every P0 surprise override, silent MIDI block, Soft Pedal collision, unlogged Free Practice bug, and destructive click so opening any built-in or imported `.mxl` piece immediately puts playable melody notation in front of the pianist and records every session faithfully.

**Required Skills:** `spec-phase-workflow`, `cpp23-tdd`, `apple-hig-imgui`, `better-writing`, `verification-and-review`  
**Design Reference:** [`docs/ux-sdl-research.md`](../ux-sdl-research.md) (Part 3 P0/P2/P3 Audit & Section 4.4–4.5)

---

## 1. Why This Matters (Audit Evidence)

Our UX & SDL audit identified six critical friction points that actively fight the pianist before layout changes even begin:
- **P0-1 (`lesson_progress.cpp:278-286`, `musicxml_importer.hpp:23`, `lesson_engine.cpp:809-815`):** Because `.mxl` import enables `auto_analyze_harmony_if_missing = true`, `suggest_next_practice_step` forces `LessonPracticeMode::ChordSkeleton`, **wiping the user's melody off the Grand Staff** and replacing it with auto-guessed whole-note block chords on both imported scores and new curriculum lessons.
- **P0-3 (`lesson_progress.cpp:265-275`, `lesson_view.cpp:152, 573-576`):** Every unread curriculum lesson auto-opens on the `Learn` (Brief) prose wall with zero sheet music and silently drops all MIDI input.
- **P0-4 (`app_controller.cpp:324-358`, `piano_remote.cpp:14-18`):** Soft Pedal (`CC 67`) is simultaneously the `PianoRemote` guard key and the rising-edge Demo/Replay trigger—holding `CC 67` to invoke a guarded command blasts Demo playback or resets Companion Mode, and expressive *una corda* pedaling aborts practice.
- **P0-5 (`profile_sync.cpp:224-245`, `home_dashboard.cpp:318, 608-612`):** Only Autopilot appends to `profile_.practice_history`. Daily Free Practice in `My Books`, `Lessons`, or `Warm-Up` leaves the user at `0 days · 0 sessions logged` forever.
- **P0-6 (`curriculum_modal.cpp:287-293`, `lesson_import_controller.cpp:52-69`):** One misclick on the Trash icon in `My Books` permanently deletes the imported `.json` file and mastery data with zero confirmation or undo.
- **P1-6 (`profile_store.hpp:40`, `profile_sync.cpp:47-61`):** Selecting any lesson silently overwrites `weekly_key.key_index` and locks `manual_override = true` (permanently disabling weekly key rotation).

---

## 2. Deliverables & Vertical Slices

### Slice 37.1 — Melody-First Default Progression & Unified Session Logging (`src/core/lesson_progress.cpp`, `src/core/lesson_engine.hpp`, `src/core/profile_store.hpp/.cpp`, `tests/`)
- **Melody-first `suggest_next_practice_step` (`src/core/lesson_progress.cpp`):**
  - Never return a blocking `Brief` step as the default entry; always open straight into playable sheet music (`Practice`).
  - Never auto-force `LessonPracticeMode::ChordSkeleton` on imported or unread scores. Default new pieces to **`LessonPracticeMode::WaitForNote`**, **`Phrase 0`** (when phrases exist, else full piece), and **`LessonHandMode::RightHand`** (if the phrase has treble notes, otherwise `LeftHand`, otherwise `HandsTogether`), with `play_other_hand_accomp = true`.
  - Keep `ChordSkeleton` (`Chord Map`) as a first-class, reversible user-selected lens—never an involuntary override.
  - Update `summarize_lesson_progress` so `brief_read` and `skeleton_clean` remain optional achievements rather than mandatory gates blocking phrase/tempo milestones.
- **Unified Practice Session Logging & Forgiving Weekly Rhythm (`src/core/profile_store.hpp/.cpp`):**
  - Extend `PracticeHistoryEntry` backward-compatibly in `profile.json` v1 with:
    - `std::string session_kind{"guided"};` (`"free"`, `"guided"`, `"my_pieces"`, `"curriculum"`, `"skill_lab"`)
    - `std::string active_lesson_id{};`
  - Add `struct WeeklyRhythmSummary { int days_practiced_this_week{0}; int weekly_goal_days{4}; int total_sessions{0}; int days_since_last_session{-1}; };` and pure helper `compute_weekly_rhythm(std::span<const PracticeHistoryEntry> history, std::int64_t today_epoch_day, int weekly_goal_days = 4) noexcept;` (using 7-day rolling or Monday-anchored week window deterministically from `epoch_day`—zero wall-clock calls in `src/core/`).
  - Add `int weekly_goal_days{4};` to `UserPreferences` (backward-compatible default `4`, clamped `[1, 7]`).
  - Add pure helper `record_practice_activity(UserProfile& profile, const PracticeHistoryEntry& entry)` that merges same-day free-practice activity cleanly (accumulating `duration_sec`, `lesson_runs_completed`, etc. without spamming duplicate tiny rows) or appends a distinct session entry.
  - Default `UserPreferences::sync_weekly_key_to_lesson` to `false` for fresh profiles (preserving existing saved profiles on load) and never silently flip `weekly_key.manual_override = true` during piece selection.
- **Catch2 TDD (`tests/lesson_engine_tests.cpp`, `tests/profile_store_tests.cpp`):**
  - Verify imported `.mxl` with auto-analyzed harmony opens directly into `WaitForNote` + `RightHand` + `Phrase 0` (NOT `ChordSkeleton` or `Brief`).
  - Verify unread built-in lesson (`t1_01`, `t6_03`) opens directly into playable melody (`WaitForNote`) with `Brief` optional.
  - Verify `record_practice_activity`, `compute_weekly_rhythm` (0 days, mid-week, goal met, gap > 4 days), and backward-compatible v1 `profile.json` load/save round-trip.

### Slice 37.2 — Decouple Soft Pedal (`CC 67`) From `PianoRemote` Guard & Replay (`src/core/piano_remote.hpp/.cpp`, `src/app/app_controller.cpp`, `src/app/piano_remote_dispatcher.cpp`, `tests/piano_remote_tests.cpp`)
- Remove the direct collision where rising-edge `CC 67` triggers Demo/Replay while also serving as the `PianoRemote` guard key:
  - In `src/core/piano_remote.hpp/.cpp`, replace `soft_pedal_held` / `require_soft_pedal_guard` with a clean, non-musical guard mechanism: when a score uses extreme outer keys (`< C1` or `>= C7`) or in Companion Mode, require holding **`A0` (MIDI 21) as a shift modifier** (or disabling outer-key remote when `A0` itself is in the score), leaving `CC 67` (*una corda*) 100% pure for expressive playing during active play.
  - Only allow an optional **double-tap `CC 67` while `Stopped`/`Paused`** (within `400 ms`) to trigger `Replay/Restart`—never a single press mid-performance.
- Update `tests/piano_remote_tests.cpp` to assert:
  - Pressing `CC 67` during active `Playing` / `WaitForNote` never triggers Demo or resets Companion Mode.
  - Guarded remote trigger (`A0` held + command key) resolves cleanly without triggering `GoHome` on release.

### Slice 37.3 — Non-Blocking Practice Entry, Safe Delete & Unified Studio Copy (`src/ui/lesson_view.cpp`, `src/ui/lesson_brief_view.cpp`, `src/ui/curriculum_modal.cpp`, `src/ui/autopilot_chrome.cpp`, `src/ui/home_dashboard.cpp`, `src/app/profile_sync.cpp`, `src/app/lesson_import_controller.cpp`)
- **Direct Playable Entry (`src/ui/lesson_view.cpp`):**
  - Always land on `LessonViewTab::Practice` when loading any curriculum or imported piece; display `Study Brief` as a calm optional tab/button (never auto-hijacking focus or dropping MIDI silently; if user explicitly visits `Study Brief` and presses a MIDI key, show a subtle toast `"Switch to Practice to play"` or let MIDI ring through synth without confusion).
  - Show `"Play the other hand"` accompaniment toggle whenever `hand_mode != LessonHandMode::HandsTogether` (fixing P2-4 where `WaitForNote` hid the toggle despite enabling accompaniment).
  - Restrict the in-view trouble-spot reminder banner (`lesson_view.cpp:1966-1991`) strictly to trouble spots belonging to the **currently open piece** (eliminating cross-lesson hijack P2-5).
- **Free Practice Session Tracking (`src/app/profile_sync.cpp`, `src/app/app_controller.cpp`):**
  - Track active practice elapsed seconds (incremented only while actively engaged in Lessons, Warm-Up, Flashcards, Etudes, Ear Trainer, Companion, or SRS) and automatically record into `profile_.practice_history` via `record_practice_activity` upon completing a lesson run, finishing a warm-up/etude, switching away after `>= 60 s` of active play, or exiting the app—flushing cleanly on desktop and Emscripten `IDBFS`.
- **Safe Delete with Confirmation (`src/ui/curriculum_modal.cpp`, `src/app/lesson_import_controller.cpp`):**
  - Clicking Delete on an imported piece opens a compact inline confirmation (`Delete "Title"? [Cancel] [Delete]`) or performs soft-delete with a 6-second Undo toast before unlinking the `.json` file from disk.
- **Unified Studio Vocabulary & Copy Fixes (`better-writing`):**
  - Strip redundant `"1. "` prefixes or omit `"%zu. "` when already numbered in `src/ui/lesson_brief_view.cpp:193` (fixes `"1. 1. Silently place..."`).
  - Parameterize `"30-Minute Session Complete"` / `"Start Today's 30-Minute Session"` to use the active preset duration (`15m / 30m / 45m / 60m`) in `autopilot_chrome.cpp`, `home_dashboard.cpp`, and `piano_remote_dispatcher.cpp`.
  - Standardize mode labels everywhere to **`Chord Map`**, **`Wait`**, **`Steady`**, **`Rubato`**.
  - Replace engineering jargon: `"TROUBLE-SPOT MICRO-SRS"` → `"Focus Spots"`, `"SM-2 spaced repertoire recall"` → `"Review Queue"`, and never stamp `"Road to Ballade"` on imported user scores (`musicxml_importer.cpp:1577`, `lesson_brief_view.cpp:176`).

---

## 3. Non-Goals / Guardrails

- Do **not** redesign the entire Home Dashboard layout or sidebar navigation yet (that is Phase 38).
- Do **not** remove `ChordSkeleton` (`Chord Map`), `Learn` Brief, or Autopilot—keep them intact as opt-in tools.
- Maintain strict `src/core/` purity (zero SDL/ImGui/libremidi/Emscripten/wall-clock calls) and backward compatibility with existing `profile.json` v1 files.

---

## 4. Exit Gate (Verification Criteria)

1. `cmake --build --preset native-debug && ctest --preset native-debug --output-on-failure` compiles with **0 warnings** under `-Wall -Wextra -Wpedantic` and passes 100% of Catch2 tests (including new melody-first defaults, `WeeklyRhythm`, Free Practice recording, and `CC 67` non-collision tests).
2. `emcmake cmake --preset web-release && cmake --build --preset web-release` compiles cleanly with **0 warnings**.
3. `grep -rnE --include='*.h' --include='*.hpp' --include='*.cpp' '#include\s*[<"](imgui|SDL|libremidi|emscripten)' src/core/` returns **0** matches.
4. `clang-format --dry-run --Werror` passes cleanly on all modified C++ files.
5. Headless verification:
   - `--import-lesson <sample.mxl>` opens directly into `Practice` (`Wait`, `Right hand`, `Phrase 1`) showing the actual imported melody—not block chords.
   - `--tab lessons --lesson t1_01` opens directly into playable Grand Staff (`Practice`), not a silent Brief wall.
   - `--profile /tmp/selfano_p37.json` round-trip verifies Free Practice logs to `practice_history` and updates Weekly Rhythm across relaunch.
   - Light & Dark screenshots verify clean copy (no `"1. 1."`, no `"TROUBLE-SPOT MICRO-SRS"`, dynamic duration labels, safe delete confirmation).

---

## 5. Verification Evidence (2026-12-24)

- `cmake --build --preset native-debug` compiled cleanly with **0 warnings** under `-Wall -Wextra -Wpedantic`.
- `ctest --preset native-debug --output-on-failure` passed **141/141** test cases (100%), including melody-first `suggest_next_practice_step`, `summarize_lesson_progress`, `record_practice_activity`, `compute_weekly_rhythm`, `profile.json` v1 round-trips, `A0` shift-guard `PianoRemote`, and `SoftPedalDoubleTapTracker` non-collision tests.
- `emcmake cmake --preset web-release && cmake --build --preset web-release` compiled cleanly with **0 project warnings**, producing `selfano.html`, `selfano.js`, `selfano.wasm`, and `selfano.data`.
- `grep -rnE --include='*.h' --include='*.hpp' --include='*.cpp' '#include\s*[<"](imgui|SDL|libremidi|emscripten)|steady_clock::now|system_clock::now|random_device' src/core/` returned **0 matches**.
- `clang-format --dry-run --Werror` passed cleanly on all modified C++ files.
- Headless verification (`Waltz_Opus_64_No._2_in_C_Minor.mxl`, `t1_01`, `t1_01 --lesson-tab learn`, `--open-curriculum`, and `--profile /tmp/selfano_p37/profile.json` with `--simulate-coach clean`) verified melody-first `Wait` + `Right hand` entry, Free Practice `practice_history` persistence (`session_kind: "curriculum"`, `weekly_goal_days: 4`, `sync_weekly_key_to_lesson: false`), clean Light/Dark screenshots at `1360x860` and `980x710`, and unified `My Pieces` / `Chord Map` / `Wait` / `Steady` / `Rubato` copy.
