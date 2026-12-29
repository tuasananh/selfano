#include "ui/pedagogy_diagrams.hpp"

#include "core/foundations_engine.hpp"
#include "core/key_signature.hpp"
#include "core/pitch.hpp"
#include "core/technique_checkpoints.hpp"
#include "core/theory_glossary.hpp"

#include "ui/animated_webp.hpp"
#include "ui/design_system.hpp"
#include "ui/smufl_glyphs.hpp"

#include "imgui.h"

#include <algorithm>
#include <array>
#include <cfloat>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <format>
#include <numbers>
#include <optional>
#include <span>
#include <string>
#include <vector>

namespace selfano::ui {

namespace {

void draw_centered_text(ImDrawList* dl, ImFont* font, float px, ImVec2 center, ImU32 col,
                        const char* text) {
  const ImVec2 sz =
      font != nullptr ? font->CalcTextSizeA(px, 1e6f, 0.0f, text) : ImGui::CalcTextSize(text);
  const ImVec2 pos(std::round(center.x - sz.x * 0.5f), std::round(center.y - sz.y * 0.5f));
  if (font != nullptr) {
    dl->AddText(font, px, pos, col, text);
  } else {
    dl->AddText(pos, col, text);
  }
}

void draw_panel_box(ImDrawList* dl, ImVec2 p0, ImVec2 p1, float radius) {
  const auto& c = colors();
  dl->AddRectFilled(p0, p1, to_u32(c.card_elevated_bg), radius);
  dl->AddRect(p0, p1, to_u32(c.hairline_strong), radius, 0, 1.0f);
}

void draw_diagram_smufl_glyph(ImDrawList* dl, float staff_space, ImVec2 origin_pos, ImU32 color,
                              const char* utf8_glyph, bool center_x = false) {
  ImFont* smufl = ds().fonts.smufl_font;
  if (smufl == nullptr || utf8_glyph == nullptr) {
    return;
  }
  const float font_size = 4.0f * staff_space * kBravuraEmToPixelHeightScale;
  ImFontBaked* baked = smufl->GetFontBaked(font_size);
  const float ascent = (baked != nullptr) ? baked->Ascent : (font_size * 0.5f);
  float x = origin_pos.x;
  if (center_x) {
    const ImVec2 sz = smufl->CalcTextSizeA(font_size, FLT_MAX, 0.0f, utf8_glyph);
    x -= sz.x * 0.5f;
  }
  dl->AddText(smufl, font_size, ImVec2(std::round(x), std::round(origin_pos.y - ascent)), color,
              utf8_glyph);
}

[[nodiscard]] std::string format_midi_note_short(int midi) {
  static constexpr std::array<const char*, 12> kNames{"C",  "C#", "D",  "Eb", "E",  "F",
                                                      "F#", "G",  "Ab", "A",  "Bb", "B"};
  const int clamped = std::clamp(midi, 0, 127);
  const int oct = (clamped / 12) - 1;
  return std::format("{}{}", kNames[static_cast<std::size_t>(clamped % 12)], oct);
}

std::optional<core::MidiPitch> draw_mini_keyboard_internal(ImDrawList* dl, ImVec2 p0, float w,
                                                           float h, const MiniKeyboardSpec& spec,
                                                           float scale, bool allow_click) {
  const auto& c = colors();
  ImFont* cap_f = font_for_style(TypeStyle::Caption);
  const float cap_px = draw_font_size(10.5f);
  const int octaves = std::max(1, spec.octaves);
  const int num_white = octaves * 7;
  const float kw = w / static_cast<float>(num_white);
  const float kh = h;
  const float bw = kw * 0.62f;
  const float bh = kh * 0.58f;

  static constexpr std::array<int, 7> kWhiteSemi{0, 2, 4, 5, 7, 9, 11};
  static constexpr std::array<bool, 7> kHasBlackAfter{true, true, false, true, true, true, false};

  auto is_target = [&](int midi) -> bool {
    return std::ranges::find(spec.target_notes, static_cast<core::MidiPitch>(midi)) !=
           spec.target_notes.end();
  };
  const bool has_targets = !spec.target_notes.empty();

  // Hit-testing for hover tooltip and click-to-audition (black keys take priority over white keys)
  std::optional<int> hovered_midi;
  std::optional<core::MidiPitch> clicked_midi;
  if (allow_click && ImGui::IsMouseHoveringRect(p0, ImVec2(p0.x + w, p0.y + kh))) {
    const ImVec2 mp = ImGui::GetMousePos();
    for (int i = 0; i < num_white; ++i) {
      const int deg = i % 7;
      if (!kHasBlackAfter[static_cast<std::size_t>(deg)]) {
        continue;
      }
      const float cx = p0.x + static_cast<float>(i + 1) * kw;
      if (mp.x >= cx - bw * 0.5f && mp.x <= cx + bw * 0.5f && mp.y >= p0.y && mp.y <= p0.y + bh) {
        const int oct = spec.start_octave + i / 7;
        hovered_midi = (oct + 1) * 12 + kWhiteSemi[static_cast<std::size_t>(deg)] + 1;
        break;
      }
    }
    if (!hovered_midi.has_value()) {
      const int wi = std::clamp(static_cast<int>((mp.x - p0.x) / kw), 0, num_white - 1);
      const int oct = spec.start_octave + wi / 7;
      const int deg = wi % 7;
      hovered_midi = (oct + 1) * 12 + kWhiteSemi[static_cast<std::size_t>(deg)];
    }
    if (hovered_midi.has_value()) {
      ImGui::SetMouseCursor(ImGuiMouseCursor_Hand);
      const std::string tip = format_midi_note_short(*hovered_midi);
      if (spec.bass_midi.has_value() && static_cast<int>(*spec.bass_midi) == *hovered_midi) {
        ImGui::SetTooltip("%s (Bass) \xC2\xB7 Click to hear", tip.c_str());
      } else {
        ImGui::SetTooltip("%s \xC2\xB7 Click to hear", tip.c_str());
      }
      if (ImGui::IsMouseClicked(ImGuiMouseButton_Left)) {
        clicked_midi = static_cast<core::MidiPitch>(std::clamp(*hovered_midi, 0, 127));
      }
    }
  }

  // Subtle crimson felt hinge strip along the top of the keybed
  dl->AddRectFilled(ImVec2(p0.x, p0.y - 2.5f * scale), ImVec2(p0.x + w, p0.y + 0.5f * scale),
                    IM_COL32(138, 32, 42, 230), 1.0f);

  // Calibrated ivory fills for Light & Dark themes
  const ImU32 kWhiteKeyFill =
      is_dark_theme() ? IM_COL32(232, 234, 240, 255) : IM_COL32(252, 252, 254, 255);
  const ImU32 kWhiteKeyHover =
      is_dark_theme() ? IM_COL32(215, 224, 242, 255) : IM_COL32(236, 242, 255, 255);
  const ImU32 kWhiteKeyHiFill = IM_COL32(204, 229, 255, 255);
  const ImU32 kWhiteKeyBassFill = IM_COL32(218, 212, 255, 255);
  const ImU32 kWhiteKeySpotFill = IM_COL32(255, 236, 202, 255);
  constexpr ImU32 kWhiteKeyCInk = IM_COL32(0, 96, 212, 255);
  constexpr ImU32 kWhiteKeyFingerInk = IM_COL32(18, 120, 48, 255);

  // White keys
  for (int i = 0; i < num_white; ++i) {
    const int oct = spec.start_octave + i / 7;
    const int deg = i % 7;
    const int midi = (oct + 1) * 12 + kWhiteSemi[static_cast<std::size_t>(deg)];
    const bool is_held = spec.held_notes != nullptr && midi >= 0 && midi < 128 &&
                         (*spec.held_notes)[static_cast<std::size_t>(midi)];
    const bool is_spot = spec.spotlight_notes != nullptr && midi >= 0 && midi < 128 &&
                         (*spec.spotlight_notes)[static_cast<std::size_t>(midi)];
    const bool is_hi = is_target(midi);
    const bool is_bass = spec.bass_midi.has_value() && static_cast<int>(*spec.bass_midi) == midi;
    const bool is_hov = hovered_midi.has_value() && *hovered_midi == midi;

    const ImVec2 k0(p0.x + static_cast<float>(i) * kw, p0.y);
    const ImVec2 k1(k0.x + kw - 1.0f, p0.y + kh);
    ImU32 fill = kWhiteKeyFill;
    if (is_held) {
      fill = (!has_targets || is_hi) ? to_u32(c.success) : to_u32(c.danger);
    } else if (is_bass) {
      fill = kWhiteKeyBassFill;
    } else if (is_hi) {
      fill = kWhiteKeyHiFill;
    } else if (is_spot) {
      fill = kWhiteKeySpotFill;
    } else if (is_hov) {
      fill = kWhiteKeyHover;
    }
    dl->AddRectFilled(k0, k1, fill, 3.0f * scale, ImDrawFlags_RoundCornersBottom);
    dl->AddRect(k0, k1, IM_COL32(150, 155, 168, 190), 3.0f * scale, ImDrawFlags_RoundCornersBottom,
                1.0f);

    if (is_hi && !is_held) {
      const ImU32 dot_col = is_bass ? to_u32(c.indigo) : to_u32(c.accent);
      dl->AddCircleFilled(ImVec2((k0.x + k1.x) * 0.5f, k1.y - 21.0f * scale), 3.6f * scale, dot_col,
                          12);
    }

    if (is_bass) {
      draw_centered_text(dl, cap_f, draw_font_size(8.5f),
                         ImVec2((k0.x + k1.x) * 0.5f, k1.y - 9.0f * scale), to_u32(c.indigo),
                         "Bass");
    } else if (deg == 0 || deg == 3 || (spec.show_b_and_black_labels && deg == 6)) {
      const char* lbl = (deg == 0) ? (oct == 4 ? "C4" : "C") : (deg == 3 ? "F" : "B");
      const ImU32 tcol = is_held ? IM_COL32(255, 255, 255, 245)
                                 : ((deg == 0) ? kWhiteKeyCInk : IM_COL32(78, 82, 94, 255));
      draw_centered_text(dl, cap_f, cap_px, ImVec2((k0.x + k1.x) * 0.5f, k1.y - 10.0f * scale),
                         tcol, lbl);
    }

    if (spec.show_finger_numbers) {
      const char* fnum = nullptr;
      if (oct == 3 && deg < 5) {
        static constexpr std::array<const char*, 5> kLh{"5", "4", "3", "2", "1"};
        fnum = kLh[static_cast<std::size_t>(deg)];
      } else if (oct == 4 && deg < 5) {
        static constexpr std::array<const char*, 5> kRh{"1", "2", "3", "4", "5"};
        fnum = kRh[static_cast<std::size_t>(deg)];
      }
      if (fnum != nullptr) {
        draw_centered_text(dl, cap_f, cap_px, ImVec2((k0.x + k1.x) * 0.5f, k1.y - 23.0f * scale),
                           kWhiteKeyFingerInk, fnum);
      }
    }
  }
  if (spec.show_finger_numbers && octaves >= 2) {
    draw_centered_text(dl, cap_f, draw_font_size(9.5f),
                       ImVec2(p0.x + kw * 2.5f, p0.y + kh + 9.0f * scale), to_u32(c.text_secondary),
                       "LH (5\xE2\x80\x93"
                       "1)");
    draw_centered_text(dl, cap_f, draw_font_size(9.5f),
                       ImVec2(p0.x + kw * 9.5f, p0.y + kh + 9.0f * scale), to_u32(c.text_secondary),
                       "RH (1\xE2\x80\x93"
                       "5)");
  }

  // Black keys
  for (int i = 0; i < num_white; ++i) {
    const int deg = i % 7;
    if (!kHasBlackAfter[static_cast<std::size_t>(deg)]) {
      continue;
    }
    const int oct = spec.start_octave + i / 7;
    const int midi = (oct + 1) * 12 + kWhiteSemi[static_cast<std::size_t>(deg)] + 1;
    const bool is_held = spec.held_notes != nullptr && midi >= 0 && midi < 128 &&
                         (*spec.held_notes)[static_cast<std::size_t>(midi)];
    const bool is_spot = spec.spotlight_notes != nullptr && midi >= 0 && midi < 128 &&
                         (*spec.spotlight_notes)[static_cast<std::size_t>(midi)];
    const bool is_hi = is_target(midi);
    const bool is_bass = spec.bass_midi.has_value() && static_cast<int>(*spec.bass_midi) == midi;
    const bool is_hov = hovered_midi.has_value() && *hovered_midi == midi;

    const float cx = p0.x + static_cast<float>(i + 1) * kw;
    const ImVec2 b0(cx - bw * 0.5f, p0.y);
    const ImVec2 b1(cx + bw * 0.5f, p0.y + bh);
    ImU32 fill = IM_COL32(28, 30, 36, 255);
    if (is_held) {
      fill = (!has_targets || is_hi) ? to_u32(c.success) : to_u32(c.danger);
    } else if (is_bass) {
      fill = to_u32(c.indigo);
    } else if (is_hi) {
      fill = to_u32(c.accent);
    } else if (is_spot) {
      fill = to_u32(c.warning);
    } else if (is_hov) {
      fill = IM_COL32(58, 62, 74, 255);
    }
    dl->AddRectFilled(b0, b1, fill, 2.5f * scale, ImDrawFlags_RoundCornersBottom);
    if (spec.show_b_and_black_labels && (deg == 3 || deg == 5)) {
      const char* blbl = (deg == 3) ? "F#" : "Bb";
      const ImU32 bfg = (is_spot && !is_hi && !is_held) ? IM_COL32(28, 25, 23, 255)
                                                        : IM_COL32(255, 255, 255, 245);
      draw_centered_text(dl, cap_f, draw_font_size(9.5f), ImVec2(cx, b1.y - 10.0f * scale), bfg,
                         blbl);
    }
  }

  // Group-of-2 (C <- 2) & Group-of-3 (F <- 3) visual brackets above keys
  if (spec.show_c_f_brackets && octaves >= 1) {
    const float by = p0.y - 12.0f * scale;
    for (int o = 0; o < octaves; ++o) {
      const float ox = p0.x + static_cast<float>(o * 7) * kw;
      const float g2_x0 = ox + kw * 0.7f;
      const float g2_x1 = ox + kw * 2.3f;
      dl->AddLine(ImVec2(g2_x0, by), ImVec2(g2_x1, by), to_u32(c.accent), 2.0f * scale);
      dl->AddLine(ImVec2(g2_x0, by), ImVec2(g2_x0, by + 5.0f * scale), to_u32(c.accent),
                  1.8f * scale);
      dl->AddLine(ImVec2(g2_x1, by), ImVec2(g2_x1, by + 5.0f * scale), to_u32(c.accent),
                  1.8f * scale);
      draw_centered_text(dl, cap_f, cap_px, ImVec2((g2_x0 + g2_x1) * 0.5f, by - 9.0f * scale),
                         to_u32(c.accent_text), "C \xE2\x86\x90 2");

      const float g3_x0 = ox + kw * 3.7f;
      const float g3_x1 = ox + kw * 6.3f;
      dl->AddLine(ImVec2(g3_x0, by), ImVec2(g3_x1, by), to_u32(c.warning), 2.0f * scale);
      dl->AddLine(ImVec2(g3_x0, by), ImVec2(g3_x0, by + 5.0f * scale), to_u32(c.warning),
                  1.8f * scale);
      dl->AddLine(ImVec2(g3_x1, by), ImVec2(g3_x1, by + 5.0f * scale), to_u32(c.warning),
                  1.8f * scale);
      draw_centered_text(dl, cap_f, cap_px, ImVec2((g3_x0 + g3_x1) * 0.5f, by - 9.0f * scale),
                         to_u32(c.warning_text), "F \xE2\x86\x90 3");
    }
  }
  return clicked_midi;
}

} // namespace

std::optional<core::MidiPitch> draw_interactive_mini_keyboard(const char* id, float width,
                                                              float height,
                                                              const MiniKeyboardSpec& spec) {
  const float scale = ImGui::GetStyle().FontScaleDpi;
  const float w = std::max(80.0f * scale, width);
  const float h = std::max(44.0f * scale, height);
  const ImVec2 p0 = ImGui::GetCursorScreenPos();
  ImGui::InvisibleButton(id, ImVec2(w, h));
  return draw_mini_keyboard_internal(ImGui::GetWindowDrawList(), p0, w, h, spec, scale, true);
}

std::optional<std::size_t> draw_harmonic_arc_strip(const char* id, float width,
                                                   std::span<const std::string> chords,
                                                   core::KeySignature key,
                                                   std::optional<std::size_t> active_idx,
                                                   std::span<const std::string> roman_labels) {
  if (chords.empty()) {
    return std::nullopt;
  }
  const auto& c = colors();
  const float scale = ImGui::GetStyle().FontScaleDpi;
  const float h = 78.0f * scale;
  const float w = std::max(120.0f * scale, width);
  const ImVec2 p0 = ImGui::GetCursorScreenPos();
  ImGui::InvisibleButton(id, ImVec2(w, h));
  ImDrawList* dl = ImGui::GetWindowDrawList();
  ImFont* cap_f = font_for_style(TypeStyle::Caption);
  ImFont* sub_f = font_for_style(TypeStyle::Subheadline);
  const float cap_px = draw_font_size(10.0f);
  const float lbl_px = draw_font_size(12.0f);

  dl->AddRectFilled(p0, ImVec2(p0.x + w, p0.y + h), to_u32(c.card_nested_bg), 10.0f * scale);
  dl->AddRect(p0, ImVec2(p0.x + w, p0.y + h), to_u32(c.hairline), 10.0f * scale, 0, 1.0f);
  dl->PushClipRect(p0, ImVec2(p0.x + w, p0.y + h), true);

  const float pad_x = 12.0f * scale;
  const float inner_w = std::max(40.0f * scale, w - pad_x * 2.0f);
  const std::size_t n = chords.size();
  const float slot_w = inner_w / static_cast<float>(n);
  const float pill_w = std::clamp(slot_w - 14.0f * scale, 46.0f * scale, 108.0f * scale);
  const float pill_h = 24.0f * scale;

  struct Node {
    ImVec2 center;
    ImVec4 col;
    core::HarmonicFunction fn;
  };
  std::vector<Node> nodes;
  nodes.reserve(n);

  for (std::size_t i = 0; i < n; ++i) {
    const auto fn = core::classify_harmonic_function(chords[i], key);
    float elev = 0.0f;
    ImVec4 col = c.success;
    switch (fn) {
    case core::HarmonicFunction::Tonic:
      elev = 0.0f;
      col = c.success;
      break;
    case core::HarmonicFunction::Predominant:
      elev = 9.0f * scale;
      col = c.accent;
      break;
    case core::HarmonicFunction::Dominant:
      elev = 16.0f * scale;
      col = c.warning;
      break;
    case core::HarmonicFunction::Chromatic:
      elev = 18.0f * scale;
      col = c.indigo;
      break;
    }
    const float cx = p0.x + pad_x + (static_cast<float>(i) + 0.5f) * slot_w;
    const float cy = p0.y + h - 30.0f * scale - elev;
    nodes.push_back(Node{.center = ImVec2(cx, cy), .col = col, .fn = fn});
  }

  // Resolution Bezier arcs connecting consecutive chord nodes
  for (std::size_t i = 0; i + 1U < n; ++i) {
    const ImVec2 a(nodes[i].center.x + pill_w * 0.45f, nodes[i].center.y);
    const ImVec2 b(nodes[i + 1U].center.x - pill_w * 0.45f, nodes[i + 1U].center.y);
    if (b.x > a.x + 3.0f * scale) {
      const float mid_x = (a.x + b.x) * 0.5f;
      const float arc_y = std::min(a.y, b.y) - 7.0f * scale;
      const ImU32 arc_col = (nodes[i].fn == core::HarmonicFunction::Dominant ||
                             nodes[i].fn == core::HarmonicFunction::Chromatic)
                                ? with_alpha(nodes[i].col, 0.85f)
                                : to_u32(c.hairline_strong);
      dl->AddBezierQuadratic(a, ImVec2(mid_x, arc_y), b, arc_col, 1.8f * scale, 16);
      dl->AddTriangleFilled(ImVec2(b.x, b.y), ImVec2(b.x - 5.0f * scale, b.y - 3.2f * scale),
                            ImVec2(b.x - 5.0f * scale, b.y + 3.2f * scale), arc_col);
    }
  }

  std::optional<std::size_t> clicked_idx;
  for (std::size_t i = 0; i < n; ++i) {
    const ImVec2 n0(nodes[i].center.x - pill_w * 0.5f, nodes[i].center.y - pill_h * 0.5f);
    const ImVec2 n1(nodes[i].center.x + pill_w * 0.5f, nodes[i].center.y + pill_h * 0.5f);
    const bool is_act = active_idx.has_value() && *active_idx == i;
    const bool is_hov = ImGui::IsMouseHoveringRect(n0, n1);
    if (is_hov) {
      ImGui::SetMouseCursor(ImGuiMouseCursor_Hand);
      const char* fn_name = (nodes[i].fn == core::HarmonicFunction::Tonic)         ? "Tonic (Home)"
                            : (nodes[i].fn == core::HarmonicFunction::Predominant) ? "Predominant"
                            : (nodes[i].fn == core::HarmonicFunction::Dominant) ? "Dominant (Pull)"
                                                                                : "Chromatic Color";
      ImGui::SetTooltip("%s \xC2\xB7 %s \xC2\xB7 Click to hear", chords[i].c_str(), fn_name);
      if (ImGui::IsMouseClicked(ImGuiMouseButton_Left)) {
        clicked_idx = i;
      }
    }
    const float fill_a = is_act ? 0.30f : (is_hov ? 0.24f : 0.14f);
    dl->AddRectFilled(n0, n1, with_alpha(nodes[i].col, fill_a), pill_h * 0.5f);
    dl->AddRect(n0, n1, to_u32(nodes[i].col), pill_h * 0.5f, 0,
                (is_act || is_hov ? 1.8f : 1.1f) * scale);
    const std::string display_lbl = (i < roman_labels.size() && !roman_labels[i].empty())
                                        ? std::format("{} {}", roman_labels[i], chords[i])
                                        : chords[i];
    dl->PushClipRect(n0, n1, true);
    draw_centered_text(dl, sub_f, lbl_px, nodes[i].center, to_u32(c.text_primary),
                       display_lbl.c_str());
    dl->PopClipRect();
  }
  draw_centered_text(dl, cap_f, cap_px, ImVec2(p0.x + w * 0.5f, p0.y + h - 9.0f * scale),
                     to_u32(c.text_tertiary), "Click any chord to audition its harmonic pull");
  dl->PopClipRect();
  return clicked_idx;
}

std::optional<core::MidiPitch>
draw_posture_and_keyboard_diagram(float width, const std::array<bool, 128>& held_notes) {
  const auto& c = colors();
  const float scale = ImGui::GetStyle().FontScaleDpi;
  const float gap = 10.0f * scale;
  const float r = 10.0f * scale;
  ImDrawList* dl = ImGui::GetWindowDrawList();
  ImFont* cap_f = font_for_style(TypeStyle::Caption);
  const float cap_px = draw_font_size(11.0f);

  // When the 3D studio WebP player is available, replace the 2D stick-figure & Bezier-arch panels
  // with the real-human-referenced 3D Hand Arch & Level Forearm loop beside the interactive map!
  const ImVec2 start_pos = ImGui::GetCursorScreenPos();
  const bool side_by_side = (width >= 600.0f * scale);
  const float w_3d = side_by_side ? (width * 0.48f - gap * 0.5f) : width;
  if (draw_technique_webp_player("found_hand_arch", w_3d, side_by_side ? 168.0f : 184.0f,
                                 "3D GUIDE  \xC2\xB7  LEVEL FOREARM & CURVED ARCH")) {
    const float rendered_h = ImGui::GetItemRectSize().y;
    const float kb_panel_h = side_by_side ? rendered_h : (152.0f * scale);
    const float kb_panel_w = side_by_side ? (width - w_3d - gap) : width;
    const ImVec2 c0 = side_by_side ? ImVec2(start_pos.x + w_3d + gap, start_pos.y)
                                   : ImVec2(start_pos.x, start_pos.y + rendered_h + gap);
    const ImVec2 c1(c0.x + kb_panel_w, c0.y + kb_panel_h);

    draw_panel_box(dl, c0, c1, r);
    dl->PushClipRect(ImVec2(c0.x + 4.0f * scale, c0.y + 2.0f * scale),
                     ImVec2(c1.x - 4.0f * scale, c1.y - 2.0f * scale), true);
    const char* kb_title = (kb_panel_w < 320.0f * scale)
                               ? "BLACK-KEY GROUPS (C3\xE2\x80\x93"
                                 "B4)"
                               : "BLACK-KEY GROUPS & FINGERS (C3\xE2\x80\x93"
                                 "B4)";
    draw_centered_text(dl, cap_f, cap_px, ImVec2((c0.x + c1.x) * 0.5f, c0.y + 13.0f * scale),
                       to_u32(c.text_secondary), kb_title);

    const float pad = 14.0f * scale;
    const float kb_top_off = 52.0f * scale;
    const float kb_bot_off = 24.0f * scale;
    const float kb_h = std::max(54.0f * scale, kb_panel_h - kb_top_off - kb_bot_off);
    const ImVec2 kb_p0(c0.x + pad, c0.y + kb_top_off);
    const std::array<core::MidiPitch, 1> hi_c4{60};
    const MiniKeyboardSpec spec{
        .start_octave = 3,
        .octaves = 2,
        .held_notes = &held_notes,
        .target_notes = hi_c4,
        .show_c_f_brackets = true,
        .show_finger_numbers = true,
    };
    const auto clicked =
        draw_mini_keyboard_internal(dl, kb_p0, kb_panel_w - pad * 2.0f, kb_h, spec, scale, true);
    dl->PopClipRect();

    // Advance ImGui layout cursor cleanly past the full composite diagram block
    const float total_h = side_by_side ? rendered_h : (rendered_h + gap + kb_panel_h);
    ImGui::SetCursorScreenPos(start_pos);
    ImGui::Dummy(ImVec2(width, total_h));
    return clicked;
  }

  // Fallback 2D panels when no GPU renderer is attached (e.g. headless unit tests)
  const float h = 180.0f * scale;
  const ImVec2 p0 = ImGui::GetCursorScreenPos();
  ImGui::Dummy(ImVec2(width, h));

  const float w_left = width * 0.27f;
  const float w_mid = width * 0.25f;
  const float w_right = width - w_left - w_mid - gap * 2.0f;

  // Panel 1: Side-profile posture silhouette
  {
    const ImVec2 a0 = p0;
    const ImVec2 a1(p0.x + w_left, p0.y + h);
    draw_panel_box(dl, a0, a1, r);
    dl->PushClipRect(ImVec2(a0.x + 4.0f * scale, a0.y + 2.0f * scale),
                     ImVec2(a1.x - 4.0f * scale, a1.y - 2.0f * scale), true);
    draw_centered_text(dl, cap_f, cap_px, ImVec2((a0.x + a1.x) * 0.5f, a0.y + 14.0f * scale),
                       to_u32(c.text_secondary), "BENCH & POSTURE");

    const float floor_y = a1.y - 28.0f * scale;
    const float bench_x = a0.x + w_left * 0.30f;
    const float bench_y = floor_y - 36.0f * scale;
    const float key_x = a0.x + w_left * 0.65f;
    const float key_y = bench_y - 20.0f * scale;
    const ImU32 ink = to_u32(c.text_primary);
    const ImU32 acc = to_u32(c.accent);

    // Floor & Piano keybed
    dl->AddLine(ImVec2(a0.x + 12.0f * scale, floor_y), ImVec2(a1.x - 12.0f * scale, floor_y),
                to_u32(c.hairline_strong), 1.5f * scale);
    dl->AddRectFilled(ImVec2(key_x, key_y), ImVec2(a1.x - 14.0f * scale, key_y + 9.0f * scale),
                      to_u32(c.control_active_bg), 3.0f * scale);
    dl->AddRectFilled(ImVec2(key_x, key_y), ImVec2(key_x + 14.0f * scale, key_y + 3.5f * scale),
                      IM_COL32(252, 252, 250, 220), 1.5f * scale);
    dl->AddLine(ImVec2(key_x + 5.0f * scale, key_y + 9.0f * scale),
                ImVec2(key_x + 5.0f * scale, floor_y), to_u32(c.hairline_strong), 2.0f * scale);

    // Bench
    dl->AddRectFilled(ImVec2(bench_x - 17.0f * scale, bench_y),
                      ImVec2(bench_x + 17.0f * scale, bench_y + 6.5f * scale),
                      to_u32(c.text_tertiary), 2.5f * scale);
    dl->AddLine(ImVec2(bench_x - 11.0f * scale, bench_y + 6.5f * scale),
                ImVec2(bench_x - 11.0f * scale, floor_y), to_u32(c.text_tertiary), 2.0f * scale);
    dl->AddLine(ImVec2(bench_x + 11.0f * scale, bench_y + 6.5f * scale),
                ImVec2(bench_x + 11.0f * scale, floor_y), to_u32(c.text_tertiary), 2.0f * scale);

    // Proportioned seated figure (front half of bench, tall spine, level forearm)
    const ImVec2 hip(bench_x + 8.0f * scale, bench_y - 2.0f * scale);
    const ImVec2 shoulder(hip.x - 1.0f * scale, hip.y - 36.0f * scale);
    const ImVec2 head(shoulder.x + 2.0f * scale, shoulder.y - 12.0f * scale);
    const ImVec2 elbow(shoulder.x + 8.0f * scale, key_y - 1.0f * scale);
    const ImVec2 hand(key_x + 6.0f * scale, key_y + 0.5f * scale);
    const ImVec2 knee(hip.x + 22.0f * scale, bench_y + 4.0f * scale);
    const ImVec2 foot(knee.x + 3.0f * scale, floor_y - 2.0f * scale);

    dl->AddLine(ImVec2(elbow.x - 6.0f * scale, key_y), ImVec2(key_x + 14.0f * scale, key_y),
                with_alpha(c.accent, 0.24f), 5.0f * scale);
    dl->AddCircleFilled(head, 7.2f * scale, acc, 20);
    dl->AddLine(hip, shoulder, ink, 3.2f * scale);
    dl->AddLine(shoulder, elbow, ink, 2.8f * scale);
    dl->AddLine(elbow, hand, acc, 3.0f * scale);
    dl->AddCircleFilled(elbow, 2.8f * scale, acc, 12);
    dl->AddLine(hip, knee, ink, 2.8f * scale);
    dl->AddLine(knee, foot, ink, 2.8f * scale);
    dl->AddLine(foot, ImVec2(foot.x + 9.0f * scale, floor_y - 2.0f * scale), ink, 2.8f * scale);

    const char* posture_lbl =
        (w_left < 200.0f * scale) ? "Level forearms" : "Front half \xC2\xB7 Level forearms";
    draw_centered_text(dl, cap_f, cap_px, ImVec2((a0.x + a1.x) * 0.5f, a1.y - 14.0f * scale),
                       to_u32(c.accent_text), posture_lbl);
    dl->PopClipRect();
  }

  // Panel 2: Curved hand arch ("Holding a Ball") vs collapsed wrist
  {
    const ImVec2 b0(p0.x + w_left + gap, p0.y);
    const ImVec2 b1(b0.x + w_mid, p0.y + h);
    draw_panel_box(dl, b0, b1, r);
    dl->PushClipRect(ImVec2(b0.x + 4.0f * scale, b0.y + 2.0f * scale),
                     ImVec2(b1.x - 4.0f * scale, b1.y - 2.0f * scale), true);
    draw_centered_text(dl, cap_f, cap_px, ImVec2((b0.x + b1.x) * 0.5f, b0.y + 14.0f * scale),
                       to_u32(c.text_secondary), "CURVED HAND ARCH");

    const float pad = 16.0f * scale;
    const float mid_y = b0.y + h * 0.48f;
    // Good curved arch (top)
    const ImVec2 g0(b0.x + pad, mid_y - 8.0f * scale);
    const ImVec2 g1(b0.x + w_mid * 0.42f, mid_y - 28.0f * scale);
    const ImVec2 g2(b0.x + w_mid * 0.72f, mid_y - 24.0f * scale);
    const ImVec2 g3(b1.x - pad, mid_y - 4.0f * scale);
    dl->AddBezierCubic(g0, g1, g2, g3, to_u32(c.success), 3.0f * scale, 20);
    dl->AddCircle(ImVec2(b0.x + w_mid * 0.54f, mid_y - 4.0f * scale), 12.0f * scale,
                  with_alpha(c.success, 0.35f), 20, 1.5f * scale);
    const char* dome_lbl =
        (w_mid < 200.0f * scale) ? "Natural dome" : "Natural dome (holding a ball)";
    draw_centered_text(dl, cap_f, cap_px, ImVec2((b0.x + b1.x) * 0.5f, mid_y + 14.0f * scale),
                       to_u32(c.success_text), dome_lbl);

    // Bad collapsed wrist (bottom)
    const float bad_y = b1.y - 38.0f * scale;
    const ImVec2 x0(b0.x + pad, bad_y + 8.0f * scale);
    const ImVec2 x1(b0.x + w_mid * 0.45f, bad_y + 14.0f * scale);
    const ImVec2 x2(b0.x + w_mid * 0.75f, bad_y - 2.0f * scale);
    const ImVec2 x3(b1.x - pad, bad_y - 4.0f * scale);
    dl->AddBezierCubic(x0, x1, x2, x3, to_u32(c.danger), 2.5f * scale, 16);
    draw_centered_text(dl, cap_f, cap_px, ImVec2((b0.x + b1.x) * 0.5f, b1.y - 14.0f * scale),
                       to_u32(c.danger_text), "Avoid collapsed wrist");
    dl->PopClipRect();
  }

  // Panel 3: 2-Octave Keyboard Map with 2/3 black key groups & mirrored fingers
  {
    const ImVec2 c0(p0.x + w_left + w_mid + gap * 2.0f, p0.y);
    const ImVec2 c1(p0.x + width, p0.y + h);
    draw_panel_box(dl, c0, c1, r);
    dl->PushClipRect(ImVec2(c0.x + 4.0f * scale, c0.y + 2.0f * scale),
                     ImVec2(c1.x - 4.0f * scale, c1.y - 2.0f * scale), true);
    const char* kb_title = (w_right < 320.0f * scale) ? "BLACK-KEY GROUPS (C3\xE2\x80\x93"
                                                        "B4)"
                                                      : "BLACK-KEY GROUPS & FINGERS (C3\xE2\x80\x93"
                                                        "B4)";
    draw_centered_text(dl, cap_f, cap_px, ImVec2((c0.x + c1.x) * 0.5f, c0.y + 13.0f * scale),
                       to_u32(c.text_secondary), kb_title);

    const float pad = 14.0f * scale;
    const ImVec2 kb_p0(c0.x + pad, c0.y + 56.0f * scale);
    const std::array<core::MidiPitch, 1> hi_c4{60};
    const MiniKeyboardSpec spec{
        .start_octave = 3,
        .octaves = 2,
        .held_notes = &held_notes,
        .target_notes = hi_c4,
        .show_c_f_brackets = true,
        .show_finger_numbers = true,
    };
    const auto clicked = draw_mini_keyboard_internal(dl, kb_p0, w_right - pad * 2.0f,
                                                     h - 84.0f * scale, spec, scale, true);
    dl->PopClipRect();
    return clicked;
  }
}

std::optional<core::MidiPitch>
draw_landmarks_bridge_diagram(float width, core::MidiPitch highlight_midi,
                              const std::array<bool, 128>* held_notes) {
  const auto& c = colors();
  const float scale = ImGui::GetStyle().FontScaleDpi;
  const float h = 156.0f * scale;
  const ImVec2 p0 = ImGui::GetCursorScreenPos();
  ImGui::Dummy(ImVec2(width, h));
  ImDrawList* dl = ImGui::GetWindowDrawList();
  ImFont* cap_f = font_for_style(TypeStyle::Caption);
  const float cap_px = draw_font_size(11.0f);

  const float gap = 10.0f * scale;
  const float w_left = width * 0.64f;
  const float r = 10.0f * scale;
  std::optional<core::MidiPitch> clicked;

  // Left: Grand Staff -> Keyboard Landmark Bridge (F3, C4, G4)
  {
    const ImVec2 a0 = p0;
    const ImVec2 a1(p0.x + w_left, p0.y + h);
    draw_panel_box(dl, a0, a1, r);
    dl->PushClipRect(ImVec2(a0.x + 4.0f * scale, a0.y + 2.0f * scale),
                     ImVec2(a1.x - 4.0f * scale, a1.y - 2.0f * scale), true);
    draw_centered_text(dl, cap_f, cap_px, ImVec2((a0.x + a1.x) * 0.5f, a0.y + 13.0f * scale),
                       to_u32(c.text_secondary), "3 GRAND STAFF LANDMARKS \xE2\x86\x92 KEYBOARD");

    const float pad = 18.0f * scale;
    const float kb_w = w_left - pad * 2.0f;
    const float kb_y = a1.y - 64.0f * scale;
    std::vector<core::MidiPitch> targets;
    if (highlight_midi > 0U) {
      targets.push_back(highlight_midi);
    }
    const MiniKeyboardSpec kb_spec{
        .start_octave = 3,
        .octaves = 2,
        .held_notes = held_notes,
        .target_notes = targets,
    };
    clicked = draw_mini_keyboard_internal(dl, ImVec2(a0.x + pad, kb_y), kb_w, 52.0f * scale,
                                          kb_spec, scale, true);

    // Draw 3 landmark badges above keyboard aligned directly over F3 (idx 3), C4 (idx 7), G4 (idx
    // 11)
    const float kw = kb_w / 14.0f;
    struct LandmarkTag {
      int white_idx;
      const char* name;
      const char* where;
      ImVec4 col;
    };
    const std::array<LandmarkTag, 3> tags{{
        {3, "Bass F3", "Line 4 (Bass)", c.indigo},
        {7, "Middle C4", "Floating Ledger", c.accent_text},
        {11, "Treble G4", "Line 2 (Treble)", c.success},
    }};
    const float half_badge_w = std::min(56.0f * scale, std::max(34.0f * scale, kw * 1.80f));
    for (const auto& t : tags) {
      const float cx = a0.x + pad + (static_cast<float>(t.white_idx) + 0.5f) * kw;
      const float by = a0.y + 28.0f * scale;
      const ImVec2 b0(cx - half_badge_w, by);
      const ImVec2 b1(cx + half_badge_w, by + 34.0f * scale);
      dl->AddRectFilled(b0, b1, with_alpha(t.col, 0.16f), 8.0f * scale);
      dl->AddRect(b0, b1, to_u32(t.col), 8.0f * scale, 0, 1.4f * scale);
      dl->PushClipRect(b0, b1, true);
      draw_centered_text(dl, cap_f, cap_px, ImVec2(cx, by + 11.0f * scale), to_u32(t.col), t.name);
      draw_centered_text(dl, cap_f, draw_font_size(9.5f), ImVec2(cx, by + 24.0f * scale),
                         to_u32(c.text_secondary), t.where);
      dl->PopClipRect();
      // Connecting bridge down into lower open white-key apron (clear of black keys)
      const float dot_y = kb_y + 34.0f * scale;
      dl->AddLine(ImVec2(cx, b1.y), ImVec2(cx, dot_y - 4.0f * scale), to_u32(t.col), 1.8f * scale);
      dl->AddCircleFilled(ImVec2(cx, dot_y), 4.0f * scale, to_u32(t.col), 12);
    }
    dl->PopClipRect();
  }

  // Right: Step (line->space) vs Skip (line->line) geometry card with SMuFL clef & noteheads
  {
    const ImVec2 b0(p0.x + w_left + gap, p0.y);
    const ImVec2 b1(p0.x + width, p0.y + h);
    draw_panel_box(dl, b0, b1, r);
    dl->PushClipRect(ImVec2(b0.x + 4.0f * scale, b0.y + 2.0f * scale),
                     ImVec2(b1.x - 4.0f * scale, b1.y - 2.0f * scale), true);
    draw_centered_text(dl, cap_f, cap_px, ImVec2((b0.x + b1.x) * 0.5f, b0.y + 14.0f * scale),
                       to_u32(c.text_secondary), "STEP VS. SKIP");

    const float sx0 = b0.x + 14.0f * scale;
    const float sx1 = b1.x - 14.0f * scale;
    const float sp = 10.5f * scale;
    const float sy0 = b0.y + 44.0f * scale;
    for (int l = 0; l < 5; ++l) {
      const float y = sy0 + static_cast<float>(l) * sp;
      dl->AddLine(ImVec2(sx0, y), ImVec2(sx1, y), to_u32(c.hairline_strong), 1.2f);
    }
    draw_diagram_smufl_glyph(dl, sp, ImVec2(sx0 + 2.0f * scale, sy0 + sp * 3.0f),
                             to_u32(c.text_secondary), kGlyphGClef, false);

    const float notes_x0 = sx0 + 28.0f * scale;
    const float notes_w = std::max(40.0f * scale, sx1 - notes_x0);

    // Step: Line 2 (G4) -> Space 2 (A4)
    const float st_x = notes_x0 + notes_w * 0.27f;
    if (ds().fonts.smufl_font != nullptr) {
      draw_diagram_smufl_glyph(dl, sp, ImVec2(st_x - 10.0f * scale, sy0 + 3.0f * sp),
                               to_u32(c.accent), kGlyphNoteheadBlack, true);
      draw_diagram_smufl_glyph(dl, sp, ImVec2(st_x + 10.0f * scale, sy0 + 2.5f * sp),
                               to_u32(c.accent), kGlyphNoteheadBlack, true);
    } else {
      dl->AddCircleFilled(ImVec2(st_x - 10.0f * scale, sy0 + 3.0f * sp), 4.5f * scale,
                          to_u32(c.accent), 14);
      dl->AddCircleFilled(ImVec2(st_x + 10.0f * scale, sy0 + 2.5f * sp), 4.5f * scale,
                          to_u32(c.accent), 14);
    }
    draw_centered_text(dl, cap_f, cap_px, ImVec2(st_x, b1.y - 34.0f * scale), to_u32(c.accent),
                       "STEP (2nd)");
    draw_centered_text(dl, cap_f, draw_font_size(9.5f), ImVec2(st_x, b1.y - 18.0f * scale),
                       to_u32(c.text_secondary), "Line \xE2\x86\x92 Space");

    // Skip: Line 2 (G4) -> Line 3 (B4)
    const float sk_x = notes_x0 + notes_w * 0.77f;
    if (ds().fonts.smufl_font != nullptr) {
      draw_diagram_smufl_glyph(dl, sp, ImVec2(sk_x - 10.0f * scale, sy0 + 3.0f * sp),
                               to_u32(c.success), kGlyphNoteheadBlack, true);
      draw_diagram_smufl_glyph(dl, sp, ImVec2(sk_x + 10.0f * scale, sy0 + 2.0f * sp),
                               to_u32(c.success), kGlyphNoteheadBlack, true);
    } else {
      dl->AddCircleFilled(ImVec2(sk_x - 10.0f * scale, sy0 + 3.0f * sp), 4.5f * scale,
                          to_u32(c.success), 14);
      dl->AddCircleFilled(ImVec2(sk_x + 10.0f * scale, sy0 + 2.0f * sp), 4.5f * scale,
                          to_u32(c.success), 14);
    }
    draw_centered_text(dl, cap_f, cap_px, ImVec2(sk_x, b1.y - 34.0f * scale),
                       to_u32(c.success_text), "SKIP (3rd)");
    draw_centered_text(dl, cap_f, draw_font_size(9.5f), ImVec2(sk_x, b1.y - 18.0f * scale),
                       to_u32(c.text_secondary), "Line \xE2\x86\x92 Line");
    dl->PopClipRect();
  }
  return clicked;
}

void draw_beat_blocks_diagram(float width, std::size_t active_step_idx, double pulse_phase_0_1) {
  const auto& c = colors();
  const float scale = ImGui::GetStyle().FontScaleDpi;
  const float h = 152.0f * scale;
  const ImVec2 p0 = ImGui::GetCursorScreenPos();
  ImGui::Dummy(ImVec2(width, h));
  ImDrawList* dl = ImGui::GetWindowDrawList();
  ImFont* cap_f = font_for_style(TypeStyle::Caption);
  const float cap_px = draw_font_size(11.0f);

  draw_panel_box(dl, p0, ImVec2(p0.x + width, p0.y + h), 10.0f * scale);
  dl->PushClipRect(ImVec2(p0.x + 4.0f * scale, p0.y + 2.0f * scale),
                   ImVec2(p0.x + width - 4.0f * scale, p0.y + h - 2.0f * scale), true);
  draw_centered_text(dl, cap_f, cap_px, ImVec2(p0.x + width * 0.5f, p0.y + 14.0f * scale),
                     to_u32(c.text_secondary),
                     "PROPORTIONAL BEAT BLOCKS  (1  &  2  &  3  &  4  &)");

  const float pad = 18.0f * scale;
  const float inner_w = width - pad * 2.0f;
  const float row_h = 20.0f * scale;
  const float row_gap = 6.0f * scale;
  const float start_y = p0.y + 30.0f * scale;

  struct RowSpec {
    int blocks;
    const char* label;
    const char* short_label;
    const char* tiny_label;
    ImVec4 col;
  };
  const std::array<RowSpec, 4> rows{{
      {1, "Whole (4 beats)", "Whole", "4", c.indigo},
      {2, "Half (2 beats)", "Half", "2", c.accent},
      {4, "Quarter (1 beat)", "Quarter", "1", c.success},
      {8, "Eighth (1/2 beat)", "Eighth", "1/2", c.warning},
  }};

  const int active_row = (active_step_idx == 0U)                            ? 0
                         : (active_step_idx <= 2U)                          ? 1
                         : (active_step_idx == 5U || active_step_idx == 6U) ? 3
                                                                            : 2;

  const float blk_px = draw_font_size(10.0f);
  for (int r = 0; r < 4; ++r) {
    const float ry = start_y + static_cast<float>(r) * (row_h + row_gap);
    const auto& spec = rows[static_cast<std::size_t>(r)];
    const float bw = inner_w / static_cast<float>(spec.blocks);
    const bool is_cur_row = (r == active_row);
    for (int b = 0; b < spec.blocks; ++b) {
      const ImVec2 b0(p0.x + pad + static_cast<float>(b) * bw + 2.0f * scale, ry);
      const ImVec2 b1(p0.x + pad + static_cast<float>(b + 1) * bw - 2.0f * scale, ry + row_h);
      const ImVec4 col = spec.col;
      dl->AddRectFilled(b0, b1, with_alpha(col, is_cur_row ? 0.28f : 0.12f), 5.0f * scale);
      dl->AddRect(b0, b1, with_alpha(col, is_cur_row ? 0.95f : 0.45f), 5.0f * scale, 0,
                  is_cur_row ? 1.6f * scale : 1.0f);
      if (b == 0) {
        const float box_avail = (b1.x - b0.x) - 8.0f * scale;
        const char* chosen = spec.label;
        if (cap_f != nullptr && cap_f->CalcTextSizeA(blk_px, FLT_MAX, 0.0f, chosen).x > box_avail) {
          chosen = spec.short_label;
          if (cap_f->CalcTextSizeA(blk_px, FLT_MAX, 0.0f, chosen).x > box_avail) {
            chosen = spec.tiny_label;
          }
        }
        dl->PushClipRect(b0, b1, true);
        draw_centered_text(dl, cap_f, blk_px, ImVec2((b0.x + b1.x) * 0.5f, (b0.y + b1.y) * 0.5f),
                           to_u32(c.text_primary), chosen);
        dl->PopClipRect();
      }
    }
  }

  // Pulsing beat ripple indicator along bottom
  const float py = p0.y + h - 14.0f * scale;
  const float px = p0.x + pad + inner_w * static_cast<float>(std::clamp(pulse_phase_0_1, 0.0, 1.0));
  dl->AddLine(ImVec2(p0.x + pad, py), ImVec2(p0.x + pad + inner_w, py), to_u32(c.hairline_strong),
              2.0f * scale);
  dl->AddCircleFilled(ImVec2(px, py), 5.0f * scale, to_u32(c.accent), 14);
  dl->PopClipRect();
}

std::optional<core::MidiPitch>
draw_accidentals_spotlight_diagram(float width, core::MidiPitch highlight_midi,
                                   const std::array<bool, 128>* held_notes) {
  const auto& c = colors();
  const float scale = ImGui::GetStyle().FontScaleDpi;
  const float h = 186.0f * scale;
  const ImVec2 p0 = ImGui::GetCursorScreenPos();
  ImGui::Dummy(ImVec2(width, h));
  ImDrawList* dl = ImGui::GetWindowDrawList();
  ImFont* cap_f = font_for_style(TypeStyle::Caption);
  const float cap_px = draw_font_size(11.0f);

  draw_panel_box(dl, p0, ImVec2(p0.x + width, p0.y + h), 10.0f * scale);
  dl->PushClipRect(ImVec2(p0.x + 4.0f * scale, p0.y + 2.0f * scale),
                   ImVec2(p0.x + width - 4.0f * scale, p0.y + h - 2.0f * scale), true);
  draw_centered_text(dl, cap_f, cap_px, ImVec2(p0.x + width * 0.5f, p0.y + 15.0f * scale),
                     to_u32(c.text_secondary),
                     "SHARP (# = +1 KEY RIGHT)  \xC2\xB7  FLAT (b = -1 KEY LEFT)  "
                     "\xC2\xB7  G MAJOR = F#");

  const float pad = 20.0f * scale;
  const bool show_staff_card = (width >= 560.0f * scale);
  const float staff_box_w = show_staff_card ? 172.0f * scale : 0.0f;
  const float inner_gap = show_staff_card ? 18.0f * scale : 0.0f;
  const float kb_w = std::min(364.0f * scale, width - pad * 2.0f - staff_box_w - inner_gap);
  const float total_w = kb_w + inner_gap + staff_box_w;
  const float kb_x = p0.x + (width - total_w) * 0.5f;
  const float kb_y = p0.y + 68.0f * scale;
  const float kb_h = h - 82.0f * scale;

  std::array<bool, 128> spotlight_keys{};
  spotlight_keys[66] = true; // F#4
  spotlight_keys[70] = true; // Bb4
  std::vector<core::MidiPitch> targets;
  if (highlight_midi > 0U) {
    targets.push_back(highlight_midi);
  }
  const MiniKeyboardSpec kb_spec{
      .start_octave = 4,
      .octaves = 1,
      .held_notes = held_notes,
      .target_notes = targets,
      .spotlight_notes = &spotlight_keys,
      .show_b_and_black_labels = true,
  };
  const auto clicked =
      draw_mini_keyboard_internal(dl, ImVec2(kb_x, kb_y), kb_w, kb_h, kb_spec, scale, true);

  const float kw = kb_w / 7.0f;
  const float arr_y = kb_y - 14.0f * scale;
  const float lbl_y = kb_y - 29.0f * scale;
  const float f_cx = kb_x + 3.5f * kw;
  const float fs_cx = kb_x + 4.0f * kw;
  dl->AddLine(ImVec2(f_cx, arr_y), ImVec2(fs_cx, arr_y), to_u32(c.accent), 2.2f * scale);
  dl->AddTriangleFilled(ImVec2(fs_cx + 2.0f * scale, arr_y),
                        ImVec2(fs_cx - 4.5f * scale, arr_y - 3.5f * scale),
                        ImVec2(fs_cx - 4.5f * scale, arr_y + 3.5f * scale), to_u32(c.accent));
  draw_centered_text(dl, cap_f, cap_px, ImVec2((f_cx + fs_cx) * 0.5f, lbl_y), to_u32(c.accent_text),
                     "F \xE2\x86\x92 F# (+1)");

  const float b_cx = kb_x + 6.5f * kw;
  const float bb_cx = kb_x + 6.0f * kw;
  dl->AddLine(ImVec2(b_cx, arr_y), ImVec2(bb_cx, arr_y), to_u32(c.warning), 2.2f * scale);
  dl->AddTriangleFilled(ImVec2(bb_cx - 2.0f * scale, arr_y),
                        ImVec2(bb_cx + 4.5f * scale, arr_y - 3.5f * scale),
                        ImVec2(bb_cx + 4.5f * scale, arr_y + 3.5f * scale), to_u32(c.warning));
  draw_centered_text(dl, cap_f, cap_px, ImVec2((b_cx + bb_cx) * 0.5f, lbl_y),
                     to_u32(c.warning_text), "B \xE2\x86\x92 Bb (-1)");

  if (show_staff_card) {
    const ImVec2 s0(kb_x + kb_w + inner_gap, p0.y + 38.0f * scale);
    const ImVec2 s1(s0.x + staff_box_w, p0.y + h - 14.0f * scale);
    dl->AddRectFilled(s0, s1, to_u32(c.card_nested_bg), 8.0f * scale);
    dl->AddRect(s0, s1, to_u32(c.hairline), 8.0f * scale, 0, 1.0f);
    draw_centered_text(dl, cap_f, draw_font_size(10.0f),
                       ImVec2((s0.x + s1.x) * 0.5f, s0.y + 13.0f * scale), to_u32(c.accent_text),
                       "G MAJOR KEY SIG");
    const float sx0 = s0.x + 14.0f * scale;
    const float sx1 = s1.x - 14.0f * scale;
    const float sp = 10.5f * scale;
    const float sy0 = s0.y + 42.0f * scale;
    const ImU32 staff_line_col =
        is_dark_theme() ? with_alpha(c.text_secondary, 0.55f) : to_u32(c.hairline_strong);
    for (int l = 0; l < 5; ++l) {
      const float y = sy0 + static_cast<float>(l) * sp;
      dl->AddLine(ImVec2(sx0, y), ImVec2(sx1, y), staff_line_col, 1.2f);
    }
    if (ds().fonts.smufl_font != nullptr) {
      draw_diagram_smufl_glyph(dl, sp, ImVec2(sx0 + 6.0f * scale, sy0 + sp * 3.0f),
                               to_u32(c.text_primary), kGlyphGClef, false);
    }
    const ImVec2 f_pos(sx0 + (sx1 - sx0) * 0.58f, sy0);
    dl->AddCircleFilled(f_pos, 10.0f * scale, with_alpha(c.accent, 0.22f), 16);
    if (ds().fonts.smufl_font != nullptr) {
      draw_diagram_smufl_glyph(dl, sp, f_pos, to_u32(c.accent_text), kGlyphAccidentalSharp, true);
    } else {
      draw_centered_text(dl, cap_f, draw_font_size(13.5f), f_pos, to_u32(c.accent_text), "#");
    }
    draw_centered_text(dl, cap_f, draw_font_size(10.5f),
                       ImVec2((s0.x + s1.x) * 0.5f, s1.y - 12.0f * scale), to_u32(c.text_secondary),
                       "Every F \xE2\x86\x92 F#");
  }
  dl->PopClipRect();
  return clicked;
}

void draw_touch_and_dynamics_diagram(float width, const core::FoundationsEngine& engine) {
  const auto& c = colors();
  const float scale = ImGui::GetStyle().FontScaleDpi;
  const float h = 158.0f * scale;
  const ImVec2 p0 = ImGui::GetCursorScreenPos();
  ImGui::Dummy(ImVec2(width, h));
  ImDrawList* dl = ImGui::GetWindowDrawList();
  ImFont* cap_f = font_for_style(TypeStyle::Caption);
  const float cap_px = draw_font_size(11.0f);

  const float gap = 10.0f * scale;
  const float w_left = width * 0.62f;
  const float w_right = width - w_left - gap;
  const float r = 10.0f * scale;

  // Left: Live Piano-Roll Ribbon (Legato bricks vs Staccato dots)
  {
    const ImVec2 a0 = p0;
    const ImVec2 a1(p0.x + w_left, p0.y + h);
    draw_panel_box(dl, a0, a1, r);
    draw_centered_text(dl, cap_f, cap_px, ImVec2((a0.x + a1.x) * 0.5f, a0.y + 14.0f * scale),
                       to_u32(c.text_secondary),
                       "LIVE TOUCH RIBBON  (LEGATO BRICKS VS. STACCATO DOTS)");

    const float pad = 16.0f * scale;
    const float lane_w = w_left - pad * 2.0f;
    // Reference legend row (measure text width so Staccato never collides with Legato)
    const float ref_y = a0.y + 32.0f * scale;
    const char* leg_txt = "Legato (connected, pedal off)";
    const char* stac_txt = "Staccato (crisp)";
    const float leg_txt_w =
        cap_f != nullptr ? cap_f->CalcTextSizeA(cap_px, FLT_MAX, 0.0f, leg_txt).x : 165.0f * scale;
    const float stac_txt_w =
        cap_f != nullptr ? cap_f->CalcTextSizeA(cap_px, FLT_MAX, 0.0f, stac_txt).x : 90.0f * scale;
    const float leg_end_x = a0.x + pad + 94.0f * scale + leg_txt_w;
    const float stac_total_w = 28.0f * scale + stac_txt_w;
    const bool stac_inline = (leg_end_x + 18.0f * scale + stac_total_w <= a1.x - pad);

    dl->AddRectFilled(ImVec2(a0.x + pad, ref_y),
                      ImVec2(a0.x + pad + 42.0f * scale, ref_y + 12.0f * scale), to_u32(c.success),
                      4.0f * scale);
    dl->AddRectFilled(ImVec2(a0.x + pad + 44.0f * scale, ref_y),
                      ImVec2(a0.x + pad + 86.0f * scale, ref_y + 12.0f * scale), to_u32(c.success),
                      4.0f * scale);
    dl->AddText(cap_f, cap_px, ImVec2(a0.x + pad + 94.0f * scale, ref_y), to_u32(c.success_text),
                leg_txt);

    const float st_x0 = stac_inline ? (leg_end_x + 18.0f * scale) : (a0.x + pad + 5.0f * scale);
    const float st_y = stac_inline ? ref_y : (ref_y + 18.0f * scale);
    dl->AddCircleFilled(ImVec2(st_x0, st_y + 6.0f * scale), 5.0f * scale, to_u32(c.accent), 12);
    dl->AddCircleFilled(ImVec2(st_x0 + 18.0f * scale, st_y + 6.0f * scale), 5.0f * scale,
                        to_u32(c.accent), 12);
    dl->AddText(cap_f, cap_px, ImVec2(st_x0 + 28.0f * scale, st_y), to_u32(c.accent), stac_txt);

    // Live note stream lane
    const float lane_y0 = stac_inline ? (a0.y + 56.0f * scale) : (a0.y + 72.0f * scale);
    const float lane_y1 = a1.y - 22.0f * scale;
    dl->AddRectFilled(ImVec2(a0.x + pad, lane_y0), ImVec2(a0.x + pad + lane_w, lane_y1),
                      to_u32(c.control_bg), 6.0f * scale);

    const auto& notes = engine.recent_touch_notes();
    if (notes.empty()) {
      draw_centered_text(dl, cap_f, cap_px,
                         ImVec2(a0.x + w_left * 0.5f, (lane_y0 + lane_y1) * 0.5f),
                         to_u32(c.text_secondary),
                         "Play C4 \xE2\x86\x92 D4 \xE2\x86\x92 E4 \xE2\x86\x92 F4 smoothly to see "
                         "your touch ribbon");
    } else {
      const double t_end =
          notes.back().release_ms > 0.0 ? notes.back().release_ms : (notes.back().onset_ms + 300.0);
      const double t_start = std::max(0.0, t_end - 4200.0);
      const double span = std::max(500.0, t_end - t_start);
      for (const auto& nr : notes) {
        if (nr.onset_ms < t_start) {
          continue;
        }
        const float x0 = a0.x + pad + static_cast<float>((nr.onset_ms - t_start) / span) * lane_w;
        const double rel = nr.release_ms > 0.0 ? nr.release_ms : (nr.onset_ms + 240.0);
        const float x1 =
            std::min(a0.x + pad + lane_w,
                     std::max(x0 + 8.0f * scale,
                              a0.x + pad + static_cast<float>((rel - t_start) / span) * lane_w));
        const float pitch_norm =
            std::clamp(static_cast<float>(static_cast<int>(nr.midi) - 58) / 14.0f, 0.1f, 0.9f);
        const float cy = lane_y1 - pitch_norm * (lane_y1 - lane_y0);
        const ImU32 col = (nr.legato_checked && nr.legato_ok)          ? to_u32(c.success)
                          : (nr.staccato_checked && nr.staccato_ok)    ? to_u32(c.accent)
                          : (nr.legato_checked || nr.staccato_checked) ? to_u32(c.warning)
                                                                       : to_u32(c.accent);
        dl->AddRectFilled(ImVec2(x0, cy - 6.0f * scale), ImVec2(x1, cy + 6.0f * scale), col,
                          5.0f * scale);
      }
    }
    const auto& m = engine.touch_metrics();
    const std::string stats =
        std::format("Legato clean: {}/{}  \xC2\xB7  Staccato clean: {}/{}", m.legato_clean,
                    m.legato_transitions, m.staccato_clean, m.staccato_notes);
    draw_centered_text(dl, cap_f, cap_px, ImVec2((a0.x + a1.x) * 0.5f, a1.y - 11.0f * scale),
                       to_u32(c.text_secondary), stats.c_str());
  }

  // Right: Velocity Arc Meter (p velvet <62 vs f arm-weight >82)
  {
    const ImVec2 b0(p0.x + w_left + gap, p0.y);
    const ImVec2 b1(p0.x + width, p0.y + h);
    draw_panel_box(dl, b0, b1, r);
    draw_centered_text(dl, cap_f, cap_px, ImVec2((b0.x + b1.x) * 0.5f, b0.y + 14.0f * scale),
                       to_u32(c.text_secondary), "DYNAMICS METER (p VS. f)");

    const ImVec2 center((b0.x + b1.x) * 0.5f, b1.y - 40.0f * scale);
    const float rad = std::min(w_right * 0.36f, 64.0f * scale);
    constexpr float kPi = std::numbers::pi_v<float>;

    auto draw_arc_seg = [&](float t0, float t1, ImU32 col, float thickness) {
      dl->PathClear();
      dl->PathArcTo(center, rad, kPi + t0 * kPi, kPi + t1 * kPi, 24);
      dl->PathStroke(col, 0, thickness);
    };

    // p zone (0..62/127), mf neutral (62..82), f zone (82..127)
    draw_arc_seg(0.0f, 62.0f / 127.0f, to_u32(c.accent), 8.0f * scale);
    draw_arc_seg(62.0f / 127.0f, 82.0f / 127.0f, to_u32(c.hairline_strong), 6.0f * scale);
    draw_arc_seg(82.0f / 127.0f, 1.0f, to_u32(c.warning), 8.0f * scale);

    // Needle for live velocity (dimmed at rest until first note is played)
    const std::uint8_t vel = engine.touch_metrics().last_velocity;
    const float frac = (vel > 0U) ? (static_cast<float>(vel) / 127.0f) : 0.5f;
    const float ang = kPi + frac * kPi;
    const ImU32 needle_col =
        (vel > 0U) ? to_u32(c.text_primary) : with_alpha(c.text_tertiary, 0.45f);
    dl->AddLine(center,
                ImVec2(center.x + std::cos(ang) * (rad - 8.0f * scale),
                       center.y + std::sin(ang) * (rad - 8.0f * scale)),
                needle_col, 2.6f * scale);
    dl->AddCircleFilled(center, 5.0f * scale, needle_col, 14);

    draw_centered_text(dl, cap_f, cap_px, ImVec2(center.x - rad * 0.85f, center.y + 12.0f * scale),
                       to_u32(c.accent), "p (<62)");
    draw_centered_text(dl, cap_f, cap_px, ImVec2(center.x + rad * 0.85f, center.y + 12.0f * scale),
                       to_u32(c.warning_text), "f (>82)");
    const std::string vlbl = vel > 0U ? std::format("Vel {}", vel) : std::string("Play to meter");
    draw_centered_text(dl, cap_f, cap_px, ImVec2(center.x, b1.y - 12.0f * scale),
                       to_u32(c.text_primary), vlbl.c_str());
  }
}

void draw_syncopated_pedal_wave_diagram(float width, const core::FoundationsEngine& engine) {
  const auto& c = colors();
  const float scale = ImGui::GetStyle().FontScaleDpi;
  const float h = 152.0f * scale;
  const ImVec2 p0 = ImGui::GetCursorScreenPos();
  ImGui::Dummy(ImVec2(width, h));
  ImDrawList* dl = ImGui::GetWindowDrawList();
  ImFont* cap_f = font_for_style(TypeStyle::Caption);
  const float cap_px = draw_font_size(11.0f);

  draw_panel_box(dl, p0, ImVec2(p0.x + width, p0.y + h), 10.0f * scale);
  dl->PushClipRect(ImVec2(p0.x + 4.0f * scale, p0.y + 2.0f * scale),
                   ImVec2(p0.x + width - 4.0f * scale, p0.y + h - 2.0f * scale), true);
  draw_centered_text(dl, cap_f, cap_px, ImVec2(p0.x + width * 0.5f, p0.y + 14.0f * scale),
                     to_u32(c.text_secondary),
                     "SYNCOPATED PEDAL TIMING (HANDS PLAY \xE2\x86\x92 FOOT CATCHES \xE2\x86\x92 "
                     "LIFT ON NEXT CHORD)");

  const float foot_lbl_w = cap_f != nullptr
                               ? cap_f->CalcTextSizeA(cap_px, FLT_MAX, 0.0f, "FOOT (CC 64)").x
                               : 68.0f * scale;
  const float pad_l = std::max(96.0f * scale, foot_lbl_w + 28.0f * scale);
  const float pad_r = 20.0f * scale;
  const float lane_w = std::max(120.0f * scale, width - pad_l - pad_r);
  const float hands_y = p0.y + 42.0f * scale;
  const float foot_y = p0.y + 92.0f * scale;

  dl->AddText(cap_f, cap_px, ImVec2(p0.x + 16.0f * scale, hands_y + 4.0f * scale),
              to_u32(c.text_secondary), "HANDS");
  dl->AddText(cap_f, cap_px, ImVec2(p0.x + 16.0f * scale, foot_y + 6.0f * scale),
              to_u32(c.text_secondary), "FOOT (CC 64)");

  static constexpr std::array<const char*, 4> kChords{"I · C Major", "IV · F Major", "V · G Major",
                                                      "I · C Major"};
  const float seg = lane_w / 4.0f;
  const std::size_t active = engine.active_step_index();

  for (int i = 0; i < 4; ++i) {
    const float x0 = p0.x + pad_l + static_cast<float>(i) * seg;
    const float x1 = x0 + seg - 8.0f * scale;
    const bool done = static_cast<std::size_t>(i) < active;
    const bool cur = static_cast<std::size_t>(i) == active;
    const ImVec4 col = done ? c.success : (cur ? c.accent : c.text_tertiary);

    // Hands chord block
    dl->AddRectFilled(ImVec2(x0, hands_y), ImVec2(x1, hands_y + 24.0f * scale),
                      with_alpha(col, cur ? 0.28f : 0.14f), 6.0f * scale);
    dl->AddRect(ImVec2(x0, hands_y), ImVec2(x1, hands_y + 24.0f * scale), to_u32(col), 6.0f * scale,
                0, cur ? 1.8f * scale : 1.0f);
    draw_centered_text(dl, cap_f, cap_px, ImVec2((x0 + x1) * 0.5f, hands_y + 12.0f * scale),
                       to_u32(c.text_primary), kChords[static_cast<std::size_t>(i)]);

    // Syncopated pedal wave: UP briefly at chord onset, then DOWN until next chord
    const float up_y = foot_y + 4.0f * scale;
    const float dn_y = foot_y + 24.0f * scale;
    const float catch_x = x0 + seg * 0.16f;
    const float lift_x = x1 + 4.0f * scale;
    const ImU32 wcol = to_u32(done ? c.success : c.accent);

    dl->AddLine(ImVec2(x0, up_y), ImVec2(catch_x, dn_y), wcol, 2.4f * scale);
    dl->AddLine(ImVec2(catch_x, dn_y), ImVec2(lift_x - 6.0f * scale, dn_y), wcol, 2.4f * scale);
    if (i < 3) {
      dl->AddLine(ImVec2(lift_x - 6.0f * scale, dn_y), ImVec2(lift_x + 4.0f * scale, up_y), wcol,
                  2.4f * scale);
    }
  }

  // Live stepped CC 64 pedal trace overlay from FoundationsEngine::recent_pedal_trace()
  const auto& trace = engine.recent_pedal_trace();
  if (trace.size() >= 2U && !engine.touch_metrics().pedal_skipped) {
    const double t_end = trace.back().time_ms;
    const double t_start = std::max(0.0, t_end - 5600.0);
    const double span = std::max(600.0, t_end - t_start);
    const float up_y = foot_y + 4.0f * scale;
    const float dn_y = foot_y + 24.0f * scale;
    const ImU32 live_col = to_u32(c.warning);

    auto tx = [&](double t) {
      return p0.x + pad_l + static_cast<float>(std::clamp((t - t_start) / span, 0.0, 1.0)) * lane_w;
    };
    for (std::size_t ti = 1U; ti < trace.size(); ++ti) {
      if (trace[ti].time_ms < t_start) {
        continue;
      }
      const float x0 = tx(std::max(t_start, trace[ti - 1U].time_ms));
      const float x1 = tx(trace[ti].time_ms);
      const float y_prev = trace[ti - 1U].pedal_down ? dn_y : up_y;
      const float y_cur = trace[ti].pedal_down ? dn_y : up_y;
      dl->AddLine(ImVec2(x0, y_prev), ImVec2(x1, y_prev), live_col, 2.2f * scale);
      if (y_prev != y_cur) {
        dl->AddLine(ImVec2(x1, y_prev), ImVec2(x1, y_cur), live_col, 2.2f * scale);
      }
      if (trace[ti].is_chord_onset) {
        dl->AddCircleFilled(ImVec2(x1, hands_y + 26.0f * scale), 3.4f * scale, live_col, 10);
      }
    }
  }

  // Live CC 64 indicator along bottom
  const std::string ped_status =
      engine.touch_metrics().pedal_skipped
          ? std::string("Pedal skipped · Chord-only mode active")
          : std::format("Live Sustain Pedal: {}  \xC2\xB7  Clean changes: {}",
                        engine.damper_pedal_down() ? "DOWN (holding)" : "UP (clear)",
                        engine.touch_metrics().pedal_changes_clean);
  draw_centered_text(dl, cap_f, cap_px, ImVec2(p0.x + width * 0.5f, p0.y + h - 13.0f * scale),
                     to_u32(engine.damper_pedal_down() ? c.success_text : c.text_secondary),
                     ped_status.c_str());
  dl->PopClipRect();
}

void draw_technique_checkpoint_diagram(float width, core::TechniqueCheckpointId id,
                                       const TechniqueLiveTelemetry& telemetry) {
  const auto& c = colors();
  const float scale = ImGui::GetStyle().FontScaleDpi;
  const float h =
      (id == core::TechniqueCheckpointId::ThumbUnder) ? (132.0f * scale) : (112.0f * scale);
  const ImVec2 p0 = ImGui::GetCursorScreenPos();
  ImGui::Dummy(ImVec2(width, h));
  ImDrawList* dl = ImGui::GetWindowDrawList();
  ImFont* cap_f = font_for_style(TypeStyle::Caption);
  const float cap_px = draw_font_size(11.0f);

  draw_panel_box(dl, p0, ImVec2(p0.x + width, p0.y + h), 10.0f * scale);
  dl->PushClipRect(ImVec2(p0.x + 4.0f * scale, p0.y + 2.0f * scale),
                   ImVec2(p0.x + width - 4.0f * scale, p0.y + h - 2.0f * scale), true);
  const float cx = p0.x + width * 0.5f;
  const float kb_y = p0.y + h - 28.0f * scale;
  if (id != core::TechniqueCheckpointId::ThumbUnder) {
    dl->AddLine(ImVec2(p0.x + 28.0f * scale, kb_y), ImVec2(p0.x + width - 28.0f * scale, kb_y),
                to_u32(c.hairline_strong), 2.2f * scale);
  }

  auto any_held_in = [&](int lo, int hi) -> bool {
    if (telemetry.held_notes == nullptr) {
      return false;
    }
    for (int m = std::max(0, lo); m <= std::min(127, hi); ++m) {
      if ((*telemetry.held_notes)[static_cast<std::size_t>(m)]) {
        return true;
      }
    }
    return false;
  };

  switch (id) {
  case core::TechniqueCheckpointId::ThumbUnder: {
    // 1-octave C4-B4 keyboard with live MIDI highlights + curved thumb-glide tunnel under E4 -> F4
    const float kb_w = std::min(width - 48.0f * scale, 340.0f * scale);
    const float kb_x = cx - kb_w * 0.5f;
    const float mk_y = p0.y + 42.0f * scale;
    const float mk_h = 68.0f * scale;
    const std::array<core::MidiPitch, 4> scale_targets{60, 62, 64, 65};
    const MiniKeyboardSpec spec{
        .start_octave = 4,
        .octaves = 1,
        .held_notes = telemetry.held_notes,
        .target_notes = scale_targets,
    };
    (void)draw_mini_keyboard_internal(dl, ImVec2(kb_x, mk_y), kb_w, mk_h, spec, scale, false);
    const float kw = kb_w / 7.0f;
    const float x_c = kb_x + kw * 0.5f;
    const float x_e = kb_x + kw * 2.5f;
    const float x_f = kb_x + kw * 3.5f;
    const float glide_y = mk_y + mk_h + 9.0f * scale;
    dl->AddBezierCubic(ImVec2(x_c, glide_y - 2.0f * scale), ImVec2(x_e, glide_y + 7.0f * scale),
                       ImVec2(x_e + 8.0f * scale, glide_y + 7.0f * scale),
                       ImVec2(x_f, glide_y - 2.0f * scale), to_u32(c.success), 2.6f * scale);
    dl->AddCircleFilled(ImVec2(x_f, glide_y - 2.0f * scale), 4.0f * scale, to_u32(c.success), 12);
    draw_centered_text(dl, cap_f, cap_px, ImVec2(cx, p0.y + 18.0f * scale), to_u32(c.success_text),
                       "HORIZONTAL THUMB GLIDE UNDER 3 (C\xE2\x86\x92"
                       "D\xE2\x86\x92"
                       "E\xE2\x86\x92"
                       "F)");
    break;
  }
  case core::TechniqueCheckpointId::WristRotation: {
    const float r = std::min(28.0f * scale, width * 0.10f);
    const ImVec2 pivot(cx, kb_y - 26.0f * scale);
    const bool low_held = any_held_in(45, 51);
    const bool high_held = any_held_in(52, 60);
    const float tilt = low_held ? -12.0f * scale : (high_held ? 12.0f * scale : 8.0f * scale);
    dl->AddCircle(pivot, r, to_u32(c.accent), 28, 2.2f * scale);
    dl->AddLine(ImVec2(pivot.x - r * 0.9f, pivot.y + tilt),
                ImVec2(pivot.x + r * 0.9f, pivot.y - tilt), to_u32(c.success), 3.2f * scale);
    dl->AddCircleFilled(pivot, 5.0f * scale, to_u32(c.text_primary), 14);
    const float side_off = std::min(r + 44.0f * scale, std::max(r + 28.0f * scale, width * 0.28f));
    draw_centered_text(dl, cap_f, cap_px,
                       ImVec2(std::max(p0.x + 36.0f * scale, pivot.x - side_off), pivot.y),
                       to_u32(low_held ? c.success_text : c.text_secondary), "5 (Low)");
    draw_centered_text(dl, cap_f, cap_px,
                       ImVec2(std::min(p0.x + width - 40.0f * scale, pivot.x + side_off), pivot.y),
                       to_u32(high_held ? c.success_text : c.text_secondary), "1 (Thumb)");
    draw_centered_text(dl, cap_f, cap_px, ImVec2(cx, p0.y + 16.0f * scale), to_u32(c.accent_text),
                       "GENTLE DOORKNOB FOREARM ROTATION  (NO FINGER STRAIN)");
    break;
  }
  case core::TechniqueCheckpointId::ArmWeightVoicing: {
    const float half_span = std::min(90.0f * scale, std::max(44.0f * scale, width * 0.25f));
    const float x_l = cx - half_span;
    const float x_r = cx + half_span;
    const float vel_boost =
        (telemetry.last_velocity > 0U)
            ? std::clamp(static_cast<float>(telemetry.last_velocity) / 127.0f, 0.2f, 1.0f)
            : 0.65f;
    dl->AddLine(ImVec2(x_l, kb_y - 34.0f * scale), ImVec2(x_r, kb_y - 16.0f * scale),
                to_u32(c.accent), 3.4f * scale);
    dl->AddCircleFilled(ImVec2(x_l, kb_y - 34.0f * scale), 6.0f * scale, to_u32(c.text_tertiary),
                        16);
    dl->AddCircleFilled(ImVec2(x_r, kb_y - 16.0f * scale), (6.0f + 5.5f * vel_boost) * scale,
                        to_u32(c.success), 18);
    draw_centered_text(dl, cap_f, cap_px, ImVec2(x_l, kb_y + 12.0f * scale),
                       to_u32(c.text_secondary), "Inner voices (light)");
    draw_centered_text(dl, cap_f, cap_px, ImVec2(x_r, kb_y + 12.0f * scale), to_u32(c.success_text),
                       "Pinky 4/5 (singing!)");
    draw_centered_text(dl, cap_f, cap_px, ImVec2(cx, p0.y + 16.0f * scale), to_u32(c.success_text),
                       "LEAN NATURAL ARM WEIGHT TOWARD MELODY SIDE");
    break;
  }
  case core::TechniqueCheckpointId::LhStrideArc: {
    const float half_span = std::min(120.0f * scale, std::max(56.0f * scale, width * 0.30f));
    const float x_bass = cx - half_span;
    const float x_chd = cx + half_span;
    const bool bass_hit = any_held_in(28, 48);
    const bool chd_hit = any_held_in(52, 65);
    dl->AddCircleFilled(ImVec2(x_bass, kb_y), (bass_hit ? 9.5f : 7.0f) * scale, to_u32(c.indigo),
                        16);
    dl->AddCircleFilled(ImVec2(x_chd, kb_y), (chd_hit ? 9.5f : 7.0f) * scale, to_u32(c.success),
                        16);
    dl->AddBezierQuadratic(ImVec2(x_bass, kb_y - 4.0f * scale), ImVec2(cx, kb_y - 36.0f * scale),
                           ImVec2(x_chd, kb_y - 4.0f * scale), to_u32(c.success), 3.0f * scale);
    draw_centered_text(dl, cap_f, cap_px, ImVec2(x_bass, kb_y + 14.0f * scale),
                       to_u32(c.text_primary), "Bass Note");
    draw_centered_text(dl, cap_f, cap_px, ImVec2(x_chd, kb_y + 14.0f * scale),
                       to_u32(c.success_text), "Touch Chord Silently");
    draw_centered_text(dl, cap_f, cap_px, ImVec2(cx, p0.y + 16.0f * scale), to_u32(c.accent_text),
                       "LOW SHALLOW RAINBOW ARC \xE2\x80\x94 SWEEP EARLY, LAND SOFT");
    break;
  }
  case core::TechniqueCheckpointId::RelaxedOctaves: {
    const float span = std::min(width - 120.0f * scale, 320.0f * scale);
    const float x0 = cx - span * 0.5f;
    const float step = span * 0.5f;
    for (int i = 0; i < 3; ++i) {
      const float xa = x0 + static_cast<float>(i) * step;
      const float xb = xa + step;
      dl->AddCircleFilled(ImVec2(xa, kb_y), 6.0f * scale, to_u32(c.accent), 16);
      if (i < 2) {
        dl->AddBezierQuadratic(ImVec2(xa, kb_y - 4.0f * scale),
                               ImVec2((xa + xb) * 0.5f, kb_y - 44.0f * scale),
                               ImVec2(xb, kb_y - 4.0f * scale), to_u32(c.success), 2.6f * scale);
      }
    }
    draw_centered_text(dl, cap_f, cap_px, ImVec2(cx, kb_y + 14.0f * scale),
                       to_u32(c.text_secondary),
                       "Drop \xE2\x86\x92 Sound \xE2\x86\x92 Bounce & Release Bridge");
    draw_centered_text(dl, cap_f, cap_px, ImVec2(cx, p0.y + 16.0f * scale), to_u32(c.success_text),
                       "ELASTIC WRIST BOUNCE  (RELEASE BETWEEN EVERY OCTAVE)");
    break;
  }
  }
  dl->PopClipRect();
}

} // namespace selfano::ui
