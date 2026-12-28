#include "core/foundations_engine.hpp"
#include "core/pitch.hpp"

#include <catch2/catch_test_macros.hpp>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <limits>
#include <vector>

using namespace selfano::core;

TEST_CASE("Unit 0 catalog JSON loads and validates all 6 foundation lessons",
          "[foundations][phase45]") {
  const auto path = std::filesystem::path(SELFANO_SOURCE_ASSETS_DIR) / "lessons" / "unit0.json";
  const auto res = load_unit0_catalog_file(path);
  REQUIRE(res.has_value());
  REQUIRE(res->size() == 6U);
  REQUIRE((*res)[0].id == "u0_01");
  REQUIRE((*res)[5].id == "u0_06");
  for (const auto& m : *res) {
    REQUIRE_FALSE(m.title.empty());
    REQUIRE_FALSE(m.bullets.empty());
    REQUIRE(parse_foundation_lesson_id(m.id).has_value());
  }
}

TEST_CASE("FoundationsEngine u0_01 through u0_04 complete cleanly via MIDI",
          "[foundations][phase45]") {
  FoundationsEngine eng;

  for (const auto lid :
       {FoundationLessonId::PostureAndMap, FoundationLessonId::Landmarks,
        FoundationLessonId::PulseAndRhythm, FoundationLessonId::AccidentalsAndKeys}) {
    eng.load_lesson(lid, 80.0);
    REQUIRE_FALSE(eng.steps().empty());
    REQUIRE_FALSE(eng.is_complete());

    double t = 1000.0;
    const double beat_ms = 60000.0 / 80.0;
    for (std::size_t i = 0; i < eng.steps().size(); ++i) {
      const auto& st = eng.steps()[i];
      if (st.pitch_off_rhythm) {
        const double tap_t = 1000.0 + st.expected_beat_offset * beat_ms;
        REQUIRE(eng.on_note_on(60, 90, true, tap_t));
        eng.on_note_off(60, tap_t + 150.0);
      } else {
        t += 400.0;
        std::vector<std::uint8_t> vels(st.expected_midi.size(), 90U);
        REQUIRE(eng.on_played_chord(st.expected_midi, vels, true, t));
      }
    }
    REQUIRE(eng.is_complete());
  }
}

TEST_CASE("FoundationsEngine u0_05 verifies finger legato gap/overlap, staccato gate, and p vs f "
          "dynamics (+ virtual fallback)",
          "[foundations][phase45]") {
  FoundationsEngine eng;
  eng.load_lesson(FoundationLessonId::ToneAndTouch, 60.0); // 1000 ms per beat
  REQUIRE_FALSE(eng.steps().empty());

  SECTION("Hardware MIDI grades legato (<=50ms gap, <=120ms overlap, pedal off), staccato (<45%), "
          "and p (<62) vs f (>82)") {
    double t = 1000.0;
    for (std::size_t i = 0; i < eng.steps().size(); ++i) {
      const auto& st = eng.steps()[i];
      const MidiPitch m = st.expected_midi.front();
      if (st.require_legato) {
        // Play smoothly with 20ms gap (clean legato, pedal off)
        REQUIRE(eng.on_note_on(m, 76, true, t));
        eng.on_note_off(m, t + 480.0);
        t += 500.0; // 20 ms gap <= 50 ms
      } else if (st.require_staccato) {
        // Hold 200ms < 450ms (45% of 1000ms beat)
        REQUIRE(eng.on_note_on(m, 78, true, t));
        eng.on_note_off(m, t + 200.0);
        t += 600.0;
      } else if (st.require_soft_dynamics) {
        // First try too loud -> rejected!
        REQUIRE_FALSE(eng.on_note_on(m, 95, true, t));
        eng.on_note_off(m, t + 100.0);
        t += 200.0;
        // Now play soft (<62) -> accepted!
        REQUIRE(eng.on_note_on(m, 48, true, t));
        eng.on_note_off(m, t + 300.0);
        t += 500.0;
      } else if (st.require_loud_dynamics) {
        // First try too soft -> rejected!
        REQUIRE_FALSE(eng.on_note_on(m, 50, true, t));
        eng.on_note_off(m, t + 100.0);
        t += 200.0;
        // Now play bold (>82) -> accepted!
        REQUIRE(eng.on_note_on(m, 96, true, t));
        eng.on_note_off(m, t + 300.0);
        t += 500.0;
      }
    }
    REQUIRE(eng.is_complete());
    REQUIRE(eng.touch_metrics().legato_clean >= 3);
    REQUIRE(eng.touch_metrics().staccato_clean >= 3);
    REQUIRE(eng.touch_metrics().soft_phrase_ok);
    REQUIRE(eng.touch_metrics().loud_phrase_ok);
  }

  SECTION("Virtual keyboard gracefully waives velocity gate with informative flag") {
    double t = 1000.0;
    for (std::size_t i = 0; i < eng.steps().size(); ++i) {
      const auto& st = eng.steps()[i];
      const MidiPitch m = st.expected_midi.front();
      REQUIRE(eng.on_note_on(m, 96, false, t)); // virtual keyboard fixed vel=96
      eng.on_note_off(m, t + (st.require_staccato ? 180.0 : 480.0));
      t += 500.0;
    }
    REQUIRE(eng.is_complete());
    REQUIRE(eng.touch_metrics().virtual_input_used);
  }
}

