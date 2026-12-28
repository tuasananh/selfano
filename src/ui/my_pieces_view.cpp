#include "ui/my_pieces_view.hpp"

#include "core/key_signature.hpp"
#include "core/lesson_engine.hpp"
#include "core/lesson_library.hpp"
#include "core/lesson_score.hpp"
#include "core/profile_store.hpp"

#include "ui/design_system.hpp"
#include "ui/icons.hpp"
#include "ui/widgets.hpp"

#include "imgui.h"

#include <algorithm>
#include <cstdint>
#include <format>
#include <string>
#include <string_view>

namespace selfano::ui {

MyPiecesActions MyPiecesView::draw(const core::LessonLibrary& library,
                                   const core::UserProfile& profile,
                                   std::string_view active_lesson_id, std::int64_t today_epoch_day,
                                   std::string& import_error, bool import_modal_open,
                                   bool embedded_in_studio, float embedded_width) {
  MyPiecesActions actions{};
  const auto& c = colors();
  const float scale = ImGui::GetStyle().FontScaleDpi;
  const float avail_w = ImGui::GetContentRegionAvail().x;
  const float max_w = embedded_in_studio && embedded_width > 0.0f
                          ? embedded_width
                          : std::min(1040.0f * scale, avail_w);
  const float left_pad = embedded_in_studio ? 0.0f : std::max(0.0f, (avail_w - max_w) * 0.5f);

  const bool opened_child =
      embedded_in_studio || ImGui::BeginChild("##my_pieces_scroll", ImVec2(0.0f, 0.0f));
  if (opened_child) {
    if (!embedded_in_studio) {
      ImGui::SetCursorPosX(ImGui::GetCursorPosX() + left_pad);
    }
    const float col_right_screen = ImGui::GetCursorScreenPos().x + max_w;
    ImGui::BeginGroup();
    ImGui::PushItemWidth(max_w);

    const auto imported = library.imported_lessons();
    if (!embedded_in_studio) {
      // Header row
      const float hdr_y = ImGui::GetCursorPosY();
      float title_h = 0.0f;
      {
        ScopedFont lt(TypeStyle::LargeTitle);
        title_h = ImGui::GetTextLineHeight();
        ImGui::TextUnformatted("My Pieces");
      }
      const char* import_top_id = "Import Score (.mxl / .mid)##mp_import_top";
      const float import_btn_w =
          measure_pill_button(import_top_id, ButtonTone::Primary, IconId::Plus, 0.0f, true);
      if (ImGui::GetItemRectMax().x + 12.0f * scale + import_btn_w <= col_right_screen) {
        ImGui::SameLine(0.0f, std::max(12.0f * scale, col_right_screen - ImGui::GetItemRectMax().x -
                                                          import_btn_w));
        ImGui::SetCursorPosY(hdr_y + std::max(0.0f, (title_h - 36.0f * scale) * 0.5f));
      }
      if (pill_button(import_top_id, ButtonTone::Primary, IconId::Plus, 36.0f, 0.0f, true)) {
        actions.request_import_dialog = true;
      }
    }

    {
      ScopedFont sub(TypeStyle::Body);
      text_wrapped_colored(c.text_secondary,
                           "Bring any piano sheet music in .mxl, .musicxml, or Standard MIDI "
                           "(.mid) format \xE2\x80\x94 opens straight to playable phrases with "
                           "auto hand splitting and chord detection.");
    }

    ImGui::Dummy(ImVec2(0.0f, 10.0f * scale));

    // Inline Drag-and-Drop Banner + Expandable Score-Finding Guide button
    begin_card("##mp_drop_hint", ImVec2(max_w, 0.0f), 14.0f, 12.0f, true, true);
    {
      const char* guide_btn_id = score_guide_expanded_ ? "Hide score guide##mp_sg_tog"
                                                       : "Where to find scores?##mp_sg_tog";
      const ButtonTone guide_tone =
          score_guide_expanded_ ? ButtonTone::SoftAccent : ButtonTone::Secondary;
      const float guide_w = measure_pill_button(guide_btn_id, guide_tone, IconId::Eye, 0.0f, true);
      const float card_right = ImGui::GetWindowPos().x + ImGui::GetWindowContentRegionMax().x;
      const float row_y = ImGui::GetCursorPosY();
      const float ctrl_h = 26.0f * scale;
      const float pill_h = status_pill_height();
      ImGui::SetCursorPosY(row_y + std::max(0.0f, (ctrl_h - pill_h) * 0.5f));
      status_pill("Drag & Drop", StatusTone::Accent, IconId::Plus);
      ImGui::SameLine(0.0f, 10.0f * scale);
      ImGui::SetCursorPosY(row_y);
      const float text_start_x = ImGui::GetCursorScreenPos().x;
      const float inline_text_w = card_right - text_start_x - guide_w - 14.0f * scale;
      const bool guide_inline = (inline_text_w >= 240.0f * scale);
      ImGui::BeginGroup();
      {
        ScopedFont sf(TypeStyle::Subheadline);
        ImGui::SetCursorPosY(row_y + std::max(0.0f, (ctrl_h - ImGui::GetTextLineHeight()) * 0.5f));
        ImGui::PushStyleColor(ImGuiCol_Text, c.text_secondary);
        ImGui::PushTextWrapPos(
            ImGui::GetCursorPosX() +
            (guide_inline ? inline_text_w : std::max(140.0f * scale, card_right - text_start_x)));
        ImGui::TextUnformatted("Drop a .mxl, .musicxml, or .mid file anywhere onto Selfano to "
                               "preview and play it right away.");
        ImGui::PopTextWrapPos();
        ImGui::PopStyleColor();
      }
      ImGui::EndGroup();
      if (guide_inline) {
        ImGui::SameLine(0.0f,
                        std::max(8.0f * scale, card_right - ImGui::GetItemRectMax().x - guide_w));
        ImGui::SetCursorPosY(row_y);
      } else {
        ImGui::Dummy(ImVec2(0.0f, 6.0f * scale));
      }
      if (pill_button(guide_btn_id, guide_tone, IconId::Eye, 26.0f, 0.0f, true)) {
        score_guide_expanded_ = !score_guide_expanded_;
      }

      if (score_guide_expanded_) {
        hairline_separator(10.0f);
        section_kicker("WHERE TO FIND PIANO SCORES (.MXL / .MUSICXML / .MID)");
        ImGui::Dummy(ImVec2(0.0f, 4.0f * scale));
        auto guide_row = [&](const char* heading, const char* body) {
          {
            ScopedFont hf(TypeStyle::Headline);
            ImGui::TextColored(c.text_primary, "%s", heading);
          }
          {
            ScopedFont bf(TypeStyle::Subheadline);
            ImGui::PushStyleColor(ImGuiCol_Text, c.text_secondary);
            ImGui::TextWrapped("%s", body);
            ImGui::PopStyleColor();
          }
          ImGui::Dummy(ImVec2(0.0f, 4.0f * scale));
        };
        guide_row("1. Public-Domain Classical (.mxl / .musicxml)",
                  "OpenScore Piano Corpus & IMSLP host clean public-domain editions of Bach, "
                  "Mozart, Beethoven, Chopin, and Debussy. MusicXML preserves exact voices, "
                  "fingerings, and dynamics.");
        guide_row("2. Anime, Game & Film Arrangements (.mid / .mxl)",
                  "MuseScore community scores export cleanly to .mxl or .mid; BitMidi and "
                  "VGMusic offer thousands of solo piano MIDI arrangements ready to drop in.");
        guide_row(
            "3. Quick Tip for Standard MIDI (.mid)",
            "Two-track solo piano MIDIs preserve LH/RH staves automatically. For single-track "
            "MIDIs, tune the Hand Split Point (G3\xE2\x80\x93G4) and Quantize Grid live in "
            "the import preview before saving.");
      }
    }
    end_card();

    if (!import_error.empty() && !import_modal_open) {
      ImGui::Dummy(ImVec2(0.0f, 8.0f * scale));
      begin_card("##mp_err_card", ImVec2(max_w, 0.0f), 12.0f, 10.0f, true, false);
      {
        ScopedFont sf(TypeStyle::Subheadline);
        ImGui::PushStyleColor(ImGuiCol_Text, c.danger_text);
        ImGui::TextWrapped("Unable to import score: %s", import_error.c_str());
        ImGui::PopStyleColor();
      }
      ImGui::Dummy(ImVec2(0.0f, 6.0f * scale));
      if (pill_button("Dismiss##mp_err_dismiss", ButtonTone::Secondary, IconId::None, 24.0f)) {
        import_error.clear();
      }
      end_card();
    }

    ImGui::Dummy(ImVec2(0.0f, 14.0f * scale));

    if (imported.empty()) {
      begin_card("##mp_empty_card", ImVec2(max_w, 0.0f), 22.0f, 16.0f, true, true);
      {
        ScopedFont tf(TypeStyle::Title);
        ImGui::TextUnformatted("Your personal piano library is ready");
      }
      ImGui::Dummy(ImVec2(0.0f, 4.0f * scale));
      {
        ScopedFont bf(TypeStyle::Body);
        ImGui::PushStyleColor(ImGuiCol_Text, c.text_secondary);
        ImGui::TextWrapped(
            "Import a Chopin waltz, anime arrangement, or method-book piece in .mxl, .musicxml, "
            "or .mid format. Selfano automatically splits hands, slices long scores into "
            "4\xE2\x80\x93"
            "8 bar phrases, detects chords, and opens directly on Phrase 1.");
        ImGui::PopStyleColor();
      }
      ImGui::Dummy(ImVec2(0.0f, 12.0f * scale));
      if (pill_button("Import your first score##mp_empty_cta", ButtonTone::Primary, IconId::Plus,
                      38.0f, 0.0f, true)) {
        actions.request_import_dialog = true;
      }
      end_card();
    } else {
      section_kicker(std::format("LIBRARY  \xC2\xB7  {} {}", imported.size(),
                                 imported.size() == 1U ? "PIECE" : "PIECES")
                         .c_str());
      ImGui::Dummy(ImVec2(0.0f, 6.0f * scale));

      for (const auto* score : imported) {
        const auto prog_it = profile.lesson_progress.find(score->meta.id);
        const core::LessonProgress prog =
            (prog_it != profile.lesson_progress.end()) ? prog_it->second : core::LessonProgress{};
        const auto eff_status = core::effective_mastery_status(prog, today_epoch_day);
        const auto summary = core::summarize_lesson_progress(*score, prog);
        const auto reach = core::analyze_reach_piece(*score);
        const bool is_active = (score->meta.id == active_lesson_id);

        const std::string cid = std::format("##mp_card_{}", score->meta.id);
        begin_card(cid.c_str(), ImVec2(max_w, 0.0f), 16.0f, 14.0f, true, true);

        const float card_row_y = ImGui::GetCursorPosY();
        const float btn_h = 30.0f * scale;
        const float pill_y = card_row_y + std::max(0.0f, (btn_h - status_pill_height()) * 0.5f);
        // Top badges + action buttons
        if (is_active) {
          ImGui::SetCursorPosY(pill_y);
          status_pill("Active on Stand", StatusTone::Accent, IconId::Play);
          ImGui::SameLine(0.0f, 6.0f * scale);
        }
        ImGui::SetCursorPosY(pill_y);
        status_pill(summary.milestone_label,
                    eff_status == core::LessonMasteryStatus::Mastered ? StatusTone::Success
                                                                      : StatusTone::Neutral,
                    IconId::None, true);
        if (reach.is_reach_piece) {
          if (same_line_or_wrap(measure_status_pill("Reach Piece"), 6.0f)) {
            ImGui::SetCursorPosY(pill_y);
          }
          status_pill("Reach Piece", StatusTone::Warning);
        }

        const std::string play_id =
            std::format("{}##mp_play_{}", is_active ? "Resume" : "Play", score->meta.id);
        const std::string rec_id = std::format("Record##mp_rec_{}", score->meta.id);
        const std::string edit_id = std::format("Edit##mp_edit_{}", score->meta.id);
        const float play_w =
            measure_pill_button(play_id.c_str(), ButtonTone::Primary, IconId::Play, 0.0f, true);
        const float rec_w =
            measure_pill_button(rec_id.c_str(), ButtonTone::SoftAccent, IconId::Record, 0.0f, true);
        const float edit_w =
            measure_pill_button(edit_id.c_str(), ButtonTone::Secondary, IconId::Edit, 0.0f, true);
        const float del_w = measure_icon_button(30.0f);
        const float gap_w = 6.0f * scale;
        const float actions_w = play_w + gap_w + rec_w + gap_w + edit_w + gap_w + del_w;
        if (place_right_aligned_or_wrap(actions_w, 12.0f)) {
          ImGui::SetCursorPosY(card_row_y);
        } else {
          ImGui::Dummy(ImVec2(0.0f, 4.0f * scale));
        }
        float act_y = ImGui::GetCursorPosY();
        if (pill_button(play_id.c_str(), ButtonTone::Primary, IconId::Play, 30.0f, 0.0f, true)) {
          actions.open_lesson_id = score->meta.id;
        }
        if (same_line_or_wrap(rec_w, 6.0f)) {
          ImGui::SetCursorPosY(act_y);
        } else {
          act_y = ImGui::GetCursorPosY();
        }
        if (pill_button(rec_id.c_str(), ButtonTone::SoftAccent, IconId::Record, 30.0f, 0.0f,
                        true)) {
          actions.record_lesson_id = score->meta.id;
        }
        if (same_line_or_wrap(edit_w, 6.0f)) {
          ImGui::SetCursorPosY(act_y);
        } else {
          act_y = ImGui::GetCursorPosY();
        }
        if (pill_button(edit_id.c_str(), ButtonTone::Secondary, IconId::Edit, 30.0f, 0.0f, true)) {
          actions.edit_lesson = *score;
        }
        if (same_line_or_wrap(del_w, 6.0f)) {
          ImGui::SetCursorPosY(act_y);
        } else {
          act_y = ImGui::GetCursorPosY();
        }
        const std::string del_id = std::format("##mp_del_{}", score->meta.id);
        if (icon_button(del_id.c_str(), IconId::Trash, "Delete score", false, 30.0f,
                        ButtonTone::Destructive)) {
          pending_delete_id_ = score->meta.id;
        }

        ImGui::Dummy(ImVec2(0.0f, 4.0f * scale));
        {
          ScopedFont hf(TypeStyle::Title2);
          ImGui::TextWrapped("%s", score->meta.title.c_str());
        }
        const std::string meta_line = std::format(
            "{}  \xC2\xB7  {}  \xC2\xB7  {}/{}  \xC2\xB7  {:.0f} BPM  \xC2\xB7  {} {}  \xC2\xB7  "
            "{} {}",
            score->meta.composer_source, core::format_key_name(score->meta.key),
            score->meta.time_signature.numerator, score->meta.time_signature.denominator,
            score->meta.target_bpm, score->measures.size(),
            score->measures.size() == 1U ? "bar" : "bars", reach.phrase_count,
            reach.phrase_count == 1U ? "phrase" : "phrases");
        {
          ScopedFont sf(TypeStyle::Subheadline);
          text_wrapped_colored(c.text_secondary, meta_line);
        }
        if (prog.best_clean_bpm > 0.0) {
          ScopedFont cf(TypeStyle::Caption);
          ImGui::TextColored(c.success_text, "Best clean: %.0f BPM (%.0f%%)", prog.best_clean_bpm,
                             prog.best_accuracy * 100.0);
        }
        if (reach.is_reach_piece && !reach.coach_note.empty()) {
          ImGui::Dummy(ImVec2(0.0f, 4.0f * scale));
          {
            ScopedFont cf(TypeStyle::Caption);
            text_wrapped_colored(c.text_tertiary, reach.coach_note);
          }
          if (!reach.suggested_bridge_lesson_id.empty()) {
            if (const auto* bridge = library.find_lesson(reach.suggested_bridge_lesson_id)) {
              ImGui::Dummy(ImVec2(0.0f, 4.0f * scale));
              const std::string bridge_btn = std::format("Try stepping-stone: {}##mp_br_{}",
                                                         bridge->meta.title, score->meta.id);
              if (pill_button(bridge_btn.c_str(), ButtonTone::SoftAccent, IconId::ChevronRight,
                              24.0f, 0.0f, true)) {
                actions.open_bridge_lesson_id = bridge->meta.id;
              }
            }
          }
        }

        if (pending_delete_id_.has_value() && *pending_delete_id_ == score->meta.id) {
          hairline_separator(6.0f);
          {
            ScopedFont sf(TypeStyle::Subheadline);
            text_wrapped_colored(
                c.danger_text,
                std::format("Delete \"{}\"? This removes the score and its saved progress.",
                            score->meta.title));
          }
          ImGui::Dummy(ImVec2(0.0f, 4.0f * scale));
          const std::string cancel_id = std::format("Cancel##mp_dc_{}", score->meta.id);
          if (pill_button(cancel_id.c_str(), ButtonTone::Secondary, IconId::None, 28.0f, 0.0f,
                          true)) {
            pending_delete_id_.reset();
          }
          const std::string confirm_id = std::format("Delete score##mp_do_{}", score->meta.id);
          (void)same_line_or_wrap(measure_pill_button(confirm_id.c_str(), ButtonTone::Destructive,
                                                      IconId::Trash, 0.0f, true),
                                  8.0f);
          if (pill_button(confirm_id.c_str(), ButtonTone::Destructive, IconId::Trash, 28.0f, 0.0f,
                          true)) {
            actions.delete_lesson_id = score->meta.id;
            pending_delete_id_.reset();
          }
        }

        if (is_active) {
          const ImVec2 win_min = ImGui::GetWindowPos();
          const ImVec2 win_size = ImGui::GetWindowSize();
          ImGui::GetWindowDrawList()->AddRect(
              ImVec2(win_min.x + 1.0f, win_min.y + 1.0f),
              ImVec2(win_min.x + win_size.x - 1.0f, win_min.y + win_size.y - 1.0f),
              with_alpha(c.accent, 0.45f), 14.0f * scale, 0, 1.5f * scale);
        }

        end_card();
        ImGui::Dummy(ImVec2(0.0f, 10.0f * scale));
      }
    }

    ImGui::PopItemWidth();
    ImGui::EndGroup();
  }
  if (!embedded_in_studio) {
    ImGui::EndChild();
  }
  return actions;
}

} // namespace selfano::ui
