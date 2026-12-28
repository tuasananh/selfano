#include "core/flashcard_engine.hpp"
#include "core/journey_summary.hpp"
#include "core/key_signature.hpp"
#include "core/lesson_engine.hpp"
#include "core/lesson_library.hpp"
#include "core/lesson_score.hpp"
#include "core/profile_store.hpp"
#include "core/srs_deck.hpp"

#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>
#include <cstdint>
#include <filesystem>
#include <string>

using namespace selfano::core;

TEST_CASE("compute_journey_summary computes 4-pillar snapshot and Concert List freshness",
          "[journey_summary][phase42]") {
  LessonLibrary library;
  REQUIRE(library.load_built_in_from_directory(std::filesystem::path(SELFANO_SOURCE_ASSETS_DIR) /
                                               "lessons"));

  const std::int64_t today = 20850;
  UserProfile profile = make_default_profile(today);
  profile.onboarding.reading_level = 3;
  profile.flashcard_telemetry["shape_a"] =
      ShapeTelemetry{.attempts = 5, .correct = 5, .ema_reaction_ms = 1200.0};
  profile.flashcard_telemetry["shape_b"] =
      ShapeTelemetry{.attempts = 4, .correct = 3, .ema_reaction_ms = 1800.0};
  profile.flashcard_telemetry["shape_zero"] =
      ShapeTelemetry{.attempts = 0, .correct = 0, .ema_reaction_ms = 9999.0};

  // Mastered keys: 0 (C Major), 1 (A Minor), 2 (G Major), duplicate 0, out-of-range 99
  profile.journey.mastered_key_indices = {2, 0, 1, 0, 99, -3};

  // Active lesson in Tier 3
  profile.active_lesson_id = "t3_01";

  // Mastered curriculum pieces with Fresh, Due, and Rusty statuses
  profile.lesson_progress["t1_01"] = LessonProgress{
      .status = LessonMasteryStatus::Mastered,
      .best_accuracy = 0.98,
      .best_clean_bpm = 84.0,
      .review_due_epoch_day = today + 4, // Fresh
      .last_practiced_epoch_day = today - 2,
  };
  profile.lesson_progress["t1_02"] = LessonProgress{
      .status = LessonMasteryStatus::Mastered,
      .best_accuracy = 0.95,
      .best_clean_bpm = 78.0,
      .review_due_epoch_day = today - 3, // Due (3 days overdue)
      .last_practiced_epoch_day = today - 9,
  };
  profile.lesson_progress["t2_01"] = LessonProgress{
      .status = LessonMasteryStatus::Mastered,
      .best_accuracy = 0.92,
      .best_clean_bpm = 80.0,
      .review_due_epoch_day = today - 14, // Rusty (>7 days overdue)
      .last_practiced_epoch_day = today - 20,
  };
  // In-progress lesson should NOT appear in Concert List
  profile.lesson_progress["t3_01"] = LessonProgress{
      .status = LessonMasteryStatus::Learning,
      .best_accuracy = 0.88,
      .last_practiced_epoch_day = today,
  };

  // Add an imported mastered piece + linked SRS card
  LessonScore imported{};
  imported.meta.id = "imp_river";
  imported.meta.title = "River Flows Study";
  imported.meta.composer_source = "Imported";
  imported.meta.is_imported = true;
  imported.meta.key = KeySignature{.fifths = 3, .mode = Mode::Major};
  imported.meta.target_bpm = 92.0;
  library.add_or_replace_lesson(imported);

  profile.lesson_progress["imp_river"] = LessonProgress{
      .status = LessonMasteryStatus::Mastered,
      .best_accuracy = 0.94,
      .best_clean_bpm = 92.0,
      .review_due_epoch_day = 0,              // fallback to last_practiced_epoch_day
      .last_practiced_epoch_day = today - 10, // Due (8..21 days)
  };
  profile.srs_cards.push_back(SrsCard{
      .id = "srs_lesson_t1_02",
      .piece_name = "Czerny Op. 599 No. 11",
      .section_name = "Tier 1",
      .chord_roadmap_hint = "C -> G7 -> C",
      .lesson_id = "t1_02",
  });

  const JourneySummary summary = compute_journey_summary(profile, library, today);

  REQUIRE(summary.reading_level == 3);
  REQUIRE(summary.avg_rt_ms == Catch::Approx(1500.0));
  REQUIRE(summary.keys_mastered_count == 3);
  REQUIRE(summary.mastered_key_names.size() == 3U);
  REQUIRE(summary.mastered_key_names[0] == "C Major");
  REQUIRE(summary.mastered_key_names[1] == "A Minor");
  REQUIRE(summary.mastered_key_names[2] == "G Major");
  REQUIRE(summary.current_course_tier == 3U);
  REQUIRE(summary.completed_lessons == 3U);
  REQUIRE(summary.total_lessons == library.built_in_lessons().size());
  REQUIRE(summary.concert_list.size() == 4U);
  REQUIRE(summary.concert_due_count == 3U); // 1 Rusty + 2 Due

  // Concert List ordered Rusty -> Due -> Fresh
  REQUIRE(summary.concert_list[0].lesson_id == "t2_01");
  REQUIRE(summary.concert_list[0].freshness == ConcertFreshness::Rusty);
  REQUIRE(summary.concert_list[0].days_since_practiced == 20);

  REQUIRE(summary.concert_list[1].freshness == ConcertFreshness::Due);
  REQUIRE(summary.concert_list[2].freshness == ConcertFreshness::Due);
  REQUIRE(summary.concert_list[3].lesson_id == "t1_01");
  REQUIRE(summary.concert_list[3].freshness == ConcertFreshness::Fresh);

  // Verify linked SRS card id attached to t1_02
  bool found_linked = false;
  bool found_imported = false;
  for (const auto& entry : summary.concert_list) {
    if (entry.lesson_id == "t1_02") {
      REQUIRE(entry.linked_srs_card_id == "srs_lesson_t1_02");
      found_linked = true;
    }
    if (entry.lesson_id == "imp_river") {
      REQUIRE(entry.is_imported);
      REQUIRE(entry.freshness == ConcertFreshness::Due);
      found_imported = true;
    }
  }
  REQUIRE(found_linked);
  REQUIRE(found_imported);

  // Unit 0 active_lesson_id resolves current_course_tier to 0
  UserProfile beginner = make_default_profile(today);
  beginner.active_lesson_id = "u0_01";
  const JourneySummary beg_summary = compute_journey_summary(beginner, library, today);
  REQUIRE(beg_summary.current_course_tier == 0U);
}
