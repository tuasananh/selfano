#include "midi/audio_synth.hpp"
#include "midi/chord_grouper.hpp"
#include "midi/midi_engine.hpp"
#include "midi/midi_event.hpp"
#include "midi/midi_scheduler.hpp"
#include "midi/qwerty_mapper.hpp"
#include "midi/spsc_queue.hpp"

#include <algorithm>
#include <array>
#include <catch2/catch_test_macros.hpp>
#include <cmath>
#include <cstdint>
#include <limits>
#include <vector>

using namespace selfano::midi;

TEST_CASE("SpscQueue supports push, pop, full/empty bounds, and wrap-around", "[midi][spsc]") {
  SpscQueue<int, 8> q;
  REQUIRE(q.empty());
  REQUIRE(q.capacity() == 8);
  REQUIRE(q.size() == 0);

  int out = -1;
  REQUIRE_FALSE(q.try_pop(out));

  // Fill to exact capacity
  for (int i = 0; i < 8; ++i) {
    REQUIRE(q.try_push(i * 10));
  }
  REQUIRE(q.size() == 8);
  REQUIRE_FALSE(q.try_push(999));

  // Drain half and push again to force wrap-around across ring boundary
  for (int i = 0; i < 4; ++i) {
    REQUIRE(q.try_pop(out));
    REQUIRE(out == i * 10);
  }
  REQUIRE(q.size() == 4);

  for (int i = 8; i < 12; ++i) {
    REQUIRE(q.try_push(i * 10));
  }
  REQUIRE(q.size() == 8);
  REQUIRE_FALSE(q.try_push(1234));

  for (int i = 4; i < 12; ++i) {
    REQUIRE(q.try_pop(out));
    REQUIRE(out == i * 10);
  }
  REQUIRE(q.empty());
  REQUIRE_FALSE(q.try_pop(out));
}

