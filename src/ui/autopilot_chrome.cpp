#include "ui/autopilot_chrome.hpp"

#include "core/autopilot.hpp"

#include "ui/design_system.hpp"
#include "ui/icons.hpp"
#include "ui/widgets.hpp"

#include "imgui.h"

#include <algorithm>
#include <array>
#include <cfloat>
#include <cmath>
#include <cstddef>
#include <format>
#include <string>
#include <string_view>

namespace selfano::ui {

namespace {

[[nodiscard]] const char* short_block_name(core::AutopilotStage st) noexcept {
  switch (st) {
  case core::AutopilotStage::Stage1WarmUp:
    return "Warm-Up";
  case core::AutopilotStage::Stage2AFlashcards:
    return "Flashcards";
  case core::AutopilotStage::Stage2BEtudes:
    return "Etudes";
  case core::AutopilotStage::Stage3Lessons:
    return "Lessons";
  case core::AutopilotStage::Stage4ASrs:
    return "SRS";
  case core::AutopilotStage::Stage4BEarTrainer:
    return "Ear";
  }
  return "";
}

} // namespace

AutopilotBarActions draw_autopilot_bar(const core::AutopilotSession& autopilot,
                                       bool sidebar_collapsed) {
  AutopilotBarActions actions{};
  const auto& c = colors();
  const float scale = ImGui::GetStyle().FontScaleDpi;

  const auto& blocks = autopilot.blocks();
  const double total_dur = std::max(1.0, autopilot.total_duration_sec());
  const auto& blk = autopilot.current_block();
  const std::size_t active_idx = autopilot.current_block_index();
  const int blk_rem = static_cast<int>(std::ceil(autopilot.block_remaining_sec()));
  const int tot_rem =
      static_cast<int>(std::ceil(std::max(0.0, total_dur - autopilot.total_elapsed_sec())));
  const bool is_paused = (autopilot.state() == core::AutopilotState::Paused);

  begin_card("##autopilot_header_card", ImVec2(0.0f, 0.0f), 12.0f, 14.0f, true, true);

  // Row 1: Unified 30px center line for focus toggle, active stage, timers, and transport pills
  const float row_y = ImGui::GetCursorPosY();
  const float row_h = 30.0f * scale;
  const float pill_h = status_pill_height();
  if (sidebar_collapsed) {
    if (icon_button("##ap_expand_sb", IconId::SidebarToggle, "Show Sidebar", false, 30.0f,
                    ButtonTone::Ghost, "G#7", true)) {
      actions.toggle_sidebar = true;
    }
    ImGui::SameLine(0.0f, 10.0f * scale);
  }

  const std::string badge_str = std::format("Block {} of {}", active_idx + 1U, blocks.size());
  ImGui::SetCursorPosY(row_center_y(row_y, row_h, pill_h));
  status_pill(badge_str, StatusTone::Accent);
  ImGui::SameLine(0.0f, 10.0f * scale);

  {
    ScopedFont h_font(TypeStyle::Headline);
    ImGui::SetCursorPosY(row_center_y(row_y, row_h, ImGui::GetTextLineHeight()));
    std::string_view clean_title = blk.title;
    if (const std::size_t colon = clean_title.find(": "); colon != std::string_view::npos) {
      clean_title = clean_title.substr(colon + 2U);
    }
    ImGui::Text("%.*s", static_cast<int>(clean_title.size()), clean_title.data());
  }

  if (autopilot.is_block_overtime()) {
    ImGui::SameLine(0.0f, 10.0f * scale);
    ImGui::SetCursorPosY(row_center_y(row_y, row_h, pill_h));
    status_pill("Finishing bar\xE2\x80\xA6", StatusTone::Warning);
  } else if (is_paused) {
    ImGui::SameLine(0.0f, 10.0f * scale);
    ImGui::SetCursorPosY(row_center_y(row_y, row_h, pill_h));
    status_pill("Paused", StatusTone::Warning);
  }

  // Right-aligned timers + transport controls
  const std::string block_time = std::format("{:02d}:{:02d}", blk_rem / 60, blk_rem % 60);
  const std::string total_paren = std::format("({:02d}:{:02d} left)", tot_rem / 60, tot_rem % 60);

  float bt_w = 0.0f;
  float bt_h = 0.0f;
  {
    ScopedFont t_font(TypeStyle::Headline);
    const ImVec2 sz = ImGui::CalcTextSize(block_time.c_str());
    bt_w = sz.x;
    bt_h = sz.y;
  }
  float tp_w = 0.0f;
  float tp_h = 0.0f;
  {
    ScopedFont sub(TypeStyle::Caption);
    const ImVec2 sz = ImGui::CalcTextSize(total_paren.c_str());
    tp_w = sz.x;
    tp_h = sz.y;
  }
  const float controls_w =
      bt_w + 6.0f * scale + tp_w + 10.0f * scale + measure_icon_button(30.0f, "F7") + 6.0f * scale +
      measure_icon_button(30.0f, "G7") + 6.0f * scale + measure_icon_button(30.0f, "D7") +
      6.0f * scale +
      measure_pill_button("End##ap_end", ButtonTone::Destructive, IconId::None, 48.0f, true);
  const bool on_same_row = place_right_aligned_or_wrap(controls_w, 12.0f);
  const float ctrl_y = on_same_row ? row_y : ImGui::GetCursorPosY();

  {
    ScopedFont t_font(TypeStyle::Headline);
    ImGui::SetCursorPosY(row_center_y(ctrl_y, row_h, bt_h));
    ImGui::TextUnformatted(block_time.c_str());
  }
  ImGui::SameLine(0.0f, 6.0f * scale);
  {
    ScopedFont sub(TypeStyle::Caption);
    ImGui::SetCursorPosY(row_center_y(ctrl_y, row_h, tp_h));
    ImGui::TextColored(c.text_secondary, "%s", total_paren.c_str());
  }
  ImGui::SameLine(0.0f, 10.0f * scale);
  ImGui::SetCursorPosY(ctrl_y);

  if (icon_button("##ap_pause", is_paused ? IconId::Play : IconId::Pause,
                  is_paused ? "Resume Session" : "Pause Session", is_paused, 30.0f,
                  ButtonTone::Secondary, "F7", true)) {
    actions.toggle_pause = true;
  }
  ImGui::SameLine(0.0f, 6.0f * scale);
  ImGui::SetCursorPosY(ctrl_y);
  if (icon_button("##ap_repeat", IconId::Repeat, "Repeat Current Block", false, 30.0f,
                  ButtonTone::Secondary, "G7", true)) {
    actions.repeat_block = true;
  }
  ImGui::SameLine(0.0f, 6.0f * scale);
  ImGui::SetCursorPosY(ctrl_y);
  if (icon_button("##ap_skip", IconId::SkipForward, "Skip to Next Block", false, 30.0f,
                  ButtonTone::Secondary, "D7", true)) {
    actions.skip_block = true;
  }
  ImGui::SameLine(0.0f, 6.0f * scale);
  ImGui::SetCursorPosY(ctrl_y);
  if (pill_button("End##ap_end", ButtonTone::Destructive, IconId::None, 30.0f, 48.0f, true)) {
    actions.end_early = true;
  }
  ImGui::SetCursorPosY(std::max(ImGui::GetCursorPosY(), ctrl_y + row_h));

  // Row 2: 6-Segment proportional progress timeline
  ImGui::Spacing();
  const float bar_w = ImGui::GetContentRegionAvail().x;
  const float gap = 6.0f * scale;
  const float seg_h = 6.0f * scale;
  const float label_row_h = 16.0f * scale;
  const ImVec2 bar_pos = ImGui::GetCursorScreenPos();
  ImGui::Dummy(ImVec2(bar_w, seg_h + label_row_h + 2.0f * scale));

  ImDrawList* dl = ImGui::GetWindowDrawList();
  const float usable_w = std::max(100.0f, bar_w - gap * static_cast<float>(blocks.size() - 1U));
  float cur_x = bar_pos.x;

  const double block_dur = std::max(1.0, static_cast<double>(blk.duration_sec));
  const float active_frac =
      std::clamp(static_cast<float>(autopilot.block_elapsed_sec() / block_dur), 0.0f, 1.0f);

  ImFont* cap_font = font_for_style(TypeStyle::Caption);
  const float cap_px = draw_font_size(type_base_size(TypeStyle::Caption));

  for (std::size_t i = 0; i < blocks.size(); ++i) {
    const auto& b = blocks[i];
    const float seg_w =
        usable_w * static_cast<float>(static_cast<double>(b.duration_sec) / total_dur);
    const ImVec2 smin(cur_x, bar_pos.y);
    const ImVec2 smax(cur_x + seg_w, bar_pos.y + seg_h);

    dl->AddRectFilled(smin, smax, to_u32(c.control_bg), seg_h * 0.5f);
    if (i < active_idx) {
      dl->AddRectFilled(smin, smax, to_u32(c.success), seg_h * 0.5f);
    } else if (i == active_idx) {
      const float fw = std::max(seg_h, seg_w * active_frac);
      dl->AddRectFilled(smin, ImVec2(std::min(smax.x, smin.x + fw), smax.y), to_u32(c.accent),
                        seg_h * 0.5f);
    }

    if (cap_font != nullptr) {
      const char* name = short_block_name(b.stage);
      const float name_w = cap_font->CalcTextSizeA(cap_px, FLT_MAX, 0.0f, name).x;
      if (name_w + 4.0f * scale <= seg_w) {
        const ImU32 lbl_col = (i == active_idx) ? to_u32(c.accent_text)
                                                : ((i < active_idx) ? to_u32(c.success_text)
                                                                    : to_u32(c.text_tertiary));
        dl->AddText(cap_font, cap_px,
                    ImVec2(std::round(cur_x), std::round(bar_pos.y + seg_h + 3.0f * scale)),
                    lbl_col, name);
      }
    }

    cur_x += seg_w + gap;
  }

  end_card();
  return actions;
}

bool draw_autopilot_transition(const core::AutopilotSession& autopilot) {
  const auto& c = colors();
  const float scale = ImGui::GetStyle().FontScaleDpi;
  const ImVec2 avail = ImGui::GetContentRegionAvail();
  const float card_w = std::min(460.0f * scale, avail.x - 32.0f * scale);
  const float card_h = 270.0f * scale;

  ImGui::SetCursorPos(
      ImVec2(ImGui::GetCursorPosX() + std::max(0.0f, (avail.x - card_w) * 0.5f),
             ImGui::GetCursorPosY() + std::max(16.0f * scale, (avail.y - card_h) * 0.35f)));

  bool continue_now = false;
  begin_card("##ap_transition_card", ImVec2(card_w, card_h), 24.0f, 18.0f, false, true);

  const float inner_w = ImGui::GetContentRegionAvail().x;
  const float ring_r = 34.0f * scale;
  const ImVec2 ring_pos = ImGui::GetCursorScreenPos();
  const ImVec2 ring_center(ring_pos.x + inner_w * 0.5f, ring_pos.y + ring_r + 4.0f * scale);
  ImGui::Dummy(ImVec2(inner_w, ring_r * 2.0f + 12.0f * scale));

  const auto rem = static_cast<float>(autopilot.transition_remaining_sec());
  const float frac = std::clamp(rem / 3.0f, 0.0f, 1.0f);
  ImDrawList* dl = ImGui::GetWindowDrawList();
  progress_ring(dl, ring_center, ring_r, 5.5f * scale, frac, to_u32(c.control_bg),
                to_u32(c.success));
  draw_icon(dl, IconId::Check, ring_center, 24.0f * scale, to_u32(c.success), 2.2f);

  {
    ScopedFont title_f(TypeStyle::Title);
    const char* hdr = "Block Complete";
    const ImVec2 sz = ImGui::CalcTextSize(hdr);
    ImGui::SetCursorPosX(ImGui::GetCursorPosX() + (inner_w - sz.x) * 0.5f);
    ImGui::TextUnformatted(hdr);
  }

  ImGui::Spacing();
  if (const auto next_b = autopilot.next_block(); next_b.has_value()) {
    const std::string next_str =
        std::format("Up Next: {}  \xC2\xB7  starting in {:.1f}s", next_b->title, rem);
    ScopedFont body_f(TypeStyle::Body);
    const ImVec2 sz = ImGui::CalcTextSize(next_str.c_str());
    ImGui::SetCursorPosX(ImGui::GetCursorPosX() + std::max(0.0f, (inner_w - sz.x) * 0.5f));
    ImGui::TextColored(c.text_secondary, "%s", next_str.c_str());
  }

  ImGui::Dummy(ImVec2(0.0f, 14.0f * scale));
  const float btn_w = measure_pill_button("Continue Now##ap_cont", ButtonTone::Primary,
                                          IconId::Play, 180.0f, true, "C8");
  ImGui::SetCursorPosX(ImGui::GetCursorPosX() + std::max(0.0f, (inner_w - btn_w) * 0.5f));
  if (pill_button("Continue Now##ap_cont", ButtonTone::Primary, IconId::Play, 38.0f, 180.0f, true,
                  "C8")) {
    continue_now = true;
  }

  end_card();
  return continue_now;
}

AutopilotRecapActions draw_autopilot_recap(const core::SessionSummary& sum) {
  AutopilotRecapActions actions{};
  const auto& c = colors();
  const float scale = ImGui::GetStyle().FontScaleDpi;
  const ImVec2 avail = ImGui::GetContentRegionAvail();
  const float max_w = std::min(760.0f * scale, avail.x - 16.0f * scale);

  ImGui::SetCursorPosX(ImGui::GetCursorPosX() + std::max(0.0f, (avail.x - max_w) * 0.5f));
  ImGui::BeginGroup();

  begin_card("##ap_recap_hero", ImVec2(max_w, 0.0f), 26.0f, 18.0f, true, true);
  {
    const float inner_w = ImGui::GetContentRegionAvail().x;

    // Celebratory badge + Title
    const std::string badge_lbl =
        sum.ended_early ? std::string("Session Saved")
                        : std::format("{}-Min Guided Session Complete", sum.target_duration_min);
    status_pill(badge_lbl, StatusTone::Success, IconId::Check);
    ImGui::Spacing();
    {
      ScopedFont lt(TypeStyle::LargeTitle);
      ImGui::TextUnformatted(sum.ended_early ? "Great Practice Today" : "Daily Goal Complete");
    }
    {
      ScopedFont sub(TypeStyle::Body);
      ImGui::TextColored(c.text_secondary, "Practiced %d:%02d  \xC2\xB7  Weekly Key: %s",
                         sum.duration_sec / 60, sum.duration_sec % 60, sum.weekly_key_name.c_str());
    }

    hairline_separator(14.0f);

    // 2x3 Apple Fitness+ metric bento grid
    struct MetricTile {
      const char* kicker;
      std::string value;
      std::string sub;
      ImVec4 accent;
    };
    const std::array<MetricTile, 6> tiles{{
        {.kicker = "KEY WARM-UP",
         .value = std::format("{}", sum.warmup_runs),
         .sub = "completed runs",
         .accent = c.accent},
        {.kicker = "FLASHCARDS",
         .value = std::format("{:.0f}%", sum.flashcard_accuracy * 100.0),
         .sub = std::format("Avg {:.0f} ms", sum.flashcard_avg_rt_ms),
         .accent = c.indigo},
        {.kicker = "ETUDES",
         .value = std::format("{} bars", sum.etude_bars_read),
         .sub = std::format("{:.0f}% accuracy", sum.etude_accuracy * 100.0),
         .accent = c.success},
        {.kicker = "GUIDED LESSONS",
         .value = std::format("{}", sum.lesson_runs_completed),
         .sub = sum.lesson_revisions_completed > 0
                    ? std::format("{} revision(s) done", sum.lesson_revisions_completed)
                    : (sum.active_lesson_title.empty() ? std::string("curriculum runs")
                                                       : sum.active_lesson_title),
         .accent = c.accent},
        {.kicker = "RETENTION DECK",
         .value = std::format("{}", sum.srs_cards_reviewed),
         .sub = "cards reviewed",
         .accent = c.warning},
        {.kicker = "EAR TRAINER",
         .value = std::format("{}", sum.ear_melodies_solved),
         .sub = "melodies solved",
         .accent = c.success},
    }};

    if (ImGui::BeginTable("##recap_grid", 3, ImGuiTableFlags_SizingStretchSame)) {
      for (std::size_t i = 0; i < tiles.size(); ++i) {
        if (i % 3 == 0) {
          ImGui::TableNextRow();
        }
        ImGui::TableSetColumnIndex(static_cast<int>(i % 3));
        const std::string cid = std::format("##recap_tile_{}", i);
        begin_card(cid.c_str(), ImVec2(0.0f, 102.0f * scale), 14.0f, 12.0f, false, false);
        section_kicker(tiles[i].kicker);
        ImGui::Spacing();
        {
          ScopedFont vf(TypeStyle::Title);
          ImGui::TextColored(tiles[i].accent, "%s", tiles[i].value.c_str());
        }
        {
          ScopedFont sf(TypeStyle::Caption);
          ImGui::TextColored(c.text_secondary, "%s", tiles[i].sub.c_str());
        }
        end_card();
      }
      ImGui::EndTable();
    }

    ImGui::Dummy(ImVec2(0.0f, 14.0f * scale));
    if (pill_button("Done##recap_done", ButtonTone::Primary, IconId::Check, 40.0f, 160.0f, true,
                    "A0")) {
      actions.return_home = true;
    }
    ImGui::SameLine(0.0f, 12.0f * scale);
    if (pill_button("Practice Again##recap_again", ButtonTone::Secondary, IconId::Repeat, 40.0f,
                    160.0f, true, "B0")) {
      actions.start_another = true;
    }
    (void)inner_w;
  }
  end_card();

  ImGui::EndGroup();
  return actions;
}

} // namespace selfano::ui
