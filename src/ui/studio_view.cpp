#include "ui/studio_view.hpp"

#include "core/autopilot.hpp"
#include "core/lesson_library.hpp"
#include "core/profile_store.hpp"

#include "ui/design_system.hpp"
#include "ui/icons.hpp"
#include "ui/my_pieces_view.hpp"
#include "ui/widgets.hpp"

#include "imgui.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <format>
#include <optional>
#include <string>
#include <string_view>

namespace selfano::ui {

StudioViewActions StudioView::draw(MyPiecesView& my_pieces_view, const core::LessonLibrary& library,
                                   const core::UserProfile& profile,
                                   std::string_view active_lesson_id, std::int64_t today_epoch_day,
                                   std::size_t due_srs_count, std::string& import_error,
                                   bool import_modal_open) {
  StudioViewActions actions{};
  const auto& c = colors();
  const float scale = ImGui::GetStyle().FontScaleDpi;
  if (ImGui::BeginChild("##studio_scroll", ImVec2(0.0f, 0.0f))) {
    const float avail_w = ImGui::GetContentRegionAvail().x;
    const float max_w = std::min(1080.0f * scale, std::max(320.0f * scale, avail_w - 6.0f * scale));
    const float left_pad = std::max(0.0f, (avail_w - max_w) * 0.5f);
    ImGui::SetCursorPosX(ImGui::GetCursorPosX() + left_pad);
    const float col_right = ImGui::GetCursorScreenPos().x + max_w;
    ImGui::BeginGroup();
    ImGui::PushItemWidth(max_w);

    // Header Row: Studio + [My Pieces | Free Tools] + [+ Import Score]
    const float hdr_y = ImGui::GetCursorPosY();
    float title_h = 0.0f;
    {
      ScopedFont lt(TypeStyle::LargeTitle);
      title_h = ImGui::GetTextLineHeight();
      ImGui::TextUnformatted("Studio");
    }

    const auto imported_count = library.imported_lessons().size();
    const std::string mp_tab = imported_count > 0U ? std::format("My Pieces ({})", imported_count)
                                                   : std::string("My Pieces");
    const std::array<std::string_view, 2> kTabs{mp_tab, "Free Tools"};
    int tab_idx = static_cast<int>(sub_tab_);
    const float seg_w = measure_segmented_control(kTabs, 232.0f);
    const float ctrl_h = 32.0f * scale;
    const float ctrl_y = hdr_y + std::max(0.0f, (title_h - ctrl_h) * 0.5f);
    if (ImGui::GetItemRectMax().x + 16.0f * scale + seg_w <= col_right) {
      ImGui::SameLine(0.0f, 16.0f * scale);
      ImGui::SetCursorPosY(ctrl_y);
    }
    if (segmented_control("##studio_tab_seg", &tab_idx, kTabs, 232.0f, 32.0f)) {
      sub_tab_ = static_cast<StudioSubTab>(tab_idx);
    }

    const char* import_id = "Import .mxl / .mid##studio_import";
    const float import_w =
        measure_pill_button(import_id, ButtonTone::Primary, IconId::Plus, 0.0f, true);
    if (ImGui::GetItemRectMax().x + 12.0f * scale + import_w <= col_right) {
      ImGui::SameLine(0.0f,
                      std::max(12.0f * scale, col_right - ImGui::GetItemRectMax().x - import_w));
      ImGui::SetCursorPosY(ctrl_y);
    }
    if (pill_button(import_id, ButtonTone::Primary, IconId::Plus, 32.0f, 0.0f, true)) {
      actions.my_pieces.request_import_dialog = true;
    }

    ImGui::Dummy(ImVec2(0.0f, 10.0f * scale));

    if (sub_tab_ == StudioSubTab::MyPieces) {
      const auto mp_act = my_pieces_view.draw(library, profile, active_lesson_id, today_epoch_day,
                                              import_error, import_modal_open, true, max_w);
      if (mp_act.request_import_dialog) {
        actions.my_pieces.request_import_dialog = true;
      }
      if (mp_act.open_lesson_id.has_value()) {
        actions.my_pieces.open_lesson_id = mp_act.open_lesson_id;
      }
      if (mp_act.record_lesson_id.has_value()) {
        actions.my_pieces.record_lesson_id = mp_act.record_lesson_id;
      }
      if (mp_act.edit_lesson.has_value()) {
        actions.my_pieces.edit_lesson = mp_act.edit_lesson;
      }
      if (mp_act.delete_lesson_id.has_value()) {
        actions.my_pieces.delete_lesson_id = mp_act.delete_lesson_id;
      }
      if (mp_act.open_bridge_lesson_id.has_value()) {
        actions.my_pieces.open_bridge_lesson_id = mp_act.open_bridge_lesson_id;
      }
    } else {
      {
        ScopedFont sub(TypeStyle::Body);
        ImGui::PushStyleColor(ImGuiCol_Text, c.text_secondary);
        ImGui::TextWrapped("Open any practice gym directly outside your daily Today plan.");
        ImGui::PopStyleColor();
      }
      ImGui::Dummy(ImVec2(0.0f, 10.0f * scale));

      struct ToolCardSpec {
        const char* id;
        const char* kicker;
        const char* title;
        const char* desc;
        IconId icon;
        std::optional<core::AutopilotStage> stage;
        bool companion{false};
        bool rhythm_tap{false};
        bool harmony_lab{false};
        std::string badge{};
      };

      const std::string srs_badge =
          due_srs_count > 0U ? std::format("{} due", due_srs_count) : std::string{};
      const std::array<ToolCardSpec, 8> tools{{
          {.id = "##st_tool_wu",
           .kicker = "TECHNIQUE & KEYS",
           .title = "Key & Harmony Warm-Up",
           .desc = "Scales, arpeggios, triad inversions, and voice-led cadences in all 24 keys.",
           .icon = IconId::Scale,
           .stage = core::AutopilotStage::Stage1WarmUp},
          {.id = "##st_tool_rhy",
           .kicker = "PULSE & POLYRHYTHM",
           .title = "Rhythm Tap",
           .desc = "Pitch-off dotted rhythms, 6/8 sway, and 2-hand Chopin 3:2 polyrhythms.",
           .icon = IconId::Metronome,
           .stage = std::nullopt,
           .rhythm_tap = true},
          {.id = "##st_tool_harm",
           .kicker = "PLAY-THE-CHORD THEORY",
           .title = "Harmony Lab",
           .desc = "Play inversions, V7/V secondary dominants, and Neapolitan bII6 chords live.",
           .icon = IconId::Chords,
           .stage = std::nullopt,
           .harmony_lab = true},
          {.id = "##st_tool_et",
           .kicker = "SIGHT-READING",
           .title = "Sight-Reading Etudes",
           .desc = "Fresh continuous passages with steady-pulse or wait-for-note reading.",
           .icon = IconId::MusicNote,
           .stage = core::AutopilotStage::Stage2BEtudes},
          {.id = "##st_tool_fc",
           .kicker = "RECOGNITION SPEED",
           .title = "Adaptive Flashcards",
           .desc = "Landmarks, intervals, and chords adapted to your slowest shapes.",
           .icon = IconId::Bolt,
           .stage = core::AutopilotStage::Stage2AFlashcards},
          {.id = "##st_tool_ear",
           .kicker = "MUSICIANSHIP",
           .title = "Ear Trainer",
           .desc = "Play back melodies, chord qualities, and progressions by ear.",
           .icon = IconId::Headphones,
           .stage = core::AutopilotStage::Stage4BEarTrainer},
          {.id = "##st_tool_comp",
           .kicker = "CHORD CHARTS",
           .title = "Companion Mode",
           .desc = "Flexible chord progression accompaniment with passing-tone tolerance.",
           .icon = IconId::Chords,
           .stage = std::nullopt,
           .companion = true},
          {.id = "##st_tool_srs",
           .kicker = "MEMORY RETENTION",
           .title = "Review Deck (SM-2)",
           .desc = "Spaced-repetition memory prompts keeping mastered sections fresh.",
           .icon = IconId::Layers,
           .stage = core::AutopilotStage::Stage4ASrs,
           .companion = false,
           .badge = srs_badge},
      }};

      const int cols = (max_w >= 860.0f * scale) ? 3 : ((max_w >= 540.0f * scale) ? 2 : 1);
      const int cache_w = static_cast<int>(std::round(max_w));
      const int cache_scale = static_cast<int>(std::round(scale * 100.0f));
      if (cols != tool_cache_cols_ || std::abs(cache_w - tool_cache_w_) > 4 ||
          cache_scale != tool_cache_scale_) {
        tool_min_h_ = 0.0f;
        tool_cache_cols_ = cols;
        tool_cache_w_ = cache_w;
        tool_cache_scale_ = cache_scale;
      }
      float max_h = 0.0f;

      ImGui::PushStyleVar(ImGuiStyleVar_CellPadding, ImVec2(6.0f * scale, 6.0f * scale));
      if (ImGui::BeginTable("##studio_tools_grid", cols,
                            ImGuiTableFlags_SizingStretchSame | ImGuiTableFlags_NoPadOuterX,
                            ImVec2(max_w, 0.0f))) {
        for (std::size_t i = 0; i < tools.size(); ++i) {
          if (static_cast<int>(i) % cols == 0) {
            ImGui::TableNextRow();
          }
          ImGui::TableSetColumnIndex(static_cast<int>(i) % cols);
          const auto& t = tools[i];
          if (cols > 1 && tool_min_h_ > 0.0f) {
            ImGui::SetNextWindowSizeConstraints(ImVec2(0.0f, tool_min_h_), ImVec2(1e6f, 1e6f));
          }
          begin_card(t.id, ImVec2(0.0f, 0.0f), 16.0f, 14.0f, true, true);
          const float kicker_y = ImGui::GetCursorPosY();
          const float pill_h = status_pill_height();
          {
            ScopedFont cf(TypeStyle::Caption);
            ImGui::SetCursorPosY(kicker_y +
                                 std::max(0.0f, (pill_h - ImGui::GetTextLineHeight()) * 0.5f));
          }
          section_kicker(t.kicker);
          if (!t.badge.empty()) {
            if (same_line_or_wrap(measure_status_pill(t.badge, IconId::None, true), 8.0f)) {
              ImGui::SetCursorPosY(kicker_y);
            }
            status_pill(t.badge, StatusTone::Warning, IconId::None, true);
          }
          ImGui::SetCursorPosY(std::max(ImGui::GetCursorPosY(), kicker_y + pill_h));
          ImGui::Dummy(ImVec2(0.0f, 4.0f * scale));
          {
            ScopedFont hf(TypeStyle::Title2);
            ImGui::TextWrapped("%s", t.title);
          }
          ImGui::Dummy(ImVec2(0.0f, 2.0f * scale));
          {
            ScopedFont sf(TypeStyle::Subheadline);
            text_wrapped_colored(c.text_secondary, t.desc);
          }
          ImGui::Dummy(ImVec2(0.0f, 10.0f * scale));
          const float open_btn_h = 30.0f * scale;
          if (cols > 1 && tool_min_h_ > 0.0f) {
            const float remaining_y = ImGui::GetContentRegionAvail().y;
            if (remaining_y > open_btn_h + 1.0f) {
              ImGui::SetCursorPosY(ImGui::GetCursorPosY() + (remaining_y - open_btn_h));
            }
          }
          const std::string btn = std::format("Open##open_{}", i);
          if (pill_button(btn.c_str(), ButtonTone::SoftAccent, t.icon, 30.0f, 0.0f, true)) {
            if (t.companion) {
              actions.open_companion_tool = true;
            } else if (t.rhythm_tap) {
              actions.open_rhythm_tap = true;
            } else if (t.harmony_lab) {
              actions.open_harmony_lab = true;
            } else if (t.stage.has_value()) {
              actions.open_free_stage = *t.stage;
            }
          }
          end_card();
          max_h = std::max(max_h, ImGui::GetItemRectSize().y);
        }
        ImGui::EndTable();
      }
      ImGui::PopStyleVar();
      if (cols > 1) {
        tool_min_h_ = max_h;
      }
    }

    ImGui::PopItemWidth();
    ImGui::EndGroup();
  }
  ImGui::EndChild();
  return actions;
}

} // namespace selfano::ui
