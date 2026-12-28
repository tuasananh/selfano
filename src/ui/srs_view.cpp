#include "ui/srs_view.hpp"

#include "core/lesson_library.hpp"
#include "core/srs_deck.hpp"

#include "ui/design_system.hpp"
#include "ui/icons.hpp"
#include "ui/widgets.hpp"

#include "imgui.h"

#include <algorithm>
#include <cstdint>
#include <format>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace selfano::ui {

namespace {

[[nodiscard]] std::string resolve_linked_lesson_id(const core::SrsCard& card,
                                                   const core::LessonLibrary* lib) {
  std::string cand = card.lesson_id;
  if (cand.empty() && card.id.starts_with("srs_lesson_")) {
    cand = card.id.substr(std::string_view{"srs_lesson_"}.size());
  }
  if (cand.empty()) {
    return {};
  }
  if (lib != nullptr && lib->find_lesson(cand) == nullptr) {
    return {};
  }
  return cand;
}

} // namespace

SrsView::SrsView() {
  (void)deck_.add_card(core::SrsCard{
      .id = "srs_gos_intro",
      .piece_name = "Gate of Steiner",
      .section_name = "Intro",
      .chord_roadmap_hint = "Dm \xE2\x86\x92 Bb \xE2\x86\x92 F \xE2\x86\x92 C",
      .interval_days = 0,
      .ease_factor = core::kDefaultEaseFactor,
      .repetitions = 0,
      .due_epoch_day = 0,
  });
  (void)deck_.add_card(core::SrsCard{
      .id = "srs_jane_doe_chorus",
      .piece_name = "Jane Doe",
      .section_name = "Chorus",
      .chord_roadmap_hint = "Am \xE2\x86\x92 F \xE2\x86\x92 C \xE2\x86\x92 G",
      .interval_days = 0,
      .ease_factor = core::kDefaultEaseFactor,
      .repetitions = 0,
      .due_epoch_day = 0,
  });
}

void SrsView::clear_form() {
  editing_card_id_.clear();
  piece_buf_[0] = '\0';
  section_buf_[0] = '\0';
  hint_buf_[0] = '\0';
}

std::optional<std::string> SrsView::rate_active_card(core::SrsRating rating,
                                                     std::int64_t today_epoch_day) {
  const auto due = deck_.due_cards(today_epoch_day);
  if (due.empty()) {
    return std::nullopt;
  }
  const auto& card = due.front();
  const int next_d = core::preview_next_interval_days(card, rating, today_epoch_day);
  (void)deck_.review_card_by_id(card.id, rating, today_epoch_day);
  peek_chord_hint_ = false;

  const char* rating_name = "Good";
  if (rating == core::SrsRating::Again) {
    rating_name = "Again";
  } else if (rating == core::SrsRating::Hard) {
    rating_name = "Hard";
  }
  status_banner_ = std::format("Rated '{}' {} \xC2\xB7 scheduled in {}d", card.section_name,
                               rating_name, next_d);
  return std::format("Rated {} ({}d)", rating_name, next_d);
}

