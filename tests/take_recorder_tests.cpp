#include "core/lesson_engine.hpp"
#include "core/pitch.hpp"
#include "core/profile_store.hpp"
#include "core/take_recorder.hpp"

#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>
#include <filesystem>
#include <span>
#include <system_error>
#include <vector>

using Catch::Approx;
using namespace selfano::core;

TEST_CASE("TakeRecorder pairs NoteOn/NoteOff, trims leading silence, and closes hanging notes",
          "[take_recorder][phase46]") {
  TakeRecorder rec;
  REQUIRE_FALSE(rec.is_recording());

  rec.start_recording("t1_01", 84.0, 1000.0);
  REQUIRE(rec.is_recording());

  // 450 ms of leading silence before first note.
  rec.record_note_on(60, 82, 1450.0);
  rec.record_note_off(60, 1750.0);
  // Hanging note (never released before stop_recording).
  rec.record_note_on(64, 96, 1800.0);
  REQUIRE(rec.recorded_note_count() == 2U);

  const RecordedTake take = rec.stop_recording(2200.0, 20500, true);
  REQUIRE_FALSE(rec.is_recording());
  REQUIRE(take.lesson_id == "t1_01");
  REQUIRE(take.recorded_epoch_day == 20500);
  REQUIRE(take.bpm == Approx(84.0));
  REQUIRE(take.duration_ms == Approx(750.0));

  const auto notes = build_playback_notes(take);
  REQUIRE(notes.size() == 2U);
  REQUIRE(notes[0].midi == 60);
  REQUIRE(notes[0].velocity == 82);
  REQUIRE(notes[0].start_ms == Approx(0.0));
  REQUIRE(notes[0].duration_ms == Approx(300.0));

  REQUIRE(notes[1].midi == 64);
  REQUIRE(notes[1].velocity == 96);
  REQUIRE(notes[1].start_ms == Approx(350.0));
  REQUIRE(notes[1].duration_ms == Approx(400.0));
}

TEST_CASE("TakeRecorder extends note durations with CC 64 damper pedal and tracks replay cursor",
          "[take_recorder][phase46]") {
  TakeRecorder rec;
  rec.start_recording("t5_02", 72.0, 500.0);

  // Press pedal before releasing chord notes.
  rec.record_damper_pedal(true, 600.0);
  rec.record_note_on(48, 70, 620.0);
  rec.record_note_on(60, 90, 620.0);
  rec.record_note_off(48, 720.0);
  rec.record_note_off(60, 740.0);
  // Lift pedal at 1220 ms (600 ms after first note onset).
  rec.record_damper_pedal(false, 1220.0);
  // Retrigger C4 cleanly after pedal lift.
  rec.record_note_on(60, 84, 1300.0);
  rec.record_note_off(60, 1500.0);

  const RecordedTake take = rec.stop_recording(1600.0, 20501, true);
  const auto notes = build_playback_notes(take);
  REQUIRE(notes.size() == 3U);

  // Both C3 and C4 were sustained by the pedal until offset 600 ms (1220 - 620).
  REQUIRE(notes[0].midi == 48);
  REQUIRE(notes[0].start_ms == Approx(0.0));
  REQUIRE(notes[0].duration_ms == Approx(600.0));

  REQUIRE(notes[1].midi == 60);
  REQUIRE(notes[1].start_ms == Approx(0.0));
  REQUIRE(notes[1].duration_ms == Approx(600.0));

  REQUIRE(notes[2].midi == 60);
  REQUIRE(notes[2].start_ms == Approx(680.0));
  REQUIRE(notes[2].duration_ms == Approx(200.0));

  // Replay cursor queries: during pedal sustain (400 ms), both 48 and 60 are active.
  const auto mid_sustain =
      active_replay_midi_notes(std::span<const LessonPlaybackNote>(notes), 400.0);
  REQUIRE(mid_sustain == std::vector<MidiPitch>{48, 60});

  // In the gap between pedal lift (600 ms) and retrigger (680 ms), no notes are active.
  REQUIRE(active_replay_midi_notes(std::span<const LessonPlaybackNote>(notes), 640.0).empty());

  // During retrigger (750 ms), only 60 is active.
  REQUIRE(active_replay_midi_notes(std::span<const LessonPlaybackNote>(notes), 750.0) ==
          std::vector<MidiPitch>{60});
}

TEST_CASE("TakeRecorder JSON and atomic file persistence round-trip cleanly",
          "[take_recorder][phase46]") {
  TakeRecorder rec;
  rec.start_recording("imp_ballade/01", 96.0, 0.0);
  rec.record_note_on(67, 88, 100.0);
  rec.record_note_off(67, 450.0);
  const RecordedTake orig = rec.stop_recording(500.0, 20502, false);

  REQUIRE(sanitize_take_filename("imp_ballade/01") == "imp_ballade_01.json");

  const std::filesystem::path tmp_file = std::filesystem::temp_directory_path() /
                                         "selfano_take_test" /
                                         sanitize_take_filename(orig.lesson_id);
  std::error_code ec;
  std::filesystem::remove_all(tmp_file.parent_path(), ec);

  const auto saved = save_take_file(tmp_file, orig);
  REQUIRE(saved.has_value());

  const auto loaded = load_take_file(tmp_file);
  REQUIRE(loaded.has_value());
  REQUIRE(*loaded == orig);

  std::filesystem::remove_all(tmp_file.parent_path(), ec);
}

TEST_CASE("LessonProgress persists take metadata and mastery self-check cleanly",
          "[profile_store][take_recorder][phase46]") {
  UserProfile p = make_default_profile(20500);
  auto& lp = p.lesson_progress["t1_01"];
  lp.status = LessonMasteryStatus::Mastered;
  lp.last_recorded_epoch_day = 20500;
  lp.recorded_bpm = 88.5;
  lp.mastery_self_check_confirmed = true;

  const std::string json_text = to_json_string(p);
  const auto parsed = from_json_string(json_text);
  REQUIRE(parsed.has_value());
  const auto it = parsed->lesson_progress.find("t1_01");
  REQUIRE(it != parsed->lesson_progress.end());
  REQUIRE(it->second.last_recorded_epoch_day == 20500);
  REQUIRE(it->second.recorded_bpm == Approx(88.5));
  REQUIRE(it->second.mastery_self_check_confirmed);
}

TEST_CASE("TakeRecorder preserves out-of-order earlier notes on trim and supports prebuilt replay",
          "[take_recorder][phase46][regression]") {
  TakeRecorder rec;
  rec.start_recording("t1_01", 80.0, 1000.0);
  rec.record_note_on(60, 80, 2000.0); // offset 1000
  rec.record_note_on(64, 80, 1500.0); // out-of-order earlier offset 500
  rec.record_note_off(64, 1800.0);    // offset 800
  rec.record_note_off(60, 2500.0);    // offset 1500
  const RecordedTake take = rec.stop_recording(2600.0, 20500, true);
  const auto notes = build_playback_notes(take);
  REQUIRE(notes.size() == 2U);
  REQUIRE(notes[0].midi == 64);
  REQUIRE(notes[0].start_ms == Approx(0.0));
  REQUIRE(notes[1].midi == 60);
  REQUIRE(notes[1].start_ms == Approx(500.0));

  const auto active = active_replay_midi_notes(std::span<const LessonPlaybackNote>(notes), 600.0);
  REQUIRE(active == std::vector<MidiPitch>{60});
}
