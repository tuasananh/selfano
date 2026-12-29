#pragma once

#include "core/etude_engine.hpp"
#include "core/flashcard_engine.hpp"
#include "core/foundations_engine.hpp"
#include "core/key_signature.hpp"
#include "core/lesson_library.hpp"
#include "core/profile_store.hpp"
#include "core/weekly_key.hpp"

#include <array>
#include <cstddef>
#include <cstdint>
#include <span>
#include <string>

namespace selfano::core {

enum class DailyStepKind : std::uint8_t {
  ArriveAndUnlock = 0,
  SightReadingGym = 1,
  CourseLesson = 2,
  LockItIn = 3,
};

enum class Step1Focus : std::uint8_t {
  PinnedRefresher = 0,
  KeyWarmUp = 1,
};

enum class Step1MicroDrillKind : std::uint8_t {
  None = 0,
  RhythmTap = 1,
  HarmonyLab = 2,
};

enum class Step4Rotation : std::uint8_t {
  MemoryRecall = 0,
  EarAndHarmony = 1,
  MiniPerformance = 2,
};

struct DailyStep {
  DailyStepKind kind{DailyStepKind::ArriveAndUnlock};
  std::string title{};
  std::string subtitle{};
  std::string rationale{};
  int estimated_minutes{5};
  bool completed{false};

  Step1Focus step1_focus{Step1Focus::KeyWarmUp};
  Step1MicroDrillKind step1_micro_drill_kind{Step1MicroDrillKind::None};
  std::string micro_drill_id{};
  bool include_key_warmup_after_refresher{false};
  std::string target_lesson_id{};
  std::string due_technique_checkpoint_id{};
  std::size_t key_index{0};
  std::string key_name{};
  bool quick_one_octave_warmup{false};

  int reading_level{1};
  int flashcard_goal{8};
  int etude_passage_goal{2};

  int lesson_milestone_goal{2};
  bool has_due_trouble_spot{false};
  std::size_t trouble_spot_index{0};

  Step4Rotation step4_rotation{Step4Rotation::EarAndHarmony};
  int lock_in_goal{3};
  std::string linked_srs_card_id{};

  bool operator==(const DailyStep&) const = default;
};

struct DailyPlan {
  int budget_minutes{30};
  std::array<DailyStep, 4> steps{};
  std::size_t next_incomplete_index{0};
  bool all_completed{false};

  bool operator==(const DailyPlan&) const = default;
};

[[nodiscard]] int normalize_daily_budget_minutes(int minutes) noexcept;

[[nodiscard]] DailyPlan build_daily_plan(const UserProfile& profile, const LessonLibrary& library,
                                         std::int64_t today_epoch_day,
                                         std::array<bool, 4> completed_steps = {false, false, false,
                                                                                false},
                                         std::span<const FoundationLessonMeta> unit0_catalog = {});

[[nodiscard]] bool register_mastered_key(UserProfile& profile, std::size_t key_index);

// Returns true when 3 consecutive clean Steady-Pulse sessions have been reached and
// reading_level < 5. Wait-for-Note sessions (used_steady_pulse == false) neither increment nor
// reset an existing Steady-Pulse promotion streak.
[[nodiscard]] bool record_sight_reading_session(UserProfile& profile, double accuracy,
                                                double avg_rt_ms, bool used_steady_pulse = true,
                                                bool check_flashcard_rt = true) noexcept;

[[nodiscard]] bool promote_reading_level(UserProfile& profile) noexcept;
void defer_reading_level_promotion(UserProfile& profile) noexcept;
void advance_step4_rotation(UserProfile& profile) noexcept;

[[nodiscard]] EtudeDifficultyLevel etude_level_for_reading_level(int reading_level) noexcept;
[[nodiscard]] EtudeConfig
recommended_etude_config_for_reading_level(int reading_level, KeySignature key,
                                           MinorScaleMode minor_mode,
                                           bool is_unit0_or_beginner = false) noexcept;
[[nodiscard]] FlashcardLevel flashcard_level_for_reading_level(int reading_level) noexcept;

} // namespace selfano::core
