#pragma once

#include "ui/icons.hpp"

#include "imgui.h"

#include <cstdint>
#include <span>
#include <string>
#include <string_view>

namespace selfano::ui {

enum class ButtonTone : std::uint8_t {
  Primary = 0,          // Solid Apple Blue
  Success = 1,          // Solid Apple Emerald
  Secondary = 2,        // Subtle elevated gray control fill
  SoftAccent = 3,       // Soft translucent blue tint
  Ghost = 4,            // Transparent until hovered
  Destructive = 5,      // Soft coral tint
  Warning = 6,          // Soft amber tint
  DestructiveGhost = 7, // Destructive text and icon with a transparent resting background
};

enum class StatusTone : std::uint8_t {
  Neutral = 0,
  Accent = 1,
  Success = 2,
  Warning = 3,
  Danger = 4,
};

// Elevated rounded Apple surface card. Always pair with end_card() when returning true (or always,
// just like BeginChild: always call end_card()).
bool begin_card(const char* id, ImVec2 size = ImVec2(0.0f, 0.0f), float padding = 16.0f,
                float rounding = 14.0f, bool auto_resize_y = false, bool elevated = true,
                bool accent_border = false);
void end_card();

// Tactile Apple button with optional leading or trailing vector icon, rounded pill/macOS styling,
// and optional subtle 88-key Piano Remote visual cue (shown only when MIDI keyboard is connected).
[[nodiscard]] float measure_pill_button(const char* id_and_label,
                                        ButtonTone tone = ButtonTone::Secondary,
                                        IconId icon = IconId::None, float min_width = 0.0f,
                                        bool full_pill = false, const char* key_hint = nullptr);
[[nodiscard]] bool pill_button(const char* id_and_label, ButtonTone tone = ButtonTone::Secondary,
                               IconId icon = IconId::None, float height = 32.0f,
                               float min_width = 0.0f, bool full_pill = false,
                               const char* key_hint = nullptr, bool trailing_icon = false);

// Compact square/circular toolbar icon button with optional tooltip and piano key cue.
[[nodiscard]] float measure_icon_button(float size = 32.0f, const char* key_hint = nullptr);
[[nodiscard]] bool icon_button(const char* id, IconId icon, const char* tooltip = nullptr,
                               bool active = false, float size = 32.0f,
                               ButtonTone tone = ButtonTone::Ghost, const char* key_hint = nullptr,
                               bool full_pill = false);

// Authentic iOS/macOS animated sliding toggle switch.
bool toggle_switch(const char* id, bool* value);

// Full-width row with left label, optional piano key cue, and right-aligned toggle switch.
bool settings_toggle_row(const char* label, const char* id, bool* value,
                         const char* tooltip = nullptr, const char* key_hint = nullptr);

// macOS-style sliding capsule segmented control. Returns true when *current_index changes.
[[nodiscard]] float measure_segmented_control(std::span<const std::string_view> labels,
                                              float width = 0.0f);
bool segmented_control(const char* id, int* current_index, std::span<const std::string_view> labels,
                       float width = 0.0f, float height = 30.0f);

// Proportional-width capsule tab bar (each tab sized to its own label width, no bloated gaps).
bool proportional_tab_bar(const char* id, int* current_index,
                          std::span<const std::string_view> labels, float height = 30.0f);

// Tinted capsule status pill with optional leading dot or vector icon.
[[nodiscard]] float measure_status_pill(std::string_view text, IconId icon = IconId::None,
                                        bool show_dot = false);
[[nodiscard]] float status_pill_height();
void status_pill(std::string_view text, StatusTone tone = StatusTone::Neutral,
                 IconId icon = IconId::None, bool show_dot = false);

// Subtle grayed-out keycap badge for an 88-key piano shortcut (auto-hidden when MIDI disconnected).
[[nodiscard]] float measure_piano_key_hint_badge(std::string_view key_text,
                                                 bool force_show = false);
void piano_key_hint_badge(std::string_view key_text, bool force_show = false);

// Exact vertical spacer (advances cursor by exact px * scale without double ItemSpacing inflation).
void vspace(float px);
// Safely advances cursor Y to at least `min_y` using an item-backed Dummy (never triggers
// ImGui v1.93 ErrorCheckUsingSetCursorPosToExtendParentBoundaries at card/window end).
void ensure_cursor_y(float min_y);
// Computes vertically centered Y position for an item of `item_h` within a row `[row_y,
// row_y+row_h]`.
[[nodiscard]] float row_center_y(float row_y, float row_h, float item_h) noexcept;

// Exact layout helpers for window-local right alignment and overflow-safe wrapping.
[[nodiscard]] float previous_item_right_x();
[[nodiscard]] float content_right_x();
// Places cursor right-aligned on the same line if `previous_item_right_x() + gap*scale + right_w`
// fits within `content_right_x()`; otherwise stays on the next line and returns false.
bool place_right_aligned_or_wrap(float right_w, float gap = 12.0f);
// Places cursor on the same line with `gap*scale` spacing if `item_w` fits within
// `content_right_x()`; otherwise stays on the next line and returns false.
bool same_line_or_wrap(float item_w, float gap = 8.0f);
// Renders wrapped text with an explicit color (safe alternative to unwrapped ImGui::TextColored).
void text_wrapped_colored(ImVec4 color, std::string_view text);

// Sleek thin rounded progress capsule bar.
void progress_bar_capsule(float fraction, ImVec2 size, ImVec4 fill_color);

// Smooth anti-aliased Apple Activity-style circular progress ring.
void progress_ring(ImDrawList* dl, ImVec2 center, float radius, float thickness, float fraction,
                   ImU32 track_col, ImU32 fill_col);

// macOS sidebar navigation row with vector icon, label, optional trailing pill badge/dot,
// and optional grayed-out piano key cue.
[[nodiscard]] bool sidebar_nav_item(const char* id, const char* label, IconId icon, bool selected,
                                    const char* badge_text = nullptr, bool pulse_dot = false,
                                    const char* key_hint = nullptr);

// Subtle 1px horizontal hairline divider with balanced vertical spacing.
void hairline_separator(float vertical_pad = 8.0f);

// Uppercase tracked Caption label for sidebar/popover section headers.
void section_kicker(const char* label);

// Full-viewport dimmed modal sheet card (centered, Escape/backdrop-click dismisses).
// Always pair a `true` return with end_modal_sheet(is_open).
[[nodiscard]] bool begin_modal_sheet(const char* backdrop_id, const char* window_id, bool& is_open,
                                     float max_width, float max_height,
                                     float dark_dim_alpha = 0.56f, float light_dim_alpha = 0.34f);
void end_modal_sheet(bool& is_open);

// Replaces ASCII "->" arrows with typographic "→" for clean display copy.
[[nodiscard]] std::string prettify_arrows(std::string_view text);

// Safely copies `src` into null-terminated fixed ImGui input buffer `dst`.
void copy_to_buf(std::span<char> dst, std::string_view src) noexcept;

} // namespace selfano::ui
