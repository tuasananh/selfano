#pragma once

#include "core/pitch.hpp"

#include <array>
#include <cstddef>
#include <cstdint>
#include <expected>
#include <filesystem>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace selfano::core {

enum class FoundationLessonId : std::uint8_t {
  PostureAndMap = 0,      // u0_01
  Landmarks = 1,          // u0_02
  PulseAndRhythm = 2,     // u0_03
  AccidentalsAndKeys = 3, // u0_04
  ToneAndTouch = 4,       // u0_05
  ChordsAndPedal = 5,     // u0_06
};

struct FoundationLessonMeta {
  FoundationLessonId enum_id{FoundationLessonId::PostureAndMap};
  std::string id{};
  std::string title{};
  std::string subtitle{};
  std::string summary{};
  std::vector<std::string> bullets{};
  int estimated_minutes{3};
};

struct FoundationStep {
  std::string label{};
  std::string instruction{};
  std::vector<MidiPitch> expected_midi{};
  bool pitch_off_rhythm{false};
  double expected_beat_offset{0.0};
  double duration_beats{1.0};
  bool require_legato{false};
  bool require_staccato{false};
  bool require_soft_dynamics{false};
  bool require_loud_dynamics{false};
  bool require_syncopated_pedal{false};
  bool bass_clef{false};
};

struct TouchNoteRecord {
  MidiPitch midi{60};
  std::uint8_t velocity{80};
  double onset_ms{0.0};
  double release_ms{0.0};
  bool released{false};
  bool legato_checked{false};
  bool legato_ok{false};
  bool staccato_checked{false};
  bool staccato_ok{false};
  bool is_staccato_target{false};
};

struct PedalTracePoint {
  double time_ms{0.0};
  bool pedal_down{false};
  bool is_chord_onset{false};
};

struct FoundationTouchMetrics {
  int legato_transitions{0};
  int legato_clean{0};
  int staccato_notes{0};
  int staccato_clean{0};
  std::uint8_t last_velocity{0};
  bool soft_phrase_ok{false};
  bool loud_phrase_ok{false};
  bool virtual_input_used{false};
  int pedal_changes_total{0};
  int pedal_changes_clean{0};
  bool pedal_skipped{false};
};

[[nodiscard]] std::expected<std::vector<FoundationLessonMeta>, std::string>
load_unit0_catalog_json(std::string_view json_text);

[[nodiscard]] std::expected<std::vector<FoundationLessonMeta>, std::string>
load_unit0_catalog_file(const std::filesystem::path& path);

[[nodiscard]] std::optional<FoundationLessonId>
parse_foundation_lesson_id(std::string_view id) noexcept;
[[nodiscard]] std::string_view foundation_lesson_id_string(FoundationLessonId id) noexcept;
[[nodiscard]] const std::array<FoundationLessonMeta, 6>& default_unit0_catalog() noexcept;

class FoundationsEngine {
public:
  FoundationsEngine();

  void load_lesson(FoundationLessonId id, double bpm = 72.0);
  void set_catalog(std::vector<FoundationLessonMeta> catalog);
  void reset();

  bool on_note_on(MidiPitch midi, std::uint8_t velocity, bool from_hardware, double now_ms);
  void on_note_off(MidiPitch midi, double now_ms);
  bool on_played_chord(std::span<const MidiPitch> notes, std::span<const std::uint8_t> velocities,
                       bool from_hardware, double now_ms);
  void on_damper_pedal(bool down, double now_ms);
  void skip_pedal_requirement();

  [[nodiscard]] FoundationLessonId lesson_id() const noexcept { return lesson_id_; }
  [[nodiscard]] const FoundationLessonMeta& meta() const noexcept;
  [[nodiscard]] std::span<const FoundationLessonMeta> catalog() const noexcept {
    if (!catalog_.empty()) {
      return catalog_;
    }
    return default_unit0_catalog();
  }
  [[nodiscard]] double bpm() const noexcept { return bpm_; }
  [[nodiscard]] double rhythm_anchor_ms() const noexcept { return rhythm_anchor_ms_; }
  [[nodiscard]] const std::vector<FoundationStep>& steps() const noexcept { return steps_; }
  [[nodiscard]] std::size_t active_step_index() const noexcept { return step_idx_; }
  [[nodiscard]] bool is_complete() const noexcept { return step_idx_ >= steps_.size(); }
  [[nodiscard]] bool damper_pedal_down() const noexcept { return damper_down_; }
  [[nodiscard]] std::size_t expected_chord_cardinality() const noexcept;

  [[nodiscard]] const FoundationTouchMetrics& touch_metrics() const noexcept { return metrics_; }
  [[nodiscard]] const std::vector<TouchNoteRecord>& recent_touch_notes() const noexcept {
    return touch_notes_;
  }
  [[nodiscard]] const std::vector<PedalTracePoint>& recent_pedal_trace() const noexcept {
    return pedal_trace_;
  }
  [[nodiscard]] const std::string& feedback() const noexcept { return feedback_; }
  [[nodiscard]] bool last_feedback_positive() const noexcept { return feedback_positive_; }

private:
  void build_steps_for_lesson(FoundationLessonId id);
  void evaluate_pending_legato_on_release(MidiPitch released_midi, double release_ms);

  FoundationLessonId lesson_id_{FoundationLessonId::PostureAndMap};
  std::vector<FoundationLessonMeta> catalog_{};
  double bpm_{72.0};
  std::vector<FoundationStep> steps_{};
  std::size_t step_idx_{0};
  bool damper_down_{false};

  FoundationTouchMetrics metrics_{};
  std::vector<TouchNoteRecord> touch_notes_{};
  std::vector<PedalTracePoint> pedal_trace_{};
  std::string feedback_{};
  bool feedback_positive_{true};

  // Legato / Staccato / Rhythm / Pedal timing state
  std::optional<MidiPitch> prev_legato_midi_{};
  std::optional<MidiPitch> pending_overlap_release_midi_{};
  std::optional<MidiPitch> pending_staccato_midi_{};
  bool pending_staccato_from_hardware_{true};
  double prev_legato_release_ms_{-1.0};
  bool prev_legato_still_held_{false};
  double pending_overlap_next_onset_ms_{-1.0};

  double rhythm_anchor_ms_{-1.0};
  double last_chord_onset_ms_{-1.0};
  double last_pedal_up_ms_{-1.0};
  bool pedal_was_down_before_chord_{false};
  bool chord_lift_clean_{true};
  bool awaiting_syncopated_pedal_down_{false};
};

} // namespace selfano::core