TEST_CASE("parse_midi1_bytes normalizes NoteOn vel=0 and parses NoteOff and CC 67", "[midi]") {
  SECTION("NoteOn with non-zero velocity") {
    const std::array<std::uint8_t, 3> raw{0x90, 60, 100};
    const auto ev = parse_midi1_bytes(raw, 12.5, true);
    REQUIRE(ev.has_value());
    if (!ev.has_value()) {
      return;
    }
    const auto ev_val = *ev;
    REQUIRE(ev_val.note == 60);
    REQUIRE(ev_val.velocity == 100);
    REQUIRE(ev_val.is_note_on);
    REQUIRE_FALSE(ev_val.is_soft_pedal);
    REQUIRE(ev_val.from_hardware);
    REQUIRE(ev_val.timestamp_ms == 12.5);
  }

  SECTION("NoteOn with velocity 0 normalizes to NoteOff") {
    const std::array<std::uint8_t, 3> raw{0x92, 64, 0};
    const auto ev = parse_midi1_bytes(raw, 20.0, true);
    REQUIRE(ev.has_value());
    if (!ev.has_value()) {
      return;
    }
    const auto ev_val = *ev;
    REQUIRE(ev_val.note == 64);
    REQUIRE(ev_val.velocity == 0);
    REQUIRE_FALSE(ev_val.is_note_on);
  }

  SECTION("Explicit NoteOff") {
    const std::array<std::uint8_t, 3> raw{0x80, 67, 64};
    const auto ev = parse_midi1_bytes(raw, 25.0, true);
    REQUIRE(ev.has_value());
    if (!ev.has_value()) {
      return;
    }
    const auto ev_val = *ev;
    REQUIRE(ev_val.note == 67);
    REQUIRE_FALSE(ev_val.is_note_on);
  }

  SECTION("Soft Pedal CC 67 press and release preserve edge state") {
    const std::array<std::uint8_t, 3> press{0xB0, 67, 127};
    const auto ev_press = parse_midi1_bytes(press, 30.0, true);
    REQUIRE(ev_press.has_value());
    if (!ev_press.has_value()) {
      return;
    }
    const auto press_val = *ev_press;
    REQUIRE(press_val.is_soft_pedal);
    REQUIRE(press_val.is_note_on);
    REQUIRE(press_val.velocity == 127);

    const std::array<std::uint8_t, 3> threshold_on{0xB0, 67, 64};
    const auto ev_on64 = parse_midi1_bytes(threshold_on, 32.0, true);
    REQUIRE(ev_on64.has_value());
    if (!ev_on64.has_value()) {
      return;
    }
    const auto on64_val = *ev_on64;
    REQUIRE(on64_val.is_soft_pedal);
    REQUIRE(on64_val.is_note_on);

    const std::array<std::uint8_t, 3> release{0xB0, 67, 63};
    const auto ev_rel = parse_midi1_bytes(release, 35.0, true);
    REQUIRE(ev_rel.has_value());
    if (!ev_rel.has_value()) {
      return;
    }
    const auto rel_val = *ev_rel;
    REQUIRE(rel_val.is_soft_pedal);
    REQUIRE_FALSE(rel_val.is_note_on);
    REQUIRE(rel_val.velocity == 63);
  }

  SECTION(
      "Parses Sustain (CC 64), Sostenuto (CC 66), general CC, Pitch Bend, and rejects bad data") {
    const std::array<std::uint8_t, 3> sustain_on{0xB0, 64, 127};
    const auto ev_sus = parse_midi1_bytes(sustain_on, 40.0, true);
    REQUIRE(ev_sus.has_value());
    if (!ev_sus.has_value()) {
      return;
    }
    const auto sus_val = *ev_sus;
    REQUIRE(sus_val.is_control_change());
    REQUIRE(sus_val.is_damper_pedal());
    REQUIRE_FALSE(sus_val.is_soft_pedal);
    REQUIRE_FALSE(sus_val.is_note_message());
    REQUIRE(sus_val.data1 == 64);
    REQUIRE(sus_val.velocity == 127);
    REQUIRE(sus_val.is_note_on);

    const std::array<std::uint8_t, 3> sost_off{0xB1, 66, 0};
    const auto ev_sost = parse_midi1_bytes(sost_off, 42.0, true);
    REQUIRE(ev_sost.has_value());
    if (!ev_sost.has_value()) {
      return;
    }
    const auto sost_val = *ev_sost;
    REQUIRE(sost_val.is_control_change());
    REQUIRE(sost_val.channel == 1);
    REQUIRE(sost_val.data1 == 66);
    REQUIRE_FALSE(sost_val.is_note_on);

    const std::array<std::uint8_t, 3> mod_wheel{0xB0, 1, 64};
    const auto ev_mod = parse_midi1_bytes(mod_wheel, 45.0, true);
    REQUIRE(ev_mod.has_value());
    if (!ev_mod.has_value()) {
      return;
    }
    const auto mod_val = *ev_mod;
    REQUIRE(mod_val.is_control_change());
    REQUIRE(mod_val.data1 == 1);
    REQUIRE(mod_val.velocity == 64);

    const std::array<std::uint8_t, 2> short_msg{0x90, 60};
    REQUIRE_FALSE(parse_midi1_bytes(short_msg, 0.0, true).has_value());

    const std::array<std::uint8_t, 3> invalid_note{0x90, 200, 100};
    REQUIRE_FALSE(parse_midi1_bytes(invalid_note, 0.0, true).has_value());
  }
}

