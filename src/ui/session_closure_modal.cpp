#include "ui/session_closure_modal.hpp"

#include "core/lesson_engine.hpp"
#include "core/profile_store.hpp"

#include "ui/design_system.hpp"
#include "ui/icons.hpp"
#include "ui/widgets.hpp"

#include "imgui.h"

#include <algorithm>
#include <cstdint>
#include <cstring>
#include <format>
#include <optional>
#include <string>
#include <utility>
#include <vector>

namespace selfano::ui {

namespace {

[[nodiscard]] ImU32 mastery_tile_color(core::BarMasteryLevel level, const ThemeColors& c,
                                       float alpha_scale = 1.0f) noexcept {
  switch (level) {
  case core::BarMasteryLevel::Unplayed:
    return is_dark_theme() ? IM_COL32(255, 255, 255, static_cast<int>(36.0f * alpha_scale))
                           : with_alpha(c.control_bg, c.control_bg.w * alpha_scale);
  case core::BarMasteryLevel::WaitClean:
    return with_alpha(c.accent, 0.65f * alpha_scale);
  case core::BarMasteryLevel::SlowClean:
    return with_alpha(c.warning, 0.80f * alpha_scale);
  case core::BarMasteryLevel::FluentAtTempo:
    return with_alpha(c.success, 0.88f * alpha_scale);
  }
  return with_alpha(c.control_bg, c.control_bg.w * alpha_scale);
}

} // namespace

void SessionClosureModal::open(core::SessionGainsSummary gains, bool encore_already_done,
                               std::string encore_phrase_label) {
  open_ = true;
  encore_already_done_ = encore_already_done;
  encore_skipped_ = false;
  gains_ = std::move(gains);
  encore_phrase_label_ = std::move(encore_phrase_label);
  cached_sheet_h_ = 0.0f;
  bookmark_note_buf_.fill('\0');
  const std::string& src = gains_.suggested_next_bookmark.summary_label;
  const std::size_t n = std::min(src.size(), bookmark_note_buf_.size() - 1U);
  std::memcpy(bookmark_note_buf_.data(), src.data(), n);
  bookmark_note_buf_[n] = '\0';
}

SessionClosureActions SessionClosureModal::trigger_save_and_finish() {
  SessionClosureActions actions{};
  actions.save_and_finish = true;
  actions.confirmed_bookmark = gains_.suggested_next_bookmark;
  actions.confirmed_bookmark.summary_label = std::string(bookmark_note_buf_.data());
  open_ = false;
  return actions;
}

SessionClosureActions SessionClosureModal::trigger_one_more_loop() {
  SessionClosureActions actions{};
  actions.one_more_loop = true;
  open_ = false;
  return actions;
}

std::optional<SessionClosureActions> SessionClosureModal::trigger_play_encore() {
  if (!gains_.encore_phrase_index.has_value() || encore_already_done_ || encore_skipped_) {
    return std::nullopt;
  }
  SessionClosureActions actions{};
  actions.play_encore_phrase = gains_.encore_phrase_index;
  open_ = false;
  return actions;
}

bool SessionClosureModal::trigger_skip_encore() noexcept {
  if (!gains_.encore_phrase_index.has_value() || encore_already_done_ || encore_skipped_) {
    return false;
  }
  encore_skipped_ = true;
  return true;
}

SessionClosureActions SessionClosureModal::draw() {
  SessionClosureActions actions{};
  if (!open_) {
    return actions;
  }

  const float scale = ImGui::GetStyle().FontScaleDpi;
  const auto& c = colors();
  const bool show_encore =
      gains_.encore_phrase_index.has_value() && !encore_already_done_ && !encore_skipped_;
  if (show_encore != cached_encore_visible_) {
    cached_sheet_h_ = 0.0f;
    cached_encore_visible_ = show_encore;
  }
  const float fallback_h = 330.0f + (show_encore ? 116.0f : 0.0f) +
                           (!gains_.musicality_highlight.empty() ? 36.0f : 0.0f) +
                           (!gains_.bars_after.empty() ? 76.0f : 0.0f);
  const float target_h = (cached_sheet_h_ > 0.0f) ? cached_sheet_h_ : fallback_h;
  if (!begin_modal_sheet("##closure_dim_bg", "##session_closure_modal", open_, 560.0f, target_h)) {
    return actions;
  }
  {
    const float content_top_y = ImGui::GetCursorPosY();
    // Header
    {
      ScopedFont tf(TypeStyle::Title);
      ImGui::TextUnformatted("Session Complete");
    }
    {
      ScopedFont sf(TypeStyle::Subheadline);
      const std::string mins_txt = gains_.focused_minutes >= 1
                                       ? std::format("{} min focused", gains_.focused_minutes)
                                       : std::string("Quick practice pass");
      text_wrapped_colored(c.text_secondary,
                           std::format("{}  \xC2\xB7  {}",
                                       gains_.lesson_title.empty() ? std::string("Practice Session")
                                                                   : gains_.lesson_title,
                                       mins_txt));
    }

    vspace(8.0f);

    // 1. Optional 30-second Musical Encore Banner (zero guilt if skipped)
    if (show_encore) {
      begin_card("##closure_encore", {}, 12.0f, 12.0f, true, false, true);
      section_kicker("OPTIONAL 30-SECOND ENCORE");
      {
        ScopedFont bf(TypeStyle::Body);
        const std::string ph_txt = encore_phrase_label_.empty()
                                       ? std::format("Phrase {}", *gains_.encore_phrase_index + 1U)
                                       : encore_phrase_label_;
        ImGui::TextWrapped("Finish on a clean note: play %s once cleanly to lock it in.",
                           ph_txt.c_str());
      }
      vspace(4.0f);
      if (pill_button("Play Encore##cl_encore_play", ButtonTone::SoftAccent, IconId::Play, 28.0f,
                      0.0f, true, "E7")) {
        actions.play_encore_phrase = gains_.encore_phrase_index;
        open_ = false;
      }
      ImGui::SameLine(0.0f, 8.0f * scale);
      if (pill_button("Skip##cl_encore_skip", ButtonTone::Ghost, IconId::None, 28.0f, 0.0f, true,
                      "D7")) {
        encore_skipped_ = true;
      }
      end_card();
      vspace(8.0f);
    }

    // 2. Honest Musical Gains Deltas
    section_kicker("MUSICAL GAINS");
    const float avail_w = ImGui::GetContentRegionAvail().x;
    const float gap = 8.0f * scale;
    const float stat_w = (avail_w - gap * 2.0f) / 3.0f;

    auto draw_gain_tile = [&](const char* id, const char* kicker, const std::string& val,
                              bool positive) {
      begin_card(id, ImVec2(stat_w, 0.0f), 11.0f, 10.0f, true, false);
      {
        ScopedFont cf(TypeStyle::Caption);
        ImGui::TextColored(c.text_tertiary, "%s", kicker);
      }
      vspace(1.0f);
      {
        ScopedFont hf(TypeStyle::Title);
        ImGui::TextColored(positive ? c.success_text : c.text_primary, "%s", val.c_str());
      }
      end_card();
    };

    const std::string focus_val =
        gains_.focused_minutes >= 1 ? std::format("{} min", gains_.focused_minutes) : "< 1 min";
    const std::string bars_val = gains_.bars_upgraded > 0
                                     ? std::format("+{} {}", gains_.bars_upgraded,
                                                   gains_.bars_upgraded == 1 ? "bar" : "bars")
                                     : std::string("Solid review");
    const std::string bpm_val = (gains_.bpm_delta >= 1.0)
                                    ? std::format("+{:.0f} BPM", gains_.bpm_delta)
                                    : std::string("Steady pace");

    draw_gain_tile("##cl_stat_time", "FOCUSED PLAY", focus_val, false);
    ImGui::SameLine(0.0f, gap);
    draw_gain_tile("##cl_stat_bars", "BARS UPGRADED", bars_val, gains_.bars_upgraded > 0);
    ImGui::SameLine(0.0f, gap);
    draw_gain_tile("##cl_stat_bpm", "CLEAN TEMPO", bpm_val, gains_.bpm_delta >= 1.0);

    if (!gains_.musicality_highlight.empty()) {
      vspace(4.0f);
      status_pill(gains_.musicality_highlight, StatusTone::Success, IconId::Sparkles, true);
    }

    // 3. Before / After Mini Bar Mastery Heatmap Strip
    if (!gains_.bars_after.empty()) {
      vspace(8.0f);
      const float hdr_y = ImGui::GetCursorPosY();
      section_kicker("BAR MASTERY CHANGE (BEFORE \xE2\x86\x92 AFTER)");
      // Quiet right-aligned color-coded legend: Wait · Slow · Fluent
      {
        ScopedFont cf(TypeStyle::Caption);
        const float r = 3.5f * scale;
        const float sw_w = r * 2.0f + 4.0f * scale;
        const float leg_w = (sw_w + ImGui::CalcTextSize("Wait").x) + 10.0f * scale +
                            (sw_w + ImGui::CalcTextSize("Slow").x) + 10.0f * scale +
                            (sw_w + ImGui::CalcTextSize("Fluent").x);
        if (place_right_aligned_or_wrap(leg_w, 8.0f)) {
          ImGui::SetCursorPosY(hdr_y);
          ImDrawList* dl = ImGui::GetWindowDrawList();
          auto draw_swatch = [&](const char* lbl, ImVec4 col) {
            const ImVec2 p = ImGui::GetCursorScreenPos();
            const float cy = p.y + ImGui::GetTextLineHeight() * 0.5f;
            dl->AddRectFilled(ImVec2(p.x, cy - r), ImVec2(p.x + r * 2.0f, cy + r), to_u32(col),
                              2.0f * scale);
            ImGui::Dummy(ImVec2(sw_w, 1.0f));
            ImGui::SameLine(0.0f, 0.0f);
            ImGui::SetCursorPosY(hdr_y);
            ImGui::TextColored(c.text_tertiary, "%s", lbl);
          };
          draw_swatch("Wait", c.accent);
          ImGui::SameLine(0.0f, 10.0f * scale);
          ImGui::SetCursorPosY(hdr_y);
          draw_swatch("Slow", c.warning);
          ImGui::SameLine(0.0f, 10.0f * scale);
          ImGui::SetCursorPosY(hdr_y);
          draw_swatch("Fluent", c.success);
        }
      }

      const std::size_t n = gains_.bars_after.size();
      float lbl_w = 48.0f * scale;
      {
        ScopedFont cf(TypeStyle::Caption);
        lbl_w = std::max(ImGui::CalcTextSize("Before").x, ImGui::CalcTextSize("After").x) +
                10.0f * scale;
      }
      const float strip_w = std::max(140.0f * scale, avail_w - lbl_w);
      const float row_h = 10.0f * scale;
      const float tile_gap = (n <= 40U) ? (2.5f * scale) : 1.0f;
      const float tile_w = std::max(
          2.0f, (strip_w - tile_gap * static_cast<float>(std::max<std::size_t>(1U, n) - 1U)) /
                    static_cast<float>(n));

      auto draw_mini_row = [&](const char* row_lbl,
                               const std::vector<core::BarMasteryLevel>& levels,
                               bool highlight_upgrades) {
        const ImVec2 p0 = ImGui::GetCursorScreenPos();
        {
          ScopedFont cf(TypeStyle::Caption);
          ImGui::TextColored(c.text_tertiary, "%s", row_lbl);
        }
        ImDrawList* dl = ImGui::GetWindowDrawList();
        const float x_start = p0.x + lbl_w;
        const float y_start = p0.y + 2.0f * scale;
        for (std::size_t i = 0; i < n; ++i) {
          const float x0 = x_start + static_cast<float>(i) * (tile_w + tile_gap);
          const float x1 = std::min(x_start + strip_w, x0 + tile_w);
          const auto lvl = (i < levels.size()) ? levels[i] : core::BarMasteryLevel::Unplayed;
          const bool upgraded =
              highlight_upgrades && i < gains_.bars_before.size() &&
              static_cast<std::uint8_t>(lvl) > static_cast<std::uint8_t>(gains_.bars_before[i]);
          dl->AddRectFilled(ImVec2(x0, y_start), ImVec2(x1, y_start + row_h),
                            mastery_tile_color(lvl, c, upgraded ? 1.0f : 0.85f), 2.5f * scale);
          if (upgraded) {
            dl->AddRect(ImVec2(x0, y_start), ImVec2(x1, y_start + row_h), to_u32(c.success),
                        2.5f * scale, 0, 1.5f * scale);
          }
        }
      };

      draw_mini_row("Before", gains_.bars_before, false);
      draw_mini_row("After", gains_.bars_after, true);
    }

    // 4. Tomorrow's First Bar (Editable Zeigarnik Bookmark)
    vspace(8.0f);
    section_kicker("TOMORROW'S FIRST BAR");
    ImGui::SetNextItemWidth(avail_w);
    ImGui::PushStyleColor(ImGuiCol_FrameBg, c.card_nested_bg);
    ImGui::PushStyleColor(ImGuiCol_Border, c.hairline_strong);
    ImGui::PushStyleVar(ImGuiStyleVar_FrameBorderSize, 1.0f);
    ImGui::InputText("##cl_next_bm", bookmark_note_buf_.data(), bookmark_note_buf_.size());
    const bool input_active = ImGui::IsItemActive();
    ImGui::PopStyleVar();
    ImGui::PopStyleColor(2);

    vspace(10.0f);
    const bool enter_finish = !input_active && (ImGui::IsKeyPressed(ImGuiKey_Enter) ||
                                                ImGui::IsKeyPressed(ImGuiKey_KeypadEnter));
    const bool esc_dismiss = !input_active && ImGui::IsKeyPressed(ImGuiKey_Escape);
    const bool key_loop = !input_active && ImGui::IsKeyPressed(ImGuiKey_R);

    if (esc_dismiss) {
      open_ = false;
    }

    if (pill_button("Save & Finish##cl_finish", ButtonTone::Primary, IconId::Check, 36.0f, 0.0f,
                    true, "C8") ||
        enter_finish) {
      actions.save_and_finish = true;
      actions.confirmed_bookmark = gains_.suggested_next_bookmark;
      actions.confirmed_bookmark.summary_label = std::string(bookmark_note_buf_.data());
      open_ = false;
    }
    ImGui::SameLine(0.0f, 10.0f * scale);
    if (pill_button("One More Loop##cl_more", ButtonTone::Secondary, IconId::Repeat, 36.0f, 0.0f,
                    true, "G7") ||
        key_loop) {
      actions.one_more_loop = true;
      open_ = false;
    }

    const float content_h = (ImGui::GetCursorPosY() - content_top_y) / scale;
    cached_sheet_h_ = std::clamp(content_h + 44.0f, 320.0f, 740.0f);
  }
  end_modal_sheet(open_);
  return actions;
}

} // namespace selfano::ui
