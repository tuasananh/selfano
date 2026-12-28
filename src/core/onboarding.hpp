#pragma once

#include "core/lesson_library.hpp"
#include "core/pitch.hpp"
#include "core/profile_store.hpp"

#include <array>
#include <cstddef>
#include <cstdint>
#include <span>
#include <string>
#include <vector>

namespace selfano::core {

enum class OnboardingScreen : std::uint8_t {
  MeetYourPiano = 0,
  StartingPoint = 1,
  BenchCheckIn = 2,
  PlanReady = 3,
};

enum class OnboardingPath : std::uint8_t {
  Undecided = 0,
  BrandNew = 1,
  PlayedBefore = 2,
  ManualPick = 3,
};

enum class CheckInStage : std::uint8_t {
  ReadingSpeed = 0,
  PlayingFeel = 1,
  BasicChords = 2,
  BasicsChecklist = 3,
};

struct OnboardingReadingPrompt {
  std::string label{};
  std::vector<MidiPitch> expected_midi{};
  bool bass_clef{false};
};

struct OnboardingSnippetStep {
  std::string label{};
  std::vector<MidiPitch> expected_midi{};
  bool bass_clef{false};
};

struct OnboardingChordPrompt {
  std::string symbol{};
  std::string hint{};
  std::vector<int> required_pcs{};
  std::vector<int> optional_pcs{};
};

struct BasicsRefresherOption {
  std::string id{};
  std::string label{};
};

struct OnboardingHandshakeState {
  bool midi_key_seen{false};
  bool audio_confirmed{false};
  bool pedal_seen{false};
  bool using_virtual_fallback{false};
  MidiPitch last_midi_note{0};
};

struct PlacementSnapshot {
  int reading_level{1}; // 1..5
  int course_tier{1};   // 0 (Unit 0) .. 10
  int harmony_level{1}; // 1..3
  int daily_budget_minutes{30};
  double reading_accuracy{0.0};
  double reading_median_rt_ms{0.0};
  int chords_correct{0};
  std::string rationale{};
  std::string starting_lesson_id{"t1_01"};
};

class OnboardingEngine {
public:
  OnboardingEngine();

  void reset();
  void jump_to_screen(OnboardingScreen screen, double now_ms = 0.0);

  // Screen 1: Meet Your Piano
  void on_midi_note(MidiPitch midi, bool from_hardware) noexcept;
  void on_sustain_pedal(bool down) noexcept;
  void confirm_audio_heard() noexcept;
  void choose_virtual_fallback() noexcept;
  void advance_from_handshake() noexcept;

  // Screen 2: Starting Point
  void choose_brand_new();
  void choose_played_before(double now_ms);
  void choose_manual_skip();

  // Screen 3: 2-Minute Bench Check-In
  // Returns true if the played notes matched the current prompt/step.
  bool submit_reading_notes(std::span<const MidiPitch> notes, double now_ms);
  void skip_reading_prompt(double now_ms);

  bool submit_snippet_notes(std::span<const MidiPitch> notes);
  void mark_snippet_feels_hard();

  bool submit_chord_notes(std::span<const MidiPitch> notes);
  void skip_chord_prompt();

  void toggle_refresher(std::size_t index) noexcept;
  void finish_checklist();
  void skip_whole_checkin();

  // Screen 4: Editable Starting Snapshot
  void set_daily_budget(int minutes) noexcept;
  void nudge_reading_level(int delta);
  void nudge_course_tier(int delta);
  void apply_to_profile(UserProfile& profile, const LessonLibrary* library = nullptr) const;

  // Read-only accessors
  [[nodiscard]] OnboardingScreen screen() const noexcept { return screen_; }
  [[nodiscard]] OnboardingPath path() const noexcept { return path_; }
  [[nodiscard]] CheckInStage checkin_stage() const noexcept { return checkin_stage_; }
  [[nodiscard]] const OnboardingHandshakeState& handshake() const noexcept { return handshake_; }
  [[nodiscard]] const PlacementSnapshot& snapshot() const noexcept { return snapshot_; }

  [[nodiscard]] std::size_t reading_prompt_index() const noexcept { return reading_idx_; }
  [[nodiscard]] std::size_t reading_prompt_count() const noexcept {
    return reading_prompts_.size();
  }
  [[nodiscard]] const OnboardingReadingPrompt& current_reading_prompt() const noexcept;

  [[nodiscard]] int active_snippet_index() const noexcept {
    return snippet_idx_;
  } // 0 = A, 1 = B, 2 = C
  [[nodiscard]] std::size_t snippet_step_index() const noexcept { return snippet_step_idx_; }
  [[nodiscard]] const std::vector<OnboardingSnippetStep>& current_snippet() const noexcept;

  [[nodiscard]] std::size_t chord_prompt_index() const noexcept { return chord_idx_; }
  [[nodiscard]] std::size_t chord_prompt_count() const noexcept { return chord_prompts_.size(); }
  [[nodiscard]] const OnboardingChordPrompt& current_chord_prompt() const noexcept;

  [[nodiscard]] const std::array<BasicsRefresherOption, 6>& refresher_options() const noexcept {
    return refresher_options_;
  }
  [[nodiscard]] const std::array<bool, 6>& selected_refreshers() const noexcept {
    return selected_refreshers_;
  }

  [[nodiscard]] std::size_t expected_chord_cardinality() const noexcept;

private:
  void finish_reading_check();
  void finish_current_snippet();
  void finish_chords_check();
  void rebuild_snapshot_text();
  [[nodiscard]] static std::string default_lesson_id_for_tier(int tier);

  OnboardingScreen screen_{OnboardingScreen::MeetYourPiano};
  OnboardingPath path_{OnboardingPath::Undecided};
  CheckInStage checkin_stage_{CheckInStage::ReadingSpeed};
  OnboardingHandshakeState handshake_{};
  PlacementSnapshot snapshot_{};

  std::vector<OnboardingReadingPrompt> reading_prompts_{};
  std::size_t reading_idx_{0};
  double prompt_start_ms_{0.0};
  int reading_hits_{0};
  std::vector<double> reading_rts_ms_{};

  std::vector<OnboardingSnippetStep> snippet_a_{};
  std::vector<OnboardingSnippetStep> snippet_b_{};
  std::vector<OnboardingSnippetStep> snippet_c_{};
  int snippet_idx_{0};
  std::size_t snippet_step_idx_{0};
  int snippet_hits_{0};
  int snippet_misses_{0};

  std::vector<OnboardingChordPrompt> chord_prompts_{};
  std::size_t chord_idx_{0};
  int chord_hits_{0};

  std::array<BasicsRefresherOption, 6> refresher_options_{};
  std::array<bool, 6> selected_refreshers_{false, false, false, false, false, false};
};

} // namespace selfano::core
