#pragma once

#include "core/autopilot.hpp"
#include "core/companion_matcher.hpp"
#include "core/ear_trainer.hpp"
#include "core/etude_engine.hpp"
#include "core/flashcard_engine.hpp"
#include "core/lesson_engine.hpp"
#include "core/srs_deck.hpp"
#include "core/warmup_engine.hpp"
#include "core/weekly_key.hpp"

#include <cstdint>
#include <expected>
#include <filesystem>
#include <map>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace selfano::core {

inline constexpr int kProfileSchemaVersion = 2;

struct OnboardingState {
  bool completed{false};
  bool is_beginner_path{false};
  int reading_level{1}; // 1..5
  int harmony_level{1}; // 1..3
  std::vector<std::string> pinned_refresher_ids{};

  bool operator==(const OnboardingState&) const = default;
};

struct JourneyProgress {
  std::vector<int> mastered_key_indices{}; // 0..23
  int reading_streak_for_promotion{0};
  std::uint32_t step4_rotation_counter{0};
  std::vector<std::string> seen_technique_checkpoints{};

  bool operator==(const JourneyProgress&) const = default;
};

struct UserPreferences {
  double default_bpm{72.0};
  double chord_window_ms{100.0};
  std::string preferred_midi_in{};
  std::string preferred_midi_out{};
  EtudeHandMode hand_mode{EtudeHandMode::EasyHandsTogether};
  MinorScaleMode minor_scale_mode{MinorScaleMode::Harmonic};
  bool metronome_enabled{true};
  bool companion_chime_enabled{true};
  double companion_dwell_ms{500.0};
  bool light_paper_staff{true};
  bool dark_ui_theme{false};
  double ui_zoom{1.0};
  bool piano_remote_enabled{true};
  bool show_piano_remote_hints{false};
  bool my_pieces_studio_tools{false};
  int daily_budget_minutes{30};
  int weekly_goal_days{4};
  bool lesson_show_fingerings{true};
  bool lesson_show_harmony{true};
  WarmUpCircuitPreset warmup_circuit{WarmUpCircuitPreset::Foundation};
  bool warmup_show_fingerings{true};
  FlashcardLevel flashcard_level{FlashcardLevel::Foundation};
  EtudeDifficultyLevel etude_level{EtudeDifficultyLevel::Level1Foundations};
  EtudeSourceMode etude_source_mode{EtudeSourceMode::Procedural};
  AutopilotDurationPreset autopilot_duration{AutopilotDurationPreset::Standard30};

  bool operator==(const UserPreferences&) const = default;
};

struct NextSessionBookmark {
  std::string lesson_id{};
  std::optional<std::size_t> phrase_index{};
  std::optional<std::pair<std::size_t, std::size_t>> custom_bar_range{};
  LessonHandMode hand_mode{LessonHandMode::RightHand};
  LessonPracticeMode practice_mode{LessonPracticeMode::WaitForNote};
  double target_bpm{0.0};
  std::string summary_label{};

  bool operator==(const NextSessionBookmark&) const = default;
};

struct PracticeHistoryEntry {
  std::int64_t epoch_day{0};
  std::string date_iso{};
  int duration_sec{0};
  std::string key_name{};
  double flashcard_accuracy{0.0};
  double flashcard_avg_rt_ms{0.0};
  double etude_accuracy{0.0};
  std::uint32_t lesson_runs_completed{0};
  std::uint32_t lesson_revisions_completed{0};
  std::string active_lesson_title{};
  std::uint32_t companion_reps{0};
  std::uint32_t srs_cards_reviewed{0};
  std::uint32_t ear_melodies_solved{0};
  std::string session_kind{"guided"};
  std::string active_lesson_id{};

  bool operator==(const PracticeHistoryEntry&) const = default;
};

struct WeeklyRhythmSummary {
  int days_practiced_this_week{0};
  int weekly_goal_days{4};
  int total_sessions{0};
  int days_since_last_session{-1};

  bool operator==(const WeeklyRhythmSummary&) const = default;
};

struct PracticeRitual {
  std::string cue_text{};
  int target_minutes{10};
  bool dismissed_prompt{false};

  bool operator==(const PracticeRitual&) const = default;
};

struct SessionGainsSummary {
  std::string lesson_id{};
  std::string lesson_title{};
  int focused_minutes{0};
  std::vector<BarMasteryLevel> bars_before{};
  std::vector<BarMasteryLevel> bars_after{};
  int bars_upgraded{0};
  double bpm_delta{0.0};
  std::string musicality_highlight{};
  std::optional<std::size_t> encore_phrase_index{};
  NextSessionBookmark suggested_next_bookmark{};

  bool operator==(const SessionGainsSummary&) const = default;
};

struct UserProfile {
  int schema_version{kProfileSchemaVersion};
  OnboardingState onboarding{};
  JourneyProgress journey{};
  WeeklyKeyState weekly_key{};
  std::map<std::string, ShapeTelemetry> flashcard_telemetry{};
  std::map<std::string, double> warmup_key_bpm{};
  EarTrainerProgress ear_progress{};
  std::string active_lesson_id{"t1_01"};
  std::optional<NextSessionBookmark> next_session_bookmark{};
  PracticeRitual practice_ritual{};
  std::map<std::string, LessonProgress> lesson_progress{};
  std::vector<std::string> imported_lesson_ids{};
  std::vector<TroubleSpotCard> trouble_spot_queue{};
  std::vector<RepertoirePhrase> repertoire_phrases{};
  std::vector<SrsCard> srs_cards{};
  std::vector<PracticeHistoryEntry> practice_history{};
  UserPreferences preferences{};

  bool operator==(const UserProfile&) const = default;
};

[[nodiscard]] UserProfile make_default_profile(std::int64_t today_epoch_day);
[[nodiscard]] std::string format_epoch_day_iso(std::int64_t epoch_day);
[[nodiscard]] int compute_practice_streak_days(std::span<const PracticeHistoryEntry> history,
                                               std::int64_t today_epoch_day) noexcept;
[[nodiscard]] WeeklyRhythmSummary
compute_weekly_rhythm(std::span<const PracticeHistoryEntry> history, std::int64_t today_epoch_day,
                      int weekly_goal_days = 4) noexcept;
void record_practice_activity(UserProfile& profile, const PracticeHistoryEntry& entry);

[[nodiscard]] bool should_offer_practice_ritual(const UserProfile& profile) noexcept;
[[nodiscard]] bool is_fresh_start_return(const UserProfile& profile,
                                         std::int64_t today_epoch_day) noexcept;
[[nodiscard]] NextSessionBookmark suggest_next_session_bookmark(const LessonScore& score,
                                                                const LessonProgress& progress,
                                                                const LessonConfig& last_cfg);
[[nodiscard]] SessionGainsSummary
compute_session_gains(const LessonScore& score, const LessonProgress& before,
                      const LessonProgress& after, const LessonConfig& last_cfg, int focused_sec,
                      std::string_view musicality_highlight = {});

[[nodiscard]] std::string to_json_string(const UserProfile& profile);
[[nodiscard]] std::expected<UserProfile, std::string> from_json_string(std::string_view json_text);

[[nodiscard]] std::expected<UserProfile, std::string>
load_profile_file(const std::filesystem::path& path);
[[nodiscard]] std::expected<void, std::string> save_profile_file(const std::filesystem::path& path,
                                                                 const UserProfile& profile);
[[nodiscard]] std::expected<std::filesystem::path, std::string>
backup_profile_file(const std::filesystem::path& path);

} // namespace selfano::core
