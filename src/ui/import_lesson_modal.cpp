#include "ui/import_lesson_modal.hpp"

#include "core/chord_symbol.hpp"
#include "core/harmonic_analyzer.hpp"
#include "core/key_signature.hpp"
#include "core/lesson_score.hpp"
#include "core/musicxml_importer.hpp"

#include "ui/design_system.hpp"
#include "ui/icons.hpp"
#include "ui/widgets.hpp"

#include "imgui.h"

#include <algorithm>
#include <array>
#include <cstdio>
#include <format>
#include <optional>
#include <string>
#include <utility>
#include <vector>

namespace selfano::ui {

void ImportLessonModal::populate_draft(core::LessonScore score, bool is_editing,
                                       std::vector<std::string> warnings) {
  draft_ = std::move(score);
  warnings_ = std::move(warnings);
  error_.clear();
  is_editing_ = is_editing;
  harmony_expanded_ = false;
  std::snprintf(title_buf_.data(), title_buf_.size(), "%s", draft_.meta.title.c_str());
  std::snprintf(composer_buf_.data(), composer_buf_.size(), "%s",
                draft_.meta.composer_source.c_str());
  bpm_buf_ = static_cast<float>(std::clamp(draft_.meta.target_bpm, 36.0, 220.0));
  bar_chords_.clear();
  bar_chords_.reserve(draft_.measures.size());
  for (const auto& m : draft_.measures) {
    bar_chords_.push_back(m.harmony.empty() ? std::string{} : m.harmony.front().chord_symbol);
  }
  open_ = true;
}

void ImportLessonModal::open_preview(core::MusicXmlImportResult result) {
  populate_draft(std::move(result.score), false, std::move(result.warnings));
}

void ImportLessonModal::open_edit(const core::LessonScore& score) {
  populate_draft(score, true, {});
}

std::optional<core::LessonScore> ImportLessonModal::draw() {
  std::optional<core::LessonScore> saved_score;
  if (!begin_modal_sheet("##imp_dim_bg", "##import_preview_modal", open_, 680.0f, 560.0f, 0.62f,
                         0.38f)) {
    return saved_score;
  }

  const auto& c = colors();
  const float scale = ImGui::GetStyle().FontScaleDpi;

  {
    ScopedFont tf(TypeStyle::Title);
    ImGui::TextUnformatted(is_editing_ ? "Edit My Pieces Score" : "Import MusicXML Score");
  }
  ImGui::Dummy(ImVec2(0.0f, 4.0f * scale));
  status_pill(core::format_key_name(draft_.meta.key), StatusTone::Accent);
  ImGui::SameLine(0.0f, 6.0f * scale);
  status_pill(std::format("{}/{}", draft_.meta.time_signature.numerator,
                          draft_.meta.time_signature.denominator),
              StatusTone::Neutral);
  ImGui::SameLine(0.0f, 6.0f * scale);
  status_pill(std::format("{} bars", draft_.measures.size()), StatusTone::Neutral);
  ImGui::SameLine(0.0f, 6.0f * scale);
  status_pill(std::format("{} phrases", draft_.phrases.size()), StatusTone::Neutral);

  hairline_separator(10.0f);

  if (ImGui::BeginChild("##imp_body_scroll", ImVec2(0.0f, -46.0f * scale))) {
    section_kicker("METADATA");
    ImGui::Spacing();
    ImGui::SetNextItemWidth(-1.0f);
    ImGui::InputText("Title##imp_title", title_buf_.data(), title_buf_.size());
    ImGui::SetNextItemWidth(-1.0f);
    ImGui::InputText("Composer / Source##imp_comp", composer_buf_.data(), composer_buf_.size());
    ImGui::SetNextItemWidth(220.0f * scale);
    ImGui::SliderFloat("Target BPM##imp_bpm", &bpm_buf_, 36.0f, 220.0f, "%.0f BPM");

    // Auto-partitioned Phrase Map & Reach Piece coaching cue
    const auto reach = core::analyze_reach_piece(draft_);
    const auto phrases = core::effective_phrases(draft_);
    if (!phrases.empty()) {
      ImGui::Dummy(ImVec2(0.0f, 8.0f * scale));
      begin_card("##imp_phrase_map", ImVec2(0.0f, 0.0f), 10.0f, 10.0f, true, false);
      section_kicker("PHRASE MAP");
      ImGui::Dummy(ImVec2(0.0f, 2.0f * scale));
      std::string phrase_line;
      const std::size_t preview_count = std::min<std::size_t>(phrases.size(), 6U);
      for (std::size_t pi = 0; pi < preview_count; ++pi) {
        if (pi > 0U) {
          phrase_line += "  \xC2\xB7  ";
        }
        phrase_line += phrases[pi].label;
      }
      if (phrases.size() > preview_count) {
        phrase_line += std::format("  \xC2\xB7  +{} more", phrases.size() - preview_count);
      }
      {
        ScopedFont sf(TypeStyle::Subheadline);
        ImGui::TextWrapped("%s", phrase_line.c_str());
      }
      if (!reach.coach_note.empty()) {
        ImGui::Dummy(ImVec2(0.0f, 4.0f * scale));
        if (reach.is_reach_piece) {
          status_pill("Reach Piece", StatusTone::Warning);
          ImGui::SameLine(0.0f, 8.0f * scale);
        }
        ScopedFont cf(TypeStyle::Caption);
        ImGui::TextColored(c.text_secondary, "%s", reach.coach_note.c_str());
      }
      end_card();
    }

    if (!warnings_.empty()) {
      ImGui::Dummy(ImVec2(0.0f, 8.0f * scale));
      begin_card("##imp_warn_card", ImVec2(0.0f, 0.0f), 10.0f, 10.0f, true, false);
      section_kicker("IMPORT NOTES");
      for (const auto& w : warnings_) {
        ScopedFont sf(TypeStyle::Subheadline);
        ImGui::TextColored(c.warning_text, "%s", w.c_str());
      }
      end_card();
    }

    ImGui::Dummy(ImVec2(0.0f, 8.0f * scale));
    if (pill_button(harmony_expanded_ ? "Hide Bar Harmony Editor##imp_h_tog"
                                      : "Edit Bar Harmony (Chord Map)##imp_h_tog",
                    harmony_expanded_ ? ButtonTone::SoftAccent : ButtonTone::Secondary,
                    IconId::Sliders, 28.0f)) {
      harmony_expanded_ = !harmony_expanded_;
    }
    ImGui::SameLine(0.0f, 8.0f * scale);
    if (pill_button("Auto-Detect Harmony##imp_auto_harm", ButtonTone::SoftAccent, IconId::Sliders,
                    28.0f)) {
      auto analyzed = core::analyze_score_harmony(draft_);
      std::size_t populated_bars = 0U;
      bar_chords_.assign(draft_.measures.size(), std::string{});
      for (std::size_t bi = 0; bi < draft_.measures.size() && bi < analyzed.size(); ++bi) {
        draft_.measures[bi].harmony = std::move(analyzed[bi]);
        if (!draft_.measures[bi].harmony.empty()) {
          bar_chords_[bi] = draft_.measures[bi].harmony.front().chord_symbol;
          ++populated_bars;
        }
      }
      std::erase_if(warnings_, [](const std::string& w) {
        return w.starts_with("Auto-analyzed harmony") || w.starts_with("Auto-detected harmony");
      });
      warnings_.push_back(std::format("Auto-detected harmony for {} bars", populated_bars));
      error_.clear();
    }

    if (harmony_expanded_) {
      ImGui::Dummy(ImVec2(0.0f, 6.0f * scale));
      if (ImGui::BeginChild("##imp_harmony_bars", ImVec2(0.0f, 180.0f * scale),
                            ImGuiChildFlags_Borders)) {
        for (std::size_t bi = 0; bi < bar_chords_.size(); ++bi) {
          std::array<char, 32> buf{};
          std::snprintf(buf.data(), buf.size(), "%s", bar_chords_[bi].c_str());
          const std::string lbl = std::format("Bar {}##imp_hc_{}", bi + 1U, bi);
          ImGui::SetNextItemWidth(140.0f * scale);
          if (ImGui::InputText(lbl.c_str(), buf.data(), buf.size())) {
            bar_chords_[bi] = buf.data();
          }
        }
      }
      ImGui::EndChild();
    }

    if (!error_.empty()) {
      ImGui::Dummy(ImVec2(0.0f, 8.0f * scale));
      ScopedFont sf(TypeStyle::Subheadline);
      ImGui::TextColored(c.danger_text, "%s", error_.c_str());
    }
  }
  ImGui::EndChild();

  hairline_separator(6.0f);
  if (pill_button("Cancel##imp_cancel", ButtonTone::Secondary, IconId::None, 32.0f, 96.0f)) {
    open_ = false;
    error_.clear();
  }
  ImGui::SameLine(0.0f, 10.0f * scale);
  if (pill_button(is_editing_ ? "Save Changes##imp_save" : "Open & Play Phrase 1##imp_save",
                  ButtonTone::Primary, IconId::Play, 32.0f, 0.0f, true)) {
    const std::string new_title = title_buf_.data();
    if (new_title.empty()) {
      error_ = "Title cannot be empty.";
    } else {
      bool harmony_ok = true;
      for (std::size_t bi = 0; bi < draft_.measures.size() && bi < bar_chords_.size(); ++bi) {
        const std::string& sym = bar_chords_[bi];
        if (sym.empty()) {
          draft_.measures[bi].harmony.clear();
          continue;
        }
        if (!core::parse_chord_symbol(sym).has_value()) {
          error_ = std::format("Bar {} chord '{}' is not valid (e.g. Gm, C7, Ab/C)", bi + 1U, sym);
          harmony_ok = false;
          break;
        }
        if (draft_.measures[bi].harmony.empty()) {
          draft_.measures[bi].harmony.push_back(
              core::HarmonicAnnotation{.start_tick = 0, .chord_symbol = sym, .roman_numeral = {}});
        } else {
          draft_.measures[bi].harmony.front().chord_symbol = sym;
        }
      }
      if (harmony_ok) {
        draft_.meta.title = new_title;
        draft_.meta.composer_source = composer_buf_[0] != '\0' ? std::string(composer_buf_.data())
                                                               : std::string("Imported Score");
        draft_.meta.target_bpm = std::clamp(static_cast<double>(bpm_buf_), 36.0, 220.0);
        draft_.meta.is_imported = true;
        draft_.meta.tier = 0U;
        if (const auto valid = core::validate_lesson_score(draft_); !valid.has_value()) {
          error_ = valid.error().front();
        } else {
          saved_score = draft_;
          error_.clear();
          open_ = false;
        }
      }
    }
  }

  end_modal_sheet(open_);
  return saved_score;
}

} // namespace selfano::ui
