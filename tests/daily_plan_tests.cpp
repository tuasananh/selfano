#include "core/daily_plan.hpp"
#include "core/etude_engine.hpp"
#include "core/flashcard_engine.hpp"
#include "core/key_signature.hpp"
#include "core/lesson_engine.hpp"
#include "core/lesson_library.hpp"
#include "core/profile_store.hpp"
#include "core/weekly_key.hpp"

#include <catch2/catch_test_macros.hpp>
#include <cstdint>
#include <filesystem>
#include <vector>

using namespace selfano::core;

TEST_CASE("DailyPlan scales concrete goals across 15m, 30m, and 45m budgets",
          "[daily_plan][phase43]") {
  LessonLibrary library;
  REQUIRE(library.load_built_in_from_directory(std::filesystem::path(SELFANO_SOURCE_ASSETS_DIR) /
                                               "lessons"));

  const std::int64_t today = 20860;
  UserProfile profile = make_default_profile(today);
  profile.active_lesson_id = "t3_01"; // Minuet in G Major
  profile.onboarding.reading_level = 1;

  SECTION("15m quick day sets compact goals and 1-octave warm-up") {
    profile.preferences.daily_budget_minutes = 15;
    const auto plan = build_daily_plan(profile, library, today);
    REQUIRE(plan.budget_minutes == 15);
    REQUIRE(plan.steps[0].step1_focus == Step1Focus::KeyWarmUp);
    REQUIRE(plan.steps[0].key_name == "G Major");
    REQUIRE(plan.steps[0].quick_one_octave_warmup);
    REQUIRE(plan.steps[1].reading_level == 1);
    REQUIRE(plan.steps[1].flashcard_goal == 4);
    REQUIRE(plan.steps[1].etude_passage_goal == 1);
    REQUIRE(plan.steps[2].target_lesson_id == "t3_01");
    REQUIRE(plan.steps[2].lesson_milestone_goal == 1);
    // Day 1 with 0 mastered pieces falls back to Ear & Harmony gracefully
    REQUIRE(plan.steps[3].step4_rotation == Step4Rotation::EarAndHarmony);
    REQUIRE(plan.steps[3].lock_in_goal == 2);
  }

  SECTION("30m recommended budget sets full circuit, 8+2 reading, and 2 milestones") {
    profile.preferences.daily_budget_minutes = 30;
    const auto plan = build_daily_plan(profile, library, today);
    REQUIRE(plan.budget_minutes == 30);
    REQUIRE_FALSE(plan.steps[0].quick_one_octave_warmup);
    REQUIRE(plan.steps[1].flashcard_goal == 8);
    REQUIRE(plan.steps[1].etude_passage_goal == 2);
    REQUIRE(plan.steps[2].lesson_milestone_goal == 2);
    REQUIRE(plan.steps[3].lock_in_goal == 3);
  }

  SECTION("45m deep focus budget scales goals cleanly") {
    profile.preferences.daily_budget_minutes = 45;
    const auto plan = build_daily_plan(profile, library, today);
    REQUIRE(plan.budget_minutes == 45);
    REQUIRE(plan.steps[1].flashcard_goal == 10);
    REQUIRE(plan.steps[1].etude_passage_goal == 3);
    REQUIRE(plan.steps[2].lesson_milestone_goal == 3);
    REQUIRE(plan.steps[3].lock_in_goal == 4);
  }
}

