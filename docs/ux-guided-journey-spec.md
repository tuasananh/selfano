# Selfano — Guided Piano Journey, Onboarding & UX Spec (Baseline v1)

> **Status:** Finalized Spec v2 (All open questions resolved — Ready for Phase 42 implementation)  
> **Date:** 2026-12-24  
> **Scope:** Product, Pedagogy, Onboarding, and UI/UX baseline for **Track F (Phases 42–48)** — unifying Selfano's 41-phase music/MIDI engine behind a calm, zero-confusion **Learn Piano First (`Today` + `Course`) / Songs I Like (`Studio`)** experience, complete with interactive Onboarding, Unit 0 Foundations, and all-in-one musicianship tools.  
> **Builds On:** Phases 1–41 (SMuFL Grand Staff, lock-free MIDI/audio, 52-lesson curriculum, `.mxl`/`.musicxml` importer, auto-harmony, Tempo Ramp, Speed Lab, Memory Fade, Bar Mastery Heatmap, musicality diagnostics, and Desktop + Emscripten WebAssembly parity).

---

## 1. Problem Statement: Why the Current Redesign Still Feels Confusing

Across Phases 1–41, Selfano built an extraordinary C++23 piano engine. However, the current UI (`Track E`) still creates immediate cognitive friction for both first-time and returning learners:

1. **Two competing learning philosophies stitched side-by-side:** The sidebar exposes 5 overlapping destinations (`Bench`, `My Pieces`, `Curriculum`, `Skill Lab`, `Guided (30m)`), while `Home` renders a hero card, 3 utility cards, 3 recent cards, Weekly Key controls, Focus Spots, and Guided Session presets all at once. Users cannot tell *which* entry point is the real learning path.
2. **No front door, hardware handshake, or placement:** Cold launch drops learners onto a dashboard full of jargon (`Wait | Steady | Rubato | Chord Map`, `Ramp`, `Accomp`, `Focus`, `Weekly Key`, `C8 / A7 / G#7` badges) without verifying MIDI/audio/pedal or answering *"Where do I start?"* and *"Did I miss any beginner basics?"*
3. **Practice screen defaults to a 12-button cockpit:** Even during a simple beginner phrase, `LessonView` exposes every power-user control simultaneously instead of guiding one clear step at a time.
4. **Missing pillars for an "entire piano journey inside Selfano":**
   - No interactive **Unit 0** for Day-1 physical & notation fundamentals (posture, Middle C, eyes-up feel, pulse, finger legato/staccato, dynamics, basic pedal).
   - No **Record & Listen Back** mirror for self-taught musicality evaluation.
   - Theory & rhythm beyond Unit 0 are passive prose instead of interactive **Rhythm Tap** & **Play-the-Chord** drills.
   - No `.mid` (Standard MIDI File) import for anime/pop/game arrangements where `.mid` is far more common than `.mxl`.
   - No single **My Piano Journey** view tracking Reading Level independently from Course Tier, Keys Mastered, and a playable Concert List.

---

## 2. Core Product Identity & Learner Model

### Target Learner: Option C (Self-Taught Core + Complete Beginner Ready)
- **Primary persona:** Self-taught pianist (owns a digital MIDI piano such as Korg LP-380, or uses on-screen/QWERTY fallback) who wants to **learn the piano properly** without blind spots, while spending the rest of their time **learning songs they love** (`.mxl`/`.mid` anime, classical, game, or pop arrangements).
- **Swiss-Cheese Skill Reality:** Self-taught learners have uneven skills (e.g., Tier 3–5 finger dexterity paired with Level 1 sight-reading and unknown beginner gaps). Therefore, Selfano **decouples Reading Level from Course Tier** and supports **fast-track verification + targeted Unit 0 refreshers** instead of forcing everyone through baby lessons or skipping fundamentals blindly.

