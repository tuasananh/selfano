#include "core/etude_engine.hpp"
#include "core/key_signature.hpp"
#include "core/lesson_score.hpp"
#include "core/pitch.hpp"
#include "core/sight_reading_corpus.hpp"

#include <algorithm>
#include <array>
#include <catch2/catch_test_macros.hpp>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <limits>
#include <optional>
#include <set>
#include <utility>
#include <vector>

using namespace selfano::core;

namespace {

std::set<std::uint8_t> allowed_key_pitch_classes(KeySignature key) {
  std::set<std::uint8_t> pcs;
  for (int i = 0; i < 7; ++i) {
    const auto letter = static_cast<NoteLetter>(i);
    const Accidental acc = key_accidental_for(key, letter);
    pcs.insert(pitch_class(SpelledNote{.letter = letter, .accidental = acc, .octave = 4}));
  }
  return pcs;
}

void verify_system_invariants(const EtudeSystem& sys, KeySignature key, EtudeHandMode hand_mode,
                              EtudeMaxJump max_jump, std::uint32_t expected_first_bar) {
  const auto allowed_pcs = allowed_key_pitch_classes(key);
  std::optional<int> prev_melody_step;

  for (std::size_t b = 0; b < 4; ++b) {
    const auto& m = sys.measures[b];
    REQUIRE(m.bar_number == expected_first_bar + static_cast<std::uint32_t>(b));

    if (hand_mode == EtudeHandMode::RightHand || hand_mode == EtudeHandMode::EasyHandsTogether) {
      REQUIRE_FALSE(m.treble_events.empty());
      int sum = 0;
      for (const auto& ev : m.treble_events) {
        REQUIRE(ev.beat_start == sum);
        sum += static_cast<int>(ev.duration);
        if (!ev.is_rest) {
          REQUIRE(ev.notes.size() == 1);
          REQUIRE(ev.midi.size() == 1);
          REQUIRE(allowed_pcs.contains(pitch_class(ev.notes[0])));
          REQUIRE(ev.midi[0] >= 60);
          REQUIRE(ev.midi[0] <= 79);
          const int cur_step = diatonic_step(ev.notes[0]);
          if (prev_melody_step.has_value()) {
            REQUIRE(std::abs(cur_step - *prev_melody_step) <= static_cast<int>(max_jump));
          }
          prev_melody_step = cur_step;
        }
      }
      REQUIRE(sum == 4);
    } else {
      REQUIRE(m.treble_events.empty());
    }

    if (hand_mode == EtudeHandMode::LeftHand || hand_mode == EtudeHandMode::EasyHandsTogether) {
      REQUIRE_FALSE(m.bass_events.empty());
      int sum = 0;
      for (const auto& ev : m.bass_events) {
        REQUIRE(ev.beat_start == sum);
        sum += static_cast<int>(ev.duration);
        if (!ev.is_rest) {
          REQUIRE_FALSE(ev.notes.empty());
          REQUIRE(ev.notes.size() == ev.midi.size());
          for (std::size_t i = 0; i < ev.notes.size(); ++i) {
            REQUIRE(allowed_pcs.contains(pitch_class(ev.notes[i])));
            if (hand_mode == EtudeHandMode::EasyHandsTogether) {
              REQUIRE(ev.midi[i] >= 40);
              REQUIRE(ev.midi[i] < 60); // Zero LH/RH collision
            } else {
              REQUIRE(ev.midi[i] >= 41);
              REQUIRE(ev.midi[i] <= 60);
            }
          }
          if (hand_mode == EtudeHandMode::LeftHand) {
            REQUIRE(ev.notes.size() == 1);
            const int cur_step = diatonic_step(ev.notes[0]);
            if (prev_melody_step.has_value()) {
              REQUIRE(std::abs(cur_step - *prev_melody_step) <= static_cast<int>(max_jump));
            }
            prev_melody_step = cur_step;
          }
        }
      }
      REQUIRE(sum == 4);
    } else {
      REQUIRE(m.bass_events.empty());
    }
  }

  REQUIRE_FALSE(sys.targets.empty());
  for (std::size_t i = 1; i < sys.targets.size(); ++i) {
    REQUIRE(sys.targets[i].system_beat > sys.targets[i - 1].system_beat);
  }
}

} // namespace

