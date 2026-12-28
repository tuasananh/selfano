#include "ui/foundations_view.hpp"

#include "core/foundations_engine.hpp"
#include "core/key_signature.hpp"
#include "core/pitch.hpp"

#include "midi/chord_grouper.hpp"
#include "midi/midi_scheduler.hpp"

#include "ui/design_system.hpp"
#include "ui/icons.hpp"
#include "ui/pedagogy_diagrams.hpp"
#include "ui/staff_renderer.hpp"
#include "ui/virtual_piano.hpp"
#include "ui/widgets.hpp"

#include "imgui.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <format>
#include <string>
#include <utility>
#include <vector>

namespace selfano::ui {

void FoundationsView::load_lesson(core::FoundationLessonId id, std::string breadcrumb_origin) {
  engine_.load_lesson(id, 72.0);
  breadcrumb_origin_ = std::move(breadcrumb_origin);
}

void FoundationsView::on_note_on(core::MidiPitch midi, std::uint8_t velocity, bool from_hardware,
                                 double now_ms, bool& out_chime) {
  const bool was_complete = engine_.is_complete();
  if (engine_.lesson_id() == core::FoundationLessonId::ChordsAndPedal) {
    return; // handled as grouped chords
  }
  if (engine_.on_note_on(midi, velocity, from_hardware, now_ms)) {
    if (!was_complete && engine_.is_complete()) {
      out_chime = true;
    }
  }
}

void FoundationsView::on_note_off(core::MidiPitch midi, double now_ms) {
  engine_.on_note_off(midi, now_ms);
}

void FoundationsView::on_played_chord(const midi::PlayedChord& chord, double now_ms,
                                      bool& out_chime) {
  if (engine_.lesson_id() != core::FoundationLessonId::ChordsAndPedal) {
    return; // single-note / touch lessons use exact NoteOn/NoteOff timestamps
  }
  const bool was_complete = engine_.is_complete();
  if (engine_.on_played_chord(chord.notes, chord.velocities, chord.from_hardware, now_ms)) {
    if (!was_complete && engine_.is_complete()) {
      out_chime = true;
    }
  }
}

void FoundationsView::on_damper_pedal(bool down, double now_ms) {
  engine_.on_damper_pedal(down, now_ms);
}

std::vector<midi::ScheduledMidiNote>
FoundationsView::build_current_step_preview(double now_ms) const {
  std::vector<midi::ScheduledMidiNote> notes;
  if (engine_.is_complete() || engine_.active_step_index() >= engine_.steps().size()) {
    return notes;
  }
  const auto& st = engine_.steps()[engine_.active_step_index()];
  notes.reserve(st.expected_midi.size());
  for (const auto m : st.expected_midi) {
    notes.push_back(midi::ScheduledMidiNote{
        .note = m,
        .velocity = 84,
        .start_ms = now_ms,
        .duration_ms = 650.0,
        .channel = 0,
    });
  }
  return notes;
}

VirtualPianoHighlights
FoundationsView::virtual_piano_highlights(const std::array<bool, 128>& held_notes) const {
  VirtualPianoHighlights hi{};
  hi.held = held_notes;
  if (!engine_.is_complete() && engine_.active_step_index() < engine_.steps().size()) {
    const auto& st = engine_.steps()[engine_.active_step_index()];
    for (const auto m : st.expected_midi) {
      if (m < 128U) {
        hi.target[m] = true;
      }
    }
  }
  return hi;
}

void FoundationsView::draw_step_staff(ImFont* smufl_font, ImFont* ui_font, float width) const {
  const auto lid = engine_.lesson_id();
  if (lid == core::FoundationLessonId::PostureAndMap ||
      lid == core::FoundationLessonId::PulseAndRhythm) {
    return;
  }
  const core::KeySignature key =
      (lid == core::FoundationLessonId::AccidentalsAndKeys && engine_.active_step_index() >= 6U)
          ? core::make_key_signature(1, core::Mode::Major).value()
          : core::make_key_signature(0, core::Mode::Major).value();

  StaffMeasure measure{};
  measure.beats_per_measure = 4.0f;
  const std::size_t idx = std::min(engine_.active_step_index(), engine_.steps().size() - 1U);
  const auto& st = engine_.steps()[idx];
  StaffChord chord{};
  chord.beat_offset = 1.0f;
  chord.duration = NoteDuration::Whole;
  chord.is_active_cursor = !engine_.is_complete();
  for (const auto m : st.expected_midi) {
    if (const auto sp = core::spell_midi_in_key(m, key); sp.has_value()) {
      chord.notes.push_back(StaffNote{
          .note = *sp,
          .clef = st.bass_clef ? core::Clef::Bass : core::Clef::Treble,
          .feedback = engine_.is_complete() ? NoteFeedback::Correct : NoteFeedback::Neutral,
      });
    }
  }
  measure.chords.push_back(std::move(chord));

  StaffRenderOptions opts{};
  opts.key = key;
  opts.staff_space = 13.0f;
  opts.light_paper_theme = light_paper_theme_;
  opts.show_time_signature_4_4 = false;
  const std::array<StaffMeasure, 1> arr{measure};
  draw_staff_canvas("##u0_staff", smufl_font, ui_font, width, arr, opts);
}

FoundationsViewActions FoundationsView::draw(ImFont* smufl_font, ImFont* ui_font,
                                             const std::array<bool, 128>& held_notes, double now_ms,
                                             bool in_today_session) {
  FoundationsViewActions actions{};
  const auto& c = colors();
  const float scale = ImGui::GetStyle().FontScaleDpi;
  const auto& meta = engine_.meta();

  if (ImGui::BeginChild("##foundations_scroll", ImVec2(0.0f, 0.0f))) {
    const float avail_w = ImGui::GetContentRegionAvail().x;
    const float max_w = std::min(1020.0f * scale, std::max(360.0f * scale, avail_w - 6.0f * scale));
    const float left_pad = std::max(0.0f, (avail_w - max_w) * 0.5f);
    ImGui::SetCursorPosX(ImGui::GetCursorPosX() + left_pad);
    const float col_right = ImGui::GetCursorScreenPos().x + max_w;
    ImGui::BeginGroup();
    ImGui::PushItemWidth(max_w);

    // Header Row (suppress duplicate back button when TodayRunnerBar already shows <- Today)
    const float hdr_y = ImGui::GetCursorPosY();
    const float hdr_h = 28.0f * scale;
    const float pill_y = hdr_y + std::max(0.0f, (hdr_h - status_pill_height()) * 0.5f);
    if (!in_today_session) {
      const std::string back_lbl = std::format("\xE2\x86\x90 {}##u0_back", breadcrumb_origin_);
      if (pill_button(back_lbl.c_str(), ButtonTone::Ghost, IconId::None, 28.0f, 0.0f, true, "A0")) {
        actions.back_requested = true;
      }
      ImGui::SameLine(0.0f, 8.0f * scale);
    }
    ImGui::SetCursorPosY(pill_y);
    status_pill("Unit 0", StatusTone::Accent, IconId::Sparkles, true);
    ImGui::SameLine(0.0f, 8.0f * scale);
    {
      ScopedFont hf(TypeStyle::Headline);
      ImGui::SetCursorPosY(hdr_y + std::max(0.0f, (hdr_h - ImGui::GetTextLineHeight()) * 0.5f));
      ImGui::TextUnformatted(meta.title.c_str());
    }

    const std::string step_progress_lbl =
        std::format("{}/{}", std::min(engine_.active_step_index(), engine_.steps().size()),
                    engine_.steps().size());
    const float right_w = measure_status_pill(step_progress_lbl, IconId::None, true) +
                          6.0f * scale +
                          measure_pill_button("Restart##u0_rst", ButtonTone::Secondary,
                                              IconId::Refresh, 0.0f, true, "G7");
    const bool right_inline = (ImGui::GetItemRectMax().x + 12.0f * scale + right_w <= col_right);
    if (right_inline) {
      ImGui::SameLine(0.0f,
                      std::max(8.0f * scale, col_right - ImGui::GetItemRectMax().x - right_w));
      ImGui::SetCursorPosY(pill_y);
    }
    const float r_row_y = right_inline ? hdr_y : ImGui::GetCursorPosY();
    status_pill(step_progress_lbl,
                engine_.is_complete() ? StatusTone::Success : StatusTone::Neutral, IconId::None,
                true);
    ImGui::SameLine(0.0f, 6.0f * scale);
    ImGui::SetCursorPosY(r_row_y);
    if (pill_button("Restart##u0_rst", ButtonTone::Secondary, IconId::Refresh, 28.0f, 0.0f, true,
                    "G7")) {
      engine_.reset();
    }
    ImGui::SetCursorPosY(std::max(ImGui::GetCursorPosY(), r_row_y + hdr_h));

    ImGui::Dummy(ImVec2(0.0f, 8.0f * scale));

    // Visual Pedagogy Diagram Card
    begin_card("##u0_diagram_card", ImVec2(max_w, 0.0f), 14.0f, 12.0f, true, true);
    const float diag_w = ImGui::GetContentRegionAvail().x;
    const core::MidiPitch cur_hi =
        (!engine_.is_complete() && engine_.active_step_index() < engine_.steps().size() &&
         !engine_.steps()[engine_.active_step_index()].expected_midi.empty())
            ? engine_.steps()[engine_.active_step_index()].expected_midi.front()
            : 60U;

    switch (engine_.lesson_id()) {
    case core::FoundationLessonId::PostureAndMap:
      draw_posture_and_keyboard_diagram(diag_w, held_notes);
      break;
    case core::FoundationLessonId::Landmarks:
      draw_landmarks_bridge_diagram(diag_w, cur_hi);
      break;
    case core::FoundationLessonId::PulseAndRhythm: {
      const double beat_ms = 60000.0 / engine_.bpm();
      const double phase = std::fmod(now_ms, beat_ms * 4.0) / (beat_ms * 4.0);
      draw_beat_blocks_diagram(diag_w, engine_.active_step_index(), phase);
      break;
    }
    case core::FoundationLessonId::AccidentalsAndKeys:
      draw_accidentals_spotlight_diagram(diag_w, cur_hi);
      break;
    case core::FoundationLessonId::ToneAndTouch:
      draw_touch_and_dynamics_diagram(diag_w, engine_);
      break;
    case core::FoundationLessonId::ChordsAndPedal:
      draw_syncopated_pedal_wave_diagram(diag_w, engine_);
      break;
    }

    ImGui::Dummy(ImVec2(0.0f, 6.0f * scale));
    for (const auto& b : meta.bullets) {
      ScopedFont sf(TypeStyle::Subheadline);
      text_wrapped_colored(c.text_secondary, std::format("\xE2\x80\xA2  {}", b));
    }
    end_card();

    ImGui::Dummy(ImVec2(0.0f, 8.0f * scale));

    // Interactive Prompt / Completion Card
    begin_card("##u0_prompt_card", ImVec2(max_w, 0.0f), 14.0f, 12.0f, true, true);
    if (engine_.is_complete()) {
      const float p_y = ImGui::GetCursorPosY();
      const float ph = status_pill_height();
      status_pill("Mini-Lesson Complete", StatusTone::Success, IconId::Check, true);
      ImGui::SameLine(0.0f, 10.0f * scale);
      {
        ScopedFont hf(TypeStyle::Headline);
        ImGui::SetCursorPosY(p_y + std::max(0.0f, (ph - ImGui::GetTextLineHeight()) * 0.5f));
        ImGui::TextWrapped("%s", engine_.feedback().c_str());
      }
      ImGui::Dummy(ImVec2(0.0f, 8.0f * scale));
      if (pill_button("Save & Continue \xE2\x86\x92##u0_done", ButtonTone::Primary, IconId::Check,
                      34.0f, 0.0f, true, "C8")) {
        actions.lesson_completed_and_continue = true;
      }
      const int cur_ord = static_cast<int>(engine_.lesson_id());
      if (!in_today_session && cur_ord < 5) {
        const float next_w =
            measure_pill_button("Next Unit 0 Lesson \xE2\x86\x92##u0_next", ButtonTone::SoftAccent,
                                IconId::ChevronRight, 0.0f, true, "A7");
        (void)same_line_or_wrap(next_w, 8.0f);
        if (pill_button("Next Unit 0 Lesson \xE2\x86\x92##u0_next", ButtonTone::SoftAccent,
                        IconId::ChevronRight, 34.0f, 0.0f, true, "A7")) {
          actions.lesson_completed_and_continue = true;
          actions.select_next_unit0 = static_cast<core::FoundationLessonId>(cur_ord + 1);
        }
      }
    } else {
      const auto& st = engine_.steps()[engine_.active_step_index()];
      const float p_y = ImGui::GetCursorPosY();
      const float ph = status_pill_height();
      status_pill(st.label, StatusTone::Accent, IconId::Play, true);
      ImGui::SameLine(0.0f, 10.0f * scale);
      {
        ScopedFont hf(TypeStyle::Headline);
        ImGui::SetCursorPosY(p_y + std::max(0.0f, (ph - ImGui::GetTextLineHeight()) * 0.5f));
        ImGui::TextWrapped("%s", st.instruction.c_str());
      }
      if (!engine_.feedback().empty() && engine_.feedback() != st.instruction) {
        ImGui::Dummy(ImVec2(0.0f, 4.0f * scale));
        status_pill(engine_.feedback(),
                    engine_.last_feedback_positive() ? StatusTone::Success : StatusTone::Warning,
                    IconId::None, true);
      }
      const float card_right = ImGui::GetWindowPos().x + ImGui::GetWindowContentRegionMax().x;
      bool drew_action_row_btn = false;
      if (engine_.lesson_id() == core::FoundationLessonId::ChordsAndPedal &&
          !engine_.touch_metrics().pedal_skipped) {
        ImGui::Dummy(ImVec2(0.0f, 6.0f * scale));
        if (pill_button("No pedal connected \xE2\x80\x94 skip pedal check##u0_skip_ped",
                        ButtonTone::Secondary, IconId::None, 28.0f, 0.0f, true, "B7")) {
          engine_.skip_pedal_requirement();
        }
        drew_action_row_btn = true;
      }
      if (!st.expected_midi.empty()) {
        const float hear_w = measure_pill_button("Hear Target##u0_hear", ButtonTone::SoftAccent,
                                                 IconId::Headphones, 0.0f, true, "E7");
        if (drew_action_row_btn &&
            ImGui::GetItemRectMax().x + 8.0f * scale + hear_w <= card_right) {
          ImGui::SameLine(0.0f, 8.0f * scale);
        } else {
          ImGui::Dummy(ImVec2(0.0f, 6.0f * scale));
        }
        if (pill_button("Hear Target##u0_hear", ButtonTone::SoftAccent, IconId::Headphones, 28.0f,
                        0.0f, true, "E7")) {
          for (const auto m : st.expected_midi) {
            actions.preview_playback.push_back(midi::ScheduledMidiNote{
                .note = m,
                .velocity = 84,
                .start_ms = now_ms,
                .duration_ms = 650.0,
                .channel = 0,
            });
          }
        }
      }
    }
    end_card();

    // Staff preview for reading/touch/chord lessons
    if (engine_.lesson_id() != core::FoundationLessonId::PostureAndMap &&
        engine_.lesson_id() != core::FoundationLessonId::PulseAndRhythm) {
      ImGui::Dummy(ImVec2(0.0f, 8.0f * scale));
      draw_step_staff(smufl_font, ui_font, max_w);
    }

    ImGui::PopItemWidth();
    ImGui::EndGroup();
  }
  ImGui::EndChild();
  return actions;
}

} // namespace selfano::ui
