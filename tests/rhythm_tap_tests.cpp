#include "core/profile_store.hpp"
#include "core/rhythm_tap_engine.hpp"
#include "core/technique_checkpoints.hpp"

#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>
#include <string>
#include <vector>

using Catch::Approx;
using namespace selfano::core;

TEST_CASE("RhythmTapEngine grades single-key onset timing cleanly across count-in and beats",
          "[rhythm_tap][phase47]") {
  RhythmTapEngine eng;
  eng.select_preset_by_id("rhy_t1_basics");
  eng.set_bpm(100.0); // 600 ms per beat
  REQUIRE(eng.state() == RhythmPlaybackState::Idle);

  eng.start();
  REQUIRE(eng.state() == RhythmPlaybackState::CountIn);
  REQUIRE(eng.count_in_beats_remaining() == 4);

  // Advance through 4-beat count-in (4 * 600 = 2400 ms).
  int clicks = 0;
  for (int i = 0; i < 40; ++i) {
    const auto tk = eng.update(60.0);
    if (tk.metronome_click) {
      ++clicks;
    }
  }
  REQUIRE(eng.state() == RhythmPlaybackState::Running);
  REQUIRE(clicks >= 4);

  // Tap on beat 0 right away (OnBeat).
  const auto r0 = eng.on_tap(60);
  REQUIRE(r0.accepted);
  REQUIRE(r0.grade == TapTimingGrade::OnBeat);

  // Advance 520 ms (80 ms early for beat 1 at 600 ms -> Early, within tolerance).
  (void)eng.update(520.0);
  const auto r1 = eng.on_tap(64); // Any key works in single-key mode.
  REQUIRE(r1.accepted);
  REQUIRE(r1.grade == TapTimingGrade::Early);

  // Advance to beat 2 + 100 ms late -> Late.
  (void)eng.update(780.0);
  const auto r2 = eng.on_tap(67);
  REQUIRE(r2.accepted);
  REQUIRE(r2.grade == TapTimingGrade::Late);

  // Tap in the middle of a rest (extra tap).
  (void)eng.update(300.0);
  const auto rx = eng.on_tap(60);
  REQUIRE_FALSE(rx.accepted);
  REQUIRE(rx.grade == TapTimingGrade::Extra);
}

TEST_CASE("RhythmTapEngine separates LH (< C4) and RH (>= C4) for Chopin 3:2 polyrhythm",
          "[rhythm_tap][phase47]") {
  RhythmTapEngine eng;
  eng.select_preset_by_id("rhy_t8_poly_3_2");
  REQUIRE(eng.preset().two_hand_polyrhythm);
  eng.set_bpm(60.0); // 1000 ms per beat

  eng.start();
  // Count-in is 2 beats (2000 ms).
  (void)eng.update(2000.0);
  REQUIRE(eng.state() == RhythmPlaybackState::Running);

  // Beat 0: both LH (48 < C4) and RH (64 >= C4) hit beat 0 independently!
  const auto lh0 = eng.on_tap(48);
  REQUIRE(lh0.accepted);
  REQUIRE(lh0.hand == RhythmHandLane::LeftHand);

  const auto rh0 = eng.on_tap(64);
  REQUIRE(rh0.accepted);
  REQUIRE(rh0.hand == RhythmHandLane::RightHand);

  // Beat 2/3 (666.7 ms): RH triplet 2 hits cleanly; LH should NOT match RH's target.
  (void)eng.update(667.0);
  REQUIRE_FALSE(eng.on_tap(48).accepted);
  const auto rh2 = eng.on_tap(67);
  REQUIRE(rh2.accepted);
  REQUIRE(rh2.hand == RhythmHandLane::RightHand);

  // Beat 1.0 (1000 ms): LH beat 2 hits cleanly.
  (void)eng.update(333.0);
  const auto lh2 = eng.on_tap(48);
  REQUIRE(lh2.accepted);
  REQUIRE(lh2.hand == RhythmHandLane::LeftHand);
}

TEST_CASE("TechniqueCheckpoints triggers once per tier milestone and persists cleanly",
          "[technique_checkpoints][phase47]") {
  UserProfile p = make_default_profile(20800);
  const auto* cp1 = next_due_technique_checkpoint(p, 1);
  REQUIRE(cp1 != nullptr);
  REQUIRE(cp1->id_str == "tech_thumb_under");

  mark_technique_checkpoint_seen(p, cp1->id_str);
  REQUIRE(next_due_technique_checkpoint(p, 1) == nullptr);

  // At Tier 2, Forearm Rotation becomes due.
  const auto* cp2 = next_due_technique_checkpoint(p, 2);
  REQUIRE(cp2 != nullptr);
  REQUIRE(cp2->id_str == "tech_wrist_rotation");

  // Profile JSON round-trip preserves seen_technique_checkpoints.
  const std::string text = to_json_string(p);
  const auto parsed = from_json_string(text);
  REQUIRE(parsed.has_value());
  REQUIRE(parsed->journey.seen_technique_checkpoints ==
          std::vector<std::string>{"tech_thumb_under"});
  REQUIRE(next_due_technique_checkpoint(*parsed, 1) == nullptr);
}

TEST_CASE("RhythmTapEngine regressions: extra taps reduce accuracy, count-in double-tap gives "
          "feedback, huge dt completes immediately",
          "[rhythm_tap][phase47][regression]") {
  SECTION("Spamming extra taps reduces accuracy below 1.0") {
    RhythmTapEngine eng;
    eng.select_preset_by_id("rhy_t1_basics");
    eng.set_bpm(60.0);
    eng.start();
    (void)eng.update(4000.0); // finish count-in
    REQUIRE(eng.on_tap(60).accepted);
    (void)eng.update(350.0);
    for (int i = 0; i < 10; ++i) {
      REQUIRE_FALSE(eng.on_tap(60).accepted);
    }
    REQUIRE(eng.accuracy() < 0.5);
  }

  SECTION("Double-tap during CountIn final tolerance window records Extra with feedback") {
    RhythmTapEngine eng;
    eng.select_preset_by_id("rhy_t8_poly_3_2");
    eng.set_bpm(60.0); // 1000 ms/beat, count-in 2000 ms
    eng.start();
    (void)eng.update(1920.0); // 80 ms before beat 0 (within tolerance)
    const auto first = eng.on_tap(48);
    REQUIRE(first.accepted);
    const auto second = eng.on_tap(48);
    REQUIRE_FALSE(second.accepted);
    REQUIRE(second.grade == TapTimingGrade::Extra);
    REQUIRE_FALSE(second.feedback.empty());
  }

  SECTION("Huge dt_ms jumping past CountIn and entire pass transitions to Completed immediately") {
    RhythmTapEngine eng;
    eng.select_preset_by_id("rhy_t1_basics");
    eng.set_bpm(60.0);
    eng.start();
    const auto res = eng.update(30000.0);
    REQUIRE(res.just_completed);
    REQUIRE(eng.state() == RhythmPlaybackState::Completed);
  }

  SECTION("New 3/4 waltz, 16th-note bursts, and 12/8 bel canto presets load and validate") {
    RhythmTapEngine eng;
    for (const char* pid : {"rhy_t2_waltz", "rhy_t5_sixteenth_bursts", "rhy_t6_bel_canto_12_8"}) {
      eng.select_preset_by_id(pid);
      REQUIRE(eng.preset().id == pid);
      REQUIRE_FALSE(eng.targets().empty());
    }
  }
}
