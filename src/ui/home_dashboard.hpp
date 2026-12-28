#pragma once

#include "core/daily_plan.hpp"
#include "core/foundations_engine.hpp"
#include "core/lesson_library.hpp"
#include "core/profile_store.hpp"

#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <string>

namespace selfano::ui {

struct HomeDashboardActions {
  bool start_today_plan{false};
  std::optional<std::size_t> launch_today_step{};
  bool quick_two_min_run{false};
  bool open_my_pieces{false};
  bool open_course{false};
  bool profile_dirty{false};
};

[[nodiscard]] HomeDashboardActions
draw_home_dashboard(core::UserProfile& profile, std::int64_t today_epoch_day,
                    const core::LessonLibrary* lesson_library,
                    std::array<bool, 4> completed_steps = {false, false, false, false},
                    std::span<const core::FoundationLessonMeta> unit0_catalog = {});

} // namespace selfano::ui
