#include "ui/onboarding_view.hpp"

#include "core/key_signature.hpp"
#include "core/lesson_score.hpp"
#include "core/onboarding.hpp"
#include "core/pitch.hpp"

#include "midi/audio_synth.hpp"
#include "midi/chord_grouper.hpp"
#include "midi/midi_engine.hpp"
#include "midi/midi_event.hpp"

#include "ui/design_system.hpp"
#include "ui/icons.hpp"
#include "ui/midi_device_bar.hpp"
#include "ui/staff_renderer.hpp"
#include "ui/virtual_piano.hpp"
#include "ui/widgets.hpp"

#include "imgui.h"

#include <algorithm>
#include <array>
#include <cfloat>
#include <cstddef>
#include <format>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace selfano::ui {

void OnboardingView::reset() {
  engine_.reset();
  last_feedback_.clear();
  last_feedback_ok_ = true;
}

void OnboardingView::jump_to_screen(core::OnboardingScreen screen, double now_ms) {
  engine_.jump_to_screen(screen, now_ms);
  last_feedback_.clear();
}

void OnboardingView::on_sustain_pedal(bool down) noexcept {
  engine_.on_sustain_pedal(down);
}

void OnboardingView::on_played_chord(const midi::PlayedChord& chord, double now_ms,
                                     bool& out_chime) {
  if (chord.notes.empty()) {
    return;
  }
  if (engine_.screen() == core::OnboardingScreen::MeetYourPiano) {
    engine_.on_midi_note(chord.notes.front(), chord.from_hardware);
    return;
  }
  if (engine_.screen() != core::OnboardingScreen::BenchCheckIn) {
    return;
  }

  switch (engine_.checkin_stage()) {
  case core::CheckInStage::ReadingSpeed: {
    const bool ok = engine_.submit_reading_notes(chord.notes, now_ms);
    last_feedback_ok_ = ok;
    last_feedback_ = ok ? "Nice!" : "Not quite — moving to next prompt";
    if (ok) {
      out_chime = true;
    }
    break;
  }
  case core::CheckInStage::PlayingFeel: {
    const bool ok = engine_.submit_snippet_notes(chord.notes);
    last_feedback_ok_ = ok;
    last_feedback_ = ok ? "Clean!" : "Try that step again, or click 'Feels challenging'";
    if (ok && engine_.snippet_step_index() == 0U) {
      out_chime = true;
    }
    break;
  }
  case core::CheckInStage::BasicChords: {
    const bool ok = engine_.submit_chord_notes(chord.notes);
    last_feedback_ok_ = ok;
    last_feedback_ = ok ? "Chord matched!" : "No worries — moving on";
    if (ok) {
      out_chime = true;
    }
    break;
  }
  case core::CheckInStage::BasicsChecklist:
    break;
  }
}

void OnboardingView::draw_reading_staff(ImFont* smufl_font, ImFont* ui_font) const {
  const auto& prompt = engine_.current_reading_prompt();
  const bool use_g_major = prompt.label.find("G Major") != std::string::npos;
  const core::KeySignature key =
      core::make_key_signature(use_g_major ? 1 : 0, core::Mode::Major).value();

  StaffMeasure measure{};
  measure.beats_per_measure = 4.0f;
  StaffChord chord{};
  chord.beat_offset = 1.0f;
  chord.duration = NoteDuration::Whole;
  chord.is_active_cursor = true;

  for (const core::MidiPitch m : prompt.expected_midi) {
    if (const auto sp = core::spell_midi_in_key(m, key); sp.has_value()) {
      chord.notes.push_back(StaffNote{
          .note = *sp,
          .clef = prompt.bass_clef ? core::Clef::Bass : core::Clef::Treble,
          .feedback = NoteFeedback::Neutral,
      });
    }
  }
  measure.chords.push_back(std::move(chord));

  StaffRenderOptions opts{};
  opts.key = key;
  opts.staff_space = 15.0f;
  opts.light_paper_theme = light_paper_theme_;
  const std::array<StaffMeasure, 1> arr{measure};
  const float scale = ImGui::GetStyle().FontScaleDpi;
  const float avail_w = ImGui::GetContentRegionAvail().x;
  const float card_w = std::min(avail_w, 560.0f * scale);
  if (avail_w > card_w + 2.0f) {
    ImGui::SetCursorPosX(ImGui::GetCursorPosX() + (avail_w - card_w) * 0.5f);
  }
  draw_staff_canvas("##ob_reading_staff", smufl_font, ui_font, card_w, arr, opts);
}

void OnboardingView::draw_snippet_staff(ImFont* smufl_font, ImFont* ui_font) const {
  const auto& snip = engine_.current_snippet();
  const std::size_t active_idx = engine_.snippet_step_index();
  const core::KeySignature c_maj = core::make_key_signature(0, core::Mode::Major).value();

  std::vector<StaffMeasure> measures;
  const std::size_t n_bars = std::max<std::size_t>(1U, (snip.size() + 3U) / 4U);
  measures.resize(n_bars);
  for (std::size_t b = 0; b < n_bars; ++b) {
    measures[b].beats_per_measure = 4.0f;
  }

  for (std::size_t i = 0; i < snip.size(); ++i) {
    const std::size_t b = i / 4U;
    const float beat = static_cast<float>(i % 4U);
    const NoteFeedback fb = (i < active_idx) ? NoteFeedback::Correct : NoteFeedback::Neutral;
    const bool is_cur = (i == active_idx);

    StaffChord chord{};
    chord.beat_offset = beat;
    chord.duration = NoteDuration::Quarter;
    chord.is_active_cursor = is_cur;

    for (const core::MidiPitch m : snip[i].expected_midi) {
      if (const auto sp = core::spell_midi_in_key(m, c_maj); sp.has_value()) {
        const core::Clef cl =
            (m < 60U || snip[i].bass_clef) ? core::Clef::Bass : core::Clef::Treble;
        chord.notes.push_back(StaffNote{.note = *sp, .clef = cl, .feedback = fb});
      }
    }
    measures[b].chords.push_back(std::move(chord));
  }

  StaffRenderOptions opts{};
  opts.key = c_maj;
  opts.staff_space = 13.5f;
  opts.light_paper_theme = light_paper_theme_;
  opts.time_signature = core::TimeSignature{.numerator = 4, .denominator = 4};
  opts.system_start_bar_number = 1U;
  draw_staff_canvas("##ob_snippet_staff", smufl_font, ui_font, ImGui::GetContentRegionAvail().x,
                    measures, opts);
}

