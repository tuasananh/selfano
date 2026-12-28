#include "ui/import_lesson_modal.hpp"

#include "core/chord_symbol.hpp"
#include "core/harmonic_analyzer.hpp"
#include "core/key_signature.hpp"
#include "core/lesson_score.hpp"
#include "core/midi_file_importer.hpp"
#include "core/musicxml_importer.hpp"
#include "core/pitch.hpp"

#include "ui/design_system.hpp"
#include "ui/icons.hpp"
#include "ui/widgets.hpp"

#include "imgui.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <format>
#include <optional>
#include <string>
#include <string_view>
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
  is_midi_import_ = false;
  user_edited_bpm_ = false;
  user_edited_chords_ = false;
  raw_midi_bytes_.clear();
  midi_source_filename_.clear();
  populate_draft(std::move(result.score), false, std::move(result.warnings));
}

void ImportLessonModal::open_midi_preview(core::MusicXmlImportResult result,
                                          std::vector<std::uint8_t> raw_midi,
                                          std::string source_filename) {
  is_midi_import_ = true;
  user_edited_bpm_ = false;
  user_edited_chords_ = false;
  raw_midi_bytes_ = std::move(raw_midi);
  midi_source_filename_ = std::move(source_filename);
  midi_split_point_ = 60;
  midi_quantize_idx_ = 2;
  midi_preserve_two_track_ = true;
  populate_draft(std::move(result.score), false, std::move(result.warnings));
}

void ImportLessonModal::open_edit(const core::LessonScore& score) {
  is_midi_import_ = false;
  user_edited_bpm_ = false;
  user_edited_chords_ = false;
  raw_midi_bytes_.clear();
  midi_source_filename_.clear();
  populate_draft(score, true, {});
}