TEST_CASE("DailyPlan decouples Reading Level from Course Tier, prioritizes pinned refreshers, "
          "folds due trouble spots, and rotates Step 4",
          "[daily_plan][phase43]") {
  LessonLibrary library;
  REQUIRE(library.load_built_in_from_directory(std::filesystem::path(SELFANO_SOURCE_ASSETS_DIR) /
                                               "lessons"));

  const std::int64_t today = 20860;
  UserProfile profile = make_default_profile(today);
  profile.active_lesson_id = "t5_01";   // Tier 5 Chopin Prelude
  profile.onboarding.reading_level = 2; // Independent Reading Level 2!
  profile.onboarding.pinned_refresher_ids = {"u0_03", "u0_05"};

  // Add due trouble spot for t5_01
  enqueue_or_update_trouble_spot(profile.trouble_spot_queue, "t5_01", 2, 3, 80.0, 56.0, today - 1);

  // Add a mastered piece so MemoryRecall and MiniPerformance rotations are active
  profile.lesson_progress["t1_01"] = LessonProgress{
      .status = LessonMasteryStatus::Mastered,
      .best_accuracy = 0.96,
      .best_clean_bpm = 84.0,
      .review_due_epoch_day = today - 2,
      .last_practiced_epoch_day = today - 8,
  };

  profile.journey.step4_rotation_counter = 0; // MemoryRecall
  const auto p0 = build_daily_plan(profile, library, today, {true, false, false, false});
  REQUIRE(p0.steps[0].step1_focus == Step1Focus::PinnedRefresher);
  REQUIRE(p0.steps[0].target_lesson_id == "u0_03");
  REQUIRE(p0.steps[0].completed);
  REQUIRE(p0.next_incomplete_index == 1U);
  REQUIRE(p0.steps[1].reading_level == 2);
  REQUIRE(p0.steps[2].has_due_trouble_spot);
  REQUIRE(p0.steps[2].trouble_spot_index == 0U);
  REQUIRE(p0.steps[3].step4_rotation == Step4Rotation::MemoryRecall);
  REQUIRE(p0.steps[3].target_lesson_id == "t1_01");

  advance_step4_rotation(profile); // 1 -> EarAndHarmony
  const auto p1 = build_daily_plan(profile, library, today);
  REQUIRE(p1.steps[3].step4_rotation == Step4Rotation::EarAndHarmony);

  advance_step4_rotation(profile); // 2 -> MiniPerformance
  const auto p2 = build_daily_plan(profile, library, today);
  REQUIRE(p2.steps[3].step4_rotation == Step4Rotation::MiniPerformance);
  REQUIRE(p2.steps[3].target_lesson_id == "t1_01");
}

TEST_CASE("Reading Level promotion streak and 24-Key mastery tracking work deterministically",
          "[daily_plan][phase43]") {
  UserProfile profile = make_default_profile(20860);
  REQUIRE(profile.onboarding.reading_level == 1);

  // 2 clean fast sessions -> not ready yet
  REQUIRE_FALSE(record_sight_reading_session(profile, 0.90, 1400.0));
  REQUIRE_FALSE(record_sight_reading_session(profile, 0.88, 1500.0));
  REQUIRE(profile.journey.reading_streak_for_promotion == 2);

  // Slow session breaks streak
  REQUIRE_FALSE(record_sight_reading_session(profile, 0.90, 2600.0));
  REQUIRE(profile.journey.reading_streak_for_promotion == 0);

  // 3 consecutive clean fast sessions -> suggests promotion
  REQUIRE_FALSE(record_sight_reading_session(profile, 0.92, 1300.0));
  REQUIRE_FALSE(record_sight_reading_session(profile, 0.95, 1200.0));
  REQUIRE(record_sight_reading_session(profile, 0.88, 1600.0));

  // User accepts promotion
  REQUIRE(promote_reading_level(profile));
  REQUIRE(profile.onboarding.reading_level == 2);
  REQUIRE(profile.journey.reading_streak_for_promotion == 0);
  REQUIRE(etude_level_for_reading_level(2) == EtudeDifficultyLevel::Level2AlternatingHands);
  REQUIRE(flashcard_level_for_reading_level(4) == FlashcardLevel::Romantic);

  // 24-key mastery deduplicates and sorts cleanly
  REQUIRE(register_mastered_key(profile, 2));
  REQUIRE(register_mastered_key(profile, 0));
  REQUIRE_FALSE(register_mastered_key(profile, 2));  // duplicate
  REQUIRE_FALSE(register_mastered_key(profile, 99)); // out of range
  REQUIRE(profile.journey.mastered_key_indices == std::vector<int>{0, 2});
}