### Dual-Goal Mental Model
1. **Primary Goal — "Teach me the piano properly":** Served by **`Today`** (calm daily 4-step guided path) and **`Course`** (full Unit 0 → Tier 10 roadmap, 4-pillar journey, and Concert List).
2. **Secondary Goal — "Let me learn pieces I like":** Served by **`Studio`** (`My Pieces` for `.mxl`/`.musicxml`/`.mid` imports + `Free Tools` for manual drills).

---

## 3. Information Architecture & Screen Specifications

### 3.1 Sidebar Navigation (3 Unmistakable Destinations)

| Tab | Plain-English Purpose | Replaces |
| :--- | :--- | :--- |
| **`Today`** | Your daily 4-step guided piano session | `Bench` + `Guided (30m)` |
| **`Course`** | Unit 0 → Tier 10 roadmap, 4-pillar Journey, Concert List & Check-In | `Curriculum` (modal/view) |
| **`Studio`** | `My Pieces` (`.mxl`/`.mid` songs you love) + `Free Tools` (manual drills) | `My Pieces` + `Skill Lab` |

*Quiet Sidebar Footer (unchanged ergonomics):* Audio & MIDI status pill + popover, Virtual Piano Dock toggle, Light/Dark theme toggle, Settings / Diagnostics menu (`...`).  
*Piano Remote key badges (`C8`, `A7`, `G#7`, etc.):* **Hidden by default** on fresh profiles (`show_piano_remote_hints = false`); opt-in via Settings or Piano Remote overlay so new eyes never see cryptic note names on buttons.

### 3.2 Screen 1 — `Today` (Default Home Screen)
- **Layout:** Single centered plan card + compact session-length selector (`15m | 30m | 45m`) + forgiving Weekly Rhythm pill (`3/4 days this week`) + one quiet footer link (`Want to play a song you like instead? [Open My Pieces →]`).
- **Removed from Home:** Weekly Key jargon card, competing 3-card utility row, duplicate 3-card shelf, and standalone Focus Spots card (due trouble spots fold directly into Step 3 automatically).
- **The 4-Step Daily Plan (Goal-Based, Not Countdown-Stressed):**
  1. **Step 1 — Arrive & Unlock (~2–6 min):**
     - Priority A: Next **pinned Unit 0 refresher** or **just-in-time Concept / Rhythm / Harmony / Technique micro-lesson** needed before today's lesson.
     - Priority B: **Key & Harmony Warm-Up** automatically matched to today's Course lesson key (or next unmastered key in the 24-key progression).
  2. **Step 2 — Sight-Reading Gym (~3–10 min):**
     - Calibrated strictly to the learner's independent **Reading Level** (not Course Tier!).
     - Goal: `N` weak-shape flashcards + `M` fresh unseen passages played straight through.
  3. **Step 3 — Course Lesson (~8–22 min):**
     - Active lesson from `Course` (Unit 0 → Tier 10), opening directly to the exact next guided phrase/step.
     - If a due trouble spot exists for the active piece, opens with a quick 2-rep Focus Check before continuing the phrase.
  4. **Step 4 — Lock It In (~2–7 min, Rotates Across Sessions):**
     - **Rotation A (Memory):** Play a due mastered phrase from memory / chord map (keeps Concert List alive).
     - **Rotation B (Ear & Harmony):** Melodic/chord ear prompts in today's key.
     - **Rotation C (Mini-Performance):** Record one full playthrough of a mastered section & listen back!
- **Exact Budget Goal Table (`15m` / `30m` / `45m`):**

