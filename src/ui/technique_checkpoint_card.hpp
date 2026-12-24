#pragma once

#include "core/technique_checkpoints.hpp"

namespace selfano::ui {

struct TechniqueCheckpointActions {
  bool acknowledged{false};
  bool dismissed{false};
};

[[nodiscard]] TechniqueCheckpointActions
draw_technique_checkpoint_card(const core::TechniqueCheckpoint& checkpoint, float max_width,
                               bool show_dismiss_only = false, bool show_actions = true);

} // namespace selfano::ui
