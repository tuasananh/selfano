#include "core/autopilot.hpp"
#include "core/ear_trainer.hpp"
#include "core/etude_engine.hpp"
#include "core/flashcard_engine.hpp"
#include "core/lesson_engine.hpp"
#include "core/lesson_score.hpp"
#include "core/profile_store.hpp"
#include "core/srs_deck.hpp"
#include "core/warmup_engine.hpp"
#include "core/weekly_key.hpp"

#include <catch2/catch_test_macros.hpp>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <ios>
#include <limits>
#include <string>
#include <system_error>
#include <utility>
#include <vector>

using namespace selfano::core;

TEST_CASE("make_default_profile seeds starter repertoire and due SRS cards", "[profile_store]") {
  const std::int64_t today = 20779; // 2026-11-22
  const auto p = make_default_profile(today);

  REQUIRE(p.schema_version == kProfileSchemaVersion);
  REQUIRE(p.weekly_key.key_index == 0);
  REQUIRE(p.weekly_key.week_start_epoch_day == today);
  REQUIRE_FALSE(p.weekly_key.manual_override);

  REQUIRE(p.repertoire_phrases.size() >= 2);
  REQUIRE(p.repertoire_phrases[0].piece_name == "Gate of Steiner");
  REQUIRE(p.repertoire_phrases[0].progression_text == "Dm -> Bb -> F -> C");
  REQUIRE(p.repertoire_phrases[1].piece_name == "Jane Doe");

  REQUIRE(p.srs_cards.size() == 2);
  for (const auto& card : p.srs_cards) {
    REQUIRE(card.due_epoch_day <= today);
  }
}

TEST_CASE("format_epoch_day_iso and compute_practice_streak_days handle calendar & streaks",
          "[profile_store]") {
  REQUIRE(format_epoch_day_iso(0) == "1970-01-01");
  REQUIRE(format_epoch_day_iso(20779) == "2026-11-22");

  std::vector<PracticeHistoryEntry> history;
  REQUIRE(compute_practice_streak_days(history, 20779) == 0);

  // Practiced day 20776, 20777, 20778 (yesterday) -> active 3-day streak
  history.push_back(PracticeHistoryEntry{.epoch_day = 20776, .date_iso = "2026-11-19"});
  history.push_back(PracticeHistoryEntry{.epoch_day = 20777, .date_iso = "2026-11-20"});
  history.push_back(PracticeHistoryEntry{.epoch_day = 20778, .date_iso = "2026-11-21"});
  REQUIRE(compute_practice_streak_days(history, 20779) == 3);

  // Practiced today too -> 4-day streak (with duplicate same-day entry ignored)
  history.push_back(PracticeHistoryEntry{.epoch_day = 20779, .date_iso = "2026-11-22"});
  history.push_back(PracticeHistoryEntry{.epoch_day = 20779, .date_iso = "2026-11-22"});
  REQUIRE(compute_practice_streak_days(history, 20779) == 4);

  // Gap of >1 day breaks streak
  REQUIRE(compute_practice_streak_days(history, 20781) == 0);
}