TEST_CASE("EtudeEngine generates valid 4/4 systems within key, range, and max_jump constraints",
          "[etude]") {
  const std::array<KeySignature, 6> keys{{
      {.fifths = 0, .mode = Mode::Major},
      {.fifths = 1, .mode = Mode::Major},
      {.fifths = -1, .mode = Mode::Minor},
      {.fifths = -3, .mode = Mode::Major},
      {.fifths = 3, .mode = Mode::Minor},
      {.fifths = 6, .mode = Mode::Major},
  }};
  const std::array<EtudeHandMode, 3> hand_modes{{
      EtudeHandMode::RightHand,
      EtudeHandMode::LeftHand,
      EtudeHandMode::EasyHandsTogether,
  }};
  const std::array<EtudeMaxJump, 4> jumps{{
      EtudeMaxJump::Steps,
      EtudeMaxJump::Thirds,
      EtudeMaxJump::Fifths,
      EtudeMaxJump::ChordSkips,
  }};

  for (const auto key : keys) {
    for (const auto hm : hand_modes) {
      for (const auto jump : jumps) {
        EtudeEngine engine(EtudeConfig{
            .key = key,
            .hand_mode = hm,
            .max_jump = jump,
            .bpm = 75.0,
            .seed = 4242U,
        });
        verify_system_invariants(engine.active_system(), key, hm, jump, 1U);
        verify_system_invariants(engine.preview_system(), key, hm, jump, 5U);
      }
    }
  }

  // Fixed seed determinism check
  EtudeEngine a(EtudeConfig{.key = KeySignature{.fifths = -2, .mode = Mode::Major}, .seed = 9001U});
  EtudeEngine b(EtudeConfig{.key = KeySignature{.fifths = -2, .mode = Mode::Major}, .seed = 9001U});
  REQUIRE(a.active_system().targets.size() == b.active_system().targets.size());
  for (std::size_t i = 0; i < a.active_system().targets.size(); ++i) {
    REQUIRE(a.active_system().targets[i].expected_midi ==
            b.active_system().targets[i].expected_midi);
    REQUIRE(a.active_system().targets[i].system_beat == b.active_system().targets[i].system_beat);
  }
}