TEST_CASE("FoundationsEngine u0_06 verifies I-IV-V-I chords and syncopated sustain pedal (+ skip)",
          "[foundations][phase45]") {
  FoundationsEngine eng;
  eng.load_lesson(FoundationLessonId::ChordsAndPedal, 72.0);
  REQUIRE(eng.steps().size() == 4U);

  SECTION("Syncopated pedal press 100ms after chord & clean lift on next chord passes") {
    double t = 1000.0;
    for (std::size_t i = 0; i < eng.steps().size(); ++i) {
      const auto expected = eng.steps()[i].expected_midi;
      std::vector<std::uint8_t> vels(expected.size(), 84U);
      if (i > 0U) {
        // Lift pedal right on next chord onset (within ±180ms)
        eng.on_damper_pedal(false, t - 20.0);
      }
      REQUIRE(eng.on_played_chord(expected, vels, true, t));
      // Press pedal 100ms AFTER chord onset (20..350ms window)
      eng.on_damper_pedal(true, t + 100.0);
      t += 1200.0;
    }
    REQUIRE(eng.is_complete());
    REQUIRE(eng.touch_metrics().pedal_changes_clean >= 3);
  }

  SECTION("Users without a pedal can skip the pedal check cleanly") {
    eng.skip_pedal_requirement();
    double t = 1000.0;
    for (std::size_t i = 0; i < eng.steps().size(); ++i) {
      const auto expected = eng.steps()[i].expected_midi;
      std::vector<std::uint8_t> vels(expected.size(), 84U);
      REQUIRE(eng.on_played_chord(expected, vels, true, t));
      t += 800.0;
    }
    REQUIRE(eng.is_complete());
    REQUIRE(eng.touch_metrics().pedal_skipped);
  }
}