| Daily Budget | Step 1 (Arrive & Unlock) | Step 2 (Sight-Reading) | Step 3 (Course Lesson) | Step 4 (Lock It In) |
| :--- | :--- | :--- | :--- | :--- |
| **`15 min`** *(Quick Day)* | 1 pinned refresher *or* 1 quick 1-octave scale + cadence (~2m) | 4 flashcards + 1 fresh 4-bar passage (~3m) | 1 guided phrase milestone (~8m) | 2 ear prompts *or* 1 memory phrase *or* 1 short take (~2m) |
| **`30 min`** *(Recommended)* | 1 pinned refresher/concept *or* 1 full key circuit (~3–4m) | 8 flashcards + 2 fresh passages (~6–7m) | 2–3 guided milestones + due trouble check (~14–15m) | 3–4 ear prompts *or* 1–2 memory phrases *or* 1 mini-performance (~4–5m) |
| **`45 min`** *(Deep Focus)* | 1 micro-concept + 1 full key circuit (~5–6m) | 10 flashcards + 3 fresh passages (~9–10m) | 3–4 guided milestones / full-piece stitching (~22m) | Memory recall + Ear check (or full recorded Mini-Performance) (~7m) |

- **One Primary CTA:** `Start Today's Practice` (starts at the first unchecked step; individual rows are clickable if the user wants to jump directly to Step 3).

### 3.3 Screen 2 — `Course` (Big-Picture Roadmap & Journey)
- **Top 4-Pillar Journey Strip:**
  1. **Reading Level** (Level 1–5 + median note reaction time trend, e.g., `avg 1.9s`)
  2. **Keys Mastered** (`X / 24` major & minor keys cleared cleanly)
  3. **Course Progress** (Current Tier + `completed / total` lessons across Unit 0 + Tiers 1–10)
  4. **Concert List** (`N` mastered pieces + count due for a quick refresh)
- **Two Clean Sub-Views + Action:** `[ Roadmap ]` · `[ Concert List ]` · `[ Re-run Check-In ]`
  - **Roadmap:** Collapsible **Unit 0 (Piano Foundations)** + **Tiers 1–10** (*Road to Chopin Ballade No. 1*). Zero locked tiers; current tier auto-expanded with `Continue →`, lesson mastery badges, and 1-click `Tier Guide`.
  - **Concert List:** Every mastered piece (curriculum or imported) showing memory freshness (`Fresh`, `Due`, `Rusty`) and 1-click `Play from Memory` / `Record Take`.

### 3.4 Screen 3 — `Studio` (Songs I Like + Free Tools)
- **Header:** `Studio` + primary `[ + Import .mxl / .mid ]` button (drag-and-drop works globally).
- **Two Clean Sub-Tabs:**
  - **`My Pieces` (default):** User's imported `.mxl` / `.musicxml` / `.mid` scores with `Practice`, `Record`, `Edit`, and safe `Delete`, plus a concise *"Where to find scores?"* help sheet (MuseScore, IMSLP, etc.).
  - **`Free Tools`:** Direct manual launchers for Warm-Up, Sight-Reading Etudes, Flashcards, Rhythm Tap, Ear Trainer, Companion Mode, and Review Deck outside of `Today`.

### 3.5 Screen 4 — Practice Screen: `Guided Mode` (Default) vs. `Studio Tools`
- **Guided Mode (Default in `Today`, `Course`, and first open of `My Pieces`):**
  - Top breadcrumb: `← Today · Step 3 of 4 · Minuet in G · Phrase 1` + right-aligned `[ Studio Tools ]` toggle.
  - Compact instruction card: **One plain-English instruction** (e.g., *"Right Hand · Take your time—I'll wait for each note"*) + just **3 essentials**: `[ Listen ]`, `[ Restart ]`, `[ Tempo ▾ ]`.
  - **Context-Aware `[ ● Record ]`:** Automatically surfaces on the Guided bar during Hands-Together full-tempo playthroughs and Mastery Checks (hidden during slow Wait note-learning to keep the bar calm).
  - Grand Staff occupies **≥ 72%** of the viewport.
