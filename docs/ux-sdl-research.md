# Selfano UX & Self-Directed Learning (SDL) Research & Redesign Proposal

> **Status:** Research & Design Proposal (No app code modified)  
> **Date:** 2026-12-24  
> **Scope:** Ground-up UX and learning-experience synthesis for Selfano (C++23 / Dear ImGui v1.93 / SDL3 / libremidi / Emscripten WebGUI) following completion of 36 feature phases.  
> **Inputs:** Three parallel research tracks — (1) Self-Directed Learning & Adult Piano Motivation, (2) Learning & Piano App UX Benchmarks, and (3) Line-Cited Audit of Selfano's Current UI & Core Flows.

---

## Executive Summary

Selfano already has an extraordinary **music-engine foundation** across 36 completed phases: crisp Bravura SMuFL engraving, lock-free MIDI + velocity/sustain/pedal musicality coaching, `.musicxml`/`.mxl` importing with automatic harmonic analysis, trouble-spot detection, 52 progressive classical lessons culminating in Chopin's *Ballade No. 1*, and a `PianoRemote` concept.

Yet sitting down at an 88-key digital piano with Selfano currently feels **clunky and unmotivating** for one unified structural reason revealed independently by all three research tracks:

> **Selfano's UI is architected like a rigid, mouse-driven "drill cockpit" rather than a repertoire-first musical studio bench.**

Specifically, five compounding structural defects explain the day-to-day frustration:

1. **The app actively fights the pianist's dream piece ("Vegetables Before Music" + Surprise Overrides):** Cold launch pushes a rigid 30–60 minute 6-block Autopilot routine that delays real music by 15 minutes of drills (`home_dashboard.cpp:183-250`). Meanwhile, `My Books` and `.mxl` import have **zero presence** on Home or in the Sidebar—buried 3 levels deep under `Classical Curriculum` (`curriculum_modal.cpp:183-187`). Worse, after importing a `.mxl` score, automatic harmony analysis triggers `suggest_next_practice_step` to force **`ChordSkeleton` mode**, **wiping the user's melody off the grand staff** and replacing it with auto-guessed block chords (`lesson_progress.cpp:278-286`, `lesson_engine.cpp:809-815`). Every unread curriculum piece also traps the user on a silent prose `Learn` Brief that drops all MIDI input (`lesson_view.cpp:152, 573`).
2. **Hands-on-keys flow is constantly shattered by mouse-hunting:** All 4 inline status chips (`Chord shapes`, `Full piece`, `Right hand`, `60% · 46 BPM`) are fake toggles that open the same overloaded 15-control `Practice settings` popover (`lesson_view.cpp:892-1106`). Isolating a 2-bar trouble spot takes **5–6 clicks** through nested dropdowns. On `PianoRemote`, Hand switching (`RH/LH/Both`), Loop toggle, Custom bars, Accompaniment, and Post-Run Coach actions are all **unmapped** (`piano_remote.hpp:38-144`); SteadyPulse Coach **deadlocks MIDI** (`lesson_view.cpp:577-586`); and Soft Pedal (`CC 67`) collides with itself as both the remote guard key and immediate Demo/Replay trigger (`app_controller.cpp:324-358`).
3. **Autonomous practice goes completely unrecognized:** Free Practice (`My Books`, `Guided Lessons`, `Warm-Up`) **never logs practice history or advances continuity**—only completing Autopilot writes to `practice_history` (`profile_sync.cpp:224-245`), leaving self-directed pianists staring at `0 days · 0 sessions logged` forever.
4. **Drills are disconnected silos instead of on-demand tools:** Warm-Ups, Flashcards, Etudes, Ear Trainer, and Theory sit as 6 competing sidebar obligations (duplicated again as 6 Home tiles) instead of orbiting the piece the pianist actually wants to play.
5. **No rewarding 60-second start or Peak-End closure:** Launch creates choice overload (14 sidebar targets, 2 competing Primary CTAs, 3 Bento cards, 6 tiles), and practice sessions end abruptly with raw diagnostic telemetry rather than musical progress visualization and a pre-staged "tomorrow's first bar."

### The Core Paradigm Shift

| Dimension | Current Selfano ("Conveyor-Belt Cockpit") | Proposed Selfano ("Repertoire-First Studio Bench") |
| :--- | :--- | :--- |
| **Center of Gravity** | 30-Min 6-Block Autopilot + Weekly Key silos | **Active Piece as Gravity Well** (dream `.mxl` or curriculum piece) |
| **Warm-Ups, Theory & Sight-Reading** | Mandatory pre-play stages / separate sidebar chores | **Pull-Based Contextual Lenses** auto-derived from the active piece's key, bars, & trouble spots |
| **Cold Launch → First Real Note** | 4–5 clicks (curriculum) or 10–13 clicks (`.mxl` import) | **1 action (`Space` / `C8` / 1 click)** → real melody within **≤ 15s**, first musical win within **≤ 60s** |
| **Score Controls** | 4 fake chips opening 15-control scrolling popover | **Single-row direct dock** (auto-dims while playing) + **interactive Bar Mastery Heatmap** + **Focus Re-Engraving** |
| **Hands-On-Keys Ergonomics** | Mouse-dependent; Soft Pedal conflicts; Coach deadlocks MIDI | **Complete `PianoRemote` v2 + 1-key desktop shortcuts** (hands never leave the 88 keys) |
| **Motivation & Continuity** | Autopilot-only brittle streak (`0 days` on Free Practice) | **All-practice Weekly Rhythm**, permanent **Bar Mastery Heatmaps**, **Peak-End Encore**, **Zeigarnik Bookmark** |

---

## Part 1: Self-Directed Learning & Adult Piano Motivation

### 1.1 Theoretical Foundations

| Framework | Key Authors & Evidence | Design Imperative for Selfano |
| :--- | :--- | :--- |
| **Andragogy & Self-Directed Learning (SDL)** | Knowles (1975); Garrison (1997) | Adults require all 3 Garrison dimensions together: **Self-Management** (choosing piece, hand, & pace), **Self-Monitoring** (clear bar-level musical diagnostics), and **Motivation** (entering through personal repertoire; persisting through felt musical competence). |
| **Self-Determination Theory (SDT) & CET** | Ryan & Deci (2000); Deci, Koestner & Ryan (1999, 128-study meta-analysis) | Expected engagement/completion rewards **undermine** intrinsic motivation ($d = -0.40$ to $-0.28$) by shifting perceived locus of causality outward. Informational competence feedback **enhances** intrinsic motivation ($d = +0.33$). Protect **Autonomy**, **Competence**, and **Relatedness (Musical Meaning)**. |
| **Flow Theory** | Csikszentmihalyi (1990); Nakamura & Csikszentmihalyi (2002) | Autotelic flow requires **challenge–skill balance**, **proximal micro-goals**, **instant unambiguous feedback**, and **uninterrupted physical focus**—broken every time hands leave the 88-key bed to hunt mouse popovers. |
| **OPTIMAL Motor Learning** | Wulf & Lewthwaite (2016) | Piano motor consolidation accelerates through **(1) Learner Autonomy**, **(2) Enhanced Expectancies** (early wins & constructive competence cues), and **(3) External/Musical Focus** (attending to phrasing and sound over mechanical telemetry). |
| **Deliberate & Contextual Piano Practice** | Ericsson et al. (1993); Duke, Simmons & Cash (2009); Rubin-Rabson (1940); Carter & Grahn (2016); Taylor & Hallam (2008) | Next-day retention is predicted by **error-free precision on isolated micro-chunks**, not raw hours or full run-throughs (Duke et al., 2009). **Modified part-whole** study (Rubin-Rabson) and **interleaved trouble-spot practice** (Carter & Grahn) outperform blocked mechanical drills. Adult persistence is anchored in **musical identity and repertoire agency** (Taylor & Hallam). |
| **Behavioral Design & Ethics** | Fogg (`B = MAP`), Gollwitzer (1999), Kahneman (Peak-End), Zeigarnik, Dai et al. (2014) | Minimize bench friction (`CAN`), lead with personal repertoire (`WANT`), anchor cues to the piano (`SPARK`), close on a musical peak (`AGAIN`), and enforce strict 5-point ethical guardrails. |

