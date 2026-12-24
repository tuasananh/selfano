#include "core/autopilot.hpp"
#include "core/piano_remote.hpp"
#include "core/pitch.hpp"

#include <catch2/catch_test_macros.hpp>
#include <optional>

using namespace selfano::core;

TEST_CASE("PianoRemote maps all 16 outer 88-key bindings and ignores playable range",
          "[piano_remote]") {
  const PianoRemoteContext ctx{
      .enabled = true,
      .in_midi_monitor = false,
      .active_stage = AutopilotStage::Stage1WarmUp,
      .guard_key_held = false,
      .require_shift_guard = false,
      .score_uses_guard_key = false,
  };

  for (const auto& b : kPianoRemoteBindings) {
    REQUIRE(is_piano_remote_key(b.midi_note));
    REQUIRE(resolve_piano_remote_action(b.midi_note, ctx) == b.action);
    const auto found = find_piano_remote_binding(b.action);
    REQUIRE(found.has_value());
    if (found.has_value()) {
      REQUIRE(found->midi_note == b.midi_note);
    }
  }

  // Playable core range C1 (24) .. B6 (95) must NEVER trigger remote commands.
  for (MidiPitch m = 24; m <= 95; ++m) {
    REQUIRE_FALSE(is_piano_remote_key(m));
    REQUIRE(resolve_piano_remote_action(m, ctx) == PianoRemoteAction::None);
  }

  REQUIRE(resolve_piano_remote_action(103, ctx) == PianoRemoteAction::ResetOrRepeatPass);
  REQUIRE(resolve_piano_remote_action(21, ctx) == PianoRemoteAction::GoHome);
  REQUIRE(resolve_piano_remote_action(22, ctx) == PianoRemoteAction::ToggleCheatSheet);
  REQUIRE(resolve_piano_remote_action(108, ctx) == PianoRemoteAction::ConfirmOrGood);
}

