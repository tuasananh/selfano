#include "ui/app_shell_chrome.hpp"

#include "core/autopilot.hpp"

#include "midi/audio_synth.hpp"
#include "midi/chord_grouper.hpp"
#include "midi/midi_engine.hpp"

#include "ui/design_system.hpp"
#include "ui/icons.hpp"
#include "ui/midi_device_bar.hpp"
#include "ui/widgets.hpp"

#include "imgui.h"

#include <algorithm>
#include <array>
#include <cfloat>
#include <cmath>
#include <cstddef>
#include <format>
#include <string>
#include <string_view>

namespace selfano::ui {

ShellChromeActions draw_sidebar(const SidebarViewState& state, midi::MidiEngine& midi_engine,
                                midi::AudioSynth& audio_synth,
                                midi::PolyphonicChordGrouper& chord_grouper,
                                MidiDeviceBarState& midi_bar_state, int qwerty_base_octave,
                                double now_ms, float sidebar_w) {
  ShellChromeActions actions{};
  const auto& c = colors();
  const float scale = ImGui::GetStyle().FontScaleDpi;

  ImGui::PushStyleColor(ImGuiCol_ChildBg, c.sidebar_bg);
  ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(12.0f * scale, 14.0f * scale));

  if (ImGui::BeginChild("##selfano_sidebar", ImVec2(sidebar_w, 0.0f),
                        ImGuiChildFlags_AlwaysUseWindowPadding,
                        ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse)) {
    // Brand Header + Collapse Focus button (all three elements centered on one horizontal axis)
    const float brand_x = ImGui::GetCursorPosX();
    const float brand_y = ImGui::GetCursorPosY();
    const ImVec2 hpos = ImGui::GetCursorScreenPos();
    const float brand_h = 32.0f * scale;
    const float brand_mid_y = brand_y + brand_h * 0.5f;
    ImDrawList* dl = ImGui::GetWindowDrawList();
    const float emb = 25.0f * scale;
    const ImVec2 emin(hpos.x + 2.0f * scale, std::round(hpos.y + (brand_h - emb) * 0.5f));
    const ImVec2 emax(emin.x + emb, emin.y + emb);
    const float erad = 7.0f * scale;
    dl->AddRectFilled(emin, emax, to_u32(c.accent), erad);
    dl->AddLine(ImVec2(emin.x + erad * 0.6f, emin.y + 1.0f),
                ImVec2(emax.x - erad * 0.6f, emin.y + 1.0f), IM_COL32(255, 255, 255, 76), 1.0f);
    draw_icon(dl, IconId::Piano, ImVec2(emin.x + emb * 0.5f, emin.y + emb * 0.5f), 14.5f * scale,
              to_u32(c.text_on_accent), 1.55f);

    {
      ScopedFont tf(TypeStyle::Title2);
      const float title_h = ImGui::GetTextLineHeight();
      ImGui::SetCursorPosX(brand_x + 2.0f * scale + emb + 9.0f * scale);
      ImGui::SetCursorPosY(std::round(brand_mid_y - title_h * 0.5f));
      ImGui::TextUnformatted("Selfano");
    }

    const bool on_lessons = (state.active_section == ShellSection::FreePractice &&
                             state.active_free_stage == core::AutopilotStage::Stage3Lessons);
    const char* collapse_hint = on_lessons ? "" : "G#7";
    const float collapse_sz = 28.0f;
    const float collapse_w = measure_icon_button(collapse_sz, collapse_hint);
    ImGui::SameLine();
    ImGui::SetCursorPosX(
        std::max(previous_item_right_x() + 6.0f * scale, content_right_x() - collapse_w));
    ImGui::SetCursorPosY(std::round(brand_mid_y - (collapse_sz * scale) * 0.5f));
    if (icon_button("##sb_collapse", IconId::SidebarToggle, "Hide Sidebar (Focus Mode)", false,
                    collapse_sz, ButtonTone::Ghost, collapse_hint)) {
      actions.collapse_sidebar = true;
    }

    ensure_cursor_y(brand_y + brand_h);
    vspace(10.0f);

    // 3 Unmistakable Destinations: Today, Course, Studio
    // 1. Today (Daily 4-step guided piano session)
    const std::string today_badge =
        state.in_today_session ? std::format("{}/4", state.today_step_index + 1U) : std::string{};
    const bool in_today = (state.active_section == ShellSection::Home || state.in_today_session);
    if (sidebar_nav_item("##nav_today", "Today", IconId::Home, in_today,
                         today_badge.empty() ? nullptr : today_badge.c_str(),
                         state.in_today_session, "A0")) {
      actions.switch_section = ShellSection::Home;
    }

    // 2. Course (Unit 0 -> Tier 10 Roadmap, 4-Pillar Journey & Concert List)
    const std::string due_lessons_badge =
        state.due_lessons_count > 0 ? std::to_string(state.due_lessons_count) : std::string{};
    const bool in_course = !state.in_today_session &&
                           ((state.active_section == ShellSection::Course) ||
                            (state.active_section == ShellSection::Foundations) ||
                            (state.active_section == ShellSection::FreePractice &&
                             state.active_free_stage == core::AutopilotStage::Stage3Lessons &&
                             !state.active_lesson_is_imported));
    if (sidebar_nav_item("##nav_course", "Course", IconId::Layers, in_course,
                         due_lessons_badge.empty() ? nullptr : due_lessons_badge.c_str())) {
      actions.switch_section = ShellSection::Course;
    }

    // 3. Studio (My Pieces + Free Tools)
    const std::string pieces_badge = state.imported_pieces_count > 0
                                         ? std::to_string(state.imported_pieces_count)
                                         : std::string{};
    const bool in_studio = !state.in_today_session &&
                           ((state.active_section == ShellSection::Studio) ||
                            (state.active_section == ShellSection::CompanionTool) ||
                            (state.active_section == ShellSection::RhythmTap) ||
                            (state.active_section == ShellSection::HarmonyLab) ||
                            (state.active_section == ShellSection::FreePractice &&
                             (state.active_free_stage != core::AutopilotStage::Stage3Lessons ||
                              state.active_lesson_is_imported)));
    if (sidebar_nav_item("##nav_studio", "Studio", IconId::MusicNote, in_studio,
                         pieces_badge.empty() ? nullptr : pieces_badge.c_str())) {
      actions.switch_section = ShellSection::Studio;
    }

    // Pin Footer cleanly to bottom of sidebar (respecting WindowPadding.y on the bottom edge)
    const float spacing_y = ImGui::GetStyle().ItemSpacing.y;
    constexpr float kSepPad = 6.0f;
    constexpr float kUtilGapY = 8.0f;
    constexpr float kUtilBtnH = 30.0f;
    const float sep_h = (kSepPad * 2.0f * scale) + 1.0f;
    const float midi_pill_h = 44.0f * scale;
    const float footer_h =
        sep_h + spacing_y + midi_pill_h + spacing_y + (kUtilGapY * scale) + (kUtilBtnH * scale);
    const float remain_y = ImGui::GetContentRegionAvail().y - footer_h;
    if (remain_y > 0.0f) {
      ImGui::SetCursorPosY(ImGui::GetCursorPosY() + remain_y);
    }

    hairline_separator(kSepPad);

    if (draw_midi_status_pill(midi_engine, midi_bar_state, now_ms)) {
      ImGui::OpenPopup("##midi_audio_popover");
    }

    actions.midi_popover_actions =
        draw_midi_audio_popover("##midi_audio_popover", midi_engine, audio_synth, chord_grouper,
                                midi_bar_state, qwerty_base_octave, now_ms);

    vspace(kUtilGapY);

    // Balanced 3-Column Bottom Utility Row: Virtual Piano | Light/Dark Theme | More & Tools
    const float util_gap = 6.0f * scale;
    const float util_w =
        std::max(32.0f * scale, (ImGui::GetContentRegionAvail().x - util_gap * 2.0f) / 3.0f);
    const float util_w_unscaled = util_w / scale;
    if (pill_button("##ft_piano",
                    state.show_piano_dock ? ButtonTone::SoftAccent : ButtonTone::Secondary,
                    IconId::Piano, kUtilBtnH, util_w_unscaled)) {
      actions.toggle_piano_dock = true;
    }
    if (ImGui::IsItemHovered()) {
      ImGui::SetTooltip("%s", state.show_piano_dock ? "Hide Virtual Piano Dock"
                                                    : "Show Virtual Piano Dock");
    }
    ImGui::SameLine(0.0f, util_gap);

    const bool dark = is_dark_theme();
    if (pill_button("##ft_theme", ButtonTone::Secondary, dark ? IconId::Sun : IconId::Moon,
                    kUtilBtnH, util_w_unscaled)) {
      actions.toggle_theme = true;
    }
    if (ImGui::IsItemHovered()) {
      ImGui::SetTooltip("%s", dark ? "Switch to Conservatory Light Theme"
                                   : "Switch to Obsidian Studio Dark Theme");
    }
    ImGui::SameLine(0.0f, util_gap);

    const bool util_active = (state.active_section == ShellSection::DevTools ||
                              state.active_section == ShellSection::MidiMonitor);
    if (pill_button("##ft_dev", util_active ? ButtonTone::SoftAccent : ButtonTone::Secondary,
                    IconId::DotsHorizontal, kUtilBtnH, util_w_unscaled)) {
      ImGui::OpenPopup("##developer_menu_pop");
    }
    if (ImGui::IsItemHovered()) {
      ImGui::SetTooltip("Settings, MIDI Monitor & Developer Tools");
    }

    ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, ImVec2(8.0f * scale, 6.0f * scale));
    const float dev_pop_w =
        std::min(300.0f * scale, ImGui::GetMainViewport()->WorkSize.x - 24.0f * scale);
    ImGui::SetNextWindowSizeConstraints(ImVec2(220.0f * scale, 0.0f), ImVec2(dev_pop_w, 1e6f));
    if (ImGui::BeginPopup("##developer_menu_pop")) {
      section_kicker("SETTINGS & UTILITIES");
      ImGui::Spacing();
      bool hints = state.show_piano_remote_hints;
      if (ImGui::MenuItem("Show Piano Key Badges (C8, A7)", nullptr, &hints)) {
        actions.toggle_piano_remote_hints = true;
      }
      if (ImGui::MenuItem("Piano Remote Key Map")) {
        actions.midi_popover_actions.open_key_map = true;
      }
      if (ImGui::MenuItem("MIDI Monitor")) {
        actions.switch_section = ShellSection::MidiMonitor;
      }
      hairline_separator(6.0f);
      section_kicker("DEVELOPER TOOLS");
      ImGui::Spacing();
      if (ImGui::MenuItem("Grand Staff Showcase")) {
        actions.switch_section = ShellSection::DevTools;
      }
      hairline_separator(6.0f);
      section_kicker("DISPLAY ZOOM (CTRL +/-/0)");
      ImGui::Spacing();
      const int zoom_pct = static_cast<int>(std::round(ui_zoom() * 100.0f));
      if (pill_button("-##zoom_dec", ButtonTone::Secondary, IconId::None, 28.0f, 34.0f)) {
        actions.zoom_delta = -kUiZoomStep;
      }
      ImGui::SameLine(0.0f, 6.0f * scale);
      const std::string pct_lbl = std::format("{}%##zoom_rst", zoom_pct);
      if (pill_button(pct_lbl.c_str(), ButtonTone::SoftAccent, IconId::None, 28.0f, 64.0f)) {
        actions.reset_zoom = true;
      }
      ImGui::SameLine(0.0f, 6.0f * scale);
      if (pill_button("+##zoom_inc", ButtonTone::Secondary, IconId::None, 28.0f, 34.0f)) {
        actions.zoom_delta = +kUiZoomStep;
      }
      hairline_separator(6.0f);
      section_kicker("DIAGNOSTICS");
      ImGui::Spacing();
      {
        ScopedFont cap(TypeStyle::Caption);
        ImGui::TextColored(c.text_secondary, "Frame Rate: %.1f FPS",
                           static_cast<double>(ImGui::GetIO().Framerate));
        ImGui::TextColored(c.text_secondary, "SMuFL Font: %.*s",
                           static_cast<int>(state.font_filename.size()),
                           state.font_filename.data());
        text_wrapped_colored(c.text_tertiary, std::format("Profile: {}", state.profile_path));
      }
      ImGui::EndPopup();
    }
    ImGui::PopStyleVar();
  }
  ImGui::EndChild();
  ImGui::PopStyleVar();
  ImGui::PopStyleColor();

  // Right hairline border of sidebar
  const ImVec2 sb_max = ImGui::GetItemRectMax();
  const ImVec2 sb_min = ImGui::GetItemRectMin();
  ImGui::GetWindowDrawList()->AddLine(ImVec2(sb_max.x, sb_min.y), ImVec2(sb_max.x, sb_max.y),
                                      to_u32(c.hairline), 1.0f);
  return actions;
}

