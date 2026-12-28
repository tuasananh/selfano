#include "core/key_signature.hpp"
#include "core/lesson_score.hpp"
#include "core/midi_file_importer.hpp"
#include "core/pitch.hpp"

#include <algorithm>
#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>
#include <cstdint>
#include <expected>
#include <string>
#include <vector>

using Catch::Approx;
using namespace selfano::core;

namespace {

void push_u16_be(std::vector<std::uint8_t>& out, std::uint16_t v) {
  out.push_back(static_cast<std::uint8_t>((v >> 8U) & 0xFFU));
  out.push_back(static_cast<std::uint8_t>(v & 0xFFU));
}

void push_u32_be(std::vector<std::uint8_t>& out, std::uint32_t v) {
  out.push_back(static_cast<std::uint8_t>((v >> 24U) & 0xFFU));
  out.push_back(static_cast<std::uint8_t>((v >> 16U) & 0xFFU));
  out.push_back(static_cast<std::uint8_t>((v >> 8U) & 0xFFU));
  out.push_back(static_cast<std::uint8_t>(v & 0xFFU));
}

void push_vlq(std::vector<std::uint8_t>& out, std::uint32_t v) {
  std::uint8_t buf[4];
  int n = 0;
  buf[n++] = static_cast<std::uint8_t>(v & 0x7FU);
  while ((v >>= 7U) > 0U) {
    buf[n++] = static_cast<std::uint8_t>((v & 0x7FU) | 0x80U);
  }
  for (int i = n - 1; i >= 0; --i) {
    out.push_back(buf[i]);
  }
}

std::vector<std::uint8_t> build_smf(std::uint16_t format, std::uint16_t ppq,
                                    const std::vector<std::vector<std::uint8_t>>& tracks) {
  std::vector<std::uint8_t> out{'M', 'T', 'h', 'd'};
  push_u32_be(out, 6U);
  push_u16_be(out, format);
  push_u16_be(out, static_cast<std::uint16_t>(tracks.size()));
  push_u16_be(out, ppq);
  for (const auto& t : tracks) {
    out.insert(out.end(), {'M', 'T', 'r', 'k'});
    push_u32_be(out, static_cast<std::uint32_t>(t.size()));
    out.insert(out.end(), t.begin(), t.end());
  }
  return out;
}

} // namespace

TEST_CASE("MidiFileImporter parses Format 0 SMF with running status, tempo/key/meter, CC 64, and "
          "hysteresis split",
          "[midi_importer][phase48]") {
  std::vector<std::uint8_t> trk;
  // Track name "Nocturne Sketch"
  const std::string tname = "Nocturne Sketch";
  push_vlq(trk, 0);
  trk.insert(trk.end(), {0xFF, 0x03, static_cast<std::uint8_t>(tname.size())});
  trk.insert(trk.end(), tname.begin(), tname.end());
  // Tempo: 96 BPM -> 625000 us = 0x098968
  push_vlq(trk, 0);
  trk.insert(trk.end(), {0xFF, 0x51, 0x03, 0x09, 0x89, 0x68});
  // Time sig: 3/4
  push_vlq(trk, 0);
  trk.insert(trk.end(), {0xFF, 0x58, 0x04, 0x03, 0x02, 0x18, 0x08});
  // Key sig: G Major (+1 sharp, major)
  push_vlq(trk, 0);
  trk.insert(trk.end(), {0xFF, 0x59, 0x02, 0x01, 0x00});
  // CC 64 damper pedal down at tick 0
  push_vlq(trk, 0);
  trk.insert(trk.end(), {0xB0, 64, 127});

  // Bar 1 (ppq=480): Bass G3 (55) + Treble G4 (67), then running-status B4 (71), D5 (74)
  push_vlq(trk, 0);
  trk.insert(trk.end(), {0x90, 55, 76});
  push_vlq(trk, 0);
  trk.insert(trk.end(), {67, 92}); // Running status NoteOn!
  push_vlq(trk, 480);
  trk.insert(trk.end(), {67, 0}); // Running status NoteOff (vel=0)
  push_vlq(trk, 0);
  trk.insert(trk.end(), {71, 88});
  push_vlq(trk, 480);
  trk.insert(trk.end(), {71, 0});
  push_vlq(trk, 0);
  trk.insert(trk.end(), {74, 90});
  push_vlq(trk, 480);
  trk.insert(trk.end(), {74, 0});
  push_vlq(trk, 0);
  trk.insert(trk.end(), {55, 0});
  // Pedal up at end of bar 1
  push_vlq(trk, 0);
  trk.insert(trk.end(), {0xB0, 64, 0});
  // End of track
  push_vlq(trk, 0);
  trk.insert(trk.end(), {0xFF, 0x2F, 0x00});

  const auto smf = build_smf(0, 480, {trk});
  REQUIRE(is_midi_file_bytes(smf));

  const auto res = import_midi_bytes(smf);
  REQUIRE(res.has_value());
  const auto& sc = res->score;
  REQUIRE(sc.meta.title == "Nocturne Sketch");
  REQUIRE(sc.meta.target_bpm == Approx(96.0));
  REQUIRE(sc.meta.time_signature.numerator == 3);
  REQUIRE(sc.meta.time_signature.denominator == 4);
  REQUIRE(sc.meta.key.fifths == 1);
  REQUIRE(sc.meta.key.mode == Mode::Major);
  REQUIRE(sc.measures.size() == 1U);
  REQUIRE_FALSE(sc.pedals.empty());
  REQUIRE_FALSE(sc.measures[0].harmony.empty());

  // Verify G3 went to bass and G4/B4/D5 went to treble!
  bool found_bass_g3 = false;
  for (const auto& ev : sc.measures[0].bass_events) {
    for (const auto& n : ev.notes) {
      if (n.midi == 55) {
        found_bass_g3 = true;
      }
    }
  }
  REQUIRE(found_bass_g3);

  bool found_treble_g4 = false;
  for (const auto& ev : sc.measures[0].treble_events) {
    for (const auto& n : ev.notes) {
      if (n.midi == 67) {
        found_treble_g4 = true;
      }
    }
  }
  REQUIRE(found_treble_g4);
  REQUIRE(validate_lesson_score(sc).has_value());
}