TEST_CASE("DailyPlan handles Unit 0 beginners, validates pinned refreshers, requires positive RT "
          "for promotion, and wires Phase 47 micro-drills",
          "[daily_plan][phase43][regression]") {
  LessonLibrary library;
  REQUIRE(library.load_built_in_from_directory(std::filesystem::path(SELFANO_SOURCE_ASSETS_DIR) /
                                               "lessons"));
  const std::int64_t today = 20860;

  SECTION("Brand-new beginner active_lesson_id u0_01 schedules u0_01 in Step 1, suppresses Tier 1 "
          "checkpoint, and bridges Step 3 to u0_02") {
    UserProfile profile = make_default_profile(today);
    profile.active_lesson_id = "u0_01";
    profile.onboarding.is_beginner_path = true;
    const auto plan = build_daily_plan(profile, library, today);
    REQUIRE(plan.steps[0].step1_focus == Step1Focus::PinnedRefresher);
    REQUIRE(plan.steps[0].target_lesson_id == "u0_01");
    REQUIRE(plan.steps[0].due_technique_checkpoint_id.empty());
    REQUIRE(plan.steps[2].target_lesson_id == "u0_02");
  }

  SECTION("Step 4 rotates across multiple Concert List pieces on subsequent cycles") {
    UserProfile profile = make_default_profile(today);
    profile.active_lesson_id = "t3_01";
    profile.lesson_progress["t1_01"] = LessonProgress{
        .status = LessonMasteryStatus::Mastered,
        .best_accuracy = 0.96,
        .review_due_epoch_day = today - 5,
        .last_practiced_epoch_day = today - 12,
    };
    profile.lesson_progress["t1_02"] = LessonProgress{
        .status = LessonMasteryStatus::Mastered,
        .best_accuracy = 0.95,
        .review_due_epoch_day = today - 2,
        .last_practiced_epoch_day = today - 9,
    };
    profile.journey.step4_rotation_counter = 0U;
    const auto p_cycle0 = build_daily_plan(profile, library, today);
    profile.journey.step4_rotation_counter = 3U;
    const auto p_cycle1 = build_daily_plan(profile, library, today);
    REQUIRE(p_cycle0.steps[3].step4_rotation == Step4Rotation::MemoryRecall);
    REQUIRE(p_cycle1.steps[3].step4_rotation == Step4Rotation::MemoryRecall);
    REQUIRE(p_cycle0.steps[3].target_lesson_id != p_cycle1.steps[3].target_lesson_id);
  }

  SECTION("Invalid pinned_refresher_ids are skipped safely") {
    UserProfile profile = make_default_profile(today);
    profile.active_lesson_id = "t1_01";
    profile.onboarding.pinned_refresher_ids = {"", "invalid_id_xyz", "u0_04"};
    const auto plan = build_daily_plan(profile, library, today);
    REQUIRE(plan.steps[0].step1_focus == Step1Focus::PinnedRefresher);
    REQUIRE(plan.steps[0].target_lesson_id == "u0_04");
  }

  SECTION("record_sight_reading_session requires positive measured avg_rt_ms <= 2000") {
    UserProfile profile = make_default_profile(today);
    REQUIRE_FALSE(record_sight_reading_session(profile, 0.95, 0.0));
    REQUIRE(profile.journey.reading_streak_for_promotion == 0);
  }

  SECTION("45m budget with pinned refresher also schedules key warmup and Phase 47 micro-drill on "
          "KeyWarmUp days") {
    UserProfile profile = make_default_profile(today);
    profile.preferences.daily_budget_minutes = 45;
    profile.active_lesson_id = "t3_01";
    profile.onboarding.pinned_refresher_ids = {"u0_05"};
    const auto plan_ref = build_daily_plan(profile, library, today);
    REQUIRE(plan_ref.steps[0].include_key_warmup_after_refresher);

    profile.onboarding.pinned_refresher_ids.clear();
    const auto plan_even = build_daily_plan(profile, library, today);
    const auto plan_odd = build_daily_plan(profile, library, today + 1);
    REQUIRE(plan_even.steps[0].step1_micro_drill_kind != Step1MicroDrillKind::None);
    REQUIRE(plan_odd.steps[0].step1_micro_drill_kind != Step1MicroDrillKind::None);
    REQUIRE(plan_even.steps[0].step1_micro_drill_kind != plan_odd.steps[0].step1_micro_drill_kind);
    REQUIRE_FALSE(plan_even.steps[0].micro_drill_id.empty());
  }
}

