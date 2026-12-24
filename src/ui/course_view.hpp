#pragma once

#include "core/lesson_engine.hpp"
#include "core/lesson_library.hpp"
#include "core/profile_store.hpp"

#include <cstdint>
#include <optional>
#include <set>
#include <string>
#include <utility>
#include <vector>

namespace selfano::ui {

enum class CourseSubView : std::uint8_t {
  Roadmap = 0,
  ConcertList = 1,
};

struct CourseViewActions {
  std::optional<std::string> open_lesson_id{};
  std::optional<std::pair<std::string, std::string>> play_from_memory{};
  std::optional<std::string> record_take_lesson_id{};
  std::optional<std::string> play_last_take_lesson_id{};
  bool rerun_checkin_requested{false};
  std::vector<core::LessonPlaybackNote> preview_playback_notes{};
};

class CourseView {
public:
  void set_sub_view(CourseSubView sub) noexcept { sub_view_ = sub; }
  [[nodiscard]] CourseSubView sub_view() const noexcept { return sub_view_; }
  void open_tier_guide(std::uint8_t tier) noexcept { active_guide_tier_ = tier; }

  [[nodiscard]] CourseViewActions draw(const core::LessonLibrary& library,
                                       const core::UserProfile& profile,
                                       std::int64_t today_epoch_day);

private:
  CourseSubView sub_view_{CourseSubView::Roadmap};
  int tier_filter_{-1}; // -1 = All, 0..N = specific tier
  std::optional<std::uint8_t> active_guide_tier_{};
  std::set<std::uint8_t> expanded_tiers_{};
  bool initialized_expanded_{false};
};

} // namespace selfano::ui
