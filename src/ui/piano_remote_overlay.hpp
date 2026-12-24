#pragma once

#include "core/autopilot.hpp"

#include <optional>

namespace selfano::ui {

// Draws the toggleable Piano Remote 88-key cheat-sheet modal/overlay (toggled via A#0 on the
// piano or via the Key Map button). Returns true if either remote preference changed.
bool draw_piano_remote_overlay(bool& is_open, bool& piano_remote_enabled,
                               bool& show_piano_remote_hints,
                               std::optional<core::AutopilotStage> active_stage,
                               bool shift_guard_active = false);

} // namespace selfano::ui
