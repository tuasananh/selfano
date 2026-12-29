#include "core/lesson_library.hpp"
#include "core/onboarding.hpp"
#include "core/pitch.hpp"
#include "core/profile_store.hpp"

#include <catch2/catch_test_macros.hpp>
#include <cstddef>
#include <filesystem>
#include <vector>

using namespace selfano::core;

TEST_CASE("OnboardingEngine Brand New path routes cleanly to Unit 0 and Level 1",
          "[onboarding][phase44]") {
  OnboardingEngine eng;
  REQUIRE(eng.screen() == OnboardingScreen::MeetYourPiano);

  eng.on_midi_note(60, true);
  eng.confirm_audio_heard();
  eng.on_sustain_pedal(true);
  REQUIRE(eng.handshake().midi_key_seen);
  REQUIRE(eng.handshake().audio_confirmed);
  REQUIRE(eng.handshake().pedal_seen);

  eng.advance_from_handshake();
  REQUIRE(eng.screen() == OnboardingScreen::StartingPoint);

  eng.choose_brand_new();
  REQUIRE(eng.screen() == OnboardingScreen::PlanReady);
  REQUIRE(eng.path() == OnboardingPath::BrandNew);
  REQUIRE(eng.snapshot().course_tier == 0);
  REQUIRE(eng.snapshot().reading_level == 1);
  REQUIRE(eng.snapshot().starting_lesson_id == "u0_01");

  eng.set_daily_budget(15);
  UserProfile profile = make_default_profile(20870);
  eng.apply_to_profile(profile);
  REQUIRE(profile.onboarding.completed);
  REQUIRE(profile.onboarding.is_beginner_path);
  REQUIRE(profile.onboarding.reading_level == 1);
  REQUIRE(profile.preferences.daily_budget_minutes == 15);
}