ShellChromeActions draw_focus_mode_strip(bool show_piano_dock, midi::MidiEngine& midi_engine,
                                         midi::AudioSynth& audio_synth,
                                         midi::PolyphonicChordGrouper& chord_grouper,
                                         MidiDeviceBarState& midi_bar_state, int qwerty_base_octave,
                                         double now_ms, bool in_lesson_stage) {
  ShellChromeActions actions{};
  const float scale = ImGui::GetStyle().FontScaleDpi;

  if (icon_button("##ws_expand_sb", IconId::SidebarToggle, "Show Sidebar", false, 30.0f,
                  ButtonTone::Secondary, in_lesson_stage ? "" : "G#7")) {
    actions.expand_sidebar = true;
  }
  ImGui::SameLine(0.0f, 8.0f * scale);
  if (pill_button("Audio & MIDI##ws_midi_btn", ButtonTone::Secondary, IconId::MidiPlug, 30.0f)) {
    ImGui::OpenPopup("##ws_midi_pop");
  }
  actions.midi_popover_actions =
      draw_midi_audio_popover("##ws_midi_pop", midi_engine, audio_synth, chord_grouper,
                              midi_bar_state, qwerty_base_octave, now_ms);
  ImGui::SameLine(0.0f, 8.0f * scale);
  if (icon_button("##ws_piano_tog", IconId::Piano,
                  show_piano_dock ? "Hide Piano Dock" : "Show Piano Dock", show_piano_dock, 30.0f,
                  ButtonTone::Secondary)) {
    actions.toggle_piano_dock = true;
  }
  const float km_w = measure_pill_button("Key Map##ws_keymap", ButtonTone::Secondary,
                                         IconId::Sliders, 0.0f, true, "A#0");
  (void)place_right_aligned_or_wrap(km_w, 12.0f);
  if (pill_button("Key Map##ws_keymap", ButtonTone::Secondary, IconId::Sliders, 30.0f, 0.0f, true,
                  "A#0")) {
    actions.midi_popover_actions.open_key_map = true;
  }
  ImGui::Dummy(ImVec2(0.0f, 6.0f * scale));
  return actions;
}

