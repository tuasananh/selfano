#include "ui/piano_remote_overlay.hpp"

#include "core/autopilot.hpp"
#include "core/piano_remote.hpp"

#include "ui/design_system.hpp"
#include "ui/icons.hpp"
#include "ui/widgets.hpp"

#include "imgui.h"

#include <algorithm>
#include <cmath>
#include <optional>

namespace selfano::ui {

bool draw_piano_remote_overlay(bool& is_open, bool& piano_remote_enabled,
                               bool& show_piano_remote_hints,
                               std::optional<core::AutopilotStage> active_stage,
                               bool shift_guard_active) {
  if (!begin_modal_sheet("##pr_dim_backdrop", "##piano_remote_overlay_win", is_open, 780.0f,
                         760.0f)) {
    return false;
  }

  bool pref_changed = false;
  const auto& c = colors();
  const float scale = ImGui::GetStyle().FontScaleDpi;
  {
    const float row_y = ImGui::GetCursorPosY();
    const float hdr_h = 30.0f * scale;
    // Header
    {
      ScopedFont tf(TypeStyle::Title);
      const float th = ImGui::GetTextLineHeight();
      ImGui::SetCursorPosY(row_y + std::max(0.0f, (hdr_h - th) * 0.5f));
      ImGui::TextUnformatted("Hands-Free Piano Remote");
    }
    ImGui::SameLine(0.0f, 12.0f * scale);
    ImGui::SetCursorPosY(row_y + std::max(0.0f, (hdr_h - status_pill_height()) * 0.5f));
    status_pill(piano_remote_enabled ? "Active" : "Paused",
                piano_remote_enabled ? StatusTone::Success : StatusTone::Neutral, IconId::None,
                true);

    const float close_w = measure_pill_button("Done##pr_close", ButtonTone::Primary, IconId::Check,
                                              76.0f, true, "A#0");
    if (place_right_aligned_or_wrap(close_w, 12.0f)) {
      ImGui::SetCursorPosY(row_y);
    }
    if (pill_button("Done##pr_close", ButtonTone::Primary, IconId::Check, 30.0f, 76.0f, true,
                    "A#0")) {
      is_open = false;
    }

    ImGui::Spacing();
    {
      ScopedFont sub(TypeStyle::Subheadline);
      text_wrapped_colored(c.text_secondary,
                           "Control Selfano directly from the outer keys of your 88-key piano. "
                           "Press A#0 anytime to toggle this guide.");
    }
    ImGui::Spacing();
    if (settings_toggle_row("Enable Piano Remote (auto-paused in MIDI Monitor)", "##pr_en_sw",
                            &piano_remote_enabled)) {
      pref_changed = true;
    }
    if (settings_toggle_row("Show key badges on buttons (C8, A7, G#7)", "##pr_hints_sw",
                            &show_piano_remote_hints)) {
      pref_changed = true;
    }

    if (shift_guard_active) {
      ImGui::Spacing();
      status_pill("Shift Guard Active: Hold A0 + key to trigger (Soft Pedal stays expressive)",
                  StatusTone::Warning, IconId::Sparkles);
    }
    (void)active_stage;

    hairline_separator(6.0f);

    // 88-Key Spatial Zone Silhouette (highlights A0-B0 Nav in Cobalt and C7-C8 Practice in Amber)
    {
      const float kw = ImGui::GetContentRegionAvail().x;
      const float kh = 28.0f * scale;
      const ImVec2 p0 = ImGui::GetCursorScreenPos();
      ImGui::Dummy(ImVec2(kw, kh));
      ImDrawList* dl = ImGui::GetWindowDrawList();
      const float r = 6.0f * scale;
      dl->AddRectFilled(p0, ImVec2(p0.x + kw, p0.y + kh), to_u32(c.card_nested_bg), r);
      dl->AddRect(p0, ImVec2(p0.x + kw, p0.y + kh), to_u32(c.hairline), r, 0, 1.0f);

      constexpr int kWhiteKeys = 52;
      const float pad_x = 6.0f * scale;
      const float pad_y = 4.0f * scale;
      const float inner_w = kw - pad_x * 2.0f;
      const float inner_h = kh - pad_y * 2.0f;
      const float ww = inner_w / static_cast<float>(kWhiteKeys);
      const float x0 = p0.x + pad_x;
      const float y0 = p0.y + pad_y;
      const ImU32 ivory =
          is_dark_theme() ? IM_COL32(215, 214, 208, 175) : IM_COL32(255, 255, 255, 240);
      const ImU32 seam = is_dark_theme() ? IM_COL32(30, 30, 36, 170) : IM_COL32(190, 188, 180, 170);
      const ImU32 nav_col = with_alpha(c.accent, 0.85f);
      const ImU32 act_col = with_alpha(c.warning, 0.88f);
      for (int i = 0; i < kWhiteKeys; ++i) {
        const float kx0 = x0 + static_cast<float>(i) * ww;
        const float kx1 = kx0 + ww - 0.6f;
        const bool is_left_zone = (i < 2);                // A0, B0
        const bool is_right_zone = (i >= kWhiteKeys - 8); // C7..C8
        const ImU32 fill = is_left_zone ? nav_col : (is_right_zone ? act_col : ivory);
        dl->AddRectFilled(ImVec2(kx0, y0), ImVec2(kx1, y0 + inner_h), fill, 1.5f);
        dl->AddLine(ImVec2(kx1, y0), ImVec2(kx1, y0 + inner_h), seam, 0.7f);
      }
      // Subtle black key ticks across the 88-key strip
      int w_idx = 0;
      for (int m = 21; m <= 108; ++m) {
        const int pc = m % 12;
        const bool bk = (pc == 1 || pc == 3 || pc == 6 || pc == 8 || pc == 10);
        if (!bk) {
          ++w_idx;
        } else {
          const float sx = x0 + static_cast<float>(w_idx) * ww;
          const float bw = ww * 0.62f;
          const bool in_left = (m <= 23);
          const bool in_right = (m >= 96);
          const ImU32 bcol = in_left
                                 ? to_u32(c.accent_active)
                                 : (in_right ? to_u32(c.warning_text) : IM_COL32(34, 34, 40, 235));
          dl->AddRectFilled(ImVec2(sx - bw * 0.5f, y0),
                            ImVec2(sx + bw * 0.5f, y0 + inner_h * 0.58f), bcol, 1.0f);
        }
      }
    }
    vspace(6.0f);

    // 2-Column Binding Table: Left Zone (A0-B0) + Pedals | Right Octave (C7-C8)
    auto draw_binding_row = [&](const core::PianoRemoteBinding& b) {
      const ImU32 black_bg =
          is_dark_theme() ? IM_COL32(20, 21, 26, 255) : IM_COL32(32, 34, 42, 255);
      const ImU32 black_fg = IM_COL32(245, 245, 247, 255);
      const ImU32 white_bg = is_dark_theme() ? IM_COL32(226, 228, 234, 255) : to_u32(c.control_bg);
      const ImU32 white_fg = is_dark_theme() ? IM_COL32(24, 24, 28, 255) : to_u32(c.text_primary);
      const ImU32 badge_bg = b.is_black_key ? black_bg : white_bg;
      const ImU32 badge_fg = b.is_black_key ? black_fg : white_fg;
      const float kw = 44.0f * scale;
      const float kh = 22.0f * scale;
      const ImVec2 pos = ImGui::GetCursorScreenPos();
      ImGui::Dummy(ImVec2(kw, kh));
      ImDrawList* dl = ImGui::GetWindowDrawList();
      dl->AddRectFilled(pos, ImVec2(pos.x + kw, pos.y + kh), badge_bg, 6.0f * scale);
      dl->AddRect(pos, ImVec2(pos.x + kw, pos.y + kh), to_u32(c.hairline_strong), 6.0f * scale, 0,
                  1.0f);
      {
        ScopedFont cap(TypeStyle::Caption);
        const ImVec2 sz =
            ImGui::CalcTextSize(b.key_name.data(), b.key_name.data() + b.key_name.size());
        dl->AddText(
            ImVec2(std::round(pos.x + (kw - sz.x) * 0.5f), std::round(pos.y + (kh - sz.y) * 0.5f)),
            badge_fg, b.key_name.data(), b.key_name.data() + b.key_name.size());
      }
      ImGui::SameLine(0.0f, 10.0f * scale);
      const float wrap_x = ImGui::GetCursorPosX() +
                           std::max(80.0f * scale, ImGui::GetContentRegionAvail().x - 4.0f * scale);
      ImGui::BeginGroup();
      ImGui::PushTextWrapPos(wrap_x);
      {
        ScopedFont hf(TypeStyle::Subheadline);
        ImGui::TextWrapped("%.*s", static_cast<int>(b.title.size()), b.title.data());
      }
      {
        ScopedFont cf(TypeStyle::Caption);
        text_wrapped_colored(c.text_secondary, b.detail);
      }
      ImGui::PopTextWrapPos();
      ImGui::EndGroup();
      vspace(3.0f);
    };

    ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, ImVec2(8.0f * scale, 4.0f * scale));
    if (ImGui::BeginChild("##pr_scroll_body", ImVec2(0.0f, 0.0f))) {
      if (ImGui::BeginTable("##pr_cols", 2, ImGuiTableFlags_SizingStretchSame)) {
        ImGui::TableNextRow();
        ImGui::TableSetColumnIndex(0);
        section_kicker("LEFT ZONE (A0 \xE2\x80\x93 B0)  \xC2\xB7  NAVIGATION");
        vspace(2.0f);
        for (const auto& b : core::kPianoRemoteBindings) {
          if (b.midi_note <= 23U) {
            draw_binding_row(b);
          }
        }
        vspace(8.0f);
        section_kicker("TOP BLACK KEYS (C#7 \xE2\x80\x93 A#7)");
        vspace(2.0f);
        for (const auto& b : core::kPianoRemoteBindings) {
          if (b.midi_note >= 96U && b.is_black_key) {
            draw_binding_row(b);
          }
        }
        vspace(6.0f);
        section_kicker("SOFT PEDAL (CC 67)");
        vspace(2.0f);
        {
          ScopedFont cf(TypeStyle::Caption);
          text_wrapped_colored(
              c.text_secondary,
              "Stays 100% expressive (una corda) while playing. Double-tap Soft Pedal while "
              "stopped or paused to replay the current passage.");
        }

        ImGui::TableSetColumnIndex(1);
        section_kicker("TOP WHITE KEYS (C7 \xE2\x80\x93 C8)  \xC2\xB7  PRACTICE ACTIONS");
        vspace(2.0f);
        for (const auto& b : core::kPianoRemoteBindings) {
          if (b.midi_note >= 96U && !b.is_black_key) {
            draw_binding_row(b);
          }
        }
        ImGui::EndTable();
      }
      // Subtle bottom scroll-fade hint if viewport forces scrolling
      if (ImGui::GetScrollY() < ImGui::GetScrollMaxY() - 1.0f) {
        const ImVec2 wpos = ImGui::GetWindowPos();
        const ImVec2 wsz = ImGui::GetWindowSize();
        const float fade_h = 22.0f * scale;
        ImGui::GetWindowDrawList()->AddRectFilledMultiColor(
            ImVec2(wpos.x, wpos.y + wsz.y - fade_h), ImVec2(wpos.x + wsz.x, wpos.y + wsz.y),
            with_alpha(c.card_elevated_bg, 0.0f), with_alpha(c.card_elevated_bg, 0.0f),
            to_u32(c.card_elevated_bg), to_u32(c.card_elevated_bg));
      }
    }
    ImGui::EndChild();
    ImGui::PopStyleVar();
  }
  end_modal_sheet(is_open);

  return pref_changed;
}

} // namespace selfano::ui