TEST_CASE("UserProfile JSON round-trip, missing fields, empty arrays, and malformed rejection",
          "[profile_store]") {
  const std::int64_t today = 20779;
  UserProfile profile = make_default_profile(today);
  profile.weekly_key =
      WeeklyKeyState{.key_index = 7, .week_start_epoch_day = 20770, .manual_override = true};
  profile.flashcard_telemetry["interval:treble:harmonic:3rd"] =
      ShapeTelemetry{.attempts = 12, .correct = 10, .ema_reaction_ms = 1320.5};
  profile.ear_progress = EarTrainerProgress{
      .tier = EarDifficultyTier::Tier2Thirds,
      .consecutive_clean_solves = 2,
      .manual_tier_override = true,
  };
  profile.practice_history.push_back(PracticeHistoryEntry{
      .epoch_day = today,
      .date_iso = "2026-11-22",
      .duration_sec = 1800,
      .key_name = "D Minor",
      .flashcard_accuracy = 0.92,
      .flashcard_avg_rt_ms = 910.0,
      .etude_accuracy = 0.87,
      .companion_reps = 6,
      .srs_cards_reviewed = 2,
      .ear_melodies_solved = 4,
  });
  profile.preferences.default_bpm = 84.0;
  profile.preferences.chord_window_ms = 95.0;
  profile.preferences.preferred_midi_in = "Korg LP-380";
  profile.preferences.preferred_midi_out = "Korg LP-380";
  profile.preferences.hand_mode = EtudeHandMode::RightHand;
  profile.preferences.minor_scale_mode = MinorScaleMode::Natural;
  profile.preferences.metronome_enabled = false;
  profile.preferences.companion_chime_enabled = false;
  profile.preferences.companion_dwell_ms = 650.0;
  profile.preferences.light_paper_staff = false;
  profile.preferences.dark_ui_theme = true;
  profile.preferences.ui_zoom = 1.25;
  profile.preferences.piano_remote_enabled = false;
  profile.warmup_key_bpm["C Major"] = 88.0;
  profile.warmup_key_bpm["D Minor"] = 80.0;
  profile.active_lesson_id = "t3_01";
  profile.lesson_progress["t1_01"] = LessonProgress{
      .status = LessonMasteryStatus::Mastered,
      .best_accuracy = 0.96,
      .best_clean_bpm = 76.0,
      .ladder_60_clean = true,
      .ladder_80_clean = true,
      .ladder_100_clean = true,
      .added_to_srs = true,
      .review_interval_days = 6,
      .review_ease_factor = 2.6,
      .review_repetitions = 2,
      .review_due_epoch_day = today + 6,
      .last_practiced_epoch_day = today,
      .brief_read = true,
      .skeleton_clean = true,
      .phrase_rh_mask = 0x3U,
      .phrase_lh_mask = 0x1U,
      .phrase_both_mask = 0x1U,
      .memory_map_clean = true,
      .memory_blank_clean = true,
  };
  profile.srs_cards.push_back(SrsCard{
      .id = "srs_lesson_t1_01",
      .piece_name = "C Major",
      .section_name = "Tier 1",
      .chord_roadmap_hint = "C -> G7 -> C",
      .interval_days = 1,
      .ease_factor = kDefaultEaseFactor,
      .repetitions = 1,
      .due_epoch_day = today + 1,
      .lesson_id = "t1_01",
  });
  profile.imported_lesson_ids = {"imp_abc123"};
  profile.trouble_spot_queue = {
      TroubleSpotCard{
          .lesson_id = "t3_04",
          .start_bar_index = 2,
          .end_bar_index = 3,
          .target_bpm = 112.0,
          .current_clean_bpm = 76.0,
          .interval_days = 3,
          .ease_factor = 2.6,
          .repetitions = 2,
          .due_epoch_day = today + 3,
      },
  };
  profile.preferences.lesson_show_fingerings = false;
  profile.preferences.lesson_show_harmony = true;
  profile.preferences.warmup_circuit = WarmUpCircuitPreset::Romantic;
  profile.preferences.warmup_show_fingerings = false;
  profile.preferences.flashcard_level = FlashcardLevel::Romantic;
  profile.preferences.etude_level = EtudeDifficultyLevel::Level4AlbertiAndAccidentals;
  profile.preferences.etude_source_mode = EtudeSourceMode::HybridClassical;
  profile.preferences.show_piano_remote_hints = true;
  profile.preferences.my_pieces_studio_tools = true;
  profile.preferences.daily_budget_minutes = 45;
  profile.onboarding = OnboardingState{
      .completed = true,
      .is_beginner_path = false,
      .reading_level = 3,
      .harmony_level = 2,
      .pinned_refresher_ids = {"u0_02", "u0_05"},
  };
  profile.journey = JourneyProgress{
      .mastered_key_indices = {0, 1, 2},
      .reading_streak_for_promotion = 2,
      .step4_rotation_counter = 5,
      .seen_technique_checkpoints = {"thumb_under"},
  };

  const std::string json_text = to_json_string(profile);
  const auto parsed = from_json_string(json_text);
  REQUIRE(parsed.has_value());
  REQUIRE(*parsed == profile);

  SECTION("Missing optional fields fall back cleanly and empty user arrays stay empty") {
    const std::string minimal = R"({
      "schema_version": 2,
      "lesson_progress": {
        "t1_01": {
          "status": 1,
          "best_accuracy": 0.91
        }
      },
      "repertoire_phrases": [],
      "srs_cards": []
    })";
    const auto res = from_json_string(minimal);
    REQUIRE(res.has_value());
    REQUIRE(res->schema_version == 2);
    REQUIRE(res->active_lesson_id == "t1_01");
    REQUIRE(res->lesson_progress.size() == 1U);
    REQUIRE_FALSE(res->lesson_progress.at("t1_01").brief_read);
    REQUIRE_FALSE(res->lesson_progress.at("t1_01").skeleton_clean);
    REQUIRE(res->lesson_progress.at("t1_01").phrase_rh_mask == 0U);
    REQUIRE(res->lesson_progress.at("t1_01").phrase_lh_mask == 0U);
    REQUIRE(res->lesson_progress.at("t1_01").phrase_both_mask == 0U);
    REQUIRE_FALSE(res->lesson_progress.at("t1_01").memory_map_clean);
    REQUIRE_FALSE(res->lesson_progress.at("t1_01").memory_blank_clean);
    REQUIRE(res->imported_lesson_ids.empty());
    REQUIRE(res->trouble_spot_queue.empty());
    REQUIRE(res->repertoire_phrases.empty());
    REQUIRE(res->srs_cards.empty());
    REQUIRE(res->preferences.default_bpm == 72.0);
    REQUIRE_FALSE(res->preferences.dark_ui_theme);
    REQUIRE(res->preferences.ui_zoom == 1.0);
    REQUIRE(res->preferences.piano_remote_enabled);
    REQUIRE_FALSE(res->preferences.show_piano_remote_hints);
    REQUIRE_FALSE(res->preferences.my_pieces_studio_tools);
    REQUIRE(res->preferences.daily_budget_minutes == 30);
    REQUIRE(res->preferences.weekly_goal_days == 4);
    REQUIRE(res->preferences.lesson_show_fingerings);
    REQUIRE(res->preferences.lesson_show_harmony);
    REQUIRE(res->preferences.warmup_circuit == WarmUpCircuitPreset::Foundation);
    REQUIRE(res->preferences.warmup_show_fingerings);
    REQUIRE(res->preferences.flashcard_level == FlashcardLevel::Foundation);
    REQUIRE(res->preferences.etude_level == EtudeDifficultyLevel::Level1Foundations);
    REQUIRE(res->preferences.etude_source_mode == EtudeSourceMode::Procedural);
    REQUIRE(res->warmup_key_bpm.empty());
    REQUIRE_FALSE(res->onboarding.completed);
    REQUIRE(res->onboarding.reading_level == 1);
    REQUIRE(res->onboarding.harmony_level == 1);
  }

  SECTION("Legacy schema_version 1 falls back safely to a clean v2 default profile") {
    const std::string legacy_v1 = R"({
      "schema_version": 1,
      "active_lesson_id": "t6_04",
      "preferences": {
        "sync_weekly_key_to_lesson": true,
        "autopilot_repertoire_first": true
      }
    })";
    const auto res = from_json_string(legacy_v1);
    REQUIRE(res.has_value());
    REQUIRE(res->schema_version == kProfileSchemaVersion);
    REQUIRE_FALSE(res->onboarding.completed);
    REQUIRE(res->onboarding.reading_level == 1);
    REQUIRE_FALSE(res->preferences.show_piano_remote_hints);
    REQUIRE(res->preferences.daily_budget_minutes == 30);
  }

  SECTION("warmup_key_bpm clamps out-of-range values safely on load") {
    const std::string clamped_json = R"({
      "schema_version": 2,
      "warmup_key_bpm": {
        "C Major": 25.0,
        "G Major": 240.0
      }
    })";
    const auto res = from_json_string(clamped_json);
    REQUIRE(res.has_value());
    REQUIRE(res->warmup_key_bpm.at("C Major") == 56.0);
    REQUIRE(res->warmup_key_bpm.at("G Major") == 160.0);
  }

  SECTION("Corrupt JSON, wrong root type, bad field type, and bad schema_version fail safely") {
    REQUIRE_FALSE(from_json_string("{corrupt").has_value());
    REQUIRE_FALSE(from_json_string("[]").has_value());
    REQUIRE_FALSE(from_json_string(R"({"schema_version": 999})").has_value());
    REQUIRE_FALSE(from_json_string(R"({"schema_version": 0})").has_value());
    REQUIRE_FALSE(from_json_string(R"({"schema_version": "bad"})").has_value());
    REQUIRE_FALSE(
        from_json_string(R"({"schema_version": 2, "srs_cards": "not_array"})").has_value());
  }
}

