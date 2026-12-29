#include "ui/widgets.hpp"

#include "ui/design_system.hpp"
#include "ui/icons.hpp"

#include <algorithm>
#include <cmath>
#include <cstring>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace selfano::ui {

namespace {

[[nodiscard]] std::string_view visible_label(const char* id_and_label) noexcept {
  if (id_and_label == nullptr) {
    return {};
  }
  const char* hash = std::strstr(id_and_label, "##");
  if (hash != nullptr) {
    return {id_and_label, static_cast<std::size_t>(hash - id_and_label)};
  }
  return {id_and_label};
}

[[nodiscard]] ImVec4 lerp_color(ImVec4 a, ImVec4 b, float t) noexcept {
  t = std::clamp(t, 0.0f, 1.0f);
  return {a.x + (b.x - a.x) * t, a.y + (b.y - a.y) * t, a.z + (b.z - a.z) * t,
          a.w + (b.w - a.w) * t};
}

struct CardFrameState {
  ImVec2 start_pos;
  float rounding{14.0f};
  bool elevated{true};
  bool accent_border{false};
};

// Small static stack (max nesting 8) for card shadows/borders
CardFrameState g_card_stack[8]{};
int g_card_depth = 0;

struct KeyCapMetrics {
  float width{0.0f};
  float height{0.0f};
  ImVec2 text_size;
};

[[nodiscard]] KeyCapMetrics measure_keycap(std::string_view key_text, float scale) {
  if (key_text.empty()) {
    return {};
  }
  ScopedFont cap_f(TypeStyle::Caption);
  const ImVec2 tsz = ImGui::CalcTextSize(key_text.data(), key_text.data() + key_text.size());
  const float pad_x = 5.5f * scale;
  const float h = std::max(17.0f * scale, tsz.y + 4.0f * scale);
  const float w = std::max(21.0f * scale, tsz.x + pad_x * 2.0f);
  return KeyCapMetrics{.width = w, .height = h, .text_size = tsz};
}

void draw_keycap_box(ImDrawList* dl, ImVec2 pos, const KeyCapMetrics& m, std::string_view key_text,
                     bool on_solid_accent, float scale) {
  if (dl == nullptr || key_text.empty()) {
    return;
  }
  const auto& c = colors();
  const ImVec2 pmax(pos.x + m.width, pos.y + m.height);
  const float rad = 5.0f * scale;

  const ImU32 bg = on_solid_accent
                       ? IM_COL32(255, 255, 255, 42)
                       : (is_dark_theme() ? IM_COL32(255, 255, 255, 18) : IM_COL32(0, 0, 0, 14));
  const ImU32 border =
      on_solid_accent ? IM_COL32(255, 255, 255, 70)
                      : (is_dark_theme() ? IM_COL32(255, 255, 255, 32) : IM_COL32(0, 0, 0, 26));
  const ImU32 fg =
      on_solid_accent ? IM_COL32(255, 255, 255, 210) : with_alpha(c.text_secondary, 0.85f);

  dl->AddRectFilled(pos, pmax, bg, rad);
  dl->AddRect(pos, pmax, border, rad, 0, 1.0f);

  ScopedFont cap_f(TypeStyle::Caption);
  const float tx = pos.x + (m.width - m.text_size.x) * 0.5f;
  const float ty = pos.y + (m.height - m.text_size.y) * 0.5f;
  dl->AddText(ImVec2(std::round(tx), std::round(ty)), fg, key_text.data(),
              key_text.data() + key_text.size());
}

void draw_focus_ring(ImDrawList* dl, ImVec2 pmin, ImVec2 pmax, float rounding, float scale) {
  if (dl == nullptr || !ImGui::IsItemFocused()) {
    return;
  }
  const ImVec2 clip_min = dl->GetClipRectMin();
  const ImVec2 clip_max = dl->GetClipRectMax();
  if (pmax.x <= clip_min.x || pmin.x >= clip_max.x || pmax.y <= clip_min.y ||
      pmin.y >= clip_max.y) {
    return;
  }

  const float pad = 2.0f * scale;
  const float thickness = 2.0f * scale;
  const ImVec2 rmin(pmin.x - pad, pmin.y - pad);
  const ImVec2 rmax(pmax.x + pad, pmax.y + pad);

  // Expand only clip edges where the widget's own edge is visible so outset focus rings flush
  // with a borderless child window aren't masked, while scrolled-off widgets stay cleanly clipped.
  const float bleed = std::ceil(thickness * 0.5f + 1.5f * scale);
  ImVec2 exp_min = clip_min;
  ImVec2 exp_max = clip_max;
  if (pmin.x >= clip_min.x - 0.5f) {
    exp_min.x = std::min(exp_min.x, std::floor(rmin.x - bleed));
  }
  if (pmin.y >= clip_min.y - 0.5f) {
    exp_min.y = std::min(exp_min.y, std::floor(rmin.y - bleed));
  }
  if (pmax.x <= clip_max.x + 0.5f) {
    exp_max.x = std::max(exp_max.x, std::ceil(rmax.x + bleed));
  }
  if (pmax.y <= clip_max.y + 0.5f) {
    exp_max.y = std::max(exp_max.y, std::ceil(rmax.y + bleed));
  }
  if (const ImGuiViewport* vp = ImGui::GetMainViewport();
      vp != nullptr && vp->Size.x > 0.0f && vp->Size.y > 0.0f) {
    exp_min.x = std::max(exp_min.x, vp->Pos.x);
    exp_min.y = std::max(exp_min.y, vp->Pos.y);
    exp_max.x = std::min(exp_max.x, vp->Pos.x + vp->Size.x);
    exp_max.y = std::min(exp_max.y, vp->Pos.y + vp->Size.y);
  }

  const bool expanded = (exp_min.x < clip_min.x || exp_min.y < clip_min.y ||
                         exp_max.x > clip_max.x || exp_max.y > clip_max.y);
  if (expanded) {
    dl->PushClipRect(exp_min, exp_max, false);
  }
  dl->AddRect(rmin, rmax, to_u32(colors().accent), rounding + pad, 0, thickness);
  if (expanded) {
    dl->PopClipRect();
  }
}

} // namespace

bool begin_card(const char* id, ImVec2 size, float padding, float rounding, bool auto_resize_y,
                bool elevated, bool accent_border) {
  const auto& c = colors();
  const float scale = ImGui::GetStyle().FontScaleDpi;
  const float pad = padding * scale;
  const float rad = rounding * scale;

  ImGui::PushStyleVar(ImGuiStyleVar_ChildRounding, rad);
  ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(pad, pad));
  ImGui::PushStyleVar(ImGuiStyleVar_ChildBorderSize, accent_border ? (1.5f * scale) : 1.0f);
  ImGui::PushStyleColor(ImGuiCol_ChildBg, elevated ? c.card_bg : c.card_nested_bg);
  ImGui::PushStyleColor(ImGuiCol_Border, accent_border ? ImVec4(c.accent.x, c.accent.y, c.accent.z,
                                                                is_dark_theme() ? 0.56f : 0.48f)
                                                       : c.hairline);

  ImGuiChildFlags child_flags = ImGuiChildFlags_Borders | ImGuiChildFlags_AlwaysUseWindowPadding;
  if (auto_resize_y) {
    child_flags = static_cast<ImGuiChildFlags>(static_cast<unsigned>(child_flags) |
                                               static_cast<unsigned>(ImGuiChildFlags_AutoResizeY));
  }

  if (g_card_depth < 8) {
    g_card_stack[g_card_depth++] = CardFrameState{.start_pos = ImGui::GetCursorScreenPos(),
                                                  .rounding = rad,
                                                  .elevated = elevated,
                                                  .accent_border = accent_border};
  }

  return ImGui::BeginChild(id, size, child_flags, ImGuiWindowFlags_NoScrollbar);
}

