#include "core/harmony_challenge_engine.hpp"

#include <catch2/catch_test_macros.hpp>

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
