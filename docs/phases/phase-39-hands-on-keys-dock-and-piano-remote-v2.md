# Phase 39: Hands-On-Keys Direct Control Dock & `PianoRemote` v2

**Status:** `[x] Complete` (Depends on Phase 38 — Track E: Self-Directed Studio Bench Redesign)  
**Goal:** Eliminate mid-practice mouse hunting by replacing `LessonView`'s fake status chips and overloaded 15-item popover with a calm, auto-dimming **Single-Row Direct Control Dock**, completing **`PianoRemote` v2** (Hands, Loop, Phrase Prev/Next, Accompaniment, and unblocked Post-Run Coach actions), adding full 1-key computer-keyboard shortcuts, and fixing keyboard accessibility/focus rings across custom widgets.

**Required Skills:** `spec-phase-workflow`, `cpp23-tdd`, `apple-hig-imgui`, `better-interface`, `better-layout`, `verification-and-review`  
**Design Reference:** [`docs/ux-sdl-research.md`](../ux-sdl-research.md) (Sections 2.2, 3.1 Journey 3, P1-1/P1-2/P1-5, 4.2–4.3)

---

## 1. Why This Matters (Research & Audit Evidence)

- **P1-1 (`lesson_view.cpp:892-1106, 2038-2122`):** All 4 inline chips (`Chord shapes`, `Full piece`, `Right hand`, `60% · 46 BPM`) are fake toggles that open the same 350px scrolling `Practice settings` popover stuffed with 15+ controls. Switching hands or toggling Loop takes 2–3 clicks; isolating custom bars takes 5–6 clicks.
- **P1-2 (`piano_remote.hpp:38-144`, `piano_remote_dispatcher.cpp:170-294`, `lesson_view.cpp:577-586, 619-621`):** Hand switching, Loop toggle, Accompaniment, Prev/Next Lesson, and all Post-Run Coach actions are **unmapped** on `PianoRemote`. Worse, Post-Run Coach after `Steady` runs **blocks MIDI input**, forcing the pianist to reach for the mouse; `F7` hijacks `Wait` into `Steady`; `A7`/`B7`/`C#7`/`D#7` have zero inline key hints; and `A#0` Key Map disappears when Sidebar collapses.
- **P1-5 (`widgets.cpp:173-439`, `curriculum_modal.cpp:310-318`):** Custom segmented controls, pill buttons, toggles, and cards cannot be operated via keyboard Tab/Arrow/Enter and render no focus rings.
- **P2-6 (`lesson_view.cpp:740-1221`):** Stacked chrome squeezes the Grand Staff below 55% of viewport height.

---

## 2. Deliverables & Vertical Slices

### Slice 39.1 — Complete `PianoRemote` v2 Action Map & Pure Cycling Helpers (`src/core/piano_remote.hpp/.cpp`, `src/core/lesson_engine.hpp/.cpp`, `tests/piano_remote_tests.cpp`, `tests/lesson_engine_tests.cpp`)
- Expand/refine `PianoRemoteAction` and `kPianoRemoteBindings` (`src/core/piano_remote.hpp/.cpp`) with context-aware Lesson bindings covering every high-frequency pianist lever:
  - **Hand Cycle (`RH -> LH -> Both`):** map cleanly on Lessons (e.g., dedicated key `G#7` or `A#7` when in Lessons, keeping Focus toggle accessible via `F` / `B0` or clean non-conflicting map — document exact 16-key table cleanly in `kPianoRemoteBindings` so `Key Map` overlay is 100% accurate).
  - **Loop Toggle (`On/Off`):** mapped directly on Lessons.
  - **Phrase Stepping:** `Prev Phrase` + `Next Phrase` (fixing forward-only `A7` trap on 20-phrase pieces!).
  - **Post-Run Coach Control:** When Post-Run Coach is visible, `C8` accepts primary action (`Drill Bars X–Y` / `Next Phrase`), `G7` triggers `Retry`, and playing the opening chord of the passage dismisses Coach and starts cleanly (**no MIDI deadlock!**).
  - **Fix `F7` Hijack:** In `Wait` mode, `F7` toggles Pause/Resume (or starts Demo if stopped) rather than silently switching `practice_mode` to `SteadyPulse`!