TEST_CASE("save_profile_file and load_profile_file perform atomic disk round-trips",
          "[profile_store]") {
  const auto temp_dir = std::filesystem::temp_directory_path() / "selfano_profile_store_test_dir";
  std::error_code ec;
  std::filesystem::remove_all(temp_dir, ec);

  const auto profile_path = temp_dir / "nested" / "profile.json";
  const auto tmp_path = std::filesystem::path(profile_path.string() + ".tmp");

  UserProfile original = make_default_profile(20779);
  original.preferences.default_bpm = 96.0;
  original.repertoire_phrases.clear(); // Explicit empty repertoire persisted cleanly

  const auto save_res = save_profile_file(profile_path, original);
  REQUIRE(save_res.has_value());
  REQUIRE(std::filesystem::exists(profile_path));
  REQUIRE_FALSE(std::filesystem::exists(tmp_path));

  const auto loaded = load_profile_file(profile_path);
  REQUIRE(loaded.has_value());
  REQUIRE(*loaded == original);

  std::filesystem::remove_all(temp_dir, ec);
}

TEST_CASE("UserProfile round-trips Phase 31 ear drill_mode and autopilot_duration with v1 defaults",
          "[profile_store]") {
  UserProfile profile = make_default_profile(20500);
  profile.ear_progress.drill_mode = EarDrillMode::Progression;
  profile.preferences.autopilot_duration = AutopilotDurationPreset::Focused45;

  const std::string json = to_json_string(profile);
  const auto parsed = from_json_string(json);
  REQUIRE(parsed.has_value());
  REQUIRE(parsed->ear_progress.drill_mode == EarDrillMode::Progression);
  REQUIRE(parsed->preferences.autopilot_duration == AutopilotDurationPreset::Focused45);

  // Minimal v2 JSON lacking Phase 31 fields defaults safely
  const std::string minimal_json = R"({"schema_version":2,"preferences":{"default_bpm":72}})";
  const auto minimal_parsed = from_json_string(minimal_json);
  REQUIRE(minimal_parsed.has_value());
  REQUIRE(minimal_parsed->ear_progress.drill_mode == EarDrillMode::Melody);
  REQUIRE(minimal_parsed->preferences.autopilot_duration == AutopilotDurationPreset::Standard30);
}

