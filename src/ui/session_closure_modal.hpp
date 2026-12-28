#pragma once

#include "core/profile_store.hpp"

#include <array>
#include <cstddef>
#include <optional>
#include <string>

namespace selfano::ui {

struct SessionClosureActions {
  bool save_and_finish{false};
  bool one_more_loop{false};
  std::optional<std::size_t> play_encore_phrase{};
  core::NextSessionBookmark confirmed_bookmark{};
};

class SessionClosureModal {
public:
  SessionClosureModal() = default;

  void open(core::SessionGainsSummary gains, bool encore_already_done,
            std::string encore_phrase_label);
  void close() noexcept { open_ = false; }
  [[nodiscard]] bool is_open() const noexcept { return open_; }

  [[nodiscard]] SessionClosureActions trigger_save_and_finish();
  [[nodiscard]] SessionClosureActions trigger_one_more_loop();
  [[nodiscard]] std::optional<SessionClosureActions> trigger_play_encore();
  [[nodiscard]] bool trigger_skip_encore() noexcept;

  [[nodiscard]] SessionClosureActions draw();

private:
  bool open_{false};
  bool encore_already_done_{false};
  bool encore_skipped_{false};
  core::SessionGainsSummary gains_{};
  std::string encore_phrase_label_{};
  std::array<char, 160> bookmark_note_buf_{};
  float cached_sheet_h_{0.0f};
  bool cached_encore_visible_{false};
};

} // namespace selfano::ui
