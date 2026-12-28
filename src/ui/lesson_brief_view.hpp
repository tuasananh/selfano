#pragma once

#include "core/lesson_engine.hpp"
#include "core/lesson_score.hpp"

#include <cstddef>
#include <optional>
#include <string>
#include <vector>

namespace selfano::ui {

struct LessonBriefActions {
  bool start_practicing{false};
  bool open_tier_guide{false};
  std::optional<std::size_t> jump_to_phrase_index{};
  std::optional<std::string> pull_rhythm_preset{};
  std::optional<std::string> pull_harmony_preset{};
  std::optional<std::string> open_technique_checkpoint{};
  std::vector<core::LessonPlaybackNote> preview_playback_notes;
};

[[nodiscard]] LessonBriefActions draw_lesson_brief(const core::LessonScore& score,
                                                   bool already_read);

} // namespace selfano::ui
