---
name: ux-flow-audit
description: >-
  End-to-end UX flow and usability smell auditor for desktop and web learning
  apps. Use when auditing real user journeys (launch -> pick/import piece ->
  play -> loop -> review), spotting UX antipatterns (mystery navigation,
  overloaded screens, click cemeteries, silent state changes), or validating
  a proposed redesign before implementation.
---

# UX Flow & Usability Smell Audit

Audit real **end-to-end user tasks**, not isolated widgets. Always ground every
finding in actual source files (`path:line`) or rendered screenshots — never
speculate about screens you did not inspect.

## 1. Define the Core Journeys First

Before critiquing layout or styling, trace the concrete tasks a pianist tries
to accomplish in a real session:
1. **Cold Launch → First Note:** Open the app and start playing a piece with
   MIDI input. Count every click, decision, and screen transition.
2. **Bring Your Own Piece:** Find *My Books*, import a `.mxl`/`.musicxml` file,
   and play Phrase 1 with full melody visible.
3. **Hands-on-Keys Drill Loop:** Loop 2–4 hard bars, isolate RH/LH, slow tempo,
   hear a demo, and resume playing without repeatedly hunting with the mouse.
4. **Session Continuity:** Come back tomorrow and immediately know where you
   left off and what improved.

## 2. UX Smell Taxonomy (Check Every Screen & Flow)

Flag any smell below with concrete evidence (`file:line` or screenshot):

| Smell | Signal | Severity |
| :--- | :--- | :--- |
| **Mystery Navigation** | Core destination (e.g., *My Books*, *Practice Mode*, *Import*) is hidden behind an unrelated label, nested modal, or icon without clear affordance. | `critical` if core flow |
| **Surprise State Override** | App silently switches mode, hides content (e.g., stripping melody into Chord Skeleton), or resets user choices without obvious explanation or 1-click undo. | `critical` |
| **Click Cemetery** | A routine action (switch hand, change mode, loop bars, pick piece) takes 3+ clicks or hides inside popovers/tabs. | `high` |
| **Overloaded Screen / Cockpit** | More than 5–7 competing control groups or status badges visible at once; user asks *"where do I look / start?"* | `high` |
| **Dead-End / Passive State** | Screen ends a run, shows an error, or shows empty state without a clear, inviting single primary next action. | `high` |
| **Feedback Ambiguity** | User presses a MIDI key or clicks a control and cannot immediately tell *what* was expected, *what* registered, or *why* it didn't advance. | `critical` |
| **Inconsistent Vocabulary** | Same concept named differently across sidebar, headers, modals, and tooltips (e.g., *Guided Lessons* vs. *All Lessons* vs. *Curriculum* vs. *My Books*). | `medium` |

## 3. Preflight Questions (Before Designing Any Redesign)

Answer these before proposing UI edits:
1. **What is the ONE primary action on this screen?** Everything else must be
   visually subordinate or progressively disclosed.
2. **What can be deleted or merged instead of added?** Prefer cutting controls
   over adding another pill or settings toggle.
3. **What does the screen look like on Day 1 (empty) AND Day 30 (194-bar score,
   many imports)?**
4. **How does the user recover from a wrong turn in 1 click or 1 keystroke?**

## 4. Output Format

Structure every audit clearly in Markdown:
1. **Journey Trace:** Step-by-step click/decision count for each core flow.
2. **Ranked Findings (`Critical` → `High` → `Medium`):** For each finding:
   - **Smell & Location** (`file:line`)
   - **What happens today** (user's actual experience)
   - **Why it kills flow or motivation**
   - **Concrete fix** (what to remove, surface, or simplify)
3. **What Already Works Well:** Explicitly list strengths to preserve so a
   redesign doesn't break good foundations.
