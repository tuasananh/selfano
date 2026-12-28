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

HarmonyChallengeViewActions HarmonyChallengeView::draw(ImFont* smufl_font, ImFont* ui_font) {
  HarmonyChallengeViewActions actions{};
  const auto& c = colors();
  const float scale = ImGui::GetStyle().FontScaleDpi;

  if (ImGui::BeginChild("##harmony_challenge_scroll", ImVec2(0.0f, 0.0f), 0,
                        ImGuiWindowFlags_AlwaysVerticalScrollbar)) {
    const float avail_w = std::max(340.0f * scale, ImGui::GetContentRegionAvail().x - 6.0f * scale);
    const float max_w = std::min(1020.0f * scale, avail_w);
    const float pad_x = std::max(0.0f, (avail_w - max_w) * 0.5f);
    if (pad_x > 1.0f) {
      ImGui::SetCursorPosX(ImGui::GetCursorPosX() + pad_x);
    }

    ImGui::BeginGroup();
    ImGui::PushItemWidth(max_w);

    const std::string back_lbl = std::format("\xE2\x86\x90 {}##hc_back", breadcrumb_origin_);
    if (pill_button(back_lbl.c_str(), ButtonTone::Ghost, IconId::None, 28.0f, 0.0f, true, "A0")) {
      actions.back_requested = true;
    }
    ImGui::SameLine(0.0f, 10.0f * scale);
    {
      ScopedFont tf(TypeStyle::Title);
      ImGui::AlignTextToFramePadding();
      ImGui::TextUnformatted("Harmony Lab");
    }
    ImGui::SameLine(0.0f, 10.0f * scale);
    status_pill(core::format_key_name(engine_.preset().key), StatusTone::Accent);

    ImGui::Dummy(ImVec2(0.0f, 8.0f * scale));

    // Preset selector pills
    const auto& presets = core::harmony_challenge_presets();
    const float col_right = ImGui::GetCursorScreenPos().x + max_w;
    for (std::size_t i = 0U; i < presets.size(); ++i) {
      const auto& p = presets[i];
      const std::string lbl = std::format("T{} {}##hc_pre_{}", p.min_tier, p.title, i);
      const float est_w = ImGui::CalcTextSize(p.title.c_str()).x + 48.0f * scale;
      if (i > 0U && ImGui::GetItemRectMax().x + 6.0f * scale + est_w <= col_right) {
        ImGui::SameLine(0.0f, 6.0f * scale);
      }
      if (pill_button(lbl.c_str(),
                      i == engine_.preset_index() ? ButtonTone::Primary : ButtonTone::Secondary,
                      IconId::None, 28.0f, 0.0f, true)) {
        engine_.select_preset(i);
      }
    }

    ImGui::Dummy(ImVec2(0.0f, 10.0f * scale));

    // Progression card
    begin_card("##hc_main_card", ImVec2(max_w, 0.0f), 18.0f, 16.0f, true, true);
    {
      ScopedFont hf(TypeStyle::Headline);
      ImGui::TextWrapped("%s", engine_.preset().title.c_str());
    }
    {
      ScopedFont bf(TypeStyle::Subheadline);
      ImGui::PushStyleColor(ImGuiCol_Text, c.text_secondary);
      ImGui::TextWrapped("%s", engine_.preset().subtitle.c_str());
      ImGui::PopStyleColor();
    }

    ImGui::Dummy(ImVec2(0.0f, 10.0f * scale));

    // Step progression pills (I -> V7/V -> V -> I)
    const auto& steps = engine_.preset().steps;
    for (std::size_t si = 0U; si < steps.size(); ++si) {
      if (si > 0U) {
        ImGui::SameLine(0.0f, 6.0f * scale);
        ImGui::AlignTextToFramePadding();
        ImGui::TextColored(c.text_tertiary, "\xE2\x86\x92");
        ImGui::SameLine(0.0f, 6.0f * scale);
      }
      const bool done = engine_.is_complete() || si < engine_.current_step_index();
      const bool cur = !engine_.is_complete() && si == engine_.current_step_index();
      const StatusTone tone = done  ? StatusTone::Success
                              : cur ? StatusTone::Accent
                                    : StatusTone::Neutral;
      status_pill(std::format("{} ({})", steps[si].roman, steps[si].chord_name), tone,
                  done ? IconId::Check : IconId::None, true);
    }

    ImGui::Dummy(ImVec2(0.0f, 10.0f * scale));

    // Action row: Hear Example + Reset
    if (pill_button("Hear Example & Resolution##hc_hear", ButtonTone::SoftAccent, IconId::VolumeOn,
                    30.0f, 0.0f, true, "E7")) {
      actions.preview_playback = engine_.build_example_playback();
    }
    ImGui::SameLine(0.0f, 8.0f * scale);
    if (pill_button("Restart Progression##hc_reset", ButtonTone::Secondary, IconId::Refresh, 30.0f,
                    0.0f, true, "G7")) {
      engine_.reset();
    }

    ImGui::Dummy(ImVec2(0.0f, 8.0f * scale));

    // Current prompt hint & live feedback above the staff so it is always above the fold
    const auto& cur_step = engine_.current_step();
    {
      ScopedFont hf(TypeStyle::Headline);
      ImGui::TextWrapped("%s", cur_step.plain_hint.c_str());
    }
    {
      ScopedFont sf(TypeStyle::Subheadline);
      ImGui::TextColored(engine_.is_complete() ? c.success_text : c.text_secondary, "%.*s",
                         static_cast<int>(engine_.last_feedback().size()),
                         engine_.last_feedback().data());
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
    opt.light_paper_theme = true;
    opt.show_time_signature_4_4 = false;
    const float staff_w = std::max(300.0f * scale, ImGui::GetContentRegionAvail().x);
    draw_staff_canvas("##hc_staff", smufl_font, ui_font, staff_w, measures, opt);
    end_card();

    ImGui::PopItemWidth();
    ImGui::EndGroup();
  }
  ImGui::EndChild();
  return actions;
}

} // namespace selfano::ui
