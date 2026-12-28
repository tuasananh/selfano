#pragma once

#include "core/autopilot.hpp"
#include "core/pitch.hpp"

#include <array>
#include <cstdint>
#include <optional>
#include <string_view>

namespace selfano::core {

enum class PianoRemoteAction : std::uint8_t {
  None = 0,
  GoHome,               // A0  (21)
  ToggleCheatSheet,     // A#0 (22)
  ToggleAutopilot,      // B0  (23)
  PrevStage,            // C7  (96)
  DecreaseTempoOrKey,   // C#7 (97)
  NextStageOrSkipBlock, // D7  (98)
  IncreaseTempoOrKey,   // D#7 (99)
  ReplayOrHear,         // E7  (100)
  PlayPauseTransport,   // F7  (101)
  SrsAgainOrMetronome,  // F#7 (102)
  ResetOrRepeatPass,    // G7  (103)
  SrsHardOrFocusMode,   // G#7 (104)
  NextPromptOrPassage,  // A7  (105)
  SrsGoodOrPanic,       // A#7 (106)
  ContextToggle,        // B7  (107)
  ConfirmOrGood,        // C8  (108)
};

struct PianoRemoteBinding {
  MidiPitch midi_note;
  std::string_view key_name;
  bool is_black_key;
  PianoRemoteAction action;
  std::string_view title;
  std::string_view detail;
};

inline constexpr std::array<PianoRemoteBinding, 16> kPianoRemoteBindings{{
    // Left extreme zone (A0 - B0)
    {.midi_note = 21,
     .key_name = "A0",
     .is_black_key = false,
     .action = PianoRemoteAction::GoHome,
     .title = "Today / Back",
     .detail = "Return to Today or previous screen (hold as Shift guard in guarded pieces)"},
    {.midi_note = 22,
     .key_name = "A#0",
     .is_black_key = true,
     .action = PianoRemoteAction::ToggleCheatSheet,
     .title = "Key Map",
     .detail = "Show or hide this Piano Remote overlay"},
    {.midi_note = 23,
     .key_name = "B0",
     .is_black_key = false,
     .action = PianoRemoteAction::ToggleAutopilot,
     .title = "Today's Plan",
     .detail = "Start or exit Today's 4-step guided plan"},

    // Right extreme octave (C7 - C8)
    {.midi_note = 96,
     .key_name = "C7",
     .is_black_key = false,
     .action = PianoRemoteAction::PrevStage,
     .title = "Prev Phrase / Preset",
     .detail = "Lessons: Previous Phrase | Labs: Prev Preset | Else: Prev stage"},
    {.midi_note = 97,
     .key_name = "C#7",
     .is_black_key = true,
     .action = PianoRemoteAction::DecreaseTempoOrKey,
     .title = "BPM / Key -",
     .detail = "Lessons/Etudes/Rhythm: -5 BPM | Warm-Up/Bench: Prev key"},
    {.midi_note = 98,
     .key_name = "D7",
     .is_black_key = false,
     .action = PianoRemoteAction::NextStageOrSkipBlock,
     .title = "Skip / Next Phrase",
     .detail = "Today/Onboarding: Skip Step or Remind Later | Lessons: Next Phrase"},
    {.midi_note = 99,
     .key_name = "D#7",
     .is_black_key = true,
     .action = PianoRemoteAction::IncreaseTempoOrKey,
     .title = "BPM / Key +",
     .detail = "Lessons/Etudes/Rhythm: +5 BPM | Warm-Up/Bench: Next key"},
    {.midi_note = 100,
     .key_name = "E7",
     .is_black_key = false,
     .action = PianoRemoteAction::ReplayOrHear,
     .title = "Hear / Listen / Demo",
     .detail = "Hear Target, Play Test Chord, Listen to Demo, or replay ear melody"},
    {.midi_note = 101,
     .key_name = "F7",
     .is_black_key = false,
     .action = PianoRemoteAction::PlayPauseTransport,
     .title = "Play / Pause",
     .detail = "Start/pause Steady, Etude, Rhythm Pulse, or Guided Session"},
    {.midi_note = 102,
     .key_name = "F#7",
     .is_black_key = true,
     .action = PianoRemoteAction::SrsAgainOrMetronome,
     .title = "Again / Metronome",
     .detail = "Review: Rate Again | Else: Toggle metronome/chime"},
    {.midi_note = 103,
     .key_name = "G7",
     .is_black_key = false,
     .action = PianoRemoteAction::ResetOrRepeatPass,
     .title = "Restart / Retry",
     .detail = "Restart passage, One More Round/Loop, retry Coach, or Rescan MIDI"},
    {.midi_note = 104,
     .key_name = "G#7",
     .is_black_key = true,
     .action = PianoRemoteAction::SrsHardOrFocusMode,
     .title = "Hand / Hard / Focus",
     .detail = "Lessons: Cycle Hand (RH/LH/Both) | Review: Hard | Else: Focus"},
    {.midi_note = 105,
     .key_name = "A7",
     .is_black_key = false,
     .action = PianoRemoteAction::NextPromptOrPassage,
     .title = "Loop / Next / Pieces",
     .detail = "Lessons: Toggle Loop | Today: Level Up / My Pieces | Else: Next prompt"},
    {.midi_note = 106,
     .key_name = "A#7",
     .is_black_key = true,
     .action = PianoRemoteAction::SrsGoodOrPanic,
     .title = "Accomp / Good / Panic",
     .detail = "Lessons (1-hand): Toggle Accomp | Review: Good | Else: Panic"},
    {.midi_note = 107,
     .key_name = "B7",
     .is_black_key = false,
     .action = PianoRemoteAction::ContextToggle,
     .title = "Mode / Alternate",
     .detail = "Cycle Wait/Steady/Rubato/Chord Map, Skip Pedal, Stay Here, or Unit 0"},
    {.midi_note = 108,
     .key_name = "C8",
     .is_black_key = false,
     .action = PianoRemoteAction::ConfirmOrGood,
     .title = "Continue / Confirm",
     .detail = "Primary action: Start Today, Continue, Got it, Accept Coach, or Finish"},
}};

inline constexpr MidiPitch kPianoRemoteGuardKey = 21U; // A0
inline constexpr double kSoftPedalDoubleTapWindowMs = 400.0;

struct PianoRemoteContext {
  bool enabled{true};
  bool in_midi_monitor{false};
  std::optional<AutopilotStage> active_stage{};
  bool guard_key_held{false};
  bool require_shift_guard{false};
  bool score_uses_guard_key{false};
};

struct SoftPedalDoubleTapTracker {
  bool pedal_down{false};
  double last_tap_ms{-10000.0};

  // Returns true only on a deliberate double-tap (<= 400 ms) while stopped/paused.
  // While actively playing, CC 67 stays 100% pure for expressive una corda pedaling.
  [[nodiscard]] bool on_soft_pedal(bool is_down, double now_ms, bool is_actively_playing) noexcept;
};

// Returns true if `midi_note` belongs to one of the 16 dedicated outer Piano Remote keys.
[[nodiscard]] constexpr bool is_piano_remote_key(MidiPitch midi_note) noexcept {
  return (midi_note >= 21U && midi_note <= 23U) || (midi_note >= 96U && midi_note <= 108U);
}

// Evaluates whether a NoteOn on `midi_note` should trigger a Piano Remote action in `ctx`.
[[nodiscard]] PianoRemoteAction resolve_piano_remote_action(MidiPitch midi_note,
                                                            const PianoRemoteContext& ctx) noexcept;

// Looks up metadata for a given PianoRemoteAction (nullopt for None).
[[nodiscard]] std::optional<PianoRemoteBinding>
find_piano_remote_binding(PianoRemoteAction action) noexcept;

} // namespace selfano::core