void ImportLessonModal::reimport_midi_with_options() {
  if (!is_midi_import_ || raw_midi_bytes_.empty()) {
    return;
  }
  const std::string keep_title = title_buf_.data();
  const std::string keep_comp = composer_buf_.data();
  const float keep_bpm = bpm_buf_;
  const auto keep_chords = bar_chords_;
  core::MidiImportOptions opts{};
  opts.fallback_title = keep_title.empty() ? std::string("Imported MIDI") : keep_title;
  opts.split_point = static_cast<core::MidiPitch>(std::clamp(midi_split_point_, 55, 67));
  opts.quantize_grid = static_cast<core::MidiQuantizeGrid>(std::clamp(midi_quantize_idx_, 0, 2));
  opts.preserve_two_track_split = midi_preserve_two_track_;
  auto res = core::import_midi_bytes(raw_midi_bytes_, std::move(opts));
  if (!res.has_value()) {
    error_ = res.error();
    return;
  }
  res->score.meta.source_filename = midi_source_filename_;
  if (!keep_title.empty()) {
    res->score.meta.title = keep_title;
  }
  if (!keep_comp.empty()) {
    res->score.meta.composer_source = keep_comp;
  }
  populate_draft(std::move(res->score), false, std::move(res->warnings));
  if (user_edited_bpm_) {
    bpm_buf_ = keep_bpm;
  }
  if (user_edited_chords_ && keep_chords.size() == bar_chords_.size()) {
    bar_chords_ = keep_chords;
  }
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
    ImGui::TextUnformatted(is_editing_       ? "Edit My Pieces Score"
                           : is_midi_import_ ? "Import Standard MIDI (.mid) Score"
                                             : "Import MusicXML Score");
  }
  ImGui::Dummy(ImVec2(0.0f, 4.0f * scale));
  status_pill(core::format_key_name(draft_.meta.key), StatusTone::Accent);
  const std::string meter_lbl = std::format("{}/{}", draft_.meta.time_signature.numerator,
                                            draft_.meta.time_signature.denominator);
  (void)same_line_or_wrap(measure_status_pill(meter_lbl), 6.0f);
  status_pill(meter_lbl, StatusTone::Neutral);
  const std::string bars_lbl =
      std::format("{} {}", draft_.measures.size(), draft_.measures.size() == 1U ? "bar" : "bars");
  (void)same_line_or_wrap(measure_status_pill(bars_lbl), 6.0f);
  status_pill(bars_lbl, StatusTone::Neutral);
  const std::size_t eff_phrase_count = core::effective_phrases(draft_).size();
  const std::string phrases_lbl =
      std::format("{} {}", eff_phrase_count, eff_phrase_count == 1U ? "phrase" : "phrases");
  (void)same_line_or_wrap(measure_status_pill(phrases_lbl), 6.0f);
  status_pill(phrases_lbl, StatusTone::Neutral);

  hairline_separator(10.0f);

  if (ImGui::BeginChild("##imp_body_scroll", ImVec2(0.0f, -48.0f * scale))) {
    section_kicker("METADATA");
    ImGui::Dummy(ImVec2(0.0f, 4.0f * scale));
    {
      ScopedFont sf(TypeStyle::Subheadline);
      ImGui::TextColored(c.text_secondary, "Title");
    }
    ImGui::SetNextItemWidth(-1.0f);
    ImGui::InputText("##imp_title", title_buf_.data(), title_buf_.size());
    ImGui::Dummy(ImVec2(0.0f, 4.0f * scale));
    {
      ScopedFont sf(TypeStyle::Subheadline);
      ImGui::TextColored(c.text_secondary, "Composer / Source");
    }
    ImGui::SetNextItemWidth(-1.0f);
    ImGui::InputText("##imp_comp", composer_buf_.data(), composer_buf_.size());
    ImGui::Dummy(ImVec2(0.0f, 6.0f * scale));
    ImGui::SetNextItemWidth(std::min(200.0f * scale, ImGui::GetContentRegionAvail().x * 0.55f));
    const float prev_bpm = std::isfinite(bpm_buf_) ? bpm_buf_ : 80.0f;
    if (ImGui::SliderFloat("##imp_bpm", &bpm_buf_, 36.0f, 220.0f, "")) {
      if (!std::isfinite(bpm_buf_)) {
        bpm_buf_ = prev_bpm;
      } else {
        bpm_buf_ = std::clamp(bpm_buf_, 36.0f, 220.0f);
        user_edited_bpm_ = true;
      }
    }
    ImGui::SameLine(0.0f, 10.0f * scale);
    {
      ScopedFont hf(TypeStyle::Headline);
      ImGui::AlignTextToFramePadding();
      ImGui::Text("Target BPM: %.0f", static_cast<double>(bpm_buf_));
    }

    if (is_midi_import_ && !raw_midi_bytes_.empty()) {
      ImGui::Dummy(ImVec2(0.0f, 8.0f * scale));
      begin_card("##imp_midi_opts", ImVec2(0.0f, 0.0f), 12.0f, 10.0f, true, true);
      section_kicker("MIDI HAND SPLIT & QUANTIZATION");
      ImGui::Dummy(ImVec2(0.0f, 4.0f * scale));
      static constexpr std::array<const char*, 13> kSplitNames{
          "G3",  "G#3", "A3", "Bb3", "B3", "C4 (Default)", "C#4", "D4",
          "Eb4", "E4",  "F4", "F#4", "G4"};
      const int idx = std::clamp(midi_split_point_ - 55, 0, 12);
      ImGui::SetNextItemWidth(std::min(190.0f * scale, ImGui::GetContentRegionAvail().x * 0.52f));
      (void)ImGui::SliderInt("##imp_split", &midi_split_point_, 55, 67, "");
      if (ImGui::IsItemDeactivatedAfterEdit()) {
        midi_preserve_two_track_ = false;
        reimport_midi_with_options();
      }
      ImGui::SameLine(0.0f, 10.0f * scale);
      {
        ScopedFont hf(TypeStyle::Headline);
        ImGui::AlignTextToFramePadding();
        ImGui::Text("Hand Split: %s", kSplitNames[static_cast<std::size_t>(idx)]);
      }
      if (ImGui::Checkbox("Preserve 2-track LH/RH split when present##imp_two_trk",
                          &midi_preserve_two_track_)) {
        reimport_midi_with_options();
      }
      ImGui::Dummy(ImVec2(0.0f, 4.0f * scale));
      static constexpr std::array<std::string_view, 3> kGridLabels{"1/8 Notes", "1/16 Notes",
                                                                   "1/16 + Triplets"};
      const float grid_w =
          std::min(352.0f, std::max(240.0f, ImGui::GetContentRegionAvail().x / scale));
      if (segmented_control("##imp_midi_grid", &midi_quantize_idx_, kGridLabels, grid_w, 28.0f)) {
        reimport_midi_with_options();
      }
      end_card();
    }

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
          ImGui::Dummy(ImVec2(0.0f, 3.0f * scale));
        }
        ScopedFont cf(TypeStyle::Caption);
        text_wrapped_colored(c.text_secondary, reach.coach_note);
      }
      end_card();
    }

    if (!warnings_.empty()) {
      ImGui::Dummy(ImVec2(0.0f, 8.0f * scale));
      begin_card("##imp_warn_card", ImVec2(0.0f, 0.0f), 10.0f, 10.0f, true, false);
      section_kicker("IMPORT NOTES");
      for (const auto& w : warnings_) {
        ScopedFont sf(TypeStyle::Subheadline);
        text_wrapped_colored(c.warning_text, w);
      }
      end_card();
    }

    ImGui::Dummy(ImVec2(0.0f, 8.0f * scale));
    if (pill_button(harmony_expanded_ ? "Hide Bar Harmony Editor##imp_h_tog"
                                      : "Edit Bar Harmony (Chord Map)##imp_h_tog",
                    harmony_expanded_ ? ButtonTone::SoftAccent : ButtonTone::Secondary,
                    IconId::Sliders, 28.0f, 0.0f, true)) {
      harmony_expanded_ = !harmony_expanded_;
    }
    const float auto_harm_w = measure_pill_button(
        "Auto-Detect Harmony##imp_auto_harm", ButtonTone::SoftAccent, IconId::Sliders, 0.0f, true);
    (void)same_line_or_wrap(auto_harm_w, 8.0f);
    if (pill_button("Auto-Detect Harmony##imp_auto_harm", ButtonTone::SoftAccent, IconId::Sliders,
                    28.0f, 0.0f, true)) {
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
            user_edited_chords_ = true;
          }
        }
      }
      ImGui::EndChild();
    }

    if (!error_.empty()) {
      ImGui::Dummy(ImVec2(0.0f, 8.0f * scale));
      ScopedFont sf(TypeStyle::Subheadline);
      text_wrapped_colored(c.danger_text, error_);
    }
  }
  ImGui::EndChild();

  hairline_separator(6.0f);
  if (pill_button("Cancel##imp_cancel", ButtonTone::Secondary, IconId::None, 32.0f, 96.0f, true)) {
    open_ = false;
    error_.clear();
  }
  const char* save_lbl = is_editing_ ? "Save Changes##imp_save" : "Open & Play Phrase 1##imp_save";
  const float save_w = measure_pill_button(save_lbl, ButtonTone::Primary, IconId::Play, 0.0f, true);
  (void)same_line_or_wrap(save_w, 10.0f);
  if (pill_button(save_lbl, ButtonTone::Primary, IconId::Play, 32.0f, 0.0f, true)) {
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
        const double safe_bpm = std::isfinite(bpm_buf_) ? static_cast<double>(bpm_buf_) : 80.0;
        draft_.meta.target_bpm = std::clamp(safe_bpm, 36.0, 220.0);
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