TEST_CASE("OnboardingEngine 2-Minute Bench Check-In grades Reading RT, Snippets, Chords, and "
          "Refreshers deterministically",
          "[onboarding][phase44]") {
  OnboardingEngine eng;
  eng.choose_virtual_fallback();
  REQUIRE(eng.screen() == OnboardingScreen::StartingPoint);
  REQUIRE(eng.handshake().using_virtual_fallback);

  SECTION("Fast accurate reading + snippets A/B/C clean + 3/3 chords -> Reading L5, Tier 8") {
    double t = 1000.0;
    eng.choose_played_before(t);
    REQUIRE(eng.screen() == OnboardingScreen::BenchCheckIn);
    REQUIRE(eng.checkin_stage() == CheckInStage::ReadingSpeed);
    REQUIRE(eng.reading_prompt_count() == 10U);

    // Answer all 10 reading prompts cleanly in 800 ms each -> Level 5
    for (std::size_t i = 0; i < 10U; ++i) {
      t += 800.0;
      const auto expected = eng.current_reading_prompt().expected_midi;
      if (i == 3U) {
        // Verify Step above C4 is D4 (62), not E4
        REQUIRE(expected == std::vector<MidiPitch>{62});
      }
      REQUIRE(eng.submit_reading_notes(expected, t));
    }
    REQUIRE(eng.checkin_stage() == CheckInStage::PlayingFeel);
    REQUIRE(eng.snapshot().reading_level == 5);
    REQUIRE(eng.active_snippet_index() == 0);

    // Complete Snippet A cleanly -> advances to Snippet B
    const std::size_t len_a = eng.current_snippet().size();
    REQUIRE(len_a >= 4U);
    for (std::size_t i = 0; i < len_a; ++i) {
      const auto expected = eng.current_snippet()[eng.snippet_step_index()].expected_midi;
      REQUIRE(eng.submit_snippet_notes(expected));
    }
    REQUIRE(eng.checkin_stage() == CheckInStage::PlayingFeel);
    REQUIRE(eng.active_snippet_index() == 1);

    // Complete Snippet B cleanly -> advances to Snippet C
    const std::size_t len_b = eng.current_snippet().size();
    REQUIRE(len_b >= 4U);
    for (std::size_t i = 0; i < len_b; ++i) {
      const auto expected = eng.current_snippet()[eng.snippet_step_index()].expected_midi;
      REQUIRE(eng.submit_snippet_notes(expected));
    }
    REQUIRE(eng.checkin_stage() == CheckInStage::PlayingFeel);
    REQUIRE(eng.active_snippet_index() == 2);

    // Complete Snippet C cleanly -> Tier 8
    const std::size_t len_c = eng.current_snippet().size();
    REQUIRE(len_c >= 4U);
    for (std::size_t i = 0; i < len_c; ++i) {
      const auto expected = eng.current_snippet()[eng.snippet_step_index()].expected_midi;
      REQUIRE(eng.submit_snippet_notes(expected));
    }
    REQUIRE(eng.checkin_stage() == CheckInStage::BasicChords);
    REQUIRE(eng.snapshot().course_tier == 8);

    // Answer 3 chords in inversions: C (E4-G4-C5), Am (C4-E4-A4), G7 (F3-G3-B3)
    REQUIRE(eng.submit_chord_notes(std::vector<MidiPitch>{64, 67, 72}));
    REQUIRE(eng.submit_chord_notes(std::vector<MidiPitch>{60, 64, 69}));
    REQUIRE(eng.submit_chord_notes(std::vector<MidiPitch>{53, 55, 59}));
    REQUIRE(eng.checkin_stage() == CheckInStage::BasicsChecklist);
    REQUIRE(eng.snapshot().harmony_level == 2);

    // Pin 2 refreshers and finish
    eng.toggle_refresher(1); // u0_02
    eng.toggle_refresher(4); // u0_05
    eng.finish_checklist();
    REQUIRE(eng.screen() == OnboardingScreen::PlanReady);
    REQUIRE_FALSE(eng.snapshot().rationale.empty());

    // Manual nudges work & clamp cleanly
    eng.nudge_reading_level(-3);
    eng.nudge_course_tier(-5);
    REQUIRE(eng.snapshot().reading_level == 2);
    REQUIRE(eng.snapshot().course_tier == 3);

    UserProfile profile = make_default_profile(20870);
    eng.apply_to_profile(profile);
    REQUIRE(profile.onboarding.completed);
    REQUIRE(profile.onboarding.reading_level == 2);
    REQUIRE(profile.onboarding.harmony_level == 2);
    REQUIRE(profile.onboarding.pinned_refresher_ids == std::vector<std::string>{"u0_02", "u0_05"});
    REQUIRE(profile.active_lesson_id == "t3_01");
  }

  SECTION("Slow reading (>2500ms) + 'Feels hard' exit on Snippet A -> Reading L1, Tier 1") {
    double t = 1000.0;
    eng.choose_played_before(t);
    for (std::size_t i = 0; i < 10U; ++i) {
      t += 3100.0; // slow RT -> Level 1
      const auto expected = eng.current_reading_prompt().expected_midi;
      REQUIRE(eng.submit_reading_notes(expected, t));
    }
    REQUIRE(eng.snapshot().reading_level == 1);
    REQUIRE(eng.checkin_stage() == CheckInStage::PlayingFeel);

    eng.mark_snippet_feels_hard();
    REQUIRE(eng.snapshot().course_tier == 1);
    REQUIRE(eng.checkin_stage() == CheckInStage::BasicChords);

    eng.skip_chord_prompt();
    eng.skip_chord_prompt();
    eng.skip_chord_prompt();
    REQUIRE(eng.snapshot().harmony_level == 1);
    REQUIRE(eng.checkin_stage() == CheckInStage::BasicsChecklist);
  }

  SECTION("Low reading (<50%) + 'Feels hard' on Snippet A routes gently to Unit 0") {
    double t = 1000.0;
    eng.choose_played_before(t);
    for (std::size_t i = 0; i < 10U; ++i) {
      eng.skip_reading_prompt(t += 500.0);
    }
    eng.mark_snippet_feels_hard();
    REQUIRE(eng.snapshot().course_tier == 0);
    REQUIRE(eng.snapshot().starting_lesson_id == "u0_01");
  }
}

