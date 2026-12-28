#include "core/harmony_challenge_engine.hpp"
#include "core/key_signature.hpp"
#include "core/pitch.hpp"

#include "midi/chord_grouper.hpp"
#include "midi/midi_event.hpp"

#include "ui/harmony_challenge_view.hpp"

#include <array>
#include <catch2/catch_test_macros.hpp>
#include <cstdint>
#include <utility>
#include <vector>

using namespace selfano::core;

TEST_CASE("HarmonyChallengeEngine checks pitch classes, enforces inversion bass, and builds "
          "example audio",
          "[harmony_challenge][phase47]") {
  HarmonyChallengeEngine eng;
  eng.select_preset_by_id("harm_t2_inversions");
  REQUIRE(eng.current_step().roman == "I6");

  // Missing pitch class (only C + E) -> rejected with helpful feedback.
  const auto miss = eng.submit_chord(std::vector<MidiPitch>{52, 60});
  REQUIRE_FALSE(miss.matched);
  REQUIRE_FALSE(miss.bass_mismatch);
  REQUIRE_FALSE(miss.feedback.empty());

  // Root position C-E-G when I6 (E in bass) is requested -> bass_mismatch!
  const auto wrong_bass = eng.submit_chord(std::vector<MidiPitch>{48, 64, 67});
  REQUIRE_FALSE(wrong_bass.matched);
  REQUIRE(wrong_bass.bass_mismatch);

  // Correct I6 (E3 in bass, C4, G4) -> advances to IV!
  const auto ok_i6 = eng.submit_chord(std::vector<MidiPitch>{52, 60, 67});
  REQUIRE(ok_i6.matched);
  REQUIRE(eng.current_step().roman == "IV");

  // Verify Hear Example returns current chord + resolution notes.
  const auto preview = eng.build_example_playback();
  REQUIRE(preview.size() >= 6U);
}

TEST_CASE("HarmonyChallengeEngine grades Secondary Dominant V7/V -> V and Neapolitan bII6 -> V7",
          "[harmony_challenge][phase47]") {
  HarmonyChallengeEngine eng;
  eng.select_preset_by_id("harm_t4_sec_dom");
  REQUIRE(eng.submit_chord(std::vector<MidiPitch>{48, 60, 64, 67}).matched); // I
  REQUIRE(eng.current_step().roman == "V7/V");
  REQUIRE(eng.submit_chord(std::vector<MidiPitch>{50, 60, 66}).matched); // D7 (D-F#-C)
  REQUIRE(eng.submit_chord(std::vector<MidiPitch>{55, 59, 62}).matched); // V (G-B-D)
  const auto done = eng.submit_chord(std::vector<MidiPitch>{48, 60, 64, 67});
  REQUIRE(done.matched);
  REQUIRE(done.preset_completed);
  REQUIRE(eng.is_complete());

  eng.select_preset_by_id("harm_t6_neapolitan");
  REQUIRE(eng.submit_chord(std::vector<MidiPitch>{43, 58, 62}).matched); // i (Gm)
  REQUIRE(eng.current_step().roman == "bII6");
  // Ab in bass fails bII6 inversion check
  REQUIRE(eng.submit_chord(std::vector<MidiPitch>{44, 60, 63}).bass_mismatch);
  // C in bass (Ab/C) passes!
  REQUIRE(eng.submit_chord(std::vector<MidiPitch>{48, 56, 63}).matched);
}

