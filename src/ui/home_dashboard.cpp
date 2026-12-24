#include "ui/home_dashboard.hpp"

#include "core/autopilot.hpp"
#include "core/flashcard_engine.hpp"
#include "core/key_signature.hpp"
#include "core/lesson_engine.hpp"
#include "core/lesson_library.hpp"
#include "core/lesson_score.hpp"
#include "core/profile_store.hpp"
#include "core/weekly_key.hpp"

#include "ui/design_system.hpp"
#include "ui/icons.hpp"
#include "ui/widgets.hpp"

#include "imgui.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <format>
#include <string>
#include <string_view>
#include <vector>

namespace selfano::ui {

namespace {

[[nodiscard]] int preset_to_ui_index(core::AutopilotDurationPreset preset) noexcept {
  switch (preset) {
  case core::AutopilotDurationPreset::Quick10:
    return 0;
  case core::AutopilotDurationPreset::Compact15:
    return 1;
  case core::AutopilotDurationPreset::Standard30:
    return 2;
  case core::AutopilotDurationPreset::Focused45:
    return 3;
  case core::AutopilotDurationPreset::Conservatory60:
    return 4;
  }
  return 2;
}

[[nodiscard]] core::AutopilotDurationPreset ui_index_to_preset(int idx) noexcept {
  switch (idx) {
  case 0:
    return core::AutopilotDurationPreset::Quick10;
  case 1:
    return core::AutopilotDurationPreset::Compact15;
  case 2:
    return core::AutopilotDurationPreset::Standard30;
  case 3:
    return core::AutopilotDurationPreset::Focused45;
  case 4:
    return core::AutopilotDurationPreset::Conservatory60;
  default:
    return core::AutopilotDurationPreset::Standard30;
  }
}

[[nodiscard]] float measure_weekly_rhythm_pill_width(const core::WeeklyRhythmSummary& rhythm) {
  const float scale = ImGui::GetStyle().FontScaleDpi;
  const int goal = std::clamp(rhythm.weekly_goal_days, 1, 7);
  const int done = std::clamp(rhythm.days_practiced_this_week, 0, 7);

  const std::string txt = std::format("{}/{} days this week", done, goal);
  ImFont* cf = font_for_style(TypeStyle::Caption);
  const float font_px = draw_font_size(type_base_size(TypeStyle::Caption));
  const ImVec2 tsz = cf != nullptr ? cf->CalcTextSizeA(font_px, 1000.0f, 0.0f, txt.c_str())
                                   : ImGui::CalcTextSize(txt.c_str());

  const float dot_r = 4.2f * scale;
  const float dot_gap = 6.0f * scale;
  const float dots_w = static_cast<float>(goal) * (dot_r * 2.0f) +
                       static_cast<float>(std::max(0, goal - 1)) * dot_gap;
  const float pad_x = 12.0f * scale;
  return pad_x * 2.0f + dots_w + 10.0f * scale + tsz.x;
}

bool draw_weekly_rhythm_pill(const core::WeeklyRhythmSummary& rhythm, int& weekly_goal_days) {
  const auto& c = colors();
  const float scale = ImGui::GetStyle().FontScaleDpi;
  const int goal = std::clamp(rhythm.weekly_goal_days, 1, 7);
  const int done = std::clamp(rhythm.days_practiced_this_week, 0, 7);

  const std::string txt = std::format("{}/{} days this week", done, goal);
  ImFont* cf = font_for_style(TypeStyle::Caption);
  const float font_px = draw_font_size(type_base_size(TypeStyle::Caption));
  const ImVec2 tsz = cf != nullptr ? cf->CalcTextSizeA(font_px, 1000.0f, 0.0f, txt.c_str())
                                   : ImGui::CalcTextSize(txt.c_str());

  const float dot_r = 4.2f * scale;
  const float dot_gap = 6.0f * scale;
  const float dots_w = static_cast<float>(goal) * (dot_r * 2.0f) +
                       static_cast<float>(std::max(0, goal - 1)) * dot_gap;
  const float pad_x = 12.0f * scale;
  const float pill_h = 28.0f * scale;
  const float pill_w = pad_x * 2.0f + dots_w + 10.0f * scale + tsz.x;

  const ImVec2 pos = ImGui::GetCursorScreenPos();
  if (ImGui::InvisibleButton("##weekly_rhythm_pill_btn", ImVec2(pill_w, pill_h))) {
    ImGui::OpenPopup("##weekly_goal_pop");
  }
  const bool hovered = ImGui::IsItemHovered();
  const bool focused = ImGui::IsItemFocused();
  if (hovered) {
    ImGui::SetMouseCursor(ImGuiMouseCursor_Hand);
    ImGui::SetTooltip("Weekly practice rhythm (click to adjust your weekly goal)");
  }

  ImDrawList* dl = ImGui::GetWindowDrawList();
  const ImVec2 pmax(pos.x + pill_w, pos.y + pill_h);
  const bool met = done >= goal;
  const ImVec4 bg = met ? c.success_soft : (hovered ? c.control_hover_bg : c.card_bg);
  dl->AddRectFilled(pos, pmax, to_u32(bg), pill_h * 0.5f);
  dl->AddRect(pos, pmax, to_u32(met ? c.success : c.hairline_strong), pill_h * 0.5f, 0, 1.0f);
  if (focused) {
    dl->AddRect(ImVec2(pos.x - 2.0f, pos.y - 2.0f), ImVec2(pmax.x + 2.0f, pmax.y + 2.0f),
                to_u32(c.accent), pill_h * 0.5f + 2.0f, 0, 2.0f * scale);
  }

  float dx = pos.x + pad_x + dot_r;
  const float cy = pos.y + pill_h * 0.5f;
  for (int i = 0; i < goal; ++i) {
    if (i < done) {
      dl->AddCircleFilled(ImVec2(dx, cy), dot_r, to_u32(met ? c.success : c.accent), 14);
    } else {
      dl->AddCircle(ImVec2(dx, cy), dot_r - 0.5f, to_u32(c.text_tertiary), 14, 1.4f * scale);
    }
    dx += dot_r * 2.0f + dot_gap;
  }

  if (cf != nullptr) {
    dl->AddText(
        cf, font_px,
        ImVec2(std::round(pos.x + pad_x + dots_w + 10.0f * scale), std::round(cy - tsz.y * 0.5f)),
        to_u32(met ? c.success_text : c.text_secondary), txt.c_str());
  }

  bool changed = false;
  ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(14.0f * scale, 12.0f * scale));
  ImGui::PushStyleVar(ImGuiStyleVar_WindowRounding, 12.0f * scale);
  if (ImGui::BeginPopup("##weekly_goal_pop")) {
    section_kicker("WEEKLY PRACTICE RHYTHM");
    {
      ScopedFont sf(TypeStyle::Caption);
      ImGui::TextColored(c.text_secondary, "Choose how many days a week feels sustainable:");
    }
    ImGui::Dummy(ImVec2(0.0f, 6.0f * scale));
    for (int d = 2; d <= 7; ++d) {
      if (d > 2) {
        ImGui::SameLine(0.0f, 6.0f * scale);
      }
      const std::string lbl = std::format("{}d##wg_{}", d, d);
      if (pill_button(lbl.c_str(),
                      d == weekly_goal_days ? ButtonTone::Primary : ButtonTone::Secondary,
                      IconId::None, 28.0f, 34.0f, true)) {
        weekly_goal_days = d;
        changed = true;
        ImGui::CloseCurrentPopup();
      }
    }
    ImGui::EndPopup();
  }
  ImGui::PopStyleVar(2);
  return changed;
}

void draw_phrase_progress_strip(const core::LessonScore& score, const core::LessonProgress& prog,
                                float width) {
  const auto& c = colors();
  const float scale = ImGui::GetStyle().FontScaleDpi;
  const auto phrases = core::effective_phrases(score);
  if (phrases.empty() || width < 40.0f) {
    return;
  }
  const std::size_t count = std::min<std::size_t>(phrases.size(), 16U);
  const float bar_h = 6.0f * scale;
  const float gap = 4.0f * scale;
  const ImVec2 pos = ImGui::GetCursorScreenPos();
  ImGui::Dummy(ImVec2(width, bar_h));

  ImDrawList* dl = ImGui::GetWindowDrawList();
  const float seg_w =
      std::max(4.0f, (width - gap * static_cast<float>(count - 1U)) / static_cast<float>(count));
  float x = pos.x;
  for (std::size_t i = 0; i < count; ++i) {
    const bool cleared = core::is_phrase_cleared(score, prog, i);
    const ImU32 col = cleared ? to_u32(c.success) : to_u32(c.control_bg);
    dl->AddRectFilled(ImVec2(x, pos.y), ImVec2(x + seg_w, pos.y + bar_h), col, bar_h * 0.5f);
    x += seg_w + gap;
  }
}

} // namespace