void draw_drop_overlay() {
  const ImGuiViewport* viewport = ImGui::GetMainViewport();
  const float scale = ImGui::GetStyle().FontScaleDpi;
  const auto& c = colors();
  ImDrawList* fdl = ImGui::GetForegroundDrawList();

  const ImVec2 vmin = viewport->WorkPos;
  const ImVec2 vmax(vmin.x + viewport->WorkSize.x, vmin.y + viewport->WorkSize.y);
  fdl->AddRectFilled(vmin, vmax, with_alpha(c.canvas_bg, 0.72f));

  ImFont* tf = font_for_style(TypeStyle::Title2);
  ImFont* sf = font_for_style(TypeStyle::Subheadline);
  const float t_px = draw_font_size(type_base_size(TypeStyle::Title2));
  const float s_px = draw_font_size(type_base_size(TypeStyle::Subheadline));
  const char* title = "Drop .mxl, .musicxml, or .mid to add to My Pieces";
  const char* sub = "Automatically splits hands, slices phrases, and detects chords";

  const float max_card_w = std::max(240.0f * scale, viewport->WorkSize.x - 48.0f * scale);
  const float title_w =
      (tf != nullptr) ? tf->CalcTextSizeA(t_px, FLT_MAX, 0.0f, title).x : 420.0f * scale;
  const float card_w = std::min(max_card_w, std::max(480.0f * scale, title_w + 48.0f * scale));
  const float wrap_w = std::max(180.0f * scale, card_w - 32.0f * scale);
  const ImVec2 tsz =
      (tf != nullptr) ? tf->CalcTextSizeA(t_px, FLT_MAX, wrap_w, title) : ImVec2(0.0f, t_px);
  const ImVec2 ssz =
      (sf != nullptr) ? sf->CalcTextSizeA(s_px, FLT_MAX, wrap_w, sub) : ImVec2(0.0f, s_px);
  const float card_h = std::max(156.0f * scale, 88.0f * scale + tsz.y + ssz.y + 30.0f * scale);
  const ImVec2 cmin(vmin.x + (viewport->WorkSize.x - card_w) * 0.5f,
                    vmin.y + (viewport->WorkSize.y - card_h) * 0.5f);
  const ImVec2 cmax(cmin.x + card_w, cmin.y + card_h);
  const float r = 18.0f * scale;
  draw_card_shadow(fdl, cmin, cmax, r, 1.0f);
  fdl->AddRectFilled(cmin, cmax, to_u32(c.card_elevated_bg), r);
  fdl->AddRect(cmin, cmax, to_u32(c.accent), r, 0, 2.0f * scale);

  const ImVec2 icon_center(cmin.x + card_w * 0.5f, cmin.y + 44.0f * scale);
  draw_icon(fdl, IconId::MusicNote, icon_center, 28.0f * scale, to_u32(c.accent), 2.0f);

  if (tf != nullptr) {
    fdl->AddText(tf, t_px,
                 ImVec2(std::round(cmin.x + (card_w - std::min(tsz.x, wrap_w)) * 0.5f),
                        std::round(cmin.y + 74.0f * scale)),
                 to_u32(c.text_primary), title, nullptr, wrap_w);
  }
  if (sf != nullptr) {
    fdl->AddText(sf, s_px,
                 ImVec2(std::round(cmin.x + (card_w - std::min(ssz.x, wrap_w)) * 0.5f),
                        std::round(cmin.y + 82.0f * scale + tsz.y)),
                 to_u32(c.text_secondary), sub, nullptr, wrap_w);
  }
}

