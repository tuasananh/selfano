#include "ui/rhythm_tap_view.hpp"

#include "core/pitch.hpp"
#include "core/rhythm_tap_engine.hpp"

#include "ui/design_system.hpp"
#include "ui/icons.hpp"
#include "ui/virtual_piano.hpp"
#include "ui/widgets.hpp"

#include "imgui.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <format>
#include <string>

namespace selfano::ui {

void RhythmTapView::update(double dt_ms, bool& out_click, bool& out_accent, bool& out_chime) {
  const auto tk = engine_.update(dt_ms);
  out_click = tk.metronome_click;
  out_accent = tk.metronome_accent;
  out_chime = tk.just_completed;
}

void RhythmTapView::on_note_on(core::MidiPitch midi) {
  if (engine_.state() == core::RhythmPlaybackState::Idle ||
      engine_.state() == core::RhythmPlaybackState::Completed) {
    engine_.start();
    return;
  }
  (void)engine_.on_tap(midi);
}

VirtualPianoHighlights
RhythmTapView::virtual_piano_highlights(const std::array<bool, 128>& held_notes) const {
  VirtualPianoHighlights hi{};
  hi.held = held_notes;
  if (engine_.preset().two_hand_polyrhythm) {
    hi.target[48] = true; // C3 LH tap anchor
    hi.target[64] = true; // E4 RH tap anchor
  } else {
    hi.target[60] = true; // C4 any-key tap anchor
  }
  return hi;
}

void RhythmTapView::draw_beat_lane(float width) const {
  const auto& c = colors();
  const auto& preset = engine_.preset();
  const float scale = ImGui::GetStyle().FontScaleDpi;
  const bool two_hand = preset.two_hand_polyrhythm;
  const float lane_h = (two_hand ? 186.0f : 128.0f) * scale;
  const float gauge_gap = 8.0f * scale;
  const float gauge_h = 44.0f * scale;
  const float total_h = lane_h + gauge_gap + gauge_h;

  const ImVec2 p0 = ImGui::GetCursorScreenPos();
  ImGui::Dummy(ImVec2(width, total_h));
  ImDrawList* dl = ImGui::GetWindowDrawList();
  ImFont* cap_f = font_for_style(TypeStyle::Caption);
  ImFont* head_f = font_for_style(TypeStyle::Headline);
  const float cap_px = draw_font_size(11.0f);
  const float head_px = draw_font_size(12.5f);

  auto draw_txt = [&](ImFont* font, float px, ImVec2 pos, ImU32 col, const char* text) {
    if (font != nullptr) {
      dl->AddText(font, px, pos, col, text);
    } else {
      dl->AddText(pos, col, text);
    }
  };
  auto calc_txt = [&](ImFont* font, float px, const char* text) -> ImVec2 {
    return (font != nullptr) ? font->CalcTextSizeA(px, 1e6f, 0.0f, text)
                             : ImGui::CalcTextSize(text);
  };

  dl->AddRectFilled(p0, ImVec2(p0.x + width, p0.y + lane_h), to_u32(c.card_elevated_bg),
                    10.0f * scale);
  dl->AddRect(p0, ImVec2(p0.x + width, p0.y + lane_h), to_u32(c.hairline), 10.0f * scale, 0,
              1.0f * scale);

  const float pad_l = (two_hand ? 94.0f : 52.0f) * scale;
  const float pad_r = 24.0f * scale;
  const float lane_x0 = p0.x + pad_l;
  const float lane_w = std::max(140.0f * scale, width - pad_l - pad_r);
  const double total_beats = std::max(1.0, engine_.total_beats());
  const double beat_ms = 60000.0 / std::max(30.0, engine_.bpm());
  const double tol_beats = engine_.tolerance_ms() / beat_ms;
  const float pocket_half_px =
      std::max(5.0f * scale, static_cast<float>(tol_beats / total_beats) * lane_w);

  auto beat_to_x = [&](double b) {
    return lane_x0 + static_cast<float>(std::clamp(b / total_beats, 0.0, 1.0)) * lane_w;
  };

  // Vertical beat grid, half-beat subdivision ticks & barlines
  const int n_beats = preset.beats_per_bar * preset.total_bars;
  const ImU32 beat_line_col =
      is_dark_theme() ? with_alpha(c.hairline_strong, 0.60f) : to_u32(c.hairline);
  const float grid_bot_y =
      two_hand ? (p0.y + lane_h - 22.0f * scale) : (p0.y + lane_h - 26.0f * scale);
  for (int b = 0; b <= n_beats; ++b) {
    const float x = beat_to_x(static_cast<double>(b));
    const bool is_barline = (b % preset.beats_per_bar) == 0;
    dl->AddLine(ImVec2(x, p0.y + 18.0f * scale), ImVec2(x, grid_bot_y),
                is_barline ? to_u32(c.hairline_strong) : beat_line_col,
                (is_barline ? 1.8f : 1.0f) * scale);
    if (b < n_beats) {
      const int beat_in_bar = (b % preset.beats_per_bar) + 1;
      const std::string lbl = std::format("{}", beat_in_bar);
      const ImVec2 sz = calc_txt(cap_f, cap_px, lbl.c_str());
      draw_txt(cap_f, cap_px, ImVec2(x - sz.x * 0.5f, p0.y + 4.0f * scale),
               to_u32(is_barline ? c.text_primary : c.text_secondary), lbl.c_str());
      // Half-beat subdivision tick
      const float sub_x = beat_to_x(static_cast<double>(b) + 0.5);
      dl->AddLine(ImVec2(sub_x, p0.y + 22.0f * scale), ImVec2(sub_x, p0.y + 28.0f * scale),
                  with_alpha(c.hairline_strong, 0.45f), 1.0f * scale);
    }
  }

  auto lane_y = [&](core::RhythmHandLane hand) -> float {
    if (!two_hand) {
      return p0.y + lane_h * 0.52f;
    }
    return (hand == core::RhythmHandLane::RightHand) ? (p0.y + lane_h * 0.34f)
                                                     : (p0.y + lane_h * 0.72f);
  };

  if (two_hand) {
    const float ry = lane_y(core::RhythmHandLane::RightHand);
    const float ly = lane_y(core::RhythmHandLane::LeftHand);
    dl->AddLine(ImVec2(lane_x0, ry), ImVec2(lane_x0 + lane_w, ry), to_u32(c.hairline_strong),
                2.0f * scale);
    dl->AddLine(ImVec2(lane_x0, ly), ImVec2(lane_x0 + lane_w, ly), to_u32(c.hairline_strong),
                2.0f * scale);
    draw_txt(head_f, head_px, ImVec2(p0.x + 12.0f * scale, ry - head_px * 0.5f), to_u32(c.accent),
             "RH (>=C4)");
    draw_txt(head_f, head_px, ImVec2(p0.x + 12.0f * scale, ly - head_px * 0.5f), to_u32(c.indigo),
             "LH (<C4)");
  } else {
    const float sy = lane_y(core::RhythmHandLane::Single);
    dl->AddLine(ImVec2(lane_x0, sy), ImVec2(lane_x0 + lane_w, sy), to_u32(c.hairline_strong),
                2.2f * scale);
    draw_txt(head_f, head_px, ImVec2(p0.x + 12.0f * scale, sy - head_px * 0.5f),
             to_u32(c.text_secondary), "TAP");
  }

  // Draw translucent +/- tolerance pocket halos behind each target node
  for (const auto& t : engine_.targets()) {
    const float x = beat_to_x(t.beat_pos);
    const float y = lane_y(t.hand);
    const float px0 = std::max(lane_x0, x - pocket_half_px);
    const float px1 = std::min(lane_x0 + lane_w, x + pocket_half_px);
    const ImVec4 halo_col =
        t.hit ? ((t.grade == core::TapTimingGrade::OnBeat) ? c.success : c.warning)
              : ((t.hand == core::RhythmHandLane::LeftHand) ? c.indigo : c.accent);
    dl->AddRectFilled(ImVec2(px0, y - 11.0f * scale), ImVec2(px1, y + 11.0f * scale),
                      with_alpha(halo_col, is_dark_theme() ? 0.14f : 0.10f), 6.0f * scale);
  }

  // Draw target rhythm nodes + directional hit-deviation stems
  for (const auto& t : engine_.targets()) {
    const float x = beat_to_x(t.beat_pos);
    const float y = lane_y(t.hand);
    ImVec4 fill = (t.hand == core::RhythmHandLane::LeftHand) ? c.indigo : c.accent;
    if (t.hit) {
      fill = (t.grade == core::TapTimingGrade::OnBeat) ? c.success : c.warning;
    } else if (t.missed) {
      fill = c.danger;
    }
    const float rad = (t.hit ? 9.5f : 8.0f) * scale;
    dl->AddCircleFilled(ImVec2(x, y), rad, to_u32(fill), 20);
    dl->AddCircle(ImVec2(x, y), rad + 1.5f * scale, to_u32(c.card_elevated_bg), 20, 1.5f * scale);

    if (t.hit && std::abs(t.error_ms) >= 5.0) {
      const float err_px =
          std::clamp(static_cast<float>((t.error_ms / beat_ms) / total_beats) * lane_w,
                     -pocket_half_px * 1.4f, pocket_half_px * 1.4f);
      const float hx = std::clamp(x + err_px, lane_x0, lane_x0 + lane_w);
      dl->AddLine(ImVec2(x, y - rad - 3.0f * scale), ImVec2(hx, y - rad - 9.0f * scale),
                  to_u32(fill), 1.8f * scale);
    }

    if (!t.count_label.empty()) {
      const ImVec2 sz = calc_txt(cap_f, cap_px, t.count_label.c_str());
      const ImVec2 lp(std::round(x - sz.x * 0.5f), std::round(y + rad + 5.0f * scale));
      dl->AddRectFilled(ImVec2(lp.x - 3.0f * scale, lp.y - 1.0f * scale),
                        ImVec2(lp.x + sz.x + 3.0f * scale, lp.y + sz.y + 1.0f * scale),
                        to_u32(c.card_elevated_bg), 3.0f * scale);
      draw_txt(cap_f, cap_px, lp, to_u32(c.text_secondary), t.count_label.c_str());
    }
  }

  // Draw live tap markers (small dots showing exact played timing)
  for (const auto& m : engine_.tap_markers()) {
    const float x = beat_to_x(m.beat_pos);
    const float y = lane_y(m.hand) - 16.0f * scale;
    const ImVec4 col = (m.grade == core::TapTimingGrade::OnBeat)  ? c.success
                       : (m.grade == core::TapTimingGrade::Extra) ? c.danger
                                                                  : c.warning;
    dl->AddCircleFilled(ImVec2(x, y), 3.8f * scale, to_u32(col), 12);
  }

  // Moving playhead cursor
  if (engine_.state() == core::RhythmPlaybackState::Running) {
    const float px = beat_to_x(engine_.current_beat());
    dl->AddLine(ImVec2(px, p0.y + 14.0f * scale), ImVec2(px, p0.y + lane_h - 14.0f * scale),
                to_u32(c.accent), 2.5f * scale);
  }

  // Rush vs. Drag Timing Pocket Centerline Gauge (44px)
  const ImVec2 g0(p0.x, p0.y + lane_h + gauge_gap);
  const ImVec2 g1(p0.x + width, g0.y + gauge_h);
  dl->AddRectFilled(g0, g1, to_u32(c.card_nested_bg), 10.0f * scale);
  dl->AddRect(g0, g1, to_u32(c.hairline), 10.0f * scale, 0, 1.0f * scale);

  const float gx0 = g0.x + 68.0f * scale;
  const float gx1 = g1.x - 68.0f * scale;
  const float gcx = (gx0 + gx1) * 0.5f;
  const float gcy = g0.y + gauge_h * 0.58f;
  const float gspan = std::max(40.0f * scale, (gx1 - gx0) * 0.5f);
  const double max_ms = std::max(80.0, engine_.tolerance_ms() * 1.4);
  const float green_half = static_cast<float>(std::min(1.0, 45.0 / max_ms)) * gspan;

  // Pocket zone & centerline
  dl->AddRectFilled(ImVec2(gcx - green_half, gcy - 5.0f * scale),
                    ImVec2(gcx + green_half, gcy + 5.0f * scale),
                    with_alpha(c.success, is_dark_theme() ? 0.24f : 0.18f), 4.0f * scale);
  dl->AddLine(ImVec2(gx0, gcy), ImVec2(gx1, gcy), to_u32(c.hairline_strong), 1.5f * scale);
  dl->AddLine(ImVec2(gcx, gcy - 9.0f * scale), ImVec2(gcx, gcy + 9.0f * scale), to_u32(c.success),
              1.6f * scale);

  const float tiny_px = draw_font_size(10.0f);
  draw_txt(cap_f, tiny_px, ImVec2(g0.x + 12.0f * scale, gcy - tiny_px * 0.5f),
           to_u32(c.warning_text), "RUSH (-)");
  const ImVec2 late_sz = calc_txt(cap_f, tiny_px, "DRAG (+)");
  draw_txt(cap_f, tiny_px, ImVec2(g1.x - 12.0f * scale - late_sz.x, gcy - tiny_px * 0.5f),
           to_u32(c.warning_text), "DRAG (+)");

  double err_sum = 0.0;
  int err_cnt = 0;
  for (const auto& t : engine_.targets()) {
    if (!t.hit) {
      continue;
    }
    err_sum += t.error_ms;
    ++err_cnt;
    const float norm = static_cast<float>(std::clamp(t.error_ms / max_ms, -1.0, 1.0));
    const float tx = gcx + norm * gspan;
    const ImVec4 col = (t.grade == core::TapTimingGrade::OnBeat) ? c.success : c.warning;
    dl->AddCircleFilled(ImVec2(tx, gcy), 3.6f * scale, with_alpha(col, 0.78f), 12);
  }

  std::string bias_lbl = "TIMING POCKET  \xC2\xB7  TAP TO MEASURE RUSH / DRAG";
  ImVec4 bias_col = c.text_tertiary;
  if (err_cnt > 0) {
    const double mean_ms = err_sum / static_cast<double>(err_cnt);
    const float norm = static_cast<float>(std::clamp(mean_ms / max_ms, -1.0, 1.0));
    const float mx = gcx + norm * gspan;
    const bool in_pocket = std::abs(mean_ms) <= 30.0;
    bias_col = in_pocket ? c.success_text : c.warning_text;
    dl->AddTriangleFilled(
        ImVec2(mx, gcy - 5.0f * scale), ImVec2(mx - 4.5f * scale, gcy - 12.0f * scale),
        ImVec2(mx + 4.5f * scale, gcy - 12.0f * scale), to_u32(in_pocket ? c.success : c.warning));
    bias_lbl = in_pocket
                   ? std::format("IN THE POCKET  \xC2\xB7  AVG {:+.0f} ms", mean_ms)
                   : std::format("{}  \xC2\xB7  AVG {:+.0f} ms",
                                 mean_ms < 0.0 ? "RUSHING SLIGHTLY" : "DRAGGING SLIGHTLY", mean_ms);
  }
  const ImVec2 bsz = calc_txt(cap_f, tiny_px, bias_lbl.c_str());
  draw_txt(cap_f, tiny_px, ImVec2(std::round(gcx - bsz.x * 0.5f), g0.y + 4.0f * scale),
           to_u32(bias_col), bias_lbl.c_str());
}

void RhythmTapView::draw() {
  const auto& c = colors();
  const float scale = ImGui::GetStyle().FontScaleDpi;

  if (ImGui::BeginChild("##rhythm_tap_scroll", ImVec2(0.0f, 0.0f))) {
    const float avail_w = std::max(80.0f, ImGui::GetContentRegionAvail().x - 6.0f * scale);
    const float max_w = avail_w;

    ImGui::BeginGroup();
    ImGui::PushItemWidth(max_w);

    // Unified 32px Stage Header
    const float hdr_y = ImGui::GetCursorPosY();
    const float hdr_h = 32.0f * scale;
    {
      ScopedFont tf(TypeStyle::Title);
      ImGui::SetCursorPosY(row_center_y(hdr_y, hdr_h, ImGui::GetTextLineHeight()));
      ImGui::TextUnformatted("Rhythm Tap");
    }
    ImGui::SameLine(0.0f, 10.0f * scale);
    ImGui::SetCursorPosY(row_center_y(hdr_y, hdr_h, status_pill_height()));
    status_pill(std::format("{}/{}  \xC2\xB7  {:.0f} BPM", engine_.preset().beats_per_bar,
                            engine_.preset().beat_unit, engine_.bpm()),
                StatusTone::Accent);
    ensure_cursor_y(hdr_y + hdr_h);

    vspace(8.0f);

    // Concise Preset pills so all 5 fit cleanly on one balanced row
    const auto& presets = core::rhythm_tap_presets();
    const float col_right = ImGui::GetCursorScreenPos().x + max_w;
    for (std::size_t i = 0U; i < presets.size(); ++i) {
      const auto& p = presets[i];
      std::string short_title = p.title;
      if (short_title.size() > 22U) {
        if (const std::size_t sp = short_title.find(' ', 14U); sp != std::string::npos) {
          short_title.resize(sp);
        }
        while (!short_title.empty() && (short_title.back() == '&' || short_title.back() == ',' ||
                                        short_title.back() == ' ' || short_title.back() == '-')) {
          short_title.pop_back();
        }
      }
      const std::string lbl = std::format("T{} {}##rt_pre_{}", p.min_tier, short_title, i);
      const ButtonTone tone =
          (i == engine_.preset_index()) ? ButtonTone::Primary : ButtonTone::Secondary;
      const float btn_w = measure_pill_button(lbl.c_str(), tone, IconId::None, 0.0f, true);
      if (i > 0U && ImGui::GetItemRectMax().x + 6.0f * scale + btn_w <= col_right) {
        ImGui::SameLine(0.0f, 6.0f * scale);
      }
      if (pill_button(lbl.c_str(), tone, IconId::None, 28.0f, 0.0f, true)) {
        engine_.select_preset(i);
      }
      if (short_title != p.title && ImGui::IsItemHovered()) {
        ImGui::SetTooltip("T%u %s", p.min_tier, p.title.c_str());
      }
    }

    ImGui::Dummy(ImVec2(0.0f, 10.0f * scale));

    // Main exercise card
    begin_card("##rt_main_card", ImVec2(max_w, 0.0f), 18.0f, 16.0f, true, true);
    {
      ScopedFont hf(TypeStyle::Headline);
      ImGui::TextWrapped("%s", engine_.preset().title.c_str());
    }
    {
      ScopedFont bf(TypeStyle::Subheadline);
      text_wrapped_colored(c.text_secondary, engine_.preset().subtitle);
    }

    ImGui::Dummy(ImVec2(0.0f, 8.0f * scale));

    // Controls row: Start/Stop + BPM -5 / +5 + live status (overflow-safe & vertically centered)
    float ctrl_y = ImGui::GetCursorPosY();
    const float ctrl_h = 32.0f * scale;
    const bool active = (engine_.state() == core::RhythmPlaybackState::CountIn ||
                         engine_.state() == core::RhythmPlaybackState::Running);
    if (pill_button(active ? "Stop##rt_start" : "Start Pulse##rt_start",
                    active ? ButtonTone::Destructive : ButtonTone::Primary,
                    active ? IconId::Stop : IconId::Play, 32.0f, 0.0f, true, "F7")) {
      if (active) {
        engine_.stop();
      } else {
        engine_.start();
      }
    }
    const float dec_w = measure_pill_button("-5 BPM##rt_dec", ButtonTone::Secondary, IconId::None,
                                            0.0f, true, "C#7");
    if (same_line_or_wrap(dec_w, 8.0f)) {
      ImGui::SetCursorPosY(ctrl_y);
    } else {
      ctrl_y = ImGui::GetCursorPosY();
    }
    if (pill_button("-5 BPM##rt_dec", ButtonTone::Secondary, IconId::None, 32.0f, 0.0f, true,
                    "C#7")) {
      engine_.set_bpm(engine_.bpm() - 5.0);
    }
    const float inc_w = measure_pill_button("+5 BPM##rt_inc", ButtonTone::Secondary, IconId::None,
                                            0.0f, true, "D#7");
    if (same_line_or_wrap(inc_w, 4.0f)) {
      ImGui::SetCursorPosY(ctrl_y);
    } else {
      ctrl_y = ImGui::GetCursorPosY();
    }
    if (pill_button("+5 BPM##rt_inc", ButtonTone::Secondary, IconId::None, 32.0f, 0.0f, true,
                    "D#7")) {
      engine_.set_bpm(engine_.bpm() + 5.0);
    }

    std::string status_txt;
    StatusTone status_tone = StatusTone::Neutral;
    IconId status_icon = IconId::None;
    bool status_dot = false;
    if (engine_.state() == core::RhythmPlaybackState::CountIn) {
      status_txt = std::format("Count-in: {}", engine_.count_in_beats_remaining());
      status_tone = StatusTone::Warning;
      status_icon = IconId::Metronome;
      status_dot = true;
    } else if (engine_.state() == core::RhythmPlaybackState::Completed) {
      status_txt = std::format("{:.0f}% steady ({}/{})", engine_.accuracy() * 100.0,
                               engine_.hit_count(), engine_.targets().size());
      status_tone = engine_.accuracy() >= 0.80 ? StatusTone::Success : StatusTone::Warning;
      status_icon = IconId::Check;
      status_dot = true;
    } else {
      status_txt = std::format("Tolerance: \xC2\xB1{:.0f} ms", engine_.tolerance_ms());
    }
    const float status_w = measure_status_pill(status_txt, status_icon, status_dot);
    if (same_line_or_wrap(status_w, 12.0f)) {
      ImGui::SetCursorPosY(ctrl_y + std::max(0.0f, (ctrl_h - status_pill_height()) * 0.5f));
    } else {
      ctrl_y = ImGui::GetCursorPosY();
    }
    status_pill(status_txt, status_tone, status_icon, status_dot);
    ensure_cursor_y(ctrl_y + ctrl_h);

    ImGui::Dummy(ImVec2(0.0f, 10.0f * scale));
    const float lane_w = std::max(80.0f, ImGui::GetContentRegionAvail().x);
    draw_beat_lane(lane_w);

    ImGui::Dummy(ImVec2(0.0f, 8.0f * scale));
    {
      ScopedFont sf(TypeStyle::Subheadline);
      text_wrapped_colored(c.text_secondary, engine_.last_feedback());
    }
    end_card();

    ImGui::PopItemWidth();
    ImGui::EndGroup();
  }
  ImGui::EndChild();
}

} // namespace selfano::ui