TEST_CASE("EtudeEngine Steady-Pulse mode runs 4-beat count-in, +-40% window, and rolling promotion",
          "[etude]") {
  // 60 BPM = 1 beat per 1000 ms for clean deterministic arithmetic
  EtudeEngine engine(EtudeConfig{
      .key = KeySignature{.fifths = 0, .mode = Mode::Major},
      .hand_mode = EtudeHandMode::RightHand,
      .timing_mode = EtudeTimingMode::SteadyPulse,
      .max_jump = EtudeMaxJump::Thirds,
      .bpm = 60.0,
      .hit_window_fraction = 0.40,
      .seed = 123U,
  });

  REQUIRE(engine.playback_state() == EtudePlaybackState::Stopped);
  const auto start_out = engine.start();
  REQUIRE(engine.playback_state() == EtudePlaybackState::CountIn);
  REQUIRE(start_out.metronome_click);
  REQUIRE(start_out.metronome_accent);
  REQUIRE(engine.count_in_beat_number() == 1);

  // Advance through count-in beats 2, 3, 4
  const auto c2 = engine.update(1000.0);
  REQUIRE(c2.metronome_click);
  REQUIRE_FALSE(c2.metronome_accent);
  REQUIRE(engine.count_in_beat_number() == 2);

  const auto c3 = engine.update(1000.0);
  REQUIRE(c3.metronome_click);
  REQUIRE(engine.count_in_beat_number() == 3);

  const auto c4 = engine.update(1000.0);
  REQUIRE(c4.metronome_click);
  REQUIRE(engine.count_in_beat_number() == 4);

  // At 3.5s (playhead = -0.5 beats), beat 0 target is outside +-0.40 window -> Ignored
  (void)engine.update(500.0);
  const auto early_miss =
      engine.submit_played_notes(engine.active_system().targets[0].expected_midi);
  REQUIRE(early_miss.status == EtudeInputStatus::Ignored);

  // Advance 200ms (playhead = -0.3 beats) -> inside +-0.40 window for beat 0 -> Hit!
  (void)engine.update(200.0);
  const auto early_hit =
      engine.submit_played_notes(engine.active_system().targets[0].expected_midi);
  REQUIRE(early_hit.status == EtudeInputStatus::Hit);
  REQUIRE(engine.active_system().targets[0].status == EtudeTargetStatus::Hit);
  REQUIRE(engine.hit_targets() == 1);

  // Advance 300ms to cross into Playing (beat 0.0)
  const auto enter_play = engine.update(300.0);
  REQUIRE(engine.playback_state() == EtudePlaybackState::Playing);
  REQUIRE(enter_play.metronome_click);
  REQUIRE(enter_play.metronome_accent);

  // Let remaining beats in active system pass unplayed -> marked Missed without stopping
  const auto prev_bar1_num = engine.preview_system().measures[0].bar_number;
  const auto prev_first_target = engine.preview_system().targets[0].expected_midi;

  bool promoted = false;
  for (int step = 0; step < 33; ++step) {
    const auto tick = engine.update(500.0);
    if (tick.system_promoted) {
      promoted = true;
    }
  }
  REQUIRE(promoted);
  REQUIRE(engine.playback_state() == EtudePlaybackState::Playing);
  REQUIRE(engine.completed_systems() == 1);
  REQUIRE(engine.completed_bars() == 4);
  REQUIRE(engine.missed_targets() > 0);
  // Old preview system is now active, and fresh bars 9..12 generated in preview
  REQUIRE(engine.active_system().measures[0].bar_number == prev_bar1_num);
  REQUIRE(engine.active_system().targets[0].expected_midi == prev_first_target);
  REQUIRE(engine.preview_system().measures[0].bar_number == 9U);
}

TEST_CASE("EtudeEngine Wait-for-Note mode holds playhead on error and promotes cleanly on bar 4",
          "[etude]") {
  EtudeEngine engine(EtudeConfig{
      .key = KeySignature{.fifths = 1, .mode = Mode::Major},
      .hand_mode = EtudeHandMode::EasyHandsTogether,
      .timing_mode = EtudeTimingMode::WaitForNote,
      .max_jump = EtudeMaxJump::Fifths,
      .bpm = 80.0,
      .seed = 555U,
  });

  (void)engine.start();
  REQUIRE(engine.playback_state() == EtudePlaybackState::Playing);
  REQUIRE(engine.wait_target_index() == 0);

  // Time updates do NOT advance playhead in Wait-for-Note mode
  const double initial_beat = engine.playhead_beat();
  const auto tick = engine.update(5000.0);
  REQUIRE_FALSE(tick.metronome_click);
  REQUIRE_FALSE(tick.system_promoted);
  REQUIRE(engine.playhead_beat() == initial_beat);
  REQUIRE(engine.wait_target_index() == 0);

  // Wrong note marks target Missed and holds position
  const auto bad = static_cast<MidiPitch>(engine.active_system().targets[0].expected_midi[0] + 1U);
  const auto miss = engine.submit_played_notes(std::array<MidiPitch, 1>{bad});
  REQUIRE(miss.status == EtudeInputStatus::Missed);
  REQUIRE(engine.wait_target_index() == 0);
  REQUIRE(engine.active_system().targets[0].status == EtudeTargetStatus::Missed);
  REQUIRE(engine.missed_targets() == 1);

  // Play every target in active system cleanly to trigger rolling promotion
  const std::size_t n_targets = engine.active_system().targets.size();
  const std::uint32_t expected_next_bar = engine.preview_system().measures[0].bar_number;
  for (std::size_t i = 0; i < n_targets; ++i) {
    const auto res = engine.submit_played_notes(engine.active_system().targets[i].expected_midi);
    REQUIRE(res.status == EtudeInputStatus::Hit);
    REQUIRE(res.system_promoted == (i + 1 == n_targets));
  }

  REQUIRE(engine.completed_systems() == 1);
  REQUIRE(engine.completed_bars() == 4);
  REQUIRE(engine.wait_target_index() == 0);
  REQUIRE(engine.active_system().measures[0].bar_number == expected_next_bar);
  REQUIRE(engine.preview_system().measures[0].bar_number == 9U);
  REQUIRE(engine.hit_targets() == n_targets - 1); // Target 0 had prior error
}