ShellChromeActions draw_skill_lab_bar(ShellSection active_section,
                                      core::AutopilotStage active_free_stage,
                                      std::size_t due_srs_count) {
  ShellChromeActions actions{};
  const float scale = ImGui::GetStyle().FontScaleDpi;
  const auto& c = colors();

  if (pill_button("Studio##sl_back_studio", ButtonTone::Ghost, IconId::ChevronLeft, 30.0f, 0.0f,
                  true)) {
    actions.switch_section = ShellSection::Studio;
  }
  const ImVec2 back_max = ImGui::GetItemRectMax();
  const ImVec2 back_min = ImGui::GetItemRectMin();
  ImGui::SameLine(0.0f, 10.0f * scale);
  // Subtle vertical divider between back link and proportional Skill Lab tabs
  {
    const float div_x = std::round(back_max.x + 5.0f * scale);
    ImGui::GetWindowDrawList()->AddLine(ImVec2(div_x, back_min.y + 5.0f * scale),
                                        ImVec2(div_x, back_max.y - 5.0f * scale),
                                        to_u32(c.hairline_strong), 1.0f);
  }

  int idx = 0;
  if (active_section == ShellSection::RhythmTap) {
    idx = 1;
  } else if (active_section == ShellSection::HarmonyLab) {
    idx = 2;
  } else if (active_section == ShellSection::CompanionTool) {
    idx = 6;
  } else {
    switch (active_free_stage) {
    case core::AutopilotStage::Stage1WarmUp:
      idx = 0;
      break;
    case core::AutopilotStage::Stage2BEtudes:
      idx = 3;
      break;
    case core::AutopilotStage::Stage2AFlashcards:
      idx = 4;
      break;
    case core::AutopilotStage::Stage4BEarTrainer:
      idx = 5;
      break;
    case core::AutopilotStage::Stage4ASrs:
      idx = 7;
      break;
    case core::AutopilotStage::Stage3Lessons:
      idx = 0;
      break;
    }
  }

  const std::string review_lbl = due_srs_count > 0U
                                     ? std::format("Memory Review ({})", due_srs_count)
                                     : std::string("Memory Review");
  const std::array<std::string_view, 8> kTabs{
      "Warm-Up", "Rhythm", "Harmony", "Sight-Reading", "Flashcards", "Ear", "Companion", review_lbl,
  };
  auto apply_tab = [&](int sel) {
    switch (sel) {
    case 0:
      actions.switch_free_stage = core::AutopilotStage::Stage1WarmUp;
      break;
    case 1:
      actions.switch_section = ShellSection::RhythmTap;
      break;
    case 2:
      actions.switch_section = ShellSection::HarmonyLab;
      break;
    case 3:
      actions.switch_free_stage = core::AutopilotStage::Stage2BEtudes;
      break;
    case 4:
      actions.switch_free_stage = core::AutopilotStage::Stage2AFlashcards;
      break;
    case 5:
      actions.switch_free_stage = core::AutopilotStage::Stage4BEarTrainer;
      break;
    case 6:
      actions.switch_section = ShellSection::CompanionTool;
      break;
    case 7:
      actions.switch_free_stage = core::AutopilotStage::Stage4ASrs;
      break;
    default:
      break;
    }
  };

  const float avail_tabs_w = ImGui::GetContentRegionAvail().x;
  if (avail_tabs_w < 780.0f * scale) {
    const std::array<std::string_view, 4> kPrimaryTabs{kTabs[0], kTabs[1], kTabs[2], kTabs[3]};
    int p_idx = (idx < 4) ? idx : -1;
    if (proportional_tab_bar("##skill_lab_seg_narrow", &p_idx, kPrimaryTabs, 30.0f) && p_idx >= 0) {
      apply_tab(p_idx);
    }
    const std::string more_lbl =
        (idx >= 4) ? std::format("{}##sl_more", kTabs[static_cast<std::size_t>(idx)])
                   : std::string("More Labs##sl_more");
    const ButtonTone more_tone = (idx >= 4) ? ButtonTone::SoftAccent : ButtonTone::Secondary;
    (void)same_line_or_wrap(
        measure_pill_button(more_lbl.c_str(), more_tone, IconId::ChevronDown, 0.0f, true), 6.0f);
    if (pill_button(more_lbl.c_str(), more_tone, IconId::ChevronDown, 30.0f, 0.0f, true, nullptr,
                    true)) {
      ImGui::OpenPopup("##sl_more_pop");
    }
    if (ImGui::BeginPopup("##sl_more_pop")) {
      for (int oi = 4; oi < 8; ++oi) {
        const std::string item_lbl =
            std::format("{}##sl_oi_{}", kTabs[static_cast<std::size_t>(oi)], oi);
        if (ImGui::Selectable(item_lbl.c_str(), idx == oi)) {
          apply_tab(oi);
        }
      }
      ImGui::EndPopup();
    }
  } else if (proportional_tab_bar("##skill_lab_seg", &idx, kTabs, 30.0f)) {
    apply_tab(idx);
  }
  vspace(4.0f);
  return actions;
}

