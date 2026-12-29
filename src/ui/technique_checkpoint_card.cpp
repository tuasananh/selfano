#include "ui/technique_checkpoint_card.hpp"

#include "core/technique_checkpoints.hpp"

#include "ui/animated_webp.hpp"
#include "ui/design_system.hpp"
#include "ui/icons.hpp"
#include "ui/pedagogy_diagrams.hpp"
#include "ui/widgets.hpp"

#include "imgui.h"

#include <algorithm>
#include <format>
#include <string>

namespace selfano::ui {

TechniqueCheckpointActions
draw_technique_checkpoint_card(const core::TechniqueCheckpoint& checkpoint, float max_width,
                               bool show_dismiss_only, bool show_actions,
                               const TechniqueLiveTelemetry& telemetry) {
  TechniqueCheckpointActions actions{};
  const auto& c = colors();
  const float scale = ImGui::GetStyle().FontScaleDpi;

  const std::string cid = std::format("##tech_cp_{}", checkpoint.id_str);
  begin_card(cid.c_str(), ImVec2(max_width, 0.0f), 18.0f, 14.0f, true, true);

  if (show_actions && !show_dismiss_only) {
    section_kicker("BEFORE YOU PLAY  \xC2\xB7  30-SECOND TECHNIQUE TIP");
    ImGui::Dummy(ImVec2(0.0f, 6.0f * scale));
  }
  status_pill("Technique Checkpoint", StatusTone::Accent, IconId::Sparkles, true);
  ImGui::SameLine(0.0f, 8.0f * scale);
  status_pill(std::format("Tier {}", checkpoint.min_tier), StatusTone::Neutral);

  ImGui::Dummy(ImVec2(0.0f, 6.0f * scale));
  {
    ScopedFont tf(TypeStyle::Title);
    ImGui::TextWrapped("%s", checkpoint.title.c_str());
  }
  {
    ScopedFont sf(TypeStyle::Subheadline);
    text_wrapped_colored(c.text_secondary, checkpoint.subtitle);
  }

  ImGui::Dummy(ImVec2(0.0f, 8.0f * scale));
  const float diag_w = std::max(80.0f, ImGui::GetContentRegionAvail().x);
  if (!draw_technique_webp_player(checkpoint.id_str, diag_w, 224.0f)) {
    draw_technique_checkpoint_diagram(diag_w, checkpoint.id, telemetry);
  }

  ImGui::Dummy(ImVec2(0.0f, 8.0f * scale));
  {
    ScopedFont bf(TypeStyle::Body);
    for (const auto& cue : checkpoint.cues) {
      ImGui::TextColored(c.accent_text, "\xE2\x80\xA2");
      ImGui::SameLine(0.0f, 8.0f * scale);
      ImGui::BeginGroup();
      ImGui::TextWrapped("%s", cue.c_str());
      ImGui::EndGroup();
    }
  }

  if (!checkpoint.bench_micro_drill.empty()) {
    ImGui::Dummy(ImVec2(0.0f, 6.0f * scale));
    begin_card("##tech_cp_micro", ImVec2(0.0f, 0.0f), 10.0f, 8.0f, true, false);
    section_kicker("30-SECOND BENCH FEEL");
    {
      ScopedFont bf(TypeStyle::Subheadline);
      ImGui::TextWrapped("%s", checkpoint.bench_micro_drill.c_str());
    }
    end_card();
  }

  if (show_actions) {
    ImGui::Dummy(ImVec2(0.0f, 10.0f * scale));
    if (show_dismiss_only) {
      if (pill_button("Close##tcp_close", ButtonTone::Primary, IconId::Check, 32.0f, 0.0f, true,
                      "C8")) {
        actions.dismissed = true;
      }
    } else {
      if (pill_button("Got it \xE2\x80\x94 Continue##tcp_ack", ButtonTone::Primary, IconId::Check,
                      32.0f, 0.0f, true, "C8")) {
        actions.acknowledged = true;
      }
      const float later_w = measure_pill_button("Remind me later##tcp_later", ButtonTone::Secondary,
                                                IconId::None, 0.0f, true, "D7");
      (void)same_line_or_wrap(later_w, 8.0f);
      if (pill_button("Remind me later##tcp_later", ButtonTone::Secondary, IconId::None, 32.0f,
                      0.0f, true, "D7")) {
        actions.dismissed = true;
      }
    }
  }

  end_card();
  return actions;
}

} // namespace selfano::ui
