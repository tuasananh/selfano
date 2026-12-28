#pragma once

#include "core/onboarding.hpp"
#include "core/profile_store.hpp"

#include "midi/audio_synth.hpp"
#include "midi/chord_grouper.hpp"
#include "midi/midi_engine.hpp"
#include "midi/midi_event.hpp"
#include "midi/midi_scheduler.hpp"

#include "ui/midi_device_bar.hpp"
#include "ui/virtual_piano.hpp"

#include <cstddef>
#include <string>
#include <vector>

struct ImFont;

namespace selfano::ui {

struct OnboardingViewActions {
  bool play_test_chord{false};
  bool completed_and_apply{false};
  bool play_correct_chime{false};
  MidiDeviceBarActions midi_bar_actions{};
};

class OnboardingView {
public:
  OnboardingView() = default;

  void reset();
  void jump_to_screen(core::OnboardingScreen screen, double now_ms = 0.0);
  void set_light_paper_theme(bool light) noexcept { light_paper_theme_ = light; }

  void on_midi_note(core::MidiPitch midi, bool from_hardware) noexcept;
  void on_sustain_pedal(bool down) noexcept;
  void on_played_chord(const midi::PlayedChord& chord, double now_ms, bool& out_chime);

  [[nodiscard]] std::size_t expected_chord_cardinality() const noexcept {
    return engine_.expected_chord_cardinality();
  }
  [[nodiscard]] const core::OnboardingEngine& engine() const noexcept { return engine_; }
  [[nodiscard]] core::OnboardingEngine& mutable_engine() noexcept { return engine_; }

  [[nodiscard]] OnboardingViewActions
  draw(ImFont* smufl_font, ImFont* ui_font, midi::MidiEngine& midi_engine,
       midi::AudioSynth& audio_synth, midi::PolyphonicChordGrouper& chord_grouper,
       MidiDeviceBarState& midi_bar_state, int qwerty_base_octave, double now_ms,
       std::vector<midi::MidiNoteEvent>& out_virtual_events);

private:
  void draw_reading_staff(ImFont* smufl_font, ImFont* ui_font) const;
  void draw_snippet_staff(ImFont* smufl_font, ImFont* ui_font) const;

  core::OnboardingEngine engine_{};
  VirtualPiano piano_{};
  std::string last_feedback_{};
  bool last_feedback_ok_{true};
  bool light_paper_theme_{true};
};

} // namespace selfano::ui
