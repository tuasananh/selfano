---
name: self-directed-learning-ux
description: >-
  Learning science, intrinsic motivation, and Self-Directed Learning (SDL) UX
  framework for Selfano. Use when researching, auditing, or designing piano
  learning flows, home screens, onboarding, progress visualization, or
  practice loops so self-taught pianists stay intrinsically motivated.
---

# Self-Directed Learning & Piano Motivation UX

Apply evidence-based learning psychology and motor-skill pedagogy whenever
evaluating or designing Selfano's user flows, curriculum structure, practice
modes, or visual feedback.

## 1. Core Theoretical Foundations

### Self-Directed Learning (Knowles & Garrison)
Adult self-taught learners disengage when software treats them like passive
students on a rigid conveyor belt. Support all three Garrison dimensions:
1. **Self-Management (Control):** Let the learner choose *what* they are working
   toward (a dream piece, an imported `.mxl`, or a curriculum milestone) and
   *how* they want to drill it today (full melody, one hand, 4-bar loop, slow
   pulse, or chord map).
2. **Self-Monitoring (Metacognition):** Show clear, musical diagnostics —
   which exact 2 bars slipped, whether timing or pitch caused the stumble, and
   what single concrete adjustment fixes it next rep.
3. **Motivation (Entry & Persistence):** Tie every drill directly to a piece
   the learner cares about. Warm-ups, sight-reading, and theory should feel
   like *unlocking the piece they want to play*, never unrelated homework.

### Self-Determination Theory (Deci & Ryan)
Audit every screen and flow against the three basic psychological needs:
- **Autonomy:** Offer inviting defaults with zero forced detours. Never trap a
  learner in a prerequisite mode (e.g., mandatory Chord Skeleton across 194
  bars) when they just want to play the melody.
- **Competence:** Engineer a **first musical win within 30–60 seconds** of
  opening the app or importing a piece. Slice intimidating pieces into
  digestible 4–8 bar wins with visible mastery momentum (not just raw error
  percentages).
- **Relatedness / Musical Meaning:** Keep the music *musical* — hear the phrase
  before/while practicing, preserve expressive phrasing, and frame progress in
  musical milestones ("Bars 1–8 clean at tempo", "Più mosso unlocked") rather
  than sterile system metrics.

### Flow Channel & Hands-on-Keys Ergonomics (Csikszentmihalyi)
Flow breaks whenever the UI pulls the pianist's hands off the keyboard or
creates ambiguity:
- **Zero-ambiguity next action:** At every instant, the pianist must see
  immediately *what notes are expected next*, *which hand*, and *what happened*
  on the keys they just pressed.
- **Challenge–skill calibration:** Make tempo scaling, hand isolation, and
  2–4 bar looping reachable in one glance/action (or via piano-key / pedal
  shortcuts) — never buried inside nested modals.
- **Non-punitive feedback:** Distinguish near-misses and expressive rubato from
  hard errors. Avoid harsh red-wall punishment on a first read-through.

## 2. Pull-Based Pedagogy vs. Push-Based Chores

Prefer **pull-based ("just-in-time") scaffolding** over push-based gatekeeping:
- **Lead with the piece:** Let the learner jump straight into playing real
  music (Wait-for-Note on Phrase 1, full melody visible) immediately.
- **Offer scaffolds on demand:** Present Chord Skeleton, Speed Lab, Hand
  Separation, and Theory Lens as *optional power tools* surfaced at the moment
  a passage feels hard — not mandatory hoops before touching the melody.
- **Connect daily drills to active repertoire:** When running warm-ups or
  sight-reading, explicitly anchor them to the key, meter, or technical hurdle
  of the learner's active piece ("C# minor warm-up for your Chopin Waltz").

## 3. Motivation & UX Audit Checklist

When auditing any Selfano screen or designing a redesign, verify:
1. **Time to First Note:** Can the user open the app, pick their piece (or
   imported `.mxl`), and play the real melody on MIDI in ≤ 2 clicks?
2. **Visual Pull:** Does the screen look inviting and musical, or like a dense
   developer control panel? Cut competing badges, secondary telemetry, and
   technical jargon from primary practice views.
3. **Visible Arc of Progress:** On a multi-page piece (e.g., 194 bars), can the
   learner see the piece's structure (sections/phrases), which bars are green,
   and where to pick up today?
4. **Hands-Stay-On-Keys Loop:** After finishing a phrase or hitting a snag, can
   the learner retry, slow down, or advance without constant mouse hunting?
5. **Emotional Closure:** Does ending a 10–30 minute session highlight concrete
   musical gains made today rather than leaving the user feeling behind?

## 4. Anti-Patterns to Reject

- **Hidden core workflows** (e.g., burying *My Books* or *Practice Mode* inside
  secondary tabs or settings popovers).
- **Surprise mode overrides** (silently hiding the melody or changing hand/bar
  selection without making it obvious and 1-click reversible).
- **Hollow gamification** (meaningless XP/lootboxes or guilt-tripping streak
  loss that replaces genuine musical satisfaction).
- **Cockpit overload** (exposing 15 simultaneous toggles on the main canvas
  instead of progressive disclosure).