TEST_CASE("Phase 30: 5-tier multi-meter EtudeEngine and HybridClassical SightReadingCorpus",
          "[etude][phase30]") {
  SECTION("All 5 difficulty levels produce valid multi-meter systems and targets") {
    const std::array<std::pair<EtudeDifficultyLevel, TimeSignature>, 5> kExpected{{
        {EtudeDifficultyLevel::Level1FiveFinger, {.numerator = 4, .denominator = 4}},
        {EtudeDifficultyLevel::Level2AlternatingHands, {.numerator = 4, .denominator = 4}},
        {EtudeDifficultyLevel::Level3GentleHandsTogether, {.numerator = 3, .denominator = 4}},
        {EtudeDifficultyLevel::Level4CompoundAndAlberti, {.numerator = 6, .denominator = 8}},
        {EtudeDifficultyLevel::Level5RomanticTextures, {.numerator = 6, .denominator = 4}},
    }};
    for (const auto& [lvl, expected_meter] : kExpected) {
      EtudeEngine engine(EtudeConfig{
          .key = KeySignature{.fifths = -2, .mode = Mode::Minor},
          .hand_mode = EtudeHandMode::EasyHandsTogether,
          .timing_mode = EtudeTimingMode::WaitForNote,
          .difficulty = lvl,
          .seed = 4242U,
      });
      const auto& sys = engine.active_system();
      REQUIRE(sys.time_signature == expected_meter);
      REQUIRE_FALSE(sys.targets.empty());
      REQUIRE_FALSE(sys.hand_position_hint.empty());
      for (const auto& m : sys.measures) {
        int sum_t = 0;
        for (const auto& ev : m.treble_events) {
          sum_t += ev.rhythmic_value.ticks();
        }
        REQUIRE(sum_t == expected_meter.measure_ticks());
      }
      // Verify WaitForNote promotes cleanly across the system
      (void)engine.start();
      const std::size_t n = sys.targets.size();
      for (std::size_t i = 0; i < n; ++i) {
        const auto r = engine.submit_played_notes(engine.active_system().targets[i].expected_midi);
        REQUIRE(r.status == EtudeInputStatus::Hit);
        REQUIRE(r.system_promoted == (i + 1 == n));
      }
      REQUIRE(engine.completed_systems() == 1U);
    }
  }

  SECTION(
      "SightReadingCorpus loads >=30 excerpts across Levels 1-5 and interleaves in Hybrid mode") {
    const auto corpus_res = load_sight_reading_corpus(
        std::filesystem::path(SELFANO_SOURCE_ASSETS_DIR) / "sight_reading" / "corpus.json");
    REQUIRE(corpus_res.has_value());
    const auto& corpus = *corpus_res;
    REQUIRE(corpus.excerpts.size() >= 30U);

    std::array<std::size_t, 5> per_level{};
    for (const auto& ex : corpus.excerpts) {
      REQUIRE(ex.level >= 1);
      REQUIRE(ex.level <= 5);
      ++per_level[static_cast<std::size_t>(ex.level - 1)];
      const int expected_ticks = ex.time_signature.measure_ticks();
      for (const auto& m : ex.measures) {
        int tr_ticks = 0;
        bool has_treble_notes = false;
        bool has_bass_notes = false;
        for (const auto& ev : m.treble_events) {
          tr_ticks += ev.event_ticks();
          for (const auto& n : ev.notes) {
            REQUIRE(to_midi(n.spelled) == n.midi);
            has_treble_notes = true;
          }
        }
        for (const auto& ev : m.bass_events) {
          for (const auto& n : ev.notes) {
            REQUIRE(to_midi(n.spelled) == n.midi);
            has_bass_notes = true;
          }
        }
        REQUIRE(tr_ticks == expected_ticks);
        if (ex.level == 1) {
          REQUIRE_FALSE(has_bass_notes);
        } else if (ex.level == 2) {
          // Level 2 alternates hands: never simultaneous treble + bass notes in the same bar
          REQUIRE_FALSE((has_treble_notes && has_bass_notes));
        }
      }
    }
    for (const std::size_t cnt : per_level) {
      REQUIRE(cnt >= 5U);
    }

    const auto transposed = transpose_excerpt_to_key(
        corpus.excerpts.front(), KeySignature{.fifths = 2, .mode = Mode::Major});
    REQUIRE(transposed.key == KeySignature{.fifths = 2, .mode = Mode::Major});

    EtudeEngine hybrid(EtudeConfig{
        .key = KeySignature{.fifths = 0, .mode = Mode::Major},
        .difficulty = EtudeDifficultyLevel::Level2AlternatingHands,
        .source_mode = EtudeSourceMode::HybridClassical,
        .seed = 100U,
    });
    hybrid.set_corpus(&corpus);
    REQUIRE_FALSE(hybrid.active_system().source_label.empty());
  }
}

