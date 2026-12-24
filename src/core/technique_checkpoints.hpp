#pragma once

#include "core/profile_store.hpp"

#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace selfano::core {

enum class TechniqueCheckpointId : std::uint8_t {
  ThumbUnder = 0,
  WristRotation = 1,
  ArmWeightVoicing = 2,
  LhStrideArc = 3,
  RelaxedOctaves = 4,
};

struct TechniqueCheckpoint {
  TechniqueCheckpointId id{TechniqueCheckpointId::ThumbUnder};
  std::string id_str{};
  std::uint8_t min_tier{1};
  std::string title{};
  std::string subtitle{};
  std::vector<std::string> cues{};
  std::string bench_micro_drill{};
};

[[nodiscard]] const std::vector<TechniqueCheckpoint>& all_technique_checkpoints();
[[nodiscard]] const TechniqueCheckpoint* find_technique_checkpoint(std::string_view id) noexcept;

[[nodiscard]] const TechniqueCheckpoint*
next_due_technique_checkpoint(const UserProfile& profile,
                              std::uint8_t current_course_tier) noexcept;

void mark_technique_checkpoint_seen(UserProfile& profile, std::string_view id);

} // namespace selfano::core
