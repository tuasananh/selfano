#pragma once

#include "core/lesson_engine.hpp"
#include "core/pitch.hpp"

#include <cstddef>
#include <cstdint>
#include <expected>
#include <filesystem>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace selfano::core {

struct RecordedMidiEvent {
  double offset_ms{0.0};
  std::uint8_t note{60};
  std::uint8_t velocity{0};
  bool is_note_on{false};
  bool is_damper_pedal{false};

  bool operator==(const RecordedMidiEvent&) const = default;
};

struct RecordedTake {
  std::string lesson_id{};
  std::int64_t recorded_epoch_day{0};
  double bpm{80.0};
  double duration_ms{0.0};
  std::vector<RecordedMidiEvent> events{};

  bool operator==(const RecordedTake&) const = default;
};

class TakeRecorder {
public:
  void start_recording(std::string lesson_id, double bpm, double now_ms);
  void record_note_on(std::uint8_t note, std::uint8_t velocity, double now_ms);
  void record_note_off(std::uint8_t note, double now_ms);
  void record_damper_pedal(bool down, double now_ms);

  [[nodiscard]] RecordedTake stop_recording(double now_ms, std::int64_t epoch_day,
                                            bool trim_leading_silence = true);
  void cancel() noexcept;

  [[nodiscard]] bool is_recording() const noexcept { return recording_; }
  [[nodiscard]] double elapsed_ms(double now_ms) const noexcept;
  [[nodiscard]] std::size_t recorded_note_count() const noexcept { return note_on_count_; }
  [[nodiscard]] std::string_view active_lesson_id() const noexcept { return lesson_id_; }

private:
  bool recording_{false};
  std::string lesson_id_{};
  double bpm_{80.0};
  double start_ms_{0.0};
  std::size_t note_on_count_{0};
  bool damper_down_{false};
  std::vector<RecordedMidiEvent> events_{};
};

[[nodiscard]] std::vector<LessonPlaybackNote> build_playback_notes(const RecordedTake& take);

[[nodiscard]] std::vector<MidiPitch> active_replay_midi_notes(const RecordedTake& take,
                                                              double replay_elapsed_ms);

[[nodiscard]] std::vector<MidiPitch>
active_replay_midi_notes(std::span<const LessonPlaybackNote> prebuilt_notes,
                         double replay_elapsed_ms);

[[nodiscard]] std::string sanitize_take_filename(std::string_view lesson_id);

[[nodiscard]] std::string take_to_json_string(const RecordedTake& take);
[[nodiscard]] std::expected<RecordedTake, std::string>
take_from_json_string(std::string_view json_text);

[[nodiscard]] std::expected<void, std::string> save_take_file(const std::filesystem::path& path,
                                                              const RecordedTake& take);
[[nodiscard]] std::expected<RecordedTake, std::string>
load_take_file(const std::filesystem::path& path);

} // namespace selfano::core
