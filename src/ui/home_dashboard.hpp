#pragma once

#include "core/autopilot.hpp"
#include "core/flashcard_engine.hpp"
#include "core/lesson_library.hpp"
#include "core/profile_store.hpp"

#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>

namespace selfano::ui {

struct HomeDashboardActions {
  bool resume_active_piece{false};
  bool quick_two_min_run{false};
  bool piece_key_warmup{false};
  bool open_my_pieces{false};
  bool request_import_score{false};
  std::optional<std::string> open_lesson_id{};
  bool start_autopilot{false};
  std::optional<core::AutopilotStage> open_free_stage{};
  std::optional<std::size_t> open_trouble_spot_index{};
  bool open_companion_tool{false};
  bool weekly_key_changed{false};
  bool profile_dirty{false};
};

[[nodiscard]] HomeDashboardActions
draw_home_dashboard(core::UserProfile& profile, const core::FlashcardEngine& flashcard_engine,
                    std::int64_t today_epoch_day,
                    const core::LessonLibrary* lesson_library = nullptr);

} // namespace selfano::ui