void end_card() {
  const float scale = ImGui::GetStyle().FontScaleDpi;
  ImGui::EndChild();
  ImGui::PopStyleColor(2);
  ImGui::PopStyleVar(3);

  if (g_card_depth > 0) {
    const auto st = g_card_stack[--g_card_depth];
    const ImVec2 bmin = ImGui::GetItemRectMin();
    const ImVec2 bmax = ImGui::GetItemRectMax();
    ImDrawList* dl = ImGui::GetWindowDrawList();
    if (st.elevated) {
      // Subtle specular top highlight simulating overhead studio lighting
      const float inset = std::min(st.rounding * 0.72f, (bmax.x - bmin.x) * 0.25f);
      if (bmax.x - bmin.x > inset * 2.0f + 4.0f) {
        dl->AddLine(ImVec2(bmin.x + inset, bmin.y + 1.0f), ImVec2(bmax.x - inset, bmin.y + 1.0f),
                    to_u32(colors().specular_top), 1.0f);
      }
      // Crisp, scaled bottom-weighted ambient elevation line (never fuzzy 4-sided halo)
      const float r = st.rounding;
      dl->AddLine(ImVec2(bmin.x + r * 0.6f, bmax.y + 1.0f * scale),
                  ImVec2(bmax.x - r * 0.6f, bmax.y + 1.0f * scale), colors().shadow_inner,
                  1.5f * scale);
      dl->AddLine(ImVec2(bmin.x + r * 0.45f, bmax.y + 2.5f * scale),
                  ImVec2(bmax.x - r * 0.45f, bmax.y + 2.5f * scale), colors().shadow_mid,
                  2.0f * scale);
      dl->AddLine(ImVec2(bmin.x + r * 0.35f, bmax.y + 4.2f * scale),
                  ImVec2(bmax.x - r * 0.35f, bmax.y + 4.2f * scale), colors().shadow_outer,
                  2.2f * scale);
    }
  }
}

float measure_pill_button(const char* id_and_label, ButtonTone tone, IconId icon, float min_width,
                          bool full_pill, const char* key_hint) {
  const float scale = ImGui::GetStyle().FontScaleDpi;
  const std::string_view text = visible_label(id_and_label);
  const std::string_view hint_sv = (key_hint != nullptr && show_piano_key_hints())
                                       ? std::string_view(key_hint)
                                       : std::string_view{};

  ScopedFont font_guard(tone == ButtonTone::Primary || tone == ButtonTone::Success
                            ? TypeStyle::Headline
                            : TypeStyle::Body);
  const ImVec2 txt_sz = text.empty() ? ImVec2(0.0f, 0.0f)
                                     : ImGui::CalcTextSize(text.data(), text.data() + text.size());
  const float icon_sz = (icon != IconId::None) ? (14.5f * scale) : 0.0f;
  const float icon_gap = (icon != IconId::None && !text.empty()) ? (7.0f * scale) : 0.0f;
  const KeyCapMetrics kc = measure_keycap(hint_sv, scale);
  const float hint_gap =
      (!hint_sv.empty() && (!text.empty() || icon != IconId::None)) ? (7.0f * scale) : 0.0f;
  const float pad_x = (full_pill ? 15.0f : 12.0f) * scale;
  const float content_w = icon_sz + icon_gap + txt_sz.x + hint_gap + kc.width;
  return std::max(min_width * scale, content_w + pad_x * 2.0f);
}

bool pill_button(const char* id_and_label, ButtonTone tone, IconId icon, float height,
                 float min_width, bool full_pill, const char* key_hint, bool trailing_icon) {
  const auto& c = colors();
  const float scale = ImGui::GetStyle().FontScaleDpi;
  const float h = height * scale;
  const std::string_view text = visible_label(id_and_label);
  const std::string_view hint_sv = (key_hint != nullptr && show_piano_key_hints())
                                       ? std::string_view(key_hint)
                                       : std::string_view{};

  ScopedFont font_guard(tone == ButtonTone::Primary || tone == ButtonTone::Success
                            ? TypeStyle::Headline
                            : TypeStyle::Body);
  const ImVec2 txt_sz = text.empty() ? ImVec2(0.0f, 0.0f)
                                     : ImGui::CalcTextSize(text.data(), text.data() + text.size());
  const float icon_sz = (icon != IconId::None) ? (14.5f * scale) : 0.0f;
  const float icon_gap = (icon != IconId::None && !text.empty()) ? (7.0f * scale) : 0.0f;
  const KeyCapMetrics kc = measure_keycap(hint_sv, scale);
  const float hint_gap =
      (!hint_sv.empty() && (!text.empty() || icon != IconId::None)) ? (7.0f * scale) : 0.0f;
  const float pad_x = (full_pill ? 15.0f : 12.0f) * scale;
  const float content_w = icon_sz + icon_gap + txt_sz.x + hint_gap + kc.width;
  const float w = std::max(min_width * scale, content_w + pad_x * 2.0f);

  const ImVec2 pos = ImGui::GetCursorScreenPos();
  const bool clicked = ImGui::InvisibleButton(id_and_label, ImVec2(w, h));
  const bool hovered = ImGui::IsItemHovered();
  const bool held = ImGui::IsItemActive();
  if (hovered) {
    ImGui::SetMouseCursor(ImGuiMouseCursor_Hand);
  }
  const ImGuiID wid = ImGui::GetItemID();
  const float hover_t = animate_float(wid, held ? 1.0f : (hovered ? 0.65f : 0.0f), 18.0f);

  ImVec4 bg_idle{};
  ImVec4 bg_hover{};
  ImVec4 fg{};
  ImU32 border = 0;
  const bool on_solid = (tone == ButtonTone::Primary || tone == ButtonTone::Success);

  switch (tone) {
  case ButtonTone::Primary:
    bg_idle = c.accent;
    bg_hover = held ? c.accent_active : c.accent_hover;
    fg = c.text_on_accent;
    break;
  case ButtonTone::Success:
    bg_idle = c.success_btn;
    bg_hover = held ? c.success_btn : c.success_btn_hover;
    fg = c.text_on_accent;
    break;
  case ButtonTone::Secondary:
    bg_idle = c.control_bg;
    bg_hover = held ? c.control_active_bg : c.control_hover_bg;
    fg = c.text_primary;
    border = to_u32(c.hairline);
    break;
  case ButtonTone::SoftAccent:
    bg_idle = c.accent_soft;
    bg_hover = ImVec4(c.accent.x, c.accent.y, c.accent.z, is_dark_theme() ? 0.30f : 0.20f);
    fg = c.accent_text;
    break;
  case ButtonTone::Ghost:
    bg_idle = ImVec4(c.control_bg.x, c.control_bg.y, c.control_bg.z, 0.0f);
    bg_hover = held ? c.control_active_bg : c.control_hover_bg;
    fg = c.text_primary;
    break;
  case ButtonTone::Destructive:
    bg_idle = c.danger_soft;
    bg_hover = ImVec4(c.danger.x, c.danger.y, c.danger.z, is_dark_theme() ? 0.30f : 0.22f);
    fg = c.danger_text;
    break;
  case ButtonTone::DestructiveGhost:
    bg_hover = c.danger_soft;
    fg = c.danger_text;
    break;
  case ButtonTone::Warning:
    bg_idle = c.warning_soft;
    bg_hover = ImVec4(c.warning.x, c.warning.y, c.warning.z, is_dark_theme() ? 0.30f : 0.22f);
    fg = c.warning_text;
    break;
  }

  const float rounding = full_pill ? (h * 0.5f) : (8.5f * scale);
  const ImVec2 pmax(pos.x + w, pos.y + h);
  ImDrawList* dl = ImGui::GetWindowDrawList();
  const float style_alpha = ImGui::GetStyle().Alpha;
  ImVec4 fill = lerp_color(bg_idle, bg_hover, hover_t);
  fill.w *= style_alpha;
  fg.w *= style_alpha;
  if (fill.w > 0.005f) {
    dl->AddRectFilled(pos, pmax, to_u32(fill), rounding);
  }
  if (on_solid && style_alpha > 0.5f) {
    const float spec_inset = std::min(rounding * 0.78f, w * 0.25f);
    if (w > spec_inset * 2.0f + 4.0f) {
      dl->AddLine(ImVec2(pos.x + spec_inset, pos.y + 1.0f),
                  ImVec2(pmax.x - spec_inset, pos.y + 1.0f),
                  IM_COL32(255, 255, 255, static_cast<int>(54.0f * style_alpha)), 1.0f);
    }
  }
  if (border != 0) {
    ImVec4 bcol = ImGui::ColorConvertU32ToFloat4(border);
    bcol.w *= style_alpha;
    dl->AddRect(pos, pmax, to_u32(bcol), rounding, 0, 1.0f);
  }
  draw_focus_ring(dl, pos, pmax, rounding, scale);

  const float start_x = pos.x + (w - content_w) * 0.5f;
  const float mid_y = pos.y + h * 0.5f;
  const ImU32 fg_u32 = to_u32(fg);

  float cur_x = start_x;
  if (icon != IconId::None && !trailing_icon) {
    draw_icon(dl, icon, ImVec2(cur_x + icon_sz * 0.5f, mid_y), icon_sz, fg_u32, 1.7f);
    cur_x += icon_sz + icon_gap;
  }
  if (!text.empty()) {
    const float ty = mid_y - txt_sz.y * 0.5f;
    dl->AddText(ImVec2(std::round(cur_x), std::round(ty)), fg_u32, text.data(),
                text.data() + text.size());
    cur_x += txt_sz.x;
  }
  if (icon != IconId::None && trailing_icon) {
    if (!text.empty()) {
      cur_x += icon_gap;
    }
    draw_icon(dl, icon, ImVec2(cur_x + icon_sz * 0.5f, mid_y), icon_sz, fg_u32, 1.7f);
    cur_x += icon_sz;
  }
  if (!hint_sv.empty()) {
    const float kx = cur_x + hint_gap;
    const float ky = mid_y - kc.height * 0.5f;
    draw_keycap_box(dl, ImVec2(std::round(kx), std::round(ky)), kc, hint_sv, on_solid, scale);
  }

  return clicked;
}

