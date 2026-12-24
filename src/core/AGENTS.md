# `src/core/` (`piano_core`) Boundary Rules

Everything in `src/core/` is pure, deterministic, portable **C++23** business logic.

## Strict Prohibitions

1. **Zero UI / Platform / Hardware Includes:**
   - NEVER `#include <imgui.h>`, `<SDL3/...>`, `<SDL.h>`, `<libremidi/...>`, or `<emscripten.h>`.
   - Allowed external dependencies: C++23 standard library, `nlohmann/json` (for pure JSON codecs such as `profile_store`, `lesson_score_json`, `lesson_library`, `foundations_engine`, `take_recorder`, and `sight_reading_corpus`), and `pugixml`/`miniz` (for `musicxml_importer`).
2. **No Hidden Global Time or Non-Determinism:**
   - Never call `std::chrono::steady_clock::now()`, `std::time()`, or `std::random_device` inside core state machines or generators.
   - Inject timestamps/deltas (`double now_ms`, `double dt_ms`, `std::int64_t epoch_day`) and seedable RNGs (`std::mt19937&` or explicit `uint32_t seed`) as function parameters so every algorithm is 100% deterministic in `Catch2` unit tests.
3. **No Hidden File I/O Inside Pure Engines:**
   - Theory, flashcard, etude, chord-matcher, SRS, ear-trainer, and autopilot state machines operate purely on in-memory structs.
   - Core persistence and importer modules (`profile_store`, `lesson_score_json`, `lesson_library`, `foundations_engine`, `take_recorder`, `musicxml_importer`, `midi_file_importer`) must always expose pure in-memory string/byte-span entrypoints testable without touching the filesystem.

## Testing Requirement

- Every public type and non-trivial function in `src/core/` must be developed test-first via the `cpp23-tdd` skill with `Catch2` unit tests in `tests/`.