OnboardingViewActions
OnboardingView::draw(ImFont* smufl_font, ImFont* ui_font, midi::MidiEngine& midi_engine,
                     midi::AudioSynth& audio_synth, midi::PolyphonicChordGrouper& chord_grouper,
                     MidiDeviceBarState& midi_bar_state, int qwerty_base_octave, double now_ms,
                     std::vector<midi::MidiNoteEvent>& out_virtual_events, bool allow_cancel) {
  OnboardingViewActions actions{};
  const auto& c = colors();
  const float scale = ImGui::GetStyle().FontScaleDpi;
  const auto& held_notes = chord_grouper.held_notes();
  const VirtualPianoMode piano_mode = midi_bar_state.piano_mode;

  if (ImGui::BeginChild("##onboarding_scroll", ImVec2(0.0f, 0.0f))) {
    const float avail_w = ImGui::GetContentRegionAvail().x;
    const float avail_h = ImGui::GetContentRegionAvail().y;
    const float max_w = std::min(880.0f * scale, std::max(80.0f, avail_w - 8.0f * scale));
    const float left_pad = std::max(0.0f, (avail_w - max_w) * 0.5f);
    const float est_page_h = (engine_.screen() == core::OnboardingScreen::StartingPoint)
                                 ? 480.0f * scale
                                 : 620.0f * scale;
    const float top_pad = std::clamp((avail_h - est_page_h) * 0.24f, 12.0f * scale, 56.0f * scale);

    ImGui::Dummy(ImVec2(0.0f, top_pad));
    ImGui::SetCursorPosX(ImGui::GetCursorPosX() + left_pad);
    const float header_right = ImGui::GetCursorScreenPos().x + max_w;
    ImGui::BeginGroup();
    ImGui::PushItemWidth(max_w);

    // Top Brand Emblem + 4-Step Progress Indicator + Compact Audio & MIDI Trigger
    const float top_row_y = ImGui::GetCursorPosY();
    const float top_row_h = 28.0f * scale;
    {
      const float emb = 24.0f * scale;
      const ImVec2 epos = ImGui::GetCursorScreenPos();
      ImGui::Dummy(ImVec2(emb, top_row_h));
      ImDrawList* dl = ImGui::GetWindowDrawList();
      const ImVec2 emin(epos.x, epos.y + (top_row_h - emb) * 0.5f);
      dl->AddRectFilled(emin, ImVec2(emin.x + emb, emin.y + emb), to_u32(c.accent), 6.5f * scale);
      draw_icon(dl, IconId::Piano, ImVec2(emin.x + emb * 0.5f, emin.y + emb * 0.5f), 14.0f * scale,
                to_u32(c.text_on_accent), 1.55f);
      ImGui::SameLine(0.0f, 8.0f * scale);
      ScopedFont tf(TypeStyle::Title2);
      ImGui::SetCursorPosY(row_center_y(top_row_y, top_row_h, ImGui::GetTextLineHeight()));
      ImGui::TextUnformatted("Selfano");
    }
    static constexpr std::array<const char*, 4> kStepNames{"1. Piano", "2. Start", "3. Check-In",
                                                           "4. Your Plan"};
    const int cur_s = static_cast<int>(engine_.screen());
    const float pill_y = row_center_y(top_row_y, top_row_h, status_pill_height());
    for (int i = 0; i < 4; ++i) {
      const StatusTone tone = (i < cur_s)    ? StatusTone::Success
                              : (i == cur_s) ? StatusTone::Accent
                                             : StatusTone::Neutral;
      const IconId ico = (i < cur_s) ? IconId::Check : IconId::None;
      const float pw = measure_status_pill(kStepNames[static_cast<std::size_t>(i)], ico, true);
      if (i == 0) {
        if (same_line_or_wrap(pw, 16.0f)) {
          ImGui::SetCursorPosY(pill_y);
        }
      } else if (same_line_or_wrap(pw, 6.0f)) {
        ImGui::SetCursorPosY(pill_y);
      }
      status_pill(kStepNames[static_cast<std::size_t>(i)], tone, ico, true);
    }

    {
      const bool hw_connected = midi_engine.is_input_open();
      const ButtonTone midi_tone = hw_connected ? ButtonTone::SoftAccent : ButtonTone::Secondary;
      const float midi_btn_w =
          measure_pill_button("Audio & MIDI##ob_hdr_midi", midi_tone, IconId::MidiPlug, 0.0f, true);
      const float cancel_w = allow_cancel
                                 ? (measure_pill_button("Cancel##ob_cancel", ButtonTone::Ghost,
                                                        IconId::None, 0.0f, true) +
                                    6.0f * scale)
                                 : 0.0f;
      if (ImGui::GetItemRectMax().x + 12.0f * scale + midi_btn_w + cancel_w <= header_right) {
        ImGui::SameLine(0.0f, std::max(8.0f * scale, header_right - ImGui::GetItemRectMax().x -
                                                         midi_btn_w - cancel_w));
        ImGui::SetCursorPosY(top_row_y);
      }
      const float hdr_act_y = ImGui::GetCursorPosY();
      if (pill_button("Audio & MIDI##ob_hdr_midi", midi_tone, IconId::MidiPlug, 28.0f, 0.0f,
                      true)) {
        ImGui::OpenPopup("##ob_midi_popover");
      }
      actions.midi_bar_actions =
          draw_midi_audio_popover("##ob_midi_popover", midi_engine, audio_synth, chord_grouper,
                                  midi_bar_state, qwerty_base_octave, now_ms);
      if (allow_cancel) {
        if (same_line_or_wrap(cancel_w, 6.0f)) {
          ImGui::SetCursorPosY(hdr_act_y);
        }
        if (pill_button("Cancel##ob_cancel", ButtonTone::Ghost, IconId::None, 28.0f, 0.0f, true) ||
            (!ImGui::IsAnyItemActive() && !ImGui::IsPopupOpen("##ob_midi_popover") &&
             ImGui::IsKeyPressed(ImGuiKey_Escape))) {
          actions.cancelled = true;
        }
      }
    }
    ensure_cursor_y(top_row_y + top_row_h);

    ImGui::Dummy(ImVec2(0.0f, 14.0f * scale));

    switch (engine_.screen()) {
    case core::OnboardingScreen::MeetYourPiano: {
      begin_card("##ob_s1_card", ImVec2(max_w, 0.0f), 22.0f, 16.0f, true, true);
      section_kicker("STEP 1 OF 4  \xC2\xB7  HARDWARE CHECK");
      ImGui::Dummy(ImVec2(0.0f, 4.0f * scale));
      {
        ScopedFont lt(TypeStyle::LargeTitle);
        ImGui::TextUnformatted("Meet Your Piano");
      }
      {
        ScopedFont bf(TypeStyle::Body);
        ImGui::PushStyleColor(ImGuiCol_Text, c.text_secondary);
        ImGui::TextWrapped("Select your MIDI keyboard below or press any key to see it light up, "
                           "and play a quick test chord to check your sound.");
        ImGui::PopStyleColor();
      }

      ImGui::Dummy(ImVec2(0.0f, 12.0f * scale));

      // Interactive MIDI Input / Sound Output Device Selector
      begin_card("##ob_midi_picker", ImVec2(0.0f, 0.0f), 14.0f, 12.0f, true, false);
      {
        const float hdr_y = ImGui::GetCursorPosY();
        const float btn_h = 26.0f * scale;
        {
          ScopedFont cf(TypeStyle::Caption);
          ImGui::SetCursorPosY(hdr_y + std::max(0.0f, (btn_h - ImGui::GetTextLineHeight()) * 0.5f));
          ImGui::TextColored(c.text_tertiary, "MIDI & SOUND DEVICES");
        }
        const float rescan_w = measure_pill_button("Rescan##ob_midi_rescan", ButtonTone::Secondary,
                                                   IconId::Refresh, 0.0f, true, "G7");
        if (place_right_aligned_or_wrap(rescan_w, 8.0f)) {
          ImGui::SetCursorPosY(hdr_y);
        }
        if (pill_button("Rescan##ob_midi_rescan", ButtonTone::Secondary, IconId::Refresh, 26.0f,
                        0.0f, true, "G7")) {
          midi_engine.refresh_ports();
          bool auto_connected = false;
          if (!midi_engine.is_input_open()) {
            const auto inputs = midi_engine.input_ports();
            if (const auto idx = midi::select_auto_connect_input_port(inputs); idx.has_value()) {
              if (const auto res = midi_engine.open_input_port(*idx); res.has_value()) {
                midi_bar_state.user_selected_virtual_input = false;
                midi_bar_state.status_banner = "Connected: " + inputs[*idx].display_name;
                auto_connected = true;
              }
            }
          }
          if (!auto_connected) {
            midi_bar_state.status_banner =
                std::format("MIDI ports found \xC2\xB7 {} in, {} out",
                            midi_engine.input_ports().size(), midi_engine.output_ports().size());
          }
        }

        ImGui::Dummy(ImVec2(0.0f, 6.0f * scale));

        auto draw_input_label = [&]() {
          ScopedFont sf(TypeStyle::Subheadline);
          ImGui::TextColored(c.text_secondary, "MIDI Input");
        };

        auto draw_input_combo = [&]() {
          ImGui::SetNextItemWidth(-FLT_MIN);
          const std::string in_preview = midi_engine.is_input_open()
                                             ? midi_engine.active_input_name()
                                             : "Virtual Piano & QWERTY";
          if (ImGui::BeginCombo("##ob_midi_in", in_preview.c_str())) {
            if (ImGui::Selectable("Virtual Piano & QWERTY", !midi_engine.is_input_open())) {
              midi_engine.close_input_port();
              chord_grouper.clear();
              audio_synth.all_notes_off();
              midi_bar_state.user_selected_virtual_input = true;
              midi_bar_state.status_banner = "Switched to Virtual Piano / QWERTY";
            }
            const auto inputs = midi_engine.input_ports();
            const auto active_in = midi_engine.active_input_index();
            for (std::size_t i = 0; i < inputs.size(); ++i) {
              const bool selected = active_in.has_value() && *active_in == i;
              const std::string label = std::format("{}##ob_in_{}", inputs[i].display_name, i);
              if (ImGui::Selectable(label.c_str(), selected)) {
                midi_bar_state.user_selected_virtual_input = false;
                const auto res = midi_engine.open_input_port(i);
                midi_bar_state.status_banner =
                    res.has_value() ? ("Connected: " + inputs[i].display_name) : res.error();
              }
            }
            ImGui::EndCombo();
          }
        };

        auto draw_output_label = [&]() {
          ScopedFont sf(TypeStyle::Subheadline);
          ImGui::TextColored(c.text_secondary, "Sound Output");
        };

        auto draw_output_combo = [&]() {
          ImGui::SetNextItemWidth(-FLT_MIN);
          const std::string out_preview = midi_engine.is_output_open()
                                              ? midi_engine.active_output_name()
                                              : "Built-in Software Synth";
          if (ImGui::BeginCombo("##ob_midi_out", out_preview.c_str())) {
            if (ImGui::Selectable("Built-in Software Synth", !midi_engine.is_output_open())) {
              midi_engine.close_output_port();
              midi_bar_state.status_banner = "Routed audio to Built-in Software Synth";
            }
            const auto outputs = midi_engine.output_ports();
            const auto active_out = midi_engine.active_output_index();
            for (std::size_t i = 0; i < outputs.size(); ++i) {
              const bool selected = active_out.has_value() && *active_out == i;
              const std::string label = std::format("{}##ob_out_{}", outputs[i].display_name, i);
              if (ImGui::Selectable(label.c_str(), selected)) {
                const auto res = midi_engine.open_output_port(i);
                if (res.has_value()) {
                  audio_synth.all_notes_off();
                  midi_bar_state.status_banner = "Connected OUT: " + outputs[i].display_name;
                } else {
                  midi_bar_state.status_banner = res.error();
                }
              }
            }
            ImGui::EndCombo();
          }
        };

        ImGui::PushStyleColor(ImGuiCol_FrameBg, c.card_bg);
        ImGui::PushStyleColor(ImGuiCol_Button, c.card_bg);
        ImGui::PushStyleColor(ImGuiCol_ButtonHovered, c.control_hover_bg);
        ImGui::PushStyleColor(ImGuiCol_Border, c.hairline_strong);
        ImGui::PushStyleVar(ImGuiStyleVar_FrameBorderSize, 1.0f);
        if (max_w < 560.0f * scale) {
          draw_input_label();
          draw_input_combo();
          ImGui::Dummy(ImVec2(0.0f, 6.0f * scale));
          draw_output_label();
          draw_output_combo();
        } else {
          ImGui::PushStyleVar(ImGuiStyleVar_CellPadding, ImVec2(6.0f * scale, 2.0f * scale));
          if (ImGui::BeginTable("##ob_midi_tbl", 2,
                                ImGuiTableFlags_SizingStretchSame | ImGuiTableFlags_NoPadOuterX)) {
            ImGui::TableNextRow();
            ImGui::TableSetColumnIndex(0);
            draw_input_label();
            ImGui::TableSetColumnIndex(1);
            draw_output_label();
            ImGui::TableNextRow();
            ImGui::TableSetColumnIndex(0);
            draw_input_combo();
            ImGui::TableSetColumnIndex(1);
            draw_output_combo();
            ImGui::EndTable();
          }
          ImGui::PopStyleVar();
        }
        ImGui::PopStyleVar();
        ImGui::PopStyleColor(4);

        const std::string midi_err = midi_engine.last_error();
        if (!midi_err.empty()) {
          ImGui::Dummy(ImVec2(0.0f, 4.0f * scale));
          ScopedFont cf(TypeStyle::Caption);
          ImGui::PushStyleColor(ImGuiCol_Text, c.warning_text);
          ImGui::TextWrapped("%s", midi_err.c_str());
          ImGui::PopStyleColor();
        } else if (!midi_bar_state.status_banner.empty()) {
          ImGui::Dummy(ImVec2(0.0f, 4.0f * scale));
          ScopedFont cf(TypeStyle::Caption);
          ImGui::PushStyleColor(ImGuiCol_Text,
                                midi_engine.is_input_open() ? c.success_text : c.text_secondary);
          ImGui::TextWrapped("%s", midi_bar_state.status_banner.c_str());
          ImGui::PopStyleColor();
        } else if (!midi_engine.is_input_open()) {
          ImGui::Dummy(ImVec2(0.0f, 4.0f * scale));
          const auto inputs = midi_engine.input_ports();
          const bool hw_avail = midi::select_auto_connect_input_port(inputs).has_value();
          ScopedFont cf(TypeStyle::Caption);
          ImGui::PushStyleColor(ImGuiCol_Text, c.text_secondary);
          ImGui::TextWrapped(
              "%s", hw_avail
                        ? "MIDI keyboard detected \xE2\x80\x94 choose it from MIDI Input above."
                        : "No MIDI keyboard detected yet \xE2\x80\x94 plug in USB/MIDI and click "
                          "Rescan, or practice with Virtual Piano below.");
          ImGui::PopStyleColor();
        }
      }
      end_card();

      ImGui::Dummy(ImVec2(0.0f, 12.0f * scale));

      // Status Pills Row (overflow-safe wrapping for long MIDI device names)
      const auto& hs = engine_.handshake();
      const bool hw_in = midi_engine.is_input_open();
      const std::string p1 = hw_in ? std::format("Keyboard: {}", midi_engine.active_input_name())
                                   : std::string("Virtual Piano & QWERTY");
      const char* p2 = hs.midi_key_seen ? "Key Press Verified" : "Press any key to test";
      const char* p3 =
          hs.pedal_seen ? "Sustain Pedal Ready" : "Sustain pedal: Optional (press to test)";
      status_pill(p1, hw_in ? StatusTone::Success : StatusTone::Accent, IconId::MidiPlug, true);
      (void)same_line_or_wrap(
          measure_status_pill(p2, hs.midi_key_seen ? IconId::Check : IconId::Piano, true), 8.0f);
      status_pill(p2, hs.midi_key_seen ? StatusTone::Success : StatusTone::Neutral,
                  hs.midi_key_seen ? IconId::Check : IconId::Piano, true);
      (void)same_line_or_wrap(
          measure_status_pill(p3, hs.pedal_seen ? IconId::Check : IconId::None, true), 8.0f);
      status_pill(p3, hs.pedal_seen ? StatusTone::Success : StatusTone::Neutral,
                  hs.pedal_seen ? IconId::Check : IconId::None, true);

      ImGui::Dummy(ImVec2(0.0f, 12.0f * scale));

      // Test Chord Row
      const float tc_y = ImGui::GetCursorPosY();
      const float tc_h = 34.0f * scale;
      if (pill_button("Play Test Chord (C Major)##ob_test_chord", ButtonTone::SoftAccent,
                      IconId::VolumeOn, 34.0f, 0.0f, true, "E7")) {
        actions.play_test_chord = true;
        engine_.confirm_audio_heard();
      }
      {
        ScopedFont sf(TypeStyle::Subheadline);
        const std::string out_lbl =
            midi_engine.is_output_open()
                ? std::format("Routing to {}{}", midi_engine.active_output_name(),
                              hs.audio_confirmed ? " \xC2\xB7 Confirmed" : "")
                : std::format("Using built-in software piano synth{}",
                              hs.audio_confirmed ? " \xC2\xB7 Confirmed" : "");
        const float lbl_w = ImGui::CalcTextSize(out_lbl.c_str()).x;
        if (same_line_or_wrap(lbl_w, 10.0f)) {
          ImGui::SetCursorPosY(tc_y + std::max(0.0f, (tc_h - ImGui::GetTextLineHeight()) * 0.5f));
          ImGui::TextColored(hs.audio_confirmed ? c.success_text : c.text_secondary, "%s",
                             out_lbl.c_str());
        } else {
          text_wrapped_colored(hs.audio_confirmed ? c.success_text : c.text_secondary, out_lbl);
        }
      }
      ensure_cursor_y(tc_y + tc_h);

      ImGui::Dummy(ImVec2(0.0f, 14.0f * scale));

      // Live Interactive Keyboard Strip
      VirtualPianoHighlights hi{};
      hi.held = held_notes;
      hi.target[60] = !hs.midi_key_seen; // Gently highlight Middle C4 until pressed
      piano_.draw("##ob_handshake_piano", piano_mode, hi, now_ms, out_virtual_events,
                  106.0f * scale);

      ImGui::Dummy(ImVec2(0.0f, 16.0f * scale));

      if (pill_button("Continue##ob_s1_next", ButtonTone::Primary, IconId::ChevronRight, 38.0f,
                      0.0f, true, "C8", true)) {
        engine_.advance_from_handshake();
      }
      const char* virt_lbl = "Use Virtual Piano / QWERTY instead##ob_virt";
      (void)same_line_or_wrap(
          measure_pill_button(virt_lbl, ButtonTone::Secondary, IconId::Piano, 0.0f, true, "D7"),
          10.0f);
      if (pill_button(virt_lbl, ButtonTone::Secondary, IconId::Piano, 38.0f, 0.0f, true, "D7")) {
        engine_.choose_virtual_fallback();
      }
      end_card();
      break;
    }

    case core::OnboardingScreen::StartingPoint: {
      begin_card("##ob_s2_wrap", ImVec2(max_w, 0.0f), 22.0f, 16.0f, true, true);
      section_kicker("STEP 2 OF 4  \xC2\xB7  CHOOSE YOUR PATH");
      vspace(4.0f);
      {
        ScopedFont lt(TypeStyle::LargeTitle);
        ImGui::TextUnformatted("Where are you starting from?");
      }
      {
        ScopedFont bf(TypeStyle::Body);
        ImGui::PushStyleColor(ImGuiCol_Text, c.text_secondary);
        ImGui::TextWrapped("Selfano adapts both your Sight-Reading Level and your Course Tier "
                           "independently, and you can adjust either anytime.");
        ImGui::PopStyleColor();
      }

      vspace(14.0f);

      const bool stack = (max_w < 640.0f * scale);
      const float path_min_h = stack ? 0.0f : 210.0f * scale;
      auto draw_card_a = [&]() {
        if (path_min_h > 0.0f) {
          ImGui::SetNextWindowSizeConstraints(ImVec2(0.0f, path_min_h), ImVec2(1e6f, 1e6f));
        }
        begin_card("##ob_path_new", ImVec2(0.0f, 0.0f), 18.0f, 14.0f, true, false);
        status_pill("Unit 0 Foundations", StatusTone::Success, IconId::Sparkles, true);
        vspace(6.0f);
        {
          ScopedFont tf(TypeStyle::Title2);
          ImGui::TextWrapped("I'm brand new to piano");
        }
        vspace(4.0f);
        {
          ScopedFont sf(TypeStyle::Subheadline);
          ImGui::PushStyleColor(ImGuiCol_Text, c.text_secondary);
          ImGui::TextWrapped("Start with gentle visual mini-lessons on posture, Middle C, the 3 "
                             "staff landmarks, pulse, and your first chords.");
          ImGui::PopStyleColor();
        }
        const float btn_h = 36.0f * scale;
        if (!stack && ImGui::GetContentRegionAvail().y > btn_h + 12.0f * scale) {
          ImGui::SetCursorPosY(ImGui::GetCursorPosY() + (ImGui::GetContentRegionAvail().y - btn_h));
        } else {
          vspace(14.0f);
        }
        if (pill_button("Start at Unit 0##ob_btn_new", ButtonTone::SoftAccent, IconId::Play, 36.0f,
                        0.0f, true, "B7")) {
          engine_.choose_brand_new();
        }
        end_card();
      };

      auto draw_card_b = [&]() {
        if (path_min_h > 0.0f) {
          ImGui::SetNextWindowSizeConstraints(ImVec2(0.0f, path_min_h), ImVec2(1e6f, 1e6f));
        }
        begin_card("##ob_path_exp", ImVec2(0.0f, 0.0f), 18.0f, 14.0f, true, false, true);
        status_pill("2-Minute Bench Check-In", StatusTone::Accent, IconId::Piano, true);
        vspace(6.0f);
        {
          ScopedFont tf(TypeStyle::Title2);
          ImGui::TextWrapped("I've played before");
        }
        vspace(4.0f);
        {
          ScopedFont sf(TypeStyle::Subheadline);
          ImGui::PushStyleColor(ImGuiCol_Text, c.text_secondary);
          ImGui::TextWrapped("Self-taught, Synthesia, or returning? Play a quick, low-pressure "
                             "check-in to match your reading and playing without skipping basics.");
          ImGui::PopStyleColor();
        }
        const float btn_h = 36.0f * scale;
        if (!stack && ImGui::GetContentRegionAvail().y > btn_h + 12.0f * scale) {
          ImGui::SetCursorPosY(ImGui::GetCursorPosY() + (ImGui::GetContentRegionAvail().y - btn_h));
        } else {
          vspace(14.0f);
        }
        if (pill_button("Start 2-Min Check-In##ob_btn_exp", ButtonTone::Primary,
                        IconId::ChevronRight, 36.0f, 0.0f, true, "C8", true)) {
          engine_.choose_played_before(now_ms);
        }
        end_card();
      };

      if (stack) {
        draw_card_a();
        ImGui::Dummy(ImVec2(0.0f, 10.0f * scale));
        draw_card_b();
      } else {
        ImGui::PushStyleVar(ImGuiStyleVar_CellPadding, ImVec2(8.0f * scale, 0.0f));
        if (ImGui::BeginTable("##ob_path_tbl", 2,
                              ImGuiTableFlags_SizingStretchSame | ImGuiTableFlags_NoPadOuterX)) {
          ImGui::TableNextRow();
          ImGui::TableSetColumnIndex(0);
          draw_card_a();
          ImGui::TableSetColumnIndex(1);
          draw_card_b();
          ImGui::EndTable();
        }
        ImGui::PopStyleVar();
      }

      ImGui::Dummy(ImVec2(0.0f, 14.0f * scale));
      if (pill_button("Back##ob_s2_back", ButtonTone::Ghost, IconId::ChevronLeft, 30.0f, 0.0f,
                      true)) {
        engine_.jump_to_screen(core::OnboardingScreen::MeetYourPiano, now_ms);
      }
      (void)same_line_or_wrap(
          measure_pill_button("Skip check-in & let me pick my own level##ob_skip_pick",
                              ButtonTone::Secondary, IconId::None, 0.0f, true, "D7"),
          8.0f);
      if (pill_button("Skip check-in & let me pick my own level##ob_skip_pick",
                      ButtonTone::Secondary, IconId::None, 30.0f, 0.0f, true, "D7")) {
        engine_.choose_manual_skip();
      }
      end_card();
      break;
    }

    case core::OnboardingScreen::BenchCheckIn: {
      const auto stage = engine_.checkin_stage();
      const int stage_num = static_cast<int>(stage) + 1;
      begin_card("##ob_s3_card", ImVec2(max_w, 0.0f), 20.0f, 16.0f, true, true);
      const float s3_hdr_y = ImGui::GetCursorPosY();
      const float s3_btn_h = 26.0f * scale;
      {
        ScopedFont cf(TypeStyle::Caption);
        ImGui::SetCursorPosY(s3_hdr_y +
                             std::max(0.0f, (s3_btn_h - ImGui::GetTextLineHeight()) * 0.5f));
        const std::string kicker_txt =
            std::format("2-MINUTE BENCH CHECK-IN  \xC2\xB7  PART {} OF 4", stage_num);
        ImGui::TextColored(c.text_tertiary, "%s", kicker_txt.c_str());
      }
      const float back_s3_w = measure_pill_button("Back##ob_s3_back", ButtonTone::Ghost,
                                                  IconId::ChevronLeft, 0.0f, true);
      const float skip_all_w = measure_pill_button(
          "Skip Check-In##ob_skip_all", ButtonTone::Secondary, IconId::None, 0.0f, true, "A7");
      if (place_right_aligned_or_wrap(back_s3_w + 6.0f * scale + skip_all_w, 12.0f)) {
        ImGui::SetCursorPosY(s3_hdr_y);
      }
      const float s3_act_y = ImGui::GetCursorPosY();
      if (pill_button("Back##ob_s3_back", ButtonTone::Ghost, IconId::ChevronLeft, 26.0f, 0.0f,
                      true)) {
        last_feedback_.clear();
        engine_.jump_to_screen(core::OnboardingScreen::StartingPoint, now_ms);
      }
      if (same_line_or_wrap(skip_all_w, 6.0f)) {
        ImGui::SetCursorPosY(s3_act_y);
      }
      if (pill_button("Skip Check-In##ob_skip_all", ButtonTone::Secondary, IconId::None, 26.0f,
                      0.0f, true, "A7")) {
        last_feedback_.clear();
        engine_.skip_whole_checkin();
      }
      ensure_cursor_y(s3_hdr_y + s3_btn_h);

      ImGui::Dummy(ImVec2(0.0f, 4.0f * scale));
      const float vp_h = ImGui::GetMainViewport()->WorkSize.y;
      const float ob_piano_h = (vp_h < 720.0f * scale) ? 74.0f * scale : 92.0f * scale;

      if (stage == core::CheckInStage::ReadingSpeed) {
        {
          ScopedFont tf(TypeStyle::Title);
          ImGui::Text("Check 1: Sight-Reading Speed (%zu of %zu)",
                      engine_.reading_prompt_index() + 1U, engine_.reading_prompt_count());
        }
        {
          ScopedFont sf(TypeStyle::Subheadline);
          text_wrapped_colored(
              c.text_secondary,
              "Play the shown note, interval, or triad on your keyboard. No rush.");
        }
        ImGui::Dummy(ImVec2(0.0f, 6.0f * scale));
        draw_reading_staff(smufl_font, ui_font);
        ImGui::Dummy(ImVec2(0.0f, 6.0f * scale));

        VirtualPianoHighlights hi{};
        hi.held = held_notes;
        piano_.draw("##ob_read_piano", piano_mode, hi, now_ms, out_virtual_events, ob_piano_h);

        ImGui::Dummy(ImVec2(0.0f, 6.0f * scale));
        if (pill_button("Not sure \xE2\x80\x94 skip this note##ob_skip_r", ButtonTone::Secondary,
                        IconId::ChevronRight, 30.0f, 0.0f, true, "D7")) {
          last_feedback_.clear();
          engine_.skip_reading_prompt(now_ms);
        }
      } else if (stage == core::CheckInStage::PlayingFeel) {
        const int snip_i = engine_.active_snippet_index();
        const char* snip_lbl = (snip_i == 2)   ? "Snippet C \xC2\xB7 Expressive Voicing"
                               : (snip_i == 1) ? "Snippet B \xC2\xB7 Hands Independent"
                                               : "Snippet A \xC2\xB7 Simple Accompaniment";
        {
          ScopedFont tf(TypeStyle::Title);
          ImGui::Text("Check 2: Playing Feel (%s)", snip_lbl);
        }
        {
          ScopedFont sf(TypeStyle::Subheadline);
          text_wrapped_colored(c.text_secondary, "Wait mode \xE2\x80\x94 take your time. If this "
                                                 "feels tricky, click 'Feels challenging' "
                                                 "anytime.");
        }
        ImGui::Dummy(ImVec2(0.0f, 6.0f * scale));
        draw_snippet_staff(smufl_font, ui_font);
        ImGui::Dummy(ImVec2(0.0f, 6.0f * scale));

        VirtualPianoHighlights hi{};
        hi.held = held_notes;
        const auto& snip = engine_.current_snippet();
        if (engine_.snippet_step_index() < snip.size()) {
          for (const auto m : snip[engine_.snippet_step_index()].expected_midi) {
            if (m < 128U) {
              hi.target[m] = true;
            }
          }
        }
        piano_.draw("##ob_snip_piano", piano_mode, hi, now_ms, out_virtual_events, ob_piano_h);

        ImGui::Dummy(ImVec2(0.0f, 6.0f * scale));
        if (pill_button("Feels challenging \xE2\x80\x94 place me comfortably##ob_hard",
                        ButtonTone::Secondary, IconId::None, 30.0f, 0.0f, true, "D7")) {
          last_feedback_.clear();
          engine_.mark_snippet_feels_hard();
        }
      } else if (stage == core::CheckInStage::BasicChords) {
        const auto& cp = engine_.current_chord_prompt();
        {
          ScopedFont tf(TypeStyle::Title);
          ImGui::Text("Check 3: Basic Chords (%zu of %zu)", engine_.chord_prompt_index() + 1U,
                      engine_.chord_prompt_count());
        }
        {
          ScopedFont sf(TypeStyle::Subheadline);
          text_wrapped_colored(c.text_secondary, "Play this chord in any octave or inversion.");
        }
        ImGui::Dummy(ImVec2(0.0f, 8.0f * scale));
        begin_card("##ob_chord_box", ImVec2(0.0f, 0.0f), 18.0f, 14.0f, true, false);
        {
          ScopedFont hn(TypeStyle::HeroNumber);
          ImGui::TextColored(c.accent, "%s", cp.symbol.c_str());
        }
        {
          ScopedFont sf(TypeStyle::Subheadline);
          text_wrapped_colored(c.text_secondary, cp.hint);
        }
        end_card();
        ImGui::Dummy(ImVec2(0.0f, 8.0f * scale));

        VirtualPianoHighlights hi{};
        hi.held = held_notes;
        piano_.draw("##ob_chord_piano", piano_mode, hi, now_ms, out_virtual_events, ob_piano_h);

        ImGui::Dummy(ImVec2(0.0f, 6.0f * scale));
        if (pill_button("Skip this chord##ob_skip_c", ButtonTone::Secondary, IconId::ChevronRight,
                        30.0f, 0.0f, true, "D7")) {
          last_feedback_.clear();
          engine_.skip_chord_prompt();
        }
      } else {
        {
          ScopedFont tf(TypeStyle::Title);
          ImGui::TextUnformatted("Check 4: Did I miss any basics?");
        }
        {
          ScopedFont sf(TypeStyle::Subheadline);
          text_wrapped_colored(
              c.text_secondary,
              "Check any topic you'd like a quick 3-minute refresher on in Today.");
        }
        ImGui::Dummy(ImVec2(0.0f, 10.0f * scale));
        const auto& opts = engine_.refresher_options();
        const auto& sel = engine_.selected_refreshers();
        for (std::size_t i = 0; i < opts.size(); ++i) {
          bool checked = sel[i];
          const std::string sw_id = std::format("##ob_ref_{}", i);
          if (settings_toggle_row(opts[i].label.c_str(), sw_id.c_str(), &checked)) {
            engine_.toggle_refresher(i);
          }
        }
        ImGui::Dummy(ImVec2(0.0f, 14.0f * scale));
        if (pill_button("See My Starting Plan##ob_finish_chk", ButtonTone::Primary,
                        IconId::ChevronRight, 38.0f, 0.0f, true, "C8")) {
          engine_.finish_checklist();
        }
      }

      if (!last_feedback_.empty() && stage != core::CheckInStage::BasicsChecklist) {
        (void)same_line_or_wrap(measure_status_pill(last_feedback_, IconId::None, true), 12.0f);
        status_pill(last_feedback_, last_feedback_ok_ ? StatusTone::Success : StatusTone::Warning,
                    IconId::None, true);
      }
      end_card();
      break;
    }

    case core::OnboardingScreen::PlanReady: {
      const auto& snap = engine_.snapshot();
      begin_card("##ob_s4_card", ImVec2(max_w, 0.0f), 22.0f, 16.0f, true, true);
      section_kicker("STEP 4 OF 4  \xC2\xB7  YOUR STARTING PLAN");
      ImGui::Dummy(ImVec2(0.0f, 4.0f * scale));
      {
        ScopedFont lt(TypeStyle::LargeTitle);
        ImGui::TextUnformatted("You're all set");
      }
      {
        ScopedFont bf(TypeStyle::Body);
        ImGui::PushStyleColor(ImGuiCol_Text, c.text_secondary);
        ImGui::TextWrapped("%s", snap.rationale.c_str());
        ImGui::PopStyleColor();
      }

      ImGui::Dummy(ImVec2(0.0f, 14.0f * scale));

      // Daily Budget Picker + Live Day 1 Session Preview Strip
      section_kicker("DAILY PRACTICE BUDGET");
      vspace(6.0f);
      static constexpr std::array<std::string_view, 3> kBudgets{
          "15 min · Quick", "30 min · Recommended", "45 min · Deep Focus"};
      int b_idx = (snap.daily_budget_minutes == 15) ? 0 : (snap.daily_budget_minutes == 45 ? 2 : 1);
      const float seg_w = std::max(120.0f, ImGui::GetContentRegionAvail().x / scale);
      if (segmented_control("##ob_budget_seg", &b_idx, kBudgets, seg_w, 34.0f)) {
        engine_.set_daily_budget(b_idx == 0 ? 15 : (b_idx == 2 ? 45 : 30));
      }

      // Live proportional preview bar showing how the daily budget splits across the 4 steps
      {
        vspace(8.0f);
        const int bm = snap.daily_budget_minutes;
        const int m_wu = (bm == 15) ? 2 : (bm == 45 ? 6 : 4);
        const int m_sr = (bm == 15) ? 3 : (bm == 45 ? 9 : 6);
        const int m_ls = (bm == 15) ? 8 : (bm == 45 ? 22 : 15);
        const int m_er = (bm == 15) ? 2 : (bm == 45 ? 8 : 5);
        const std::array<int, 4> mins{m_wu, m_sr, m_ls, m_er};
        const std::array<ImVec4, 4> cols{c.teal, c.indigo, c.accent, c.success};
        const float bw = ImGui::GetContentRegionAvail().x;
        const float bh = 6.0f * scale;
        const float sgap = 4.0f * scale;
        const ImVec2 bp0 = ImGui::GetCursorScreenPos();
        ImGui::Dummy(ImVec2(bw, bh));
        ImDrawList* dl = ImGui::GetWindowDrawList();
        const float uw = std::max(60.0f, bw - sgap * 3.0f);
        float sx = bp0.x;
        for (std::size_t i = 0; i < 4U; ++i) {
          const float sw = uw * (static_cast<float>(mins[i]) / static_cast<float>(bm));
          dl->AddRectFilled(ImVec2(sx, bp0.y), ImVec2(sx + sw, bp0.y + bh), to_u32(cols[i]),
                            bh * 0.5f);
          sx += sw + sgap;
        }
        vspace(2.0f);
        ScopedFont cf(TypeStyle::Caption);
        text_wrapped_colored(
            c.text_secondary,
            std::format("Day 1 split: Warm-Up {}m  \xC2\xB7  Sight-Read {}m  \xC2\xB7  "
                        "Lesson {}m  \xC2\xB7  Ear & Harmony {}m",
                        m_wu, m_sr, m_ls, m_er));
      }

      vspace(14.0f);

      // Transparent Editable Levels (Easier / Harder nudges)
      section_kicker("ADJUST STARTING LEVELS ANYTIME");
      vspace(6.0f);

      begin_card("##ob_levels_box", ImVec2(0.0f, 0.0f), 14.0f, 12.0f, true, false);
      {
        const float easier_w = measure_pill_button("Easier##ob_r_dec", ButtonTone::Secondary,
                                                   IconId::None, 82.0f, true);
        const float harder_w = measure_pill_button("Harder##ob_r_inc", ButtonTone::Secondary,
                                                   IconId::None, 82.0f, true);
        const float nudge_w = easier_w + 8.0f * scale + harder_w;

        // Reading Level Row (safe against narrow wrapping — never jumps back up over title)
        const float r1_y = ImGui::GetCursorPosY();
        const float btn_h = 28.0f * scale;
        {
          ScopedFont hf(TypeStyle::Headline);
          ImGui::SetCursorPosY(row_center_y(r1_y, btn_h, ImGui::GetTextLineHeight()));
          ImGui::Text("Sight-Reading: Level %d", snap.reading_level);
        }
        const bool r1_inline = place_right_aligned_or_wrap(nudge_w, 12.0f);
        const float r1_btn_y = r1_inline ? r1_y : ImGui::GetCursorPosY();
        ImGui::SetCursorPosY(r1_btn_y);
        ImGui::BeginDisabled(snap.reading_level <= 1);
        if (pill_button("Easier##ob_r_dec", ButtonTone::Secondary, IconId::None, 28.0f, 82.0f,
                        true)) {
          engine_.nudge_reading_level(-1);
        }
        ImGui::EndDisabled();
        ImGui::SameLine(0.0f, 8.0f * scale);
        ImGui::SetCursorPosY(r1_btn_y);
        ImGui::BeginDisabled(snap.reading_level >= 5);
        if (pill_button("Harder##ob_r_inc", ButtonTone::Secondary, IconId::None, 28.0f, 82.0f,
                        true)) {
          engine_.nudge_reading_level(+1);
        }
        ImGui::EndDisabled();
        ensure_cursor_y(r1_btn_y + btn_h);

        hairline_separator(8.0f);

        // Course Tier Row
        const float r2_y = ImGui::GetCursorPosY();
        const std::string tier_lbl = (snap.course_tier == 0)
                                         ? std::string("Course Start: Unit 0 (Foundations)")
                                         : std::format("Course Start: Tier {}", snap.course_tier);
        {
          ScopedFont hf(TypeStyle::Headline);
          ImGui::SetCursorPosY(row_center_y(r2_y, btn_h, ImGui::GetTextLineHeight()));
          ImGui::TextUnformatted(tier_lbl.c_str());
        }
        const bool r2_inline = place_right_aligned_or_wrap(nudge_w, 12.0f);
        const float r2_btn_y = r2_inline ? r2_y : ImGui::GetCursorPosY();
        ImGui::SetCursorPosY(r2_btn_y);
        ImGui::BeginDisabled(snap.course_tier <= 0);
        if (pill_button("Easier##ob_t_dec", ButtonTone::Secondary, IconId::None, 28.0f, 82.0f,
                        true)) {
          engine_.nudge_course_tier(-1);
        }
        ImGui::EndDisabled();
        ImGui::SameLine(0.0f, 8.0f * scale);
        ImGui::SetCursorPosY(r2_btn_y);
        ImGui::BeginDisabled(snap.course_tier >= 10);
        if (pill_button("Harder##ob_t_inc", ButtonTone::Secondary, IconId::None, 28.0f, 82.0f,
                        true)) {
          engine_.nudge_course_tier(+1);
        }
        ImGui::EndDisabled();
        ensure_cursor_y(r2_btn_y + btn_h);
      }
      end_card();

      vspace(16.0f);
      if (pill_button("Start Day 1##ob_start_day1", ButtonTone::Primary, IconId::Play, 42.0f, 0.0f,
                      true, "C8")) {
        actions.completed_and_apply = true;
      }
      (void)same_line_or_wrap(measure_pill_button("Back##ob_s4_back", ButtonTone::Ghost,
                                                  IconId::ChevronLeft, 0.0f, true),
                              8.0f);
      if (pill_button("Back##ob_s4_back", ButtonTone::Ghost, IconId::ChevronLeft, 42.0f, 0.0f,
                      true)) {
        engine_.jump_to_screen(core::OnboardingScreen::StartingPoint, now_ms);
      }
      end_card();
      break;
    }
    }

    ImGui::PopItemWidth();
    ImGui::EndGroup();
  }
  ImGui::EndChild();
  return actions;
}

} // namespace selfano::ui
