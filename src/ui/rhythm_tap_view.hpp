#pragma once

#include "core/pitch.hpp"
#include "core/rhythm_tap_engine.hpp"

#include "ui/virtual_piano.hpp"

#include <array>
#include <string>

namespace selfano::ui {

struct RhythmTapViewActions {
  bool metronome_click{false};
  bool metronome_accent{false};
  bool completed_chime{false};
  bool back_requested{false};
};

class RhythmTapView {
public:
  RhythmTapView() = default;

  void select_preset_by_id(std::string_view id) { engine_.select_preset_by_id(id); }
  void select_preset_for_tier(std::uint8_t tier) {
    engine_.select_preset(core::recommended_rhythm_preset_for_tier(tier));
  }
  void set_breadcrumb_origin(std::string origin) { breadcrumb_origin_ = std::move(origin); }

  void update(double dt_ms, bool& out_click, bool& out_accent, bool& out_chime);
  void on_note_on(core::MidiPitch midi);
  void stop() noexcept { engine_.stop(); }

  [[nodiscard]] VirtualPianoHighlights
  virtual_piano_highlights(const std::array<bool, 128>& held_notes) const;

  [[nodiscard]] RhythmTapViewActions draw(bool show_back_button = false);

  [[nodiscard]] const core::RhythmTapEngine& engine() const noexcept { return engine_; }
  [[nodiscard]] core::RhythmTapEngine& mutable_engine() noexcept { return engine_; }

private:
  void draw_beat_lane(float width) const;

  core::RhythmTapEngine engine_{};
  std::string breadcrumb_origin_{"Studio"};
};

} // namespace selfano::ui