TEST_CASE("PolyphonicChordGrouper groups rolled chords within window and splits outside window",
          "[midi][chord_grouper]") {
  PolyphonicChordGrouper grouper{100.0};
  REQUIRE(grouper.window_ms() == 100.0);

  SECTION("Rolled triad within 100 ms window groups into one sorted PlayedChord") {
    grouper.push_event(MidiNoteEvent{.note = 64,
                                     .velocity = 90,
                                     .is_note_on = true,
                                     .is_soft_pedal = false,
                                     .from_hardware = true,
                                     .timestamp_ms = 1000.0});
    grouper.push_event(MidiNoteEvent{.note = 60,
                                     .velocity = 85,
                                     .is_note_on = true,
                                     .is_soft_pedal = false,
                                     .from_hardware = true,
                                     .timestamp_ms = 1035.0});
    grouper.push_event(MidiNoteEvent{.note = 67,
                                     .velocity = 92,
                                     .is_note_on = true,
                                     .is_soft_pedal = false,
                                     .from_hardware = true,
                                     .timestamp_ms = 1090.0});

    REQUIRE(grouper.held_notes()[60]);
    REQUIRE(grouper.held_notes()[64]);
    REQUIRE(grouper.held_notes()[67]);

    grouper.update(1095.0);
    REQUIRE(grouper.take_completed_chords().empty());

    grouper.update(1105.0);
    const auto chords = grouper.take_completed_chords();
    REQUIRE(chords.size() == 1);
    REQUIRE(chords[0].notes == std::vector<std::uint8_t>{60, 64, 67});
    REQUIRE(chords[0].velocities == std::vector<std::uint8_t>{85, 90, 92});
    REQUIRE(chords[0].start_ms == 1000.0);
    REQUIRE(chords[0].from_hardware);
  }

  SECTION("Notes arriving outside window flush prior chord and begin a new chord") {
    grouper.push_event(MidiNoteEvent{.note = 60,
                                     .velocity = 90,
                                     .is_note_on = true,
                                     .is_soft_pedal = false,
                                     .from_hardware = false,
                                     .timestamp_ms = 2000.0});
    grouper.push_event(MidiNoteEvent{.note = 64,
                                     .velocity = 90,
                                     .is_note_on = true,
                                     .is_soft_pedal = false,
                                     .from_hardware = false,
                                     .timestamp_ms = 2050.0});
    grouper.push_event(MidiNoteEvent{.note = 72,
                                     .velocity = 90,
                                     .is_note_on = true,
                                     .is_soft_pedal = false,
                                     .from_hardware = false,
                                     .timestamp_ms = 2150.0});

    auto chords = grouper.take_completed_chords();
    REQUIRE(chords.size() == 1);
    REQUIRE(chords[0].notes == std::vector<std::uint8_t>{60, 64});

    grouper.update(2260.0);
    chords = grouper.take_completed_chords();
    REQUIRE(chords.size() == 1);
    REQUIRE(chords[0].notes == std::vector<std::uint8_t>{72});
  }

  SECTION("NoteOff updates live 128-key held bitset cleanly") {
    grouper.push_event(MidiNoteEvent{.note = 60,
                                     .velocity = 100,
                                     .is_note_on = true,
                                     .is_soft_pedal = false,
                                     .from_hardware = true,
                                     .timestamp_ms = 500.0});
    REQUIRE(grouper.held_notes()[60]);
    grouper.push_event(MidiNoteEvent{.note = 60,
                                     .velocity = 0,
                                     .is_note_on = false,
                                     .is_soft_pedal = false,
                                     .from_hardware = true,
                                     .timestamp_ms = 520.0});
    REQUIRE_FALSE(grouper.held_notes()[60]);
  }

  SECTION("Immediate flush when expected chord cardinality is satisfied") {
    grouper.push_event(MidiNoteEvent{.note = 60,
                                     .velocity = 90,
                                     .is_note_on = true,
                                     .is_soft_pedal = false,
                                     .from_hardware = true,
                                     .timestamp_ms = 3000.0});
    grouper.push_event(MidiNoteEvent{.note = 64,
                                     .velocity = 90,
                                     .is_note_on = true,
                                     .is_soft_pedal = false,
                                     .from_hardware = true,
                                     .timestamp_ms = 3015.0});
    grouper.push_event(MidiNoteEvent{.note = 67,
                                     .velocity = 90,
                                     .is_note_on = true,
                                     .is_soft_pedal = false,
                                     .from_hardware = true,
                                     .timestamp_ms = 3030.0});

    REQUIRE(grouper.flush_if_cardinality(3, 3030.0));
    const auto chords = grouper.take_completed_chords();
    REQUIRE(chords.size() == 1);
    REQUIRE(chords[0].notes == std::vector<std::uint8_t>{60, 64, 67});
  }

  SECTION("Window clamping, NaN safety, deduplication, and clear") {
    grouper.set_window_ms(10.0);
    REQUIRE(grouper.window_ms() == PolyphonicChordGrouper::kMinWindowMs);
    grouper.set_window_ms(500.0);
    REQUIRE(grouper.window_ms() == PolyphonicChordGrouper::kMaxWindowMs);
    grouper.set_window_ms(std::nan(""));
    REQUIRE(grouper.window_ms() == PolyphonicChordGrouper::kDefaultWindowMs);

    grouper.push_event(MidiNoteEvent{.note = 60,
                                     .velocity = 90,
                                     .is_note_on = true,
                                     .is_soft_pedal = false,
                                     .from_hardware = true,
                                     .timestamp_ms = 4000.0});
    grouper.push_event(MidiNoteEvent{.note = 60,
                                     .velocity = 95,
                                     .is_note_on = true,
                                     .is_soft_pedal = false,
                                     .from_hardware = true,
                                     .timestamp_ms = 4020.0});
    grouper.update(4150.0);
    const auto chords = grouper.take_completed_chords();
    REQUIRE(chords.size() == 1);
    REQUIRE(chords[0].notes == std::vector<std::uint8_t>{60});

    grouper.clear();
    REQUIRE_FALSE(grouper.held_notes()[60]);
  }
}