TEST_CASE("OnboardingEngine preserves Unit 0 with LessonLibrary, rejects chromatic clusters, and "
          "resets jump_to_screen stats",
          "[onboarding][phase44][regression]") {
  SECTION("Brand New apply_to_profile preserves u0_01 even when LessonLibrary is supplied") {
    LessonLibrary library;
    REQUIRE(library.load_built_in_from_directory(std::filesystem::path(SELFANO_SOURCE_ASSETS_DIR) /
                                                 "lessons"));
    OnboardingEngine eng;
    eng.choose_brand_new();
    UserProfile profile = make_default_profile(20870);
    eng.apply_to_profile(profile, &library);
    REQUIRE(profile.active_lesson_id == "u0_01");
  }

  SECTION("Chord check rejects chromatic cluster / foreign pitch classes") {
    OnboardingEngine eng;
    double t = 1000.0;
    eng.choose_played_before(t);
    for (std::size_t i = 0; i < 10U; ++i) {
      eng.skip_reading_prompt(t += 500.0);
    }
    eng.mark_snippet_feels_hard();
    REQUIRE(eng.checkin_stage() == CheckInStage::BasicChords);
    // Chromatic cluster containing C-E-G plus C# and D must NOT pass C Major
    REQUIRE_FALSE(eng.submit_chord_notes(std::vector<MidiPitch>{60, 61, 62, 64, 67}));
    // Am with extra F# must NOT pass
    REQUIRE_FALSE(eng.submit_chord_notes(std::vector<MidiPitch>{57, 60, 64, 66}));
    // G7 with optional D (50) SHOULD pass
    REQUIRE(eng.submit_chord_notes(std::vector<MidiPitch>{50, 53, 55, 59}));
  }

  SECTION("jump_to_screen(BenchCheckIn) clears prior reading hits and RTs") {
    OnboardingEngine eng;
    eng.choose_played_before(1000.0);
    const auto expected = eng.current_reading_prompt().expected_midi;
    REQUIRE(eng.submit_reading_notes(expected, 1500.0));
    eng.jump_to_screen(OnboardingScreen::BenchCheckIn, 2000.0);
    for (std::size_t i = 0; i < 10U; ++i) {
      eng.skip_reading_prompt(2500.0 + static_cast<double>(i) * 500.0);
    }
    REQUIRE(eng.snapshot().reading_accuracy == 0.0);
  }

  SECTION("2.1s/note or 70% reading stays in Reading Level 1; 1.7s at 80% earns Reading Level 2") {
    {
      OnboardingEngine eng;
      double t = 1000.0;
      eng.choose_played_before(t);
      for (std::size_t i = 0; i < 10U; ++i) {
        t += 2100.0; // >1800ms -> stays Level 1
        REQUIRE(eng.submit_reading_notes(eng.current_reading_prompt().expected_midi, t));
      }
      REQUIRE(eng.snapshot().reading_level == 1);
    }
    {
      OnboardingEngine eng;
      double t = 1000.0;
      eng.choose_played_before(t);
      for (std::size_t i = 0; i < 10U; ++i) {
        t += 1650.0;
        if (i < 7U) {
          REQUIRE(eng.submit_reading_notes(eng.current_reading_prompt().expected_midi, t));
        } else {
          eng.skip_reading_prompt(t); // 70% < 80% -> stays Level 1
        }
      }
      REQUIRE(eng.snapshot().reading_level == 1);
    }
    {
      OnboardingEngine eng;
      double t = 1000.0;
      eng.choose_played_before(t);
      for (std::size_t i = 0; i < 10U; ++i) {
        t += 1700.0;
        if (i < 8U) {
          REQUIRE(eng.submit_reading_notes(eng.current_reading_prompt().expected_midi, t));
        } else {
          eng.skip_reading_prompt(t); // 80% at 1700ms -> earns Level 2
        }
      }
      REQUIRE(eng.snapshot().reading_level == 2);
    }
  }
}
