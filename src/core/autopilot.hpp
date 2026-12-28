#pragma once

#include <cstdint>

namespace selfano::core {

enum class AutopilotStage : std::uint8_t {
  Stage1WarmUp = 0,
  Stage2AFlashcards = 1,
  Stage2BEtudes = 2,
  Stage3Lessons = 3,
  Stage4ASrs = 4,
  Stage4BEarTrainer = 5,
};

} // namespace selfano::core