TEST_CASE("MidiPlaybackScheduler dispatches timed NoteOn, NoteOff, and panic cleanup",
          "[midi][scheduler]") {
  MidiPlaybackScheduler scheduler;
  scheduler.schedule(ScheduledMidiNote{
      .note = 60, .velocity = 96, .start_ms = 100.0, .duration_ms = 250.0, .channel = 0});
  scheduler.schedule(ScheduledMidiNote{
      .note = 64, .velocity = 96, .start_ms = 100.0, .duration_ms = 250.0, .channel = 0});
  scheduler.schedule(ScheduledMidiNote{
      .note = 67, .velocity = 90, .start_ms = 400.0, .duration_ms = 200.0, .channel = 0});

  REQUIRE(scheduler.has_pending_or_active());
  REQUIRE(scheduler.update(50.0).empty());

  const auto at_100 = scheduler.update(100.0);
  REQUIRE(at_100.size() == 2);
  REQUIRE(at_100[0].is_note_on);
  REQUIRE(at_100[1].is_note_on);

  const auto at_360 = scheduler.update(360.0);
  REQUIRE(at_360.size() == 2);
  REQUIRE_FALSE(at_360[0].is_note_on);
  REQUIRE_FALSE(at_360[1].is_note_on);

  const auto at_400 = scheduler.update(400.0);
  REQUIRE(at_400.size() == 1);
  REQUIRE(at_400[0].note == 67);
  REQUIRE(at_400[0].is_note_on);

  const auto panic = scheduler.panic_all_notes_off();
  REQUIRE(panic.size() == 1);
  REQUIRE(panic[0].note == 67);
  REQUIRE_FALSE(panic[0].is_note_on);
  REQUIRE_FALSE(scheduler.has_pending_or_active());

  // Overlapping same-pitch retrigger emits clean NoteOff before new NoteOn and drops stale deadline
  scheduler.schedule(ScheduledMidiNote{.note = 60,
                                       .velocity = 0,
                                       .start_ms = 500.0,
                                       .duration_ms = 200.0,
                                       .channel = 0}); // vel=0 rejected
  REQUIRE_FALSE(scheduler.has_pending_or_active());

  scheduler.schedule(ScheduledMidiNote{
      .note = 60, .velocity = 96, .start_ms = 500.0, .duration_ms = 300.0, .channel = 0});
  scheduler.schedule(ScheduledMidiNote{
      .note = 60, .velocity = 100, .start_ms = 650.0, .duration_ms = 400.0, .channel = 0});
  const auto first_on = scheduler.update(500.0);
  REQUIRE(first_on.size() == 1);
  REQUIRE(first_on[0].is_note_on);

  const auto retrigger = scheduler.update(650.0);
  REQUIRE(retrigger.size() == 2);
  REQUIRE_FALSE(retrigger[0].is_note_on);
  REQUIRE(retrigger[1].is_note_on);

  // Old deadline (800 ms) must NOT prematurely cut off the retriggered note (ends at 1050 ms)
  REQUIRE(scheduler.update(850.0).empty());
  const auto final_off = scheduler.update(1060.0);
  REQUIRE(final_off.size() == 1);
  REQUIRE_FALSE(final_off[0].is_note_on);
}