- Add Catch2 tests in `tests/piano_remote_tests.cpp` and `tests/lesson_engine_tests.cpp` verifying all new Lesson remote actions, bidirectional phrase stepping, `F7` preserving `WaitForNote`, and live MIDI dismissal of Post-Run Coach.

### Slice 39.2 — Calm Single-Row Direct Control Dock & Auto-Dimming Chrome (`src/ui/lesson_view.hpp/.cpp`, `src/app/piano_remote_dispatcher.cpp`)
- **Single-Row Direct Control Dock (`src/ui/lesson_view.cpp`):**
  - Replace the multi-row prompt card + fake status chips with **one compact top header + one single-row direct control dock** (`height ~40px`, reserving **`>= 70%`** viewport height for the Grand Staff):
    - **Header row:** `[<]` Back/Library · Piece Title · Breadcrumb (`Whole > Phrase 2 (mm. 9–16)`) with `<` `>` phrase arrows · `[Study Brief]` · `[•••]` Advanced Overflow.
    - **Direct Control Dock (every control acts immediately on 1 click, zero popover needed):**
      1. **Hands:** `[LH | RH | Both]` inline segmented pill
      2. **Mode:** `[Wait | Steady | Rubato | Chord Map]` inline segmented pill
      3. **Tempo:** `[-] 72 BPM [+]` + compact `↗` Auto-Ramp toggle pill (with clean-pass dots `● ○`)
      4. **Loop & Accomp:** `[Loop]` toggle pill + `[Accomp]` toggle pill (shown whenever single-hand)
      5. **Transport:** `[▶ Listen]` (`E7`), `[↻ Restart]` (`G7`), and `[Play/Pause]` (`F7`, when in `Steady`)
  - **Soundslice-Style Auto-Dimming:** Track time since last incoming MIDI `NoteOn` in `LessonView`. While MIDI notes are actively streaming (e.g., within 1.5s of last note and mouse not hovering dock), smoothly lerp dock alpha down to `~0.38` so the Grand Staff commands 100% visual focus, snapping back to `1.0` immediately on hover, pause, or completion.
  - **Tidy `[•••]` Overflow Popover:** Move rare/advanced tools here (`Speed Lab` transforms, `Memory Fade`, `Metronome`, `Show Fingerings / Harmony`, `Mark Mastered`, `Add to Review Queue`, `Reset Progress`)—cutting popover height by >60%.
- **Discoverable Key Hints & Always-Reachable Key Map:**
  - Show subtle inline keycap hints (`E7`, `G7`, `C#7/D#7`, `B7`, Hand/Loop key) on dock controls whenever hardware MIDI IN is active.
  - Keep a tiny, unobtrusive corner pill (`Key Map · A#0`) visible in the top-right/bottom-right even when Sidebar is collapsed in Focus Mode.
- **Unblock Post-Run Coach MIDI (`src/ui/lesson_view.cpp:577-586`):**
  - Allow MIDI input during Post-Run Coach after `Steady` runs, and show keycap hints on Coach buttons (`Drill Bars X–Y [C8 / Enter]`, `Retry [G7 / R]`).

### Slice 39.3 — Complete 1-Key Desktop Shortcuts & Custom Widget Keyboard Accessibility (`src/app/app_controller.cpp`, `src/ui/widgets.cpp`, `src/ui/curriculum_modal.cpp`)
- **1-Key Practice Shortcuts (active when no text input is focused):**
  - `Space`: Start / Pause / Resume (or trigger primary Hero CTA on Bench Home)
  - `R`: Restart current passage/loop
  - `1` / `2` / `3`: Hands `LH` / `RH` / `Both`
  - `W`: Toggle `Wait` ↔ `Steady`
  - `←` / `→`: Previous / Next phrase (with `Shift+←/→` stepping by single bar)
  - `-` / `=` (or `,` / `.`): Decrease / increase BPM by `5`
  - `L`: Toggle Loop; `A`: Toggle Accompaniment; `M`: Toggle Metronome; `D`: Listen to Demo
  - `Esc`: Dismiss popover/Coach or trigger End Session