TEST_CASE("Phase 37: record_practice_activity, compute_weekly_rhythm, and v1 round-trip",
          "[profile_store][phase37]") {
  // 2026-11-23 is Monday (epoch_day = 20780)
  const std::int64_t mon = 20780;
  const std::int64_t wed = mon + 2;
  const std::int64_t fri = mon + 4;
  const std::int64_t sun = mon + 6;

  UserProfile profile = make_default_profile(mon);
  REQUIRE(profile.preferences.weekly_goal_days == 4);

  // Empty history -> 0 days, -1 days_since_last_session
  const auto empty_rhythm = compute_weekly_rhythm(profile.practice_history, wed, 4);
  REQUIRE(empty_rhythm.days_practiced_this_week == 0);
  REQUIRE(empty_rhythm.weekly_goal_days == 4);
  REQUIRE(empty_rhythm.total_sessions == 0);
  REQUIRE(empty_rhythm.days_since_last_session == -1);

  // Same-day free practice entries merge cleanly without spamming rows
  record_practice_activity(profile, PracticeHistoryEntry{
                                        .epoch_day = mon,
                                        .duration_sec = 180,
                                        .key_name = "C# Minor",
                                        .lesson_runs_completed = 2,
                                        .active_lesson_title = "Waltz Op. 64 No. 2",
                                        .session_kind = "my_pieces",
                                        .active_lesson_id = "imp_waltz",
                                    });
  record_practice_activity(profile, PracticeHistoryEntry{
                                        .epoch_day = mon,
                                        .duration_sec = 240,
                                        .key_name = "C# Minor",
                                        .lesson_runs_completed = 3,
                                        .active_lesson_title = "Waltz Op. 64 No. 2",
                                        .session_kind = "my_pieces",
                                        .active_lesson_id = "imp_waltz",
                                    });
  REQUIRE(profile.practice_history.size() == 1U);
  REQUIRE(profile.practice_history[0].duration_sec == 420);
  REQUIRE(profile.practice_history[0].lesson_runs_completed == 5U);
  REQUIRE(profile.practice_history[0].date_iso == format_epoch_day_iso(mon));
  REQUIRE(profile.practice_history[0].session_kind == "my_pieces");
  REQUIRE(profile.practice_history[0].active_lesson_id == "imp_waltz");

  // Guided session on the same day appends distinctly
  record_practice_activity(profile, PracticeHistoryEntry{
                                        .epoch_day = mon,
                                        .duration_sec = 900,
                                        .key_name = "C Major",
                                        .session_kind = "guided",
                                    });
  REQUIRE(profile.practice_history.size() == 2U);

  // Mid-week progress: Mon + Wed -> 2 of 4 days
  record_practice_activity(profile, PracticeHistoryEntry{
                                        .epoch_day = wed,
                                        .duration_sec = 300,
                                        .session_kind = "curriculum",
                                        .active_lesson_id = "t1_01",
                                    });
  const auto mid_rhythm = compute_weekly_rhythm(profile.practice_history, wed, 4);
  REQUIRE(mid_rhythm.days_practiced_this_week == 2);
  REQUIRE(mid_rhythm.total_sessions == 3);
  REQUIRE(mid_rhythm.days_since_last_session == 0);

  // Goal met: Fri + Sun -> 4 of 4 days
  record_practice_activity(profile, PracticeHistoryEntry{
                                        .epoch_day = fri,
                                        .duration_sec = 200,
                                        .session_kind = "free",
                                    });
  record_practice_activity(profile, PracticeHistoryEntry{
                                        .epoch_day = sun,
                                        .duration_sec = 200,
                                        .session_kind = "free",
                                    });
  const auto goal_rhythm = compute_weekly_rhythm(profile.practice_history, sun, 4);
  REQUIRE(goal_rhythm.days_practiced_this_week == 4);
  REQUIRE(goal_rhythm.days_since_last_session == 0);

  // Lapse of 5 days into next week -> 0 days this week, days_since_last_session == 5
  const auto lapse_rhythm = compute_weekly_rhythm(profile.practice_history, sun + 5, 4);
  REQUIRE(lapse_rhythm.days_practiced_this_week == 0);
  REQUIRE(lapse_rhythm.days_since_last_session == 5);

  // JSON round-trip preserves new fields & clamps weekly_goal_days
  profile.preferences.weekly_goal_days = 5;
  const std::string saved = to_json_string(profile);
  const auto loaded = from_json_string(saved);
  REQUIRE(loaded.has_value());
  REQUIRE(*loaded == profile);
  REQUIRE(loaded->preferences.weekly_goal_days == 5);

  const auto clamped =
      from_json_string(R"({"schema_version":2,"preferences":{"weekly_goal_days":99}})");
  REQUIRE(clamped.has_value());
  REQUIRE(clamped->preferences.weekly_goal_days == 7);
}

