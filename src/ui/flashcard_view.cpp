#include "ui/flashcard_view.hpp"

#include "core/flashcard_engine.hpp"
#include "core/key_signature.hpp"
#include "core/pitch.hpp"
#include "core/weekly_key.hpp"

#include "midi/chord_grouper.hpp"
#include "midi/midi_scheduler.hpp"

#include "ui/design_system.hpp"
#include "ui/icons.hpp"
#include "ui/staff_renderer.hpp"
#include "ui/virtual_piano.hpp"
#include "ui/widgets.hpp"

#include "imgui.h"

#include <algorithm>
#include <array>
#include <cstddef>
#include <format>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace selfano::ui {

namespace {

[[nodiscard]] const char* category_label(core::FlashcardCategory cat) noexcept {
  switch (cat) {
  case core::FlashcardCategory::All:
    return "All Shapes";
  case core::FlashcardCategory::Landmarks:
    return "Landmarks";
  case core::FlashcardCategory::Intervals:
    return "Intervals";
  case core::FlashcardCategory::Triads:
    return "Triads";
  }
  return "All Shapes";
}

} // namespace

FlashcardView::FlashcardView()
    : engine_(core::weekly_key_at(0), 42U, 0.0, core::MinorScaleMode::Harmonic) {
}

void FlashcardView::set_key(core::KeySignature key, core::MinorScaleMode minor_mode,
                            double now_ms) {
  if (engine_.key() == key && engine_.minor_mode() == minor_mode) {
    return;
  }
  engine_.set_key(key, minor_mode, now_ms);
  last_feedback_ = NoteFeedback::Neutral;
  status_banner_ = "Play the displayed shape";
}

void FlashcardView::set_level(core::FlashcardLevel level, double now_ms) {
  if (engine_.level() == level) {
    return;
  }
  engine_.set_level(level, now_ms);
  last_feedback_ = NoteFeedback::Neutral;
  status_banner_ = "Play the displayed shape";
}

void FlashcardView::on_played_chord(const midi::PlayedChord& chord, double now_ms) {
  if (chord.notes.empty()) {
    return;
  }
  const auto res = engine_.submit_played_notes(chord.notes, now_ms);
  switch (res.status) {
  case core::FlashcardEvalStatus::Ignored:
    break;
  case core::FlashcardEvalStatus::PartialProgress:
    last_feedback_ = NoteFeedback::Correct;
    status_banner_ = "First note matched \xC2\xB7 Play the second note";
    break;
  case core::FlashcardEvalStatus::Solved:
    last_feedback_ = NoteFeedback::Correct;
    status_banner_ = std::format("Solved in {:.0f} ms \xC2\xB7 {}", res.reaction_ms,
                                 engine_.current_prompt().detail_label);
    break;
  case core::FlashcardEvalStatus::Incorrect:
    last_feedback_ = NoteFeedback::Incorrect;
    status_banner_ = std::format("Target: {}  \xE2\x86\x92  Played: {}",
                                 core::format_midi_list(res.expected_midi, engine_.key()),
                                 core::format_midi_list(res.played_midi, engine_.key()));
    break;
  }
}

void FlashcardView::update(double now_ms) {
  if (engine_.update(now_ms)) {
    last_feedback_ = NoteFeedback::Neutral;
    status_banner_ = "Play the displayed shape";
  }
}

void FlashcardView::skip_card(double now_ms) {
  engine_.next_card(now_ms);
  last_feedback_ = NoteFeedback::Neutral;
  status_banner_ = "Play the displayed shape";
}

std::size_t FlashcardView::expected_chord_cardinality() const noexcept {
  return engine_.expected_cardinality();
}