- **`Studio Tools` (1-Click Expand):**
  - Reveals the full power-user dock (`LH | RH | Both`, `Wait | Steady | Rubato | Chord Map`, `- BPM +`, `Loop`, `Ramp`, `Accomp`, `Focus`, `Record`, `Speed Lab`, `Memory Fade`, `Bar Mastery Heatmap`, `Study Brief`).
  - **Context Memory:** `Today`/`Course` always enter cleanly in Guided Mode unless toggled during the session; **`Studio → My Pieces` remembers** whether the user prefers `Studio Tools` expanded (`preferences.my_pieces_studio_tools`).

---

## 4. Onboarding & 2-Minute Bench Check-In

### 4.1 Flow Architecture (4 Screens, 2–3 Minutes Total)
Shown on first run (`!profile.onboarding.completed`), and re-runnable anytime from `Course → Re-run Check-In`:

1. **Screen 1 — Meet Your Piano (~20s):**
   - Live interactive 88-key strip lights up on any MIDI key press + shows detected MIDI IN device name.
   - Plays a warm C-major triad (`Play Test Chord`) → confirms speakers / MIDI OUT vs. computer audio synth.
   - Optional *"Tap your sustain pedal once"* indicator (`CC 64` verified).
   - Clear fallback: *"No MIDI piano right now — continue with Virtual Piano / QWERTY."*
2. **Screen 2 — Where Are You Starting From? (~10s):**
   - **Card A — "I'm brand new to piano":** Skips Screen 3; sets `Course = Unit 0 (0.1)`, `Reading = Level 1`, jumps straight to Screen 4.
   - **Card B — "I've played before (self-taught / Synthesia / returning)":** Advances to Screen 3.
   - Footer link: *"Skip check-in & let me pick my own level."*
3. **Screen 3 — 2-Minute Bench Check-In (Coarse, Transparent, Never an Exam):**
   - **Check 1 — Sight-Reading Speed (~30s, 8 Grand Staff prompts):** 4 notes near `G4/C4/F3` + 2 intervals (3rd, 5th) + 2 triads. Grades objectively by accuracy + median reaction time:
     - `< 75%` or `> 2500 ms` → **Reading Level 1**
     - `≥ 75%` and `1200–2500 ms` → **Reading Level 2**
     - `≥ 85%` and `< 1200 ms` → **Reading Level 3**
   - **Check 2 — Playing Feel (~45s, 1–2 short 4-bar snippets in Wait mode):**
     - Snippet A (Tier 2 Alberti + simple RH): `< 85%` or *"Feels challenging"* → **Tier 1**; `≥ 85%` → offers Snippet B (Tier 4 hands-independent): `< 85%` → **Tier 3**; `≥ 85%` → **Tier 5**.
   - **Check 3 — Basic Chords (~20s, 3 pitch-class prompts):** `C`, `Am`, `G7` (any inversion). `0–1/3` → Harmony basics; `2–3/3` → Inversions & progressions.
   - **Check 4 — "Did I miss any basics?" Optional Checklist (~20s):**
     - `[ ]` Posture, bench height & eyes-up feel (`u0_01`)
     - `[ ]` Reading by landmarks (`G4`, `C4`, `F3`) (`u0_02`)
     - `[ ]` Counting rhythms & steady pulse (`u0_03`)
     - `[ ]` Sharps, flats & key signatures (`u0_04`)
     - `[ ]` Finger legato, staccato & soft/loud tone (`u0_05`)
     - `[ ]` First chords & clean sustain pedal (`u0_06`)
     - *Checked items queue as bite-sized Step 1 refreshers in `Today`!*
4. **Screen 4 — Daily Budget & Editable Starting Snapshot (~15s):**
   - Pick daily session length: `15 min` / `30 min (Recommended)` / `45 min`.
   - Displays transparent rationale (*"Reading avg 2.6s/note, smooth on Snippet 1 → Reading Level 1 · Course Tier 2"*), with instant **`Easier` / `Harder`** nudge buttons for both Reading Level and Course Tier.
   - Primary CTA: **`Start Day 1 →`** (marks `onboarding.completed = true`, saves profile, opens `Today`).