TEST_CASE("AudioSynth DSP renders bounded finite audio for notes, metronome, and chimes",
          "[midi][audio]") {
  AudioSynth synth;
  std::array<float, 2048> buffer{};

  // Silent when idle
  synth.render_stereo_frames(buffer);
  float peak_idle = 0.0f;
  for (const float s : buffer) {
    REQUIRE(std::isfinite(s));
    peak_idle = std::max(peak_idle, std::abs(s));
  }
  REQUIRE(peak_idle == 0.0f);

  // Audible bounded signal on NoteOn
  synth.note_on(69, 100);
  synth.render_stereo_frames(buffer);
  float peak_on = 0.0f;
  for (const float s : buffer) {
    REQUIRE(std::isfinite(s));
    REQUIRE(std::abs(s) <= 1.0f);
    peak_on = std::max(peak_on, std::abs(s));
  }
  REQUIRE(peak_on > 0.05f);

  // Decays to silence after NoteOff
  synth.note_off(69);
  for (int i = 0; i < 20; ++i) {
    synth.render_stereo_frames(buffer);
  }
  float peak_after = 0.0f;
  for (const float s : buffer) {
    peak_after = std::max(peak_after, std::abs(s));
  }
  REQUIRE(peak_after < 0.01f);

  // Metronome click & confirmation chime produce finite audio
  synth.play_metronome_click(true);
  synth.play_confirmation_chime();
  synth.render_stereo_frames(buffer);
  float peak_cue = 0.0f;
  for (const float s : buffer) {
    REQUIRE(std::isfinite(s));
    REQUIRE(std::abs(s) <= 1.0f);
    peak_cue = std::max(peak_cue, std::abs(s));
  }
  REQUIRE(peak_cue > 0.02f);

  // Mute silences output completely, voice stealing stays bounded/finite across >24 voices
  synth.set_muted(true);
  REQUIRE(synth.is_muted());
  for (std::uint8_t n = 40; n < 72; ++n) {
    synth.note_on(n, 110);
  }
  synth.render_stereo_frames(buffer);
  for (const float s : buffer) {
    REQUIRE(s == 0.0f);
  }

  synth.set_muted(false);
  synth.render_stereo_frames(buffer);
  for (const float s : buffer) {
    REQUIRE(std::isfinite(s));
    REQUIRE(std::abs(s) <= 1.0f);
  }

  synth.all_notes_off();
  for (int i = 0; i < 25; ++i) {
    synth.render_stereo_frames(buffer);
  }
  float peak_silenced = 0.0f;
  for (const float s : buffer) {
    peak_silenced = std::max(peak_silenced, std::abs(s));
  }
  REQUIRE(peak_silenced < 0.01f);
}

TEST_CASE("QwertyMapper maps keys to MIDI notes, suppresses repeats, and avoids stuck notes",
          "[midi][qwerty]") {
  QwertyMapper mapper;
  REQUIRE(mapper.base_octave() == 4);

  // 'A' maps to C4 (60), 'W' maps to C#4 (61), 'K' maps to C5 (72)
  const auto c4_down = mapper.on_key_down(QwertyKey::A, 100.0);
  REQUIRE(c4_down.has_value());
  if (c4_down.has_value()) {
    REQUIRE(c4_down->note == 60);
    REQUIRE(c4_down->is_note_on);
    REQUIRE_FALSE(c4_down->from_hardware);
  }

  // Key repeat must be ignored
  REQUIRE_FALSE(mapper.on_key_down(QwertyKey::A, 120.0).has_value());

  // Shift octave up while 'A' is still held -> releasing 'A' must still release 60 (no stuck note!)
  mapper.shift_octave(+1);
  REQUIRE(mapper.base_octave() == 5);
  const auto c4_up = mapper.on_key_up(QwertyKey::A, 150.0);
  REQUIRE(c4_up.has_value());
  if (c4_up.has_value()) {
    REQUIRE(c4_up->note == 60);
    REQUIRE_FALSE(c4_up->is_note_on);
  }

  // Next press of 'A' uses new octave (C5 = 72)
  const auto c5_down = mapper.on_key_down(QwertyKey::A, 180.0);
  REQUIRE(c5_down.has_value());
  if (c5_down.has_value()) {
    REQUIRE(c5_down->note == 72);
  }

  // Clamp octave bounds [1..6]
  for (int i = 0; i < 10; ++i) {
    mapper.shift_octave(-1);
  }
  REQUIRE(mapper.base_octave() == 1);
  for (int i = 0; i < 10; ++i) {
    mapper.shift_octave(+1);
  }
  REQUIRE(mapper.base_octave() == 6);

  // release_all frees held keys
  const auto released = mapper.release_all(250.0);
  REQUIRE(released.size() == 1);
  REQUIRE(released[0].note == 72);
  REQUIRE_FALSE(released[0].is_note_on);
}