float measure_icon_button(float size, const char* key_hint) {
  const float scale = ImGui::GetStyle().FontScaleDpi;
  const float sz = size * scale;
  const std::string_view hint_sv = (key_hint != nullptr && show_piano_key_hints())
                                       ? std::string_view(key_hint)
                                       : std::string_view{};
  const KeyCapMetrics kc = measure_keycap(hint_sv, scale);
  return hint_sv.empty() ? sz : (sz * 0.82f + kc.width + sz * 0.20f);
}

bool icon_button(const char* id, IconId icon, const char* tooltip, bool active, float size,
                 ButtonTone tone, const char* key_hint, bool full_pill) {
  const auto& c = colors();
  const float scale = ImGui::GetStyle().FontScaleDpi;
  const float sz = size * scale;
  const std::string_view hint_sv = (key_hint != nullptr && show_piano_key_hints())
                                       ? std::string_view(key_hint)
                                       : std::string_view{};
  const KeyCapMetrics kc = measure_keycap(hint_sv, scale);
  const float w = hint_sv.empty() ? sz : (sz * 0.82f + kc.width + sz * 0.20f);
  const ImVec2 pos = ImGui::GetCursorScreenPos();

  const bool clicked = ImGui::InvisibleButton(id, ImVec2(w, sz));
  const bool hovered = ImGui::IsItemHovered();
  const bool held = ImGui::IsItemActive();
  if (hovered) {
    ImGui::SetMouseCursor(ImGuiMouseCursor_Hand);
  }
  const float hover_t =
      animate_float(ImGui::GetItemID(), held ? 1.0f : (hovered ? 0.7f : 0.0f), 18.0f);

  ImVec4 bg_idle{};
  ImVec4 bg_hover{};
  ImVec4 fg{};
  ImU32 border = 0;
  if (active) {
    bg_idle = c.accent_soft;
    bg_hover = ImVec4(c.accent.x, c.accent.y, c.accent.z, is_dark_theme() ? 0.28f : 0.20f);
    fg = c.accent_text;
  } else if (tone == ButtonTone::Destructive) {
    bg_idle = c.danger_soft;
    bg_hover = ImVec4(c.danger.x, c.danger.y, c.danger.z, is_dark_theme() ? 0.30f : 0.22f);
    fg = c.danger_text;
  } else if (tone == ButtonTone::DestructiveGhost) {
    bg_idle = ImVec4(c.danger.x, c.danger.y, c.danger.z, 0.0f);
    bg_hover = c.danger_soft;
    fg = c.danger_text;
  } else if (tone == ButtonTone::Secondary) {
    bg_idle = c.control_bg;
    bg_hover = held ? c.control_active_bg : c.control_hover_bg;
    fg = hovered ? c.text_primary : c.text_secondary;
    border = to_u32(c.hairline);
  } else {
    bg_idle = ImVec4(c.control_bg.x, c.control_bg.y, c.control_bg.z, 0.0f);
    bg_hover = held ? c.control_active_bg : c.control_hover_bg;
    fg = hovered ? c.text_primary : c.text_secondary;
  }

  const float rad = full_pill ? (sz * 0.5f) : (8.0f * scale);
  ImDrawList* dl = ImGui::GetWindowDrawList();
  const float style_alpha = ImGui::GetStyle().Alpha;
  ImVec4 fill = lerp_color(bg_idle, bg_hover, hover_t);
  fill.w *= style_alpha;
  fg.w *= style_alpha;
  if (fill.w > 0.005f) {
    dl->AddRectFilled(pos, ImVec2(pos.x + w, pos.y + sz), to_u32(fill), rad);
  }
  if (border != 0) {
    ImVec4 bcol = ImGui::ColorConvertU32ToFloat4(border);
    bcol.w *= style_alpha;
    dl->AddRect(pos, ImVec2(pos.x + w, pos.y + sz), to_u32(bcol), rad, 0, 1.0f);
  }
  draw_focus_ring(dl, pos, ImVec2(pos.x + w, pos.y + sz), rad, scale);

  const float mid_y = pos.y + sz * 0.5f;
  if (hint_sv.empty()) {
    draw_icon(dl, icon, ImVec2(pos.x + sz * 0.5f, mid_y), sz * 0.50f, to_u32(fg), 1.65f);
  } else {
    const float icon_cx = pos.x + sz * 0.44f;
    draw_icon(dl, icon, ImVec2(icon_cx, mid_y), sz * 0.48f, to_u32(fg), 1.65f);
    const float kx = pos.x + sz * 0.82f;
    const float ky = mid_y - kc.height * 0.5f;
    draw_keycap_box(dl, ImVec2(std::round(kx), std::round(ky)), kc, hint_sv, false, scale);
  }

  if (tooltip != nullptr && hovered) {
    if (key_hint != nullptr && show_piano_key_hints()) {
      ImGui::SetTooltip("%s  (Piano: %s)", tooltip, key_hint);
    } else {
      ImGui::SetTooltip("%s", tooltip);
    }
  }
  return clicked;
}

