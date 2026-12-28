#include "ui/virtual_piano.hpp"

#include "midi/midi_event.hpp"

#include "ui/design_system.hpp"

#include "imgui.h"

#include <algorithm>
#include <cfloat>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <format>
#include <optional>
#include <string>
#include <vector>

namespace selfano::ui {

namespace {

constexpr bool is_black_key(int midi_note) noexcept {
  const int pc = midi_note % 12;
  return pc == 1 || pc == 3 || pc == 6 || pc == 8 || pc == 10;
}

struct KeyRect {
  std::uint8_t midi{0};
  ImVec2 min;
  ImVec2 max;
};

} // namespace

void VirtualPiano::release_mouse_key(double now_ms, std::vector<midi::MidiNoteEvent>& out_events) {
  if (mouse_held_note_.has_value()) {
    out_events.push_back(midi::MidiNoteEvent{
        .note = *mouse_held_note_,
        .velocity = 0,
        .is_note_on = false,
        .is_soft_pedal = false,
        .from_hardware = false,
        .timestamp_ms = now_ms,
    });
    mouse_held_note_.reset();
  }
}

void VirtualPiano::draw(const char* id, VirtualPianoMode mode,
                        const VirtualPianoHighlights& highlights, double now_ms,
                        std::vector<midi::MidiNoteEvent>& out_events, float height) {
  const auto& c = colors();
  const float scale = ImGui::GetStyle().FontScaleDpi;
  const float avail_w = std::max(80.0f, ImGui::GetContentRegionAvail().x);
  const bool use_88 = (mode == VirtualPianoMode::Full88) ||
                      (mode == VirtualPianoMode::Auto && avail_w >= kAutoFull88MinWidth * scale);
  last_was_88_keys_ = use_88;

  const int min_midi = use_88 ? 21 : 36;  // A0 or C2
  const int max_midi = use_88 ? 108 : 84; // C8 or C6

  int white_count = 0;
  for (int m = min_midi; m <= max_midi; ++m) {
    if (!is_black_key(m)) {
      ++white_count;
    }
  }

  const float rail_h = 8.0f * scale;
  const float felt_h = 3.0f * scale;
  const float keys_h = std::max(64.0f * scale, height - rail_h - felt_h);

  const ImVec2 origin = ImGui::GetCursorScreenPos();
  ImGui::InvisibleButton(id, ImVec2(avail_w, height), ImGuiButtonFlags_MouseButtonLeft);
  const bool active = ImGui::IsItemActive();
  const bool hovered_piano = ImGui::IsItemHovered();
  if (hovered_piano) {
    ImGui::SetMouseCursor(ImGuiMouseCursor_Hand);
  }

  const float key_top_y = origin.y + rail_h + felt_h;
  const float key_bot_y = origin.y + height;

  const float white_w = avail_w / static_cast<float>(white_count);
  const float black_w = white_w * 0.60f;
  const float black_h = keys_h * 0.61f;

  std::vector<KeyRect> white_keys;
  std::vector<KeyRect> black_keys;
  white_keys.reserve(static_cast<std::size_t>(white_count));
  black_keys.reserve(static_cast<std::size_t>(max_midi - min_midi + 1 - white_count));

  int white_idx = 0;
  for (int m = min_midi; m <= max_midi; ++m) {
    if (!is_black_key(m)) {
      const float x0 = origin.x + static_cast<float>(white_idx) * white_w;
      white_keys.push_back(KeyRect{
          .midi = static_cast<std::uint8_t>(m),
          .min = ImVec2(x0, key_top_y),
          .max = ImVec2(x0 + white_w, key_bot_y),
      });
      ++white_idx;
    } else {
      const float seam_x = origin.x + static_cast<float>(white_idx) * white_w;
      black_keys.push_back(KeyRect{
          .midi = static_cast<std::uint8_t>(m),
          .min = ImVec2(seam_x - black_w * 0.5f, key_top_y),
          .max = ImVec2(seam_x + black_w * 0.5f, key_top_y + black_h),
      });
    }
  }

  auto hit_test = [&](ImVec2 p) -> std::optional<std::uint8_t> {
    for (const auto& k : black_keys) {
      if (p.x >= k.min.x && p.x <= k.max.x && p.y >= k.min.y && p.y <= k.max.y) {
        return k.midi;
      }
    }
    for (const auto& k : white_keys) {
      if (p.x >= k.min.x && p.x <= k.max.x && p.y >= k.min.y && p.y <= k.max.y) {
        return k.midi;
      }
    }
    return std::nullopt;
  };

  if (active && ImGui::IsMouseDown(ImGuiMouseButton_Left)) {
    const auto hit = hit_test(ImGui::GetIO().MousePos);
    if (hit != mouse_held_note_) {
      release_mouse_key(now_ms, out_events);
      if (hit.has_value()) {
        mouse_held_note_ = hit;
        out_events.push_back(midi::MidiNoteEvent{
            .note = *hit,
            .velocity = 96,
            .is_note_on = true,
            .is_soft_pedal = false,
            .from_hardware = false,
            .timestamp_ms = now_ms,
        });
      }
    }
  } else if (mouse_held_note_.has_value()) {
    release_mouse_key(now_ms, out_events);
  }

  ImDrawList* dl = ImGui::GetWindowDrawList();
  const ImVec2 outer_min(origin.x, origin.y);
  const ImVec2 outer_max(origin.x + avail_w, origin.y + height);

  auto tint_white = [](ImVec4 base, float strength) -> ImU32 {
    return to_u32(ImVec4(1.0f + (base.x - 1.0f) * strength, 1.0f + (base.y - 1.0f) * strength,
                         1.0f + (base.z - 1.0f) * strength, 1.0f));
  };
  auto shade_color = [](ImVec4 base, float factor) -> ImU32 {
    return to_u32(ImVec4(std::clamp(base.x * factor, 0.0f, 1.0f),
                         std::clamp(base.y * factor, 0.0f, 1.0f),
                         std::clamp(base.z * factor, 0.0f, 1.0f), 1.0f));
  };

  // Subtle chassis shadow & anodized housing rail
  const float outer_rad = 10.0f * scale;
  draw_card_shadow(dl, outer_min, outer_max, outer_rad, 0.8f);
  dl->AddRectFilled(outer_min, outer_max, IM_COL32(28, 29, 34, 255), outer_rad);

  // Brushed top rail gradient
  dl->AddRectFilledMultiColor(ImVec2(origin.x + 1.0f, origin.y + 1.0f),
                              ImVec2(origin.x + avail_w - 1.0f, origin.y + rail_h),
                              IM_COL32(52, 54, 62, 255), IM_COL32(52, 54, 62, 255),
                              IM_COL32(30, 31, 36, 255), IM_COL32(30, 31, 36, 255));
  // Classic grand-piano crimson felt strip right above key hinges
  dl->AddRectFilled(ImVec2(origin.x + 1.0f, origin.y + rail_h),
                    ImVec2(origin.x + avail_w - 1.0f, origin.y + rail_h + felt_h),
                    IM_COL32(132, 28, 38, 255));

  const ImU32 col_white_top = IM_COL32(252, 252, 250, 255);
  const ImU32 col_white_bot = IM_COL32(240, 240, 236, 255);
  const ImU32 col_white_seam = IM_COL32(186, 188, 196, 255);

  const ImU32 col_held_white_top = tint_white(c.accent, 0.30f);
  const ImU32 col_held_white_bot = tint_white(c.accent, 0.54f);
  const ImU32 col_correct_white_top = tint_white(c.success, 0.36f);
  const ImU32 col_correct_white_bot = tint_white(c.success, 0.62f);
  const ImU32 col_incorrect_white_top = tint_white(c.danger, 0.34f);
  const ImU32 col_incorrect_white_bot = tint_white(c.danger, 0.62f);
  const ImU32 col_target_white_top = tint_white(c.warning, 0.22f);
  const ImU32 col_target_white_bot = tint_white(c.warning, 0.44f);

  ImFont* lbl_font =
      (ds().fonts.ui_semibold != nullptr) ? ds().fonts.ui_semibold : ImGui::GetFont();
  const float base_lbl_px = draw_font_size(10.5f);
  float lbl_px = base_lbl_px;
  if (lbl_font != nullptr) {
    const float ref_w = lbl_font->CalcTextSizeA(base_lbl_px, FLT_MAX, 0.0f, "C8").x;
    const float max_lbl_w = std::max(4.0f, white_w - 3.5f * scale);
    if (ref_w > max_lbl_w) {
      lbl_px = std::max(draw_font_size(7.2f), base_lbl_px * (max_lbl_w / ref_w));
    }
  }
  const float key_rad = 3.5f * scale;

  const std::optional<std::uint8_t> hovered_note =
      hovered_piano ? hit_test(ImGui::GetIO().MousePos) : std::nullopt;

  // Clip key geometry inside the chassis frame so outer corners never bleed outside rounded bezel
  dl->PushClipRect(ImVec2(origin.x + 1.0f, key_top_y),
                   ImVec2(origin.x + avail_w - 1.0f, key_bot_y - 1.0f), true);

  // 1. White keys with soft ivory vertical sheen & hinge shadow
  for (const auto& k : white_keys) {
    const bool is_held = highlights.held[k.midi] || (mouse_held_note_ == k.midi);
    const bool is_hov = hovered_note.has_value() && *hovered_note == k.midi;
    ImU32 top_col = col_white_top;
    ImU32 bot_col = col_white_bot;

    if (highlights.incorrect[k.midi]) {
      top_col = col_incorrect_white_top;
      bot_col = col_incorrect_white_bot;
    } else if (highlights.correct[k.midi]) {
      top_col = col_correct_white_top;
      bot_col = col_correct_white_bot;
    } else if (is_held) {
      top_col = col_held_white_top;
      bot_col = col_held_white_bot;
    } else if (highlights.target[k.midi]) {
      top_col = col_target_white_top;
      bot_col = col_target_white_bot;
    } else if (is_hov) {
      top_col = tint_white(c.accent, 0.08f);
      bot_col = tint_white(c.accent, 0.14f);
    }

    const ImVec2 kmin(k.min.x + 0.5f, k.min.y);
    const ImVec2 kmax(k.max.x - 0.5f, k.max.y - (is_held ? 0.5f : 2.0f * scale));
    dl->AddRectFilledMultiColor(kmin, ImVec2(kmax.x, kmax.y - key_rad), top_col, top_col, bot_col,
                                bot_col);
    dl->AddRectFilled(ImVec2(kmin.x, kmax.y - key_rad - 2.0f * scale), kmax, bot_col, key_rad,
                      ImDrawFlags_RoundCornersBottom);
    if (!is_held) {
      dl->AddRectFilled(ImVec2(kmin.x, kmax.y), ImVec2(kmax.x, k.max.y),
                        IM_COL32(198, 200, 206, 255), 3.0f * scale, ImDrawFlags_RoundCornersBottom);
    }
    dl->AddRectFilledMultiColor(kmin, ImVec2(kmax.x, kmin.y + 7.0f * scale), IM_COL32(0, 0, 0, 28),
                                IM_COL32(0, 0, 0, 28), IM_COL32(0, 0, 0, 0), IM_COL32(0, 0, 0, 0));
    dl->AddRect(kmin, ImVec2(kmax.x, k.max.y), col_white_seam, key_rad,
                ImDrawFlags_RoundCornersBottom, 0.85f);

    if (highlights.target[k.midi]) {
      const float cx = 0.5f * (kmin.x + kmax.x);
      dl->AddCircleFilled(ImVec2(cx, kmax.y - 26.0f * scale),
                          std::min(4.2f * scale, white_w * 0.24f), to_u32(c.warning), 14);
    }

    if ((k.midi % 12) == 0 && lbl_font != nullptr) {
      const int octave = static_cast<int>(k.midi) / 12 - 1;
      const std::string label = std::format("C{}", octave);
      const ImVec2 sz = lbl_font->CalcTextSizeA(lbl_px, FLT_MAX, 0.0f, label.c_str());
      const float cx = 0.5f * (kmin.x + kmax.x);
      if (sz.x + 2.5f * scale <= white_w) {
        const ImU32 txt_col = (k.midi == 60) ? to_u32(c.accent) : IM_COL32(118, 120, 128, 255);
        const float tx = std::clamp(std::round(cx - sz.x * 0.5f), kmin.x + 1.0f * scale,
                                    std::max(kmin.x + 1.0f * scale, kmax.x - sz.x - 1.0f * scale));
        dl->AddText(lbl_font, lbl_px, ImVec2(tx, std::round(kmax.y - sz.y - 4.0f * scale)), txt_col,
                    label.c_str());
      } else if (k.midi == 60) {
        dl->AddCircleFilled(ImVec2(cx, kmax.y - 8.0f * scale),
                            std::min(3.0f * scale, white_w * 0.25f), to_u32(c.accent), 12);
      }
    }
  }

  // 2. Black keys with cast shadow, specular sheen, and cleanly rounded bottom corners
  for (const auto& k : black_keys) {
    const bool is_held = highlights.held[k.midi] || (mouse_held_note_ == k.midi);
    const bool is_hov = hovered_note.has_value() && *hovered_note == k.midi;

    dl->AddRectFilled(ImVec2(k.min.x - 1.0f * scale, k.min.y),
                      ImVec2(k.max.x + 2.5f * scale, k.max.y + (is_held ? 2.0f : 4.5f) * scale),
                      IM_COL32(0, 0, 0, is_held ? 42 : 68), key_rad,
                      ImDrawFlags_RoundCornersBottom);

    ImU32 body_top = is_hov ? IM_COL32(58, 61, 72, 255) : IM_COL32(46, 48, 56, 255);
    ImU32 body_bot = is_hov ? IM_COL32(30, 32, 40, 255) : IM_COL32(22, 23, 28, 255);
    ImU32 face_top = is_hov ? IM_COL32(78, 82, 96, 255) : IM_COL32(64, 66, 76, 255);
    ImU32 face_bot = is_hov ? IM_COL32(42, 45, 54, 255) : IM_COL32(34, 36, 42, 255);

    if (highlights.incorrect[k.midi]) {
      body_top = shade_color(c.danger, 0.86f);
      body_bot = shade_color(c.danger, 0.68f);
      face_top = shade_color(c.danger, 1.0f);
      face_bot = shade_color(c.danger, 0.84f);
    } else if (highlights.correct[k.midi]) {
      body_top = shade_color(c.success, 0.88f);
      body_bot = shade_color(c.success, 0.68f);
      face_top = tint_white(c.success, 0.82f);
      face_bot = shade_color(c.success, 0.86f);
    } else if (is_held) {
      body_top = shade_color(c.accent, 0.90f);
      body_bot = shade_color(c.accent, 0.72f);
      face_top = tint_white(c.accent, 0.76f);
      face_bot = shade_color(c.accent, 0.88f);
    } else if (highlights.target[k.midi]) {
      body_top = shade_color(c.warning, 0.82f);
      body_bot = shade_color(c.warning, 0.62f);
      face_top = shade_color(c.warning, 0.96f);
      face_bot = shade_color(c.warning, 0.78f);
    }

    const float bk_rad = 3.0f * scale;
    dl->AddRectFilledMultiColor(k.min, ImVec2(k.max.x, k.max.y - bk_rad), body_top, body_top,
                                body_bot, body_bot);
    dl->AddRectFilled(ImVec2(k.min.x, k.max.y - bk_rad - 2.0f * scale), k.max, body_bot, bk_rad,
                      ImDrawFlags_RoundCornersBottom);
    const float inset_x = std::max(1.5f * scale, black_w * 0.12f);
    const float inset_bot = (is_held ? 3.0f : 6.0f) * scale;
    dl->AddRectFilledMultiColor(ImVec2(k.min.x + inset_x, k.min.y + 1.0f),
                                ImVec2(k.max.x - inset_x, k.max.y - inset_bot), face_top, face_top,
                                face_bot, face_bot);
    // Subtle specular sheen across top of raised black key face
    dl->AddLine(ImVec2(k.min.x + inset_x + 1.0f, k.min.y + 1.5f),
                ImVec2(k.max.x - inset_x - 1.0f, k.min.y + 1.5f), IM_COL32(255, 255, 255, 42),
                1.0f);
    dl->AddRect(k.min, k.max, IM_COL32(12, 13, 16, 255), bk_rad, ImDrawFlags_RoundCornersBottom,
                1.0f);

    if (highlights.target[k.midi]) {
      const float cx = 0.5f * (k.min.x + k.max.x);
      dl->AddCircleFilled(ImVec2(cx, k.max.y - 11.0f * scale),
                          std::min(3.4f * scale, black_w * 0.28f), tint_white(c.warning, 0.30f),
                          12);
    }
  }
  dl->PopClipRect();
  dl->AddRect(outer_min, outer_max, IM_COL32(28, 29, 34, 255), outer_rad, 0, 1.2f);
}

} // namespace selfano::ui