---

## 5. Unit 0 — Piano Foundations (6 Visual Interactive Mini-Lessons)

Unit 0 lives at the top of `Course` (`tier = 0`, lessons `u0_01`..`u0_06`) and can either be played sequentially by beginners or cherry-picked into `Today` Step 1 for self-taught learners. Every lesson leads with a **custom DPI-scaled procedural `ImDrawList` visual diagram** (`src/ui/pedagogy_diagrams.hpp/.cpp`) instead of prose walls:

| ID | Title | Visual Diagram & Interactive MIDI Exercise |
| :--- | :--- | :--- |
| **`u0_01`** | Posture, Keyboard Map & Eyes-Up Feel | **Visuals:** (1) Side-profile bench & posture silhouette (front half of bench, level/slightly sloping forearms, dropped shoulders, feet flat); (2) "Holding a Ball" curved hand arch vs. collapsed wrist comparison; (3) 2-octave keyboard bracketing **Groups of 2** (arrow → **C**) & **Groups of 3** (arrow → **F**) with mirrored LH `5-4-3-2-1` / RH `1-2-3-4-5` live key lighting. **Drill:** Find `C4` via 2-black-key feel + eyes-on-screen 5-finger walk. |
| **`u0_02`** | The 3 Grand Staff Landmarks (`G4`, `C4`, `F3`) | **Visuals:** Bridge diagram linking **Treble G4 (line 2)**, **Middle C4 (floating ledger)**, and **Bass F3 (line 4)** straight down to keys on a mini keyboard + side-by-side **Step (line→space)** vs. **Skip (line→line)** geometry cards. **Drill:** Interactive landmark + step/skip reading. |
| **`u0_03`** | Pulse, Counting & Basic Rhythms | **Visuals:** Proportional horizontal beat-block chart (`Whole = 4`, `Half = 2`, `Quarter = 1`, `Eighth = ½`) synced to a pulsing beat lane + live tap ripples. **Drill:** **Pitch-off Rhythm Tap**—tap *any single key* with spoken-count callouts (`1-2-3-4`, `1-&-2-&`). |
| **`u0_04`** | Black Keys, Sharps/Flats & Key Signatures | **Visuals:** Mini keyboard spotlight showing `#` arrow (+1 key right) and `b` arrow (−1 key left), with key-signature sharps glowing simultaneously on the staff and matching black keys. **Drill:** Play `C→C#`, `B→Bb`, `F→F#` + 4-bar G-major snippet. |
| **`u0_05`** | Tone & Touch: Legato, Staccato & Dynamics | **Visuals:** Live horizontal piano-roll ribbon drawing your exact key holds (`NoteOn→NoteOff`: emerald connected bricks for legato, crisp bounced dots for staccato) + live velocity arc meter (`p` velvet zone vs. `f` bold arm-weight zone). **Drill:** MIDI-verified finger legato (gap `≤ 50 ms`, overlap `≤ 120 ms`, pedal off), crisp staccato (`< 45%` beat), and `p` (`vel < 62`) vs. `f` (`vel > 82`) arm-weight contrast. |
| **`u0_06`** | First Chords (`I–IV–V–I`) & Clean Pedal | **Visuals:** Two-lane **Syncopated Pedal Timing Wave** stacking **Hands** (`[Chord 1] --- [Chord 2]`) over **Foot / Pedal** (`___[Down]___^[Up-Down]___`) with live `CC 64` pedal trace. **Drill:** Play `C → F → G → C` + syncopated damper pedal change (skippable if no pedal connected). |

*Note:* **Thumb-Under Crossing** is placed cleanly as a visual Technique Checkpoint at the start of **Tier 1** (right before the first full 1-octave scale) so Unit 0 stays focused and brisk.

---

## 6. Goal-Based `Today` Flow & Transparent Evaluation Safety Net

