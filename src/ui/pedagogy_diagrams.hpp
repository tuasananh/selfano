#pragma once

#include "core/foundations_engine.hpp"
#include "core/technique_checkpoints.hpp"

#include <array>
#include <span>

namespace selfano::ui {

// DPI-scaled procedural ImDrawList pedagogy diagrams for Unit 0 (u0_01..u0_06)
// and Phase 47 Physical Technique Checkpoints.

void draw_posture_and_keyboard_diagram(float width, const std::array<bool, 128>& held_notes);
void draw_landmarks_bridge_diagram(float width, core::MidiPitch highlight_midi = 0);
void draw_beat_blocks_diagram(float width, std::size_t active_step_idx, double pulse_phase_0_1);
void draw_accidentals_spotlight_diagram(float width, core::MidiPitch highlight_midi = 66);
void draw_touch_and_dynamics_diagram(float width, const core::FoundationsEngine& engine);
void draw_syncopated_pedal_wave_diagram(float width, const core::FoundationsEngine& engine);
void draw_technique_checkpoint_diagram(float width, core::TechniqueCheckpointId id);

} // namespace selfano::ui