bool toggle_switch(const char* id, bool* value) {
  if (value == nullptr) {
    return false;
  }
  const auto& c = colors();
  const float scale = ImGui::GetStyle().FontScaleDpi;
  const float w = 38.0f * scale;
  const float h = 22.0f * scale;
  const float r = h * 0.5f;

  const ImVec2 pos = ImGui::GetCursorScreenPos();
  const bool clicked = ImGui::InvisibleButton(id, ImVec2(w, h));
  if (ImGui::IsItemHovered()) {
    ImGui::SetMouseCursor(ImGuiMouseCursor_Hand);
  }
  if (clicked) {
    *value = !(*value);
  }

  const float t = animate_float(ImGui::GetItemID(), *value ? 1.0f : 0.0f, 18.0f);
  const ImVec4 track_off =
      is_dark_theme() ? ImVec4(0.24f, 0.24f, 0.27f, 1.0f) : ImVec4(0.80f, 0.80f, 0.84f, 1.0f);
  const ImVec4 track_col = lerp_color(track_off, c.success, t);

  ImDrawList* dl = ImGui::GetWindowDrawList();
  dl->AddRectFilled(pos, ImVec2(pos.x + w, pos.y + h), to_u32(track_col), r);
  draw_focus_ring(dl, pos, ImVec2(pos.x + w, pos.y + h), r, scale);

  const float pad = 2.5f * scale;
  const float thumb_r = r - pad;
  const float cx = pos.x + r + t * (w - 2.0f * r);
  const float cy = pos.y + r;

  // Soft thumb shadow
  dl->AddCircleFilled(ImVec2(cx, cy + 1.0f * scale), thumb_r + 0.5f, IM_COL32(0, 0, 0, 32), 20);
  dl->AddCircleFilled(ImVec2(cx, cy), thumb_r, IM_COL32(255, 255, 255, 255), 20);

  return clicked;
}

bool settings_toggle_row(const char* label, const char* id, bool* value, const char* tooltip,
                         const char* key_hint) {
  const float scale = ImGui::GetStyle().FontScaleDpi;
  const float switch_w = 38.0f * scale;
  const float row_right = content_right_x();

  ImGui::BeginGroup();
  const float y_start = ImGui::GetCursorPosY();
  ImGui::SetCursorPosY(y_start + 2.0f * scale);
  ImGui::TextUnformatted(label);
  if (tooltip != nullptr && ImGui::IsItemHovered()) {
    ImGui::SetTooltip("%s", tooltip);
  }
  if (key_hint != nullptr && show_piano_key_hints()) {
    ImGui::SameLine(0.0f, 6.0f * scale);
    ImGui::SetCursorPosY(y_start + 2.0f * scale);
    piano_key_hint_badge(key_hint);
  }
  const float prev_end = previous_item_right_x();
  ImGui::SameLine();
  ImGui::SetCursorPosX(std::max(prev_end + 12.0f * scale, row_right - switch_w));
  ImGui::SetCursorPosY(y_start);
  const bool changed = toggle_switch(id, value);
  if (tooltip != nullptr && ImGui::IsItemHovered()) {
    ImGui::SetTooltip("%s", tooltip);
  }
  ImGui::EndGroup();
  return changed;
}

float measure_segmented_control(std::span<const std::string_view> labels, float width) {
  if (labels.empty()) {
    return 0.0f;
  }
  const float scale = ImGui::GetStyle().FontScaleDpi;
  if (width > 0.0f) {
    return width * scale;
  }
  ScopedFont font_guard(TypeStyle::Subheadline);
  float max_lbl = 0.0f;
  for (const auto& lbl : labels) {
    const ImVec2 sz = ImGui::CalcTextSize(lbl.data(), lbl.data() + lbl.size());
    max_lbl = std::max(max_lbl, sz.x);
  }
  return static_cast<float>(labels.size()) * (max_lbl + 22.0f * scale) + 6.0f * scale;
}