TEST_CASE("FoundationsEngine regressions: overlapping finger legato, wrong-note staccato, and "
          "double pedal-up bounds",
          "[foundations][phase45][regression]") {
  SECTION("u0_05 overlapping finger legato (50ms overlap) scores 3/3 clean transitions") {
    FoundationsEngine eng;
    eng.load_lesson(FoundationLessonId::ToneAndTouch, 60.0);
    // C4 down 0, D4 down 500, C4 up 550, E4 down 1000, D4 up 1050, F4 down 1500, E4 up 1550, F4 up
    // 2000
    REQUIRE(eng.on_note_on(60, 76, true, 0.0));
    REQUIRE(eng.on_note_on(62, 76, true, 500.0));
    eng.on_note_off(60, 550.0);
    REQUIRE(eng.on_note_on(64, 76, true, 1000.0));
    eng.on_note_off(62, 1050.0);
    REQUIRE(eng.on_note_on(65, 76, true, 1500.0));
    eng.on_note_off(64, 1550.0);
    eng.on_note_off(65, 2000.0);
    REQUIRE(eng.touch_metrics().legato_transitions == 3);
    REQUIRE(eng.touch_metrics().legato_clean == 3);
  }

  SECTION("u0_05 wrong-note release during staccato does not pollute staccato_notes") {
    FoundationsEngine eng;
    eng.load_lesson(FoundationLessonId::ToneAndTouch, 60.0);
    // Complete 4 legato notes
    double t = 0.0;
    for (MidiPitch m : {MidiPitch{60}, MidiPitch{62}, MidiPitch{64}, MidiPitch{65}}) {
      REQUIRE(eng.on_note_on(m, 76, true, t));
      eng.on_note_off(m, t + 480.0);
      t += 500.0;
    }
    // Play first staccato note G4 (67) cleanly
    REQUIRE(eng.on_note_on(67, 76, true, t));
    eng.on_note_off(67, t + 180.0);
    t += 500.0;
    REQUIRE(eng.touch_metrics().staccato_notes == 1);
    // Press wrong note C4 (60) and release slowly -> must NOT increment staccato_notes
    REQUIRE_FALSE(eng.on_note_on(60, 76, true, t));
    eng.on_note_off(60, t + 600.0);
    REQUIRE(eng.touch_metrics().staccato_notes == 1);
  }

  SECTION("u0_06 duplicate pedal-up never causes pedal_changes_clean > pedal_changes_total") {
    FoundationsEngine eng;
    eng.load_lesson(FoundationLessonId::ChordsAndPedal, 72.0);
    const std::vector<MidiPitch> c_maj{60, 64, 67};
    const std::vector<std::uint8_t> vels{84, 84, 84};
    REQUIRE(eng.on_played_chord(c_maj, vels, true, 1000.0));
    eng.on_damper_pedal(true, 1100.0);
    eng.on_damper_pedal(false, 1120.0);
    eng.on_damper_pedal(false, 1140.0);
    REQUIRE(eng.touch_metrics().pedal_changes_clean <= eng.touch_metrics().pedal_changes_total);
  }

  SECTION("load_unit0_catalog_json returns std::unexpected on wrong-type fields without throwing") {
    const auto bad_title = load_unit0_catalog_json(R"({"lessons":[{"id":"u0_01","title":12345}]})");
    REQUIRE_FALSE(bad_title.has_value());
    const auto bad_mins =
        load_unit0_catalog_json(R"({"lessons":[{"id":"u0_01","estimated_minutes":"fast"}]})");
    REQUIRE_FALSE(bad_mins.has_value());
  }

  SECTION("on_note_off at now_ms == 0.0 releases once and NaN bpm falls back cleanly") {
    FoundationsEngine eng;
    eng.load_lesson(FoundationLessonId::ToneAndTouch, std::numeric_limits<double>::quiet_NaN());
    REQUIRE(eng.bpm() == 72.0);
    // Advance past the 4 legato steps (indices 0..3) to the first staccato step (index 4)
    double t = 0.0;
    for (int i = 0; i < 4; ++i) {
      const auto m = eng.steps()[eng.active_step_index()].expected_midi.front();
      REQUIRE(eng.on_note_on(m, 76, true, t));
      eng.on_note_off(m, t + 100.0);
      t += 120.0;
    }
    const auto stac = eng.steps()[eng.active_step_index()].expected_midi.front();
    REQUIRE(eng.on_note_on(stac, 76, true, 0.0));
    eng.on_note_off(stac, 0.0);
    eng.on_note_off(stac, 0.0); // Duplicate release at t=0 must not double-count
    REQUIRE(eng.touch_metrics().staccato_notes == 1);
  }

  SECTION("u0_05 enforces crisp legato gap and staccato release; u0_06 gates on syncopated pedal") {
    FoundationsEngine eng;
    eng.load_lesson(FoundationLessonId::ToneAndTouch, 60.0);
    REQUIRE(eng.on_note_on(60, 76, true, 0.0));
    eng.on_note_off(60, 200.0);
    // 300ms detached gap -> rejected and steps back to C4 so player practices smooth connection
    REQUIRE_FALSE(eng.on_note_on(62, 76, true, 500.0));
    REQUIRE(eng.active_step_index() == 0U);

    // Advance cleanly through all 4 legato steps
    double t = 1000.0;
    for (MidiPitch m : {MidiPitch{60}, MidiPitch{62}, MidiPitch{64}, MidiPitch{65}}) {
      REQUIRE(eng.on_note_on(m, 76, true, t));
      eng.on_note_off(m, t + 480.0);
      t += 500.0;
    }
    REQUIRE(eng.active_step_index() == 4U);
    // Long hold on staccato G4 (> 450ms) must NOT advance step
    REQUIRE(eng.on_note_on(67, 76, true, t));
    eng.on_note_off(67, t + 600.0);
    REQUIRE(eng.active_step_index() == 4U);
    // Crisp bounce (< 450ms) DOES advance step
    t += 700.0;
    REQUIRE(eng.on_note_on(67, 76, true, t));
    eng.on_note_off(67, t + 150.0);
    REQUIRE(eng.active_step_index() == 5U);

    // u0_06 must hold step until syncopated pedal press lands
    eng.load_lesson(FoundationLessonId::ChordsAndPedal, 72.0);
    const std::vector<MidiPitch> c_maj{60, 64, 67};
    const std::vector<std::uint8_t> vels{84, 84, 84};
    REQUIRE(eng.on_played_chord(c_maj, vels, true, 1000.0));
    REQUIRE(eng.active_step_index() == 0U);
    eng.on_damper_pedal(true, 1100.0);
    REQUIRE(eng.active_step_index() == 1U);
  }
}