TEST_CASE("Phase 40: EtudeEngine::configure_for_piece matches piece key and time signature",
          "[etude][phase40]") {
  LessonScore waltz{};
  waltz.meta.id = "waltz_cm";
  waltz.meta.title = "Waltz in C Minor";
  waltz.meta.key = KeySignature{.fifths = -3, .mode = Mode::Minor};
  waltz.meta.time_signature = TimeSignature{.numerator = 3, .denominator = 4};
  waltz.meta.target_bpm = 104.0;
  waltz.meta.tier = 5;

  EtudeEngine engine;
  engine.configure_for_piece(waltz);
  REQUIRE(engine.config().key == waltz.meta.key);
  REQUIRE(engine.active_system().time_signature == waltz.meta.time_signature);
  REQUIRE(engine.preview_system().time_signature == waltz.meta.time_signature);
  REQUIRE(engine.active_system().measures.size() == 4U);
  REQUIRE(engine.preview_system().measures.size() == 4U);

  LessonScore ballade{};
  ballade.meta.id = "ballade_gm";
  ballade.meta.key = KeySignature{.fifths = -2, .mode = Mode::Minor};
  ballade.meta.time_signature = TimeSignature{.numerator = 6, .denominator = 4};
  ballade.meta.target_bpm = 96.0;
  ballade.meta.tier = 10;

  engine.configure_for_piece(ballade);
  REQUIRE(engine.config().key == ballade.meta.key);
  REQUIRE(engine.active_system().time_signature == ballade.meta.time_signature);
}