TEST_CASE("MidiFileImporter preserves Format 1 two-hand tracks and handles triplets cleanly",
          "[midi_importer][phase48]") {
  // Track 0 (RH): 3 eighth-note triplets in beat 1 (ppq=480 -> ticks 0, 160, 320)
  std::vector<std::uint8_t> rh;
  const std::uint8_t trip_pitches[3] = {64, 67, 72};
  for (int i = 0; i < 3; ++i) {
    push_vlq(rh, 0);
    rh.insert(rh.end(), {0x90, trip_pitches[i], 88});
    push_vlq(rh, 160);
    rh.insert(rh.end(), {0x80, trip_pitches[i], 0});
  }
  push_vlq(rh, 0);
  rh.insert(rh.end(), {0xFF, 0x2F, 0x00});

  // Track 1 (LH): Whole note C4 (60) even though it sits on split point — Track 1 stays LH!
  std::vector<std::uint8_t> lh;
  push_vlq(lh, 0);
  lh.insert(lh.end(), {0x90, 60, 74});
  push_vlq(lh, 1920);
  lh.insert(lh.end(), {0x80, 60, 0});
  push_vlq(lh, 0);
  lh.insert(lh.end(), {0xFF, 0x2F, 0x00});

  const auto smf = build_smf(1, 480, {rh, lh});
  const auto res = import_midi_bytes(smf);
  REQUIRE(res.has_value());
  const auto& sc = res->score;
  REQUIRE(sc.measures.size() == 1U);

  // LH C4 preserved on bass staff via 2-track Format 1 detection
  REQUIRE_FALSE(sc.measures[0].bass_events.empty());
  REQUIRE_FALSE(sc.measures[0].bass_events[0].is_rest);
  REQUIRE(sc.measures[0].bass_events[0].notes[0].midi == 60);

  // Triplet events detected on treble staff
  bool has_tuplet = false;
  for (const auto& ev : sc.measures[0].treble_events) {
    if (ev.tuplet.has_value()) {
      has_tuplet = true;
    }
  }
  REQUIRE(has_tuplet);
  REQUIRE(validate_lesson_score(sc).has_value());
}

