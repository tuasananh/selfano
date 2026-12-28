#pragma once

#include "core/harmony_challenge_engine.hpp"
#include "core/lesson_engine.hpp"
#include "core/pitch.hpp"

#include "midi/chord_grouper.hpp"

#include "ui/virtual_piano.hpp"

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <string_view>
#include <vector>

struct ImFont;

namespace selfano::ui {

struct HarmonyChallengeViewActions {
  std::vector<core::LessonPlaybackNote> preview_playback{};
};

class HarmonyChallengeView {
public:
  HarmonyChallengeView() = default;

  void select_preset_by_id(std::string_view id) { engine_.select_preset_by_id(id); }
  void set_target_key(core::KeySignature key) { engine_.set_target_key(key); }
  void clear_target_key() { engine_.clear_target_key(); }
  void select_preset_for_tier(std::uint8_t tier) {
    engine_.select_preset(core::recommended_harmony_preset_for_tier(tier));
  }
  void set_light_paper_theme(bool light) noexcept { light_paper_theme_ = light; }

  void on_played_chord(const midi::PlayedChord& chord, bool& out_chime);

  [[nodiscard]] VirtualPianoHighlights
  virtual_piano_highlights(const std::array<bool, 128>& held_notes) const;

  [[nodiscard]] HarmonyChallengeViewActions draw(ImFont* smufl_font, ImFont* ui_font,
                                                 const std::array<bool, 128>& held_notes);

  [[nodiscard]] std::size_t expected_chord_cardinality() const noexcept {
    if (engine_.is_complete()) {
      return 1U;
    }
    const auto& step = engine_.current_step();
    return std::max<std::size_t>(1U, step.required_pitch_classes.size() +
                                         step.optional_pitch_classes.size());
  }

  [[nodiscard]] const core::HarmonyChallengeEngine& engine() const noexcept { return engine_; }
  [[nodiscard]] core::HarmonyChallengeEngine& mutable_engine() noexcept { return engine_; }

private:
  core::HarmonyChallengeEngine engine_{};
  bool light_paper_theme_{true};
};

} // namespace selfano::ui
