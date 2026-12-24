---
name: git-slice-commits
description: >-
  Enforces frequent, green micro-commits (per verified vertical slice, behavior,
  or bug fix) during feature work and long-running /goal sessions in Selfano.
  Use whenever implementing multi-slice phases, refactoring UI/core modules, or
  running autonomous multi-phase goals so git history preserves decision context
  and enables instant, safe rollback.
---

# Frequent Green Micro-Commits (Slice-Level Checkpoints)

In long autonomous sessions (such as `/goal` across multiple phases), waiting until an entire phase finishes to make one giant commit is fragile: a late UI mistake tangles earlier tested core work, `git diff` becomes hard to reason about, and recovery loses good progress. Conversely, committing broken/uncompilable `"wip"` snapshots breaks `git bisect` and makes rollbacks unsafe.

**The rule:** Commit **frequently on every Green checkpoint**—typically **3 to 6+ focused commits per phase**—so every commit is small, self-contained, warning-free, test-passing, and instantly revertible.

---

## 1. When to Commit (Trigger Checklist)

Create a commit immediately whenever any of the following finishes cleanly:

1. **One TDD core behavior + tests (`src/core/`, `tests/`):** As soon as a new struct/algorithm/invariant reaches Green and Refactor finishes (e.g., melody-first `suggest_next_practice_step`, `WeeklyRhythm` helper, `CC 67` decoupling).
2. **One app/wiring slice (`src/app/`, `src/midi/`):** When state routing, persistence sync, or `PianoRemote` dispatching is wired and builds cleanly.
3. **One UI view or component slice (`src/ui/`):** After each cohesive UI unit (e.g., safe delete confirm, single-row direct dock, Bar Mastery Heatmap strip, Peak-End closure card).
4. **Right before a risky refactor:** Commit the last known-good state *before* restructuring a large UI file (`lesson_view.cpp`, `home_dashboard.cpp`, `staff_renderer.cpp`) so you can roll back cleanly in one command if layout or behavior regresses.
5. **Each distinct bug fix or copy/polish pass:** Keep fixes separate from new features so `git revert` can undo one without touching the other.
6. **Phase closeout (`docs/ROADMAP.md`, `docs/STATE.md`, `docs/phases/phase-NN-*.md`):** Record fresh verification evidence and mark the phase complete in a dedicated docs commit (or final phase checkpoint).

**Size guardrail:** If `git diff --stat` exceeds ~300–400 changed lines or spans two distinct behaviors, finish and commit the completed slice before starting the next one.

---

## 2. The Green Checkpoint Gate (Mandatory Before Every Code Commit)

Never commit broken code or compiler warnings. Before every C++ commit:

1. **Format touched C++ files:**
   ```bash
   clang-format -i <touched_cpp_and_hpp_files>
   ```
2. **Build warning-free and pass all unit tests:**
   ```bash
   cmake --build --preset native-debug && ctest --preset native-debug --output-on-failure
   ```
3. **Check `src/core/` purity** (whenever `src/core/` was edited):
   ```bash
   grep -rnE --include='*.h' --include='*.hpp' --include='*.cpp' '#include\s*[<"](imgui|SDL|libremidi|emscripten)|steady_clock::now|system_clock::now|random_device' src/core/ || true
   ```
4. **Stage explicitly—never blind `git add -A`:**
   Inspect `git status --short` and `git diff --stat`, then stage only the files belonging to this slice (`git add path/to/file1 path/to/file2`). Never stage temporary screenshots, `/tmp` logs, or unrelated untracked files.

*(Docs-only commits may skip the build step; full Emscripten `web-release`, screenshot inspection, and Chromium CDP checks remain mandatory at each phase exit gate.)*

---

## 3. Context-Rich Commit Message Format

Write commits so a fresh agent (or post-`/compact` session) reading `git log -n 15` understands both *what* changed and *why*:

```text
<type>(<scope>): <imperative summary> (Phase NN.S)

- Why: <brief motivation or friction ID resolved, e.g. fixes P0-1>
- Changes: <key behavior/invariants added or modified>
- Verified: <e.g. native-debug 0 warnings, ctest 143/143 passed>
```

Allowed types: `feat`, `fix`, `refactor`, `test`, `ui`, `docs`, `chore`.  
Common scopes: `core`, `midi`, `app`, `ui`, `lessons`, `home`, `remote`, `staff`, `profile`, `docs`.

Examples:
- `feat(core): default new and imported lessons to Wait RH melody (Phase 37.1)`
- `fix(remote): decouple soft pedal CC 67 from remote guard and replay (Phase 37.2)`
- `ui(lessons): replace fake status chips with direct single-row dock (Phase 39.2)`
- `docs(state): mark Phase 37 complete with verification evidence (Phase 37)`

---

## 4. Safe Recovery & Guardrails

- **Instant rollback on failed experiments:** If an edit breaks rendering or tests and gets tangled, inspect `git diff HEAD` and cleanly restore just the affected file (`git checkout -- <file>`) or revert a single bad commit (`git revert <sha>`) without losing earlier green slices.
- **Keep history append-only:** Never force-push or rewrite history (`git reset --hard`, `git rebase`) on commits that have already been shared.
- **Never push to remote** unless the user explicitly asks.