TEST_CASE("MidiFileImporter rejects malformed headers, SMPTE division, and empty tracks cleanly",
          "[midi_importer][phase48]") {
  const std::vector<std::uint8_t> bad_magic{'R', 'I', 'F', 'F', 0, 0, 0, 6, 0, 0, 0, 1, 1, 0};
  REQUIRE_FALSE(is_midi_file_bytes(bad_magic));
  REQUIRE_FALSE(import_midi_bytes(bad_magic).has_value());

  // SMPTE negative division (0x8000 bit set)
  const auto smpte = build_smf(0, 0xE728, {{0x00, 0xFF, 0x2F, 0x00}});
  REQUIRE_FALSE(import_midi_bytes(smpte).has_value());

  // Empty note track
  const auto empty_trk = build_smf(0, 480, {{0x00, 0xFF, 0x2F, 0x00}});
  REQUIRE_FALSE(import_midi_bytes(empty_trk).has_value());
}

TEST_CASE("MidiFileImporter handles non-UTF8 track names, mixed straight+triplet, out-of-range "
          "notes, pedal bounds, tick-0 meter overrides, 1/8 meter, System Common, and ties",
          "[midi_importer][phase48][regression]") {
  SECTION("Non-UTF8 FF 03 track title sanitizes cleanly and serializes to JSON without throwing") {
    std::vector<std::uint8_t> trk;
    push_vlq(trk, 0);
    // Shift-JIS / invalid UTF-8 bytes
    trk.insert(trk.end(), {0xFF, 0x03, 0x06, 0x82, 0xA0, 'A', 'B', 0xFF, 0xFE});
    push_vlq(trk, 0);
    trk.insert(trk.end(), {0x90, 60, 80});
    push_vlq(trk, 480);
    trk.insert(trk.end(), {0x80, 60, 0});
    push_vlq(trk, 0);
    trk.insert(trk.end(), {0xFF, 0x2F, 0x00});

    const auto res = import_midi_bytes(build_smf(0, 480, {trk}));
    REQUIRE(res.has_value());
    std::expected<LessonScore, std::string> parsed = std::unexpected(std::string("unparsed"));
    REQUIRE_NOTHROW([&] {
      const std::string json = lesson_score_to_json(res->score);
      parsed = lesson_score_from_json(json);
    }());
    REQUIRE(parsed.has_value());
  }

  SECTION("Mixed straight 16th + eighth-triplet preserves all notes without dropping to rest") {
    std::vector<std::uint8_t> trk;
    // Note 1 at tick 120 (straight 16th), Note 2 at tick 160 (triplet), Note 3 at tick 480
    push_vlq(trk, 120);
    trk.insert(trk.end(), {0x90, 60, 84});
    push_vlq(trk, 40);
    trk.insert(trk.end(), {0x80, 60, 0});
    push_vlq(trk, 0);
    trk.insert(trk.end(), {0x90, 64, 84});
    push_vlq(trk, 160);
    trk.insert(trk.end(), {0x80, 64, 0});
    push_vlq(trk, 160);
    trk.insert(trk.end(), {0x90, 67, 84});
    push_vlq(trk, 480);
    trk.insert(trk.end(), {0x80, 67, 0});
    push_vlq(trk, 0);
    trk.insert(trk.end(), {0xFF, 0x2F, 0x00});

    const auto res = import_midi_bytes(build_smf(0, 480, {trk}));
    REQUIRE(res.has_value());
    REQUIRE(validate_lesson_score(res->score).has_value());
    std::vector<MidiPitch> found;
    for (const auto& ev : res->score.measures[0].treble_events) {
      for (const auto& n : ev.notes) {
        found.push_back(n.midi);
      }
    }
    REQUIRE(std::ranges::find(found, 60) != found.end());
    REQUIRE(std::ranges::find(found, 64) != found.end());
    REQUIRE(std::ranges::find(found, 67) != found.end());
  }

  SECTION("Out-of-88-key MIDI pitches fold into [21, 108] with warning") {
    std::vector<std::uint8_t> trk;
    push_vlq(trk, 0);
    trk.insert(trk.end(), {0x90, 12, 80}); // C0 (< 21)
    push_vlq(trk, 0);
    trk.insert(trk.end(), {0x90, 120, 80}); // C9 (> 108)
    push_vlq(trk, 480);
    trk.insert(trk.end(), {0x80, 12, 0});
    push_vlq(trk, 0);
    trk.insert(trk.end(), {0x80, 120, 0});
    push_vlq(trk, 0);
    trk.insert(trk.end(), {0xFF, 0x2F, 0x00});

    const auto res = import_midi_bytes(build_smf(0, 480, {trk}));
    REQUIRE(res.has_value());
    REQUIRE(validate_lesson_score(res->score).has_value());
    REQUIRE_FALSE(res->warnings.empty());
  }

  SECTION("CC 64 pedal spans past last note or max_measures do not fail validation") {
    std::vector<std::uint8_t> trk;
    push_vlq(trk, 0);
    trk.insert(trk.end(), {0x90, 60, 80});
    push_vlq(trk, 480);
    trk.insert(trk.end(), {0x80, 60, 0});
    // Pedal down/up way past bar 1
    push_vlq(trk, 2400);
    trk.insert(trk.end(), {0xB0, 64, 127});
    push_vlq(trk, 480);
    trk.insert(trk.end(), {0xB0, 64, 0});
    push_vlq(trk, 0);
    trk.insert(trk.end(), {0xFF, 0x2F, 0x00});

    const auto res = import_midi_bytes(build_smf(0, 480, {trk}));
    REQUIRE(res.has_value());
    REQUIRE(validate_lesson_score(res->score).has_value());
    REQUIRE(res->score.pedals.empty());
  }

  SECTION("Multiple FF 58 time signatures at tick 0 resolve to final tick-0 meter") {
    std::vector<std::uint8_t> trk;
    push_vlq(trk, 0);
    trk.insert(trk.end(), {0xFF, 0x58, 0x04, 0x04, 0x02, 0x18, 0x08}); // 4/4
    push_vlq(trk, 0);
    trk.insert(trk.end(), {0xFF, 0x58, 0x04, 0x03, 0x02, 0x18, 0x08}); // 3/4
    push_vlq(trk, 0);
    trk.insert(trk.end(), {0x90, 60, 80});
    push_vlq(trk, 1440);
    trk.insert(trk.end(), {0x80, 60, 0});
    push_vlq(trk, 0);
    trk.insert(trk.end(), {0xFF, 0x2F, 0x00});

    const auto res = import_midi_bytes(build_smf(0, 480, {trk}));
    REQUIRE(res.has_value());
    REQUIRE(res->score.meta.time_signature.numerator == 3);
    REQUIRE(res->score.meta.time_signature.denominator == 4);
    REQUIRE(validate_lesson_score(res->score).has_value());
  }

  SECTION("1/8 time signature imports with exact 240-tick measure") {
    std::vector<std::uint8_t> trk;
    push_vlq(trk, 0);
    trk.insert(trk.end(), {0xFF, 0x58, 0x04, 0x01, 0x03, 0x18, 0x08}); // 1/8
    push_vlq(trk, 0);
    trk.insert(trk.end(), {0x90, 64, 80});
    push_vlq(trk, 240);
    trk.insert(trk.end(), {0x80, 64, 0});
    push_vlq(trk, 0);
    trk.insert(trk.end(), {0xFF, 0x2F, 0x00});

    const auto res = import_midi_bytes(build_smf(0, 480, {trk}));
    REQUIRE(res.has_value());
    REQUIRE(res->score.meta.time_signature.numerator == 1);
    REQUIRE(res->score.meta.time_signature.denominator == 8);
    REQUIRE(validate_lesson_score(res->score).has_value());
  }

  SECTION("System Common 0xF6 does not desync; Meta cancels running status; default_bpm clamps") {
    // 0xF6 (Tune Request, 0 data bytes) before NoteOn
    std::vector<std::uint8_t> trk_f6;
    push_vlq(trk_f6, 0);
    trk_f6.push_back(0xF6);
    push_vlq(trk_f6, 0);
    trk_f6.insert(trk_f6.end(), {0x90, 60, 80});
    push_vlq(trk_f6, 480);
    trk_f6.insert(trk_f6.end(), {0x80, 60, 0});
    push_vlq(trk_f6, 0);
    trk_f6.insert(trk_f6.end(), {0xFF, 0x2F, 0x00});

    MidiImportOptions opts{};
    opts.default_bpm = 0.0; // Should clamp safely
    const auto res_f6 = import_midi_bytes(build_smf(0, 480, {trk_f6}), opts);
    REQUIRE(res_f6.has_value());
    REQUIRE(res_f6->score.meta.target_bpm >= 30.0);
    REQUIRE(res_f6->score.meta.target_bpm <= 240.0);

    // Meta cancels running status per SMF 1.0
    std::vector<std::uint8_t> trk_meta_rs;
    push_vlq(trk_meta_rs, 0);
    trk_meta_rs.insert(trk_meta_rs.end(), {0x90, 60, 80});
    push_vlq(trk_meta_rs, 0);
    trk_meta_rs.insert(trk_meta_rs.end(), {0xFF, 0x01, 0x01, 'x'});
    push_vlq(trk_meta_rs, 480);
    trk_meta_rs.insert(trk_meta_rs.end(), {60, 0}); // Illegal running status after Meta
    push_vlq(trk_meta_rs, 0);
    trk_meta_rs.insert(trk_meta_rs.end(), {0xFF, 0x2F, 0x00});
    REQUIRE_FALSE(import_midi_bytes(build_smf(0, 480, {trk_meta_rs})).has_value());
  }

  SECTION("Cross-barline held note ties cleanly into the next measure") {
    std::vector<std::uint8_t> trk;
    // D4 (62) starts at beat 3 (tick 960) of bar 1 and lasts 1440 ticks (into bar 2 beat 2)
    push_vlq(trk, 960);
    trk.insert(trk.end(), {0x90, 62, 82});
    push_vlq(trk, 1440);
    trk.insert(trk.end(), {0x80, 62, 0});
    push_vlq(trk, 0);
    trk.insert(trk.end(), {0xFF, 0x2F, 0x00});

    const auto res = import_midi_bytes(build_smf(0, 480, {trk}));
    REQUIRE(res.has_value());
    REQUIRE(validate_lesson_score(res->score).has_value());
    REQUIRE(res->score.measures.size() == 2U);
    bool bar1_tie_start = false;
    for (const auto& ev : res->score.measures[0].treble_events) {
      for (const auto& n : ev.notes) {
        if (n.midi == 62 && n.tie_start) {
          bar1_tie_start = true;
        }
      }
    }
    bool bar2_tie_stop = false;
    for (const auto& ev : res->score.measures[1].treble_events) {
      for (const auto& n : ev.notes) {
        if (n.midi == 62 && n.tie_stop) {
          bar2_tie_stop = true;
        }
      }
    }
    REQUIRE(bar1_tie_start);
    REQUIRE(bar2_tie_stop);
  }

  SECTION("Large VLQ delta with small division does not trigger signed integer overflow") {
    std::vector<std::uint8_t> trk;
    push_vlq(trk, 4); // half a beat at division=8 -> 240 ticks
    trk.insert(trk.end(), {0x90, 60, 80});
    push_vlq(trk, 35791392U); // * 60 = 2147483520 ticks (near INT_MAX)
    trk.insert(trk.end(), {0x80, 60, 0});
    push_vlq(trk, 0);
    trk.insert(trk.end(), {0xFF, 0x2F, 0x00});

    const auto res = import_midi_bytes(build_smf(0, 8, {trk}));
    REQUIRE(res.has_value());
    REQUIRE(validate_lesson_score(res->score).has_value());
  }

  SECTION("Format 2, truncated MTrk, and GM channel 10 percussion are handled safely") {
    const auto fmt2 = build_smf(2, 480, {{0x00, 0xFF, 0x2F, 0x00}});
    REQUIRE_FALSE(import_midi_bytes(fmt2).has_value());

    // Truncated MTrk chunk length
    auto trunc = build_smf(0, 480, {{0x00, 0x90, 60, 80, 0x00, 0xFF, 0x2F, 0x00}});
    trunc.resize(trunc.size() - 3U);
    REQUIRE_FALSE(import_midi_bytes(trunc).has_value());

    // Channel 10 (0x99 / 0x89) percussion only -> rejected as no pitched piano notes
    std::vector<std::uint8_t> drums;
    push_vlq(drums, 0);
    drums.insert(drums.end(), {0x99, 36, 100});
    push_vlq(drums, 480);
    drums.insert(drums.end(), {0x89, 36, 0});
    push_vlq(drums, 0);
    drums.insert(drums.end(), {0xFF, 0x2F, 0x00});
    REQUIRE_FALSE(import_midi_bytes(build_smf(0, 480, {drums})).has_value());
  }
}