TEST_CASE("Phase 38: NextSessionBookmark and 10m/15m preferences round-trip",
          "[profile_store][phase38]") {
  UserProfile profile = make_default_profile(20800);
  REQUIRE_FALSE(profile.next_session_bookmark.has_value());

  profile.next_session_bookmark = NextSessionBookmark{
      .lesson_id = "imp_waltz",
      .phrase_index = 1U,
      .custom_bar_range = std::pair{8U, 15U},
      .hand_mode = LessonHandMode::RightHand,
      .practice_mode = LessonPracticeMode::WaitForNote,
      .target_bpm = 76.0,
      .summary_label = "Phrase 2 (Bars 9-16) · Right hand",
  };
  profile.preferences.autopilot_duration = AutopilotDurationPreset::Compact15;

  const std::string json_text = to_json_string(profile);
  const auto loaded = from_json_string(json_text);
  REQUIRE(loaded.has_value());
  REQUIRE(*loaded == profile);
  REQUIRE(loaded->next_session_bookmark.has_value());
  REQUIRE(loaded->next_session_bookmark->lesson_id == "imp_waltz");
  REQUIRE(loaded->next_session_bookmark->phrase_index == 1U);
  REQUIRE(loaded->next_session_bookmark->custom_bar_range == std::pair{8U, 15U});
  REQUIRE(loaded->next_session_bookmark->target_bpm == 76.0);
  REQUIRE(loaded->preferences.autopilot_duration == AutopilotDurationPreset::Compact15);

  // Minimal v2 JSON preserves Standard30 (0), Focused45 (1), Conservatory60 (2) and nullopt
  // bookmark
  const auto minimal =
      from_json_string(R"({"schema_version":2,"preferences":{"autopilot_duration":1}})");
  REQUIRE(minimal.has_value());
  REQUIRE_FALSE(minimal->next_session_bookmark.has_value());
  REQUIRE(minimal->preferences.autopilot_duration == AutopilotDurationPreset::Focused45);
}