### 6.1 Goal-Based Completion (No Stressful Stopwatch Cuts)
- Each of the 4 steps in `Today` ends when its **concrete musical goal** is reached (e.g., 1 clean warm-up round, 8 flashcards + 2 sight-reading passages, 2–3 guided phrase passes, 3 ear prompts / 1 memory check / 1 recorded mini-performance).
- A soft estimate (`~18 min remaining`) is informational only—never forcibly cutting off the pianist mid-phrase.

### 6.2 "Coach Suggests, You Confirm or Override" (Solving Evaluation Fear)
Nothing silently traps the user OR silently advances them without consent:
- **Clean Pass (`≥ 90%` accuracy / clean rhythm):**
  - Displays transparent evidence (`"96% notes · steady rhythm · smooth tone"`).
  - Primary (`Space` / `C8`): **`Next: <Recommended Next Step> →`**
  - Secondary (1 click): **`Repeat once more`** *(user veto if they felt lucky or shaky)*.
- **Needs Work (`< 90%`):**
  - Displays exact bar diagnostic (`"Bar 3 had 2 missed notes in LH"`).
  - Primary (`Space` / `C8`): **`Loop Bar 3 slower`**
  - Secondary (1 click): **`Move on anyway →`** *(user veto if MIDI/rubato was overly strict—never trapped)*.
- **Reading Level Promotion:** When 3 consecutive Sight-Reading sessions meet speed & accuracy thresholds, offers a non-blocking banner: *"Ready for Reading Level 2 (3rds & 5ths)?"* → `[ Level Up ]` / `[ Stay here a bit longer ]`.
- **Human Mastery Self-Check:** Before graduating a full Course Lesson to `Mastered`, pairs MIDI verification with an optional **Record & Listen Back** playthrough + 1-click confirmation (*"Felt relaxed and musical?"* → `[ Yes, Mastered! ]` / `[ Practice a bit more ]`).

---

## 7. All-in-One Journey Extensions

1. **Record & Listen Back (`TakeRecorder` — Phase 46):**
   - Captures live timestamped `NoteOn`, `NoteOff`, velocity, and `CC 64` sustain pedal into a `RecordedTake` buffer (zero audio-thread allocations—fed from main-thread drained events).
   - Plays back cleanly through MIDI OUT (Korg LP-380 speakers) or `AudioSynth` with synced score playhead & Virtual Piano replay, plus optional A/B comparison against the built-in `Demo`.
   - Saves optional "Best Take" metadata per piece; powers Step 4 Mini-Performance & Mastery Self-Check.
2. **Interactive Rhythm Tap & Play-the-Chord Theory (`RhythmTapEngine` & `HarmonyChallengeEngine` — Phase 47):**
   - **Rhythm Tap:** Pitch-off single-key tapping (dotted quarters, `6/8` compound sway, syncopation) and two-key tapping (`LH` low key vs. `RH` high key for `3:2` Chopin polyrhythms), graded purely on onset timing.
   - **Play-the-Chord Prompts:** Interactive micro-drills asking the user to *play* concepts (`I6`, `V7/V → V`, `bII6 → V7 → i`) on their keyboard with instant pitch-class verification and audio resolution.
3. **Physical Technique Checkpoints (Phase 47):**
   - Lightweight procedural-diagram + 3-bullet cue cards triggered once at key milestones (`Thumb-Under` Tier 1, `Wrist Rotation` Tier 2, `Arm-Weight Voicing` Tier 5, `LH Stride Arc` Tier 5/8, `Relaxed Octaves` Tier 9).
   - Optional 1-tap post-drill Comfort Check (`Relaxed` / `Slightly tense`) that gently backs off tempo `-10%` with a wrist-release reminder when tension is flagged.
