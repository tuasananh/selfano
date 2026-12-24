#pragma once

#include "core/pitch.hpp"

#include <cstddef>
#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

namespace selfano::core {

enum class RhythmHandLane : std::uint8_t {
  Single = 0,
  LeftHand = 1,
  RightHand = 2,
};

enum class TapTimingGrade : std::uint8_t {
  OnBeat = 0,
  Early = 1,
  Late = 2,
  Extra = 3,
};

enum class RhythmPlaybackState : std::uint8_t {
  Idle = 0,
  CountIn = 1,
  Running = 2,
  Completed = 3,
};

struct RhythmTargetEvent {
  double beat_pos{0.0}; // 0-based beat position across total_bars
  RhythmHandLane hand{RhythmHandLane::Single};
  std::string count_label{};
  bool hit{false};
  bool missed{false};
  TapTimingGrade grade{TapTimingGrade::OnBeat};
  double error_ms{0.0};

  bool operator==(const RhythmTargetEvent&) const = default;
};

struct TapFeedbackMarker {
  double beat_pos{0.0};
  RhythmHandLane hand{RhythmHandLane::Single};
  TapTimingGrade grade{TapTimingGrade::OnBeat};
  double error_ms{0.0};
};

struct RhythmTapPreset {
  std::string id{};
  std::string title{};
  std::string subtitle{};
  std::uint8_t min_tier{1};
  int beats_per_bar{4};
  int beat_unit{4};
  int total_bars{2};
  double default_bpm{76.0};
  bool two_hand_polyrhythm{false};
  std::vector<RhythmTargetEvent> pattern{};
};

struct RhythmTickResult {
  bool metronome_click{false};
  bool metronome_accent{false};
  bool just_completed{false};
};

struct RhythmTapResult {
  bool accepted{false};
  TapTimingGrade grade{TapTimingGrade::Extra};
  double error_ms{0.0};
  RhythmHandLane hand{RhythmHandLane::Single};
  std::string feedback{};
};

[[nodiscard]] const std::vector<RhythmTapPreset>& rhythm_tap_presets();
[[nodiscard]] std::size_t recommended_rhythm_preset_for_tier(std::uint8_t tier) noexcept;

class RhythmTapEngine {
public:
  RhythmTapEngine();

  void select_preset(std::size_t index);
  void select_preset_by_id(std::string_view id);
  void set_bpm(double bpm) noexcept;
  void start() noexcept;
  void stop() noexcept;

  [[nodiscard]] RhythmTickResult update(double dt_ms) noexcept;
  [[nodiscard]] RhythmTapResult on_tap(MidiPitch midi);

  [[nodiscard]] const RhythmTapPreset& preset() const noexcept;
  [[nodiscard]] std::size_t preset_index() const noexcept { return preset_index_; }
  [[nodiscard]] double bpm() const noexcept { return bpm_; }
  [[nodiscard]] double tolerance_ms() const noexcept;
  [[nodiscard]] RhythmPlaybackState state() const noexcept { return state_; }
  [[nodiscard]] int count_in_beats_remaining() const noexcept { return count_in_remaining_; }
  [[nodiscard]] double current_beat() const noexcept { return current_beat_; }
  [[nodiscard]] double total_beats() const noexcept;
  [[nodiscard]] const std::vector<RhythmTargetEvent>& targets() const noexcept { return targets_; }
  [[nodiscard]] const std::vector<TapFeedbackMarker>& tap_markers() const noexcept {
    return tap_markers_;
  }
  [[nodiscard]] std::size_t hit_count() const noexcept;
  [[nodiscard]] std::size_t missed_count() const noexcept;
  [[nodiscard]] double accuracy() const noexcept;
  [[nodiscard]] std::string_view last_feedback() const noexcept { return last_feedback_; }

private:
  void rebuild_targets();
  void record_tap_marker(TapFeedbackMarker marker);
  [[nodiscard]] double beat_ms() const noexcept { return 60000.0 / bpm_; }

  std::size_t preset_index_{0};
  double bpm_{76.0};
  RhythmPlaybackState state_{RhythmPlaybackState::Idle};
  int count_in_remaining_{0};
  double count_in_accum_ms_{0.0};
  double current_beat_{0.0};
  int last_click_beat_{-1};
  std::size_t extra_tap_count_{0};
  std::vector<RhythmTargetEvent> targets_{};
  std::vector<TapFeedbackMarker> tap_markers_{};
  std::string last_feedback_{"Press Start and tap any key on the pulse"};
};

} // namespace selfano::core