TEST_CASE("Phase 40: LessonProgress bar_mastery round-trips cleanly with v1 backward compat",
          "[profile_store][phase40]") {
  UserProfile profile = make_default_profile(20810);
  LessonProgress lp{};
  lp.status = LessonMasteryStatus::Learning;
  lp.bar_mastery = {
      BarMasteryRecord{.level = BarMasteryLevel::FluentAtTempo, .best_clean_bpm = 112.0},
      BarMasteryRecord{.level = BarMasteryLevel::SlowClean, .best_clean_bpm = 78.0},
      BarMasteryRecord{.level = BarMasteryLevel::WaitClean, .best_clean_bpm = 0.0},
      BarMasteryRecord{.level = BarMasteryLevel::Unplayed, .best_clean_bpm = 0.0},
  };
  profile.lesson_progress["t1_01"] = lp;

  const std::string saved = to_json_string(profile);
  const auto loaded = from_json_string(saved);
  REQUIRE(loaded.has_value());
  REQUIRE(loaded->lesson_progress.contains("t1_01"));
  const auto& loaded_lp = loaded->lesson_progress.at("t1_01");
  REQUIRE(loaded_lp.bar_mastery == lp.bar_mastery);

  // Minimal v2 JSON lacking bar_mastery defaults cleanly to empty vector
  const auto minimal = from_json_string(
      R"({"schema_version":2,"lesson_progress":{"t1_01":{"status":1,"best_accuracy":0.9}}})");
  REQUIRE(minimal.has_value());
  REQUIRE(minimal->lesson_progress.at("t1_01").bar_mastery.empty());
}

