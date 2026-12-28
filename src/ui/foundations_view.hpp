#pragma once

#include "core/foundations_engine.hpp"

#include "midi/chord_grouper.hpp"
#include "midi/midi_scheduler.hpp"

#include "ui/virtual_piano.hpp"

#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <vector>

struct ImFont;

namespace selfano::ui {

struct FoundationsViewActions {
  bool back_requested{false};
  bool lesson_completed_and_continue{false};
  std::optional<core::FoundationLessonId> select_next_unit0{};
  std::vector<midi::ScheduledMidiNote> preview_playback{};
};

class FoundationsView {
public:
  FoundationsView() = default;

  void load_lesson(core::FoundationLessonId id, std::string breadcrumb_origin = "Course");
  void set_light_paper_theme(bool light) noexcept { light_paper_theme_ = light; }
  void on_note_on(core::MidiPitch midi, std::uint8_t velocity, bool from_hardware, double now_ms,
                  bool& out_chime);
  void on_note_off(core::MidiPitch midi, double now_ms, bool* out_chime = nullptr);
  void on_played_chord(const midi::PlayedChord& chord, double now_ms, bool& out_chime);
  void on_damper_pedal(bool down, double now_ms, bool* out_chime = nullptr);
  [[nodiscard]] bool poll_pulse_click(double now_ms, bool& out_accent);

  [[nodiscard]] std::size_t expected_chord_cardinality() const noexcept {
    return engine_.expected_chord_cardinality();
  }
  [[nodiscard]] std::vector<midi::ScheduledMidiNote>
  build_current_step_preview(double now_ms) const;
  [[nodiscard]] VirtualPianoHighlights
  virtual_piano_highlights(const std::array<bool, 128>& held_notes) const;

  [[nodiscard]] const core::FoundationsEngine& engine() const noexcept { return engine_; }
  [[nodiscard]] core::FoundationsEngine& mutable_engine() noexcept { return engine_; }

  [[nodiscard]] FoundationsViewActions draw(ImFont* smufl_font, ImFont* ui_font,
                                            const std::array<bool, 128>& held_notes, double now_ms,
                                            bool in_today_session = false);

private:
  void draw_step_staff(ImFont* smufl_font, ImFont* ui_font, float width) const;

  core::FoundationsEngine engine_{};
  std::string breadcrumb_origin_{"Course"};
  bool light_paper_theme_{true};
  double pulse_clock_origin_ms_{-1.0};
  std::int64_t last_pulse_beat_index_{-1};
};

} // namespace selfano::ui