bool segmented_control(const char* id, int* current_index, std::span<const std::string_view> labels,
                       float width, float height) {
  if (current_index == nullptr || labels.empty()) {
    return false;
  }
  const auto& c = colors();
  const float scale = ImGui::GetStyle().FontScaleDpi;
  const float h = height * scale;
  const int count = static_cast<int>(labels.size());
  *current_index = std::clamp(*current_index, 0, count - 1);

  ScopedFont font_guard(TypeStyle::Subheadline);
  float total_w = width * scale;
  if (total_w <= 0.0f) {
    float max_lbl = 0.0f;
    for (const auto& lbl : labels) {
      const ImVec2 sz = ImGui::CalcTextSize(lbl.data(), lbl.data() + lbl.size());
      max_lbl = std::max(max_lbl, sz.x);
    }
    total_w = static_cast<float>(count) * (max_lbl + 22.0f * scale) + 6.0f * scale;
  }

  const ImVec2 pos = ImGui::GetCursorScreenPos();
  ImGui::PushID(id);
  ImGui::InvisibleButton("##seg_track", ImVec2(total_w, h));
  const ImGuiID anim_id = ImGui::GetItemID();
  const bool hovered = ImGui::IsItemHovered();
  const bool clicked = ImGui::IsItemClicked(ImGuiMouseButton_Left);
  if (hovered) {
    ImGui::SetMouseCursor(ImGuiMouseCursor_Hand);
  }

  const float pad = 3.0f * scale;
  const float seg_w = (total_w - 2.0f * pad) / static_cast<float>(count);
  bool changed = false;

  if (clicked && hovered) {
    const float rel_x = ImGui::GetIO().MousePos.x - (pos.x + pad);
    const int idx = std::clamp(static_cast<int>(rel_x / seg_w), 0, count - 1);
    if (idx != *current_index) {
      *current_index = idx;
      changed = true;
    }
  } else if (ImGui::IsItemFocused()) {
    if (ImGui::IsKeyPressed(ImGuiKey_LeftArrow)) {
      const int idx = std::max(0, *current_index - 1);
      if (idx != *current_index) {
        *current_index = idx;
        changed = true;
      }
    } else if (ImGui::IsKeyPressed(ImGuiKey_RightArrow)) {
      const int idx = std::min(count - 1, *current_index + 1);
      if (idx != *current_index) {
        *current_index = idx;
        changed = true;
      }
    } else if (ImGui::IsKeyPressed(ImGuiKey_Enter) || ImGui::IsKeyPressed(ImGuiKey_Space)) {
      *current_index = (*current_index + 1) % count;
      changed = true;
    }
  }

  const float anim_idx = animate_float(anim_id, static_cast<float>(*current_index), 18.0f);
  const float track_rad = 8.5f * scale;
  const float pill_rad = 6.5f * scale;

  ImDrawList* dl = ImGui::GetWindowDrawList();
  dl->AddRectFilled(pos, ImVec2(pos.x + total_w, pos.y + h), to_u32(c.control_bg), track_rad);
  draw_focus_ring(dl, pos, ImVec2(pos.x + total_w, pos.y + h), track_rad, scale);

  const ImVec2 pill_min(pos.x + pad + anim_idx * seg_w, pos.y + pad);
  const ImVec2 pill_max(pill_min.x + seg_w, pos.y + h - pad);

  // Subtle shadow + clearly elevated active capsule (works in both Light & Dark themes)
  dl->AddRectFilled(ImVec2(pill_min.x, pill_min.y + 1.0f * scale),
                    ImVec2(pill_max.x, pill_max.y + 1.5f * scale), c.shadow_mid, pill_rad);
  dl->AddRectFilled(pill_min, pill_max, to_u32(c.segment_active_bg), pill_rad);
  dl->AddRect(pill_min, pill_max, to_u32(is_dark_theme() ? c.hairline_strong : c.hairline),
              pill_rad, 0, 1.0f);
  if (pill_max.x - pill_min.x > pill_rad * 2.0f) {
    dl->AddLine(ImVec2(pill_min.x + pill_rad * 0.7f, pill_min.y + 1.0f),
                ImVec2(pill_max.x - pill_rad * 0.7f, pill_min.y + 1.0f), to_u32(c.specular_top),
                1.0f);
  }

  for (int i = 0; i < count; ++i) {
    const auto lbl = labels[static_cast<std::size_t>(i)];
    const bool is_sel = (i == *current_index);
    const float seg_x0 = pos.x + pad + static_cast<float>(i) * seg_w;
    const float seg_x1 = seg_x0 + seg_w;
    const ImVec2 sz = ImGui::CalcTextSize(lbl.data(), lbl.data() + lbl.size());
    const float cx = std::max(seg_x0 + 3.0f * scale, seg_x0 + (seg_w - sz.x) * 0.5f);
    const float cy = pos.y + (h - sz.y) * 0.5f;
    const ImU32 txt_col = to_u32(is_sel ? c.text_primary : c.text_secondary);
    dl->PushClipRect(ImVec2(seg_x0 + 2.0f * scale, pos.y), ImVec2(seg_x1 - 2.0f * scale, pos.y + h),
                     true);
    dl->AddText(ImVec2(std::round(cx), std::round(cy)), txt_col, lbl.data(),
                lbl.data() + lbl.size());
    dl->PopClipRect();
  }

  ImGui::PopID();
  return changed;
}

bool proportional_tab_bar(const char* id, int* current_index,
                          std::span<const std::string_view> labels, float height) {
  if (current_index == nullptr || labels.empty()) {
    return false;
  }
  const auto& c = colors();
  const float scale = ImGui::GetStyle().FontScaleDpi;
  const float h = height * scale;
  const int count = static_cast<int>(labels.size());
  *current_index = std::clamp(*current_index, 0, count - 1);

  ScopedFont font_guard(TypeStyle::Subheadline);
  const float pad = 3.0f * scale;
  const float item_pad_x = 12.0f * scale;
  std::vector<float> seg_widths(static_cast<std::size_t>(count), 0.0f);
  float sum_w = 0.0f;
  for (int i = 0; i < count; ++i) {
    const auto lbl = labels[static_cast<std::size_t>(i)];
    const float tw = ImGui::CalcTextSize(lbl.data(), lbl.data() + lbl.size()).x;
    seg_widths[static_cast<std::size_t>(i)] = tw + item_pad_x * 2.0f;
    sum_w += seg_widths[static_cast<std::size_t>(i)];
  }
  const float avail_w = std::max(160.0f * scale, ImGui::GetContentRegionAvail().x);
  const float total_w = std::min(avail_w, sum_w + pad * 2.0f);
  const float shrink =
      (sum_w > 0.0f && (sum_w + pad * 2.0f) > total_w) ? ((total_w - pad * 2.0f) / sum_w) : 1.0f;
  std::vector<float> seg_x0(static_cast<std::size_t>(count), 0.0f);
  float cursor_x = pad;
  for (int i = 0; i < count; ++i) {
    seg_x0[static_cast<std::size_t>(i)] = cursor_x;
    seg_widths[static_cast<std::size_t>(i)] *= shrink;
    cursor_x += seg_widths[static_cast<std::size_t>(i)];
  }

  const ImVec2 pos = ImGui::GetCursorScreenPos();
  ImGui::PushID(id);
  ImGui::InvisibleButton("##ptab_track", ImVec2(total_w, h));
  const ImGuiID anim_x_id = ImGui::GetID("##ptab_ax");
  const ImGuiID anim_w_id = ImGui::GetID("##ptab_aw");
  const bool hovered = ImGui::IsItemHovered();
  const bool clicked = ImGui::IsItemClicked(ImGuiMouseButton_Left);
  if (hovered) {
    ImGui::SetMouseCursor(ImGuiMouseCursor_Hand);
  }

  bool changed = false;
  if (clicked && hovered) {
    const float rel_x = ImGui::GetIO().MousePos.x - pos.x;
    for (int i = 0; i < count; ++i) {
      const float x0 = seg_x0[static_cast<std::size_t>(i)];
      const float x1 = x0 + seg_widths[static_cast<std::size_t>(i)];
      if (rel_x >= x0 && rel_x <= x1) {
        if (i != *current_index) {
          *current_index = i;
          changed = true;
        }
        break;
      }
    }
  } else if (ImGui::IsItemFocused()) {
    if (ImGui::IsKeyPressed(ImGuiKey_LeftArrow) && *current_index > 0) {
      --(*current_index);
      changed = true;
    } else if (ImGui::IsKeyPressed(ImGuiKey_RightArrow) && *current_index < count - 1) {
      ++(*current_index);
      changed = true;
    }
  }

  const float target_x = seg_x0[static_cast<std::size_t>(*current_index)];
  const float target_w = seg_widths[static_cast<std::size_t>(*current_index)];
  const float cur_x = animate_float(anim_x_id, target_x, 20.0f);
  const float cur_w = animate_float(anim_w_id, target_w, 20.0f);
  const float track_rad = h * 0.5f;
  const float pill_rad = (h - pad * 2.0f) * 0.5f;

  ImDrawList* dl = ImGui::GetWindowDrawList();
  dl->AddRectFilled(pos, ImVec2(pos.x + total_w, pos.y + h), to_u32(c.control_bg), track_rad);
  draw_focus_ring(dl, pos, ImVec2(pos.x + total_w, pos.y + h), track_rad, scale);

  const ImVec2 pill_min(pos.x + cur_x, pos.y + pad);
  const ImVec2 pill_max(pill_min.x + cur_w, pos.y + h - pad);
  dl->AddRectFilled(ImVec2(pill_min.x, pill_min.y + 1.0f * scale),
                    ImVec2(pill_max.x, pill_max.y + 1.5f * scale), c.shadow_mid, pill_rad);
  dl->AddRectFilled(pill_min, pill_max, to_u32(c.segment_active_bg), pill_rad);
  dl->AddRect(pill_min, pill_max, to_u32(is_dark_theme() ? c.hairline_strong : c.hairline),
              pill_rad, 0, 1.0f);

  for (int i = 0; i < count; ++i) {
    const auto lbl = labels[static_cast<std::size_t>(i)];
    const bool is_sel = (i == *current_index);
    const float sx0 = pos.x + seg_x0[static_cast<std::size_t>(i)];
    const float sw = seg_widths[static_cast<std::size_t>(i)];
    const ImVec2 sz = ImGui::CalcTextSize(lbl.data(), lbl.data() + lbl.size());
    const float cx = std::max(sx0 + 3.0f * scale, sx0 + (sw - sz.x) * 0.5f);
    const float cy = pos.y + (h - sz.y) * 0.5f;
    dl->PushClipRect(ImVec2(sx0 + 2.0f * scale, pos.y), ImVec2(sx0 + sw - 2.0f * scale, pos.y + h),
                     true);
    dl->AddText(ImVec2(std::round(cx), std::round(cy)),
                to_u32(is_sel ? c.text_primary : c.text_secondary), lbl.data(),
                lbl.data() + lbl.size());
    dl->PopClipRect();
  }

  ImGui::PopID();
  return changed;
}