TEST_CASE("Phase 41: PracticeRitual, FreshStart detector, and SessionGainsSummary",
          "[profile_store][phase41]") {
  const std::int64_t day0 = 20820;
  UserProfile profile = make_default_profile(day0);

  // 1. Ritual is NEVER offered during onboarding (0 or 1 sessions)
  REQUIRE_FALSE(should_offer_practice_ritual(profile));
  REQUIRE_FALSE(is_fresh_start_return(profile, day0));

  record_practice_activity(profile, PracticeHistoryEntry{
                                        .epoch_day = day0,
                                        .duration_sec = 300,
                                        .key_name = "C Major",
                                        .lesson_runs_completed = 1,
                                        .active_lesson_title = "Minuet in G",
                                        .session_kind = "free",
                                        .active_lesson_id = "t1_01",
                                    });
  REQUIRE_FALSE(should_offer_practice_ritual(profile));

  // 2. Offered starting at 2+ sessions, until saved or dismissed
  record_practice_activity(profile, PracticeHistoryEntry{
                                        .epoch_day = day0 + 1,
                                        .duration_sec = 420,
                                        .key_name = "G Major",
                                        .lesson_runs_completed = 2,
                                        .active_lesson_title = "Minuet in G",
                                        .session_kind = "free",
                                        .active_lesson_id = "t1_01",
                                    });
  REQUIRE(should_offer_practice_ritual(profile));

  // Fresh start detector: 3 days away -> false; 4+ days away -> true
  REQUIRE_FALSE(is_fresh_start_return(profile, day0 + 4)); // 3 days since day0 + 1
  REQUIRE(is_fresh_start_return(profile, day0 + 5));       // 4 days since day0 + 1

  // Saving cue hides prompt; JSON round-trips cleanly with v1 backward compat
  profile.practice_ritual = PracticeRitual{
      .cue_text = "After dinner",
      .target_minutes = 15,
      .dismissed_prompt = false,
  };
  REQUIRE_FALSE(should_offer_practice_ritual(profile));

  const std::string json_text = to_json_string(profile);
  const auto loaded = from_json_string(json_text);
  REQUIRE(loaded.has_value());
  REQUIRE(loaded->practice_ritual == profile.practice_ritual);

  const auto minimal = from_json_string(R"({"schema_version":2})");
  REQUIRE(minimal.has_value());
  REQUIRE(minimal->practice_ritual.cue_text.empty());
  REQUIRE(minimal->practice_ritual.target_minutes == 10);
  REQUIRE_FALSE(minimal->practice_ritual.dismissed_prompt);

  // Dismissed prompt also suppresses offering
  profile.practice_ritual.cue_text.clear();
  profile.practice_ritual.dismissed_prompt = true;
  REQUIRE_FALSE(should_offer_practice_ritual(profile));

  // 3. compute_session_gains & suggest_next_session_bookmark
  LessonScore score{};
  score.meta.id = "t6_04";
  score.meta.title = "Ballade Theme Study";
  score.meta.target_bpm = 96.0;
  score.measures.resize(8U);
  for (std::size_t i = 0; i < 8U; ++i) {
    score.measures[i].bar_number = static_cast<std::uint32_t>(i + 1U);
  }
  score.phrases = {
      LessonPhrase{.label = "Phrase A (Bars 1-4)", .start_bar = 0U, .end_bar = 3U},
      LessonPhrase{.label = "Phrase B (Bars 5-8)", .start_bar = 4U, .end_bar = 7U},
  };

  LessonProgress before{};
  before.best_clean_bpm = 64.0;
  before.bar_mastery = {
      {BarMasteryLevel::WaitClean, 0.0}, {BarMasteryLevel::WaitClean, 0.0},
      {BarMasteryLevel::Unplayed, 0.0},  {BarMasteryLevel::Unplayed, 0.0},
      {BarMasteryLevel::Unplayed, 0.0},  {BarMasteryLevel::Unplayed, 0.0},
      {BarMasteryLevel::Unplayed, 0.0},  {BarMasteryLevel::Unplayed, 0.0},
  };

  LessonProgress after = before;
  after.best_clean_bpm = 76.0;
  after.phrase_rh_mask = 0x1U; // Phrase A cleared
  after.bar_mastery[0] = {BarMasteryLevel::SlowClean, 76.0};
  after.bar_mastery[1] = {BarMasteryLevel::SlowClean, 76.0};
  after.bar_mastery[2] = {BarMasteryLevel::WaitClean, 0.0};
  after.bar_mastery[3] = {BarMasteryLevel::WaitClean, 0.0};

  LessonConfig last_cfg{};
  last_cfg.phrase_index = 0U;
  last_cfg.hand_mode = LessonHandMode::RightHand;
  last_cfg.practice_mode = LessonPracticeMode::SteadyPulse;
  last_cfg.tempo_step = TempoLadderStep::Custom;
  last_cfg.custom_bpm = 76.0;

  const auto gains = compute_session_gains(score, before, after, last_cfg, 540,
                                           "Melody voicing balanced over left hand");
  REQUIRE(gains.lesson_id == "t6_04");
  REQUIRE(gains.lesson_title == "Ballade Theme Study");
  REQUIRE(gains.focused_minutes == 9);
  REQUIRE(gains.bars_before.size() == 8U);
  REQUIRE(gains.bars_after.size() == 8U);
  REQUIRE(gains.bars_upgraded == 4);
  REQUIRE(gains.bpm_delta == 12.0);
  REQUIRE(gains.musicality_highlight == "Melody voicing balanced over left hand");
  REQUIRE(gains.encore_phrase_index == 0U); // cleanest phrase played today
  REQUIRE(gains.suggested_next_bookmark.lesson_id == "t6_04");
  REQUIRE(gains.suggested_next_bookmark.phrase_index == 1U); // stages next phrase B!
}