TEST_CASE("PianoRemote pauses in MIDI Monitor, uses A0 shift guard, and keeps CC 67 expressive",
          "[piano_remote][phase37]") {
  SECTION("Disabled globally returns None") {
    const PianoRemoteContext disabled{.enabled = false,
                                      .in_midi_monitor = false,
                                      .active_stage = AutopilotStage::Stage1WarmUp,
                                      .guard_key_held = true};
    REQUIRE(resolve_piano_remote_action(103, disabled) == PianoRemoteAction::None);
    REQUIRE(resolve_piano_remote_action(21, disabled) == PianoRemoteAction::None);
  }

  SECTION("Inside MIDI Monitor all 88 keys pass through for testing") {
    const PianoRemoteContext mon{.enabled = true,
                                 .in_midi_monitor = true,
                                 .active_stage = std::nullopt,
                                 .guard_key_held = true};
    REQUIRE(resolve_piano_remote_action(21, mon) == PianoRemoteAction::None);
    REQUIRE(resolve_piano_remote_action(103, mon) == PianoRemoteAction::None);
    REQUIRE(resolve_piano_remote_action(108, mon) == PianoRemoteAction::None);
  }

  SECTION("Guarded mode requires A0 shift key and never fires GoHome on A0 press") {
    PianoRemoteContext guarded{.enabled = true,
                               .in_midi_monitor = false,
                               .active_stage = std::nullopt,
                               .guard_key_held = false,
                               .require_shift_guard = true,
                               .score_uses_guard_key = false};
    // Unguarded outer keys are ignored
    REQUIRE(resolve_piano_remote_action(103, guarded) == PianoRemoteAction::None);
    REQUIRE(resolve_piano_remote_action(21, guarded) == PianoRemoteAction::None);

    // Holding A0 enables command keys without firing GoHome on A0 itself
    guarded.guard_key_held = true;
    REQUIRE(resolve_piano_remote_action(21, guarded) == PianoRemoteAction::None);
    REQUIRE(resolve_piano_remote_action(103, guarded) == PianoRemoteAction::ResetOrRepeatPass);
    REQUIRE(resolve_piano_remote_action(100, guarded) == PianoRemoteAction::ReplayOrHear);
  }

  SECTION("If the score itself uses A0, outer-key remote yields completely") {
    const PianoRemoteContext uses_a0{.enabled = true,
                                     .in_midi_monitor = false,
                                     .active_stage = AutopilotStage::Stage3Lessons,
                                     .guard_key_held = true,
                                     .require_shift_guard = true,
                                     .score_uses_guard_key = true};
    REQUIRE(resolve_piano_remote_action(21, uses_a0) == PianoRemoteAction::None);
    REQUIRE(resolve_piano_remote_action(103, uses_a0) == PianoRemoteAction::None);
    REQUIRE(resolve_piano_remote_action(108, uses_a0) == PianoRemoteAction::None);
  }

  SECTION(
      "Soft pedal CC 67 never triggers during active play and requires double-tap when stopped") {
    SoftPedalDoubleTapTracker tracker{};

    // Single press and even rapid double-tap during active play never trigger replay
    REQUIRE_FALSE(tracker.on_soft_pedal(true, 1000.0, /*is_actively_playing=*/true));
    REQUIRE_FALSE(tracker.on_soft_pedal(false, 1100.0, true));
    REQUIRE_FALSE(tracker.on_soft_pedal(true, 1200.0, true));
    REQUIRE_FALSE(tracker.on_soft_pedal(false, 1300.0, true));

    // When stopped/paused, a single tap does not trigger
    REQUIRE_FALSE(tracker.on_soft_pedal(true, 2000.0, /*is_actively_playing=*/false));
    REQUIRE_FALSE(tracker.on_soft_pedal(false, 2100.0, false));

    // A second tap within 400 ms triggers replay once
    REQUIRE(tracker.on_soft_pedal(true, 2280.0, false));
    REQUIRE_FALSE(tracker.on_soft_pedal(false, 2350.0, false));

    // A third tap immediately after starts a fresh window (no double-fire)
    REQUIRE_FALSE(tracker.on_soft_pedal(true, 2450.0, false));
    REQUIRE_FALSE(tracker.on_soft_pedal(false, 2500.0, false));

    // A tap > 400 ms later does not trigger
    REQUIRE_FALSE(tracker.on_soft_pedal(true, 3100.0, false));
  }
}

TEST_CASE("Phase 39: PianoRemote v2 documents complete Lesson bindings accurately",
          "[piano_remote][phase39]") {
  const auto b_prev = find_piano_remote_binding(PianoRemoteAction::PrevStage);
  const auto b_next = find_piano_remote_binding(PianoRemoteAction::NextStageOrSkipBlock);
  const auto b_hand = find_piano_remote_binding(PianoRemoteAction::SrsHardOrFocusMode);
  const auto b_loop = find_piano_remote_binding(PianoRemoteAction::NextPromptOrPassage);
  const auto b_accomp = find_piano_remote_binding(PianoRemoteAction::SrsGoodOrPanic);
  const auto b_confirm = find_piano_remote_binding(PianoRemoteAction::ConfirmOrGood);

  REQUIRE(b_prev.has_value());
  REQUIRE(b_next.has_value());
  REQUIRE(b_hand.has_value());
  REQUIRE(b_loop.has_value());
  REQUIRE(b_accomp.has_value());
  REQUIRE(b_confirm.has_value());
  REQUIRE(b_prev->detail.find("Phrase") != std::string_view::npos);
  REQUIRE(b_next->detail.find("Phrase") != std::string_view::npos);
  REQUIRE(b_hand->detail.find("Hand") != std::string_view::npos);
  REQUIRE(b_loop->detail.find("Loop") != std::string_view::npos);
  REQUIRE(b_accomp->detail.find("Accomp") != std::string_view::npos);
  REQUIRE(b_confirm->detail.find("Coach") != std::string_view::npos);
}