float measure_status_pill(std::string_view text, IconId icon, bool show_dot) {
  const float scale = ImGui::GetStyle().FontScaleDpi;
  ScopedFont font_guard(TypeStyle::Caption);
  const ImVec2 txt_sz = ImGui::CalcTextSize(text.data(), text.data() + text.size());
  const float lead_w =
      (icon != IconId::None) ? (13.0f * scale) : (show_dot ? (8.0f * scale) : 0.0f);
  const float lead_gap = (lead_w > 0.0f && !text.empty()) ? (6.0f * scale) : 0.0f;
  const float pad_x = 10.0f * scale;
  return pad_x * 2.0f + lead_w + lead_gap + txt_sz.x;
}

float status_pill_height() {
  const float scale = ImGui::GetStyle().FontScaleDpi;
  ScopedFont font_guard(TypeStyle::Caption);
  const float line_h = ImGui::GetTextLineHeight();
  return std::max(24.0f * scale, line_h + 8.0f * scale);
}

void status_pill(std::string_view text, StatusTone tone, IconId icon, bool show_dot) {
  const auto& c = colors();
  const float scale = ImGui::GetStyle().FontScaleDpi;
  ScopedFont font_guard(TypeStyle::Caption);

  // Read-only neutral telemetry uses a soft borderless tint so it stays distinct from buttons.
  ImVec4 bg = ImVec4(c.text_primary.x, c.text_primary.y, c.text_primary.z,
                     is_dark_theme() ? 0.085f : 0.055f);
  ImVec4 fg = c.text_secondary;
  ImVec4 dot_col = c.text_tertiary;

  switch (tone) {
  case StatusTone::Neutral:
    break;
  case StatusTone::Accent:
    bg = c.accent_soft;
    fg = c.accent_text;
    dot_col = c.accent;
    break;
  case StatusTone::Success:
    bg = c.success_soft;
    fg = c.success_text;
    dot_col = c.success;
    break;
  case StatusTone::Warning:
    bg = c.warning_soft;
    fg = c.warning_text;
    dot_col = c.warning;
    break;
  case StatusTone::Danger:
    bg = c.danger_soft;
    fg = c.danger_text;
    dot_col = c.danger;
    break;
  }

  const ImVec2 txt_sz = ImGui::CalcTextSize(text.data(), text.data() + text.size());
  const float lead_w =
      (icon != IconId::None) ? (13.0f * scale) : (show_dot ? (8.0f * scale) : 0.0f);
  const float lead_gap = (lead_w > 0.0f && !text.empty()) ? (6.0f * scale) : 0.0f;
  const float pad_x = 10.0f * scale;
  const float h = std::max(24.0f * scale, txt_sz.y + 8.0f * scale);
  const float w = pad_x * 2.0f + lead_w + lead_gap + txt_sz.x;

  const ImVec2 pos = ImGui::GetCursorScreenPos();
  ImGui::Dummy(ImVec2(w, h));
  ImDrawList* dl = ImGui::GetWindowDrawList();

  dl->AddRectFilled(pos, ImVec2(pos.x + w, pos.y + h), to_u32(bg), h * 0.5f);
  const float mid_y = pos.y + h * 0.5f;
  float x = pos.x + pad_x;
  if (icon != IconId::None) {
    draw_icon(dl, icon, ImVec2(x + lead_w * 0.5f, mid_y), 12.0f * scale, to_u32(fg), 1.6f);
    x += lead_w + lead_gap;
  } else if (show_dot) {
    dl->AddCircleFilled(ImVec2(x + 3.5f * scale, mid_y), 3.5f * scale, to_u32(dot_col), 12);
    x += lead_w + lead_gap;
  }
  if (!text.empty()) {
    dl->AddText(ImVec2(std::round(x), std::round(mid_y - txt_sz.y * 0.5f)), to_u32(fg), text.data(),
                text.data() + text.size());
  }
}

float measure_piano_key_hint_badge(std::string_view key_text, bool force_show) {
  if (key_text.empty() || (!force_show && !show_piano_key_hints())) {
    return 0.0f;
  }
  const float scale = ImGui::GetStyle().FontScaleDpi;
  return measure_keycap(key_text, scale).width;
}

void piano_key_hint_badge(std::string_view key_text, bool force_show) {
  if (key_text.empty() || (!force_show && !show_piano_key_hints())) {
    return;
  }
  const float scale = ImGui::GetStyle().FontScaleDpi;
  const KeyCapMetrics kc = measure_keycap(key_text, scale);
  const ImVec2 pos = ImGui::GetCursorScreenPos();
  ImGui::Dummy(ImVec2(kc.width, kc.height));
  draw_keycap_box(ImGui::GetWindowDrawList(), pos, kc, key_text, false, scale);
}

void vspace(float px) {
  const float scale = ImGui::GetStyle().FontScaleDpi;
  const float dy = px * scale;
  if (dy <= 0.0f) {
    return;
  }
  ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, ImVec2(0.0f, 0.0f));
  ImGui::Dummy(ImVec2(0.0f, dy));
  ImGui::PopStyleVar();
}

void ensure_cursor_y(float min_y) {
  const float cur_y = ImGui::GetCursorPosY();
  if (min_y > cur_y) {
    ImGui::Dummy(ImVec2(0.0f, min_y - cur_y));
  }
}

float row_center_y(float row_y, float row_h, float item_h) noexcept {
  return row_y + std::max(0.0f, (row_h - item_h) * 0.5f);
}

float previous_item_right_x() {
  return ImGui::GetItemRectMax().x - ImGui::GetWindowPos().x + ImGui::GetScrollX();
}

float content_right_x() {
  return ImGui::GetWindowContentRegionMax().x;
}

bool place_right_aligned_or_wrap(float right_w, float gap) {
  const float scale = ImGui::GetStyle().FontScaleDpi;
  const float prev_end = previous_item_right_x();
  const float row_right = content_right_x();
  if (prev_end + gap * scale + right_w <= row_right + 0.5f) {
    ImGui::SameLine();
    ImGui::SetCursorPosX(std::max(prev_end + gap * scale, row_right - right_w));
    return true;
  }
  return false;
}

