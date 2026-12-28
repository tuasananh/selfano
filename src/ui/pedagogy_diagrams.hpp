#pragma once

#include "core/foundations_engine.hpp"
#include "core/key_signature.hpp"
#include "core/pitch.hpp"
#include "core/technique_checkpoints.hpp"

#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <string>

namespace selfano::ui {

// DPI-scaled procedural ImDrawList pedagogy diagrams for Unit 0 (u0_01..u0_06),
// interactive chord/harmony visualizations, and Physical Technique Checkpoints.

struct MiniKeyboardSpec {
  int start_octave{3};
  int octaves{2};
  const std::array<bool, 128>* held_notes{nullptr};
  std::span<const core::MidiPitch> target_notes{};
  std::optional<core::MidiPitch> bass_midi{};
  const std::array<bool, 128>* spotlight_notes{nullptr};
  bool show_c_f_brackets{false};
  bool show_finger_numbers{false};
  bool show_b_and_black_labels{false};
};

struct TechniqueLiveTelemetry {
  const std::array<bool, 128>* held_notes{nullptr};
  std::uint8_t last_velocity{0};
};

// Interactive MIDI-reactive & click-to-audition mini keyboard widget.
// Returns the clicked MIDI pitch if the user clicks a key.
[[nodiscard]] std::optional<core::MidiPitch>
draw_interactive_mini_keyboard(const char* id, float width, float height,
                               const MiniKeyboardSpec& spec);

// Interactive harmonic tension-release arc strip.
// Returns the clicked chord index if the user clicks a chord node to audition it.
[[nodiscard]] std::optional<std::size_t>
draw_harmonic_arc_strip(const char* id, float width, std::span<const std::string> chords,
                        core::KeySignature key,
                        std::optional<std::size_t> active_idx = std::nullopt,
                        std::span<const std::string> roman_labels = {});

[[nodiscard]] std::optional<core::MidiPitch>
draw_posture_and_keyboard_diagram(float width, const std::array<bool, 128>& held_notes);
[[nodiscard]] std::optional<core::MidiPitch>
draw_landmarks_bridge_diagram(float width, core::MidiPitch highlight_midi = 0,
                              const std::array<bool, 128>* held_notes = nullptr);
void draw_beat_blocks_diagram(float width, std::size_t active_step_idx, double pulse_phase_0_1);
[[nodiscard]] std::optional<core::MidiPitch>
draw_accidentals_spotlight_diagram(float width, core::MidiPitch highlight_midi = 66,
                                   const std::array<bool, 128>* held_notes = nullptr);
void draw_touch_and_dynamics_diagram(float width, const core::FoundationsEngine& engine);
void draw_syncopated_pedal_wave_diagram(float width, const core::FoundationsEngine& engine);
void draw_technique_checkpoint_diagram(float width, core::TechniqueCheckpointId id,
                                       const TechniqueLiveTelemetry& telemetry = {});

} // namespace selfano::ui