---

### 1.2 Why Self-Taught Pianists Lose Motivation Inside Structured Drill Apps

Adults who own an 88-key digital piano rarely lack initial motivation—they sit down with vivid musical goals (Chopin, Ghibli/anime scores, expressive classical/pop repertoire). Attrition peaks at **weeks 4–16** because structured drill apps trigger six compounding failure modes:

1. **Autonomy Thwarting ("Conveyor-Belt Pedagogy"):** Forcing a fixed 6-block syllabus or locking repertoire induces psychological reactance (Knowles; SDT Autonomy) and turns *"I am making music"* into *"I am obeying a worksheet."*
2. **"Vegetables Before Music" Gating:** Requiring 10–15 minutes of disconnected scales, flashcards, sight-reading etudes, prose briefs, or mandatory whole-piece chord skeletons *before* touching a recognizable melody collides with hyperbolic discounting when adult evening willpower is lowest.
3. **Decontextualized Drills & the Taste–Skill Gap:** Adults pair sophisticated musical ears with developing bimanual motor control. Generic C-major flashcards and synthetic 4/4 etudes unrelated to their active piece neither sound musical nor visibly bridge the gap to pieces they love.
4. **Streak / Guilt Anxiety & Extrinsic Reward Erosion:** Expected extrinsic rewards erode intrinsic drive (Deci et al., 1999). When work or life snaps a brittle daily streak to `0`, loss aversion (~2× pain) triggers the *"What-the-Hell" abandonment effect* or shallow streak-saving clicks that degrade deliberate practice.
5. **Bench-vs-Mouse Flow Disruption:** Reaching off the 88 keys to a laptop trackpad, decoding a 15-toggle popover, clicking tiny dropdowns, and re-finding hand position shatters Csikszentmihalyi's flow channel. When isolating a 2-bar stumble takes 6 clicks, adults revert to sloppy full run-throughs—cementing errors (Duke et al., 2009).
6. **Opaque Transfer Between Drills and Repertoire:** Isolating Warm-Ups, Sight-Reading, Ear Training, SRS, and Repertoire into separate tabs with independent weekly keys creates **five competing chores** instead of one unified craft.

---

### 1.3 Leading with Dream Pieces While Pulling Warm-Ups, Theory & Sight-Reading *On Demand*

Invert the mental model from a **Linear Stage Pipeline** (`Stage 1 -> Stage 2 -> Stage 3 -> Stage 4`) to a **Hub-and-Spoke "Active Piece as Gravity Well" Architecture**:

```mermaid
flowchart LR
    P["Active Piece\n(Dream .mxl or Curriculum Score)"]
    W["90s Key & Hand Prime\n(WarmupEngine in piece key)"]
    T["Theory & Chord Map Lens\n(Click-to-decode + optional Skeleton)"]
    S["Sight-Reading & Trouble Flashcards\n(EtudeEngine / FlashcardEngine from piece)"]
    E["Audiation & Ear Lens\n(Demo + Veiled-Staff Motif Recall)"]
    R["Reach Piece Scaffolding\n(4-8 bar map + RH Melody first)"]

    P <-->|"Optional 1-click pull"| W
    P <-->|"Click chord / toggle view"| T
    P <-->|"Triggered by trouble bars"| S
    P <-->|"Hear phrase / play by ear"| E
    P <-->|"Default on .mxl import"| R
```

1. **Piece-Derived Micro-Warmups ("90-Second Key & Hand Prime"):** Opening *Chopin Waltz in C# minor* automatically offers an **optional** chip above the score: *"Warm up for C# minor (90s)"* — dynamically configuring `WarmupEngine` to a 1-octave C# harmonic minor scale, `i–iv–V7–i` cadence, and piece-matched arpeggio. Zero gatekeeping, immediate tactile transfer.
2. **Just-in-Time Trouble-Spot Drills & A/B Interleaving:** Never pre-assign disconnected drills. After a phrase run where `find_trouble_spot` catches recurring stumbles (e.g., Bars 13–14):
   - Primary 1-click / PianoRemote action: **`Loop Bars 13–14 at 65%`**.
   - On-demand micro-drill chips: *"Drill the 4 missed shapes in Bars 13–14 (30s)"* (seeds `FlashcardEngine` strictly from missed bars) and—once 2+ trouble spots exist—**"Alternate Both Spots (4 min)"** implementing Carter & Grahn's (2016) contextual-interference interleaving directly inside the piece.
3. **4 Optional Contextual Lenses Anchored to the Active Score:**
   - **Theory Lens (Click-to-Decode):** Clicking any Roman numeral opens the plain-English popover + `Hear Chord & Resolution` + optional save to Ear/Retention—never a pre-reading prose gate.
   - **Chord Map Lens (Harmonic X-Ray):** Reversible 1-click toggle (`Full Score` ↔ `Chord Map`) exposing `ChordSkeleton` when *the learner* wants harmonic simplification, never silently replacing the melody.
   - **Sight-Reading Lens:** 1-click *"Sight-read 8 fresh bars in C# minor (3/4)"* seeding `EtudeEngine` from the active piece's key and meter.
   - **Ear & Audiation Lens:** 1-click expressive **`Hear Phrase`** (external musical focus) + optional *"Play this 4-bar motif by ear"* with the staff temporarily veiled.
4. **4-Part "Reach Piece" Scaffolding (Immediate Wins on Ambitious `.mxl` Scores):**
   - **Structural Phrase Map:** Immediately partition 100–260 bar imports into clickable 4–8 bar chunks (Whole / Chopped / Minced) so the piece looks like achievable 4-bar bites rather than a terrifying wall.
   - **Whole → Part → Whole Entry:** Offer 1-click `Hear Phrase 1` (8–12s auditory target), then default immediately to **Wait-for-Note · Right Hand Melody · Phrase 1** (with optional soft LH auto-accompaniment in timed play) so the pianist produces recognizable music in under 60 seconds.
   - **Honest, Respectful Reach Note (Diagnostic, Never Gating):** Analyze chord span, density, and accidentals to show a calm coach cue (*"Ambitious Reach Piece: 4 sharps & wide LH leaps. Let's nail Bars 1–8 RH first at 60%"*) plus an optional 1-click stepping-stone link to a matching curriculum lesson (`t2_02`, `t5_04`)—never a lock.
   - **Non-Punitive First Read:** Highlight near-misses/partial chords in soft amber during initial exploration rather than flashing harsh red exam grades.
5. **Guided Curriculum & Autopilot as Co-Equal Elective Accelerators:** Keep the 52-lesson *Road to Chopin Ballade No. 1* and Guided Sessions as opt-in structure for low-decision days, and add **Piece-Synced Guided Sessions** (`10m / 15m / 30m`) built dynamically around the user's active piece.

---

### 1.4 The First 60 Seconds & Sustainable Daily Return Loop (Without Cheap Gamification)

#### Beat-by-Beat: "The First 60 Seconds at the Piano"

- **0–5s (Zero-Friction Bench Ready):** App opens to a calm **Studio Bench Home**; MIDI auto-reconnects silently (`Korg LP-380 Ready`). One dominant Hero card displays the **Zeigarnik Bookmark**: *"Chopin — Waltz in C# minor · Next: Phrase 2 (Bars 9–16) · Last clean 70% RH"* with primary CTA **`Resume Bars 9–16  [Space / C8]`** (plus a guilt-free *"Just 2 min: Play Phrase 2 once"* option).
- **5–15s (Auditory Orientation):** 1 click or pressing `C8` opens the clean Grand Staff directly on Bars 9–16 with saved hand/tempo intact. Optional `Listen [E7]` plays an 8-second expressive preview.
- **15–35s (Immediate Musical Flow):** Active cursor highlights the first chord/note. Pianist plays Bars 9–16 in `Wait` or `Steady` (with soft other-hand accompaniment if single-hand). Calm emerald/amber in-score feedback confirms every beat without interrupting momentum.
- **35–60s (First Musical Win):** Completing the phrase triggers a gentle chime and a 1-line informational competence note: *"Bars 9–16 clean (94%) · Ready for 80% — or press [G7] to repeat."* **Hands never leave the keyboard.**

#### Sustainable Daily Return Loop