TEST_CASE("recommended_etude_config_for_reading_level scaffolds beginners from 5-finger "
          "Wait-for-Note to slow Steady-Pulse",
          "[daily_plan][beginner]") {
  const KeySignature c_maj{.fifths = 0, .mode = Mode::Major};

  SECTION("Unit 0 / brand-new beginner starts single-hand RH Wait-for-Note at 48 BPM") {
    const auto cfg =
        recommended_etude_config_for_reading_level(1, c_maj, MinorScaleMode::Harmonic, true);
    REQUIRE(cfg.difficulty == EtudeDifficultyLevel::Level1FiveFinger);
    REQUIRE(cfg.hand_mode == EtudeHandMode::RightHand);
    REQUIRE(cfg.timing_mode == EtudeTimingMode::WaitForNote);
    REQUIRE(cfg.max_jump == EtudeMaxJump::Steps);
    REQUIRE(cfg.bpm == 48.0);
  }

  SECTION("Reading Level 1 starts single-hand RH Wait-for-Note with up to 3rds at 48 BPM") {
    const auto cfg =
        recommended_etude_config_for_reading_level(1, c_maj, MinorScaleMode::Harmonic, false);
    REQUIRE(cfg.difficulty == EtudeDifficultyLevel::Level1FiveFinger);
    REQUIRE(cfg.hand_mode == EtudeHandMode::RightHand);
    REQUIRE(cfg.timing_mode == EtudeTimingMode::WaitForNote);
    REQUIRE(cfg.max_jump == EtudeMaxJump::Thirds);
    REQUIRE(cfg.bpm == 48.0);
  }

  SECTION("Reading Level 2 introduces Alternating Hands in Wait-for-Note at 52 BPM") {
    const auto cfg =
        recommended_etude_config_for_reading_level(2, c_maj, MinorScaleMode::Harmonic, false);
    REQUIRE(cfg.difficulty == EtudeDifficultyLevel::Level2AlternatingHands);
    REQUIRE(cfg.hand_mode == EtudeHandMode::EasyHandsTogether);
    REQUIRE(cfg.timing_mode == EtudeTimingMode::WaitForNote);
    REQUIRE(cfg.max_jump == EtudeMaxJump::Thirds);
    REQUIRE(cfg.bpm == 52.0);
  }

  SECTION("Reading Level 3+ graduates to Steady-Pulse hands-together at 58/66/72 BPM") {
    const auto cfg3 =
        recommended_etude_config_for_reading_level(3, c_maj, MinorScaleMode::Harmonic, false);
    REQUIRE(cfg3.difficulty == EtudeDifficultyLevel::Level3GentleHandsTogether);
    REQUIRE(cfg3.hand_mode == EtudeHandMode::EasyHandsTogether);
    REQUIRE(cfg3.timing_mode == EtudeTimingMode::SteadyPulse);
    REQUIRE(cfg3.bpm == 58.0);

    const auto cfg4 =
        recommended_etude_config_for_reading_level(4, c_maj, MinorScaleMode::Harmonic, false);
    REQUIRE(cfg4.difficulty == EtudeDifficultyLevel::Level4CompoundAndAlberti);
    REQUIRE(cfg4.timing_mode == EtudeTimingMode::SteadyPulse);
    REQUIRE(cfg4.max_jump == EtudeMaxJump::Fifths);
    REQUIRE(cfg4.bpm == 66.0);

    const auto cfg5 =
        recommended_etude_config_for_reading_level(5, c_maj, MinorScaleMode::Harmonic, false);
    REQUIRE(cfg5.difficulty == EtudeDifficultyLevel::Level5RomanticTextures);
    REQUIRE(cfg5.bpm == 72.0);
  }

  SECTION("Wait-for-Note neither increments nor resets Steady-Pulse promotion streak; standalone "
          "Steady-Pulse rounds count immediately") {
    UserProfile profile = make_default_profile(20860);
    // 1 clean Steady-Pulse session
    REQUIRE_FALSE(record_sight_reading_session(profile, 0.90, 1400.0, true));
    REQUIRE(profile.journey.reading_streak_for_promotion == 1);

    // Wait-for-Note session preserves the existing 1/3 streak without incrementing or resetting
    REQUIRE_FALSE(record_sight_reading_session(profile, 1.0, 1200.0, false));
    REQUIRE(profile.journey.reading_streak_for_promotion == 1);

    // Two standalone Steady-Pulse follow-up rounds (check_flashcard_rt = false) immediately hit 3/3
    REQUIRE_FALSE(record_sight_reading_session(profile, 0.88, 0.0, true, false));
    REQUIRE(profile.journey.reading_streak_for_promotion == 2);
    REQUIRE(record_sight_reading_session(profile, 0.92, 0.0, true, false));
    REQUIRE(profile.journey.reading_streak_for_promotion == 3);
  }
}
