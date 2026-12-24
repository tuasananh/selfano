# Phase 38: Repertoire-First "Studio Bench" Home & First-Class `My Pieces`

**Status:** `[x] Complete` (Depends on Phase 37 — Track E: Self-Directed Studio Bench Redesign)  
**Goal:** Transform Selfano's cold launch and navigation from a cluttered 14-item drill cockpit into a calm, repertoire-first **Studio Bench** with one clear Hero Resume action (`<= 15 s` to first note), promote **`My Pieces` + `.mxl` import** (and visible global drag-and-drop) to top-level navigation, add non-gating **Reach Piece** analysis on import, and introduce **10m / 15m Piece-Synced Guided Sessions**.

**Required Skills:** `spec-phase-workflow`, `cpp23-tdd`, `apple-hig-imgui`, `self-directed-learning-ux`, `better-layout`, `better-writing`, `verification-and-review`  
**Design Reference:** [`docs/ux-sdl-research.md`](../ux-sdl-research.md) (Sections 1.3–1.4, 2.1, 4.2–4.3)

---

## 1. Why This Matters (Research & Audit Evidence)

- **P0-2 (`home_dashboard.cpp`, `app_shell_chrome.cpp`, `curriculum_modal.cpp:183-187`):** `My Books` and `.mxl` import have zero presence on Home or Sidebar—hidden 3 levels deep inside `Guided Lessons -> All Lessons -> Classical Curriculum -> My Books` (10–13 clicks to play imported melody). Global drag-and-drop works (`app_controller.cpp:893-898`) but is completely unadvertised.
- **P1-3 & P1-4 (`home_dashboard.cpp:183-250, 529-599`, `app_shell_chrome.cpp:25-261`):** Cold launch presents 14 sidebar items, 2 competing Primary CTAs (`Start Session` and `Lessons`), 3 fixed-height Bento cards (clipping long titles at `home_dashboard.cpp:259, 427`), and 6 stage tiles duplicating the sidebar 100%—while demanding a rigid `30m/45m/60m` Autopilot that delays music by 15 minutes of drills.
- **SDL & Benchmark Proof (Knowles, Brilliant, Flowkey, Yousician):** Leading with a single Hero **Resume Active Piece** card (+ a guilt-free **2-Min Quick Run** floor) cuts decision paralysis and raises evening bench starts without sacrificing structured practice for learners who want it.

---

## 2. Deliverables & Vertical Slices

### Slice 38.1 — Core `ReachPieceAnalysis`, `NextSessionBookmark` & `10m/15m` Piece-Synced Autopilot (`src/core/lesson_score.hpp/.cpp`, `src/core/autopilot.hpp/.cpp`, `src/core/profile_store.hpp/.cpp`, `tests/`)
- **Reach Piece Analyzer (`src/core/lesson_score.hpp/.cpp`):**
  - Add `struct ReachPieceSummary`:
    - `bool is_reach_piece{false};` (true if dense/advanced: e.g., `>= 4` sharps/flats, wide chord spans `> 9` semitones, fast notes/16ths, or `>= 24` bars)
    - `int max_hand_span_semitones{0};`
    - `int accidental_count{0};`
    - `std::size_t phrase_count{0};`
    - `std::string coach_note;` (calm, respectful non-gating guidance, e.g., *"Ambitious Reach Piece (4 sharps · wide LH leaps). Start with Phrase 1 right hand at 60% for a quick win."*)
    - `std::string suggested_bridge_lesson_id;` (optional matched stepping-stone from built-in curriculum based on meter/key/texture, e.g., `t2_02` for 3/4 waltz, `t5_04` for minor waltz)
  - Implement pure `analyze_reach_piece(const LessonScore& score)` with Catch2 tests covering beginner scores vs. dense Romantic/anime `.mxl` imports.
- **Session Bookmark (`src/core/profile_store.hpp/.cpp`):**
  - Add `struct NextSessionBookmark`:
    - `std::string lesson_id{};`
    - `std::optional<std::size_t> phrase_index{};`
    - `std::optional<std::pair<std::size_t, std::size_t>> custom_bar_range{};`
    - `LessonHandMode hand_mode{LessonHandMode::RightHand};`
    - `LessonPracticeMode practice_mode{LessonPracticeMode::WaitForNote};`
    - `double target_bpm{0.0};`
    - `std::string summary_label{};` (e.g., `"Phrase 2 (Bars 9–16) · Right hand"`)
  - Persist `std::optional<NextSessionBookmark> next_session_bookmark;` backward-compatibly in `UserProfile` (`profile.json` v1). Automatically update bookmark whenever the pianist practices a piece so cold launch always knows exact resuming context.
