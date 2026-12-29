#pragma once

#include "core/daily_plan.hpp"

#include <cstddef>
#include <string_view>

namespace selfano::ui {

struct TodayRunnerBarState {
  std::size_t step_index{0}; // 0..3
  std::string_view step_title{};
  std::string_view progress_detail{};
  bool step_goal_reached{false};
  std::string_view evidence_summary{};
  std::string_view next_step_label{};
  bool is_final_step{false};
  bool offer_reading_promotion{false};
  int next_reading_level{2};
  std::string_view repeat_button_label{};
  std::string_view promotion_progress_note{};
};

struct TodayRunnerActions {
  bool return_to_today{false};
  bool skip_step{false};
  bool advance_next_step{false};
  bool repeat_one_more_round{false};
  bool accept_reading_promotion{false};
  bool defer_reading_promotion{false};
};

[[nodiscard]] TodayRunnerActions draw_today_runner_bar(const TodayRunnerBarState& state);

} // namespace selfano::ui
