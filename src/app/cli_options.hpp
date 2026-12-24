#pragma once

#include "core/autopilot.hpp"
#include "core/ear_trainer.hpp"
#include "core/etude_engine.hpp"
#include "core/flashcard_engine.hpp"
#include "core/lesson_engine.hpp"
#include "core/warmup_engine.hpp"

#include "ui/design_system.hpp"
#include "ui/staff_showcase.hpp"

#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <utility>
#include <vector>

namespace selfano::app {

enum class AppMode : std::uint8_t {
  Home = 0,
  Autopilot = 1,
  FreePractice = 2,
  CompanionTool = 3,
  MidiMonitor = 4,
  DevTools = 5,
  MyPieces = 6,
  Course = 7,
  Studio = 8,
  Onboarding = 9,
  Foundations = 10,
  RhythmTap = 11,
  HarmonyLab = 12,
};

enum class SmokeCoachMode : std::uint8_t { Clean = 0, Imperfect = 1, Virtual = 2 };

struct CliOptions {
  bool show_help{false};
  std::string parse_error{};
  int smoke_frames{0};
  std::string screenshot_path;
  std::vector<std::uint8_t> inject_notes;
  std::string profile_path;
  std::string lesson_id_override;
  std::string import_lesson_path;
  AppMode initial_mode{AppMode::Home};
  core::AutopilotStage initial_free_stage{core::AutopilotStage::Stage1WarmUp};
  int initial_dev_subtab{0};
  bool initial_studio_free_tools{false};
  bool initial_course_concert_list{false};
  bool force_studio_tools{false};
  bool simulate_today_step_done{false};
  bool explicit_tab_requested{false};
  bool force_onboarding{false};
  int onboarding_screen_override{0};          // 0..3
  std::optional<int> unit0_lesson_override{}; // 1..6
  bool simulate_take{false};
  bool simulate_self_check{false};
  std::string rhythm_preset_override{};
  std::string harmony_preset_override{};
  std::string technique_checkpoint_override{};
  bool preview_import_modal{false};
  bool open_score_guide{false};
  std::optional<ui::ShowcasePreset> showcase_preset;
  std::optional<ui::AppTheme> theme_override;
  bool open_keymap{false};
  bool force_key_hints{false};
  std::optional<bool> lesson_learn_tab;
  std::optional<std::uint8_t> open_chapter_guide_tier;
  std::optional<std::size_t> open_theory_popover_index;
  std::optional<core::LessonPracticeMode> lesson_mode_override;
  std::optional<core::LessonHandMode> lesson_hand_override;
  std::optional<core::PracticeTransform> practice_transform_override;
  std::optional<core::MemoryFadeLevel> memory_fade_override;
  std::string seed_srs_lesson_id{};
  bool start_lesson_demo{false};
  std::optional<std::pair<std::size_t, std::size_t>> bar_range_override;
  std::optional<SmokeCoachMode> simulate_coach;
  std::optional<int> window_width;
  std::optional<int> window_height;
  bool open_curriculum{false};
  bool open_lesson_settings{false};
  bool auto_ramp{false};
  bool focus_loop{false};
  bool seed_bar_mastery{false};
  bool simulate_closure{false};
  int simulate_lapse_days{0};
  bool seed_trouble_spot{false};
  std::string weekly_key_override{};
  std::optional<core::WarmUpCircuitPreset> warmup_circuit_override;
  std::optional<core::WarmUpExerciseKind> warmup_exercise_override;
  std::optional<core::FlashcardLevel> flashcard_level_override;
  std::optional<core::EtudeDifficultyLevel> etude_level_override;
  std::optional<core::EtudeSourceMode> etude_source_override;
  std::optional<core::EarDrillMode> ear_mode_override;
  std::optional<core::AutopilotDurationPreset> autopilot_preset_override;
};

[[nodiscard]] CliOptions parse_cli(int argc, char* argv[]);

} // namespace selfano::app