HomeDashboardActions draw_home_dashboard(core::UserProfile& profile,
                                         const core::FlashcardEngine& flashcard_engine,
                                         std::int64_t today_epoch_day,
                                         const core::LessonLibrary* lesson_library) {
  (void)flashcard_engine;
  HomeDashboardActions actions{};
  const auto& c = colors();
  const float scale = ImGui::GetStyle().FontScaleDpi;
  const float avail_w = ImGui::GetContentRegionAvail().x;
  const float max_w = std::min(1040.0f * scale, avail_w);
  const float left_pad = std::max(0.0f, (avail_w - max_w) * 0.5f);

  const core::KeySignature weekly_key = core::weekly_key_at(profile.weekly_key.key_index);
  const std::string weekly_key_name = core::format_key_name(weekly_key);
  const auto rhythm = core::compute_weekly_rhythm(profile.practice_history, today_epoch_day,
                                                  profile.preferences.weekly_goal_days);

  // Resolve active piece (prefer bookmark lesson if valid, else active_lesson_id)
  const core::LessonScore* active_lesson = nullptr;
  if (lesson_library != nullptr) {
    if (profile.next_session_bookmark.has_value()) {
      active_lesson = lesson_library->find_lesson(profile.next_session_bookmark->lesson_id);
    }
    if (active_lesson == nullptr) {
      active_lesson = lesson_library->find_lesson(profile.active_lesson_id);
    }
    if (active_lesson == nullptr && !lesson_library->built_in_lessons().empty()) {
      active_lesson = lesson_library->built_in_lessons().front();
    }
  }

  core::LessonProgress active_prog{};
  if (active_lesson != nullptr) {
    if (const auto it = profile.lesson_progress.find(active_lesson->meta.id);
        it != profile.lesson_progress.end()) {
      active_prog = it->second;
    }
  }

  const bool is_first_run = profile.practice_history.empty() &&
                            profile.imported_lesson_ids.empty() &&
                            active_prog.status == core::LessonMasteryStatus::New &&
                            !profile.next_session_bookmark.has_value();

  ImGui::SetCursorPosX(ImGui::GetCursorPosX() + left_pad);
  const float col_left_screen = ImGui::GetCursorScreenPos().x;
  const float col_right_screen = col_left_screen + max_w;
  ImGui::BeginGroup();
  ImGui::PushItemWidth(max_w);

  // 1. Studio Bench Header + Forgiving Weekly Rhythm (aligned flush to max_w right rail)
  {
    {
      ScopedFont lt(TypeStyle::LargeTitle);
      ImGui::TextUnformatted("Studio Bench");
    }
    const float rhythm_w = measure_weekly_rhythm_pill_width(rhythm);
    if (ImGui::GetItemRectMax().x + 12.0f * scale + rhythm_w <= col_right_screen) {
      ImGui::SameLine(
          0.0f, std::max(12.0f * scale, col_right_screen - ImGui::GetItemRectMax().x - rhythm_w));
      ImGui::SetCursorPosY(ImGui::GetCursorPosY() + 4.0f * scale);
    }
    if (draw_weekly_rhythm_pill(rhythm, profile.preferences.weekly_goal_days)) {
      actions.profile_dirty = true;
    }
    {
      ScopedFont sub(TypeStyle::Subheadline);
      if (!profile.practice_ritual.cue_text.empty()) {
        ImGui::TextColored(
            c.text_secondary, "%s  \xC2\xB7  Weekly Key: %s  \xC2\xB7  Ritual: %s (%d min)",
            core::format_epoch_day_iso(today_epoch_day).c_str(), weekly_key_name.c_str(),
            profile.practice_ritual.cue_text.c_str(), profile.practice_ritual.target_minutes);
        ImGui::SameLine(0.0f, 8.0f * scale);
        if (pill_button("Clear##clear_ritual", ButtonTone::Ghost, IconId::None, 22.0f)) {
          profile.practice_ritual.cue_text.clear();
          profile.practice_ritual.dismissed_prompt = true;
          actions.profile_dirty = true;
        }
      } else {
        ImGui::TextColored(c.text_secondary, "%s  \xC2\xB7  Weekly Key: %s",
                           core::format_epoch_day_iso(today_epoch_day).c_str(),
                           weekly_key_name.c_str());
      }
    }
  }

  // 1b. Warm Fresh Start Welcome Banner after >= 4 days away (zero streak-loss shame)
  if (core::is_fresh_start_return(profile, today_epoch_day)) {
    ImGui::Dummy(ImVec2(0.0f, 10.0f * scale));
    begin_card("##bench_fresh_start", ImVec2(max_w, 0.0f), 14.0f, 14.0f, true, false);
    section_kicker("FRESH WEEK \xC2\xB7 WELCOME BACK");
    {
      ScopedFont bf(TypeStyle::Body);
      ImGui::TextWrapped(
          "Good to have you back at the bench. Want a 90-second confidence warm-up on a familiar "
          "opening phrase, or jump straight back into your piece?");
    }
    ImGui::Dummy(ImVec2(0.0f, 8.0f * scale));
    if (pill_button("90s Familiar Phrase##fs_warmup", ButtonTone::SoftAccent, IconId::Play, 30.0f,
                    0.0f, true)) {
      actions.quick_two_min_run = true;
    }
    ImGui::SameLine(0.0f, 8.0f * scale);
    if (pill_button("Jump Straight In##fs_jump", ButtonTone::Secondary, IconId::ChevronRight, 30.0f,
                    0.0f, true)) {
      actions.resume_active_piece = true;
    }
    end_card();
  }

  ImGui::Dummy(ImVec2(0.0f, 12.0f * scale));

  // 2. Dominant Hero Card (ONE Primary CTA)
  begin_card("##bench_hero_card", ImVec2(max_w, 0.0f), 22.0f, 16.0f, true, true);
  {
    const float inner_w = ImGui::GetContentRegionAvail().x;
    const float row_right = ImGui::GetWindowPos().x + ImGui::GetWindowContentRegionMax().x;

    if (is_first_run) {
      section_kicker("WELCOME TO YOUR PIANO BENCH");
      ImGui::Dummy(ImVec2(0.0f, 4.0f * scale));
      {
        ScopedFont tf(TypeStyle::LargeTitle);
        ImGui::TextWrapped("What do you want to play today?");
      }
      {
        ScopedFont bf(TypeStyle::Body);
        ImGui::TextColored(
            c.text_secondary,
            "Drop any .mxl or .musicxml score onto the window, or jump straight into a piece "
            "below — no warm-up gate, no prose wall.");
      }
      ImGui::Dummy(ImVec2(0.0f, 12.0f * scale));

      if (pill_button("Play First Piece##bench_first_play", ButtonTone::Primary, IconId::Play,
                      40.0f, 0.0f, true, "Space / C8")) {
        actions.resume_active_piece = true;
      }
      if (ImGui::GetItemRectMax().x + 10.0f * scale + 176.0f * scale <= row_right) {
        ImGui::SameLine(0.0f, 10.0f * scale);
      }
      if (pill_button("Import .mxl Score##bench_first_imp", ButtonTone::SoftAccent, IconId::Plus,
                      40.0f, 0.0f, true)) {
        actions.request_import_score = true;
      }

      if (lesson_library != nullptr) {
        ImGui::Dummy(ImVec2(0.0f, 12.0f * scale));
        section_kicker("OR JUMP INTO A SIGNATURE PIECE");
        ImGui::Dummy(ImVec2(0.0f, 4.0f * scale));
        struct SigEntry {
          const char* id;
          const char* short_label;
        };
        static constexpr std::array<SigEntry, 3> kSignatureEntries{{
            {.id = "t3_01", .short_label = "Minuet in G"},
            {.id = "t5_03", .short_label = "Chopin Prelude in E Minor"},
            {.id = "t6_03", .short_label = "Ballade No. 1 Opening"},
        }};
        bool first_sig = true;
        for (const auto& entry : kSignatureEntries) {
          const auto* sc = lesson_library->find_lesson(entry.id);
          if (sc == nullptr) {
            continue;
          }
          const float est_w = ImGui::CalcTextSize(entry.short_label).x + 48.0f * scale;
          if (!first_sig && ImGui::GetItemRectMax().x + 8.0f * scale + est_w <= row_right) {
            ImGui::SameLine(0.0f, 8.0f * scale);
          }
          first_sig = false;
          const std::string lbl = std::format("{}##sig_{}", entry.short_label, entry.id);
          if (pill_button(lbl.c_str(), ButtonTone::Secondary, IconId::MusicNote, 30.0f)) {
            actions.open_lesson_id = sc->meta.id;
          }
        }
      }
    } else if (active_lesson != nullptr) {
      const auto next_step = core::suggest_next_practice_step(*active_lesson, active_prog);
      const auto prog_sum = core::summarize_lesson_progress(*active_lesson, active_prog);
      const std::string piece_key_name = core::format_key_name(active_lesson->meta.key);

      section_kicker("ON THE MUSIC STAND");
      ImGui::SameLine(0.0f, 8.0f * scale);
      status_pill(active_lesson->meta.is_imported
                      ? std::string("My Pieces")
                      : std::format("Tier {}", active_lesson->meta.tier),
                  StatusTone::Accent);
      ImGui::SameLine(0.0f, 6.0f * scale);
      status_pill(piece_key_name, StatusTone::Neutral);
      ImGui::SameLine(0.0f, 6.0f * scale);
      status_pill(prog_sum.milestone_label,
                  prog_sum.milestone_index == 4U ? StatusTone::Success : StatusTone::Neutral,
                  IconId::None, true);

      ImGui::Dummy(ImVec2(0.0f, 4.0f * scale));
      {
        ScopedFont tf(TypeStyle::LargeTitle);
        ImGui::TextWrapped("%s", active_lesson->meta.title.c_str());
      }

      std::string next_up_str;
      std::string resume_cta = "Resume Practice";
      if (profile.next_session_bookmark.has_value() &&
          profile.next_session_bookmark->lesson_id == active_lesson->meta.id &&
          !profile.next_session_bookmark->summary_label.empty()) {
        next_up_str = std::format("Next up: {}", profile.next_session_bookmark->summary_label);
        if (profile.next_session_bookmark->target_bpm >= 36.0) {
          next_up_str +=
              std::format("  \xC2\xB7  {:.0f} BPM", profile.next_session_bookmark->target_bpm);
        }
        if (profile.next_session_bookmark->phrase_index.has_value()) {
          resume_cta =
              std::format("Resume Phrase {}", *profile.next_session_bookmark->phrase_index + 1U);
        }
      } else {
        next_up_str = std::format("Next up: {}  \xC2\xB7  {}", next_step.label,
                                  active_lesson->meta.composer_source);
        resume_cta = std::format("Play {}", next_step.label);
      }
      if (active_prog.best_clean_bpm > 0.0) {
        next_up_str += std::format("  \xC2\xB7  Best clean {:.0f} BPM", active_prog.best_clean_bpm);
      }

      {
        ScopedFont sub(TypeStyle::Body);
        ImGui::TextColored(c.text_secondary, "%s", next_up_str.c_str());
      }

      ImGui::Dummy(ImVec2(0.0f, 8.0f * scale));
      draw_phrase_progress_strip(*active_lesson, active_prog, inner_w);
      ImGui::Dummy(ImVec2(0.0f, 12.0f * scale));

      const std::string resume_id = std::format("{}##bench_resume", resume_cta);
      if (pill_button(resume_id.c_str(), ButtonTone::Primary, IconId::Play, 40.0f, 0.0f, true,
                      "Space / C8")) {
        actions.resume_active_piece = true;
      }

      if (ImGui::GetItemRectMax().x + 10.0f * scale + 150.0f * scale <= row_right) {
        ImGui::SameLine(0.0f, 10.0f * scale);
      }
      if (pill_button("2-Min Quick Run##bench_quick", ButtonTone::SoftAccent, IconId::Bolt, 40.0f,
                      0.0f, true)) {
        actions.quick_two_min_run = true;
      }

      const std::string wu_lbl = std::format("90s {} Warm-Up##bench_wu", piece_key_name);
      if (ImGui::GetItemRectMax().x + 10.0f * scale + 185.0f * scale <= row_right) {
        ImGui::SameLine(0.0f, 10.0f * scale);
      }
      if (pill_button(wu_lbl.c_str(), ButtonTone::Secondary, IconId::Scale, 40.0f)) {
        actions.piece_key_warmup = true;
      }
    }
  }
  end_card();

  // 2b. Voluntary Practice Ritual (Implementation Intention — offered ONLY after Session 2+)
  if (core::should_offer_practice_ritual(profile)) {
    ImGui::Dummy(ImVec2(0.0f, 12.0f * scale));
    begin_card("##bench_ritual_card", ImVec2(max_w, 0.0f), 14.0f, 14.0f, true);
    static int selected_cue_idx = 1; // Default "After dinner"
    static int selected_mins = 10;
    static constexpr std::array<const char*, 3> kCuePresets{"Morning coffee", "After dinner",
                                                            "Before bed"};
    static constexpr std::array<int, 3> kMinPresets{5, 10, 15};

    section_kicker("OPTIONAL BENCH RITUAL");
    {
      ScopedFont sf(TypeStyle::Subheadline);
      ImGui::TextWrapped("Set a quiet cue for when you usually like to sit at the piano (optional, "
                         "reversible anytime):");
    }
    ImGui::Dummy(ImVec2(0.0f, 6.0f * scale));
    const float r_right = ImGui::GetWindowPos().x + ImGui::GetWindowContentRegionMax().x;
    for (int i = 0; i < static_cast<int>(kCuePresets.size()); ++i) {
      if (i > 0 && ImGui::GetItemRectMax().x + 6.0f * scale + 110.0f * scale <= r_right) {
        ImGui::SameLine(0.0f, 6.0f * scale);
      }
      const std::string lbl = std::format("{}##rit_cue_{}", kCuePresets[i], i);
      if (pill_button(lbl.c_str(),
                      selected_cue_idx == i ? ButtonTone::SoftAccent : ButtonTone::Secondary,
                      IconId::None, 26.0f, 0.0f, true)) {
        selected_cue_idx = i;
      }
    }
    if (ImGui::GetItemRectMax().x + 12.0f * scale + 150.0f * scale <= r_right) {
      ImGui::SameLine(0.0f, 12.0f * scale);
    }
    for (int i = 0; i < static_cast<int>(kMinPresets.size()); ++i) {
      if (i > 0) {
        ImGui::SameLine(0.0f, 4.0f * scale);
      }
      const std::string mlbl = std::format("{}m##rit_m_{}", kMinPresets[i], i);
      if (pill_button(mlbl.c_str(),
                      selected_mins == kMinPresets[i] ? ButtonTone::SoftAccent
                                                      : ButtonTone::Secondary,
                      IconId::None, 26.0f, 0.0f, true)) {
        selected_mins = kMinPresets[i];
      }
    }
    if (ImGui::GetItemRectMax().x + 12.0f * scale + 150.0f * scale <= r_right) {
      ImGui::SameLine(0.0f, 12.0f * scale);
    }
    if (pill_button("Save##rit_save", ButtonTone::Primary, IconId::Check, 26.0f, 0.0f, true)) {
      profile.practice_ritual.cue_text = kCuePresets[selected_cue_idx];
      profile.practice_ritual.target_minutes = selected_mins;
      profile.practice_ritual.dismissed_prompt = false;
      actions.profile_dirty = true;
    }
    ImGui::SameLine(0.0f, 6.0f * scale);
    if (pill_button("Not now##rit_skip", ButtonTone::Ghost, IconId::None, 26.0f, 0.0f, true)) {
      profile.practice_ritual.dismissed_prompt = true;
      actions.profile_dirty = true;
    }
    end_card();
  }

  ImGui::Dummy(ImVec2(0.0f, 14.0f * scale));

  // 3. Adaptive 3-Card Utility Row (exact max_w bounds + equalized non-clipping row height)
  const bool stack_cards = (max_w < 740.0f * scale);
  static float prev_layout_max_w = 0.0f;
  static float prev_layout_scale = 0.0f;
  static float util_row_min_h = 0.0f;
  static float shelf_row_min_h = 0.0f;
  if (std::abs(max_w - prev_layout_max_w) > 2.0f || std::abs(scale - prev_layout_scale) > 0.01f) {
    util_row_min_h = 0.0f;
    shelf_row_min_h = 0.0f;
    prev_layout_max_w = max_w;
    prev_layout_scale = scale;
  }

  const auto due_spots =
      core::due_trouble_spot_indices(profile.trouble_spot_queue, today_epoch_day);
  const std::size_t imported_count = lesson_library != nullptr
                                         ? lesson_library->imported_lessons().size()
                                         : profile.imported_lesson_ids.size();
  std::size_t due_srs = 0U;
  for (const auto& card : profile.srs_cards) {
    if (card.due_epoch_day <= today_epoch_day) {
      ++due_srs;
    }
  }

  auto draw_my_pieces_card = [&](float min_h) -> float {
    if (!stack_cards && min_h > 0.0f) {
      ImGui::SetNextWindowSizeConstraints(ImVec2(0.0f, min_h), ImVec2(1e6f, 1e6f));
    }
    begin_card("##bench_util_pieces", ImVec2(stack_cards ? max_w : 0.0f, 0.0f), 16.0f, 14.0f, true,
               true);
    section_kicker("MY PIECES");
    ImGui::Dummy(ImVec2(0.0f, 4.0f * scale));
    {
      ScopedFont tf(TypeStyle::Title2);
      if (imported_count == 0U) {
        ImGui::TextWrapped("Bring your sheet music");
      } else {
        ImGui::Text("%zu %s", imported_count, imported_count == 1U ? "score" : "scores");
      }
    }
    {
      ScopedFont sub(TypeStyle::Subheadline);
      ImGui::PushStyleColor(ImGuiCol_Text, c.text_secondary);
      ImGui::TextWrapped("%s", imported_count == 0U
                                   ? "Drop .mxl or .musicxml anywhere to play right away."
                                   : "Your imported repertoire, sliced into playable phrases.");
      ImGui::PopStyleColor();
    }
    ImGui::Dummy(ImVec2(0.0f, 10.0f * scale));
    if (pill_button("Import .mxl##bench_u_imp", ButtonTone::SoftAccent, IconId::Plus, 30.0f)) {
      actions.request_import_score = true;
    }
    ImGui::SameLine(0.0f, 8.0f * scale);
    if (pill_button("Library##bench_u_lib", ButtonTone::Secondary, IconId::MusicNote, 30.0f)) {
      actions.open_my_pieces = true;
    }
    end_card();
    return ImGui::GetItemRectSize().y;
  };

  auto draw_focus_spots_card = [&](float min_h) -> float {
    if (!stack_cards && min_h > 0.0f) {
      ImGui::SetNextWindowSizeConstraints(ImVec2(0.0f, min_h), ImVec2(1e6f, 1e6f));
    }
    begin_card("##bench_util_spots", ImVec2(stack_cards ? max_w : 0.0f, 0.0f), 16.0f, 14.0f, true,
               true);
    section_kicker("FOCUS SPOTS");
    ImGui::Dummy(ImVec2(0.0f, 4.0f * scale));
    if (!due_spots.empty()) {
      const std::size_t q_idx = due_spots.front();
      const auto& card = profile.trouble_spot_queue[q_idx];
      const core::LessonScore* ts_lesson =
          lesson_library != nullptr ? lesson_library->find_lesson(card.lesson_id) : nullptr;
      const std::string title = ts_lesson != nullptr ? ts_lesson->meta.title : card.lesson_id;
      const std::string bars = (card.start_bar_index == card.end_bar_index)
                                   ? std::format("Bar {}", card.start_bar_index + 1U)
                                   : std::format("Bars {}\xE2\x80\x93{}", card.start_bar_index + 1U,
                                                 card.end_bar_index + 1U);
      {
        ScopedFont tf(TypeStyle::Title2);
        ImGui::TextColored(c.warning_text, "%zu ready to drill", due_spots.size());
      }
      {
        ScopedFont sub(TypeStyle::Subheadline);
        ImGui::PushStyleColor(ImGuiCol_Text, c.text_secondary);
        ImGui::TextWrapped("%s \xC2\xB7 %s", title.c_str(), bars.c_str());
        ImGui::PopStyleColor();
      }
      ImGui::Dummy(ImVec2(0.0f, 10.0f * scale));
      if (pill_button("Drill Top Spot##bench_u_drill", ButtonTone::SoftAccent, IconId::Repeat,
                      30.0f)) {
        actions.open_trouble_spot_index = q_idx;
      }
    } else {
      {
        ScopedFont tf(TypeStyle::Title2);
        if (due_srs > 0U) {
          ImGui::Text("%zu in Review Queue", due_srs);
        } else {
          ImGui::TextColored(c.success_text, "All clear");
        }
      }
      {
        ScopedFont sub(TypeStyle::Subheadline);
        ImGui::PushStyleColor(ImGuiCol_Text, c.text_secondary);
        ImGui::TextWrapped("%s", due_srs > 0U
                                     ? "Spaced repertoire recall cards ready when you are."
                                     : "Trouble bars automatically collect here as you play.");
        ImGui::PopStyleColor();
      }
      ImGui::Dummy(ImVec2(0.0f, 10.0f * scale));
      if (pill_button("Review Queue##bench_u_srs", ButtonTone::Secondary, IconId::Layers, 30.0f)) {
        actions.open_free_stage = core::AutopilotStage::Stage4ASrs;
      }
    }
    end_card();
    return ImGui::GetItemRectSize().y;
  };

  auto draw_guided_session_card = [&](float min_h) -> float {
    if (!stack_cards && min_h > 0.0f) {
      ImGui::SetNextWindowSizeConstraints(ImVec2(0.0f, min_h), ImVec2(1e6f, 1e6f));
    }
    begin_card("##bench_util_guided", ImVec2(stack_cards ? max_w : 0.0f, 0.0f), 16.0f, 14.0f, true,
               true);
    section_kicker("GUIDED SESSION");
    ImGui::Dummy(ImVec2(0.0f, 4.0f * scale));
    static constexpr std::array<std::string_view, 5> kDurs{"10m", "15m", "30m", "45m", "60m"};
    int idx = preset_to_ui_index(profile.preferences.autopilot_duration);
    const float seg_w = std::min(248.0f, ImGui::GetContentRegionAvail().x / scale);
    if (segmented_control("##bench_ap_dur", &idx, kDurs, seg_w, 28.0f)) {
      profile.preferences.autopilot_duration = ui_index_to_preset(idx);
    }
    ImGui::Dummy(ImVec2(0.0f, 6.0f * scale));
    (void)settings_toggle_row("Start with active piece", "##bench_ap_rep_first",
                              &profile.preferences.autopilot_repertoire_first);
    ImGui::Dummy(ImVec2(0.0f, 6.0f * scale));
    const std::string start_lbl =
        std::format("Start {}m Session##bench_u_ap",
                    core::autopilot_preset_minutes(profile.preferences.autopilot_duration));
    if (pill_button(start_lbl.c_str(), ButtonTone::SoftAccent, IconId::PlayCircle, 30.0f, 0.0f,
                    false, "B0")) {
      actions.start_autopilot = true;
    }
    end_card();
    return ImGui::GetItemRectSize().y;
  };

  if (stack_cards) {
    (void)draw_my_pieces_card(0.0f);
    ImGui::Dummy(ImVec2(0.0f, 10.0f * scale));
    (void)draw_focus_spots_card(0.0f);
    ImGui::Dummy(ImVec2(0.0f, 10.0f * scale));
    (void)draw_guided_session_card(0.0f);
  } else {
    ImGui::PushStyleVar(ImGuiStyleVar_CellPadding, ImVec2(6.0f * scale, 0.0f));
    if (ImGui::BeginTable("##bench_util_grid", 3,
                          ImGuiTableFlags_SizingStretchSame | ImGuiTableFlags_NoPadOuterX,
                          ImVec2(max_w, 0.0f))) {
      ImGui::TableNextRow();
      ImGui::TableSetColumnIndex(0);
      const float h0 = draw_my_pieces_card(util_row_min_h);
      ImGui::TableSetColumnIndex(1);
      const float h1 = draw_focus_spots_card(util_row_min_h);
      ImGui::TableSetColumnIndex(2);
      const float h2 = draw_guided_session_card(util_row_min_h);
      util_row_min_h = std::max({h0, h1, h2});
      ImGui::EndTable();
    }
    ImGui::PopStyleVar();
  }

  // 4. Recent Pieces Shelf (Up to 3 pieces)
  if (lesson_library != nullptr) {
    std::vector<const core::LessonScore*> shelf;
    auto push_unique = [&](const core::LessonScore* sc) {
      if (sc == nullptr || shelf.size() >= 3U) {
        return;
      }
      if (std::ranges::find(shelf, sc) == shelf.end()) {
        shelf.push_back(sc);
      }
    };

    // Prioritize most recently practiced pieces by last_practiced_epoch_day
    std::vector<std::pair<std::int64_t, std::string>> practiced;
    for (const auto& [lid, lp] : profile.lesson_progress) {
      if (lp.last_practiced_epoch_day > 0) {
        practiced.emplace_back(lp.last_practiced_epoch_day, lid);
      }
    }
    std::ranges::sort(practiced, [](const auto& a, const auto& b) { return a.first > b.first; });
    for (const auto& [day, lid] : practiced) {
      (void)day;
      push_unique(lesson_library->find_lesson(lid));
    }
    for (const auto* imp : lesson_library->imported_lessons()) {
      push_unique(imp);
    }
    if (shelf.size() < 3U) {
      for (const char* fallback_id : {"t1_01", "t3_01", "t5_03"}) {
        push_unique(lesson_library->find_lesson(fallback_id));
      }
    }

    if (!shelf.empty()) {
      ImGui::Dummy(ImVec2(0.0f, 16.0f * scale));
      section_kicker("CONTINUE LEARNING");
      ImGui::Dummy(ImVec2(0.0f, 6.0f * scale));

      auto draw_shelf_card = [&](const core::LessonScore* sc, float min_h) -> float {
        const auto prog_it = profile.lesson_progress.find(sc->meta.id);
        const core::LessonProgress lp =
            (prog_it != profile.lesson_progress.end()) ? prog_it->second : core::LessonProgress{};
        const auto sum = core::summarize_lesson_progress(*sc, lp);
        const std::string cid = std::format("##shelf_{}", sc->meta.id);
        if (!stack_cards && min_h > 0.0f) {
          ImGui::SetNextWindowSizeConstraints(ImVec2(0.0f, min_h), ImVec2(1e6f, 1e6f));
        }
        begin_card(cid.c_str(), ImVec2(stack_cards ? max_w : 0.0f, 0.0f), 14.0f, 12.0f, true,
                   active_lesson != nullptr && sc->meta.id == active_lesson->meta.id);
        status_pill(sc->meta.is_imported ? std::string("My Pieces")
                                         : std::format("Tier {}", sc->meta.tier),
                    sc->meta.is_imported ? StatusTone::Accent : StatusTone::Neutral);
        ImGui::SameLine(0.0f, 6.0f * scale);
        status_pill(sum.milestone_label,
                    sum.milestone_index == 4U ? StatusTone::Success : StatusTone::Neutral,
                    IconId::None, true);
        ImGui::Dummy(ImVec2(0.0f, 4.0f * scale));
        {
          ScopedFont hf(TypeStyle::Headline);
          ImGui::TextWrapped("%s", sc->meta.title.c_str());
        }
        {
          ScopedFont cf(TypeStyle::Caption);
          ImGui::TextColored(c.text_secondary, "%s  \xC2\xB7  %zu bars",
                             core::format_key_name(sc->meta.key).c_str(), sc->measures.size());
        }
        ImGui::Dummy(ImVec2(0.0f, 6.0f * scale));
        draw_phrase_progress_strip(*sc, lp, ImGui::GetContentRegionAvail().x);
        ImGui::Dummy(ImVec2(0.0f, 8.0f * scale));
        const std::string btn_id = std::format("Play##shelf_play_{}", sc->meta.id);
        if (pill_button(btn_id.c_str(), ButtonTone::Secondary, IconId::Play, 28.0f)) {
          actions.open_lesson_id = sc->meta.id;
        }
        end_card();
        return ImGui::GetItemRectSize().y;
      };

      if (stack_cards) {
        for (std::size_t i = 0; i < shelf.size(); ++i) {
          if (i > 0U) {
            ImGui::Dummy(ImVec2(0.0f, 8.0f * scale));
          }
          (void)draw_shelf_card(shelf[i], 0.0f);
        }
      } else {
        ImGui::PushStyleVar(ImGuiStyleVar_CellPadding, ImVec2(6.0f * scale, 0.0f));
        if (ImGui::BeginTable("##bench_shelf_grid", static_cast<int>(shelf.size()),
                              ImGuiTableFlags_SizingStretchSame | ImGuiTableFlags_NoPadOuterX,
                              ImVec2(max_w, 0.0f))) {
          ImGui::TableNextRow();
          float max_sh = 0.0f;
          for (std::size_t i = 0; i < shelf.size(); ++i) {
            ImGui::TableSetColumnIndex(static_cast<int>(i));
            max_sh = std::max(max_sh, draw_shelf_card(shelf[i], shelf_row_min_h));
          }
          shelf_row_min_h = max_sh;
          ImGui::EndTable();
        }
        ImGui::PopStyleVar();
      }
    }
  }

  // 5. Quiet Studio Footer: Weekly Key Popover + Practice Log Summary
  ImGui::Dummy(ImVec2(0.0f, 14.0f * scale));
  begin_card("##bench_footer", ImVec2(max_w, 0.0f), 12.0f, 12.0f, true, false);
  {
    ScopedFont sf(TypeStyle::Subheadline);
    ImGui::AlignTextToFramePadding();
    ImGui::TextColored(c.text_secondary, "Skill Lab Key: %s  \xC2\xB7  %d %s logged",
                       weekly_key_name.c_str(), rhythm.total_sessions,
                       rhythm.total_sessions == 1 ? "session" : "sessions");
  }
  ImGui::SameLine(0.0f, 12.0f * scale);
  if (pill_button("Change Key##home_key_btn", ButtonTone::Secondary, IconId::Sliders, 26.0f)) {
    ImGui::OpenPopup("##home_key_popover");
  }
  if (ImGui::BeginPopup("##home_key_popover")) {
    const float pop_w = 240.0f * scale;
    section_kicker("SELECT WEEKLY KEY");
    ImGui::Spacing();
    ImGui::SetNextItemWidth(pop_w);
    if (ImGui::BeginCombo("##home_key_combo", weekly_key_name.c_str())) {
      for (std::size_t i = 0; i < core::kWeeklyKeyCycle.size(); ++i) {
        const auto candidate = core::weekly_key_at(i);
        const std::string lbl =
            std::format("Wk {:02d}  \xC2\xB7  {}", i + 1U, core::format_key_name(candidate));
        const bool sel = (i == profile.weekly_key.key_index);
        if (ImGui::Selectable(lbl.c_str(), sel)) {
          profile.weekly_key.key_index = i;
          profile.weekly_key.manual_override = true;
          actions.weekly_key_changed = true;
        }
        if (sel) {
          ImGui::SetItemDefaultFocus();
        }
      }
      ImGui::EndCombo();
    }
    ImGui::Spacing();
    bool auto_rotate = !profile.weekly_key.manual_override;
    if (settings_toggle_row("Auto-Rotate Weekly", "##home_auto_rot", &auto_rotate)) {
      profile.weekly_key.manual_override = !auto_rotate;
      if (auto_rotate) {
        profile.weekly_key = core::sync_weekly_key(profile.weekly_key, today_epoch_day);
      }
      actions.weekly_key_changed = true;
    }
    if (weekly_key.mode == core::Mode::Minor) {
      ImGui::Spacing();
      static constexpr std::array<std::string_view, 2> kMinorModes{"Harmonic", "Natural"};
      int mm = static_cast<int>(profile.preferences.minor_scale_mode);
      if (segmented_control("##home_minor_seg", &mm, kMinorModes, pop_w / scale, 28.0f)) {
        profile.preferences.minor_scale_mode = static_cast<core::MinorScaleMode>(mm);
        actions.weekly_key_changed = true;
      }
    }
    ImGui::EndPopup();
  }
  end_card();

  ImGui::PopItemWidth();
  ImGui::EndGroup();
  return actions;
}

} // namespace selfano::ui
