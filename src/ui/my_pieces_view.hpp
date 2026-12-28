#pragma once

#include "core/lesson_library.hpp"
#include "core/lesson_score.hpp"
#include "core/profile_store.hpp"

#include <cstdint>
#include <optional>
#include <string>
#include <string_view>

namespace selfano::ui {

struct MyPiecesActions {
  bool request_import_dialog{false};
  std::optional<std::string> open_lesson_id{};
  std::optional<std::string> record_lesson_id{};
  std::optional<core::LessonScore> edit_lesson{};
  std::optional<std::string> delete_lesson_id{};
  std::optional<std::string> open_bridge_lesson_id{};
};

class MyPiecesView {
public:
  void set_score_guide_expanded(bool expanded) noexcept { score_guide_expanded_ = expanded; }

  [[nodiscard]] MyPiecesActions draw(const core::LessonLibrary& library,
                                     const core::UserProfile& profile,
                                     std::string_view active_lesson_id,
                                     std::int64_t today_epoch_day, std::string& import_error,
                                     bool import_modal_open, float embedded_width);

private:
  std::optional<std::string> pending_delete_id_{};
  bool score_guide_expanded_{false};
};

} // namespace selfano::ui