std::vector<midi::ScheduledMidiNote>
FlashcardView::build_current_prompt_preview(double now_ms) const {
  std::vector<midi::ScheduledMidiNote> out;
  const auto& prompt = engine_.current_prompt();
  double offset = 0.0;
  for (const auto& step : prompt.steps) {
    for (const core::MidiPitch m : step.expected_midi) {
      out.push_back(midi::ScheduledMidiNote{
          .note = m,
          .velocity = 90,
          .start_ms = now_ms + offset,
          .duration_ms = 420.0,
          .channel = 0,
      });
    }
    offset += (prompt.kind == core::FlashcardShapeKind::MelodicInterval) ? 380.0 : 35.0;
  }
  return out;
}

VirtualPianoHighlights
FlashcardView::virtual_piano_highlights(const std::array<bool, 128>& held_notes) const {
  VirtualPianoHighlights hi{};
  hi.held = held_notes;
  const auto& prompt = engine_.current_prompt();
  if (engine_.is_card_solved() && !prompt.steps.empty()) {
    for (const auto& step : prompt.steps) {
      for (const core::MidiPitch m : step.expected_midi) {
        if (m < 128U) {
          hi.correct[m] = true;
        }
      }
    }
  } else if (last_feedback_ == NoteFeedback::Incorrect &&
             engine_.substep_index() < prompt.steps.size()) {
    const auto& exp = prompt.steps[engine_.substep_index()].expected_midi;
    for (const core::MidiPitch m : engine_.last_played_midi()) {
      if (m < 128U) {
        const bool ok = std::ranges::find(exp, m) != exp.end();
        if (ok) {
          hi.correct[m] = true;
        } else {
          hi.incorrect[m] = true;
        }
      }
    }
  }
  return hi;
}