TEST_CASE("HarmonyChallengeEngine rejects foreign/extra pitch classes while allowing optional 5th",
          "[harmony_challenge][phase47][regression]") {
  HarmonyChallengeEngine eng;
  eng.select_preset_by_id("harm_t1_primary");
  // Chromatic cluster (all 12 pitch classes) must be rejected for C Major
  std::vector<MidiPitch> cluster;
  for (MidiPitch p = 60; p < 72; ++p) {
    cluster.push_back(p);
  }
  const auto bad = eng.submit_chord(cluster);
  REQUIRE_FALSE(bad.matched);
  REQUIRE_FALSE(bad.feedback.empty());

  // Advance cleanly to V7 (G7: G-B-F, optional D)
  REQUIRE(eng.submit_chord(std::vector<MidiPitch>{60, 64, 67}).matched);
  REQUIRE(eng.submit_chord(std::vector<MidiPitch>{60, 65, 69}).matched);
  REQUIRE(eng.current_step().roman == "V7");
  // Full G7 including optional D (62) passes
  REQUIRE(eng.submit_chord(std::vector<MidiPitch>{55, 59, 62, 65}).matched);
}

TEST_CASE("HarmonyChallengeView expected_chord_cardinality groups multi-frame rolled chords",
          "[harmony_challenge][regression]") {
  selfano::ui::HarmonyChallengeView view;
  view.select_preset_by_id("harm_t1_primary");
  REQUIRE(view.expected_chord_cardinality() == 3U);

  selfano::midi::PolyphonicChordGrouper grouper(100.0);
  // Feed C4, E4, G4 8 ms apart across 3 frames
  const std::array<std::pair<std::uint8_t, double>, 3> notes{
      {{60, 100.0}, {64, 108.0}, {67, 116.0}}};
  std::vector<selfano::midi::PlayedChord> flushed;
  for (const auto& [pitch, ts] : notes) {
    grouper.push_event(selfano::midi::MidiNoteEvent{
        .note = pitch,
        .velocity = 96,
        .is_note_on = true,
        .is_soft_pedal = false,
        .from_hardware = true,
        .timestamp_ms = ts,
    });
    (void)grouper.flush_if_cardinality(view.expected_chord_cardinality(), ts);
    grouper.update(ts);
    for (auto& ch : grouper.take_completed_chords()) {
      flushed.push_back(std::move(ch));
    }
  }
  REQUIRE(flushed.size() == 1U);
  REQUIRE(flushed[0].notes.size() == 3U);
  bool chime = false;
  view.on_played_chord(flushed[0], chime);
  REQUIRE(view.engine().current_step_index() == 1U);
  REQUIRE(view.engine().current_step().roman == "IV");
}

TEST_CASE("HarmonyChallengeEngine transposes presets dynamically to any target key and includes "
          "Tier 3, 5, and 8 presets",
          "[harmony_challenge][phase47]") {
  HarmonyChallengeEngine eng;
  eng.select_preset_by_id("harm_t1_primary");
  const auto g_maj = make_key_signature(1, Mode::Major).value();
  eng.set_target_key(g_maj);
  REQUIRE(eng.is_transposed());
  REQUIRE(eng.preset().key == g_maj);
  REQUIRE(eng.current_step().chord_name == "G Major");
  // G-B-D passes I in G Major
  REQUIRE(eng.submit_chord(std::vector<MidiPitch>{55, 59, 62}).matched);
  // C-E-G passes IV in G Major
  REQUIRE(eng.submit_chord(std::vector<MidiPitch>{60, 64, 67}).matched);
  // D-F#-C passes V7 in G Major
  REQUIRE(eng.submit_chord(std::vector<MidiPitch>{50, 54, 60}).matched);
  // G-B-D resolves home
  REQUIRE(eng.submit_chord(std::vector<MidiPitch>{55, 59, 62}).preset_completed);

  eng.clear_target_key();
  REQUIRE_FALSE(eng.is_transposed());
  REQUIRE(eng.current_step().chord_name == "C Major");

  // Verify new Tier 3, 5, and 8 presets exist and resolve
  eng.select_preset_by_id("harm_t3_minor_cadence");
  REQUIRE(eng.preset().id == "harm_t3_minor_cadence");
  eng.select_preset_by_id("harm_t5_modal_mixture");
  REQUIRE(eng.preset().id == "harm_t5_modal_mixture");
  eng.select_preset_by_id("harm_t8_deceptive_aug6");
  REQUIRE(eng.preset().id == "harm_t8_deceptive_aug6");
}
