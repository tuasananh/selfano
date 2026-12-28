#pragma once

#include "core/key_signature.hpp"
#include "core/lesson_engine.hpp"
#include "core/pitch.hpp"

#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace selfano::core {

struct HarmonyPromptStep {
  std::string roman{};
  std::string chord_name{};
  std::string plain_hint{};
  std::vector<int> required_pitch_classes{};
  std::vector<int> optional_pitch_classes{};
  std::optional<int> required_bass_pc{};
  std::vector<MidiPitch> example_voicing{};

  bool operator==(const HarmonyPromptStep&) const = default;
};

struct HarmonyChallengePreset {
  std::string id{};
  std::string title{};
  std::string subtitle{};
  std::uint8_t min_tier{1};
  KeySignature key{};
  std::vector<HarmonyPromptStep> steps{};
};

struct HarmonyEvalResult {
  bool matched{false};
  bool bass_mismatch{false};
  bool preset_completed{false};
  std::string feedback{};
};

[[nodiscard]] const std::vector<HarmonyChallengePreset>& harmony_challenge_presets();
[[nodiscard]] std::size_t recommended_harmony_preset_for_tier(std::uint8_t tier) noexcept;

class HarmonyChallengeEngine {
public:
  HarmonyChallengeEngine();

  void select_preset(std::size_t index);
  void select_preset_by_id(std::string_view id);
  void set_target_key(KeySignature target_key);
  void clear_target_key();
  void reset();

  [[nodiscard]] HarmonyEvalResult submit_chord(std::span<const MidiPitch> played_midi);
  [[nodiscard]] std::vector<LessonPlaybackNote> build_example_playback() const;

  [[nodiscard]] const HarmonyChallengePreset& preset() const noexcept;
  [[nodiscard]] std::size_t preset_index() const noexcept { return preset_index_; }
  [[nodiscard]] bool is_transposed() const noexcept { return target_key_.has_value(); }
  [[nodiscard]] std::size_t current_step_index() const noexcept { return step_index_; }
  [[nodiscard]] const HarmonyPromptStep& current_step() const noexcept;
  [[nodiscard]] bool is_complete() const noexcept { return completed_; }
  [[nodiscard]] std::string_view last_feedback() const noexcept { return last_feedback_; }

private:
  void rebuild_active_preset();

  std::size_t preset_index_{0};
  std::optional<KeySignature> target_key_{};
  HarmonyChallengePreset active_preset_{};
  std::size_t step_index_{0};
  bool completed_{false};
  std::string last_feedback_{"Play the highlighted chord on your keyboard"};
};

} // namespace selfano::core