1. **Voluntary Practice Ritual (Implementation Intention, Gollwitzer 1999):** Offered *after Session 2* (never during onboarding)—a quiet local intent header (*"Evening bench · 10 min"*), zero nagging OS spam.
2. **Tiny-Start Ability Floor (`B = MAP`):** Every hero card offers a guilt-free 2-minute phrase run; once hands touch keys, momentum naturally extends sessions to 15–25 minutes.
3. **Peak-End Session Closure (Kahneman):** Ending a session offers an optional **30-second Musical Encore** (*"Play today's cleanest phrase once through to lock it in"*), followed by a calm **Musical Gains Receipt** showing concrete musical deltas (`Bars 9–12: 64 -> 76 BPM`, `3 bars turned emerald`, `Voicing balanced`), never XP or coins.
4. **Benign Zeigarnik Bookmark:** Session close pre-commits tomorrow's exact starting bar (`"Tomorrow's first 60s: Stitch Bars 8–16 at 72 BPM"`), cutting next-day Time-to-First-Note under 15 seconds.
5. **Weekly Practice Rhythm & Fresh Start Recovery:** Replace brittle daily streaks with a forgiving **Weekly Rhythm** (e.g., `3 of 4 days this week`) + permanent cumulative **Piece Mastery Heatmaps** that never decay to zero. After a ≥ 4-day absence, greet with a warm Fresh Start offer (*"Welcome back—fresh week! Want a 90s warm-up on Bars 1–8 you already know?"*).

#### Mandatory 5-Point Behavioral Ethics Audit

| Ethics Gate | Standard Applied to Selfano | Verdict |
| :--- | :--- | :--- |
| **1. User Benefit** | Optimizes for error-free deliberate practice and genuine musical joy, never artificial session inflation. | **PASS** |
| **2. Transparency** | Every suggestion states plain musical rationale (*"Warm up in C# minor for your piece"*); zero hidden overrides. | **PASS** |
| **3. Autonomy** | Every warm-up, trouble loop, lens, brief, and encore is 1-click skippable with zero penalty or guilt. | **PASS** |
| **4. Vulnerability** | Bans streak-loss shame, red-wall exam anxiety on first reads, and dismissive gating on Reach Pieces. | **PASS** |
| **5. Reversibility** | All mode/hand/lens switches are non-destructive and instantaneously reversible. | **PASS** |

**Explicitly Banned Anti-Patterns:** Brittle daily streak tombstones/freezes, confirmshaming skip copy, XP/coins/hearts/lootboxes/leaderboards, locked repertoire gates, silent mode overrides, and fake inflated accuracy scores.

---

## Part 2: Learning & Piano App UX Benchmarks (Dear ImGui Translation)

> **Mobbin MCP Note:** Before running lookups, the Mobbin skills (`best-practices`, `search`) and MCP schemas were read and queried. Mobbin MCP returned an access refusal stating that MCP queries require a paid Mobbin plan (`https://mobbin.com/pricing`). Per Mobbin guidelines, retries were stopped and zero `mobbin_url` citations were fabricated. All benchmarks below synthesize live web research across official documentation and UX teardowns of all 7 target apps, translated directly to Dear ImGui v1.93 + SDL3.

### 2.1 Cross-App Comparison Matrix

| App | Home / "Play Right Now" Entry | Piece Import, Slicing & On-Score Controls | Feedback, Progress & Session Closure | Adopt for Selfano | Avoid |
| :--- | :--- | :--- | :--- | :--- | :--- |
| **Duolingo** *(+ Music)* | Single serialized path kills Hick's Law paralysis; 1-tap launches chrome-stripped exercise. | No custom import; micro 2–3 min drills isolating pitch vs. rhythm. | Incremental progress bar; crisp **Peak-End summary** that stages the *next* step on home. | **1-action zero-decision launch** + **next-step handoff** on close. | Hearts/lives punishment, XP/league noise, brittle streak anxiety. |
| **Brilliant** | Top-anchored **"Continue Learning"** hero card + `<2 min` low-barrier daily entry. | No custom import; interactive single-concept cards with immediate feedback. | Clean conceptual takeaway; forgiving **Streak Charges** grace buffer. | **Hero Resume Card** + **2-min quick entry** + **forgiving consistency grace**. | Abstract XP disconnected from musical craft. |
| **Flowkey** | **Songs Tab** front-and-center; Courses are non-gating supplemental tracks. | No MusicXML import. Drag-to-loop on score; 1-tap `LH/RH/Both`; **Wait Mode**; 50/75/100% speed. | Calm dark-studio aesthetic; per-section & per-hand **% mastery rings**; non-punitive calm summary. | **Calm adult aesthetic**, **Wait Mode** default, **per-hand/section progress**. | Single-strip score hiding macro form; no custom import. |
| **Piano Marvel** | Method/Technique/Library tabs + SASR benchmark card (denser desktop chrome). | Best-in-class **MusicXML upload** + **Slicer** (`Whole / Chopped ~8-bar / Minced 1–4-bar`); `Prepare -> Practice -> Assess` ladder. | In-score green/red pitch & timing note coloring; SASR numeric benchmark; Bronze/Silver/Gold at 96–100%. | **Auto Whole/Chopped/Minced slicing** on `.mxl` import + **Prepare→Practice→Assess**. | Manual bar-by-bar slicing tedium; harsh exam-style red walls during early exploration; dated cluttered panels. |
| **Simply Piano** | Linear Courses + separate Play library + **5-Minute Workouts**. | No custom import. Auto-chunked "Teach Me"; Wait Mode; 60/80/100% speed *(notoriously buried in pause menu)*. | Blue (hit) / yellow (wait-hint) / red (miss) scroll; unlocking milestone summaries. | **5-min low-commitment quick drill** and clear drill→song transfer. | Burying tempo behind pause modals; locking repertoire behind beginner courses. |
| **Yousician** | **Time-budgeted recommendations** (Quick / Casual / Intense) + Missions vs. Workouts. | Explicit **Practice** (auto-loop, unlocked tempo, no score pressure) vs. **Play** (scored); **draggable bottom looper handles**; **Auto-Tempo** (±5%). | Green/red hits + timing precision; non-perfectionist 3-star forward momentum. | **Practice vs. Perform mental clarity**, **draggable bottom loop strip**, **Auto-Tempo ramp**. | Arcade waterfall replacing real notation; heavy XP/star clutter. |
| **Soundslice** | Library of user-owned "Slices" & saved "Clips" (tool-first, minimal habit framing). | Gold-standard **MusicXML import** + live re-engraving; **click-drag bar-snapped looping**; **Focus Mode re-engraving** (hides outside bars); Speed Trainer; MIDI Wait Mode; rich keyboard shortcuts. | Subtle inline MIDI note coloring; **auto-fading floating controls during playback** so score stays 100% unobstructed. | **Drag-to-loop on bars + Focus Mode re-engraving**, **auto-fading chrome**, **complete keyboard shortcuts**. | Blank-library cold start; zero session closure or longitudinal bar heatmap. |

---

### 2.2 Translating Winning Patterns to Dear ImGui v1.93 + SDL3 (88-Key Ergonomics)

A seated pianist views the monitor from **70–90 cm** away (2× typical desktop distance) with **both hands on the 88-key bed**. Standard desktop UI habits—13px text, small `ImGui::Combo` popovers, floating tool windows—destroy posture and flow. Meanwhile, Dear ImGui's `ImDrawList` renders custom vector visuals at 60–120 FPS effortlessly:

1. **70–90 cm Visual Hierarchy & Auto-Fading Chrome:**
   - Give the Grand Staff **≥ 70% of viewport height**. Auto-collapse the sidebar into Focus Mode on practice start.
   - Use distance-legible typography (`LargeTitle 28px` for piece title/BPM, `Headline 16–18px` for active bar badge, `>= 36–40px` pill targets).
   - Place the 4 pianist levers (`Hands`, `Mode`, `Tempo/Ramp`, `Loop/Focus`) in **one single-row dock** that smoothly fades to ~35% opacity while MIDI notes stream (Soundslice pattern).