4. **Standard MIDI File (`.mid`) Importer (Phase 48):**
   - Pure C++23 SMF Format 0 & Format 1 parser (`src/core/midi_file_importer.hpp/.cpp`) in `piano_core` (zero external dependencies):
     - **Decode:** Parses `MThd`/`MTrk`, running status, VLQ delta-times, tempo map (`FF 51`), time signatures (`FF 58`), key signature (`FF 59`), `CC 64` damper pedal spans, and track names.
     - **Smart Quantization & Cleanup:** Groups simultaneous chord clusters before snapping onto a clean grid (`1/16` + triplet auto-detection by default) and trims pedal/legato overlaps so human-recorded anime/classical MIDIs don't explode into unreadable 64th-note tie chains.
     - **Intelligent Piano Hand Separation:** Preserves original RH/LH tracks on 2-track Format 1 files; for single-track Format 0 or merged MIDIs, uses **Dual-Threshold Hysteresis (`split ± 2` semitones, default `C4 = 60`) + Voice-Leading Pitch Continuity** (assigning middle-zone notes to whichever hand has the closest recent pitch/chord centroid, with `<= 12`-semitone hand-span sanity) so ascending LH arpeggios and descending RH melodies don't fracture awkwardly across staves.
     - **Spelling & Framing:** Spells notes from `FF 59` (or key estimation via `auto_harmony` when absent), slices into 4–8 bar phrases, and outputs a validated `LessonScore`.
   - Integrated into Desktop Open Dialog, Drag-and-Drop, `--import-lesson`, and Emscripten Web upload alongside `.mxl`/`.musicxml`, with optional live-preview `Split Point (G3..G4)` & `Quantize` selectors (smart defaults mean users simply click `Save & Play`) plus a clean *"Where to find scores?"* help sheet in `Studio → My Pieces`.

---

## 8. Core Architecture & Clean `profile.json` Schema v2

Because there are no legacy production users to migrate, **Track F upgrades cleanly to `kProfileSchemaVersion = 2`** (if an older `v1` file is encountered on disk, Selfano safely resets to a clean `v2` default profile with zero crashes and enters Onboarding cleanly). All core state remains in **`src/core/` (pure C++23, zero UI/SDL/libremidi/Emscripten/wall-clock calls)**:

- **Removed legacy front-stage clutter:** Drops mandatory `WeeklyKeyState` front-stage rotation, `sync_weekly_key_to_lesson`, and legacy Autopilot `repertoire_first` toggle from the primary daily flow.
- **`OnboardingState`** (in `UserProfile`):
  - `bool completed{false};` *(fresh profiles always launch cleanly into 4-Screen Onboarding)*
  - `bool is_beginner_path{false};`
  - `int reading_level{1};` *(independent `1..5`)*
  - `int harmony_level{1};` *(independent `1..3`)*
  - `std::vector<std::string> pinned_refresher_ids{};` *(e.g. `u0_01`, `u0_03`)*
- **`JourneyProgress`** (in `UserProfile`):
  - `std::vector<int> mastered_key_indices{};` *(0..23 tracking the 24 major/minor keys)*
  - `int reading_streak_for_promotion{0};`
  - `std::uint32_t step4_rotation_counter{0};` *(cycles Memory / Ear / Mini-Performance)*
  - `std::vector<std::string> seen_technique_checkpoints{};`
- **`UserPreferences` (v2):**
  - `bool show_piano_remote_hints{false};` *(hidden by default for clean UI)*
  - `bool my_pieces_studio_tools{false};` *(remembers Studio Tools toggle in `My Pieces`)*
  - `int daily_budget_minutes{30};` *(`15`, `30`, or `45`)*

---

## 9. Track F Phased Implementation Plan (Phases 42–48)

