#include "ui/harmony_challenge_view.hpp"

#include "core/harmony_challenge_engine.hpp"
#include "core/key_signature.hpp"
#include "core/pitch.hpp"

#include "midi/chord_grouper.hpp"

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
#include <string>
#include <utility>
#include <vector>

namespace selfano::ui {

void HarmonyChallengeView::on_played_chord(const midi::PlayedChord& chord, bool& out_chime) {
  out_chime = false;
  if (chord.notes.empty()) {
    return;
  }
  const auto res = engine_.submit_chord(chord.notes);
  if (res.matched) {
    out_chime = true;
  }
}

VirtualPianoHighlights
HarmonyChallengeView::virtual_piano_highlights(const std::array<bool, 128>& held_notes) const {
  VirtualPianoHighlights hi{};
  hi.held = held_notes;
  if (!engine_.is_complete()) {
    for (const core::MidiPitch m : engine_.current_step().example_voicing) {
      if (m < 128U) {
        hi.target[m] = true;
      }
    }
  }
  return hi;
}

HarmonyChallengeViewActions HarmonyChallengeView::draw(ImFont* smufl_font, ImFont* ui_font,
                                                       bool show_back_button) {
  HarmonyChallengeViewActions actions{};
  const auto& c = colors();
  const float scale = ImGui::GetStyle().FontScaleDpi;

  if (ImGui::BeginChild("##harmony_challenge_scroll", ImVec2(0.0f, 0.0f))) {
    const float avail_w = std::max(80.0f, ImGui::GetContentRegionAvail().x - 6.0f * scale);
    const float max_w = avail_w;

    ImGui::BeginGroup();
    ImGui::PushItemWidth(max_w);

    // Unified 32px Stage Header with right-aligned Hear Example + Restart actions
    const float hdr_y = ImGui::GetCursorPosY();
    const float hdr_h = 32.0f * scale;
    if (show_back_button) {
      const std::string back_lbl = std::format("{}##hc_back", breadcrumb_origin_);
      if (pill_button(back_lbl.c_str(), ButtonTone::Ghost, IconId::ChevronLeft, 30.0f, 0.0f,
                      true)) {
        actions.back_requested = true;
      }
      ImGui::SameLine(0.0f, 10.0f * scale);
    }
    {
      ScopedFont tf(TypeStyle::Title);
      ImGui::SetCursorPosY(row_center_y(hdr_y, hdr_h, ImGui::GetTextLineHeight()));
      ImGui::TextUnformatted("Harmony Lab");
    }
    ImGui::SameLine(0.0f, 10.0f * scale);
    ImGui::SetCursorPosY(row_center_y(hdr_y, hdr_h, status_pill_height()));
    status_pill(core::format_key_name(engine_.preset().key), StatusTone::Accent);

    const float hear_w = measure_pill_button("Hear Example##hc_hear", ButtonTone::SoftAccent,
                                             IconId::VolumeOn, 0.0f, true, "E7");
    const float rst_w = measure_pill_button("Restart##hc_reset", ButtonTone::Secondary,
                                            IconId::Refresh, 0.0f, true, "G7");
    const float right_act_w = hear_w + 8.0f * scale + rst_w;
    if (place_right_aligned_or_wrap(right_act_w, 12.0f)) {
      ImGui::SetCursorPosY(hdr_y);
    }
    const float act_y = ImGui::GetCursorPosY();
    if (pill_button("Hear Example##hc_hear", ButtonTone::SoftAccent, IconId::VolumeOn, 32.0f, 0.0f,
                    true, "E7")) {
      actions.preview_playback = engine_.build_example_playback();
    }
    if (same_line_or_wrap(rst_w, 8.0f)) {
      ImGui::SetCursorPosY(act_y);
    }
    if (pill_button("Restart##hc_reset", ButtonTone::Secondary, IconId::Refresh, 32.0f, 0.0f, true,
                    "G7")) {
      engine_.reset();
    }
    ImGui::SetCursorPosY(std::max(ImGui::GetCursorPosY(), act_y + hdr_h));

    vspace(8.0f);

    // Preset selector pills
    const auto& presets = core::harmony_challenge_presets();
    const float col_right = ImGui::GetCursorScreenPos().x + max_w;
    for (std::size_t i = 0U; i < presets.size(); ++i) {
      const auto& p = presets[i];
      const std::string lbl = std::format("T{} {}##hc_pre_{}", p.min_tier, p.title, i);
      const ButtonTone tone =
          (i == engine_.preset_index()) ? ButtonTone::Primary : ButtonTone::Secondary;
      const float btn_w = measure_pill_button(lbl.c_str(), tone, IconId::None, 0.0f, true);
      if (i > 0U && ImGui::GetItemRectMax().x + 6.0f * scale + btn_w <= col_right) {
        ImGui::SameLine(0.0f, 6.0f * scale);
      }
      if (pill_button(lbl.c_str(), tone, IconId::None, 28.0f, 0.0f, true)) {
        engine_.select_preset(i);
      }
    }

    vspace(10.0f);

    // Progression card
    begin_card("##hc_main_card", ImVec2(max_w, 0.0f), 18.0f, 16.0f, true, true);
    {
      ScopedFont hf(TypeStyle::Headline);
      ImGui::TextWrapped("%s", engine_.preset().title.c_str());
    }
    {
      ScopedFont bf(TypeStyle::Subheadline);
      text_wrapped_colored(c.text_secondary, engine_.preset().subtitle);
    }

    vspace(8.0f);

    // Step progression pills (I -> V7/V -> V -> I) with wrap guard and centered arrows
    const auto& steps = engine_.preset().steps;
    const float pill_h = status_pill_height();
    const float arrow_w = ImGui::CalcTextSize("\xE2\x86\x92").x;
    const float arrow_h = ImGui::GetTextLineHeight();
    float step_row_y = ImGui::GetCursorPosY();
    for (std::size_t si = 0U; si < steps.size(); ++si) {
      const bool done = engine_.is_complete() || si < engine_.current_step_index();
      const bool cur = !engine_.is_complete() && si == engine_.current_step_index();
      const StatusTone tone = done  ? StatusTone::Success
                              : cur ? StatusTone::Accent
                                    : StatusTone::Neutral;
      const std::string step_lbl = std::format("{} ({})", steps[si].roman, steps[si].chord_name);
      const float step_w = measure_status_pill(step_lbl, done ? IconId::Check : IconId::None, true);
      if (si > 0U) {
        const float pair_w = 6.0f * scale + arrow_w + 6.0f * scale + step_w;
        if (previous_item_right_x() + pair_w <= content_right_x() + 0.5f) {
          ImGui::SameLine(0.0f, 6.0f * scale);
          ImGui::SetCursorPosY(row_center_y(step_row_y, pill_h, arrow_h));
          ImGui::TextColored(c.text_tertiary, "\xE2\x86\x92");
          ImGui::SameLine(0.0f, 6.0f * scale);
          ImGui::SetCursorPosY(step_row_y);
        } else {
          step_row_y = ImGui::GetCursorPosY();
        }
      }
      status_pill(step_lbl, tone, done ? IconId::Check : IconId::None, true);
    }

    vspace(8.0f);

    // Current prompt hint & live feedback (skip duplicate line when feedback repeats prompt)
    const auto& cur_step = engine_.current_step();
    {
      ScopedFont hf(TypeStyle::Headline);
      ImGui::TextWrapped("%s", cur_step.plain_hint.c_str());
    }
    if (engine_.is_complete() ||
        (!engine_.last_feedback().empty() &&
         engine_.last_feedback().find(cur_step.chord_name) == std::string::npos)) {
      ScopedFont sf(TypeStyle::Subheadline);
      text_wrapped_colored(engine_.is_complete() ? c.success_text : c.text_secondary,
                           engine_.last_feedback());
    }

    ImGui::Dummy(ImVec2(0.0f, 6.0f * scale));

    // Grand Staff rendering of the current chord prompt
    StaffMeasure meas{};
    StaffChord ch{};
    ch.duration = NoteDuration::Whole;
    ch.is_active_cursor = !engine_.is_complete();
    ch.annotation = std::format("{} ({})", cur_step.roman, cur_step.chord_name);
    for (const core::MidiPitch m : cur_step.example_voicing) {
      if (const auto sp = core::spell_midi_in_key(m, engine_.preset().key); sp.has_value()) {
        ch.notes.push_back(StaffNote{
            .note = *sp,
            .clef = (m >= 60U) ? core::Clef::Treble : core::Clef::Bass,
            .feedback = engine_.is_complete() ? NoteFeedback::Correct : NoteFeedback::Neutral,
        });
      }
    }
    meas.chords.push_back(std::move(ch));
    const std::vector<StaffMeasure> measures{std::move(meas)};
    StaffRenderOptions opt{};
    opt.key = engine_.preset().key;
    opt.light_paper_theme = light_paper_theme_;
    opt.show_time_signature_4_4 = false;
    const float staff_w = std::max(80.0f, ImGui::GetContentRegionAvail().x);
    draw_staff_canvas("##hc_staff", smufl_font, ui_font, staff_w, measures, opt);
    end_card();

    ImGui::PopItemWidth();
    ImGui::EndGroup();
  }
  ImGui::EndChild();
  return actions;
}

} // namespace selfano::ui