2. **Interactive `ImDrawList` Bar Mastery Heatmap Strip (Piece Minimap):**
   - Pin a crisp horizontal bar-tile strip (`AddRectFilled`, 4px radius) directly beneath the Grand Staff: *Unplayed (neutral)* → *Wait-Cleared (blue)* → *Slow Clean (amber/teal)* → *At-Tempo Fluent (emerald)*.
   - **Click any bar** to jump; **click-and-drag across bars** to snap a blue translucent loop bracket onto any trouble spot (Soundslice + Yousician pattern) without ever opening a dropdown.
3. **Focus Mode Re-Engraving (Virtually Free in `staff_renderer`):**
   - When practicing an isolated 4-bar Minced or 8-bar Chopped loop, pass `[loop_start, loop_end]` to Selfano's procedural `ImDrawList` + SMuFL renderer and dynamically boost `staff_space` so those 4–8 bars fill the viewport cleanly—eliminating squinting from 90 cm. Show a compact breadcrumb: `Whole > Phrase 2 (mm. 9–16) > Loop (mm. 13–14)`.
4. **Delayed Visual Scaffolding (No Crutch Dependency):**
   - In Wait Mode, highlight matched notes softly in emerald and wrong notes in amber/coral with compact `Target -> Played` text. Only if stalled `> 1.5s`, subtly highlight target keys on the virtual keyboard strip (when visible) or show a compact pitch cue—fading away immediately on hit.
5. **Dual Hands-Free Control Surface (1-Key Computer Shortcuts + `PianoRemote` v2):**
   - **Desktop Keyboard:** `Space` (Start/Resume/Play-Pause), `R` (Restart), `←/→` (Step/Shift Phrase), `[/]` (Set Loop Start/End), `</>` (BPM ±5), `1/2/3` (`LH`/`RH`/`Both`), `W` (Wait vs. Steady), `F` (Focus Re-Engrave), `M` (Metronome), `Esc` (End Session → Peak-End Recap).
   - **88-Key MIDI (`PianoRemote` v2):** Full hands-on-keys coverage with visible inline keycap badges and a safe modifier/gesture that never collides with expressive una corda pedaling.

---

## Part 3: Selfano Current UX & Friction Audit (Line-Cited Code Evidence)

### 3.1 Real User Journey Traces (As Shipped Today)

#### Journey 1: Cold Launch → Deciding What to Play → First Musical MIDI Note
- **Landing State:** Opens `AppMode::Home` (`Today`) (`src/app/cli_options.hpp:36`, `src/app/app_controller.cpp:620`), pre-loading `active_lesson_id` (default `"t1_01"`, `src/core/profile_store.hpp:69`) onto **`LessonViewTab::Learn` (Brief)** with `ChordSkeleton` queued behind it (`src/core/lesson_progress.cpp:265-275`, `src/ui/lesson_view.cpp:152`).
- **Competing Surface Elements on `Today`:** 14 sidebar targets (`app_shell_chrome.cpp:25-261`) + `30-Minute Guided Session` Hero with Primary CTA #1 (`home_dashboard.cpp:183-250`) + 3 Bento cards with Primary CTA #2 (`Lessons`, `home_dashboard.cpp:447`) + conditional `TROUBLE-SPOT MICRO-SRS` card (`home_dashboard.cpp:468-525`) + 6 `PRACTICE STAGES` tiles duplicating the sidebar 100% (`home_dashboard.cpp:529-599`) + `RECENT SESSIONS` (`home_dashboard.cpp:604-652`).
- **MIDI on `Today`:** Dead on middle register (`app_controller.cpp:277-280`); accidentally touching `B0`, `F7`, or `C8` launches 30-Min Autopilot (`piano_remote_dispatcher.cpp:114-125, 198-200, 313-316`).
- **Clicks to Play Real Melody:**
  - *Via Primary CTA (`Start Session`):* 1 click → trapped in 15 min of Warm-Up/Flashcards/Etudes (`autopilot.cpp:23`); requires **4+ clicks (`Skip` ×3) + Brief wall** to reach a piece.
  - *Via `Lessons` (`t1_01`):* Click `Lessons` → **blocked on `Brief` (MIDI silently dropped, `lesson_view.cpp:573`)** → click `Start practicing` → **forced into `ChordSkeleton` (melody replaced by block chords, `lesson_progress.cpp:278-286`)** → click `Chord shapes` → click `Wait` → dismiss popover = **4–5 clicks & 2 forced walls**.
  - *Picking another curriculum piece:* **6–7 clicks**, 1 modal, 1 Brief wall, 1 popover (every unread lesson repeats both walls).

#### Journey 2: Finding `My Books` → Importing `.mxl` → Playing the Melody
- `My Books` and `Import` have **0 mentions** on `Today` (`home_dashboard.cpp`) and **0 mentions** in the Sidebar (`app_shell_chrome.cpp`). Global drag-and-drop works (`app_controller.cpp:893-898`) but is advertised *only* inside the hidden `My Books` tab (`curriculum_modal.cpp:387-388`).
- **Actual Path (10–13 clicks + 2 modals + 1 OS dialog + 1 popover):**
  1. Click `Guided Lessons` (`app_shell_chrome.cpp:133`)
  2. Click `All Lessons · 1/N` (`lesson_view.cpp:756` — label omits "My Books") → opens `Classical Curriculum` modal on tab 0 (`curriculum_modal.cpp:183`)
  3. Click `My Books` tab (`curriculum_modal.cpp:186-187`)
  4. Click `Import Score (.musicxml / .mxl)` (`curriculum_modal.cpp:379`)
  5. Pick `.mxl` in OS file picker (2 clicks) → opens `Import MusicXML Score` preview modal (`import_lesson_modal.cpp:53-204`). **Trap:** `auto_analyze_harmony_if_missing` defaults to `true` (`musicxml_importer.hpp:23`, `musicxml_importer.cpp:1544-1567`).
  6. Click `Save & Open` (`import_lesson_modal.cpp:160`) → skips Brief, **but** `score_has_parseable_harmony(score)` is now `true`, so `suggest_next_practice_step` (`lesson_progress.cpp:278-286`) **forces `ChordSkeleton` (`HandsTogether`, `Slow60`, `Full piece`)**, swapping `display_measures_` to synthesized block chords (`lesson_engine.cpp:809-815`) and **wiping the user's melody off the staff!**
  7. Click `Chord shapes` chip (`lesson_view.cpp:1058`) → opens `Practice settings` popover
  8. Click `Wait` (`lesson_view.cpp:901-905`) → melody finally reappears
  9. Click `Right hand` (`lesson_view.cpp:906-910`)
  10. Click `Passage` combo → `Phrase 1` (`lesson_view.cpp:945-955`) → click outside to close popover.

#### Journey 3: Switching Modes / Hands / Bars / Tempo Hands-Free
- **Inline chips are fake toggles:** Clicking `Chord shapes`, `Full piece`, `Right hand`, or `60% · 46 BPM` (`lesson_view.cpp:1057-1106`) only opens the same 350px scrolling `Practice settings` popover (`lesson_view.cpp:892-1010, 2038-2122`).
- **Custom A–B bar loop:** **5–6 clicks** through nested dropdowns (`Passage` → `Custom bars` → `First bar` → `Last bar`, `lesson_view.cpp:956-974`).
- **`PianoRemote` blind spots:**
  - **Unmapped:** Hand switch (`RH/LH/Both`), Loop toggle, Custom bars, Accompaniment, Prev/Next Lesson, all Post-Run Coach actions.
  - **Deadlock:** While Post-Run Coach is open after `SteadyPulse`, MIDI is blocked (`lesson_view.cpp:577-586`)—forcing mouse reach.
  - **Silent Hijack:** `F7` from `WaitForNote` silently forces `SteadyPulse` (`lesson_view.cpp:619-621`, `piano_remote_dispatcher.cpp:171-188`).
  - **Unadvertised Bindings:** `A7` (Cycle Phrase — forward-only!), `B7` (Cycle Mode), `C#7/D#7` (BPM ±5) have **zero** inline key hints on `LessonView`, and `A#0` Key Map disappears whenever Sidebar collapses (`midi_device_bar.cpp:144`).

---

### 3.2 Severity-Ranked Friction & Motivation Killer Catalog

#### P0 — Critical (Blocks Core Flows, Destroys Trust, or Causes Data Loss)

