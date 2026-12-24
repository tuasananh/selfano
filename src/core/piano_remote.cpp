#include "core/piano_remote.hpp"

#include "core/pitch.hpp"

#include <optional>

namespace selfano::core {

PianoRemoteAction resolve_piano_remote_action(MidiPitch midi_note,
                                              const PianoRemoteContext& ctx) noexcept {
  if (!ctx.enabled || ctx.in_midi_monitor || !is_piano_remote_key(midi_note)) {
    return PianoRemoteAction::None;
  }
  if (ctx.score_uses_guard_key) {
    return PianoRemoteAction::None;
  }
  // In Companion Mode or extreme-register lessons (< C1 or >= C7), require holding A0 (MIDI 21)
  // as a shift modifier so expressive outer notes and CC 67 una corda never misfire commands.
  if (ctx.require_shift_guard) {
    if (midi_note == kPianoRemoteGuardKey || !ctx.guard_key_held) {
      return PianoRemoteAction::None;
    }
  }

  for (const auto& binding : kPianoRemoteBindings) {
    if (binding.midi_note == midi_note) {
      return binding.action;
    }
  }
  return PianoRemoteAction::None;
}

bool SoftPedalDoubleTapTracker::on_soft_pedal(bool is_down, double now_ms,
                                              bool is_actively_playing) noexcept {
  const bool rising_edge = !pedal_down && is_down;
  pedal_down = is_down;
  if (is_actively_playing) {
    last_tap_ms = -10000.0;
    return false;
  }
  if (!rising_edge) {
    return false;
  }
  const double dt = now_ms - last_tap_ms;
  if (dt >= 20.0 && dt <= kSoftPedalDoubleTapWindowMs) {
    last_tap_ms = -10000.0;
    return true;
  }
  last_tap_ms = now_ms;
  return false;
}

std::optional<PianoRemoteBinding> find_piano_remote_binding(PianoRemoteAction action) noexcept {
  if (action == PianoRemoteAction::None) {
    return std::nullopt;
  }
  for (const auto& binding : kPianoRemoteBindings) {
    if (binding.action == action) {
      return binding;
    }
  }
  return std::nullopt;
}

} // namespace selfano::core