TEST_CASE("ProfileStore regressions: reject negative uints, sanitize NaN, preserve v1 starter "
          "decks",
          "[profile_store][regression]") {
  SECTION("Negative JSON integers for unsigned fields are rejected instead of wrapping") {
    REQUIRE_FALSE(
        from_json_string(R"({"schema_version":2,"journey":{"step4_rotation_counter":-1}})")
            .has_value());
    REQUIRE_FALSE(
        from_json_string(R"({"schema_version":2,"weekly_key":{"key_index":-1}})").has_value());
  }

  SECTION("NaN fields serialize as finite numbers and round-trip cleanly") {
    UserProfile p = make_default_profile(20860);
    p.lesson_progress["t1_01"].best_accuracy = std::numeric_limits<double>::quiet_NaN();
    const std::string text = to_json_string(p);
    const auto loaded = from_json_string(text);
    REQUIRE(loaded.has_value());
    REQUIRE(loaded->lesson_progress.at("t1_01").best_accuracy == 0.0);
  }

  SECTION("v1 profile migration preserves user fields and seeds starter decks when absent") {
    const auto v1 = from_json_string(R"({
      "schema_version": 1,
      "active_lesson_id": "t2_01",
      "preferences": {"default_bpm": 88.0}
    })");
    REQUIRE(v1.has_value());
    REQUIRE(v1->schema_version == kProfileSchemaVersion);
    REQUIRE(v1->active_lesson_id == "t2_01");
    REQUIRE(v1->preferences.default_bpm == 88.0);
    REQUIRE_FALSE(v1->onboarding.completed);
    REQUIRE_FALSE(v1->repertoire_phrases.empty());
    REQUIRE_FALSE(v1->srs_cards.empty());
  }

  SECTION("NaN in preferences, bookmark, and SRS cards serializes cleanly") {
    UserProfile p = make_default_profile(20860);
    const double nan = std::numeric_limits<double>::quiet_NaN();
    p.preferences.default_bpm = nan;
    p.preferences.chord_window_ms = nan;
    p.preferences.companion_dwell_ms = nan;
    p.preferences.ui_zoom = nan;
    p.srs_cards[0].ease_factor = nan;
    p.next_session_bookmark = NextSessionBookmark{
        .lesson_id = "t1_01",
        .target_bpm = nan,
        .summary_label = "Full piece",
    };
    const std::string text = to_json_string(p);
    const auto loaded = from_json_string(text);
    REQUIRE(loaded.has_value());
    REQUIRE(loaded->preferences.default_bpm == 72.0);
    REQUIRE(loaded->preferences.chord_window_ms == 100.0);
    REQUIRE(loaded->preferences.companion_dwell_ms == 500.0);
    REQUIRE(loaded->preferences.ui_zoom == 1.0);
    REQUIRE(loaded->srs_cards[0].ease_factor == kDefaultEaseFactor);
    REQUIRE(loaded->next_session_bookmark.has_value());
    REQUIRE(loaded->next_session_bookmark->target_bpm == 72.0);
  }

  SECTION("compute_weekly_rhythm and streak handle extreme epoch_day without overflow") {
    std::vector<PracticeHistoryEntry> hist;
    hist.push_back(PracticeHistoryEntry{
        .epoch_day = std::numeric_limits<std::int64_t>::min(),
        .duration_sec = 60,
    });
    const auto r1 = compute_weekly_rhythm(hist, 20860, 4);
    REQUIRE(r1.total_sessions == 1);
    REQUIRE(r1.days_since_last_session == std::numeric_limits<int>::max());

    const auto r2 = compute_weekly_rhythm(hist, std::numeric_limits<std::int64_t>::min(), 4);
    REQUIRE(r2.total_sessions == 1);
    REQUIRE(r2.days_since_last_session == 0);

    REQUIRE(compute_practice_streak_days(hist, std::numeric_limits<std::int64_t>::min()) == 1);
  }

  SECTION("backup_profile_file preserves original file and avoids clobbering existing backups") {
    const auto temp_dir = std::filesystem::temp_directory_path() / "selfano_profile_backup_test";
    std::error_code ec;
    std::filesystem::remove_all(temp_dir, ec);
    std::filesystem::create_directories(temp_dir, ec);

    const auto prof = temp_dir / "profile.json";
    {
      std::ofstream ofs(prof, std::ios::binary);
      ofs << "{corrupt_1";
    }
    const auto b1 = backup_profile_file(prof);
    REQUIRE(b1.has_value());
    REQUIRE(*b1 == std::filesystem::path(prof.string() + ".bak"));
    REQUIRE(std::filesystem::exists(*b1));

    const auto b2 = backup_profile_file(prof);
    REQUIRE(b2.has_value());
    REQUIRE(*b2 == std::filesystem::path(prof.string() + ".bak.1"));
    REQUIRE(std::filesystem::exists(*b2));

    std::filesystem::remove_all(temp_dir, ec);
  }
}