SrsViewActions SrsView::draw(std::int64_t today_epoch_day,
                             const core::LessonLibrary* lesson_library) {
  SrsViewActions actions{};
  const auto& c = colors();
  const float scale = ImGui::GetStyle().FontScaleDpi;
  const auto due = deck_.due_cards(today_epoch_day);

  // Single Slim Stage Header
  const float hdr_y = ImGui::GetCursorPosY();
  const float ctrl_h = 32.0f * scale;
  const float pill_h = status_pill_height();
  const float pill_y = hdr_y + std::max(0.0f, (ctrl_h - pill_h) * 0.5f);
  {
    ScopedFont tf(TypeStyle::Title);
    ImGui::SetCursorPosY(hdr_y + std::max(0.0f, (ctrl_h - ImGui::GetTextLineHeight()) * 0.5f));
    ImGui::TextUnformatted("Memory Review");
  }
  const std::string due_lbl = std::format("Due Today: {}", due.size());
  if (same_line_or_wrap(measure_status_pill(due_lbl), 12.0f)) {
    ImGui::SetCursorPosY(pill_y);
  }
  status_pill(due_lbl, due.empty() ? StatusTone::Success : StatusTone::Warning);
  const std::string rev_lbl = std::format("Reviewed: {}", deck_.session_reviews());
  if (same_line_or_wrap(measure_status_pill(rev_lbl), 8.0f)) {
    ImGui::SetCursorPosY(pill_y);
  }
  status_pill(rev_lbl, StatusTone::Neutral);

  const float add_w = measure_pill_button("Add Section##srs_add_btn", ButtonTone::Primary,
                                          IconId::Plus, 0.0f, true);
  if (place_right_aligned_or_wrap(add_w, 12.0f)) {
    ImGui::SetCursorPosY(hdr_y);
  }
  if (pill_button("Add Section##srs_add_btn", ButtonTone::Primary, IconId::Plus, 32.0f, 0.0f,
                  true)) {
    clear_form();
    ImGui::OpenPopup("##srs_editor_popup");
  }

  ImGui::Dummy(ImVec2(0.0f, 8.0f * scale));

  // Hero Active Review Card
  bool open_editor_now = false;
  if (deck_.cards().empty()) {
    begin_card("##srs_empty_card", ImVec2(0.0f, 0.0f), 26.0f, 16.0f, true, true);
    status_pill("Memory Review", StatusTone::Accent, IconId::Sparkles);
    ImGui::Spacing();
    {
      ScopedFont tf(TypeStyle::Title);
      ImGui::TextWrapped("Build your repertoire memory deck");
    }
    {
      ScopedFont sub(TypeStyle::Body);
      text_wrapped_colored(
          c.text_secondary,
          "Mastered lessons appear here automatically, or add any piece section to keep it fresh.");
    }
    ImGui::Dummy(ImVec2(0.0f, 8.0f * scale));
    if (pill_button("Add Piece Section##srs_empty_add", ButtonTone::Primary, IconId::Plus, 34.0f,
                    0.0f, true)) {
      clear_form();
      open_editor_now = true;
    }
    end_card();
  } else if (due.empty()) {
    begin_card("##srs_done_card", ImVec2(0.0f, 0.0f), 26.0f, 16.0f, true, true);
    status_pill("All Caught Up", StatusTone::Success, IconId::Check);
    ImGui::Spacing();
    {
      ScopedFont tf(TypeStyle::Title);
      ImGui::TextWrapped("Every due repertoire section is reviewed for today");
    }
    {
      ScopedFont sub(TypeStyle::Body);
      text_wrapped_colored(
          c.text_secondary,
          "Add another section above or click 'Review' on any piece below to practice early.");
    }
    end_card();
  } else {
    const auto& card = due.front();
    begin_card("##srs_active_card", ImVec2(0.0f, 0.0f), 24.0f, 16.0f, true, true);
    section_kicker("PLAY FROM MEMORY");
    ImGui::Spacing();
    {
      ScopedFont lt(TypeStyle::LargeTitle);
      ImGui::TextWrapped("%s  \xC2\xB7  %s", card.piece_name.c_str(), card.section_name.c_str());
    }
    {
      ScopedFont sub(TypeStyle::Body);
      text_wrapped_colored(c.text_secondary,
                           "Perform this section cleanly without looking at sheet music.");
    }
    ImGui::Spacing();
    {
      ScopedFont cap(TypeStyle::Subheadline);
      const std::string stats_lbl =
          card.repetitions == 0
              ? std::string("First recall check")
              : std::format("{} clean {}  \xC2\xB7  Next check in {} {}", card.repetitions,
                            card.repetitions == 1 ? "recall" : "recalls",
                            std::max(1, card.interval_days),
                            card.interval_days == 1 ? "day" : "days");
      ImGui::TextColored(c.text_tertiary, "%s", stats_lbl.c_str());
    }

    if (!card.chord_roadmap_hint.empty()) {
      ImGui::Spacing();
      if (pill_button(peek_chord_hint_ ? "Hide Chord Map##srs_peek" : "Reveal Chord Map##srs_peek",
                      ButtonTone::Ghost, IconId::Eye, 28.0f, 0.0f, true, "B7")) {
        peek_chord_hint_ = !peek_chord_hint_;
      }
      if (peek_chord_hint_) {
        const std::string pretty_hint = prettify_arrows(card.chord_roadmap_hint);
        (void)same_line_or_wrap(measure_status_pill(pretty_hint), 10.0f);
        status_pill(pretty_hint, StatusTone::Warning);
      }
    }

    if (const std::string linked_id = resolve_linked_lesson_id(card, lesson_library);
        !linked_id.empty()) {
      ImGui::Spacing();
      if (pill_button("Recall from Memory (MIDI)##srs_midi_recall", ButtonTone::Primary,
                      IconId::Play, 34.0f, 0.0f, true)) {
        actions.launch_memory_lesson_id = linked_id;
        actions.launch_memory_card_id = card.id;
      }
    }

    hairline_separator(12.0f);

    const int again_d =
        core::preview_next_interval_days(card, core::SrsRating::Again, today_epoch_day);
    const int hard_d =
        core::preview_next_interval_days(card, core::SrsRating::Hard, today_epoch_day);
    const int good_d =
        core::preview_next_interval_days(card, core::SrsRating::Good, today_epoch_day);

    const std::string again_lbl = std::format("Again  ({}d)##srs_again", again_d);
    const std::string hard_lbl = std::format("Hard  ({}d)##srs_hard", hard_d);
    const std::string good_lbl = std::format("Good  ({}d)##srs_good", good_d);

    const float rate_min_w = 128.0f;
    const float good_min_w = 140.0f;
    const float hard_w = measure_pill_button(hard_lbl.c_str(), ButtonTone::Warning, IconId::None,
                                             rate_min_w, true, "G#7");
    const float good_w = measure_pill_button(good_lbl.c_str(), ButtonTone::Success, IconId::Check,
                                             good_min_w, true, "A#7");

    if (pill_button(again_lbl.c_str(), ButtonTone::Destructive, IconId::None, 38.0f, rate_min_w,
                    true, "F#7")) {
      (void)deck_.review_card_by_id(card.id, core::SrsRating::Again, today_epoch_day);
      peek_chord_hint_ = false;
      status_banner_ =
          std::format("Rated '{}' Again \xC2\xB7 scheduled in {}d", card.section_name, again_d);
    }
    (void)same_line_or_wrap(hard_w, 10.0f);
    if (pill_button(hard_lbl.c_str(), ButtonTone::Warning, IconId::None, 38.0f, rate_min_w, true,
                    "G#7")) {
      (void)deck_.review_card_by_id(card.id, core::SrsRating::Hard, today_epoch_day);
      peek_chord_hint_ = false;
      status_banner_ =
          std::format("Rated '{}' Hard \xC2\xB7 scheduled in {}d", card.section_name, hard_d);
    }
    (void)same_line_or_wrap(good_w, 10.0f);
    if (pill_button(good_lbl.c_str(), ButtonTone::Success, IconId::Check, 38.0f, good_min_w, true,
                    "A#7")) {
      (void)deck_.review_card_by_id(card.id, core::SrsRating::Good, today_epoch_day);
      peek_chord_hint_ = false;
      status_banner_ =
          std::format("Rated '{}' Good \xC2\xB7 scheduled in {}d", card.section_name, good_d);
    }
    end_card();
  }

  ImGui::Dummy(ImVec2(0.0f, 12.0f * scale));

  // Deck Library Card (borderless Apple list)
  begin_card("##srs_deck_card", ImVec2(0.0f, 0.0f), 16.0f, 14.0f, true, true);
  section_kicker("DECK LIBRARY");
  {
    ScopedFont cap(TypeStyle::Caption);
    const std::string sep_status = std::format("\xC2\xB7  {}", status_banner_);
    const float sw = ImGui::CalcTextSize(sep_status.c_str()).x;
    if (same_line_or_wrap(sw, 8.0f)) {
      ImGui::TextColored(c.text_secondary, "%s", sep_status.c_str());
    } else {
      text_wrapped_colored(c.text_secondary, status_banner_);
    }
  }
  ImGui::Spacing();

  std::vector<core::SrsCard> snapshot(deck_.cards().begin(), deck_.cards().end());
  bool any_linked = false;
  for (const auto& card : snapshot) {
    if (!resolve_linked_lesson_id(card, lesson_library).empty()) {
      any_linked = true;
      break;
    }
  }
  const float midi_btn_w =
      measure_pill_button("MIDI##row_midi", ButtonTone::Primary, IconId::Play, 0.0f, true);
  const float rev_btn_w =
      measure_pill_button("Review##row_due", ButtonTone::SoftAccent, IconId::None, 0.0f, true);
  const float ico_btn_w = measure_icon_button(26.0f);
  const float table_avail_w = ImGui::GetContentRegionAvail().x;
  const bool show_interval_col = (table_avail_w >= 760.0f * scale);
  const int col_count = show_interval_col ? 5 : 4;
  const float del_confirm_w =
      measure_pill_button("Cancel##row_dc", ButtonTone::Secondary, IconId::None, 0.0f, true) +
      4.0f * scale +
      measure_pill_button("Delete##row_dy", ButtonTone::Destructive, IconId::None, 0.0f, true);
  const float base_actions_w = (any_linked ? (midi_btn_w + 6.0f * scale) : 0.0f) + rev_btn_w +
                               6.0f * scale + ico_btn_w + 4.0f * scale + ico_btn_w + 8.0f * scale;
  const float actions_col_w = pending_delete_card_id_.empty()
                                  ? base_actions_w
                                  : std::max(base_actions_w, del_confirm_w + 8.0f * scale);

  const auto table_flags =
      static_cast<ImGuiTableFlags>(static_cast<unsigned>(ImGuiTableFlags_SizingStretchProp) |
                                   static_cast<unsigned>(ImGuiTableFlags_RowBg) |
                                   static_cast<unsigned>(ImGuiTableFlags_ScrollX));
  if (ImGui::BeginTable("##srs_deck_table_apple", col_count, table_flags, ImVec2(0.0f, 0.0f))) {
    ImGui::TableSetupColumn("Piece & Section", ImGuiTableColumnFlags_WidthStretch, 2.0f);
    ImGui::TableSetupColumn("Chord Map", ImGuiTableColumnFlags_WidthStretch, 1.5f);
    if (show_interval_col) {
      ImGui::TableSetupColumn("Interval", ImGuiTableColumnFlags_WidthFixed, 86.0f * scale);
    }
    ImGui::TableSetupColumn("Status", ImGuiTableColumnFlags_WidthFixed, 96.0f * scale);
    ImGui::TableSetupColumn("Actions", ImGuiTableColumnFlags_WidthFixed, actions_col_w);
    {
      ScopedFont cap(TypeStyle::Caption);
      ImGui::PushStyleColor(ImGuiCol_Text, c.text_tertiary);
      ImGui::TableHeadersRow();
      ImGui::PopStyleColor();
    }

    for (const auto& card : snapshot) {
      constexpr float kRowH = 36.0f;
      const float row_h = kRowH * scale;
      const float cell_pad_y = ImGui::GetStyle().CellPadding.y;
      const float inner_h = std::max(26.0f * scale, row_h - cell_pad_y * 2.0f);
      const float pill_off_y = std::max(0.0f, (inner_h - status_pill_height()) * 0.5f);
      const float btn_off_y = std::max(0.0f, (inner_h - 26.0f * scale) * 0.5f);
      ImGui::TableNextRow(0, row_h);
      ImGui::PushID(card.id.c_str());

      ImGui::TableSetColumnIndex(0);
      {
        ScopedFont hf(TypeStyle::Headline);
        ImGui::SetCursorPosY(ImGui::GetCursorPosY() +
                             std::max(0.0f, (inner_h - ImGui::GetTextLineHeight()) * 0.5f));
        const std::string full_name =
            std::format("{} \xC2\xB7 {}", card.piece_name, card.section_name);
        const float col_avail = ImGui::GetContentRegionAvail().x;
        std::string disp = full_name;
        if (ImGui::CalcTextSize(disp.c_str()).x > col_avail && disp.size() > 8U) {
          while (disp.size() > 5U &&
                 ImGui::CalcTextSize((disp + "\xE2\x80\xA6").c_str()).x > col_avail) {
            disp.pop_back();
          }
          disp += "\xE2\x80\xA6";
        }
        ImGui::TextUnformatted(disp.c_str());
        if (disp != full_name && ImGui::IsItemHovered()) {
          ImGui::SetTooltip("%s", full_name.c_str());
        }
      }

      ImGui::TableSetColumnIndex(1);
      ImGui::SetCursorPosY(ImGui::GetCursorPosY() +
                           std::max(0.0f, (inner_h - ImGui::GetTextLineHeight()) * 0.5f));
      {
        const std::string roadmap_disp = card.chord_roadmap_hint.empty()
                                             ? std::string("\xE2\x80\x94")
                                             : prettify_arrows(card.chord_roadmap_hint);
        const float col_avail = ImGui::GetContentRegionAvail().x;
        std::string disp = roadmap_disp;
        if (ImGui::CalcTextSize(disp.c_str()).x > col_avail && disp.size() > 8U) {
          while (disp.size() > 5U &&
                 ImGui::CalcTextSize((disp + "\xE2\x80\xA6").c_str()).x > col_avail) {
            disp.pop_back();
          }
          disp += "\xE2\x80\xA6";
        }
        ImGui::TextColored(c.text_secondary, "%s", disp.c_str());
        if (disp != roadmap_disp && ImGui::IsItemHovered()) {
          ImGui::SetTooltip("%s", roadmap_disp.c_str());
        }
      }

      int col_i = 2;
      if (show_interval_col) {
        ImGui::TableSetColumnIndex(col_i++);
        ImGui::SetCursorPosY(ImGui::GetCursorPosY() +
                             std::max(0.0f, (inner_h - ImGui::GetTextLineHeight()) * 0.5f));
        ImGui::TextColored(c.text_secondary, "%dd", std::max(1, card.interval_days));
      }

      ImGui::TableSetColumnIndex(col_i++);
      ImGui::SetCursorPosY(ImGui::GetCursorPosY() + pill_off_y);
      if (card.due_epoch_day <= today_epoch_day) {
        status_pill("Due Today", StatusTone::Warning);
      } else {
        const std::int64_t delta = card.due_epoch_day - today_epoch_day;
        status_pill(std::format("In {}d", delta), StatusTone::Neutral);
      }

      ImGui::TableSetColumnIndex(col_i);
      ImGui::SetCursorPosY(ImGui::GetCursorPosY() + btn_off_y);
      if (pending_delete_card_id_ == card.id) {
        if (pill_button("Cancel##row_dc", ButtonTone::Secondary, IconId::None, 26.0f, 0.0f, true)) {
          pending_delete_card_id_.clear();
        }
        ImGui::SameLine(0.0f, 4.0f * scale);
        if (pill_button("Delete##row_dy", ButtonTone::Destructive, IconId::Trash, 26.0f, 0.0f,
                        true)) {
          if (editing_card_id_ == card.id) {
            clear_form();
          }
          const std::string del_name = card.section_name;
          (void)deck_.remove_card(card.id);
          pending_delete_card_id_.clear();
          status_banner_ = std::format("Removed '{}' from Memory Review", del_name);
        }
      } else {
        if (const std::string row_linked = resolve_linked_lesson_id(card, lesson_library);
            !row_linked.empty()) {
          if (pill_button("MIDI##row_midi", ButtonTone::Primary, IconId::Play, 26.0f, 0.0f, true)) {
            actions.launch_memory_lesson_id = row_linked;
            actions.launch_memory_card_id = card.id;
          }
          ImGui::SameLine(0.0f, 6.0f * scale);
        }
        if (pill_button("Review##row_due", ButtonTone::SoftAccent, IconId::None, 26.0f, 0.0f,
                        true)) {
          core::SrsCard copy = card;
          copy.due_epoch_day = today_epoch_day;
          (void)deck_.update_card(copy);
          status_banner_ = std::format("Queued '{} \xC2\xB7 {}' for review above", card.piece_name,
                                       card.section_name);
        }
        ImGui::SameLine(0.0f, 6.0f * scale);
        if (icon_button("##row_edit", IconId::Edit, "Edit Section", false, 26.0f)) {
          editing_card_id_ = card.id;
          copy_to_buf(piece_buf_, card.piece_name);
          copy_to_buf(section_buf_, card.section_name);
          copy_to_buf(hint_buf_, card.chord_roadmap_hint);
          open_editor_now = true;
        }
        ImGui::SameLine(0.0f, 4.0f * scale);
        if (icon_button("##row_del", IconId::Trash, "Delete Card", false, 26.0f,
                        ButtonTone::DestructiveGhost)) {
          pending_delete_card_id_ = card.id;
        }
      }

      ImGui::PopID();
    }
    ImGui::EndTable();
  }
  end_card();

  if (open_editor_now) {
    ImGui::OpenPopup("##srs_editor_popup");
  }

  // Add / Edit Section Popover Sheet
  if (ImGui::BeginPopup("##srs_editor_popup")) {
    const float pop_w = 320.0f * scale;
    section_kicker(editing_card_id_.empty() ? "ADD REPERTOIRE SECTION" : "EDIT SECTION");
    ImGui::Spacing();

    {
      ScopedFont sub(TypeStyle::Subheadline);
      ImGui::TextColored(c.text_secondary, "Piece Name");
    }
    ImGui::SetNextItemWidth(pop_w);
    ImGui::InputText("##srs_piece_in", piece_buf_.data(), piece_buf_.size());

    ImGui::Spacing();
    {
      ScopedFont sub(TypeStyle::Subheadline);
      ImGui::TextColored(c.text_secondary, "Section Name");
    }
    ImGui::SetNextItemWidth(pop_w);
    ImGui::InputText("##srs_sec_in", section_buf_.data(), section_buf_.size());

    ImGui::Spacing();
    {
      ScopedFont sub(TypeStyle::Subheadline);
      ImGui::TextColored(c.text_secondary, "Chord Roadmap Hint (optional)");
    }
    ImGui::SetNextItemWidth(pop_w);
    ImGui::InputText("##srs_hint_in", hint_buf_.data(), hint_buf_.size());

    ImGui::Dummy(ImVec2(0.0f, 8.0f * scale));
    const std::string_view piece_sv{piece_buf_.data()};
    const std::string_view sec_sv{section_buf_.data()};
    const bool can_save = !piece_sv.empty() && !sec_sv.empty();

    ImGui::BeginDisabled(!can_save);
    if (pill_button(editing_card_id_.empty() ? "Add Section##srs_save" : "Save Changes##srs_save",
                    ButtonTone::Primary, IconId::Check, 34.0f, 130.0f, true)) {
      if (editing_card_id_.empty()) {
        (void)deck_.add_card(core::SrsCard{
            .id = {},
            .piece_name = std::string(piece_sv),
            .section_name = std::string(sec_sv),
            .chord_roadmap_hint = std::string(hint_buf_.data()),
            .interval_days = 0,
            .ease_factor = core::kDefaultEaseFactor,
            .repetitions = 0,
            .due_epoch_day = today_epoch_day,
        });
        status_banner_ = std::format("Added '{} \xC2\xB7 {}' (due today)", piece_sv, sec_sv);
      } else if (const auto* existing = deck_.find_card(editing_card_id_); existing != nullptr) {
        core::SrsCard updated = *existing;
        updated.piece_name = std::string(piece_sv);
        updated.section_name = std::string(sec_sv);
        updated.chord_roadmap_hint = std::string(hint_buf_.data());
        (void)deck_.update_card(updated);
        status_banner_ = std::format("Updated '{} \xC2\xB7 {}'", piece_sv, sec_sv);
      }
      clear_form();
      ImGui::CloseCurrentPopup();
    }
    ImGui::EndDisabled();
    ImGui::SameLine(0.0f, 8.0f * scale);
    if (pill_button("Cancel##srs_cancel", ButtonTone::Ghost, IconId::None, 34.0f)) {
      clear_form();
      ImGui::CloseCurrentPopup();
    }
    ImGui::EndPopup();
  }
  return actions;
}

} // namespace selfano::ui
