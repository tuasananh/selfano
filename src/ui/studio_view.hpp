#pragma once

#include "core/autopilot.hpp"
#include "core/lesson_library.hpp"
#include "core/profile_store.hpp"

#include "ui/my_pieces_view.hpp"

#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>

namespace selfano::ui {

enum class StudioSubTab : std::uint8_t {
  MyPieces = 0,
  FreeTools = 1,
};

struct StudioViewActions {
  MyPiecesActions my_pieces{};
  std::optional<core::AutopilotStage> open_free_stage{};
  bool open_companion_tool{false};
  bool open_rhythm_tap{false};
  bool open_harmony_lab{false};
};

class StudioView {
public:
  void set_sub_tab(StudioSubTab tab) noexcept { sub_tab_ = tab; }
  [[nodiscard]] StudioSubTab sub_tab() const noexcept { return sub_tab_; }

  [[nodiscard]] StudioViewActions draw(MyPiecesView& my_pieces_view,
                                       const core::LessonLibrary& library,
                                       const core::UserProfile& profile,
                                       std::string_view active_lesson_id,
                                       std::int64_t today_epoch_day, std::size_t due_srs_count,
                                       std::string& import_error, bool import_modal_open);

private:
  StudioSubTab sub_tab_{StudioSubTab::MyPieces};
  float tool_min_h_{0.0f};
  int tool_cache_cols_{0};
  int tool_cache_w_{0};
  int tool_cache_scale_{0};
};

} // namespace selfano::ui
