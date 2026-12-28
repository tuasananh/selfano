#include "ui/home_dashboard.hpp"

#include "core/daily_plan.hpp"
#include "core/foundations_engine.hpp"
#include "core/lesson_library.hpp"
#include "core/profile_store.hpp"

#include "ui/design_system.hpp"
#include "ui/icons.hpp"
#include "ui/widgets.hpp"

#include "imgui.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <format>
#include <span>
#include <string>
#include <string_view>

namespace selfano::ui {

namespace {

[[nodiscard]] float measure_weekly_rhythm_pill_width(const core::WeeklyRhythmSummary& r) {
  const float scale = ImGui::GetStyle().FontScaleDpi;
  const std::string lbl =
      std::format("{}/{} days this week", r.days_practiced_this_week, r.weekly_goal_days);
  const int dots = std::clamp(r.weekly_goal_days, 1, 7);
  const float dot_r = 3.6f * scale;
  const float dot_gap = 5.0f * scale;
  const float dots_w =
      static_cast<float>(dots) * (dot_r * 2.0f) + static_cast<float>(dots - 1) * dot_gap;
  const float pad_x = 12.0f * scale;
  float txt_w = 0.0f;
  {
    ScopedFont cf(TypeStyle::Caption);
    txt_w = ImGui::CalcTextSize(lbl.c_str()).x;
  }
  return pad_x * 2.0f + dots_w + 8.0f * scale + txt_w;
}

bool draw_weekly_rhythm_pill(const core::WeeklyRhythmSummary& r, int& weekly_goal_days) {
  const auto& c = colors();
  const float scale = ImGui::GetStyle().FontScaleDpi;
  const std::string lbl =
      std::format("{}/{} days this week", r.days_practiced_this_week, r.weekly_goal_days);
  const int dots = std::clamp(r.weekly_goal_days, 1, 7);
  const float dot_r = 3.6f * scale;
  const float dot_gap = 5.0f * scale;
  const float dots_w =
      static_cast<float>(dots) * (dot_r * 2.0f) + static_cast<float>(dots - 1) * dot_gap;
  const float pad_x = 12.0f * scale;
  const float pill_h = 30.0f * scale;
  const float pill_w = measure_weekly_rhythm_pill_width(r);
  const ImVec2 pos = ImGui::GetCursorScreenPos();

  const bool clicked = ImGui::InvisibleButton("##weekly_rhythm_btn", ImVec2(pill_w, pill_h));
  const bool hovered = ImGui::IsItemHovered();
  if (hovered) {
    ImGui::SetMouseCursor(ImGuiMouseCursor_Hand);
    ImGui::SetTooltip("Forgiving weekly rhythm (click to adjust weekly goal)");
  }

  ImDrawList* dl = ImGui::GetWindowDrawList();
  const bool goal_met = r.days_practiced_this_week >= r.weekly_goal_days;
  const ImU32 bg = to_u32(hovered ? c.control_hover_bg : c.card_elevated_bg);
  dl->AddRectFilled(pos, ImVec2(pos.x + pill_w, pos.y + pill_h), bg, pill_h * 0.5f);
  dl->AddRect(pos, ImVec2(pos.x + pill_w, pos.y + pill_h),
              to_u32(goal_met ? c.success : c.hairline_strong), pill_h * 0.5f, 0, 1.0f);

  float dx = pos.x + pad_x + dot_r;
  const float cy = pos.y + pill_h * 0.5f;
  for (int i = 0; i < dots; ++i) {
    const bool filled = i < r.days_practiced_this_week;
    if (filled) {
      dl->AddCircleFilled(ImVec2(dx, cy), dot_r, to_u32(goal_met ? c.success : c.accent), 12);
    } else {
      const ImU32 hollow_col =
          is_dark_theme() ? with_alpha(c.text_secondary, 0.55f) : to_u32(c.hairline_strong);
      dl->AddCircle(ImVec2(dx, cy), dot_r, hollow_col, 12, 1.4f * scale);
    }
    dx += dot_r * 2.0f + dot_gap;
  }

  {
    ScopedFont cf(TypeStyle::Caption);
    const ImVec2 tsz = ImGui::CalcTextSize(lbl.c_str());
    dl->AddText(ImVec2(pos.x + pad_x + dots_w + 8.0f * scale, cy - tsz.y * 0.5f),
                to_u32(goal_met ? c.success_text : c.text_secondary), lbl.c_str());
  }

  if (clicked) {
    ImGui::OpenPopup("##weekly_goal_pop");
  }

  bool changed = false;
  ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(14.0f * scale, 12.0f * scale));
  ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, ImVec2(8.0f * scale, 8.0f * scale));
  if (ImGui::BeginPopup("##weekly_goal_pop")) {
    section_kicker("WEEKLY PRACTICE GOAL");
    ImGui::Dummy(ImVec2(0.0f, 2.0f * scale));
    {
      ScopedFont sf(TypeStyle::Caption);
      ImGui::TextColored(c.text_secondary, "Choose how many days a week feels sustainable:");
    }
    ImGui::Dummy(ImVec2(0.0f, 6.0f * scale));
    for (int d = 2; d <= 7; ++d) {
      if (d > 2) {
        ImGui::SameLine(0.0f, 6.0f * scale);
      }
      const std::string dlbl = std::format("{}d##wg_{}", d, d);
      if (pill_button(dlbl.c_str(),
                      d == weekly_goal_days ? ButtonTone::Primary : ButtonTone::Secondary,
                      IconId::None, 28.0f, 34.0f, true)) {
        weekly_goal_days = d;
        changed = true;
        ImGui::CloseCurrentPopup();
      }
    }
    ImGui::EndPopup();
  }
  ImGui::PopStyleVar(2);
  return changed;
}

} // namespace