| ID | Issue | Exact Code Evidence | Journeys | Principle Violated | Impact on Seated Pianist |
| :--- | :--- | :--- | :--- | :--- | :--- |
| **P0-1** | **Auto-Harmony + `ChordSkeleton` strips melody right after `.mxl` import & on every new lesson** | `musicxml_importer.hpp:23`, `musicxml_importer.cpp:1544-1567`, `lesson_progress.cpp:278-286`, `lesson_engine.cpp:809-815` | J1, J2 | Surprise State Override; Mental Model Mismatch | Imported melody vanishes into auto-guessed whole-note block chords; importer appears broken. |
| **P0-2** | **`My Books` & `.mxl` import buried 3 levels deep; global drag-and-drop unadvertised** | `home_dashboard.cpp` (0 refs), `app_shell_chrome.cpp` (0 refs), `lesson_view.cpp:749-760`, `curriculum_modal.cpp:183-187, 379-388`, `app_controller.cpp:893-898` | J2 | Mystery Navigation; Hidden Disclosure | Pianist bringing own sheet music has no visible path from Home or Sidebar (10–13 clicks total). |
| **P0-3** | **`Learn` Brief auto-opens on unread curriculum lessons & silently drops MIDI** | `lesson_progress.cpp:265-275`, `lesson_view.cpp:152, 573-576, 685-687`, `lesson_brief_view.cpp:27-201` | J1 | Feedback Ambiguity; Activation Barrier | 5 prose cards, zero sheet music; hitting piano keys yields dead silence with zero explanation. |
| **P0-4** | **Soft Pedal (`CC 67`) guard conflicts with Soft Pedal Demo/Replay trigger** | `app_controller.cpp:324-332, 349-358`, `piano_remote.cpp:14-18`, `piano_remote_dispatcher.cpp:21-54` | J3 | Surprise State Override; Feedback Ambiguity | Holding CC 67 to guard remote keys immediately blasts Demo or resets Companion bar; expressive *una corda* aborts playing! |
| **P0-5** | **Free Practice never logs history or advances streak (`0 days` forever)** | `profile_sync.cpp:224-245`, `home_dashboard.cpp:318, 349-354, 608-612` | J1, J2 | Broken Habit / Competence Loop | Daily `My Books` & `Lessons` practice shows `0 days · 0 sessions logged` unless using Autopilot. |
| **P0-6** | **Destructive delete of imported `.mxl` has zero confirmation and zero undo** | `curriculum_modal.cpp:287-293`, `lesson_import_controller.cpp:52-69` | J2 | Unsafe Destructive Action | Single misclick on Trash icon permanently wipes score JSON and mastery progress from disk. |

#### P1 — High (Severe Daily Flow Friction & Motivation Killers)

| ID | Issue | Exact Code Evidence | Journeys | Principle Violated | Impact on Seated Pianist |
| :--- | :--- | :--- | :--- | :--- | :--- |
| **P1-1** | **Routine controls hidden in 15-item popover; inline chips are fake toggles** | `lesson_view.cpp:892-1010, 1057-1106, 2038-2122` | J2, J3 | Click Cemetery; Overloaded Cockpit | Hand/Loop/Mode/Tempo take 2–3 clicks; A–B bar loop takes 5–6 clicks through nested combos. |
| **P1-2** | **Major `PianoRemote` gaps, SteadyPulse Coach MIDI deadlock & invisible key hints** | `piano_remote.hpp:38-144`, `piano_remote_dispatcher.cpp:170-294`, `lesson_view.cpp:577-586, 619-621`, `midi_device_bar.cpp:144` | J3 | Physical Flow Break (`CAN`); Click Cemetery | Cannot switch hands, loop, or act on Post-Run Coach without mouse; `F7` hijacks Wait Mode; `A#0` vanishes in Focus Mode. |
| **P1-3** | **Rigid 30/45/60-min Autopilot hero delays real music by 15 minutes** | `home_dashboard.cpp:183-250`, `autopilot.cpp:10-55`, `autopilot_chrome.cpp:44-160` | J1 | Present Bias; High Activation Energy | Evening pianist with 10 min faces chore barrier and `ended_early` framing instead of instant music. |
| **P1-4** | **Overloaded `Today` screen: 2 competing Primary CTAs + 100% duplicated nav** | `home_dashboard.cpp:201, 447, 529-599`, `app_shell_chrome.cpp:115-161` | J1 | Choice Overload; One Primary Action | 14 sidebar items + Hero + 3 Bento cards + 6 duplicate tiles create instant visual clutter. |
| **P1-5** | **Custom widgets unusable by keyboard & lack focus rings** | `widgets.cpp:173-439`, `curriculum_modal.cpp:310-318`, `app_controller.cpp:544` | J1, J2, J3 | Pointer-Only Controls; Missing Focus | Tab/Arrow/Enter cannot operate segmented controls (`30m/45m/60m`, `RH/LH/Both`, `Wait/Steady`). |
| **P1-6** | **Selecting any lesson silently overwrites Weekly Key & disables auto-rotation** | `profile_store.hpp:40`, `lesson_import_controller.cpp:28`, `profile_sync.cpp:47-61`, `lesson_view.cpp:2064` | J1, J2 | Surprise State Override | Browsing a G-minor piece silently locks `manual_override = true` with zero toast or notice. |

#### P2 — Medium & P3 — Low (Comprehension, Chrome & Copy Defects)

- **P2-1 (Inconsistent Vocabulary):** 3 names for practice modes (`Chords/Wait/Steady/Rubato` vs. `Chord shapes/Wait for notes/Steady beat` vs. `Chord Skeleton/Wait-for-Note/Steady Pulse`, `lesson_view.cpp:901, 1032`, `piano_remote_dispatcher.cpp:265`), 5 names for Lessons/Books, 4 names for Retention/SRS.
- **P2-2 (Contradictory Duration Copy):** Completing a 45m or 60m session still says `"30-Minute Session Complete"` (`autopilot_chrome.cpp:253`, `home_dashboard.cpp:610`, `piano_remote_dispatcher.cpp:118`).
- **P2-3 (Engineering Jargon & Hardcoded Branding):** `"TROUBLE-SPOT MICRO-SRS"` (`home_dashboard.cpp:471`), `"SM-2 spaced repertoire recall"` (`home_dashboard.cpp:575`), `"Stage 3A/3B"`, and `"Road to Ballade"` appearing on imported pop/anime scores (`musicxml_importer.cpp:1577`, `lesson_brief_view.cpp:176`).
- **P2-4 (Hidden Accompaniment Toggle in `WaitForNote`):** `lesson_progress.cpp:303` enables `play_other_hand_accomp` in `WaitForNote`, yet `lesson_view.cpp:911-917` hides the checkbox unless `SteadyPulse`.
- **P2-5 (Cross-Lesson Trouble-Spot Hijack):** Permanent warning banner for Piece A steals vertical space above Piece B's staff and silently switches active lesson on click (`lesson_view.cpp:1966-1991`, `profile_sync.cpp:344-366`).
- **P2-6 (Vertical Chrome Bloat & Fixed Bento Clipping):** Up to 4 stacked chrome bars squeeze the Grand Staff (`lesson_view.cpp:740-1221`, `app_controller.cpp:1244`); fixed `bento_h = 178.0f * scale` (`home_dashboard.cpp:259, 427`) risks clipping long titles.
- **P3-1 (Double-Numbered Brief Steps):** `t1_01.json:41` (`"1. ..."`) + `lesson_brief_view.cpp:193` (`"%zu. %s"`) renders **`"1. 1. Silently place..."`**.
- **P3-2 / P3-3 (Mixed Capitalization & Fragmented Plurals):** Inconsistent Title/Sentence case across adjacent buttons (`lesson_view.cpp:753-2110`) and inline plural concatenations (`home_dashboard.cpp:350`, `lesson_view.cpp:1174`).

### 3.3 Strengths to Preserve (Do Not Regress)

