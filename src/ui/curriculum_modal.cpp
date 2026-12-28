#include "ui/curriculum_modal.hpp"

#include "core/key_signature.hpp"
#include "core/lesson_engine.hpp"
#include "core/lesson_library.hpp"
#include "core/lesson_score.hpp"
#include "core/profile_store.hpp"
#include "core/theory_glossary.hpp"

#include "ui/design_system.hpp"
#include "ui/icons.hpp"
#include "ui/widgets.hpp"

#include "imgui.h"

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <format>
#include <string>
#include <string_view>

namespace selfano::ui {

namespace {

[[nodiscard]] const char* mastery_status_label(core::LessonMasteryStatus st) noexcept {
  switch (st) {
  case core::LessonMasteryStatus::New:
    return "New";
  case core::LessonMasteryStatus::Learning:
    return "In Progress";
  case core::LessonMasteryStatus::Mastered:
    return "Mastered";
  case core::LessonMasteryStatus::NeedsReview:
    return "Needs Refresh";
  }
  return "New";
}

[[nodiscard]] StatusTone mastery_status_tone(core::LessonMasteryStatus st) noexcept {
  switch (st) {
  case core::LessonMasteryStatus::New:
    return StatusTone::Neutral;
  case core::LessonMasteryStatus::Learning:
    return StatusTone::Accent;
  case core::LessonMasteryStatus::Mastered:
    return StatusTone::Success;
  case core::LessonMasteryStatus::NeedsReview:
    return StatusTone::Warning;
  }
  return StatusTone::Neutral;
}

} // namespace

CurriculumModalActions CurriculumModal::draw(const core::LessonLibrary& library,
                                             const core::UserProfile& profile,
                                             std::string_view active_lesson_id,
                                             std::int64_t today_epoch_day,
                                             std::string& import_error, bool import_modal_open) {
  CurriculumModalActions actions{};
  if (!begin_modal_sheet("##curr_dim_bg", "##curriculum_browser_modal", open_, 840.0f, 620.0f)) {
    return actions;
  }

  const auto& c = colors();
  const float scale = ImGui::GetStyle().FontScaleDpi;

  const core::TierChapterGuide* active_guide =
      active_guide_tier_.has_value() ? library.find_tier_guide(*active_guide_tier_) : nullptr;

  if (active_guide != nullptr) {
    const float hdr_y = ImGui::GetCursorPosY();
    const float pill_h = status_pill_height();
    const float btn_h = 30.0f * scale;
    if (pill_button("Back to Tiers##cg_back", ButtonTone::Secondary, IconId::ChevronLeft, 30.0f,
                    0.0f, true)) {
      active_guide_tier_.reset();
    }
    ImGui::SameLine(0.0f, 12.0f * scale);
    const float done_w =
        measure_pill_button("Done##cg_done", ButtonTone::Primary, IconId::Check, 76.0f, true);
    const float read_w = measure_status_pill(active_guide->reading_time, IconId::None, true);
    const float max_title_w = std::max(140.0f * scale, content_right_x() - ImGui::GetCursorPosX() -
                                                           done_w - read_w - 32.0f * scale);
    {
      ScopedFont tf(TypeStyle::Title);
      std::string disp_title = active_guide->title;
      if (ImGui::CalcTextSize(disp_title.c_str()).x > max_title_w && disp_title.size() > 10U) {
        while (disp_title.size() > 8U &&
               ImGui::CalcTextSize((disp_title + "\xE2\x80\xA6").c_str()).x > max_title_w) {
          disp_title.pop_back();
        }
        disp_title += "\xE2\x80\xA6";
      }
      const float ty = row_center_y(hdr_y, btn_h, ImGui::GetTextLineHeight());
      ImGui::SetCursorPosY(ty);
      ImGui::TextUnformatted(disp_title.c_str());
      if (disp_title != active_guide->title && ImGui::IsItemHovered()) {
        ImGui::SetTooltip("%s", active_guide->title.c_str());
      }
    }
    if (same_line_or_wrap(read_w, 10.0f)) {
      ImGui::SetCursorPosY(row_center_y(hdr_y, btn_h, pill_h));
    }
    status_pill(active_guide->reading_time, StatusTone::Accent, IconId::None, true);

    if (place_right_aligned_or_wrap(done_w, 12.0f)) {
      ImGui::SetCursorPosY(hdr_y);
    }
    if (pill_button("Done##cg_done", ButtonTone::Primary, IconId::Check, 30.0f, 76.0f, true)) {
      open_ = false;
      active_guide_tier_.reset();
    }

    hairline_separator(10.0f);

    if (ImGui::BeginChild("##cg_scroll", ImVec2(0.0f, 0.0f))) {
      {
        ScopedFont sf(TypeStyle::Subheadline);
        text_wrapped_colored(c.text_secondary, active_guide->subtitle);
      }
      ImGui::Dummy(ImVec2(0.0f, 8.0f * scale));

      for (std::size_t si = 0; si < active_guide->sections.size(); ++si) {
        const auto& sec = active_guide->sections[si];
        const std::string cid = std::format("##cg_sec_{}", si);
        begin_card(cid.c_str(), ImVec2(0.0f, 0.0f), 14.0f, 12.0f, true, true);
        {
          ScopedFont hf(TypeStyle::Headline);
          ImGui::TextWrapped("%s", sec.heading.c_str());
        }
        ImGui::Dummy(ImVec2(0.0f, 3.0f * scale));
        {
          ScopedFont bf(TypeStyle::Body);
          ImGui::TextWrapped("%s", sec.body.c_str());
        }
        end_card();
        ImGui::Dummy(ImVec2(0.0f, 8.0f * scale));
      }

      if (!active_guide->audio_examples.empty()) {
        begin_card("##cg_audio_card", ImVec2(0.0f, 0.0f), 14.0f, 12.0f, true, true);
        section_kicker("HEAR & COMPARE EXAMPLES");
        ImGui::Dummy(ImVec2(0.0f, 4.0f * scale));
        const core::KeySignature preview_key = [&]() {
          switch (active_guide->tier) {
          case 5U:
            return core::KeySignature{.fifths = 1, .mode = core::Mode::Minor};
          case 6U:
          case 10U:
            return core::KeySignature{.fifths = -2, .mode = core::Mode::Minor};
          case 7U:
            return core::KeySignature{.fifths = -1, .mode = core::Mode::Minor};
          case 8U:
            return core::KeySignature{.fifths = -3, .mode = core::Mode::Major};
          case 9U:
            return core::KeySignature{.fifths = -4, .mode = core::Mode::Major};
          default:
            return core::KeySignature{.fifths = 0, .mode = core::Mode::Major};
          }
        }();
        for (std::size_t ei = 0; ei < active_guide->audio_examples.size(); ++ei) {
          const auto& ex = active_guide->audio_examples[ei];
          const std::string btn_id = std::format("Listen##cg_ex_{}", ei);
          if (pill_button(btn_id.c_str(), ButtonTone::SoftAccent, IconId::VolumeOn, 28.0f, 86.0f,
                          true)) {
            actions.preview_playback_notes =
                core::build_chord_sequence_preview(ex.chords, preview_key, 780.0);
          }
          ImGui::SameLine(0.0f, 12.0f * scale);
          auto pretty_arrows = [](std::string s) {
            std::size_t pos = 0U;
            while ((pos = s.find("->", pos)) != std::string::npos) {
              s.replace(pos, 2U, "\xE2\x86\x92");
              pos += 3U;
            }
            return s;
          };
          ImGui::BeginGroup();
          {
            ScopedFont hf(TypeStyle::Headline);
            const std::string lbl = pretty_arrows(ex.label);
            ImGui::TextWrapped("%s", lbl.c_str());
          }
          if (!ex.caption.empty()) {
            ScopedFont sf(TypeStyle::Subheadline);
            text_wrapped_colored(c.text_secondary, pretty_arrows(ex.caption));
          }
          ImGui::EndGroup();
          if (ei + 1U < active_guide->audio_examples.size()) {
            ImGui::Dummy(ImVec2(0.0f, 6.0f * scale));
          }
        }
        end_card();
      }
      ImGui::Dummy(ImVec2(0.0f, 12.0f * scale));
    }
    ImGui::EndChild();

    end_modal_sheet(open_);
    if (!open_) {
      active_guide_tier_.reset();
    }
    return actions;
  }

  const float top_y = ImGui::GetCursorPosY();
  const float top_ctrl_h = 30.0f * scale;
  const float pill_h = status_pill_height();
  {
    ScopedFont tf(TypeStyle::Title);
    const float ty = top_y + std::max(0.0f, (top_ctrl_h - ImGui::GetTextLineHeight()) * 0.5f);
    ImGui::SetCursorPosY(ty);
    ImGui::TextUnformatted("Classical Curriculum");
  }
  static constexpr std::array<std::string_view, 2> kTabs{"Curriculum", "My Pieces"};
  const float seg_w = measure_segmented_control(kTabs, 214.0f);
  if (same_line_or_wrap(seg_w, 14.0f)) {
    ImGui::SetCursorPosY(top_y);
  }
  if (segmented_control("##curr_tab_seg", &tab_, kTabs, 214.0f, 30.0f)) {
    pending_delete_lesson_id_.reset();
  }

  const auto built_in_all = library.built_in_lessons();
  std::size_t built_in_mastered = 0U;
  for (const auto* l : built_in_all) {
    if (const auto it = profile.lesson_progress.find(l->meta.id);
        it != profile.lesson_progress.end() &&
        it->second.status == core::LessonMasteryStatus::Mastered) {
      ++built_in_mastered;
    }
  }
  if (!built_in_all.empty()) {
    const std::string mast_lbl =
        std::format("{} / {} Mastered", built_in_mastered, built_in_all.size());
    if (same_line_or_wrap(measure_status_pill(mast_lbl, IconId::Check), 10.0f)) {
      ImGui::SetCursorPosY(top_y + std::max(0.0f, (top_ctrl_h - pill_h) * 0.5f));
    }
    status_pill(mast_lbl, built_in_mastered > 0U ? StatusTone::Success : StatusTone::Neutral,
                IconId::Check);
  }

  const float done_w =
      measure_pill_button("Done##curr_done", ButtonTone::Primary, IconId::Check, 76.0f, true);
  if (place_right_aligned_or_wrap(done_w, 12.0f)) {
    ImGui::SetCursorPosY(top_y);
  }
  if (pill_button("Done##curr_done", ButtonTone::Primary, IconId::Check, 30.0f, 76.0f, true)) {
    open_ = false;
  }

  if (tab_ == 0) {
    if (scroll_to_active_frames_ > 0 && tier_filter_ != 0) {
      const auto* active_sc = library.find_lesson(active_lesson_id);
      if (active_sc != nullptr && !active_sc->meta.is_imported &&
          active_sc->meta.tier != static_cast<std::uint8_t>(tier_filter_)) {
        tier_filter_ = 0;
      }
    }
    ImGui::Dummy(ImVec2(0.0f, 6.0f * scale));
    auto draw_filter_pill = [&](std::string_view label, int target_tier, float min_w, bool first) {
      const bool selected = (tier_filter_ == target_tier);
      const std::string btn_id = std::format("{}##curr_tf_{}", label, target_tier);
      const ButtonTone tone = selected ? ButtonTone::Primary : ButtonTone::Secondary;
      if (!first) {
        (void)same_line_or_wrap(
            measure_pill_button(btn_id.c_str(), tone, IconId::None, min_w, true), 6.0f);
      }
      if (pill_button(btn_id.c_str(), tone, IconId::None, 26.0f, min_w, true)) {
        tier_filter_ = target_tier;
      }
    };
    draw_filter_pill("All", 0, 44.0f, true);
    for (const auto& t : library.tiers()) {
      const std::string lbl = std::format("T{}", t.tier);
      const float min_w = (t.tier >= 10U) ? 46.0f : 40.0f;
      draw_filter_pill(lbl, static_cast<int>(t.tier), min_w, false);
    }
  }

  hairline_separator(8.0f);

  ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(2.0f * scale, 2.0f * scale));
  if (ImGui::BeginChild("##curr_scroll", ImVec2(0.0f, 0.0f),
                        ImGuiChildFlags_AlwaysUseWindowPadding)) {
    const float scroll_right_pad = 10.0f * scale;
    auto draw_lesson_row = [&](const core::LessonScore* lesson) {
      const auto prog_it = profile.lesson_progress.find(lesson->meta.id);
      const core::LessonProgress prog =
          (prog_it != profile.lesson_progress.end()) ? prog_it->second : core::LessonProgress{};
      const auto eff_st = core::effective_mastery_status(prog, today_epoch_day);
      const bool is_active = (lesson->meta.id == active_lesson_id);

      const float card_w =
          std::max(200.0f * scale, ImGui::GetContentRegionAvail().x - scroll_right_pad);
      const std::string cid = std::format("##curr_row_{}", lesson->meta.id);
      begin_card(cid.c_str(), ImVec2(card_w, 0.0f), 14.0f, 12.0f, true, !is_active ? false : true,
                 is_active);

      const float row_y = ImGui::GetCursorPosY();
      const float btn_h = 28.0f * scale;
      const std::string btn_id =
          std::format("{}##open_{}", is_active ? "Current" : "Open", lesson->meta.id);
      const std::string edit_id = std::format("Edit##edit_{}", lesson->meta.id);
      const IconId open_icon = is_active ? IconId::Check : IconId::ChevronRight;
      const float open_w = measure_pill_button(
          btn_id.c_str(), is_active ? ButtonTone::SoftAccent : ButtonTone::Primary, open_icon,
          86.0f, true);
      const float edit_w =
          measure_pill_button(edit_id.c_str(), ButtonTone::Secondary, IconId::Edit, 68.0f, true);
      const float del_w = measure_icon_button(28.0f);
      const float actions_w = lesson->meta.is_imported
                                  ? (open_w + 6.0f * scale + edit_w + 6.0f * scale + del_w)
                                  : open_w;
      const float left_max_w = std::max(180.0f * scale, content_right_x() - ImGui::GetCursorPosX() -
                                                            actions_w - 16.0f * scale);

      // Left column: Title + compact inline status badge over Composer/Key/Meter/BPM metadata
      ImGui::BeginGroup();
      ImGui::PushTextWrapPos(ImGui::GetCursorPosX() + left_max_w);
      {
        const float l1_y = ImGui::GetCursorPosY();
        ScopedFont hf(TypeStyle::Headline);
        ImGui::SetCursorPosY(row_center_y(l1_y, pill_h, ImGui::GetTextLineHeight()));
        ImGui::TextUnformatted(lesson->meta.title.c_str());
        if (is_active) {
          if (eff_st != core::LessonMasteryStatus::New) {
            ImGui::SameLine(0.0f, 8.0f * scale);
            ImGui::SetCursorPosY(l1_y);
            status_pill(mastery_status_label(eff_st), mastery_status_tone(eff_st), IconId::None,
                        true);
          }
        } else {
          ImGui::SameLine(0.0f, 8.0f * scale);
          ImGui::SetCursorPosY(l1_y);
          status_pill(mastery_status_label(eff_st), mastery_status_tone(eff_st), IconId::None,
                      true);
        }
      }
      const std::string meta_line =
          std::format("{}  \xC2\xB7  {}  \xC2\xB7  {}/{}  \xC2\xB7  {:.0f} BPM  \xC2\xB7  {} {}",
                      lesson->meta.composer_source, core::format_key_name(lesson->meta.key),
                      lesson->meta.time_signature.numerator,
                      lesson->meta.time_signature.denominator, lesson->meta.target_bpm,
                      lesson->measures.size(), lesson->measures.size() == 1U ? "bar" : "bars");
      {
        ScopedFont sf(TypeStyle::Subheadline);
        text_wrapped_colored(c.text_secondary, meta_line);
      }
      if (prog.best_clean_bpm > 0.0) {
        ScopedFont cf(TypeStyle::Caption);
        ImGui::TextColored(c.success_text, "Best clean: %.0f BPM (%.0f%%)", prog.best_clean_bpm,
                           prog.best_accuracy * 100.0);
      }
      ImGui::PopTextWrapPos();
      ImGui::EndGroup();
      const float grp_h = ImGui::GetItemRectSize().y;

      // Right column: vertically centered action buttons
      const bool right_inline = place_right_aligned_or_wrap(actions_w, 12.0f);
      const float action_row_y = right_inline ? row_center_y(row_y, std::max(grp_h, btn_h), btn_h)
                                              : ImGui::GetCursorPosY();
      ImGui::SetCursorPosY(action_row_y);
      bool sub_hovered = false;
      bool sub_clicked = false;
      if (pill_button(btn_id.c_str(), is_active ? ButtonTone::SoftAccent : ButtonTone::Primary,
                      open_icon, 28.0f, 86.0f, true, nullptr, !is_active)) {
        if (!is_active) {
          actions.select_lesson_id = lesson->meta.id;
        }
        open_ = false;
        sub_clicked = true;
      }
      sub_hovered |= ImGui::IsItemHovered();
      const bool open_focused = ImGui::IsItemFocused();
      if (lesson->meta.is_imported) {
        if (same_line_or_wrap(edit_w, 6.0f)) {
          ImGui::SetCursorPosY(action_row_y);
        }
        if (pill_button(edit_id.c_str(), ButtonTone::Secondary, IconId::Edit, 28.0f, 68.0f, true)) {
          actions.edit_imported_lesson = *lesson;
          sub_clicked = true;
        }
        sub_hovered |= ImGui::IsItemHovered();
        if (same_line_or_wrap(del_w, 6.0f)) {
          ImGui::SetCursorPosY(action_row_y);
        }
        const std::string del_id = std::format("##del_{}", lesson->meta.id);
        if (icon_button(del_id.c_str(), IconId::Trash, "Delete score", false, 28.0f,
                        ButtonTone::Destructive)) {
          pending_delete_lesson_id_ = lesson->meta.id;
          sub_clicked = true;
        }
        sub_hovered |= ImGui::IsItemHovered();
      }
      ensure_cursor_y(row_y + std::max(grp_h, btn_h));

      const bool confirming_delete = lesson->meta.is_imported &&
                                     pending_delete_lesson_id_.has_value() &&
                                     *pending_delete_lesson_id_ == lesson->meta.id;
      if (confirming_delete) {
        hairline_separator(6.0f);
        {
          ScopedFont sf(TypeStyle::Subheadline);
          text_wrapped_colored(
              c.danger_text,
              std::format("Delete \"{}\"? This removes the score and saved progress.",
                          lesson->meta.title));
        }
        vspace(4.0f);
        const std::string cancel_id = std::format("Cancel##del_cancel_{}", lesson->meta.id);
        if (pill_button(cancel_id.c_str(), ButtonTone::Secondary, IconId::None, 26.0f, 0.0f,
                        true)) {
          pending_delete_lesson_id_.reset();
          sub_clicked = true;
        }
        sub_hovered |= ImGui::IsItemHovered();
        const std::string confirm_id = std::format("Delete score##del_ok_{}", lesson->meta.id);
        (void)same_line_or_wrap(measure_pill_button(confirm_id.c_str(), ButtonTone::Destructive,
                                                    IconId::Trash, 0.0f, true),
                                8.0f);
        if (pill_button(confirm_id.c_str(), ButtonTone::Destructive, IconId::Trash, 26.0f, 0.0f,
                        true)) {
          actions.delete_imported_lesson_id = lesson->meta.id;
          pending_delete_lesson_id_.reset();
          sub_clicked = true;
        }
        sub_hovered |= ImGui::IsItemHovered();
      }

      const bool card_hovered = ImGui::IsWindowHovered() && !sub_hovered && !confirming_delete;
      if (card_hovered) {
        ImGui::SetMouseCursor(ImGuiMouseCursor_Hand);
        if (ImGui::IsMouseClicked(ImGuiMouseButton_Left) && !sub_clicked) {
          if (!is_active) {
            actions.select_lesson_id = lesson->meta.id;
          }
          open_ = false;
        }
      }

      if (open_focused) {
        const ImVec2 win_min = ImGui::GetWindowPos();
        const ImVec2 win_size = ImGui::GetWindowSize();
        ImGui::GetWindowDrawList()->AddRect(
            ImVec2(win_min.x + 1.0f, win_min.y + 1.0f),
            ImVec2(win_min.x + win_size.x - 1.0f, win_min.y + win_size.y - 1.0f),
            ImGui::GetColorU32(c.accent), 12.0f * scale, 0, 2.0f * scale);
      }

      end_card();
      if (is_active && scroll_to_active_frames_ > 0) {
        ImGui::SetScrollHereY(0.18f);
      }
      ImGui::Dummy(ImVec2(0.0f, 6.0f * scale));
    };

    if (tab_ == 0) {
      for (const auto& tier : library.tiers()) {
        if (tier_filter_ != 0 && tier.tier != static_cast<std::uint8_t>(tier_filter_)) {
          continue;
        }
        const auto tier_lessons = library.lessons_in_tier(tier.tier);
        if (tier_lessons.empty()) {
          continue;
        }
        std::size_t tier_mastered = 0U;
        for (const auto* tl : tier_lessons) {
          if (const auto it = profile.lesson_progress.find(tl->meta.id);
              it != profile.lesson_progress.end() &&
              it->second.status == core::LessonMasteryStatus::Mastered) {
            ++tier_mastered;
          }
        }
        const float tier_hdr_y = ImGui::GetCursorPosY();
        const float tier_btn_h = 24.0f * scale;
        const float tier_row_h = std::max(tier_btn_h, pill_h);
        {
          ScopedFont cf(TypeStyle::Caption);
          ImGui::SetCursorPosY(tier_hdr_y +
                               std::max(0.0f, (tier_row_h - ImGui::GetTextLineHeight()) * 0.5f));
        }
        section_kicker(tier.title.c_str());
        ImGui::SameLine(0.0f, 8.0f * scale);
        ImGui::SetCursorPosY(tier_hdr_y + std::max(0.0f, (tier_row_h - pill_h) * 0.5f));
        status_pill(std::format("{} / {}", tier_mastered, tier_lessons.size()),
                    tier_mastered == tier_lessons.size() ? StatusTone::Success
                                                         : StatusTone::Neutral);
        if (library.find_tier_guide(tier.tier) != nullptr) {
          const std::string cg_btn = std::format("Tier Guide##cg_open_{}", tier.tier);
          const float guide_w =
              measure_pill_button(cg_btn.c_str(), ButtonTone::SoftAccent, IconId::Eye, 0.0f, true);
          const float aligned_right = content_right_x() - scroll_right_pad;
          if (previous_item_right_x() + 12.0f * scale + guide_w <= aligned_right) {
            ImGui::SameLine(0.0f, 0.0f);
            ImGui::SetCursorPosX(aligned_right - guide_w);
            ImGui::SetCursorPosY(tier_hdr_y + std::max(0.0f, (tier_row_h - tier_btn_h) * 0.5f));
          }
          if (pill_button(cg_btn.c_str(), ButtonTone::SoftAccent, IconId::Eye, 24.0f, 0.0f, true)) {
            active_guide_tier_ = tier.tier;
          }
        }
        {
          ScopedFont cf(TypeStyle::Caption);
          text_wrapped_colored(c.text_tertiary,
                               std::format("{}  \xC2\xB7  {}", tier.subtitle, tier.focus));
        }
        ImGui::Dummy(ImVec2(0.0f, 4.0f * scale));
        for (const auto* l : tier_lessons) {
          draw_lesson_row(l);
        }
        ImGui::Dummy(ImVec2(0.0f, 8.0f * scale));
      }
    } else {
      if (pill_button("Import Score (.mxl / .musicxml / .mid)##mb_import", ButtonTone::Primary,
                      IconId::Plus, 34.0f, 0.0f, true)) {
        actions.request_import_file_dialog = true;
      }
      {
        ScopedFont cf(TypeStyle::Subheadline);
        const char* hint = "Or drag & drop a .mxl, .musicxml, or .mid file onto the window";
        const float hint_w = ImGui::CalcTextSize(hint).x;
        if (same_line_or_wrap(hint_w, 12.0f)) {
          ImGui::AlignTextToFramePadding();
          ImGui::TextColored(c.text_secondary, "%s", hint);
        } else {
          text_wrapped_colored(c.text_secondary, hint);
        }
      }
      if (!import_error.empty() && !import_modal_open) {
        ImGui::Dummy(ImVec2(0.0f, 6.0f * scale));
        begin_card("##mb_err_card", ImVec2(0.0f, 0.0f), 10.0f, 10.0f, true, false);
        {
          ScopedFont sf(TypeStyle::Subheadline);
          ImGui::PushStyleColor(ImGuiCol_Text, c.danger_text);
          ImGui::TextWrapped("Import Error: %s", import_error.c_str());
          ImGui::PopStyleColor();
        }
        ImGui::Dummy(ImVec2(0.0f, 6.0f * scale));
        if (pill_button("Dismiss##mb_err_ok", ButtonTone::Secondary, IconId::None, 24.0f)) {
          import_error.clear();
        }
        end_card();
      }
      ImGui::Dummy(ImVec2(0.0f, 8.0f * scale));

      const auto imported = library.imported_lessons();
      if (imported.empty()) {
        begin_card("##my_books_empty", ImVec2(0.0f, 0.0f), 18.0f, 12.0f, true, false);
        {
          ScopedFont bf(TypeStyle::Body);
          ImGui::PushStyleColor(ImGuiCol_Text, c.text_secondary);
          ImGui::TextWrapped("No custom scores imported yet. Click Import Score above to add a "
                             ".mxl, .musicxml, or .mid file.");
          ImGui::PopStyleColor();
        }
        end_card();
      } else {
        for (const auto* l : imported) {
          draw_lesson_row(l);
        }
      }
    }
  }
  ImGui::EndChild();
  ImGui::PopStyleVar();
  if (scroll_to_active_frames_ > 0) {
    --scroll_to_active_frames_;
  }

  end_modal_sheet(open_);
  return actions;
}

} // namespace selfano::ui