bool same_line_or_wrap(float item_w, float gap) {
  const float scale = ImGui::GetStyle().FontScaleDpi;
  const float prev_end = previous_item_right_x();
  const float row_right = content_right_x();
  if (prev_end + gap * scale + item_w <= row_right + 0.5f) {
    ImGui::SameLine(0.0f, gap * scale);
    return true;
  }
  return false;
}

void text_wrapped_colored(ImVec4 color, std::string_view text) {
  ImGui::PushStyleColor(ImGuiCol_Text, color);
  ImGui::TextWrapped("%.*s", static_cast<int>(text.size()), text.data());
  ImGui::PopStyleColor();
}

void progress_bar_capsule(float fraction, ImVec2 size, ImVec4 fill_color) {
  const auto& c = colors();
  const float f = std::clamp(fraction, 0.0f, 1.0f);
  const ImVec2 pos = ImGui::GetCursorScreenPos();
  const float w = (size.x <= 0.0f) ? ImGui::GetContentRegionAvail().x : size.x;
  const float h = size.y;
  ImGui::Dummy(ImVec2(w, h));

  ImDrawList* dl = ImGui::GetWindowDrawList();
  const float r = h * 0.5f;
  dl->AddRectFilled(pos, ImVec2(pos.x + w, pos.y + h), to_u32(c.control_bg), r);
  if (f > 0.005f) {
    const float fw = std::max(h, w * f);
    dl->AddRectFilled(pos, ImVec2(pos.x + std::min(w, fw), pos.y + h), to_u32(fill_color), r);
  }
}

void progress_ring(ImDrawList* dl, ImVec2 center, float radius, float thickness, float fraction,
                   ImU32 track_col, ImU32 fill_col) {
  if (dl == nullptr || radius <= 1.0f) {
    return;
  }
  const float f = std::clamp(fraction, 0.0f, 1.0f);
  dl->AddCircle(center, radius, track_col, 48, thickness);
  if (f > 0.001f) {
    constexpr float kStart = -1.5707963f; // 12 o'clock
    const float end = kStart + f * 6.2831853f;
    dl->PathClear();
    dl->PathArcTo(center, radius, kStart, end, std::max(12, static_cast<int>(f * 48.0f)));
    dl->PathStroke(fill_col, 0, thickness);
    // Rounded end caps
    const float cap_r = thickness * 0.5f;
    dl->AddCircleFilled(
        ImVec2(center.x + std::cos(kStart) * radius, center.y + std::sin(kStart) * radius), cap_r,
        fill_col, 12);
    dl->AddCircleFilled(
        ImVec2(center.x + std::cos(end) * radius, center.y + std::sin(end) * radius), cap_r,
        fill_col, 12);
  }
}

bool sidebar_nav_item(const char* id, const char* label, IconId icon, bool selected,
                      const char* badge_text, bool pulse_dot, const char* key_hint) {
  const auto& c = colors();
  const float scale = ImGui::GetStyle().FontScaleDpi;
  const float w = ImGui::GetContentRegionAvail().x;
  const float h = 34.0f * scale;
  const ImVec2 pos = ImGui::GetCursorScreenPos();

  const bool clicked = ImGui::InvisibleButton(id, ImVec2(w, h));
  const bool hovered = ImGui::IsItemHovered();
  if (hovered) {
    ImGui::SetMouseCursor(ImGuiMouseCursor_Hand);
  }
  const float hover_t = animate_float(ImGui::GetItemID(), hovered ? 1.0f : 0.0f, 18.0f);

  ImDrawList* dl = ImGui::GetWindowDrawList();
  const float rad = 8.5f * scale;

  if (selected) {
    dl->AddRectFilled(pos, ImVec2(pos.x + w, pos.y + h), to_u32(c.accent_soft), rad);
    // Crisp macOS / Linear leading accent bar
    const float bar_h = 16.0f * scale;
    const float bar_w = 3.0f * scale;
    const float bar_y = pos.y + (h - bar_h) * 0.5f;
    dl->AddRectFilled(ImVec2(pos.x + 2.0f * scale, bar_y),
                      ImVec2(pos.x + 2.0f * scale + bar_w, bar_y + bar_h), to_u32(c.accent),
                      bar_w * 0.5f);
  } else if (hover_t > 0.01f) {
    const float a = (is_dark_theme() ? 0.10f : 0.055f) * hover_t;
    dl->AddRectFilled(pos, ImVec2(pos.x + w, pos.y + h), with_alpha(c.text_primary, a), rad);
  }
  draw_focus_ring(dl, pos, ImVec2(pos.x + w, pos.y + h), rad, scale);

  const float mid_y = pos.y + h * 0.5f;
  const ImU32 icon_col = to_u32(selected ? c.accent_text : c.text_secondary);
  const ImU32 txt_col = to_u32(selected ? c.accent_text : c.text_primary);

  draw_icon(dl, icon, ImVec2(pos.x + 17.0f * scale, mid_y), 15.0f * scale, icon_col, 1.65f);

  float right_cursor_x = pos.x + w - 8.0f * scale;
  if (badge_text != nullptr && badge_text[0] != '\0') {
    ScopedFont cap_guard(TypeStyle::Caption);
    const ImVec2 bsz = ImGui::CalcTextSize(badge_text);
    const float bh = 18.0f * scale;
    const float bw = std::max(bh, bsz.x + 11.0f * scale);
    const ImVec2 bmin(right_cursor_x - bw, mid_y - bh * 0.5f);
    const ImVec2 bmax(bmin.x + bw, bmin.y + bh);
    dl->AddRectFilled(bmin, bmax, to_u32(selected ? c.accent : c.control_bg), bh * 0.5f);
    dl->AddText(ImVec2(std::round(bmin.x + (bw - bsz.x) * 0.5f), std::round(mid_y - bsz.y * 0.5f)),
                to_u32(selected ? c.text_on_accent : c.text_secondary), badge_text);
    right_cursor_x = bmin.x - 6.0f * scale;
  } else if (pulse_dot) {
    dl->AddCircleFilled(ImVec2(pos.x + w - 14.0f * scale, mid_y), 4.0f * scale, to_u32(c.success),
                        12);
    right_cursor_x = pos.x + w - 24.0f * scale;
  }

  const std::string_view hint_sv = (key_hint != nullptr && show_piano_key_hints())
                                       ? std::string_view(key_hint)
                                       : std::string_view{};
  if (!hint_sv.empty()) {
    const KeyCapMetrics kc = measure_keycap(hint_sv, scale);
    const float kx = right_cursor_x - kc.width;
    const float ky = mid_y - kc.height * 0.5f;
    draw_keycap_box(dl, ImVec2(std::round(kx), std::round(ky)), kc, hint_sv, false, scale);
    right_cursor_x = kx - 6.0f * scale;
  }

  {
    const float label_x = pos.x + 34.0f * scale;
    dl->PushClipRect(ImVec2(label_x, pos.y), ImVec2(std::max(label_x, right_cursor_x), pos.y + h),
                     true);
    ScopedFont font_guard(selected ? TypeStyle::Headline : TypeStyle::Body);
    const ImVec2 sz = ImGui::CalcTextSize(label);
    dl->AddText(ImVec2(std::round(label_x), std::round(mid_y - sz.y * 0.5f)), txt_col, label);
    dl->PopClipRect();
  }

  return clicked;
}

