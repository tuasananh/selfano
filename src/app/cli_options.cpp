#include "app/cli_options.hpp"

#include "core/autopilot.hpp"
#include "core/ear_trainer.hpp"
#include "core/etude_engine.hpp"
#include "core/flashcard_engine.hpp"
#include "core/lesson_engine.hpp"
#include "core/practice_transforms.hpp"
#include "core/warmup_engine.hpp"

#include "ui/design_system.hpp"
#include "ui/staff_showcase.hpp"

#include <algorithm>
#include <charconv>
#include <cstddef>
#include <cstdint>
#include <format>
#include <optional>
#include <sstream>
#include <string>
#include <string_view>
#include <system_error>
#include <vector>

namespace selfano::app {

namespace {

[[nodiscard]] std::optional<int> parse_strict_int(std::string_view token) noexcept {
  if (token.empty()) {
    return std::nullopt;
  }
  int value = 0;
  const char* begin = token.data();
  const char* end = token.data() + token.size();
  const auto [ptr, ec] = std::from_chars(begin, end, value);
  if (ec != std::errc{} || ptr != end) {
    return std::nullopt;
  }
  return value;
}

[[nodiscard]] std::vector<std::uint8_t> parse_note_csv(std::string_view csv) {
  std::vector<std::uint8_t> notes;
  std::stringstream ss{std::string(csv)};
  std::string token;
  while (std::getline(ss, token, ',')) {
    const auto val = parse_strict_int(token);
    if (val.has_value() && *val >= 0 && *val <= 127) {
      notes.push_back(static_cast<std::uint8_t>(*val));
    }
  }
  return notes;
}

bool parse_tab_arg(std::string_view arg, CliOptions& opts) noexcept {
  using S = core::AutopilotStage;
  if (arg == "home" || arg == "today") {
    opts.initial_mode = AppMode::Home;
  } else if (arg == "course" || arg == "roadmap") {
    opts.initial_mode = AppMode::Course;
    opts.initial_course_concert_list = false;
  } else if (arg == "concert" || arg == "concert-list") {
    opts.initial_mode = AppMode::Course;
    opts.initial_course_concert_list = true;
  } else if (arg == "studio" || arg == "my-pieces" || arg == "mypieces" || arg == "pieces") {
    opts.initial_mode = AppMode::Studio;
    opts.initial_studio_free_tools = false;
  } else if (arg == "free-tools" || arg == "tools") {
    opts.initial_mode = AppMode::Studio;
    opts.initial_studio_free_tools = true;
  } else if (arg == "autopilot") {
    opts.initial_mode = AppMode::Autopilot;
  } else if (arg == "skill-lab" || arg == "skilllab" || arg == "warmup") {
    opts.initial_mode = AppMode::FreePractice;
    opts.initial_free_stage = S::Stage1WarmUp;
  } else if (arg == "flashcards") {
    opts.initial_mode = AppMode::FreePractice;
    opts.initial_free_stage = S::Stage2AFlashcards;
  } else if (arg == "etude" || arg == "etudes") {
    opts.initial_mode = AppMode::FreePractice;
    opts.initial_free_stage = S::Stage2BEtudes;
  } else if (arg == "lessons" || arg == "lesson") {
    opts.initial_mode = AppMode::FreePractice;
    opts.initial_free_stage = S::Stage3Lessons;
  } else if (arg == "companion") {
    opts.initial_mode = AppMode::CompanionTool;
  } else if (arg == "rhythm") {
    opts.initial_mode = AppMode::RhythmTap;
  } else if (arg == "harmony") {
    opts.initial_mode = AppMode::HarmonyLab;
  } else if (arg == "onboarding") {
    opts.initial_mode = AppMode::Onboarding;
    opts.force_onboarding = true;
  } else if (arg == "foundations" || arg == "unit0") {
    opts.initial_mode = AppMode::Foundations;
    if (!opts.unit0_lesson_override.has_value()) {
      opts.unit0_lesson_override = 1;
    }
  } else if (arg == "srs") {
    opts.initial_mode = AppMode::FreePractice;
    opts.initial_free_stage = S::Stage4ASrs;
  } else if (arg == "ear") {
    opts.initial_mode = AppMode::FreePractice;
    opts.initial_free_stage = S::Stage4BEarTrainer;
  } else if (arg == "midi" || arg == "monitor") {
    opts.initial_mode = AppMode::MidiMonitor;
  } else if (arg == "devtools" || arg == "sandbox") {
    opts.initial_mode = AppMode::DevTools;
    opts.initial_dev_subtab = 0;
  } else if (arg == "showcase") {
    opts.initial_mode = AppMode::DevTools;
    opts.initial_dev_subtab = 1;
  } else {
    return false;
  }
  return true;
}

} // namespace

CliOptions parse_cli(int argc, char* argv[]) {
  CliOptions opts{};
  auto require_value = [&](int& idx, std::string_view flag) -> std::optional<std::string_view> {
    if (idx + 1 >= argc) {
      opts.parse_error = std::format("Missing value for {}", flag);
      return std::nullopt;
    }
    return std::string_view(argv[++idx]);
  };

  for (int i = 1; i < argc; ++i) {
    const std::string_view arg = argv[i];
    if (arg == "--help" || arg == "-h") {
      opts.show_help = true;
      return opts;
    } else if (arg == "--smoke-frames") {
      const auto val = require_value(i, arg);
      if (!val.has_value()) {
        return opts;
      }
      const auto n = parse_strict_int(*val);
      if (!n.has_value() || *n < 1) {
        opts.parse_error =
            std::format("Invalid --smoke-frames value: '{}' (expected integer >= 1)", *val);
        return opts;
      }
      opts.smoke_frames = *n;
    } else if (arg == "--screenshot") {
      const auto val = require_value(i, arg);
      if (!val.has_value()) {
        return opts;
      }
      opts.screenshot_path = std::string(*val);
    } else if (arg == "--inject-notes") {
      const auto val = require_value(i, arg);
      if (!val.has_value()) {
        return opts;
      }
      opts.inject_notes = parse_note_csv(*val);
    } else if (arg == "--profile") {
      const auto val = require_value(i, arg);
      if (!val.has_value()) {
        return opts;
      }
      opts.profile_path = std::string(*val);
    } else if (arg == "--lesson") {
      const auto val = require_value(i, arg);
      if (!val.has_value()) {
        return opts;
      }
      opts.lesson_id_override = std::string(*val);
    } else if (arg == "--import-lesson") {
      const auto val = require_value(i, arg);
      if (!val.has_value()) {
        return opts;
      }
      opts.import_lesson_path = std::string(*val);
    } else if (arg == "--tab") {
      const auto val = require_value(i, arg);
      if (!val.has_value()) {
        return opts;
      }
      if (!parse_tab_arg(*val, opts)) {
        opts.parse_error = std::format("Unknown --tab value: '{}'", *val);
        return opts;
      }
      opts.explicit_tab_requested = true;
    } else if (arg == "--theme") {
      const auto val = require_value(i, arg);
      if (!val.has_value()) {
        return opts;
      }
      if (*val == "dark") {
        opts.theme_override = ui::AppTheme::Dark;
      } else if (*val == "light") {
        opts.theme_override = ui::AppTheme::Light;
      } else {
        opts.parse_error = std::format("Invalid --theme value: '{}' (expected light|dark)", *val);
        return opts;
      }
    } else if (arg == "--showcase-preset") {
      const auto val = require_value(i, arg);
      if (!val.has_value()) {
        return opts;
      }
      if (*val == "classical") {
        opts.showcase_preset = ui::ShowcasePreset::ClassicalNotationSpecimen;
      } else if (*val == "romantic") {
        opts.showcase_preset = ui::ShowcasePreset::RomanticNotationSpecimen;
      } else {
        opts.parse_error = std::format("Invalid --showcase-preset value: '{}'", *val);
        return opts;
      }
    } else if (arg == "--keymap") {
      opts.open_keymap = true;
    } else if (arg == "--show-key-hints") {
      opts.force_key_hints = true;
    } else if (arg == "--studio-tools") {
      opts.force_studio_tools = true;
    } else if (arg == "--simulate-today-step-done") {
      opts.simulate_today_step_done = true;
    } else if (arg == "--onboarding") {
      opts.force_onboarding = true;
      opts.initial_mode = AppMode::Onboarding;
      if (i + 1 < argc) {
        if (const auto s = parse_strict_int(argv[i + 1]); s.has_value() && *s >= 1 && *s <= 4) {
          opts.onboarding_screen_override = *s - 1;
          ++i;
        }
      }
    } else if (arg == "--unit0") {
      const auto val = require_value(i, arg);
      if (!val.has_value()) {
        return opts;
      }
      const auto u = parse_strict_int(*val);
      if (!u.has_value() || *u < 1 || *u > 6) {
        opts.parse_error = std::format("Invalid --unit0 value: '{}' (expected 1..6)", *val);
        return opts;
      }
      opts.unit0_lesson_override = *u;
      opts.initial_mode = AppMode::Foundations;
    } else if (arg == "--simulate-take") {
      opts.simulate_take = true;
    } else if (arg == "--simulate-self-check") {
      opts.simulate_self_check = true;
    } else if (arg == "--rhythm-preset") {
      const auto val = require_value(i, arg);
      if (!val.has_value()) {
        return opts;
      }
      opts.rhythm_preset_override = std::string(*val);
      opts.initial_mode = AppMode::RhythmTap;
      opts.explicit_tab_requested = true;
    } else if (arg == "--harmony-preset") {
      const auto val = require_value(i, arg);
      if (!val.has_value()) {
        return opts;
      }
      opts.harmony_preset_override = std::string(*val);
      opts.initial_mode = AppMode::HarmonyLab;
      opts.explicit_tab_requested = true;
    } else if (arg == "--technique-checkpoint") {
      const auto val = require_value(i, arg);
      if (!val.has_value()) {
        return opts;
      }
      opts.technique_checkpoint_override = std::string(*val);
      opts.explicit_tab_requested = true;
    } else if (arg == "--preview-import") {
      opts.preview_import_modal = true;
    } else if (arg == "--open-score-guide") {
      opts.open_score_guide = true;
    } else if (arg == "--lesson-tab") {
      const auto val = require_value(i, arg);
      if (!val.has_value()) {
        return opts;
      }
      if (*val == "learn") {
        opts.lesson_learn_tab = true;
      } else if (*val == "practice") {
        opts.lesson_learn_tab = false;
      } else {
        opts.parse_error =
            std::format("Invalid --lesson-tab value: '{}' (expected learn|practice)", *val);
        return opts;
      }
    } else if (arg == "--chapter-guide") {
      const auto val = require_value(i, arg);
      if (!val.has_value()) {
        return opts;
      }
      const auto tier = parse_strict_int(*val);
      if (!tier.has_value() || *tier < 1 || *tier > 16) {
        opts.parse_error = std::format("Invalid --chapter-guide tier: '{}'", *val);
        return opts;
      }
      opts.open_chapter_guide_tier = static_cast<std::uint8_t>(*tier);
    } else if (arg == "--theory-popover") {
      const auto val = require_value(i, arg);
      if (!val.has_value()) {
        return opts;
      }
      const auto idx = parse_strict_int(*val);
      if (!idx.has_value() || *idx < 0) {
        opts.parse_error = std::format("Invalid --theory-popover index: '{}'", *val);
        return opts;
      }
      opts.open_theory_popover_index = static_cast<std::size_t>(*idx);
    } else if (arg == "--lesson-mode") {
      const auto val = require_value(i, arg);
      if (!val.has_value()) {
        return opts;
      }
      if (*val == "skeleton") {
        opts.lesson_mode_override = core::LessonPracticeMode::ChordSkeleton;
      } else if (*val == "wait") {
        opts.lesson_mode_override = core::LessonPracticeMode::WaitForNote;
      } else if (*val == "pulse") {
        opts.lesson_mode_override = core::LessonPracticeMode::SteadyPulse;
      } else if (*val == "rubato") {
        opts.lesson_mode_override = core::LessonPracticeMode::RubatoFollow;
      } else {
        opts.parse_error = std::format("Invalid --lesson-mode value: '{}'", *val);
        return opts;
      }
    } else if (arg == "--lesson-hand") {
      const auto val = require_value(i, arg);
      if (!val.has_value()) {
        return opts;
      }
      if (*val == "rh") {
        opts.lesson_hand_override = core::LessonHandMode::RightHand;
      } else if (*val == "lh") {
        opts.lesson_hand_override = core::LessonHandMode::LeftHand;
      } else if (*val == "both") {
        opts.lesson_hand_override = core::LessonHandMode::HandsTogether;
      } else {
        opts.parse_error = std::format("Invalid --lesson-hand value: '{}'", *val);
        return opts;
      }
    } else if (arg == "--practice-transform") {
      const auto val = require_value(i, arg);
      if (!val.has_value()) {
        return opts;
      }
      if (*val == "straight") {
        opts.practice_transform_override = core::PracticeTransform::Straight;
      } else if (*val == "long-short") {
        opts.practice_transform_override = core::PracticeTransform::DottedLongShort;
      } else if (*val == "short-long") {
        opts.practice_transform_override = core::PracticeTransform::DottedShortLong;
      } else if (*val == "burst") {
        opts.practice_transform_override = core::PracticeTransform::Burst4Plus1;
      } else if (*val == "block") {
        opts.practice_transform_override = core::PracticeTransform::HandBlocking;
      } else {
        opts.parse_error = std::format("Invalid --practice-transform value: '{}'", *val);
        return opts;
      }
    } else if (arg == "--memory-fade") {
      const auto val = require_value(i, arg);
      if (!val.has_value()) {
        return opts;
      }
      if (*val == "score") {
        opts.memory_fade_override = core::MemoryFadeLevel::FullScore;
      } else if (*val == "harmony") {
        opts.memory_fade_override = core::MemoryFadeLevel::HarmonyMapOnly;
      } else if (*val == "blank") {
        opts.memory_fade_override = core::MemoryFadeLevel::BlankMemory;
      } else {
        opts.parse_error = std::format("Invalid --memory-fade value: '{}'", *val);
        return opts;
      }
    } else if (arg == "--seed-srs-lesson") {
      const auto val = require_value(i, arg);
      if (!val.has_value()) {
        return opts;
      }
      opts.seed_srs_lesson_id = std::string(*val);
    } else if (arg == "--start-demo") {
      opts.start_lesson_demo = true;
    } else if (arg == "--bar-range") {
      const auto val = require_value(i, arg);
      if (!val.has_value()) {
        return opts;
      }
      const std::size_t dash = val->find('-');
      const auto a =
          (dash != std::string_view::npos) ? parse_strict_int(val->substr(0, dash)) : std::nullopt;
      const auto b =
          (dash != std::string_view::npos) ? parse_strict_int(val->substr(dash + 1)) : std::nullopt;
      if (!a.has_value() || !b.has_value() || *a < 0 || *b < 0) {
        opts.parse_error = std::format("Invalid --bar-range value: '{}' (expected A-B)", *val);
        return opts;
      }
      opts.bar_range_override = {static_cast<std::size_t>(*a), static_cast<std::size_t>(*b)};
    } else if (arg == "--simulate-coach") {
      const auto val = require_value(i, arg);
      if (!val.has_value()) {
        return opts;
      }
      if (*val == "clean") {
        opts.simulate_coach = SmokeCoachMode::Clean;
      } else if (*val == "imperfect") {
        opts.simulate_coach = SmokeCoachMode::Imperfect;
      } else if (*val == "virtual") {
        opts.simulate_coach = SmokeCoachMode::Virtual;
      } else {
        opts.parse_error = std::format("Invalid --simulate-coach value: '{}'", *val);
        return opts;
      }
    } else if (arg == "--window-size") {
      const auto val = require_value(i, arg);
      if (!val.has_value()) {
        return opts;
      }
      const std::size_t sep = val->find('x');
      const auto w =
          (sep != std::string_view::npos) ? parse_strict_int(val->substr(0, sep)) : std::nullopt;
      const auto h =
          (sep != std::string_view::npos) ? parse_strict_int(val->substr(sep + 1)) : std::nullopt;
      if (!w.has_value() || !h.has_value() || *w <= 0 || *h <= 0) {
        opts.parse_error = std::format("Invalid --window-size value: '{}' (expected WxH)", *val);
        return opts;
      }
      opts.window_width = std::clamp(*w, 640, 3840);
      opts.window_height = std::clamp(*h, 480, 2160);
    } else if (arg == "--open-curriculum") {
      opts.open_curriculum = true;
    } else if (arg == "--open-lesson-settings") {
      opts.open_lesson_settings = true;
    } else if (arg == "--auto-ramp") {
      opts.auto_ramp = true;
    } else if (arg == "--focus-loop") {
      opts.focus_loop = true;
    } else if (arg == "--seed-bar-mastery") {
      opts.seed_bar_mastery = true;
    } else if (arg == "--simulate-closure") {
      opts.simulate_closure = true;
    } else if (arg == "--simulate-lapse-days") {
      const auto val = require_value(i, arg);
      if (!val.has_value()) {
        return opts;
      }
      const auto d = parse_strict_int(*val);
      if (!d.has_value() || *d < 0) {
        opts.parse_error = std::format("Invalid --simulate-lapse-days value: '{}'", *val);
        return opts;
      }
      opts.simulate_lapse_days = *d;
    } else if (arg == "--seed-trouble-spot") {
      opts.seed_trouble_spot = true;
    } else if (arg == "--weekly-key") {
      const auto val = require_value(i, arg);
      if (!val.has_value()) {
        return opts;
      }
      opts.weekly_key_override = std::string(*val);
    } else if (arg == "--warmup-circuit") {
      const auto val = require_value(i, arg);
      if (!val.has_value()) {
        return opts;
      }
      if (*val == "foundation") {
        opts.warmup_circuit_override = core::WarmUpCircuitPreset::Foundation;
      } else if (*val == "romantic") {
        opts.warmup_circuit_override = core::WarmUpCircuitPreset::Romantic;
      } else {
        opts.parse_error = std::format("Invalid --warmup-circuit value: '{}'", *val);
        return opts;
      }
    } else if (arg == "--warmup-station") {
      const auto val = require_value(i, arg);
      if (!val.has_value()) {
        return opts;
      }
      if (*val == "chromatic") {
        opts.warmup_exercise_override = core::WarmUpExerciseKind::ChromaticOnly;
      } else if (*val == "seventh") {
        opts.warmup_exercise_override = core::WarmUpExerciseKind::SeventhArpeggiosOnly;
      } else if (*val == "contrary") {
        opts.warmup_exercise_override = core::WarmUpExerciseKind::ContraryScaleOnly;
      } else if (*val == "stride") {
        opts.warmup_exercise_override = core::WarmUpExerciseKind::LhStrideOnly;
      } else {
        opts.parse_error = std::format("Invalid --warmup-station value: '{}'", *val);
        return opts;
      }
    } else if (arg == "--flashcard-level") {
      const auto val = require_value(i, arg);
      if (!val.has_value()) {
        return opts;
      }
      if (*val == "foundation") {
        opts.flashcard_level_override = core::FlashcardLevel::Foundation;
      } else if (*val == "romantic") {
        opts.flashcard_level_override = core::FlashcardLevel::Romantic;
      } else {
        opts.parse_error = std::format("Invalid --flashcard-level value: '{}'", *val);
        return opts;
      }
    } else if (arg == "--etude-level") {
      const auto val = require_value(i, arg);
      if (!val.has_value()) {
        return opts;
      }
      const auto lvl = parse_strict_int(*val);
      if (!lvl.has_value() || *lvl < 1 || *lvl > 5) {
        opts.parse_error = std::format("Invalid --etude-level value: '{}' (expected 1..5)", *val);
        return opts;
      }
      opts.etude_level_override = static_cast<core::EtudeDifficultyLevel>(*lvl);
    } else if (arg == "--etude-source") {
      const auto val = require_value(i, arg);
      if (!val.has_value()) {
        return opts;
      }
      if (*val == "procedural") {
        opts.etude_source_override = core::EtudeSourceMode::Procedural;
      } else if (*val == "hybrid") {
        opts.etude_source_override = core::EtudeSourceMode::HybridClassical;
      } else {
        opts.parse_error = std::format("Invalid --etude-source value: '{}'", *val);
        return opts;
      }
    } else if (arg == "--ear-mode") {
      const auto val = require_value(i, arg);
      if (!val.has_value()) {
        return opts;
      }
      if (*val == "melody") {
        opts.ear_mode_override = core::EarDrillMode::Melody;
      } else if (*val == "chords") {
        opts.ear_mode_override = core::EarDrillMode::ChordQuality;
      } else if (*val == "progressions") {
        opts.ear_mode_override = core::EarDrillMode::Progression;
      } else {
        opts.parse_error = std::format("Invalid --ear-mode value: '{}'", *val);
        return opts;
      }
    } else if (arg == "--autopilot-preset") {
      const auto val = require_value(i, arg);
      if (!val.has_value()) {
        return opts;
      }
      const auto mins = parse_strict_int(*val);
      if (mins.has_value() && *mins == 30) {
        opts.autopilot_preset_override = core::AutopilotDurationPreset::Standard30;
      } else if (mins.has_value() && *mins == 45) {
        opts.autopilot_preset_override = core::AutopilotDurationPreset::Focused45;
      } else if (mins.has_value() && *mins == 60) {
        opts.autopilot_preset_override = core::AutopilotDurationPreset::Conservatory60;
      } else {
        opts.parse_error =
            std::format("Invalid --autopilot-preset value: '{}' (expected 30|45|60)", *val);
        return opts;
      }
    } else {
      opts.parse_error = std::format("Unknown option: '{}'", arg);
      return opts;
    }
  }
  return opts;
}

} // namespace selfano::app
