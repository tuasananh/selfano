# Phase 48: Standard MIDI File (`.mid`) Importer & Score-Finding Guide (`Studio → My Pieces`)

**Status:** `[x] Complete` (Depends on Phase 47 — Track F: Guided Piano Journey & Onboarding)  
**Goal:** Expand `Studio → My Pieces` beyond `.mxl`/`.musicxml` by shipping a pure C++23 **Standard MIDI File (`.mid` / `.midi`) importer** so learners can effortlessly bring in anime, game, film, and pop piano arrangements—complete with intelligent LH/RH splitting, clean quantization, phrase slicing, harmonic analysis, and a helpful *"Where to find scores?"* guide.

**Required Skills:** `spec-phase-workflow`, `cpp23-tdd`, `midi-emscripten-interop`, `apple-hig-imgui`, `verification-and-review`  
**Design Reference:** [`docs/ux-guided-journey-spec.md`](../ux-guided-journey-spec.md) (Section 7.4 & Section 10)

---

## 1. Deliverables & Vertical Slices

### Slice 48.1 — Pure C++23 SMF Format 0 & Format 1 Parser (`src/core/midi_file_importer.hpp/.cpp`, `tests/midi_file_importer_tests.cpp`)
- Zero external dependencies (`piano_core` pure C++23, defensive byte-bounds checking, `<= 8 MiB` file limit, `<= 512` measures cap):
  - Parse `MThd` header (Format 0 single-track and Format 1 multi-track, `ticks_per_quarter`; cleanly reject SMPTE negative division with clear `std::expected` error).
  - Parse `MTrk` chunks: running status, Variable-Length Quantities (VLQ), NoteOn (`vel > 0`) / NoteOff (`vel == 0` or `0x80`), Damper Pedal (`CC 64` → `PedalSpan` hints!), Meta Events (`0x51` Set Tempo → tempo map, `0x58` Time Signature → meter changes, `0x59` Key Signature → `KeySignature`, `0x03` Track Name → title fallback).
  - **Intelligent Piano Hand Separation & Quantization:**
    - If a Format 1 file has 2 clear piano tracks (e.g., RH/LH or Track 1/Track 2), preserve track-to-staff assignment automatically.
    - For single-track (Format 0) or merged-track MIDIs, use **Dual-Threshold Hysteresis (`split ± 2` semitones, default `C4 = 60`, adjustable `G3..G4` in preview) + Voice-Leading Pitch Continuity** (routing middle-zone notes to whichever hand has the closest recent pitch/chord centroid, with `<= 12`-semitone per-hand span sanity) so ascending LH arpeggios and descending RH melodies stay on their natural staves.
    - Group chord-clustered onsets collectively before snapping onto `kTicksPerQuarter = 480` (`1/16` + automatic triplet snapping by default), trim overlapping legato/sustain tails cleanly to prevent messy endless tie chains, spell pitches from `FF 59` (or key estimation via `auto_harmony` when missing), slice into 4–8 bar phrases via `auto_partition_phrases`, and run `analyze_score_harmony` automatically.
  - Return the exact same `MusicXmlImportResult` / `LessonScore` pipeline so every imported `.mid` works identically with Guided Mode, Studio Tools, Bar Heatmap, Speed Lab, Memory Fade, Record & Listen Back, and `My Pieces` persistence!
- Catch2 TDD (`tests/midi_file_importer_tests.cpp`): programmatic binary SMF fixtures testing Format 0 split, Format 1 two-hand tracks, running status, tempo/meter/key meta events, triplets, `CC 64` pedal spans, and malformed/oversized file rejection.

### Slice 48.2 — Desktop, Web & CLI `.mid` Wiring + Split-Point Preview (`src/ui/import_lesson_modal.hpp/.cpp`, `src/app/lesson_import_controller.cpp`, `src/app/app_controller.cpp`, `src/ui/studio_view.cpp`)
- Extend Desktop `SDL_ShowOpenFileDialog`, global `SDL_EVENT_DROP_FILE` overlay, CLI `--import-lesson <path>`, and Emscripten `<input type="file" accept=".mxl,.musicxml,.xml,.mid,.midi">` + drag-and-drop to accept `.mid` / `.midi` seamlessly.
- In `ImportLessonModal`, when previewing a `.mid` file, add two quick controls:
  - **Hand Split Point** (`G3 .. G4`, default `C4` — re-splits preview instantaneously)
  - **Quantize Grid** (`1/8` / `1/16` / `1/16 + Triplets`)
- Add a clean, concise **"Where to find scores (.mxl / .mid)?"** expandable card / sheet inside `Studio → My Pieces` (covering public-domain classical sources like IMSLP / OpenScore and community notation sites like MuseScore / BitMidi with zero external network dependencies).

---

## 2. Exit Gate (Verification Criteria)

1. `cmake --build --preset native-debug && ctest --preset native-debug --output-on-failure` compiles with **0 warnings** and passes 100% of Catch2 tests (including `midi_file_importer_tests.cpp`).
2. `emcmake cmake --preset web-release && cmake --build --preset web-release` compiles cleanly with **0 warnings**.
3. `src/core/` purity grep returns **0 matches**; `clang-format --dry-run --Werror` clean on all modified files.
4. End-to-end Desktop (`--import-lesson sample.mid`) and headless Chromium Web upload checks verify `.mid` preview, split-point adjustment, Grand Staff rendering, and `IDBFS` reload persistence with 0 console/JS/HTTP errors.
5. Light & Dark screenshots verify `ImportLessonModal` for `.mid` and the *"Where to find scores?"* guide inside `Studio → My Pieces`.