void FlashcardView::draw(ImFont* smufl_font, ImFont* ui_font, double now_ms,
                         std::vector<midi::ScheduledMidiNote>& out_playback_notes) {
  const auto& c = colors();
  const float scale = ImGui::GetStyle().FontScaleDpi;

  // Single Slim Stage Header
  const float hdr_y = ImGui::GetCursorPosY();
  const float ctrl_h = 32.0f * scale;
  const float pill_h = status_pill_height();
  const float pill_y = hdr_y + std::max(0.0f, (ctrl_h - pill_h) * 0.5f);
  {
    ScopedFont tf(TypeStyle::Title);
    ImGui::SetCursorPosY(hdr_y + std::max(0.0f, (ctrl_h - ImGui::GetTextLineHeight()) * 0.5f));
    ImGui::TextUnformatted("Flashcards");
  }
  const char* cat_lbl = category_label(engine_.category());
  if (same_line_or_wrap(measure_status_pill(cat_lbl), 12.0f)) {
    ImGui::SetCursorPosY(pill_y);
  }
  status_pill(cat_lbl, StatusTone::Accent);
  const char* lvl_lbl =
      engine_.level() == core::FlashcardLevel::Romantic ? "Romantic" : "Foundation";
  if (same_line_or_wrap(measure_status_pill(lvl_lbl), 8.0f)) {
    ImGui::SetCursorPosY(pill_y);
  }
  status_pill(lvl_lbl, engine_.level() == core::FlashcardLevel::Romantic ? StatusTone::Success
                                                                         : StatusTone::Neutral);
  const std::string key_lbl = core::format_key_name(engine_.key());
  if (same_line_or_wrap(measure_status_pill(key_lbl), 8.0f)) {
    ImGui::SetCursorPosY(pill_y);
  }
  status_pill(key_lbl, StatusTone::Neutral);

  const float hear_w = measure_pill_button("Hear##fc_hear", ButtonTone::SoftAccent,
                                           IconId::VolumeOn, 0.0f, true, "E7");
  const float skip_w = measure_pill_button("Skip##fc_skip", ButtonTone::Secondary,
                                           IconId::SkipForward, 0.0f, true, "A7");
  const float opts_w =
      measure_pill_button("Options##fc_opts", ButtonTone::Secondary, IconId::Sliders, 0.0f, true);
  const float gap_w = 8.0f * scale;
  const float right_w = hear_w + gap_w + skip_w + gap_w + opts_w;
  const bool right_inline = place_right_aligned_or_wrap(right_w, 12.0f);
  if (right_inline) {
    ImGui::SetCursorPosY(hdr_y);
  }
  const float act_y = ImGui::GetCursorPosY();

  if (pill_button("Hear##fc_hear", ButtonTone::SoftAccent, IconId::VolumeOn, 32.0f, 0.0f, true,
                  "E7")) {
    const auto preview = build_current_prompt_preview(now_ms);
    out_playback_notes.insert(out_playback_notes.end(), preview.begin(), preview.end());
  }
  if (ImGui::IsItemHovered()) {
    ImGui::SetTooltip("Hear target shape (Piano: E7)");
  }
  if (right_inline) {
    ImGui::SameLine(0.0f, gap_w);
    ImGui::SetCursorPosY(act_y);
  } else if (same_line_or_wrap(skip_w, 8.0f)) {
    ImGui::SetCursorPosY(act_y);
  }
  if (pill_button("Skip##fc_skip", ButtonTone::Secondary, IconId::SkipForward, 32.0f, 0.0f, true,
                  "A7")) {
    engine_.next_card(now_ms);
    last_feedback_ = NoteFeedback::Neutral;
    status_banner_ = "Play the displayed shape";
  }
  if (ImGui::IsItemHovered()) {
    ImGui::SetTooltip("Skip to next card (Piano: A7)");
  }
  if (right_inline) {
    ImGui::SameLine(0.0f, gap_w);
    ImGui::SetCursorPosY(act_y);
  } else if (same_line_or_wrap(opts_w, 8.0f)) {
    ImGui::SetCursorPosY(act_y);
  }
  if (pill_button("Options##fc_opts", ButtonTone::Secondary, IconId::Sliders, 32.0f, 0.0f, true)) {
    ImGui::OpenPopup("##fc_options_pop");
  }
  if (ImGui::IsItemHovered()) {
    ImGui::SetTooltip("Shape category, bank level, and staff paper options");
  }

  if (ImGui::BeginPopup("##fc_options_pop")) {
    const float pop_w = 280.0f * scale;
    section_kicker("FLASHCARD OPTIONS");
    ImGui::Spacing();
    {
      ScopedFont sub(TypeStyle::Subheadline);
      ImGui::TextColored(c.text_secondary, "Shape Category");
    }
    static constexpr std::array<std::string_view, 4> kCats{"All", "Landmarks", "Intervals",
                                                           "Triads"};
    int cat_idx = static_cast<int>(engine_.category());
    if (segmented_control("##fc_cat_seg", &cat_idx, kCats, pop_w / scale, 28.0f)) {
      engine_.set_category(static_cast<core::FlashcardCategory>(cat_idx), now_ms);
      last_feedback_ = NoteFeedback::Neutral;
      status_banner_ = "Play the displayed shape";
    }
    ImGui::Spacing();
    {
      ScopedFont sub(TypeStyle::Subheadline);
      ImGui::TextColored(c.text_secondary, "Shape Bank Level");
    }
    static constexpr std::array<std::string_view, 2> kLevels{"Foundation (40)", "Romantic (64)"};
    int lvl_idx = static_cast<int>(engine_.level());
    if (segmented_control("##fc_lvl_seg", &lvl_idx, kLevels, pop_w / scale, 28.0f)) {
      engine_.set_level(static_cast<core::FlashcardLevel>(lvl_idx), now_ms);
      last_feedback_ = NoteFeedback::Neutral;
      status_banner_ = "Play the displayed shape";
    }
    hairline_separator(8.0f);
    settings_toggle_row("Warm Ivory Paper Staff", "##fc_paper_sw", &light_paper_theme_);
    ImGui::EndPopup();
  }

  ImGui::Dummy(ImVec2(0.0f, 4.0f * scale));

  // Prompt & Live RT Telemetry Strip
  const auto& prompt = engine_.current_prompt();
  const double live_elapsed_ms =
      engine_.is_card_solved() ? 0.0 : std::max(0.0, now_ms - engine_.prompt_shown_ms());

  StatusTone fb_tone = StatusTone::Neutral;
  if (last_feedback_ == NoteFeedback::Correct) {
    fb_tone = StatusTone::Success;
  } else if (last_feedback_ == NoteFeedback::Incorrect) {
    fb_tone = StatusTone::Danger;
  }
  const float rt_row_y = ImGui::GetCursorPosY();
  status_pill(status_banner_, fb_tone, IconId::None, true);

  const bool show_live_rt = (engine_.session_attempts() > 0U || engine_.is_card_solved());
  const std::string rt_str =
      show_live_rt ? std::format("{:.0f} ms", live_elapsed_ms) : std::string("Ready");
  if (same_line_or_wrap(measure_status_pill(rt_str, IconId::Bolt), 10.0f)) {
    ImGui::SetCursorPosY(rt_row_y);
  }
  status_pill(rt_str,
              !show_live_rt
                  ? StatusTone::Neutral
                  : (live_elapsed_ms <= 1500.0 ? StatusTone::Success : StatusTone::Warning),
              IconId::Bolt);

  // Never spoil the flashcard answer name before the user solves the card!
  const std::string avg_txt = (engine_.session_attempts() > 0U)
                                  ? std::format("{:.0f} ms", engine_.session_avg_reaction_ms())
                                  : std::string("\xE2\x80\x94");
  const std::string stats_line =
      engine_.is_card_solved()
          ? std::format("{}  \xC2\xB7  Session: {}/{} ({:.0f}%)  \xC2\xB7  Avg {}",
                        prompt.display_name, engine_.session_correct(), engine_.session_attempts(),
                        engine_.session_accuracy() * 100.0, avg_txt)
          : std::format("Session: {}/{} ({:.0f}%)  \xC2\xB7  Avg {}", engine_.session_correct(),
                        engine_.session_attempts(), engine_.session_accuracy() * 100.0, avg_txt);
  {
    ScopedFont sub(TypeStyle::Subheadline);
    const float stats_w = ImGui::CalcTextSize(stats_line.c_str()).x;
    if (same_line_or_wrap(stats_w, 12.0f)) {
      ImGui::SetCursorPosY(rt_row_y + std::max(0.0f, (pill_h - ImGui::GetTextLineHeight()) * 0.5f));
      ImGui::TextColored(c.text_secondary, "%s", stats_line.c_str());
    } else {
      text_wrapped_colored(c.text_secondary, stats_line);
    }
  }

  ImGui::Dummy(ImVec2(0.0f, 8.0f * scale));

  // Build Grand Staff measure for active flashcard prompt
  StaffMeasure measure{};
  const bool is_melodic = (prompt.steps.size() > 1);
  for (std::size_t s = 0; s < prompt.steps.size(); ++s) {
    const auto& step = prompt.steps[s];
    NoteFeedback fb = NoteFeedback::Neutral;
    std::string played_lbl;
    if (engine_.is_card_solved() || s < engine_.substep_index()) {
      fb = NoteFeedback::Correct;
    } else if (s == engine_.substep_index() && last_feedback_ == NoteFeedback::Incorrect) {
      fb = NoteFeedback::Incorrect;
      played_lbl = core::format_midi_list(engine_.last_played_midi(), engine_.key());
    }

    StaffChord chord{};
    chord.duration = is_melodic ? NoteDuration::Quarter : NoteDuration::Whole;
    chord.is_active_cursor = (!engine_.is_card_solved() && s == engine_.substep_index());
    if (s == 0 && engine_.is_card_solved()) {
      chord.annotation = prompt.detail_label;
    }

    for (std::size_t n = 0; n < step.notes.size(); ++n) {
      const core::Clef nclef = (n < step.note_clefs.size()) ? step.note_clefs[n] : step.clef;
      chord.notes.push_back(StaffNote{
          .note = step.notes[n],
          .clef = nclef,
          .feedback = fb,
          .played_label = (n == 0) ? played_lbl : std::string{},
          .duration = std::nullopt,
      });
    }
    measure.chords.push_back(std::move(chord));
  }

  std::array<StaffMeasure, 1> measures{std::move(measure)};
  StaffRenderOptions opts{};
  opts.key = engine_.key();
  opts.view_mode = StaffViewMode::GrandStaff;
  opts.staff_space = std::clamp(14.0f * scale, 11.0f, 20.0f);
  opts.grand_staff_gap_spaces = 6.6f;
  opts.light_paper_theme = light_paper_theme_;

  const float canvas_w = std::max(80.0f, ImGui::GetContentRegionAvail().x);

  draw_staff_canvas("##flashcard_staff", smufl_font, ui_font, canvas_w, measures, opts);

  ImGui::Dummy(ImVec2(0.0f, 12.0f * scale));

  // Adaptive Focus Queue Card (borderless Apple table)
  begin_card("##fc_focus_queue", ImVec2(0.0f, 0.0f), 14.0f, 14.0f, true, true);
  section_kicker("ADAPTIVE FOCUS QUEUE (WEAKEST & SLOWEST FIRST)");
  ImGui::Spacing();
  if (ImGui::BeginTable("##weakest_shapes_apple", 4,
                        ImGuiTableFlags_SizingStretchProp | ImGuiTableFlags_RowBg)) {
    ImGui::TableSetupColumn("Shape", ImGuiTableColumnFlags_WidthStretch, 2.2f);
    ImGui::TableSetupColumn("Attempts", ImGuiTableColumnFlags_WidthStretch, 0.7f);
    ImGui::TableSetupColumn("Accuracy", ImGuiTableColumnFlags_WidthStretch, 0.9f);
    ImGui::TableSetupColumn("Avg Reaction", ImGuiTableColumnFlags_WidthStretch, 1.0f);
    {
      ScopedFont cap(TypeStyle::Caption);
      ImGui::PushStyleColor(ImGuiCol_Text, c.text_tertiary);
      ImGui::TableHeadersRow();
      ImGui::PopStyleColor();
    }

    for (const auto& item : engine_.weakest_shapes(4)) {
      ImGui::TableNextRow(0, 30.0f * scale);
      const float line_h = ImGui::GetTextLineHeight();
      const float row_h = 30.0f * scale;
      const float pad_y = std::max(0.0f, (row_h - line_h) * 0.5f - ImGui::GetStyle().CellPadding.y);
      ImGui::TableSetColumnIndex(0);
      ImGui::SetCursorPosY(ImGui::GetCursorPosY() + pad_y);
      ImGui::TextUnformatted(item.display_name.c_str());
      ImGui::TableSetColumnIndex(1);
      ImGui::SetCursorPosY(ImGui::GetCursorPosY() + pad_y);
      ImGui::TextColored(c.text_secondary, "%u", item.telemetry.attempts);
      ImGui::TableSetColumnIndex(2);
      ImGui::SetCursorPosY(ImGui::GetCursorPosY() + pad_y);
      if (item.telemetry.attempts == 0) {
        ImGui::TextColored(c.text_tertiary, "Unseen");
      } else {
        const double acc_pct = item.telemetry.accuracy() * 100.0;
        ImGui::TextColored(acc_pct < 85.0 ? c.danger_text : c.success_text, "%.0f%%", acc_pct);
      }
      ImGui::TableSetColumnIndex(3);
      ImGui::SetCursorPosY(ImGui::GetCursorPosY() + pad_y);
      if (item.telemetry.attempts == 0 || item.telemetry.ema_reaction_ms <= 0.0) {
        ImGui::TextColored(c.text_tertiary, "\xE2\x80\x94");
      } else {
        ImGui::TextColored(item.telemetry.ema_reaction_ms > 1500.0 ? c.warning_text
                                                                   : c.text_primary,
                           "%.0f ms", item.telemetry.ema_reaction_ms);
      }
    }
    ImGui::EndTable();
  }
  end_card();
}

} // namespace selfano::ui