- **Accessible Custom Widgets (`src/ui/widgets.cpp`, `src/ui/curriculum_modal.cpp`):**
  - Upgrade `segmented_control` (`widgets.cpp:366-439`) to support `ImGuiNav` focus + Left/Right/Enter/Space selection (not mouse-click X coordinate only).
  - Render crisp Apple HIG focus rings (`ds::palette().accent` 2px outer stroke) on `pill_button`, `icon_button`, `toggle_switch`, `segmented_control`, `sidebar_nav_item`, and selectable piece cards whenever `ImGui::IsItemFocused()` under keyboard navigation.

---

## 3. Non-Goals / Guardrails

- Do **not** build the Bar Mastery Heatmap strip or Focus Mode re-engraving yet (that is Phase 40).
- Never conflict with QWERTY virtual piano input: when virtual piano QWERTY typing mode is explicitly active (no hardware MIDI connected and virtual keyboard dock focused/enabled), gate single-letter shortcuts cleanly or document modifier behavior (`Ctrl/Alt` fallback) so QWERTY piano users can still test notes effortlessly.
- Keep `src/core/` 100% free of UI/SDL/MIDI dependencies.

---

## 4. Exit Gate (Verification Criteria)

1. `cmake --build --preset native-debug && ctest --preset native-debug --output-on-failure` compiles with **0 warnings** under `-Wall -Wextra -Wpedantic` and passes 100% of Catch2 tests (including `PianoRemote` v2 lesson actions, `F7` non-hijack, and Coach MIDI unblocking).
2. `emcmake cmake --preset web-release && cmake --build --preset web-release` compiles cleanly with **0 warnings**.
3. `src/core/` purity check returns **0** matches; `clang-format --dry-run --Werror` clean on all modified files.
4. Headless Light & Dark screenshots at `1360×860` and `980×710` verify:
   - Single-row direct control dock renders cleanly without wrapping or overflow.
   - Grand Staff occupies **`>= 70%`** of viewport height in Focus Mode.
   - Active MIDI dimming, inline keycap hints, corner `Key Map` pill (with sidebar collapsed), and unblocked Post-Run Coach key hints all render crisply.
   - Keyboard Tab/Arrow navigation shows visible focus rings on segmented controls and buttons.

---

## 5. Verification Evidence (Completed 2026-12-24)

- **Native Build & Unit Tests:** `cmake --build --preset native-debug` compiled with **0 warnings** (`-Wall -Wextra -Wpedantic`); `ctest --preset native-debug --output-on-failure` passed **146/146** test cases (including `PianoRemote` v2 lesson actions, `cycle_lesson_hand`, `step_phrase_index`, `F7` Wait-mode preservation, and unblocked Post-Run Coach MIDI).
- **Emscripten WebGUI Build:** `emcmake cmake --preset web-release && cmake --build --preset web-release` compiled with **0 project warnings**, producing `selfano.html`, `selfano.js`, `selfano.wasm`, and `selfano.data`.
- **Architecture Purity & Formatting:** `src/core/` purity grep returned **0** matches; `clang-format --dry-run --Werror` clean on all Phase 39 files.
- **Visual Inspection:** Headless Light & Dark screenshots inspected at `1360×860` and `980×710` (`t1_01`, `t6_04` with `--show-key-hints`, `--simulate-coach imperfect`, `--open-lesson-settings`) verified single-row direct dock with responsive 980px wrapping, compact 108px top chrome leaving `> 85%` viewport below dock (`>= 70%` staff share), crisp overflow popover without combo label clipping, Coach `[C8]`/`[G7]` key hints, and accurate non-conflicting sidebar key hints.