| Phase | Name | Primary Deliverables |
| :--- | :--- | :--- |
| **Phase 42** | 3-Tab Shell (`Today`, `Course`, `Studio`), Journey Dashboard & Calm `Guided Mode` | Collapse 5-tab sidebar to 3 tabs; `Course` Roadmap + 4-Pillar Journey + Concert List; `Studio` (`My Pieces` + `Free Tools`); `Guided Mode` default vs. 1-click `Studio Tools` toggle; hide Piano Remote badges by default |
| **Phase 43** | Goal-Based 4-Step `Today` Daily Planner & Transparent Confirm/Override | Pure `DailyPlanEngine` (`15m/30m/45m`); decoupled Reading Level vs. Course Tier + 24-Key mastery tracking; goal-based Step 1→4 completion; transparent Coach Verdicts with 1-key `Continue` / `Repeat anyway` / `Move on anyway` |
| **Phase 44** | 4-Screen Interactive Onboarding & 2-Minute Bench Check-In | Pure `OnboardingEngine` + `OnboardingView`: Piano Handshake (MIDI/audio/pedal), Path Branch, coarse transparent Bench Check-In (Reading RT, 1–2 snippets, 3 chords, refreshers checklist), `Easier`/`Harder`/`Skip`, and `Re-run Check-In` in `Course` |
| **Phase 45** | Unit 0: Piano Foundations (6 Interactive Mini-Lessons) & Finger Touch Grading | Pure `FoundationsEngine` + `unit0.json` (`u0_01`..`u0_06`): posture/eyes-up, 3 landmarks, pitch-off pulse, accidentals/keys, MIDI legato/staccato/`p`-vs-`f` grading, first chords & syncopated pedal; integrated into `Course` & `Today` Step 1 |
| **Phase 46** | Record & Listen Back ("Musicianship Mirror") & Mastery Self-Check | Pure `TakeRecorder` (NoteOn/NoteOff/vel/CC64) + synced MIDI/Synth playback & playhead; context-aware `[● Record]` on playthroughs; Human Mastery Self-Check; Step 4 Mini-Performance rotation & Concert List replay |
| **Phase 47** | Interactive Rhythm Tap, Play-the-Chord Theory & Technique Checkpoints | Pure `RhythmTapEngine` (1-key & 2-key 3:2 polyrhythm), `HarmonyChallengeEngine`, milestone Physical Technique Checkpoints (Thumb-Under through Octaves), and optional post-drill Comfort Check wired into `Today` Step 1 & `Studio → Free Tools` |
| **Phase 48** | Standard MIDI File (`.mid`) Importer & Score-Finding Guide | Pure C++23 SMF Format 0/1 parser (`midi_file_importer`), intelligent RH/LH split + quantization into `LessonScore` + auto-harmony; Desktop/Web/CLI wiring; *"Where to find scores?"* help sheet in `Studio → My Pieces` |

---

## 10. Resolved Decisions Log

All four open baseline questions have been finalized:
1. **Profile Schema:** Clean redesign to **`schema_version = 2`** (no legacy v1 user migration needed; unknown/older schemas fall back cleanly to fresh v2 defaults and open Onboarding).
2. **`Today` Budget Goals:** Locked concrete goal counts across `15m`, `30m`, and `45m` in Section 3.2.
3. **Visual Pedagogy Diagrams:** Every Unit 0 lesson (`u0_01`–`u0_06`) and Phase 47 Technique Checkpoint includes a dedicated DPI-scaled procedural `ImDrawList` diagram (`src/ui/pedagogy_diagrams.hpp/.cpp`) — side-profile posture, curved hand arch, 2/3 black-key cluster map, staff-to-keyboard landmark bridge, proportional beat blocks, live legato/staccato ribbon, and two-lane syncopated pedal wave.
4. **`.mid` Import Pipeline:** Pure C++23 Format 0/1 SMF parser with chord-clustered quantization, legato/pedal tail cleanup, and **Dual-Threshold Hysteresis + Voice-Leading Pitch Continuity** hand separation (preserving 2-track Format 1 splits automatically), plus live-preview Split Point / Quantize options with zero-config defaults.