TEST_CASE("EtudeEngine regressions: Level1 bass ticks/durations and Level4 LH barline tie",
          "[etude][regression]") {
  SECTION("Level1FiveFinger populates start_tick, rhythmic_value, and target tick_in_bar") {
    bool saw_two_halves = false;
    bool saw_whole = false;
    for (std::uint32_t seed = 1U; seed <= 30U && (!saw_two_halves || !saw_whole); ++seed) {
      EtudeEngine engine(EtudeConfig{
          .key = KeySignature{.fifths = 0, .mode = Mode::Major},
          .hand_mode = EtudeHandMode::EasyHandsTogether,
          .timing_mode = EtudeTimingMode::WaitForNote,
          .difficulty = EtudeDifficultyLevel::Level1FiveFinger,
          .seed = seed,
      });
      const auto& sys = engine.active_system();
      for (const auto& m : sys.measures) {
        if (m.bass_events.size() == 2U) {
          saw_two_halves = true;
          REQUIRE(m.bass_events[0].start_tick == 0);
          REQUIRE(m.bass_events[0].rhythmic_value.base == NoteBaseDuration::Half);
          REQUIRE(m.bass_events[1].start_tick == 2 * kTicksPerQuarter);
          REQUIRE(m.bass_events[1].rhythmic_value.base == NoteBaseDuration::Half);
        } else if (m.bass_events.size() == 1U) {
          saw_whole = true;
          REQUIRE(m.bass_events[0].start_tick == 0);
          REQUIRE(m.bass_events[0].rhythmic_value.base == NoteBaseDuration::Whole);
        }
      }
      for (const auto& t : sys.targets) {
        REQUIRE(t.tick_in_bar == t.beat_in_bar * kTicksPerQuarter);
      }
    }
    REQUIRE(saw_two_halves);
    REQUIRE(saw_whole);
  }

  SECTION("Level4CompoundAndAlberti LeftHand ties bar 0 last bass note to bar 1 beat 0 in 6/8") {
    EtudeEngine engine(EtudeConfig{
        .key = KeySignature{.fifths = 0, .mode = Mode::Major},
        .hand_mode = EtudeHandMode::LeftHand,
        .timing_mode = EtudeTimingMode::WaitForNote,
        .difficulty = EtudeDifficultyLevel::Level4CompoundAndAlberti,
        .seed = 4242U,
    });
    const auto& sys = engine.active_system();
    REQUIRE(sys.time_signature == TimeSignature{.numerator = 6, .denominator = 8});
    REQUIRE(sys.measures[0].treble_events.empty());
    REQUIRE_FALSE(sys.measures[0].bass_events.empty());
    REQUIRE_FALSE(sys.measures[1].bass_events.empty());
    REQUIRE(sys.measures[0].bass_events.back().tie_start);
    REQUIRE(sys.measures[1].bass_events.front().tie_stop);
    REQUIRE(sys.measures[1].bass_events.front().midi == sys.measures[0].bass_events.back().midi);
  }

  SECTION("set_bpm ignores NaN and non-finite values") {
    EtudeEngine engine;
    const double initial_bpm = engine.config().bpm;
    engine.set_bpm(std::numeric_limits<double>::quiet_NaN());
    REQUIRE(engine.config().bpm == initial_bpm);
    engine.set_bpm(std::numeric_limits<double>::infinity());
    REQUIRE(engine.config().bpm == initial_bpm);
  }
}