- **Flexible & Piece-Synced Autopilot (`src/core/autopilot.hpp/.cpp`):**
  - Extend `AutopilotDurationPreset` with `Quick10` (10 min) and `Compact15` (15 min) alongside `Standard30`, `Focused45`, `Conservatory60`.
  - Add `bool repertoire_first{false};` option to `build_autopilot_schedule(...)` so learners can start with their active piece (`Stage3Lessons`) or run a piece-synced 10–15 min focused session (2m Key Warm-Up in piece key → 8–10m Active Piece → 2–3m Focus Spots/Ear).
  - Add Catch2 unit tests in `tests/autopilot_tests.cpp` and `tests/profile_store_tests.cpp`.

### Slice 38.2 — Streamlined 5-Destination Sidebar & First-Class `My Pieces` View (`src/ui/app_shell_chrome.hpp/.cpp`, `src/ui/curriculum_modal.hpp/.cpp`, `src/app/app_controller.hpp/.cpp`)
- **Streamlined Navigation (`src/ui/app_shell_chrome.cpp`):**
  - Replace the 10-row sidebar with **5 clear top-level destinations** (preserving `Audio & MIDI` pill, Theme toggle, `Key Map`, and Dev Tools under a quiet utility menu):
    1. **Bench** (`AppMode::Home`) — Studio Bench landing screen
    2. **My Pieces** *(new dedicated top-level mode/view, not hidden inside a modal!)* — user-imported `.mxl`/`.musicxml` library, prominent **`Import Score (.mxl / .musicxml)`** CTA, inline drag-and-drop card, per-piece progress, Edit/Delete (safe confirm), and 1-click Play.
    3. **Curriculum** — full-page or clean browser for the 52-lesson *Road to Chopin Ballade No. 1* + Tier 1–10 Chapter Guides.
    4. **Skill Lab** — clean segmented hub hosting on-demand **Key Warm-Up**, **Sight-Reading Etudes**, **Flashcards**, **Ear Training**, **Companion Mode**, and **Review Queue (SRS)** (zero feature removal; every existing engine stays 1 click away without crowding the sidebar).
    5. **Guided Session** — elective `10m / 15m / 30m / 45m / 60m` Autopilot with Piece-Synced & Repertoire-First toggle.
- **Global Drag-and-Drop Overlay (`src/app/app_controller.cpp`, `src/ui/app_shell_chrome.cpp`):**
  - Listen for `SDL_EVENT_DROP_BEGIN` / `SDL_EVENT_DROP_COMPLETE` (and Emscripten HTML5 `dragenter`/`dragleave`) to display a crisp translucent Apple HIG drop overlay (`"Drop .mxl or .musicxml to add to My Pieces"`) over any screen.
- **Upgraded Import Preview (`src/ui/import_lesson_modal.cpp`):**
  - Display the auto-partitioned **Phrase Map** (`Phrase 1 (mm. 1–8) · Phrase 2 (mm. 9–16) ...`), the calm **Reach Note** from `analyze_reach_piece` (with optional bridge lesson link if applicable), and primary CTA **`Open & Play Phrase 1`** (opening immediately into playable melody).