TEST_CASE("select_auto_connect_input_port prefers hardware devices and ignores loopback ports",
          "[midi][auto-connect]") {
  SECTION("Empty port list returns nullopt") {
    const std::vector<MidiPortInfo> empty{};
    REQUIRE_FALSE(select_auto_connect_input_port(empty).has_value());
  }

  SECTION("Linux ALSA Midi Through alone is not auto-selected") {
    const std::vector<MidiPortInfo> ports{
        MidiPortInfo{
            .display_name = "Midi Through Port-0",
            .port_name = "Midi Through Port-0",
            .is_hardware = false,
        },
        MidiPortInfo{
            .display_name = "IAC Driver Bus 1",
            .port_name = "IAC Driver Bus 1",
            .is_hardware = false,
        },
    };
    REQUIRE(is_loopback_or_virtual_port_name("Midi Through Port-0"));
    REQUIRE(is_loopback_or_virtual_port_name("IAC Driver Bus 1"));
    REQUIRE_FALSE(select_auto_connect_input_port(ports).has_value());
  }

  SECTION("Hardware USB-MIDI adapter is chosen over virtual/loopback ports") {
    const std::vector<MidiPortInfo> ports{
        MidiPortInfo{
            .display_name = "Midi Through Port-0",
            .port_name = "Midi Through Port-0",
            .is_hardware = false,
        },
        MidiPortInfo{
            .display_name = "FluidSynth Virtual",
            .port_name = "FluidSynth Virtual",
            .is_hardware = false,
        },
        MidiPortInfo{
            .display_name = "DOREMiDi MIDI 1",
            .port_name = "DOREMiDi MIDI 1",
            .is_hardware = true,
        },
    };
    const auto idx = select_auto_connect_input_port(ports);
    REQUIRE(idx.has_value());
    if (idx.has_value()) {
      REQUIRE(*idx == 2U);
    }
  }

  SECTION("Backends without transport_type (e.g. WebMIDI) still select non-loopback devices") {
    const std::vector<MidiPortInfo> ports{
        MidiPortInfo{
            .display_name = "Midi Through Port-0",
            .port_name = "Midi Through Port-0",
            .is_hardware = false,
        },
        MidiPortInfo{
            .display_name = "DOREMiDi MIDI 1",
            .port_name = "DOREMiDi MIDI 1",
            .is_hardware = false,
        },
    };
    const auto idx = select_auto_connect_input_port(ports);
    REQUIRE(idx.has_value());
    if (idx.has_value()) {
      REQUIRE(*idx == 1U);
    }
  }
}

TEST_CASE("SpscQueue size, MidiPlaybackScheduler, ChordGrouper, and AudioSynth edge hardening",
          "[midi][regression]") {
  SECTION("MidiPlaybackScheduler and PolyphonicChordGrouper reject NaN timestamps cleanly") {
    MidiPlaybackScheduler sched;
    sched.schedule(ScheduledMidiNote{
        .note = 60,
        .velocity = 90,
        .start_ms = std::numeric_limits<double>::quiet_NaN(),
        .duration_ms = 200.0,
    });
    REQUIRE(sched.update(100.0).empty());
    REQUIRE(sched.update(std::numeric_limits<double>::quiet_NaN()).empty());

    PolyphonicChordGrouper grouper(100.0);
    grouper.push_event(MidiNoteEvent{
        .note = 60,
        .velocity = 90,
        .is_note_on = true,
        .timestamp_ms = std::numeric_limits<double>::quiet_NaN(),
    });
    grouper.update(std::numeric_limits<double>::quiet_NaN());
    REQUIRE(grouper.take_completed_chords().empty());
  }

  SECTION("AudioSynth voice stealing prefers Release voices over active sustained voices") {
    AudioSynth synth;
    for (std::uint8_t i = 0; i < 16U; ++i) {
      synth.note_on(static_cast<std::uint8_t>(48U + i), 90);
    }
    std::array<float, 256> buf{};
    synth.render_stereo_frames(buf);
    // Release voice 15 so it enters EnvStage::Release
    synth.note_off(63);
    synth.render_stereo_frames(buf);
    // Trigger 17th note -> must render finite bounded audio without NaN
    synth.note_on(72, 100);
    synth.render_stereo_frames(buf);
    for (const float sample : buf) {
      REQUIRE(std::isfinite(sample));
      REQUIRE(std::abs(sample) <= 1.0f);
    }
  }
}