HomeDashboardActions
draw_home_dashboard(core::UserProfile& profile, std::int64_t today_epoch_day,
                    const core::LessonLibrary* lesson_library, std::array<bool, 4> completed_steps,
                    std::span<const core::FoundationLessonMeta> unit0_catalog) {
  HomeDashboardActions actions{};
  const auto& c = colors();
  const float scale = ImGui::GetStyle().FontScaleDpi;
  const float avail_w = ImGui::GetContentRegionAvail().x;
  const float max_w = std::min(840.0f * scale, std::max(80.0f, avail_w - 6.0f * scale));
  const float left_pad = std::max(0.0f, (avail_w - max_w) * 0.5f);

  const auto rhythm = core::compute_weekly_rhythm(profile.practice_history, today_epoch_day,
                                                  profile.preferences.weekly_goal_days);
  const core::LessonLibrary empty_lib{};
  const core::DailyPlan plan =
      core::build_daily_plan(profile, lesson_library != nullptr ? *lesson_library : empty_lib,
                             today_epoch_day, completed_steps, unit0_catalog);

  ImGui::SetCursorPosX(ImGui::GetCursorPosX() + left_pad);
  const float col_right = ImGui::GetCursorScreenPos().x + max_w;
  ImGui::BeginGroup();
  ImGui::PushItemWidth(max_w);

  // 1. Calm Header: Today + [15m | 30m | 45m] + Weekly Rhythm pill
  {
    const float hdr_y = ImGui::GetCursorPosY();
    const float title_h = [&] {
      ScopedFont lt(TypeStyle::LargeTitle);
      const float h = ImGui::GetTextLineHeight();
      ImGui::TextUnformatted("Today");
      return h;
    }();
    const float ctrl_h = 30.0f * scale;
    const float ctrl_y = hdr_y + std::max(0.0f, (title_h - ctrl_h) * 0.5f);

    static constexpr std::array<std::string_view, 3> kBudgets{"15m", "30m", "45m"};
    int budget_idx = (plan.budget_minutes == 15) ? 0 : (plan.budget_minutes == 45 ? 2 : 1);
    const float seg_w = measure_segmented_control(kBudgets, 162.0f);
    const float rhythm_w = measure_weekly_rhythm_pill_width(rhythm);

    if (ImGui::GetItemRectMax().x + 16.0f * scale + seg_w <= col_right) {
      ImGui::SameLine(0.0f, 16.0f * scale);
      ImGui::SetCursorPosY(ctrl_y);
    }
    if (segmented_control("##today_budget_seg", &budget_idx, kBudgets, 162.0f, 30.0f)) {
      profile.preferences.daily_budget_minutes =
          (budget_idx == 0) ? 15 : (budget_idx == 2 ? 45 : 30);
      actions.profile_dirty = true;
    }

    if (ImGui::GetItemRectMax().x + 12.0f * scale + rhythm_w <= col_right) {
      ImGui::SameLine(0.0f,
                      std::max(12.0f * scale, col_right - ImGui::GetItemRectMax().x - rhythm_w));
      ImGui::SetCursorPosY(ctrl_y);
    }
    if (draw_weekly_rhythm_pill(rhythm, profile.preferences.weekly_goal_days)) {
      actions.profile_dirty = true;
    }
    ensure_cursor_y(hdr_y + std::max(title_h, ctrl_h));
  }

  ImGui::Dummy(ImVec2(0.0f, 12.0f * scale));

  // Optional Fresh Start welcome banner (warm, elevated, zero guilt)
  if (core::is_fresh_start_return(profile, today_epoch_day)) {
    begin_card("##today_fresh_start", ImVec2(max_w, 0.0f), 14.0f, 12.0f, true, true, true);
    const float fs_y = ImGui::GetCursorPosY();
    const float fs_btn_h = 28.0f * scale;
    const float fs_btn_w = measure_pill_button("2-Min Quick Run##today_q2m", ButtonTone::SoftAccent,
                                               IconId::Play, 0.0f, true, "F7");
    const float card_right = content_right_x();

    ImGui::SetCursorPosY(row_center_y(fs_y, fs_btn_h, status_pill_height()));
    status_pill("Fresh Start", StatusTone::Accent, IconId::Sparkles, true);
    const float msg_x_end_max = card_right - fs_btn_w - 14.0f * scale;
    const char* msg = "Welcome back to the bench. Start gentle with a 2-minute run.";
    float msg_w = 0.0f;
    {
      ScopedFont sf(TypeStyle::Subheadline);
      msg_w = ImGui::CalcTextSize(msg).x;
    }
    const bool single_row = (previous_item_right_x() + 10.0f * scale + msg_w <= msg_x_end_max);
    if (single_row) {
      ImGui::SameLine(0.0f, 10.0f * scale);
      ScopedFont sf(TypeStyle::Subheadline);
      ImGui::SetCursorPosY(row_center_y(fs_y, fs_btn_h, ImGui::GetTextLineHeight()));
      ImGui::TextColored(c.text_secondary, "%s", msg);
      (void)place_right_aligned_or_wrap(fs_btn_w, 12.0f);
      ImGui::SetCursorPosY(fs_y);
    } else {
      vspace(4.0f);
      {
        ScopedFont sf(TypeStyle::Subheadline);
        text_wrapped_colored(c.text_secondary, msg);
      }
      vspace(6.0f);
    }
    if (pill_button("2-Min Quick Run##today_q2m", ButtonTone::SoftAccent, IconId::Play, 28.0f, 0.0f,
                    true, "F7")) {
      actions.quick_two_min_run = true;
    }
    end_card();
    vspace(10.0f);
  }

  // 2. Single Centered 4-Step Daily Plan Card
  begin_card("##today_plan_card", ImVec2(max_w, 0.0f), 22.0f, 16.0f, true, true);
  {
    int rem_mins = 0;
    int done_count = 0;
    for (const auto& st : plan.steps) {
      if (st.completed) {
        ++done_count;
      } else {
        rem_mins += st.estimated_minutes;
      }
    }

    const std::string kicker =
        plan.all_completed ? std::string("TODAY'S PLAN  \xC2\xB7  COMPLETE")
                           : std::format("TODAY'S PLAN  \xC2\xB7  ~{} MIN  \xC2\xB7  {} OF 4 DONE",
                                         std::max(1, rem_mins), done_count);
    section_kicker(kicker.c_str());

    if (!profile.practice_ritual.cue_text.empty()) {
      const std::string ritual_txt = std::format("Habit: {}", profile.practice_ritual.cue_text);
      const float card_right = ImGui::GetWindowPos().x + ImGui::GetWindowContentRegionMax().x;
      float rw = 0.0f;
      {
        ScopedFont cf(TypeStyle::Caption);
        rw = ImGui::CalcTextSize(ritual_txt.c_str()).x;
      }
      if (ImGui::GetItemRectMax().x + 12.0f * scale + rw <= card_right) {
        ImGui::SameLine(0.0f, std::max(8.0f * scale, card_right - ImGui::GetItemRectMax().x - rw));
        ScopedFont cf(TypeStyle::Caption);
        ImGui::TextColored(c.text_tertiary, "%s", ritual_txt.c_str());
      }
    }

    // Proportional 4-segment daily itinerary progress strip
    {
      vspace(4.0f);
      const float bar_w = ImGui::GetContentRegionAvail().x;
      const float bar_h = 5.0f * scale;
      const float seg_gap = 5.0f * scale;
      const ImVec2 bpos = ImGui::GetCursorScreenPos();
      ImGui::Dummy(ImVec2(bar_w, bar_h));
      ImDrawList* dl = ImGui::GetWindowDrawList();
      int total_m = 0;
      for (const auto& st : plan.steps) {
        total_m += std::max(1, st.estimated_minutes);
      }
      const float usable_w =
          std::max(40.0f, bar_w - seg_gap * static_cast<float>(plan.steps.size() - 1U));
      float sx = bpos.x;
      for (std::size_t i = 0; i < plan.steps.size(); ++i) {
        const auto& st = plan.steps[i];
        const bool is_next = (!plan.all_completed && i == plan.next_incomplete_index);
        const float sw = usable_w * (static_cast<float>(std::max(1, st.estimated_minutes)) /
                                     static_cast<float>(std::max(1, total_m)));
        const ImU32 scol =
            st.completed ? to_u32(c.success) : (is_next ? to_u32(c.accent) : to_u32(c.control_bg));
        dl->AddRectFilled(ImVec2(sx, bpos.y), ImVec2(sx + sw, bpos.y + bar_h), scol, bar_h * 0.5f);
        sx += sw + seg_gap;
      }
    }

    vspace(10.0f);

    const float card_right = ImGui::GetWindowPos().x + ImGui::GetWindowContentRegionMax().x;
    const float uniform_btn_w = std::max(
        {measure_pill_button("Start##m", ButtonTone::SoftAccent, IconId::None, 78.0f, true),
         measure_pill_button("Jump##m", ButtonTone::Secondary, IconId::None, 78.0f, true),
         measure_pill_button("Replay##m", ButtonTone::Secondary, IconId::None, 78.0f, true)});
    std::array<ImVec2, 4> circle_centers{};
    const float circle_d = 28.0f * scale;
    const float circle_r = circle_d * 0.5f;
    ImDrawList* dl = ImGui::GetWindowDrawList();
    for (std::size_t i = 0; i < plan.steps.size(); ++i) {
      const auto& st = plan.steps[i];
      const bool is_next = (!plan.all_completed && i == plan.next_incomplete_index);

      ImGui::PushID(static_cast<int>(i));
      const float step_row_y = ImGui::GetCursorPosY();
      const ImVec2 row_screen_start = ImGui::GetCursorScreenPos();

      // Reserve circle column; draw circle after measuring 2-line group so it is optically centered
      ImGui::Dummy(ImVec2(circle_d, circle_d));
      ImGui::SameLine(0.0f, 14.0f * scale);
      const float btn_w = uniform_btn_w;
      const float text_max_w = std::max(140.0f * scale, card_right - ImGui::GetCursorScreenPos().x -
                                                            btn_w - 16.0f * scale);

      ImGui::BeginGroup();
      ImGui::PushTextWrapPos(ImGui::GetCursorPosX() + text_max_w);
      {
        ScopedFont hf(TypeStyle::Headline);
        ImGui::TextColored(st.completed ? c.text_secondary : c.text_primary, "%s",
                           st.title.c_str());
      }
      {
        ScopedFont sf(TypeStyle::Subheadline);
        ImGui::TextColored(c.text_secondary, "%s  \xC2\xB7  ~%dm  \xC2\xB7  %s",
                           st.subtitle.c_str(), st.estimated_minutes, st.rationale.c_str());
      }
      ImGui::PopTextWrapPos();
      ImGui::EndGroup();
      const float group_h = ImGui::GetItemRectSize().y;
      const float btn_h = 28.0f * scale;
      const float row_h = std::max({group_h, btn_h, circle_d});

      // Draw vertically centered step circle (+ soft active halo for next step)
      const ImVec2 center(row_screen_start.x + circle_r, row_screen_start.y + row_h * 0.5f);
      circle_centers[i] = center;
      if (st.completed) {
        dl->AddCircleFilled(center, circle_r, to_u32(c.success), 24);
        draw_icon(dl, IconId::Check, center, 14.0f * scale, to_u32(c.text_on_accent), 2.0f);
      } else if (is_next) {
        dl->AddCircleFilled(center, circle_r + 3.5f * scale, with_alpha(c.accent, 0.16f), 28);
        dl->AddCircleFilled(center, circle_r, to_u32(c.accent), 24);
        ScopedFont hf(TypeStyle::Headline);
        const std::string num = std::to_string(i + 1U);
        const ImVec2 nsz = ImGui::CalcTextSize(num.c_str());
        dl->AddText(
            ImVec2(std::round(center.x - nsz.x * 0.5f), std::round(center.y - nsz.y * 0.5f)),
            to_u32(c.text_on_accent), num.c_str());
      } else {
        dl->AddCircleFilled(center, circle_r, to_u32(c.control_bg), 24);
        dl->AddCircle(center, circle_r, to_u32(c.hairline_strong), 24, 1.0f);
        ScopedFont hf(TypeStyle::Headline);
        const std::string num = std::to_string(i + 1U);
        const ImVec2 nsz = ImGui::CalcTextSize(num.c_str());
        dl->AddText(
            ImVec2(std::round(center.x - nsz.x * 0.5f), std::round(center.y - nsz.y * 0.5f)),
            to_u32(c.text_secondary), num.c_str());
      }

      if (ImGui::GetItemRectMax().x + 12.0f * scale + btn_w <= card_right) {
        ImGui::SameLine(0.0f,
                        std::max(8.0f * scale, card_right - ImGui::GetItemRectMax().x - btn_w));
        ImGui::SetCursorPosY(row_center_y(step_row_y, row_h, btn_h));
      }
      const std::string row_btn = st.completed ? std::format("Replay##tstep_{}", i)
                                               : (is_next ? std::format("Start##tstep_{}", i)
                                                          : std::format("Jump##tstep_{}", i));
      if (pill_button(row_btn.c_str(), is_next ? ButtonTone::SoftAccent : ButtonTone::Secondary,
                      IconId::None, 28.0f, btn_w / scale, true)) {
        actions.launch_today_step = i;
      }
      ensure_cursor_y(step_row_y + row_h);

      if (i + 1U < plan.steps.size()) {
        hairline_separator(9.0f);
      }
      ImGui::PopID();
    }

    // Draw subtle vertical timeline spine connecting step circles 1 -> 4
    for (std::size_t i = 0; i + 1U < plan.steps.size(); ++i) {
      const float y0 = circle_centers[i].y + circle_r + 4.0f * scale;
      const float y1 = circle_centers[i + 1U].y - circle_r - 4.0f * scale;
      if (y1 > y0 + 2.0f) {
        const ImU32 spine_col =
            plan.steps[i].completed ? with_alpha(c.success, 0.55f) : to_u32(c.hairline_strong);
        dl->AddLine(ImVec2(std::round(circle_centers[i].x), y0),
                    ImVec2(std::round(circle_centers[i].x), y1), spine_col, 1.5f * scale);
      }
    }

    vspace(14.0f);

    // Single Primary CTA
    if (plan.all_completed) {
      status_pill("Great session — all 4 steps complete!", StatusTone::Success, IconId::Check,
                  true);
      ImGui::Dummy(ImVec2(0.0f, 8.0f * scale));
      if (pill_button("Explore Course Roadmap##today_all_done_course", ButtonTone::Primary,
                      IconId::Layers, 38.0f, 0.0f, true, "C8")) {
        actions.open_course = true;
      }
    } else {
      const std::string primary_cta = (plan.next_incomplete_index == 0U)
                                          ? std::string("Start Today's Practice##today_start_cta")
                                          : std::format("Continue Step {} of 4##today_start_cta",
                                                        plan.next_incomplete_index + 1U);
      if (pill_button(primary_cta.c_str(), ButtonTone::Primary, IconId::Play, 40.0f, 0.0f, true,
                      "C8")) {
        actions.start_today_plan = true;
      }
    }
  }
  end_card();

  // 3. Quiet Footer Link to Studio -> My Pieces
  vspace(14.0f);
  const float foot_y = ImGui::GetCursorPosY();
  const float foot_h = 28.0f * scale;
  {
    ScopedFont sf(TypeStyle::Subheadline);
    ImGui::SetCursorPosY(row_center_y(foot_y, foot_h, ImGui::GetTextLineHeight()));
    ImGui::TextColored(c.text_secondary, "Want to play a song you like instead?");
  }
  const float open_mp_w =
      measure_pill_button("Open My Pieces##today_open_mp", ButtonTone::SoftAccent,
                          IconId::ChevronRight, 0.0f, true, "A7");
  if (same_line_or_wrap(open_mp_w, 6.0f)) {
    ImGui::SetCursorPosY(foot_y);
  }
  if (pill_button("Open My Pieces##today_open_mp", ButtonTone::SoftAccent, IconId::ChevronRight,
                  28.0f, 0.0f, true, "A7", true)) {
    actions.open_my_pieces = true;
  }

  ImGui::PopItemWidth();
  ImGui::EndGroup();
  return actions;
}

} // namespace selfano::ui