1. **Engraved Two-System Bravura Grand Staff & Clickable Harmony Popovers** (`lesson_view.cpp:1656-1925`).
2. **Global Drag-and-Drop Plumbing** (`SDL_EVENT_DROP_FILE` in `app_controller.cpp:893-898` + Web drop zone in `web_platform.cpp`).
3. **Automatic Virtual Piano Hide When Hardware MIDI Connects** (`app_controller.cpp:619, 773-779`).
4. **Non-Punitive Musicality Coaching** (Voicing, Evenness, Sustain, Pedal cleanliness, 1–2 bar trouble-spot detection in `lesson_engine.cpp` / `lesson_progress.cpp`).
5. **Hands-Free `PianoRemote` Architecture & Floating HUD Toast** (`app_shell_chrome.cpp:304-334`).

---

## Part 4: The Selfano UX & SDL Redesign Proposal

### 4.1 Design Principles ("The Studio Bench Manifesto")

1. **Music in 15 Seconds, Win in 60 Seconds:** Launch opens to *your active piece* ready to play; first notes are real melody, never prose walls or forced whole-note chord reductions.
2. **Active Piece as Gravity Well:** Warm-ups, flashcards, sight-reading etudes, ear training, and theory *orbit* the piece on the music stand and are pulled on demand—never mandated as disconnected chores.
3. **Hands Stay on the 88 Keys:** Every frequent practice adjustment (Hand, Mode, Tempo, Loop, Phrase, Listen, Retry, Trouble-Spot Drill, Next Step) works both via 1-click inline controls *and* via `PianoRemote` / 1-key desktop shortcuts.
4. **Honest Musical Progress, Zero Cheap Gamification:** Replace brittle streaks and Autopilot-only logging with **Bar Mastery Heatmaps**, **Tempo Milestones**, **Weekly Practice Rhythm**, and **Peak-End Musical Gains**.
5. **One Calm Voice, One Vocabulary:** Speak like a thoughtful conservatory coach, not an internal test harness.

---

### 4.2 Before / After User Flows

#### Flow A: Cold Launch → First Musical Note

```mermaid
flowchart TD
    subgraph BEFORE["Before (4-7 clicks, 2 forced walls)"]
        B1["Launch -> Today\n(14 sidebar items, 2 primary CTAs,\n3 bento cards, 6 duplicate tiles)"]
        B2["Click Lessons"]
        B3["BLOCKED: Learn Brief\n(5 prose cards, MIDI dropped)"]
        B4["Click Start practicing"]
        B5["SURPRISE: Forced ChordSkeleton\n(Melody replaced by block chords)"]
        B6["Open Practice settings -> Click Wait\n-> Dismiss popover"]
        B7["Play first melody note"]
        B1 --> B2 --> B3 --> B4 --> B5 --> B6 --> B7
    end

    subgraph AFTER["After (1 action, <= 15s to melody)"]
        A1["Launch -> Studio Bench\n(1 Hero Resume Card + MIDI auto-ready)"]
        A2["Press Space / C8 or Click\nResume Phrase 2 (Bars 9-16)"]
        A3["Clean Grand Staff (75% viewport)\nSaved Hand & Mode active immediately"]
        A4["Play first melody note\n(Optional 90s Key Warm-Up chip available)"]
        A1 --> A2 --> A3 --> A4
    end
```

#### Flow B: Importing a Dream `.mxl` Piece → Playing the Melody

| Step | Before (10–13 Clicks, 2 Modals + Popover) | After (2–3 Actions, Zero Surprise Overrides) |
| :--- | :--- | :--- |
| **1. Find Import** | Guess `Guided Lessons` → `All Lessons` → `My Books` tab (hidden 3 levels deep). | **Drop `.mxl` anywhere on window** (visible drop highlight) OR click **`My Pieces` / `Import Score`** directly from Sidebar or Studio Bench Home. |
| **2. Preview & Confirm** | `Import MusicXML Score` modal → `Save & Open`. | Streamlined preview showing **Phrase Map (4–8 bar chunks)**, optional honest **Reach Note**, and **`Open & Play Phrase 1`**. |
| **3. First Screen State** | Auto-harmony triggers **`ChordSkeleton` (`HandsTogether`, `Full piece`)** → **melody disappears!** | Opens straight to **Grand Staff · Phrase 1 · Wait Mode · Right Hand Melody** (`Listen [E7]` ready beside it). |
| **4. Start Playing** | Open `Practice settings` → `Wait` → `Right hand` → `Passage` → `Phrase 1` → close popover. | **Play Bar 1 immediately on MIDI.** Toggle `Chord Map` or `Both Hands` only if desired. |

#### Flow C: Mid-Practice Adjustments & Post-Run Coaching (Hands on Piano)

| Action | Before | After |
| :--- | :--- | :--- |
| **Switch Hand (`LH/RH/Both`)** | Mouse → `Practice settings` popover → click hand → close (3 clicks). Unmapped on PianoRemote. | **1-click inline pill** OR **`1`/`2`/`3`** OR **`PianoRemote` Hand key** (hands stay on piano). |
| **Isolate Bars 13–14 (Loop)** | Popover → `Passage` → `Custom bars` → `First bar` → `Last bar` → toggle Loop (6 clicks). | **Click-drag Bars 13–14 on Heatmap Strip** OR **`[` / `]`** + **`F` Focus Re-Engrave**. |
| **After Imperfect `Steady` Run** | Coach opens and **blocks MIDI input**; must use mouse to click `Drill Bars 13–14`. | MIDI stays live! Corner prompt shows **`Drill Bars 13–14 at 65% [C8 / Enter]`** or **`Repeat [G7 / R]`**. |
| **Expressive Soft Pedal (`CC 67`)** | Aborts practice and blasts Demo playback (collides with remote guard). | **100% pure expressive *una corda* during play.** Remote guard moved to explicit non-musical gesture (e.g., dedicated top-octave range toggle or `A0` hold when outside score range). |

---

### 4.3 Target Screen Architecture (Dear ImGui v1.93 Layout Spec)

