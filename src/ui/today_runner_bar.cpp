#include "ui/today_runner_bar.hpp"

#include "ui/design_system.hpp"
#include "ui/icons.hpp"
#include "ui/widgets.hpp"

#include "imgui.h"

#include <algorithm>
#include <format>
#include <string>

namespace selfano::ui {

TodayRunnerActions draw_today_runner_bar(const TodayRunnerBarState& state) {
  TodayRunnerActions actions{};
  const auto& c = colors();
  const float scale = ImGui::GetStyle().FontScaleDpi;

  // Compact top breadcrumb bar
  begin_card("##today_runner_crumb", {}, 8.0f, 10.0f, true);
  const float crumb_y = ImGui::GetCursorPosY();
  const float crumb_h = 26.0f * scale;

  if (pill_button("Today##tr_back", ButtonTone::Ghost, IconId::ChevronLeft, 26.0f, 0.0f, true,
                  "A0")) {
    actions.return_to_today = true;
  }
  ImGui::SameLine(0.0f, 8.0f * scale);
  ImGui::SetCursorPosY(crumb_y + std::max(0.0f, (crumb_h - status_pill_height()) * 0.5f));
  status_pill(std::format("Step {} of 4", state.step_index + 1U), StatusTone::Accent, IconId::None,
              true);
  ImGui::SameLine(0.0f, 8.0f * scale);
  {
    ScopedFont hf(TypeStyle::Headline);
    ImGui::SetCursorPosY(crumb_y + std::max(0.0f, (crumb_h - ImGui::GetTextLineHeight()) * 0.5f));
    ImGui::Text("%.*s", static_cast<int>(state.step_title.size()), state.step_title.data());
  }
  if (!state.progress_detail.empty()) {
    const std::string det_str = std::format("\xC2\xB7  {}", state.progress_detail);
    float det_w = 0.0f;
    {
      ScopedFont sf(TypeStyle::Subheadline);
      det_w = ImGui::CalcTextSize(det_str.c_str()).x;
    }
    const char* skip_lbl_chk = state.is_final_step ? "Finish##tr_skip" : "Skip Step##tr_skip";
    const float skip_w_chk = measure_pill_button(skip_lbl_chk, ButtonTone::Ghost,
                                                 IconId::ChevronRight, 0.0f, true, "D7");
    if (previous_item_right_x() + 10.0f * scale + det_w + 12.0f * scale + skip_w_chk <=
        content_right_x()) {
      ImGui::SameLine(0.0f, 10.0f * scale);
      ScopedFont sf(TypeStyle::Subheadline);
      ImGui::SetCursorPosY(crumb_y + std::max(0.0f, (crumb_h - ImGui::GetTextLineHeight()) * 0.5f));
      ImGui::TextColored(c.text_secondary, "%s", det_str.c_str());
    }
  }

  const char* skip_lbl = state.is_final_step ? "Finish##tr_skip" : "Skip Step##tr_skip";
  const float skip_w =
      measure_pill_button(skip_lbl, ButtonTone::Ghost, IconId::ChevronRight, 0.0f, true, "D7");
  if (place_right_aligned_or_wrap(skip_w, 12.0f)) {
    ImGui::SetCursorPosY(crumb_y);
  }
  if (pill_button(skip_lbl, ButtonTone::Ghost, IconId::ChevronRight, 26.0f, 0.0f, true, "D7")) {
    actions.skip_step = true;
  }
  end_card();

  // Non-interrupting Step Complete & optional Reading Milestone banner (merged when both active
  // to preserve vertical space for the practice canvas below)
  if (state.step_goal_reached || state.offer_reading_promotion) {
    ImGui::Dummy(ImVec2(0.0f, 6.0f * scale));
    begin_card("##today_step_done_card", {}, 12.0f, 12.0f, true, true);
    if (state.step_goal_reached) {
      status_pill(std::format("Step {} Complete", state.step_index + 1U), StatusTone::Success,
                  IconId::Check, true);
      if (!state.evidence_summary.empty()) {
        ImGui::SameLine(0.0f, 10.0f * scale);
        ScopedFont sf(TypeStyle::Subheadline);
        text_wrapped_colored(c.text_secondary, state.evidence_summary);
      }
      ImGui::Dummy(ImVec2(0.0f, 6.0f * scale));
      const std::string primary_lbl =
          state.is_final_step
              ? std::string("Finish Today's Plan##tr_next")
              : std::format("Next: {} \xE2\x86\x92##tr_next", state.next_step_label);
      if (pill_button(primary_lbl.c_str(), ButtonTone::Primary,
                      state.is_final_step ? IconId::Check : IconId::Play, 32.0f, 0.0f, true,
                      "C8")) {
        actions.advance_next_step = true;
      }
      const std::string repeat_btn = state.repeat_button_label.empty()
                                         ? std::string("Do one more round##tr_more")
                                         : std::format("{}##tr_more", state.repeat_button_label);
      const IconId repeat_icon = state.repeat_button_label.empty() ? IconId::Refresh : IconId::Play;
      const float more_w = measure_pill_button(repeat_btn.c_str(), ButtonTone::Secondary,
                                               repeat_icon, 0.0f, true, "G7");
      (void)same_line_or_wrap(more_w, 8.0f);
      if (pill_button(repeat_btn.c_str(), ButtonTone::Secondary, repeat_icon, 32.0f, 0.0f, true,
                      "G7")) {
        actions.repeat_one_more_round = true;
      }
      if (!state.offer_reading_promotion && !state.promotion_progress_note.empty()) {
        ImGui::Dummy(ImVec2(0.0f, 4.0f * scale));
        ScopedFont cap(TypeStyle::Caption);
        text_wrapped_colored(c.text_secondary, state.promotion_progress_note);
      }
    }

    if (state.offer_reading_promotion) {
      if (state.step_goal_reached) {
        hairline_separator(8.0f);
      }
      status_pill("Reading Milestone", StatusTone::Accent, IconId::Sparkles, true);
      ImGui::SameLine(0.0f, 10.0f * scale);
      {
        ScopedFont hf(TypeStyle::Headline);
        ImGui::TextWrapped("Ready for Reading Level %d? You cleared 3 sessions cleanly.",
                           state.next_reading_level);
      }
      ImGui::Dummy(ImVec2(0.0f, 6.0f * scale));
      const std::string up_lbl =
          std::format("Level Up to Level {}##tr_rup", state.next_reading_level);
      if (pill_button(up_lbl.c_str(),
                      state.step_goal_reached ? ButtonTone::SoftAccent : ButtonTone::Primary,
                      IconId::Check, 30.0f, 0.0f, true, "A7")) {
        actions.accept_reading_promotion = true;
      }
      const float stay_w =
          measure_pill_button("Stay here a bit longer##tr_rstay", ButtonTone::Secondary,
                              IconId::None, 0.0f, true, "B7");
      (void)same_line_or_wrap(stay_w, 8.0f);
      if (pill_button("Stay here a bit longer##tr_rstay", ButtonTone::Secondary, IconId::None,
                      30.0f, 0.0f, true, "B7")) {
        actions.defer_reading_promotion = true;
      }
    }
    end_card();
  }

  ImGui::Dummy(ImVec2(0.0f, 6.0f * scale));
  return actions;
}

} // namespace selfano::ui
