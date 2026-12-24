#include "core/foundations_engine.hpp"

#include <catch2/catch_test_macros.hpp>
#include <filesystem>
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
