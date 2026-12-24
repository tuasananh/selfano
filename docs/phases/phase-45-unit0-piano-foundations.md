# Phase 45: Unit 0 — Piano Foundations (6 Interactive Mini-Lessons) & Finger Touch Grading

**Status:** `[x] Complete` (Depends on Phase 44 — Track F: Guided Piano Journey & Onboarding)  
**Goal:** Close the Day-1 absolute beginner and self-taught hidden-basics gap by building **Unit 0 (`u0_01`..`u0_06`)** — 6 crisp, interactive piano mini-lessons featuring eyes-up keyboard feel, 3-landmark reading, pitch-off rhythm pulse, accidentals/key signatures, MIDI-verified finger legato/staccato/dynamics, and first chords with clean syncopated sustain pedal.

**Required Skills:** `spec-phase-workflow`, `cpp23-tdd`, `music-notation-imgui`, `apple-hig-imgui`, `verification-and-review`  
**Design Reference:** [`docs/ux-guided-journey-spec.md`](../ux-guided-journey-spec.md) (Section 5)

---

## 1. Deliverables & Vertical Slices

### Slice 45.1 — Pure `FoundationsEngine` & MIDI Touch/Pedal Grading (`src/core/foundations_engine.hpp/.cpp`, `tests/foundations_tests.cpp`)
- Build pure C++23 `FoundationsEngine` supporting 6 interactive lesson types (zero wall-clock/UI/hardware calls; injected `now_ms`):
  - **`u0_01` Posture, Keyboard Map & Eyes-Up Feel:** Visual posture/curved-hand card + interactive Middle C (`C4`) landmark find + RH (`C4–G4`) & LH (`C3–G3`) 5-finger walk with eyes-up prompt.
  - **`u0_02` The 3 Grand Staff Landmarks (`G4`, `C4`, `F3`):** Anchor recognition + visual step (2nd) vs. skip (3rd) reading drill.
  - **`u0_03` Pulse, Counting & Basic Rhythms:** Pitch-off single-key tapping against a steady pulse for whole, half, quarter, and eighth notes + rests with beat-count callouts.
  - **`u0_04` Black Keys, Accidentals & Key Signatures:** Play `#`/`b` half-step pairs (`C→C#`, `B→Bb`, `F→F#`) + short 4-bar G-major demonstration of persistent key-signature sharps.
  - **`u0_05` Tone & Touch (Finger Legato, Staccato & `p` vs. `f`):**
    - **Finger Legato verifier:** Evaluates consecutive `NoteOn`/`NoteOff` timestamps (with damper pedal OFF): clean legato = gap `<= 50 ms` and overlap `<= 120 ms`.
    - **Staccato verifier:** Evaluates note duration `< 45%` of beat duration.
    - **Dynamic Contrast verifier:** Evaluates soft phrase (`vel < 62`) vs. bold phrase (`vel > 82`) on hardware MIDI (gracefully skips velocity gate on Virtual Piano/QWERTY with an informative note).
  - **`u0_06` First Chords (`I–IV–V–I`) & Clean Sustain Pedal:** Play `C → F → G → C` + syncopated pedal check (`CC 64` depressed `20..350 ms` *after* chord onset, lifted within `±180 ms` of next chord onset; gracefully skippable if user has no pedal).
- Catch2 TDD (`tests/foundations_tests.cpp`): unit tests covering all 6 lessons, legato gap/overlap bounds, staccato duration, velocity contrast + virtual fallback, and syncopated pedal timing.

### Slice 45.2 — Unit 0 Content & Rich Procedural Visual Diagrams (`assets/lessons/unit0.json`, `src/ui/pedagogy_diagrams.hpp/.cpp`, `src/ui/foundations_view.hpp/.cpp`)
- Bundle `assets/lessons/unit0.json` (and preload in Emscripten `selfano.data`).
- Build reusable, DPI-scaled procedural `ImDrawList` visual pedagogy diagrams (`src/ui/pedagogy_diagrams.hpp/.cpp`):
  - **Side-profile posture silhouette** (front half of bench, level/slightly sloping forearms, dropped shoulders, feet flat — `u0_01`)
  - **"Holding a Ball" curved hand arch** vs. collapsed wrist comparison (`u0_01`)
  - **2 & 3 black-key cluster map** pointing left to **C** and **F**, with mirrored LH `5-4-3-2-1` / RH `1-2-3-4-5` live key lighting (`u0_01`)
  - **Grand Staff-to-Keyboard Landmark Bridge** connecting `G4`, `C4`, `F3` down to keys + **Step vs. Skip** geometry cards (`u0_02`)
  - **Proportional Beat-Block Timeline** (`Whole = 4`, `Half = 2`, `Quarter = 1`, `Eighth = ½`) with pulsing beat indicator & tap ripples (`u0_03`)
  - **Half-step `#`/`b` arrow & key-signature spotlight** glowing simultaneously on staff and keyboard (`u0_04`)
  - **Live Finger Legato/Staccato Piano-Roll Ribbon** + velocity arc meter (`p` velvet vs. `f` arm-weight — `u0_05`)
  - **Two-lane Syncopated Pedal Timing Wave** (*Hands* stacked over *Foot/Pedal* with live `CC 64` trace — `u0_06`)
- Reuse `StaffRenderer` and `VirtualPiano` for interactive prompts with calm, non-punitive feedback.

### Slice 45.3 — `Course` Unit 0 Section & `Today` Step 1 Refresher Wiring (`src/ui/course_view.cpp`, `src/core/daily_plan.cpp`, `src/app/app_controller.cpp`)
- Add collapsible **Unit 0 — Piano Foundations (0/6)** at the top of `Course → Roadmap`.
- Wire `pinned_refresher_ids` from Onboarding into `Today` Step 1 so self-taught learners automatically clear checked gaps one 2-minute lesson per day without interrupting their Course Tier.

---

## 2. Exit Gate (Verification Criteria)

1. `cmake --build --preset native-debug && ctest --preset native-debug --output-on-failure` compiles with **0 warnings** and passes 100% of Catch2 tests (including `foundations_tests.cpp`).
2. `emcmake cmake --preset web-release && cmake --build --preset web-release` compiles cleanly with **0 warnings** and bundles `unit0.json`.
3. `src/core/` purity grep returns **0 matches**; `clang-format --dry-run --Werror` clean on all modified files.
4. Light & Dark screenshots verify `u0_01` (posture/keyboard diagram), `u0_05` (legato/staccato/dynamics meter), `u0_06` (syncopated pedal wave), and Unit 0 in `Course`.
5. Completing a pinned Unit 0 refresher from `Today` Step 1 removes it from `pinned_refresher_ids` and persists cleanly in `profile.json`.
