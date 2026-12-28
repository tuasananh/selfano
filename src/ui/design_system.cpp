#include "ui/design_system.hpp"

#include "ui/font_loader.hpp"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <unordered_map>

namespace selfano::ui {

namespace {

[[nodiscard]] DesignSystemContext& g_ds() noexcept {
  static DesignSystemContext ctx{};
  return ctx;
}
std::unordered_map<ImGuiID, float> g_anim_values{};
float g_frame_dt_sec{1.0f / 60.0f};

[[nodiscard]] constexpr ImVec4 rgba(int r, int g, int b, float a = 1.0f) noexcept {
  return {static_cast<float>(r) / 255.0f, static_cast<float>(g) / 255.0f,
          static_cast<float>(b) / 255.0f, a};
}

[[nodiscard]] ThemeColors make_light_colors() noexcept {
  return ThemeColors{
      .canvas_bg = rgba(246, 245, 241, 1.0f),        // #F6F5F1 warm studio alabaster
      .sidebar_bg = rgba(239, 236, 230, 1.0f),       // #EFECE6 warm linen stone
      .card_bg = rgba(255, 255, 255, 1.0f),          // #FFFFFF pure paper card
      .card_elevated_bg = rgba(255, 255, 255, 1.0f), // #FFFFFF floating popover/modal
      .card_nested_bg = rgba(246, 244, 239, 1.0f),   // #F6F4EF subtle inset card surface
      .control_bg = rgba(235, 232, 226, 1.0f),       // #EBE8E2 warm stone control
      .control_hover_bg = rgba(225, 222, 214, 1.0f),
      .control_active_bg = rgba(213, 209, 200, 1.0f),
      .segment_active_bg = rgba(255, 255, 255, 1.0f),
      .hairline = rgba(28, 25, 23, 0.085f),
      .hairline_strong = rgba(28, 25, 23, 0.16f),
      .specular_top = rgba(255, 255, 255, 0.88f),

      .text_primary = rgba(28, 27, 25, 1.0f),    // #1C1B19 warm charcoal
      .text_secondary = rgba(95, 92, 86, 1.0f),  // #5F5C56 (>= 6.4:1 on white)
      .text_tertiary = rgba(110, 106, 99, 1.0f), // #6E6A63 (>= 5.0:1 WCAG AA on white)
      .text_on_accent = rgba(255, 255, 255, 1.0f),

      .accent = rgba(26, 110, 240, 1.0f), // #1A6EF0 Steinway cobalt
      .accent_hover = rgba(20, 94, 212, 1.0f),
      .accent_active = rgba(15, 79, 184, 1.0f),
      .accent_text = rgba(13, 85, 196, 1.0f), // #0D55C4 (>= 6.2:1 on light / accent_soft)
      .accent_soft = rgba(26, 110, 240, 0.11f),

      .success = rgba(34, 181, 76, 1.0f),
      .success_btn = rgba(26, 138, 60, 1.0f), // #1A8A3C (>= 4.6:1 WCAG AA with white text)
      .success_btn_hover = rgba(20, 118, 50, 1.0f),
      .success_text = rgba(18, 116, 48, 1.0f),
      .success_soft = rgba(34, 181, 76, 0.13f),

      .warning = rgba(234, 138, 0, 1.0f),
      .warning_text = rgba(154, 78, 0, 1.0f),
      .warning_soft = rgba(234, 138, 0, 0.13f),

      .danger = rgba(235, 56, 48, 1.0f),
      .danger_text = rgba(186, 26, 20, 1.0f),
      .danger_soft = rgba(235, 56, 48, 0.11f),

      .indigo = rgba(91, 84, 214, 1.0f),
      .indigo_soft = rgba(91, 84, 214, 0.12f),

      .teal = rgba(13, 148, 136, 1.0f),
      .teal_soft = rgba(13, 148, 136, 0.12f),

      .shadow_outer = IM_COL32(28, 25, 23, 7),
      .shadow_mid = IM_COL32(28, 25, 23, 11),
      .shadow_inner = IM_COL32(28, 25, 23, 16),
  };
}

[[nodiscard]] ThemeColors make_dark_colors() noexcept {
  return ThemeColors{
      .canvas_bg = rgba(18, 18, 21, 1.0f),        // #121215 deep obsidian studio
      .sidebar_bg = rgba(24, 24, 28, 1.0f),       // #18181C elevated sidebar
      .card_bg = rgba(31, 31, 36, 1.0f),          // #1F1F24 surface L1
      .card_elevated_bg = rgba(39, 39, 45, 1.0f), // #27272D surface L2 (modals/popovers)
      .card_nested_bg = rgba(46, 46, 54, 1.0f),   // #2E2E36 lifted nested sub-cards
      .control_bg = rgba(43, 43, 50, 1.0f),       // #2B2B32 control track
      .control_hover_bg = rgba(54, 54, 63, 1.0f),
      .control_active_bg = rgba(66, 66, 77, 1.0f),
      .segment_active_bg = rgba(64, 64, 75, 1.0f), // #40404B clearly elevated over control_bg
      .hairline = rgba(255, 255, 255, 0.085f),
      .hairline_strong = rgba(255, 255, 255, 0.16f),
      .specular_top = rgba(255, 255, 255, 0.095f), // Linear-style top rim highlight

      .text_primary = rgba(243, 242, 238, 1.0f),   // #F3F2EE warm off-white (zero halation)
      .text_secondary = rgba(166, 165, 173, 1.0f), // #A6A5AD
      .text_tertiary = rgba(146, 146, 156, 1.0f),  // #92929C (>= 5.1:1 WCAG AA on #1F1F24)
      .text_on_accent = rgba(255, 255, 255, 1.0f),

      .accent = rgba(46, 139, 255, 1.0f), // #2E8BFF luminous studio cobalt
      .accent_hover = rgba(72, 154, 255, 1.0f),
      .accent_active = rgba(26, 118, 235, 1.0f),
      .accent_text = rgba(132, 196, 255, 1.0f), // #84C4FF (>= 8.3:1 on dark, crisp on SoftAccent)
      .accent_soft = rgba(46, 139, 255, 0.24f),

      .success = rgba(48, 209, 88, 1.0f),
      .success_btn = rgba(34, 158, 70, 1.0f),
      .success_btn_hover = rgba(42, 176, 80, 1.0f),
      .success_text = rgba(86, 226, 134, 1.0f),
      .success_soft = rgba(48, 209, 88, 0.17f),

      .warning = rgba(255, 162, 24, 1.0f),
      .warning_text = rgba(255, 190, 88, 1.0f),
      .warning_soft = rgba(255, 162, 24, 0.17f),

      .danger = rgba(255, 75, 66, 1.0f),
      .danger_text = rgba(255, 134, 126, 1.0f),
      .danger_soft = rgba(255, 75, 66, 0.17f),

      .indigo = rgba(154, 152, 255, 1.0f),
      .indigo_soft = rgba(132, 128, 248, 0.21f),

      .teal = rgba(45, 212, 191, 1.0f),
      .teal_soft = rgba(45, 212, 191, 0.18f),

      .shadow_outer = IM_COL32(0, 0, 0, 28),
      .shadow_mid = IM_COL32(0, 0, 0, 40),
      .shadow_inner = IM_COL32(0, 0, 0, 56),
  };
}

void apply_imgui_style(const ThemeColors& c, float dpi_scale) {
  ImGuiStyle style{};
  style.Alpha = 1.0f;
  style.DisabledAlpha = 0.45f;

  style.WindowPadding = ImVec2(14.0f, 14.0f);
  style.FramePadding = ImVec2(11.0f, 6.5f);
  style.CellPadding = ImVec2(8.0f, 6.0f);
  style.ItemSpacing = ImVec2(10.0f, 8.0f);
  style.ItemInnerSpacing = ImVec2(6.0f, 5.0f);
  style.ScrollbarSize = 10.0f;
  style.GrabMinSize = 12.0f;

  style.WindowBorderSize = 0.0f;
  style.ChildBorderSize = 1.0f;
  style.PopupBorderSize = 1.0f;
  style.FrameBorderSize = 0.0f;
  style.TabBorderSize = 0.0f;

  style.WindowRounding = 0.0f;
  style.ChildRounding = 14.0f;
  style.FrameRounding = 8.0f;
  style.PopupRounding = 12.0f;
  style.ScrollbarRounding = 9.0f;
  style.GrabRounding = 8.0f;
  style.TabRounding = 8.0f;

  style.WindowTitleAlign = ImVec2(0.0f, 0.5f);
  style.ButtonTextAlign = ImVec2(0.5f, 0.5f);
  style.SelectableTextAlign = ImVec2(0.0f, 0.5f);
  style.SeparatorTextBorderSize = 1.0f;

  ImVec4* col = style.Colors;
  col[ImGuiCol_Text] = c.text_primary;
  col[ImGuiCol_TextDisabled] = c.text_secondary;
  col[ImGuiCol_WindowBg] = c.canvas_bg;
  col[ImGuiCol_ChildBg] = ImVec4(0.0f, 0.0f, 0.0f, 0.0f);
  col[ImGuiCol_PopupBg] = c.card_elevated_bg;
  col[ImGuiCol_Border] = c.hairline;
  col[ImGuiCol_BorderShadow] = ImVec4(0.0f, 0.0f, 0.0f, 0.0f);

  col[ImGuiCol_FrameBg] = c.control_bg;
  col[ImGuiCol_FrameBgHovered] = c.control_hover_bg;
  col[ImGuiCol_FrameBgActive] = c.control_active_bg;

  col[ImGuiCol_TitleBg] = c.sidebar_bg;
  col[ImGuiCol_TitleBgActive] = c.sidebar_bg;
  col[ImGuiCol_TitleBgCollapsed] = c.sidebar_bg;
  col[ImGuiCol_MenuBarBg] = c.sidebar_bg;

  col[ImGuiCol_ScrollbarBg] = ImVec4(0.0f, 0.0f, 0.0f, 0.0f);
  col[ImGuiCol_ScrollbarGrab] =
      ImVec4(c.text_tertiary.x, c.text_tertiary.y, c.text_tertiary.z, 0.35f);
  col[ImGuiCol_ScrollbarGrabHovered] =
      ImVec4(c.text_secondary.x, c.text_secondary.y, c.text_secondary.z, 0.55f);
  col[ImGuiCol_ScrollbarGrabActive] =
      ImVec4(c.text_secondary.x, c.text_secondary.y, c.text_secondary.z, 0.78f);

  col[ImGuiCol_CheckMark] = c.accent;
  col[ImGuiCol_SliderGrab] = c.accent;
  col[ImGuiCol_SliderGrabActive] = c.accent_active;

  col[ImGuiCol_Button] = c.control_bg;
  col[ImGuiCol_ButtonHovered] = c.control_hover_bg;
  col[ImGuiCol_ButtonActive] = c.control_active_bg;

  col[ImGuiCol_Header] = c.accent_soft;
  col[ImGuiCol_HeaderHovered] = ImVec4(c.accent.x, c.accent.y, c.accent.z,
                                       g_ds().active_theme == AppTheme::Dark ? 0.28f : 0.16f);
  col[ImGuiCol_HeaderActive] = ImVec4(c.accent.x, c.accent.y, c.accent.z,
                                      g_ds().active_theme == AppTheme::Dark ? 0.38f : 0.24f);

  col[ImGuiCol_Separator] = c.hairline;
  col[ImGuiCol_SeparatorHovered] = c.accent;
  col[ImGuiCol_SeparatorActive] = c.accent_active;

  col[ImGuiCol_ResizeGrip] = ImVec4(0.0f, 0.0f, 0.0f, 0.0f);
  col[ImGuiCol_ResizeGripHovered] = c.accent_soft;
  col[ImGuiCol_ResizeGripActive] = c.accent;

  col[ImGuiCol_Tab] = c.control_bg;
  col[ImGuiCol_TabHovered] = c.control_hover_bg;
  col[ImGuiCol_TabSelected] = c.accent;
  col[ImGuiCol_TabSelectedOverline] = ImVec4(0.0f, 0.0f, 0.0f, 0.0f);
  col[ImGuiCol_TabDimmed] = c.control_bg;
  col[ImGuiCol_TabDimmedSelected] = c.control_hover_bg;

  col[ImGuiCol_PlotLines] = c.accent;
  col[ImGuiCol_PlotLinesHovered] = c.accent_hover;
  col[ImGuiCol_PlotHistogram] = c.accent;
  col[ImGuiCol_PlotHistogramHovered] = c.accent_hover;

  col[ImGuiCol_TableHeaderBg] = ImVec4(0.0f, 0.0f, 0.0f, 0.0f);
  col[ImGuiCol_TableBorderStrong] = c.hairline;
  col[ImGuiCol_TableBorderLight] = c.hairline;
  col[ImGuiCol_TableRowBg] = ImVec4(0.0f, 0.0f, 0.0f, 0.0f);
  col[ImGuiCol_TableRowBgAlt] =
      ImVec4(c.text_primary.x, c.text_primary.y, c.text_primary.z, 0.025f);

  col[ImGuiCol_TextSelectedBg] = c.accent_soft;
  col[ImGuiCol_DragDropTarget] = c.accent;
  col[ImGuiCol_NavCursor] = c.accent;
  col[ImGuiCol_NavWindowingHighlight] = c.accent;
  col[ImGuiCol_NavWindowingDimBg] = rgba(0, 0, 0, 0.25f);
  col[ImGuiCol_ModalWindowDimBg] = rgba(0, 0, 0, 0.40f);

  style.ScaleAllSizes(dpi_scale);
  style.FontScaleDpi = dpi_scale;
  ImGui::GetStyle() = style;
}

} // namespace

void init_design_system(const AppFonts& fonts, AppTheme theme, float dpi_scale, float ui_zoom) {
  auto& ctx = g_ds();
  ctx.fonts = fonts;
  ctx.dpi_scale = (dpi_scale > 0.0f) ? dpi_scale : 1.0f;
  ctx.ui_zoom = std::clamp(ui_zoom, kMinUiZoom, kMaxUiZoom);
  set_app_theme(theme);
}

void set_app_theme(AppTheme theme) {
  auto& ctx = g_ds();
  ctx.active_theme = theme;
  ctx.colors = (theme == AppTheme::Dark) ? make_dark_colors() : make_light_colors();
  apply_imgui_style(ctx.colors, ctx.dpi_scale * ctx.ui_zoom);
}

void set_ui_zoom(float zoom) {
  auto& ctx = g_ds();
  const float snapped = std::round(std::clamp(zoom, kMinUiZoom, kMaxUiZoom) * 20.0f) / 20.0f;
  if (std::abs(snapped - ctx.ui_zoom) < 0.001f) {
    return;
  }
  ctx.ui_zoom = snapped;
  apply_imgui_style(ctx.colors, ctx.dpi_scale * ctx.ui_zoom);
}

void adjust_ui_zoom(float delta) {
  set_ui_zoom(g_ds().ui_zoom + delta);
}

void reset_ui_zoom() {
  set_ui_zoom(1.0f);
}

void set_show_piano_key_hints(bool show) noexcept {
  g_ds().show_piano_key_hints = show;
}

const DesignSystemContext& ds() noexcept {
  return g_ds();
}

const ThemeColors& colors() noexcept {
  return g_ds().colors;
}

AppTheme active_theme() noexcept {
  return g_ds().active_theme;
}

bool is_dark_theme() noexcept {
  return g_ds().active_theme == AppTheme::Dark;
}

float ui_zoom() noexcept {
  return g_ds().ui_zoom;
}

float effective_ui_scale() noexcept {
  const auto& ctx = g_ds();
  return ctx.dpi_scale * ctx.ui_zoom;
}

bool show_piano_key_hints() noexcept {
  return g_ds().show_piano_key_hints;
}

ImU32 to_u32(ImVec4 c) noexcept {
  return ImGui::ColorConvertFloat4ToU32(c);
}

ImU32 with_alpha(ImVec4 c, float alpha) noexcept {
  c.w = std::clamp(alpha, 0.0f, 1.0f);
  return ImGui::ColorConvertFloat4ToU32(c);
}

float type_base_size(TypeStyle style) noexcept {
  switch (style) {
  case TypeStyle::LargeTitle:
    return 28.0f;
  case TypeStyle::Title:
    return 20.0f;
  case TypeStyle::Title2:
    return 17.5f;
  case TypeStyle::Headline:
    return 15.0f;
  case TypeStyle::Body:
    return 14.5f;
  case TypeStyle::Subheadline:
    return 13.0f;
  case TypeStyle::Caption:
    return 11.5f;
  case TypeStyle::HeroNumber:
    return 30.0f;
  }
  return 14.5f;
}

bool type_is_semibold(TypeStyle style) noexcept {
  switch (style) {
  case TypeStyle::LargeTitle:
  case TypeStyle::Title:
  case TypeStyle::Title2:
  case TypeStyle::Headline:
  case TypeStyle::Caption:
  case TypeStyle::HeroNumber:
    return true;
  case TypeStyle::Body:
  case TypeStyle::Subheadline:
    return false;
  }
  return false;
}

ImFont* font_for_style(TypeStyle style) noexcept {
  const auto& ctx = g_ds();
  if (type_is_semibold(style) && ctx.fonts.ui_semibold != nullptr) {
    return ctx.fonts.ui_semibold;
  }
  return ctx.fonts.ui_regular;
}

float draw_font_size(float unscaled_px) noexcept {
  const float scale = ImGui::GetStyle().FontScaleDpi;
  return unscaled_px * ((scale > 0.0f) ? scale : 1.0f);
}

ScopedFont::ScopedFont(TypeStyle style) {
  ImFont* f = font_for_style(style);
  if (f != nullptr) {
    ImGui::PushFont(f, type_base_size(style));
    pushed_ = true;
  }
}

ScopedFont::ScopedFont(ImFont* font, float unscaled_px) {
  if (font != nullptr) {
    ImGui::PushFont(font, unscaled_px);
    pushed_ = true;
  }
}

ScopedFont::~ScopedFont() {
  if (pushed_) {
    ImGui::PopFont();
  }
}

void draw_card_shadow(ImDrawList* dl, ImVec2 min, ImVec2 max, float rounding, float intensity) {
  if (dl == nullptr || intensity <= 0.0f) {
    return;
  }
  auto scale_col = [intensity](ImU32 col) -> ImU32 {
    const std::uint32_t a = (col >> IM_COL32_A_SHIFT) & 0xFFU;
    const std::uint32_t sa =
        static_cast<std::uint32_t>(std::clamp(static_cast<float>(a) * intensity, 0.0f, 255.0f));
    return (col & ~(0xFFU << IM_COL32_A_SHIFT)) | (sa << IM_COL32_A_SHIFT);
  };
  const auto& c = g_ds().colors;
  dl->AddRectFilled(ImVec2(min.x - 1.0f, min.y + 3.0f), ImVec2(max.x + 1.0f, max.y + 7.0f),
                    scale_col(c.shadow_outer), rounding + 3.0f);
  dl->AddRectFilled(ImVec2(min.x, min.y + 2.0f), ImVec2(max.x, max.y + 4.0f),
                    scale_col(c.shadow_mid), rounding + 1.5f);
  dl->AddRectFilled(ImVec2(min.x, min.y + 1.0f), ImVec2(max.x, max.y + 2.0f),
                    scale_col(c.shadow_inner), rounding + 0.5f);
}

void begin_design_system_frame(float dt_sec) {
  g_frame_dt_sec = std::clamp(dt_sec, 0.001f, 0.1f);
}

float animate_float(ImGuiID id, float target, float speed) {
  auto it = g_anim_values.find(id);
  if (it == g_anim_values.end()) {
    g_anim_values.emplace(id, target);
    return target;
  }
  const float alpha = 1.0f - std::exp(-speed * g_frame_dt_sec);
  it->second += (target - it->second) * alpha;
  if (std::abs(target - it->second) < 0.002f) {
    it->second = target;
  }
  return it->second;
}

} // namespace selfano::ui