#### 1. Streamlined Navigation Shell (`src/ui/app_shell_chrome.cpp`)
Collapse 10 sidebar items + 6 redundant Home tiles into **5 clear, non-overlapping destinations** (auto-collapsing during practice):
- **Bench** *(Home — Active Piece Resume + Weekly Rhythm + Quick Tools)*
- **My Pieces** *(First-class imported `.mxl` library + `Import .mxl` button + drag-drop zone)*
- **Curriculum** *(52-lesson Road to Chopin Ballade No. 1 + Tier Chapter Guides)*
- **Skill Lab** *(On-demand Warm-Up, Sight-Reading, Flashcards, Ear Training, Companion, Retention — pre-synced to active piece's key by default without clobbering manual choice)*
- **Guided Session** *(Elective 10m / 15m / 30m / 45m / 60m Autopilot — including "Piece-Synced" mode)*

#### 2. Studio Bench Home (`src/ui/home_dashboard.cpp`)
```text
+-----------------------------------------------------------------------------+
|  Studio Bench                         [Weekly Rhythm: ● ● ● ○ (3/4)]  [MIDI]|
+-----------------------------------------------------------------------------+
|  [HERO CARD — ONE PRIMARY CTA]                                              |
|  Chopin — Waltz in C# minor (Op. 64 No. 2)                    My Pieces     |
|  Next up: Phrase 2 (Bars 9–16) · Last clean 70% RH            [Heatmap Bar] |
|  [  Resume Bars 9–16  (Space / C8)  ]   [ 2-Min Quick Run ]  [ 90s C#m Warmup ]
+-----------------------------------------------------------------------------+
|  [ Drop .mxl / Import Score ]   [ Focus Spots (2 due) ]   [ Guided 15m ]    |
+-----------------------------------------------------------------------------+
|  Continue Learning Shelf (Recent 3 pieces with mini mastery bars)           |
+-----------------------------------------------------------------------------+
```

#### 3. Focus Practice Canvas (`src/ui/lesson_view.cpp`)
```text
+-----------------------------------------------------------------------------+
| [<] Waltz in C# minor  |  Whole > Phrase 2 (mm. 9–16)   [Study Brief] [•••] |
+-----------------------------------------------------------------------------+
| [LH|RH|Both] [Wait|Steady|Rubato|Chords] [72 BPM -/+ ↗] [Loop|Focus] [▶Demo]|
| (Single calm row — smoothly dims to 35% opacity while MIDI notes stream)    |
+-----------------------------------------------------------------------------+
|                                                                             |
|                     GRAND STAFF (70–80% VIEWPORT HEIGHT)                    |
|               (Re-engraved at large scale when Focus is active)             |
|          Clickable Roman numerals · Non-punitive Emerald/Amber feedback     |
|                                                                             |
+-----------------------------------------------------------------------------+
| Bar Mastery Strip: [■][■][■][■][■][■][■][■][□][□][□][□]  (click/drag loop)  |
| Pull Lenses: [90s C#m Warm-Up] [Drill Missed Shapes] [Sight-Read C#m] [Ear] |
+-----------------------------------------------------------------------------+
```
*(Rare/advanced settings—Speed Lab transforms, Memory Fade, Display flags, Reset Progress—move cleanly into the quiet `[•••]` overflow popover so routine levers never compete with them.)*

#### 4. Peak-End Session Closure Card
Shown cleanly on `End Session` (`Esc`) or Guided Session completion:
- **Optional 30s Musical Encore:** *"Lock it in: play Phrase 1 once cleanly before closing."*
- **Musical Gains Receipt:** Real deltas (`Bars 9–12: 64 -> 76 BPM`, `3 bars leveled up`, `Voicing balanced`), before/after mini Bar Mastery strip, and total focused play time logged across **all** modes.
- **Tomorrow's First Bar (Zeigarnik Bookmark):** Pre-filled & editable (`"Next session: Stitch Bars 9–16 at 72 BPM"`), saved directly to `profile.json` and promoted to tomorrow's Studio Bench Hero card.

---

### 4.4 Unified Vocabulary & Microcopy Spec

| Concept | Old Conflicting Labels | Unified Studio Vocabulary |
| :--- | :--- | :--- |
| Practice Modes | `Chords` / `Chord shapes` / `Chord Skeleton`; `Wait` / `Wait for notes` / `Wait-for-Note`; `Steady` / `Steady beat` / `Steady Pulse`; `Rubato` / `Rubato Follow` | **`Chord Map`** · **`Wait`** · **`Steady`** · **`Rubato`** (one name everywhere: pills, settings, toasts, docs) |
| User's Imported Scores | Hidden inside `All Lessons` → `Classical Curriculum` → `My Books` | **`My Pieces`** (top-level nav + Home action) |
| Built-in 52 Lessons | `Guided Lessons` / `Lessons` / `All Lessons` / `Classical Curriculum` | **`Curriculum`** (with subtitle *52-Piece Classical Path*) |
| Trouble-Spot SRS | `TROUBLE-SPOT MICRO-SRS` / `SM-2 spaced repertoire recall` | **`Focus Spots`** (and **`Review Queue`** for retention deck) |
| Guided Autopilot | Hardcoded `"30-Minute Session"` even on 45m/60m | Dynamic **`{N}-Min Guided Session`** (e.g., `15-Min Guided Session Complete`) |
| Imported Piece Tagline | Hardcoded `"Road to Ballade"` on anime/pop `.mxl` | **`My Pieces · Imported Score`** (reserve *Road to Ballade* strictly for built-in curriculum) |

---

### 4.5 Prioritized Phased Implementation Plan (Phases 37–41)

Designed to fit cleanly inside Selfano's existing C++23 module boundaries (`src/core/` 100% pure, `src/ui/` ImGui + `ImDrawList`, `src/app/` orchestration, Catch2 TDD, zero warnings, desktop + Emscripten WebGUI parity):

#### Phase 37 — Emergency Friction Removal & Instant Musical Entry *(Highest Leverage / P0 Fixes)*
- **Goal:** Eliminate every surprise override, MIDI deadlock, unlogged practice bug, and destructive click before reshaping layouts.
- **Core (`src/core/`):**
  - `lesson_progress.cpp`: Change `suggest_next_practice_step` default for both imported and new pieces to **`WaitForNote` · `RightHand` · Phrase 1** (never auto-forcing `ChordSkeleton` or blocking on `Brief`). Keep `ChordSkeleton` as an explicit reversible lens.
  - `profile_store.hpp/.cpp`: Add unified session logging support for *all* practice modes (`PracticeSessionLog` with source: `MyPieces` / `Curriculum` / `SkillLab` / `GuidedSession`), backward-compatible `v1` JSON; add `WeeklyRhythm` calculation (`days_practiced_this_week`, `weekly_goal_days`, default `4`).
  - `piano_remote.hpp/.cpp`: Decouple Soft Pedal (`CC 67`) from remote guard/replay so expressive *una corda* never aborts practice; support safe guard (e.g., `A0` modifier or double-tap pedal *only* while paused).
- **App & UI (`src/app/`, `src/ui/`):**
  - `lesson_view.cpp`: Always open directly onto the playable Grand Staff (`Practice`); expose `Study Brief` as an optional non-blocking tab/drawer; show Accompaniment toggle consistently whenever single-hand mode is active; remove cross-lesson trouble-spot banner hijack (show only trouble spots for the *active* piece).
  - `profile_sync.cpp`: Log every meaningful Free Practice session (≥ 60s or ≥ 1 completed run) to `practice_history`; stop silently mutating `weekly_key.manual_override = true` on lesson selection.
  - `curriculum_modal.cpp` + `lesson_import_controller.cpp`: Add delete confirmation / undo toast for `My Books` deletion.
  - Copy fixes: Strip double-numbering (`lesson_brief_view.cpp:193`), dynamic session-length title (`autopilot_chrome.cpp:253`), replace internal jargon (`TROUBLE-SPOT MICRO-SRS` → `Focus Spots`, imported tagline fix).
- **Tests:** Update `lesson_engine_tests.cpp`, `profile_store_tests.cpp`, `piano_remote_tests.cpp` for new defaults, Free Practice logging, and `CC 67` non-collision.

#### Phase 38 — Repertoire-First "Studio Bench" Home & First-Class `My Pieces`
- **Goal:** Achieve **Time-to-First-Note ≤ 15s** on returning visits and **≤ 3 actions** from launch to playing an imported `.mxl` melody.
- **Core (`src/core/`):**
  - Add pure `analyze_reach_piece(const LessonScore&)` helper (span, note density, accidentals, optional matched curriculum stepping-stone ID) and `NextSessionBookmark` (`lesson_id`, `phrase_index`, `bar_range`, `hand`, `tempo_pct`, `note`) persisted in `profile.json`.
  - Add `10m` and `15m` presets + optional **Piece-Synced** mode to `AutopilotEngine` (`autopilot.hpp/.cpp`) that derives Stage 1/2 key from the active piece and can place Repertoire first.
- **UI & Shell (`src/ui/`, `src/app/`):**
  - Streamline `app_shell_chrome.cpp` sidebar into the 5 clean destinations (`Bench`, `My Pieces`, `Curriculum`, `Skill Lab`, `Guided Session`).
  - Rebuild `home_dashboard.cpp` as the **Studio Bench**: single dominant Hero Resume card (with `Resume [Space / C8]`, `2-Min Quick Run`, and optional `90s Key Warm-Up`), remove the 6 redundant stage tiles and fixed-height Bento clipping (`auto_resize_y`), surface `Import .mxl` and `Focus Spots` cleanly.
  - Promote `My Pieces` to a dedicated top-level view (no longer buried inside `Classical Curriculum` modal) and render a visible global drag-and-drop overlay when hovering a `.mxl`/`.musicxml` file over the window.
  - Upgrade `import_lesson_modal.cpp` with Phrase Map preview, non-gating Reach Note, and instant `Open & Play Phrase 1` CTA.

#### Phase 39 — Hands-On-Keys Direct Control Dock & `PianoRemote` v2
- **Goal:** Eliminate mouse-hunting mid-practice; enable 90%+ hands-on-keys operation and full desktop keyboard accessibility.
- **Core (`src/core/`):**
  - Expand `piano_remote.hpp/.cpp` with explicit bindings for **Hand Switch (`LH/RH/Both`)**, **Loop Toggle**, **Prev/Next Phrase**, **Accompaniment Toggle**, and **Post-Run Coach Actions** (`Accept Primary Drill`, `Retry`, `Dismiss`). Ensure `F7` never hijacks `Wait` into `Steady`.
- **UI & App (`src/ui/`, `src/app/`):**
  - Replace the 4 fake status chips + monolithic popover in `lesson_view.cpp` with a calm **Single-Row Direct Control Dock** (`Hands`, `Mode`, `Tempo ± / Ramp`, `Loop / Focus`, `Accomp`, `Listen`) that smoothly auto-dims while MIDI notes stream. Move rare/advanced tools (Speed Lab, Memory Fade, Display flags) into a tidy `[•••]` popover.
  - Unblock MIDI input when Post-Run Coach is displayed after `Steady` runs so the pianist can trigger retry or accept the trouble-spot drill directly from the piano or keyboard.
  - Display subtle inline keycap hints when MIDI hardware is connected and keep a tiny corner `Key Map` indicator visible even when Sidebar is collapsed.
  - Add complete 1-key desktop shortcuts (`Space`, `R`, `1/2/3`, `W`, `[/]`, `</>`, `F`, `M`, `Esc`) and fix keyboard navigation + focus rings in `widgets.cpp` (`segmented_control`, `pill_button`, `toggle_switch`, cards).

#### Phase 40 — Bar Mastery Heatmap, Focus Re-Engraving & Pull-Based Contextual Lenses
- **Goal:** Bring Soundslice/Piano Marvel's best section-mastery tools and SDL's "Active Piece as Gravity Well" pull-based drills into `ImDrawList`.
- **Core (`src/core/`):**
  - Track per-bar mastery state (`Unplayed`, `WaitClean`, `SlowClean`, `FluentAtTempo`, `best_clean_bpm`) in `LessonProgress` + backward-compatible `profile.json` serialization.
  - Add pure piece-derived drill generators:
    - `WarmupEngine::configure_for_piece(const LessonScore&)` (90-second Key & Hand Prime).
    - `FlashcardEngine::seed_from_bars(const LessonScore&, bar_start, bar_end)` (30s trouble-bar reading drill).
    - `EtudeEngine::configure_for_piece(const LessonScore&)` (8-bar sight-reading in active piece's key & meter).
    - `LessonEngine` **A/B Trouble-Spot Interleave** alternating between 2 saved trouble spots every 2 clean reps.
- **UI (`src/ui/`):**
  - Build custom `ImDrawList` **Bar Mastery Heatmap Strip** pinned under the Grand Staff with click-to-jump and click-and-drag bar-snapped loop selection.
  - Implement **Focus Mode Re-Engraving** in `staff_renderer.cpp` + `lesson_view.cpp`: dynamically scale `staff_space` to fill the viewport cleanly when an isolated 4–8 bar loop is focused, with macro breadcrumb (`Whole > Phrase 2 > Bars 13–14`).
  - Surface the 4 **Pull Lenses** (`90s Key Warm-Up`, `Drill Missed Shapes`, `Sight-Read in Key`, `Hear / Ear Motif`) cleanly below/beside the active score.

#### Phase 41 — Peak-End Session Closure, Weekly Rhythm & Lapse Recovery
- **Goal:** Lock in intrinsic daily return without any cheap gamification or dark patterns.
- **Core (`src/core/`):**
  - Build `SessionGainsSummary` (before/after bar mastery deltas, tempo milestones raised, musicality highlights, focused MIDI minutes) and automatic `suggest_next_session_bookmark()`.
  - Add voluntary `PracticeRitual` (Implementation Intention text, offered only after ≥ 2 logged sessions) and `FreshStartState` detector (≥ 4 days since last session).
- **UI (`src/ui/`):**
  - Build the centered Apple HIG **Peak-End Session Closure Card** with optional **30-Second Musical Encore**, animated before/after Bar Mastery mini-strip, honest musical deltas, and 1-click **"Tomorrow's First Bar"** bookmark confirmation.
  - Render the calm **Weekly Practice Rhythm** bar on Studio Bench Home and the warm **Fresh Start** card after multi-day breaks.

---

### 4.6 Verification & Success Metrics

| Metric | Current Baseline (Audited) | Target After Redesign | How to Verify |
| :--- | :--- | :--- | :--- |
| **Time to First Musical Note (Returning)** | ~30–60s (4–5 clicks + 2 walls) | **≤ 15 seconds (1 action)** | Timed bench test + headless state test (`--tab home` → `Space`/`C8`) |
| **First Musical Win (New / `.mxl` User)** | Blocked by `ChordSkeleton` override | **≤ 60 seconds (Phrase 1 RH clean)** | End-to-end `--import-lesson sample.mxl` smoke + live MIDI playtest |
| **Launch → Play Imported `.mxl` Melody** | 10–13 clicks, 2 modals, 1 popover | **≤ 3 actions** (or 1 drag-drop + `Play`) | Journey walkthrough + Catch2 `lesson_progress` assertions |
| **Mouse Reaches per 10-Min Practice Block** | 8–15+ (Hand/Loop/Bar/Coach require mouse) | **0–1 (Hands stay on 88 keys)** | `PianoRemote` v2 unit tests + Korg LP-380 hardware session test |
| **Grand Staff Viewport Share** | ~45–55% (squeezed by 4 stacked chrome bars) | **≥ 70% of viewport height** | Light & Dark headless screenshots at `1360×860` & `980×710` + Chromium CDP |
| **Free Practice Recognition** | `0%` logged (`0 days` forever) | **100% of sessions ≥ 60s logged** | `profile_store_tests` + CLI `--profile` relaunch round-trip |
| **Core Purity & Build Hygiene** | 0 `src/core/` UI/SDL/MIDI includes; 0 warnings | **Zero regressions** (native + `web-release`) | `ctest`, `emcmake` web build, core grep, `clang-format --dry-run --Werror` |

---

## References

- Carter, C. E., & Grahn, J. A. (2016). Optimizing music learning: Exploring how blocked and interleaved practice schedules affect advanced performance. *Frontiers in Psychology*, 7, 1251.
- Csikszentmihalyi, M. (1990). *Flow: The Psychology of Optimal Experience*. Harper & Row.
- Dai, H., Milkman, K. L., & Riis, J. (2014). The fresh start effect: Temporal landmarks motivate aspirational behavior. *Management Science*, 60(10), 2563–2582.
- Deci, E. L., Koestner, R., & Ryan, R. M. (1999). A meta-analytic review of experiments examining the effects of extrinsic rewards on intrinsic motivation. *Psychological Bulletin*, 125(6), 627–668.
- Duke, R. A., Simmons, A. L., & Cash, C. D. (2009). It's not how much; it's how: Characteristics of practice behavior and retention of performance skills. *Journal of Research in Music Education*, 56(4), 310–321.
- Ericsson, K. A., Krampe, R. T., & Tesch-Römer, C. (1993). The role of deliberate practice in the acquisition of expert performance. *Psychological Review*, 100(3), 363–406.
- Fogg, B. J. (2009). A behavior model for persuasive design (`B = MAP`). *Persuasive Technology*.
- Garrison, D. R. (1997). Self-directed learning: Toward a comprehensive model. *Adult Education Quarterly*, 48(1), 18–33.
- Gollwitzer, P. M. (1999). Implementation intentions: Strong effects of simple plans. *American Psychologist*, 54(7), 493–503.
- Kahneman, D., Fredrickson, B. L., Schreiber, C. A., & Redelmeier, D. A. (1993). When more pain is preferred to less: Adding a better end. *Psychological Science*, 4(6), 401–405.
- Knowles, M. S. (1975). *Self-Directed Learning: A Guide for Learners and Teachers*. Association Press.
- Rubin-Rabson, G. (1940). Studies in the psychology of memorizing piano music: III. A comparison of the whole and the part approach. *Journal of Educational Psychology*, 31(6), 460–476.
- Ryan, R. M., & Deci, E. L. (2000). Self-determination theory and the facilitation of intrinsic motivation, social development, and well-being. *American Psychologist*, 55(1), 68–78.
- Taylor, A., & Hallam, S. (2008). Understanding what it means for older students to learn basic musical skills on a keyboard instrument. *Music Education Research*, 10(2), 285–306.
- Wulf, G., & Lewthwaite, R. (2016). Optimizing performance through intrinsic motivation and attention for learning: The OPTIMAL theory of motor learning. *Psychonomic Bulletin & Review*, 23(5), 1382–1414.
