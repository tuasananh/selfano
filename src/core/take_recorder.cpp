#include "core/take_recorder.hpp"

#include "core/lesson_engine.hpp"
#include "core/pitch.hpp"

#include <algorithm>
#include <array>
#include <cctype>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <exception>
#include <expected>
#include <filesystem>
#include <format>
#include <fstream>
#include <ios>
#include <nlohmann/json.hpp>
#include <optional>
#include <span>
#include <sstream>
#include <string>
#include <string_view>
#include <system_error>
#include <utility>
#include <vector>

namespace selfano::core {

namespace {

using nlohmann::json;

constexpr double kMinPlaybackDurationMs = 40.0;
constexpr std::size_t kMaxTakeEvents = 25000U;

struct OpenNote {
  double start_ms{0.0};
  std::uint8_t velocity{80};
};

} // namespace

void TakeRecorder::start_recording(std::string lesson_id, double bpm, double now_ms) {
  recording_ = true;
  lesson_id_ = std::move(lesson_id);
  bpm_ = std::clamp(bpm, 30.0, 260.0);
  start_ms_ = std::isfinite(now_ms) ? now_ms : 0.0;
  note_on_count_ = 0U;
  damper_down_ = false;
  events_.clear();
}

void TakeRecorder::record_note_on(std::uint8_t note, std::uint8_t velocity, double now_ms) {
  if (!recording_ || note > 127U) {
    return;
  }
  if (velocity == 0U) {
    record_note_off(note, now_ms);
    return;
  }
  if (events_.size() >= kMaxTakeEvents) {
    return;
  }
  const double offset = std::max(0.0, (std::isfinite(now_ms) ? now_ms : start_ms_) - start_ms_);
  events_.push_back(RecordedMidiEvent{
      .offset_ms = offset,
      .note = note,
      .velocity = velocity,
      .is_note_on = true,
      .is_damper_pedal = false,
  });
  ++note_on_count_;
}

void TakeRecorder::record_note_off(std::uint8_t note, double now_ms) {
  if (!recording_ || note > 127U || events_.size() >= kMaxTakeEvents) {
    return;
  }
  const double offset = std::max(0.0, (std::isfinite(now_ms) ? now_ms : start_ms_) - start_ms_);
  events_.push_back(RecordedMidiEvent{
      .offset_ms = offset,
      .note = note,
      .velocity = 0U,
      .is_note_on = false,
      .is_damper_pedal = false,
  });
}

void TakeRecorder::record_damper_pedal(bool down, double now_ms) {
  if (!recording_ || events_.size() >= kMaxTakeEvents) {
    return;
  }
  if (down == damper_down_) {
    return;
  }
  damper_down_ = down;
  const double offset = std::max(0.0, (std::isfinite(now_ms) ? now_ms : start_ms_) - start_ms_);
  events_.push_back(RecordedMidiEvent{
      .offset_ms = offset,
      .note = 64U,
      .velocity = down ? std::uint8_t{127U} : std::uint8_t{0U},
      .is_note_on = down,
      .is_damper_pedal = true,
  });
}

RecordedTake TakeRecorder::stop_recording(double now_ms, std::int64_t epoch_day,
                                          bool trim_leading_silence) {
  RecordedTake take{};
  take.lesson_id = lesson_id_;
  take.recorded_epoch_day = epoch_day;
  take.bpm = bpm_;

  if (!recording_) {
    return take;
  }
  recording_ = false;

  // Ensure chronological order before closing hanging notes or trimming leading silence.
  std::stable_sort(events_.begin(), events_.end(),
                   [](const RecordedMidiEvent& a, const RecordedMidiEvent& b) {
                     return a.offset_ms < b.offset_ms;
                   });

  double end_offset = std::max(0.0, (std::isfinite(now_ms) ? now_ms : start_ms_) - start_ms_);
  for (const auto& ev : events_) {
    end_offset = std::max(end_offset, ev.offset_ms);
  }

  // Track hanging notes and pedal state so we close them cleanly at end_offset.
  std::array<bool, 128> key_down{};
  bool pedal_active = false;
  for (const auto& ev : events_) {
    if (ev.is_damper_pedal) {
      pedal_active = ev.is_note_on;
    } else if (ev.note < 128U) {
      key_down[ev.note] = ev.is_note_on;
    }
  }
  for (std::size_t n = 0U; n < 128U; ++n) {
    if (key_down[n]) {
      events_.push_back(RecordedMidiEvent{
          .offset_ms = end_offset,
          .note = static_cast<std::uint8_t>(n),
          .velocity = 0U,
          .is_note_on = false,
          .is_damper_pedal = false,
      });
    }
  }
  if (pedal_active) {
    events_.push_back(RecordedMidiEvent{
        .offset_ms = end_offset,
        .note = 64U,
        .velocity = 0U,
        .is_note_on = false,
        .is_damper_pedal = true,
    });
  }

  // Optionally trim leading silence up to the first NoteOn.
  if (trim_leading_silence) {
    std::optional<double> first_note_ms;
    for (const auto& ev : events_) {
      if (!ev.is_damper_pedal && ev.is_note_on) {
        first_note_ms = ev.offset_ms;
        break;
      }
    }
    if (first_note_ms.has_value() && *first_note_ms > 0.0) {
      const double shift = *first_note_ms;
      bool pre_pedal = false;
      std::vector<RecordedMidiEvent> trimmed;
      trimmed.reserve(events_.size());
      for (const auto& ev : events_) {
        if (ev.offset_ms < shift) {
          if (ev.is_damper_pedal) {
            pre_pedal = ev.is_note_on;
          }
          continue;
        }
        if (pre_pedal) {
          trimmed.push_back(RecordedMidiEvent{
              .offset_ms = 0.0,
              .note = 64U,
              .velocity = 127U,
              .is_note_on = true,
              .is_damper_pedal = true,
          });
          pre_pedal = false;
        }
        RecordedMidiEvent shifted = ev;
        shifted.offset_ms = std::max(0.0, ev.offset_ms - shift);
        trimmed.push_back(shifted);
      }
      events_ = std::move(trimmed);
      end_offset = std::max(0.0, end_offset - shift);
    }
  }

  take.duration_ms = end_offset;
  take.events = std::move(events_);
  events_.clear();
  note_on_count_ = 0U;
  damper_down_ = false;
  return take;
}

void TakeRecorder::cancel() noexcept {
  recording_ = false;
  events_.clear();
  note_on_count_ = 0U;
  damper_down_ = false;
}

double TakeRecorder::elapsed_ms(double now_ms) const noexcept {
  if (!recording_ || !std::isfinite(now_ms)) {
    return 0.0;
  }
  return std::max(0.0, now_ms - start_ms_);
}

std::vector<LessonPlaybackNote> build_playback_notes(const RecordedTake& take) {
  std::vector<LessonPlaybackNote> out;
  if (take.events.empty()) {
    return out;
  }

  // Stable sort a copy by offset_ms so slightly out-of-order inputs remain deterministic.
  std::vector<RecordedMidiEvent> sorted = take.events;
  std::stable_sort(sorted.begin(), sorted.end(),
                   [](const RecordedMidiEvent& a, const RecordedMidiEvent& b) {
                     return a.offset_ms < b.offset_ms;
                   });

  std::array<std::optional<OpenNote>, 128> key_down{};
  std::array<std::optional<OpenNote>, 128> pedal_sustained{};
  bool pedal_down = false;

  const auto emit_note = [&](std::size_t pitch, const OpenNote& open, double end_ms) {
    const double dur = std::max(kMinPlaybackDurationMs, end_ms - open.start_ms);
    out.push_back(LessonPlaybackNote{
        .midi = static_cast<MidiPitch>(pitch),
        .velocity = open.velocity,
        .start_ms = open.start_ms,
        .duration_ms = dur,
        .channel = 0U,
    });
  };

  for (const auto& ev : sorted) {
    if (ev.is_damper_pedal) {
      const bool now_down = ev.is_note_on;
      if (pedal_down && !now_down) {
        for (std::size_t n = 0U; n < 128U; ++n) {
          if (pedal_sustained[n].has_value()) {
            emit_note(n, *pedal_sustained[n], ev.offset_ms);
            pedal_sustained[n].reset();
          }
        }
      }
      pedal_down = now_down;
      continue;
    }

    if (ev.note >= 128U) {
      continue;
    }
    const std::size_t idx = ev.note;
    if (ev.is_note_on && ev.velocity > 0U) {
      if (key_down[idx].has_value()) {
        emit_note(idx, *key_down[idx], ev.offset_ms);
        key_down[idx].reset();
      }
      if (pedal_sustained[idx].has_value()) {
        emit_note(idx, *pedal_sustained[idx], ev.offset_ms);
        pedal_sustained[idx].reset();
      }
      key_down[idx] = OpenNote{.start_ms = std::max(0.0, ev.offset_ms), .velocity = ev.velocity};
    } else {
      if (key_down[idx].has_value()) {
        if (pedal_down) {
          pedal_sustained[idx] = *key_down[idx];
        } else {
          emit_note(idx, *key_down[idx], ev.offset_ms);
        }
        key_down[idx].reset();
      }
    }
  }

  double tail_ms = std::max(take.duration_ms, sorted.back().offset_ms);
  for (std::size_t n = 0U; n < 128U; ++n) {
    if (key_down[n].has_value()) {
      emit_note(n, *key_down[n], tail_ms);
    }
    if (pedal_sustained[n].has_value()) {
      emit_note(n, *pedal_sustained[n], tail_ms);
    }
  }

  std::sort(out.begin(), out.end(), [](const LessonPlaybackNote& a, const LessonPlaybackNote& b) {
    if (a.start_ms != b.start_ms) {
      return a.start_ms < b.start_ms;
    }
    return a.midi < b.midi;
  });
  return out;
}

std::vector<MidiPitch> active_replay_midi_notes(std::span<const LessonPlaybackNote> prebuilt_notes,
                                                double replay_elapsed_ms) {
  std::vector<MidiPitch> active;
  if (!std::isfinite(replay_elapsed_ms) || replay_elapsed_ms < 0.0 || prebuilt_notes.empty()) {
    return active;
  }
  for (const auto& n : prebuilt_notes) {
    if (n.start_ms > replay_elapsed_ms) {
      break;
    }
    if (replay_elapsed_ms < n.start_ms + n.duration_ms) {
      active.push_back(n.midi);
    }
  }
  std::sort(active.begin(), active.end());
  active.erase(std::unique(active.begin(), active.end()), active.end());
  return active;
}

std::vector<MidiPitch> active_replay_midi_notes(const RecordedTake& take,
                                                double replay_elapsed_ms) {
  if (!std::isfinite(replay_elapsed_ms) || replay_elapsed_ms < 0.0 || take.events.empty()) {
    return {};
  }
  const auto notes = build_playback_notes(take);
  return active_replay_midi_notes(std::span<const LessonPlaybackNote>(notes), replay_elapsed_ms);
}

std::string sanitize_take_filename(std::string_view lesson_id) {
  std::string out;
  out.reserve(lesson_id.size() + 5U);
  for (const char ch : lesson_id) {
    const auto uch = static_cast<unsigned char>(ch);
    if (std::isalnum(uch) != 0 || ch == '_' || ch == '-') {
      out.push_back(ch);
    } else {
      out.push_back('_');
    }
  }
  if (out.empty()) {
    out = "take";
  }
  out += ".json";
  return out;
}

std::string take_to_json_string(const RecordedTake& take) {
  json ev_arr = json::array();
  for (const auto& ev : take.events) {
    ev_arr.push_back({
        {"t", ev.offset_ms},
        {"n", ev.note},
        {"v", ev.velocity},
        {"on", ev.is_note_on},
        {"p", ev.is_damper_pedal},
    });
  }
  json root = {
      {"version", 1},
      {"lesson_id", take.lesson_id},
      {"recorded_epoch_day", take.recorded_epoch_day},
      {"bpm", take.bpm},
      {"duration_ms", take.duration_ms},
      {"events", std::move(ev_arr)},
  };
  return root.dump();
}

std::expected<RecordedTake, std::string> take_from_json_string(std::string_view json_text) {
  json root;
  try {
    root = json::parse(json_text);
  } catch (const std::exception& ex) {
    return std::unexpected(std::format("Invalid take JSON: {}", ex.what()));
  }
  if (!root.is_object()) {
    return std::unexpected("Take JSON root must be an object");
  }
  RecordedTake take{};
  if (root.contains("lesson_id") && root.at("lesson_id").is_string()) {
    take.lesson_id = root.at("lesson_id").get<std::string>();
  }
  if (root.contains("recorded_epoch_day") && root.at("recorded_epoch_day").is_number_integer()) {
    take.recorded_epoch_day = root.at("recorded_epoch_day").get<std::int64_t>();
  }
  if (root.contains("bpm") && root.at("bpm").is_number()) {
    take.bpm = std::clamp(root.at("bpm").get<double>(), 30.0, 260.0);
  }
  if (root.contains("duration_ms") && root.at("duration_ms").is_number()) {
    take.duration_ms = std::max(0.0, root.at("duration_ms").get<double>());
  }
  if (root.contains("events")) {
    const auto& arr = root.at("events");
    if (!arr.is_array()) {
      return std::unexpected("Take 'events' must be an array");
    }
    take.events.reserve(std::min(arr.size(), kMaxTakeEvents));
    for (const auto& item : arr) {
      if (!item.is_object() || take.events.size() >= kMaxTakeEvents) {
        continue;
      }
      RecordedMidiEvent ev{};
      if (item.contains("t") && item.at("t").is_number()) {
        ev.offset_ms = std::max(0.0, item.at("t").get<double>());
      }
      if (item.contains("n") && item.at("n").is_number_integer()) {
        ev.note = static_cast<std::uint8_t>(std::clamp(item.at("n").get<int>(), 0, 127));
      }
      if (item.contains("v") && item.at("v").is_number_integer()) {
        ev.velocity = static_cast<std::uint8_t>(std::clamp(item.at("v").get<int>(), 0, 127));
      }
      if (item.contains("on") && item.at("on").is_boolean()) {
        ev.is_note_on = item.at("on").get<bool>();
      }
      if (item.contains("p") && item.at("p").is_boolean()) {
        ev.is_damper_pedal = item.at("p").get<bool>();
      }
      take.events.push_back(ev);
    }
  }
  return take;
}

std::expected<void, std::string> save_take_file(const std::filesystem::path& path,
                                                const RecordedTake& take) {
  std::error_code ec;
  if (path.has_parent_path()) {
    std::filesystem::create_directories(path.parent_path(), ec);
    if (ec) {
      return std::unexpected(std::format("Failed to create takes directory '{}': {}",
                                         path.parent_path().string(), ec.message()));
    }
  }
  const std::filesystem::path tmp_path = path.string() + ".tmp";
  {
    std::ofstream out(tmp_path, std::ios::binary | std::ios::trunc);
    if (!out.is_open()) {
      return std::unexpected(std::format("Failed to open '{}' for writing", tmp_path.string()));
    }
    const std::string payload = take_to_json_string(take);
    out.write(payload.data(), static_cast<std::streamsize>(payload.size()));
    out.flush();
    if (!out.good()) {
      return std::unexpected(std::format("Failed while writing '{}'", tmp_path.string()));
    }
  }
  std::filesystem::rename(tmp_path, path, ec);
  if (ec) {
    std::filesystem::remove(tmp_path, ec);
    return std::unexpected(
        std::format("Failed to finalize take '{}': {}", path.string(), ec.message()));
  }
  return {};
}

std::expected<RecordedTake, std::string> load_take_file(const std::filesystem::path& path) {
  std::ifstream in(path, std::ios::binary);
  if (!in.is_open()) {
    return std::unexpected(std::format("Take file not found: {}", path.string()));
  }
  std::ostringstream ss;
  ss << in.rdbuf();
  return take_from_json_string(ss.str());
}

} // namespace selfano::core