void hairline_separator(float vertical_pad) {
  const float scale = ImGui::GetStyle().FontScaleDpi;
  const float pad = vertical_pad * scale;
  const float w = ImGui::GetContentRegionAvail().x;
  const ImVec2 pos = ImGui::GetCursorScreenPos();
  ImGui::Dummy(ImVec2(w, pad * 2.0f + 1.0f));
  const float y = std::round(pos.y + pad);
  ImGui::GetWindowDrawList()->AddLine(ImVec2(pos.x, y), ImVec2(pos.x + w, y),
                                      to_u32(colors().hairline), 1.0f);
}

void section_kicker(const char* label) {
  if (label == nullptr || label[0] == '\0') {
    return;
  }
  const float scale = ImGui::GetStyle().FontScaleDpi;
  ScopedFont font_guard(TypeStyle::Caption);
  const float track = 0.45f * scale;
  const std::string_view sv(label);
  const float line_h = ImGui::GetTextLineHeight();
  const ImVec2 p0 = ImGui::GetCursorScreenPos();
  ImDrawList* dl = ImGui::GetWindowDrawList();
  const ImU32 col = to_u32(colors().text_tertiary);

  // Measure tracked width cleanly across UTF-8 glyphs
  float x = 0.0f;
  const char* ptr = sv.data();
  const char* end = sv.data() + sv.size();
  while (ptr < end) {
    const char* next = ptr + 1;
    while (next < end && (static_cast<unsigned char>(*next) & 0xC0U) == 0x80U) {
      ++next;
    }
    const float gw = ImGui::CalcTextSize(ptr, next).x;
    dl->AddText(ImVec2(std::round(p0.x + x), std::round(p0.y)), col, ptr, next);
    x += gw + (next < end ? track : 0.0f);
    ptr = next;
  }
  ImGui::Dummy(ImVec2(x, line_h));
}

bool begin_modal_sheet(const char* backdrop_id, const char* window_id, bool& is_open,
                       float max_width, float max_height, float dark_dim_alpha,
                       float light_dim_alpha) {
  if (!is_open) {
    return false;
  }

  const auto& c = colors();
  const float scale = ImGui::GetStyle().FontScaleDpi;
  const ImGuiViewport* vp = ImGui::GetMainViewport();

  const float modal_w = std::min(max_width * scale, vp->WorkSize.x - 48.0f * scale);
  const float modal_h = std::min(max_height * scale, vp->WorkSize.y - 48.0f * scale);
  const ImVec2 modal_pos(vp->WorkPos.x + (vp->WorkSize.x - modal_w) * 0.5f,
                         vp->WorkPos.y + (vp->WorkSize.y - modal_h) * 0.5f);

  ImGui::SetNextWindowPos(vp->WorkPos, ImGuiCond_Always);
  ImGui::SetNextWindowSize(vp->WorkSize, ImGuiCond_Always);
  ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(0.0f, 0.0f));
  ImGui::PushStyleVar(ImGuiStyleVar_WindowBorderSize, 0.0f);
  ImGui::PushStyleVar(ImGuiStyleVar_WindowRounding, 0.0f);
  ImGui::PushStyleColor(
      ImGuiCol_WindowBg,
      ImVec4(0.0f, 0.0f, 0.0f, is_dark_theme() ? dark_dim_alpha : light_dim_alpha));
  constexpr auto kDimFlags =
      static_cast<ImGuiWindowFlags>(static_cast<unsigned>(ImGuiWindowFlags_NoDecoration) |
                                    static_cast<unsigned>(ImGuiWindowFlags_NoMove) |
                                    static_cast<unsigned>(ImGuiWindowFlags_NoResize) |
                                    static_cast<unsigned>(ImGuiWindowFlags_NoSavedSettings) |
                                    static_cast<unsigned>(ImGuiWindowFlags_NoFocusOnAppearing));
  if (ImGui::Begin(backdrop_id, nullptr, kDimFlags)) {
    draw_card_shadow(ImGui::GetWindowDrawList(), modal_pos,
                     ImVec2(modal_pos.x + modal_w, modal_pos.y + modal_h), 18.0f * scale, 1.8f);
    if (ImGui::IsWindowHovered() && ImGui::IsMouseClicked(ImGuiMouseButton_Left)) {
      is_open = false;
    }
  }
  ImGui::End();
  ImGui::PopStyleColor();
  ImGui::PopStyleVar(3);

  ImGui::SetNextWindowPos(modal_pos, ImGuiCond_Always);
  ImGui::SetNextWindowSize(ImVec2(modal_w, modal_h), ImGuiCond_Always);

  ImGui::PushStyleVar(ImGuiStyleVar_WindowRounding, 18.0f * scale);
  ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(24.0f * scale, 20.0f * scale));
  ImGui::PushStyleVar(ImGuiStyleVar_WindowBorderSize, 1.0f);
  ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, ImVec2(8.0f * scale, 8.0f * scale));
  ImGui::PushStyleColor(ImGuiCol_WindowBg, c.card_elevated_bg);
  ImGui::PushStyleColor(ImGuiCol_Border, c.hairline_strong);

  constexpr auto kModalFlags =
      static_cast<ImGuiWindowFlags>(static_cast<unsigned>(ImGuiWindowFlags_NoTitleBar) |
                                    static_cast<unsigned>(ImGuiWindowFlags_NoResize) |
                                    static_cast<unsigned>(ImGuiWindowFlags_NoMove) |
                                    static_cast<unsigned>(ImGuiWindowFlags_NoSavedSettings));
  if (!ImGui::Begin(window_id, nullptr, kModalFlags)) {
    end_modal_sheet(is_open);
    return false;
  }
  // Subtle top specular highlight along modal sheet edge
  {
    ImDrawList* dl = ImGui::GetWindowDrawList();
    const float rad = 18.0f * scale;
    const float inset = std::min(rad * 0.72f, modal_w * 0.25f);
    if (modal_w > inset * 2.0f + 4.0f) {
      dl->AddLine(ImVec2(modal_pos.x + inset, modal_pos.y + 1.0f),
                  ImVec2(modal_pos.x + modal_w - inset, modal_pos.y + 1.0f), to_u32(c.specular_top),
                  1.0f);
    }
  }
  return true;
}

void end_modal_sheet(bool& is_open) {
  ImGui::End();
  ImGui::PopStyleColor(2);
  ImGui::PopStyleVar(4);
  if (ImGui::IsKeyPressed(ImGuiKey_Escape)) {
    is_open = false;
  }
}

std::string prettify_arrows(std::string_view text) {
  std::string out;
  out.reserve(text.size() + 8U);
  for (std::size_t i = 0; i < text.size(); ++i) {
    if (i + 1U < text.size() && text[i] == '-' && text[i + 1U] == '>') {
      out += "\xE2\x86\x92";
      ++i;
    } else {
      out.push_back(text[i]);
    }
  }
  return out;
}

void copy_to_buf(std::span<char> dst, std::string_view src) noexcept {
  if (dst.empty()) {
    return;
  }
  const std::size_t n = std::min(dst.size() - 1U, src.size());
  std::ranges::copy(src.substr(0, n), dst.begin());
  dst[n] = '\0';
}

} // namespace selfano::ui
