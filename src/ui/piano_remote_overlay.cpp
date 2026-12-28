#include "ui/piano_remote_overlay.hpp"

#include "core/autopilot.hpp"
#include "core/piano_remote.hpp"

#include "ui/design_system.hpp"
#include "ui/icons.hpp"
#include "ui/widgets.hpp"

#include "imgui.h"

#include <algorithm>
#include <optional>

namespace selfano::ui {

bool draw_piano_remote_overlay(bool& is_open, bool& piano_remote_enabled,
                               bool& show_piano_remote_hints,
                               std::optional<core::AutopilotStage> active_stage,
                               bool shift_guard_active) {
  if (!begin_modal_sheet("##pr_dim_backdrop", "##piano_remote_overlay_win", is_open, 760.0f,
                         650.0f)) {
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

    hairline_separator(8.0f);

    // 2-Column Binding Table: Left Zone (A0-B0) + Pedals | Right Octave (C7-C8)
    auto draw_binding_row = [&](const core::PianoRemoteBinding& b) {
      const ImU32 black_bg =
          is_dark_theme() ? IM_COL32(20, 21, 26, 255) : IM_COL32(32, 34, 42, 255);
      const ImU32 black_fg = IM_COL32(245, 245, 247, 255);
      const ImU32 white_bg = is_dark_theme() ? IM_COL32(226, 228, 234, 255) : to_u32(c.control_bg);
      const ImU32 white_fg = is_dark_theme() ? IM_COL32(24, 24, 28, 255) : to_u32(c.text_primary);
      const ImU32 badge_bg = b.is_black_key ? black_bg : white_bg;
      const ImU32 badge_fg = b.is_black_key ? black_fg : white_fg;
      const float kw = 46.0f * scale;
      const float kh = 24.0f * scale;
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
        dl->AddText(ImVec2(pos.x + (kw - sz.x) * 0.5f, pos.y + (kh - sz.y) * 0.5f), badge_fg,
                    b.key_name.data(), b.key_name.data() + b.key_name.size());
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
      ImGui::Dummy(ImVec2(0.0f, 2.0f * scale));
    };

    if (ImGui::BeginChild("##pr_scroll_body", ImVec2(0.0f, 0.0f))) {
      if (ImGui::BeginTable("##pr_cols", 2, ImGuiTableFlags_SizingStretchSame)) {
        ImGui::TableNextRow();
        ImGui::TableSetColumnIndex(0);
        section_kicker("LEFT ZONE (A0 \xE2\x80\x93 B0)  \xC2\xB7  NAVIGATION");
        ImGui::Spacing();
        for (const auto& b : core::kPianoRemoteBindings) {
          if (b.midi_note <= 23U) {
            draw_binding_row(b);
          }
        }
        ImGui::Dummy(ImVec2(0.0f, 8.0f * scale));
        section_kicker("TOP BLACK KEYS (C#7 \xE2\x80\x93 A#7)");
        ImGui::Spacing();
        for (const auto& b : core::kPianoRemoteBindings) {
          if (b.midi_note >= 96U && b.is_black_key) {
            draw_binding_row(b);
          }
        }
        ImGui::Dummy(ImVec2(0.0f, 6.0f * scale));
        section_kicker("SOFT PEDAL (CC 67)");
        ImGui::Spacing();
        {
          ScopedFont cf(TypeStyle::Caption);
          text_wrapped_colored(
              c.text_secondary,
              "Stays 100% expressive (una corda) while playing. Double-tap Soft Pedal while "
              "stopped or paused to replay the current passage.");
        }

        ImGui::TableSetColumnIndex(1);
        section_kicker("TOP WHITE KEYS (C7 \xE2\x80\x93 C8)  \xC2\xB7  PRACTICE ACTIONS");
        ImGui::Spacing();
        for (const auto& b : core::kPianoRemoteBindings) {
          if (b.midi_note >= 96U && !b.is_black_key) {
            draw_binding_row(b);
          }
        }
        ImGui::EndTable();
      }
    }
    ImGui::EndChild();
  }
  end_modal_sheet(is_open);

  return pref_changed;
}

} // namespace selfano::ui