TEST_CASE("EtudeEngine teacher ladder: 5-finger L1, alternating L2, gentle L3, alternating L4, "
          "and Beat-1 miss tracking",
          "[etude][beginner]") {
  SECTION("WaitForNote precedes SteadyPulse and is the default timing mode") {
    REQUIRE(static_cast<int>(EtudeTimingMode::WaitForNote) == 0);
    REQUIRE(static_cast<int>(EtudeTimingMode::SteadyPulse) == 1);
    const EtudeConfig default_cfg{};
    REQUIRE(default_cfg.timing_mode == EtudeTimingMode::WaitForNote);
  }

  SECTION("WaitForNote auto-starts from Stopped, tracks first_target_misses, ignores when Paused") {
    EtudeEngine engine(EtudeConfig{
        .key = KeySignature{.fifths = 0, .mode = Mode::Major},
        .hand_mode = EtudeHandMode::RightHand,
        .timing_mode = EtudeTimingMode::WaitForNote,
        .difficulty = EtudeDifficultyLevel::Level1FiveFinger,
        .seed = 777U,
    });
    REQUIRE(engine.playback_state() == EtudePlaybackState::Stopped);
    REQUIRE(engine.first_target_misses() == 0U);

    // Miss beat 1 twice -> increments first_target_misses to 2
    const auto first_expected = engine.active_system().targets[0].expected_midi;
    const auto wrong = static_cast<MidiPitch>(first_expected[0] + 1U);
    REQUIRE(engine.submit_played_notes(std::array<MidiPitch, 1>{wrong}).status ==
            EtudeInputStatus::Missed);
    REQUIRE(engine.playback_state() == EtudePlaybackState::Playing);
    REQUIRE(engine.first_target_misses() == 1U);
    REQUIRE(engine.submit_played_notes(std::array<MidiPitch, 1>{wrong}).status ==
            EtudeInputStatus::Missed);
    REQUIRE(engine.first_target_misses() == 2U);

    const auto res = engine.submit_played_notes(first_expected);
    REQUIRE(res.status == EtudeInputStatus::Hit);
    REQUIRE(engine.wait_target_index() == 1U);

    engine.pause();
    REQUIRE(engine.playback_state() == EtudePlaybackState::Paused);
    const auto paused_res =
        engine.submit_played_notes(engine.active_system().targets[1].expected_midi);
    REQUIRE(paused_res.status == EtudeInputStatus::Ignored);
    REQUIRE(engine.wait_target_index() == 1U);

    engine.regenerate(778U);
    REQUIRE(engine.first_target_misses() == 0U);
  }

  SECTION("Level1FiveFinger locks melody strictly to a 5-finger position with zero hand shifts") {
    const std::array<KeySignature, 6> keys{{
        {.fifths = 0, .mode = Mode::Major},
        {.fifths = 1, .mode = Mode::Major},
        {.fifths = -1, .mode = Mode::Minor},
        {.fifths = -3, .mode = Mode::Major},
        {.fifths = 3, .mode = Mode::Minor},
        {.fifths = 6, .mode = Mode::Major},
    }};
    for (const auto key : keys) {
      for (const auto hm : {EtudeHandMode::RightHand, EtudeHandMode::LeftHand}) {
        EtudeEngine engine(EtudeConfig{
            .key = key,
            .hand_mode = hm,
            .timing_mode = EtudeTimingMode::WaitForNote,
            .difficulty = EtudeDifficultyLevel::Level1FiveFinger,
            .seed = 4242U,
        });
        const auto& sys = engine.active_system();
        REQUIRE_FALSE(sys.hand_position_hint.empty());
        int min_step = 1000;
        int max_step = -1000;
        for (const auto& m : sys.measures) {
          const auto& evs = (hm == EtudeHandMode::LeftHand) ? m.bass_events : m.treble_events;
          for (const auto& ev : evs) {
            if (!ev.is_rest) {
              const int st = diatonic_step(ev.notes[0]);
              min_step = std::min(min_step, st);
              max_step = std::max(max_step, st);
            }
          }
        }
        REQUIRE(max_step - min_step <= 4); // At most 5 adjacent diatonic notes
      }
    }
  }

  SECTION("Level2AlternatingHands plays 2-bar RH/LH call-and-response and swaps lead hand") {
    EtudeEngine engine(EtudeConfig{
        .key = KeySignature{.fifths = 0, .mode = Mode::Major},
        .hand_mode = EtudeHandMode::EasyHandsTogether,
        .timing_mode = EtudeTimingMode::WaitForNote,
        .difficulty = EtudeDifficultyLevel::Level2AlternatingHands,
        .seed = 101U,
    });
    const auto& active = engine.active_system();
    const auto& preview = engine.preview_system();
    REQUIRE(active.time_signature == TimeSignature{.numerator = 4, .denominator = 4});
    REQUIRE_FALSE(active.hand_position_hint.empty());

    auto all_rests = [](const std::vector<EtudeVoiceEvent>& evs) {
      return !evs.empty() && std::ranges::all_of(evs, [](const auto& ev) { return ev.is_rest; });
    };
    // System 0: RH leads Bars 0-1 (LH whole rests), LH answers Bars 2-3 (RH whole rests)
    REQUIRE_FALSE(all_rests(active.measures[0].treble_events));
    REQUIRE_FALSE(all_rests(active.measures[1].treble_events));
    REQUIRE(all_rests(active.measures[0].bass_events));
    REQUIRE(all_rests(active.measures[1].bass_events));
    REQUIRE(all_rests(active.measures[2].treble_events));
    REQUIRE(all_rests(active.measures[3].treble_events));
    REQUIRE_FALSE(all_rests(active.measures[2].bass_events));
    REQUIRE_FALSE(all_rests(active.measures[3].bass_events));

    // System 1 swaps lead hand: LH leads Bars 0-1, RH answers Bars 2-3
    REQUIRE(all_rests(preview.measures[0].treble_events));
    REQUIRE(all_rests(preview.measures[1].treble_events));
    REQUIRE_FALSE(all_rests(preview.measures[0].bass_events));
    REQUIRE_FALSE(all_rests(preview.measures[1].bass_events));
    REQUIRE_FALSE(all_rests(preview.measures[2].treble_events));
    REQUIRE_FALSE(all_rests(preview.measures[3].treble_events));
    REQUIRE(all_rests(preview.measures[2].bass_events));
    REQUIRE(all_rests(preview.measures[3].bass_events));

    // Zero simultaneous two-hand notes
    for (const auto& t : active.targets) {
      REQUIRE(t.expected_midi.size() == 1U);
    }
  }

  SECTION(
      "Level3GentleHandsTogether keeps 3/4 single-note bass anchor and <=2 simultaneous notes") {
    for (std::uint32_t seed = 1U; seed <= 8U; ++seed) {
      EtudeEngine engine(EtudeConfig{
          .key = KeySignature{.fifths = 0, .mode = Mode::Major},
          .hand_mode = EtudeHandMode::EasyHandsTogether,
          .timing_mode = EtudeTimingMode::WaitForNote,
          .difficulty = EtudeDifficultyLevel::Level3GentleHandsTogether,
          .seed = seed,
      });
      const auto& sys = engine.active_system();
      REQUIRE(sys.time_signature == TimeSignature{.numerator = 3, .denominator = 4});
      for (const auto& m : sys.measures) {
        int bass_ticks = 0;
        for (const auto& bev : m.bass_events) {
          bass_ticks += bev.rhythmic_value.ticks();
          if (!bev.is_rest) {
            REQUIRE(bev.notes.size() == 1U);
          }
        }
        REQUIRE(bass_ticks == sys.time_signature.measure_ticks());
      }
      for (const auto& t : sys.targets) {
        REQUIRE(t.expected_midi.size() <= 2U);
      }
    }
  }

  SECTION("Level4CompoundAndAlberti alternates 6/8 Compound and 4/4 Alberti across passages") {
    EtudeEngine engine(EtudeConfig{
        .key = KeySignature{.fifths = 0, .mode = Mode::Major},
        .hand_mode = EtudeHandMode::EasyHandsTogether,
        .timing_mode = EtudeTimingMode::SteadyPulse,
        .difficulty = EtudeDifficultyLevel::Level4CompoundAndAlberti,
        .seed = 4242U,
    });
    REQUIRE(engine.active_system().time_signature ==
            TimeSignature{.numerator = 6, .denominator = 8});
    REQUIRE(engine.preview_system().time_signature ==
            TimeSignature{.numerator = 4, .denominator = 4});
  }
}