void draw_hud_toast(std::string_view text, double toast_age_ms) {
  if (text.empty() || toast_age_ms < 0.0 || toast_age_ms >= 1500.0) {
    return;
  }
  const ImGuiViewport* viewport = ImGui::GetMainViewport();
  const float scale = ImGui::GetStyle().FontScaleDpi;
  const float fade =
      (toast_age_ms > 1050.0) ? static_cast<float>(1.0 - (toast_age_ms - 1050.0) / 450.0) : 1.0f;
  ImDrawList* fdl = ImGui::GetForegroundDrawList();
  ImFont* sb = font_for_style(TypeStyle::Headline);
  const float fs = draw_font_size(14.0f);
  const char* begin = text.data();
  const char* end = text.data() + text.size();
  const ImVec2 tsz = (sb != nullptr) ? sb->CalcTextSizeA(fs, FLT_MAX, 0.0f, begin, end)
                                     : ImGui::CalcTextSize(begin, end);
  const float pad_x = 16.0f * scale;
  const float pad_y = 8.0f * scale;
  const float bw = tsz.x + pad_x * 2.0f;
  const float bh = tsz.y + pad_y * 2.0f;
  const ImVec2 bmin(viewport->WorkPos.x + viewport->WorkSize.x - bw - 24.0f * scale,
                    viewport->WorkPos.y + 18.0f * scale);
  const ImVec2 bmax(bmin.x + bw, bmin.y + bh);
  const auto& tc = colors();
  draw_card_shadow(fdl, bmin, bmax, bh * 0.5f, fade);
  fdl->AddRectFilled(bmin, bmax, with_alpha(tc.card_elevated_bg, 0.96f * fade), bh * 0.5f);
  fdl->AddRect(bmin, bmax, with_alpha(tc.hairline_strong, fade), bh * 0.5f, 0, 1.0f);
  if (sb != nullptr) {
    fdl->AddText(sb, fs, ImVec2(std::round(bmin.x + pad_x), std::round(bmin.y + pad_y)),
                 with_alpha(tc.text_primary, fade), begin, end);
  }
}

void draw_virtual_piano_dock_header(bool showing_88_keys, int qwerty_base_octave) {
  const float scale = ImGui::GetStyle().FontScaleDpi;
  ImGui::Dummy(ImVec2(0.0f, 4.0f * scale));
  {
    ScopedFont cap(TypeStyle::Caption);
    ImGui::TextColored(colors().text_tertiary,
                       "VIRTUAL PIANO  \xC2\xB7  %s  \xC2\xB7  QWERTY C%d (Z/X)",
                       showing_88_keys ? "88-KEY" : "4-OCTAVE", qwerty_base_octave);
  }
  ImGui::Dummy(ImVec2(0.0f, 2.0f * scale));
}

} // namespace selfano::ui
