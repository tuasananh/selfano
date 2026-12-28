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
  const float row_right = ImGui::GetWindowPos().x + ImGui::GetWindowContentRegionMax().x;

  if (pill_button("\xE2\x86\x90 Today##tr_back", ButtonTone::Ghost, IconId::None, 26.0f, 0.0f, true,
                  "A0")) {
    actions.return_to_today = true;
  }
  ImGui::SameLine(0.0f, 8.0f * scale);
  status_pill(std::format("Step {} of 4", state.step_index + 1U), StatusTone::Accent, IconId::None,
              true);
  ImGui::SameLine(0.0f, 8.0f * scale);
  {
    ScopedFont hf(TypeStyle::Headline);
    ImGui::AlignTextToFramePadding();
    ImGui::Text("%.*s", static_cast<int>(state.step_title.size()), state.step_title.data());
  }
  if (!state.progress_detail.empty()) {
    ImGui::SameLine(0.0f, 10.0f * scale);
    ScopedFont sf(TypeStyle::Subheadline);
    ImGui::AlignTextToFramePadding();
    ImGui::TextColored(c.text_secondary, "\xC2\xB7  %.*s",
                       static_cast<int>(state.progress_detail.size()),
                       state.progress_detail.data());
  }

  const char* skip_lbl = state.is_final_step ? "Finish##tr_skip" : "Skip Step##tr_skip";
  const float skip_w =
      measure_pill_button(skip_lbl, ButtonTone::Ghost, IconId::ChevronRight, 104.0f, true, "D7");
  if (ImGui::GetItemRectMax().x + 12.0f * scale + skip_w <= row_right) {
    ImGui::SameLine(0.0f, std::max(8.0f * scale, row_right - ImGui::GetItemRectMax().x - skip_w));
  }
  if (pill_button(skip_lbl, ButtonTone::Ghost, IconId::ChevronRight, 26.0f, 104.0f, true, "D7")) {
    actions.skip_step = true;
  }
  end_card();

  // Non-interrupting Step Complete completion card
  if (state.step_goal_reached) {
    ImGui::Dummy(ImVec2(0.0f, 6.0f * scale));
    begin_card("##today_step_done_card", {}, 12.0f, 12.0f, true, true);
    status_pill(std::format("Step {} Complete", state.step_index + 1U), StatusTone::Success,
                IconId::Check, true);
    if (!state.evidence_summary.empty()) {
      ImGui::SameLine(0.0f, 10.0f * scale);
      ScopedFont sf(TypeStyle::Subheadline);
      ImGui::AlignTextToFramePadding();
      ImGui::TextColored(c.text_secondary, "%.*s", static_cast<int>(state.evidence_summary.size()),
                         state.evidence_summary.data());
    }
    ImGui::Dummy(ImVec2(0.0f, 6.0f * scale));
    const std::string primary_lbl =
        state.is_final_step ? std::string("Finish Today's Plan##tr_next")
                            : std::format("Next: {} \xE2\x86\x92##tr_next", state.next_step_label);
    if (pill_button(primary_lbl.c_str(), ButtonTone::Primary,
                    state.is_final_step ? IconId::Check : IconId::Play, 32.0f, 0.0f, true, "C8")) {
      actions.advance_next_step = true;
    }
    ImGui::SameLine(0.0f, 8.0f * scale);
    if (pill_button("Do one more round##tr_more", ButtonTone::Secondary, IconId::Refresh, 32.0f,
                    0.0f, true, "G7")) {
      actions.repeat_one_more_round = true;
    }
    end_card();
  }

  // Non-blocking Reading Level promotion offer
  if (state.offer_reading_promotion) {
    ImGui::Dummy(ImVec2(0.0f, 6.0f * scale));
    begin_card("##today_read_promo", {}, 12.0f, 12.0f, true, true);
    status_pill("Reading Milestone", StatusTone::Accent, IconId::Sparkles, true);
    ImGui::SameLine(0.0f, 10.0f * scale);
    {
      ScopedFont hf(TypeStyle::Headline);
      ImGui::AlignTextToFramePadding();
      ImGui::Text("Ready for Reading Level %d? You cleared 3 sessions cleanly.",
                  state.next_reading_level);
    }
    ImGui::Dummy(ImVec2(0.0f, 6.0f * scale));
    const std::string up_lbl =
        std::format("Level Up to Level {}##tr_rup", state.next_reading_level);
    if (pill_button(up_lbl.c_str(), ButtonTone::Primary, IconId::Check, 30.0f, 0.0f, true, "A7")) {
      actions.accept_reading_promotion = true;
    }
    ImGui::SameLine(0.0f, 8.0f * scale);
    if (pill_button("Stay here a bit longer##tr_rstay", ButtonTone::Secondary, IconId::None, 30.0f,
                    0.0f, true, "B7")) {
      actions.defer_reading_promotion = true;
    }
    end_card();
  }

  ImGui::Dummy(ImVec2(0.0f, 6.0f * scale));
  return actions;
}

} // namespace selfano::ui
