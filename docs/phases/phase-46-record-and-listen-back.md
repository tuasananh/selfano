# Phase 46: Record & Listen Back ("The Musicianship Mirror") & Mastery Self-Check

**Status:** `[x] Complete` (Depends on Phase 45 — Track F: Guided Piano Journey & Onboarding)  
**Goal:** Give self-taught pianists the #1 tool for building genuine musicianship without a teacher in the room: 1-click **Record & Listen Back** of their own MIDI performance (with velocities and sustain pedal played back through their piano or synth), paired with a calm **Human Mastery Self-Check**, Step 4 Mini-Performance rotation, and Concert List replay.

**Required Skills:** `spec-phase-workflow`, `cpp23-tdd`, `midi-emscripten-interop`, `apple-hig-imgui`, `verification-and-review`  
**Design Reference:** [`docs/ux-guided-journey-spec.md`](../ux-guided-journey-spec.md) (Sections 3.5, 6.2 & 7.1)

---

## 1. Deliverables & Vertical Slices

### Slice 46.1 — Pure `TakeRecorder` & Playback Serialization (`src/core/take_recorder.hpp/.cpp`, `tests/take_recorder_tests.cpp`)
- Build pure C++23 `TakeRecorder` (`src/core/take_recorder.hpp/.cpp`) fed strictly from main-thread drained MIDI events (zero audio-thread allocation):
  - Captures `RecordedMidiEvent { double offset_ms; std::uint8_t note; std::uint8_t velocity; bool is_note_on; bool is_damper_pedal; }`.
  - Cleanly closes any hanging notes/pedal on `stop_recording(now_ms)` and clamps/trims leading silence optionally (`trim_leading_silence_ms`).
  - Produces deterministic `std::vector<LessonPlaybackNote>` (respecting damper pedal sustain extension!) + live `active_replay_midi_notes(replay_elapsed_ms)` for synced Virtual Piano & playhead visualization.
  - Supports lightweight JSON persistence of the learner's latest/best take summary per piece (`last_recorded_epoch_day`, `recorded_bpm`, optional local take file under `<pref_dir>/takes/` on desktop and `/persist/takes/` on Web `IDBFS`).
- Catch2 TDD (`tests/take_recorder_tests.cpp`): verify note-on/off pairing, hanging-note auto-close, `CC 64` damper sustain extension during playback, trim behavior, and replay cursor queries.

### Slice 46.2 — Context-Aware `[● Record]` & Listen-Back Transport (`src/ui/lesson_view.hpp/.cpp`, `src/app/app_controller.cpp`, `src/midi/midi_scheduler.hpp/.cpp`)
- Surface **`[● Record]`** cleanly:
  - **Guided Mode:** Hidden during slow Wait note-learning; automatically appears right beside `Listen` / `Restart` during Hands-Together full-tempo playthroughs and Mastery Checks.
  - **Studio Tools (`My Pieces` & `Course`):** Always available on the dock.
- After stopping a recording, show a compact inline **Listen-Back Bar**:
  - `[ ▶ Play My Take ]` · `[ Compare with Demo ]` · `[ Record Again ]` · `[ Keep ]`
  - Playing back streams exact recorded notes & dynamics through MIDI OUT (Korg LP-380 speakers) or `AudioSynth` while lighting keys on the Virtual Piano dock.

### Slice 46.3 — Human Mastery Self-Check, Step 4 Mini-Performance & Concert List (`src/ui/lesson_view.cpp`, `src/ui/course_view.cpp`, `src/core/daily_plan.cpp`)
- When MIDI metrics qualify a Course lesson for **Mastered**, offer a calm **Mastery Self-Check**:
  - *"Play it through once & listen back — did it feel relaxed and musical?"* → **`[ Yes, Mastered! ]`** / **`[ Practice a bit more ]`**.
- Wire **Step 4 Rotation C (Mini-Performance)** in `Today` and **`[ Record Take ]` / `[ Play Last Take ]`** buttons on every piece in `Course → Concert List`.

---

## 2. Exit Gate (Verification Criteria)

1. `cmake --build --preset native-debug && ctest --preset native-debug --output-on-failure` compiles with **0 warnings** and passes 100% of Catch2 tests (including `take_recorder_tests.cpp`).
2. `emcmake cmake --preset web-release && cmake --build --preset web-release` compiles cleanly with **0 warnings**.
3. `src/core/` purity grep returns **0 matches**; `clang-format --dry-run --Werror` clean on all modified files.
4. Light & Dark screenshots verify context-aware `[● Record]` (absent in Wait RH, present in Hands-Together playthrough & Studio Tools), inline Listen-Back bar, and Mastery Self-Check card.
5. Live headless Chromium CDP check confirms recording via Virtual Piano/QWERTY, playing back via WebAudio `AudioSynth` with zero audio/console errors, and `IDBFS` take persistence across reload.
