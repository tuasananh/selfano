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

ShellChromeActions draw_sidebar(const SidebarViewState& state,
                                const core::AutopilotSession& autopilot,
                                midi::MidiEngine& midi_engine, midi::AudioSynth& audio_synth,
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
    // Brand Header + Collapse Focus button
    const ImVec2 hpos = ImGui::GetCursorScreenPos();
    const float brand_h = 32.0f * scale;
    ImDrawList* dl = ImGui::GetWindowDrawList();
    const float emb = 24.0f * scale;
    const ImVec2 emin(hpos.x + 2.0f * scale, hpos.y + (brand_h - emb) * 0.5f);
    dl->AddRectFilled(emin, ImVec2(emin.x + emb, emin.y + emb), to_u32(c.accent), 6.5f * scale);
    draw_icon(dl, IconId::Piano, ImVec2(emin.x + emb * 0.5f, emin.y + emb * 0.5f), 14.0f * scale,
              to_u32(c.text_on_accent), 1.5f);

    ImGui::SetCursorPosX(ImGui::GetCursorPosX() + emb + 10.0f * scale);
    ImGui::SetCursorPosY(ImGui::GetCursorPosY() + 4.0f * scale);
    {
      ScopedFont tf(TypeStyle::Title2);
      ImGui::TextUnformatted("Selfano");
    }

    const bool on_lessons = (state.active_section == ShellSection::FreePractice &&
                             state.active_free_stage == core::AutopilotStage::Stage3Lessons);
    const char* collapse_hint = on_lessons ? "" : "G#7";
    const float collapse_w = measure_icon_button(28.0f, collapse_hint);
    ImGui::SameLine();
    ImGui::SetCursorPosX(
        std::max(previous_item_right_x() + 6.0f * scale, content_right_x() - collapse_w));
    ImGui::SetCursorPosY(ImGui::GetCursorPosY() - 3.0f * scale);
    if (icon_button("##sb_collapse", IconId::SidebarToggle, "Hide Sidebar (Focus Mode)", false,
                    28.0f, ButtonTone::Ghost, collapse_hint)) {
      actions.collapse_sidebar = true;
    }

    ImGui::Dummy(ImVec2(0.0f, 10.0f * scale));

    // 3 Unmistakable Destinations: Today, Course, Studio
    // 1. Today (Daily 4-step guided piano session)
    const bool ap_active = (autopilot.state() == core::AutopilotState::Running ||
                            autopilot.state() == core::AutopilotState::Paused);
    std::string today_badge;
    if (ap_active) {
      const int tot_rem = static_cast<int>(
          std::ceil(std::max(0.0, autopilot.total_duration_sec() - autopilot.total_elapsed_sec())));
      today_badge = std::format("{:02d}:{:02d}", tot_rem / 60, tot_rem % 60);
    }
    const bool in_today =
        (state.active_section == ShellSection::Home ||
         state.active_section == ShellSection::Autopilot || state.in_today_session);
    if (sidebar_nav_item("##nav_today", "Today", IconId::Home, in_today,
                         today_badge.empty() ? nullptr : today_badge.c_str(), ap_active, "A0")) {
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
                            (state.active_section == ShellSection::MyPieces) ||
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

    // Pin Footer to bottom of sidebar
    const float footer_h = 98.0f * scale;
    const float remain_y = ImGui::GetContentRegionAvail().y - footer_h;
    if (remain_y > 4.0f) {
      ImGui::Dummy(ImVec2(0.0f, remain_y));
    }

    hairline_separator(6.0f);

    if (draw_midi_status_pill(midi_engine, midi_bar_state, now_ms)) {
      ImGui::OpenPopup("##midi_audio_popover");
    }

    actions.midi_popover_actions =
        draw_midi_audio_popover("##midi_audio_popover", midi_engine, audio_synth, chord_grouper,
                                midi_bar_state, qwerty_base_octave, now_ms);

    ImGui::Dummy(ImVec2(0.0f, 6.0f * scale));

    // Compact Bottom Utility Row: Virtual Piano Toggle | Light/Dark Toggle | Developer Menu
    if (icon_button("##ft_piano", IconId::Piano,
                    state.show_piano_dock ? "Hide Virtual Piano Dock" : "Show Virtual Piano Dock",
                    state.show_piano_dock, 32.0f, ButtonTone::Secondary)) {
      actions.toggle_piano_dock = true;
    }
    ImGui::SameLine(0.0f, 8.0f * scale);

    const bool dark = is_dark_theme();
    if (icon_button("##ft_theme", dark ? IconId::Sun : IconId::Moon,
                    dark ? "Switch to Apple Light Theme" : "Switch to Dark Studio Theme", false,
                    32.0f, ButtonTone::Secondary)) {
      actions.toggle_theme = true;
    }
    ImGui::SameLine(0.0f, 8.0f * scale);

    if (icon_button("##ft_dev", IconId::DotsHorizontal, "Developer Tools & Diagnostics",
                    state.active_section == ShellSection::DevTools, 32.0f, ButtonTone::Secondary)) {
      ImGui::OpenPopup("##developer_menu_pop");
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
      if (ImGui::MenuItem("Live MIDI Sandbox")) {
        actions.switch_section = ShellSection::DevTools;
        actions.switch_dev_subtab = 0;
      }
      if (ImGui::MenuItem("Grand Staff Showcase")) {
        actions.switch_section = ShellSection::DevTools;
        actions.switch_dev_subtab = 1;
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

  if (pill_button("\xE2\x86\x90 Studio##sl_back_studio", ButtonTone::Ghost, IconId::None, 30.0f,
                  0.0f, true)) {
    actions.switch_section = ShellSection::Studio;
  }
  ImGui::SameLine(0.0f, 8.0f * scale);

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

  const std::string review_lbl =
      due_srs_count > 0U ? std::format("Review ({})", due_srs_count) : std::string("Review");
  const std::string review_short =
      due_srs_count > 0U ? std::format("SRS ({})", due_srs_count) : std::string("SRS");
  const std::array<std::string_view, 8> kFullTabs{
      "Warm-Up", "Rhythm", "Harmony", "Sight-Read", "Flashcards", "Ear", "Companion", review_lbl,
  };
  const std::array<std::string_view, 8> kCompactTabs{
      "Warm-Up", "Rhythm", "Harmony", "Etudes", "Cards", "Ear", "Chords", review_short,
  };
  const float avail_seg_px = ImGui::GetContentRegionAvail().x;
  const float full_w = measure_segmented_control(kFullTabs);
  const bool use_compact = avail_seg_px < full_w;
  const auto& active_tabs = use_compact ? kCompactTabs : kFullTabs;
  const float seg_w = std::min(760.0f, std::max(280.0f, avail_seg_px / scale));
  if (segmented_control("##skill_lab_seg", &idx, active_tabs, seg_w, 30.0f)) {
    switch (idx) {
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
  }
  ImGui::Dummy(ImVec2(0.0f, 6.0f * scale));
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