### Slice 38.3 — Studio Bench Home Redesign (`src/ui/home_dashboard.hpp/.cpp`, `src/app/app_controller.cpp`)
- Redesign `HomeDashboard` around **one dominant Hero card** and **zero redundant tiles**:
  1. **Header:** `"Studio Bench"` + calm **Weekly Practice Rhythm** dots (`● ● ● ○ · 3/4 days this week`) + active MIDI pill.
  2. **Primary Hero Card (Single Primary CTA):**
     - Active piece title, composer/source badge (`My Pieces` or `Tier N`), exact **Next-Session Bookmark** (`Next up: Phrase 2 (Bars 9–16) · Right hand · Last clean 70%`), compact phrase-progress strip.
     - **One Primary CTA:** **`Resume Phrase 2  [Space / C8]`** (jumps directly into playable Grand Staff at saved phrase/hand/tempo).
     - Quiet secondary actions inline: **`2-Min Quick Run`** (sets single phrase, 1 clean pass goal) and **`90s Key Warm-Up`** (launches Warm-Up in the active piece's key).
     - First-run state (no user activity yet): welcoming *"What do you want to play today?"* hero with `Import .mxl Score`, 3 instant-win signature pieces (*Minuet in G*, *Chopin Prelude in E Minor*, *Ballade No. 1 Opening*), and `Start Guided Curriculum`.
  3. **Quick Utility Row (3 adaptive `auto_resize_y` cards — zero fixed-height clipping!):**
     - **Import / My Pieces** (`Drop .mxl or open library · N pieces`)
     - **Focus Spots** (`N trouble bars ready to drill` — 1-click jump straight into looped bars)
     - **Guided Session** (`10m / 15m / 30m · Piece-Synced` selector + `Start`)
  4. **Recent Pieces Shelf:** Up to 3 recently practiced pieces with clean title wrapping, progress indicator, and 1-click resume.
- Enable `Space` on Bench Home (and `C8` on `PianoRemote`) to immediately launch the Hero Resume CTA instead of forcing a 30-min Autopilot.

---

## 3. Non-Goals / Guardrails

- Do **not** redesign the inside of `LessonView`'s practice toolbar or `PianoRemote` mid-practice bindings yet (that is Phase 39).
- Preserve all CLI flags (`--tab home|warmup|flashcards|etude|lessons|companion|srs|ear|autopilot|devtools`, `--lesson`, `--import-lesson`) so existing smoke scripts and automated checks continue working seamlessly.
- Enforce zero fixed-height card clipping (`auto_resize_y` on dynamic cards) at both `1360×860` and `980×710`.

---

## 4. Exit Gate (Verification Criteria)

1. `cmake --build --preset native-debug && ctest --preset native-debug --output-on-failure` compiles with **0 warnings** under `-Wall -Wextra -Wpedantic` and passes 100% of Catch2 tests (including `analyze_reach_piece`, `NextSessionBookmark` persistence, and `10m/15m` Piece-Synced `Autopilot`).
2. `emcmake cmake --preset web-release && cmake --build --preset web-release` compiles cleanly with **0 warnings**.
3. `src/core/` purity check returns **0** matches; `clang-format --dry-run --Werror` clean on all modified files.
4. Journey verification:
   - Cold launch → **1 click or `Space`/`C8`** reaches playable Grand Staff on active piece (`<= 15 s`).
   - Cold launch → **`My Pieces` → `Import Score` → `Open & Play Phrase 1`** reaches playable RH melody in **<= 3 actions** (or 1 drag-and-drop + 1 click).
5. Light & Dark headless screenshots at `1360×860` and `980×710` verify zero clipping on Studio Bench Home, `My Pieces`, `Skill Lab`, and Import Preview modal; live Chromium CDP check on `web-release` confirms 0 console/JS/HTTP errors and working Web drag-and-drop overlay.

---

## 5. Verification Evidence (2026-12-24)

- `cmake --build --preset native-debug` compiled cleanly with **0 warnings** under `-Wall -Wextra -Wpedantic`.
- `ctest --preset native-debug --output-on-failure` passed **144/144** test cases (100%), including `analyze_reach_piece`, `NextSessionBookmark` v1 persistence, and `10m/15m` + `repertoire_first` `Autopilot` scheduling tests.
- `emcmake cmake --preset web-release && cmake --build --preset web-release` compiled cleanly with **0 project warnings**.
- `src/core/` purity check returned **0 matches**; `clang-format --dry-run --Werror` clean on all modified/created C++ files.
- Headless Light & Dark screenshots inspected at `1360x860` and `980x710` across first-run Studio Bench Home, returning Studio Bench Home with imported `.mxl` + Focus Spot, top-level `My Pieces` (with Reach Piece badge & stepping-stone link), and `Skill Lab` hub — confirmed zero clipping, zero overlap, and crisp Inter + Bravura typography.
- Live headless Chromium CDP check on `build/web-release` confirmed **0 console errors, 0 JS/WASM exceptions, 0 HTTP errors**, active Web drag-and-drop hook (`__selfanoDropInstalled`, `_selfano_on_web_drag_state`), sharp WebGL Studio Bench rendering, and verified `IDBFS` `/persist/profile.json` persistence (`weekly_goal_days: 5`) across `Page.reload({ ignoreCache: true })`.
