#include "ui/lesson_brief_view.hpp"

#include "core/key_signature.hpp"
#include "core/lesson_score.hpp"
#include "core/theory_glossary.hpp"

#include "ui/animated_webp.hpp"
#include "ui/design_system.hpp"
#include "ui/icons.hpp"
#include "ui/pedagogy_diagrams.hpp"
#include "ui/widgets.hpp"

#include "imgui.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <format>
#include <span>
#include <string>
#include <string_view>

namespace selfano::ui {

namespace {

[[nodiscard]] std::string format_editorial_arrows(std::string_view src) {
  std::string out;
  out.reserve(src.size() + 8U);
  for (std::size_t i = 0; i < src.size(); ++i) {
    if (i + 1U < src.size() && src[i] == '-' && src[i + 1U] == '>') {
      out += "\xE2\x86\x92";
      ++i;
    } else {
      out.push_back(src[i]);
    }
  }
  return out;
}

[[nodiscard]] std::string_view badge_label_for_animation(std::string_view anim_id) noexcept {
  if (anim_id == "tech_thumb_under") {
    return "3D GUIDE  \xC2\xB7  THUMB-UNDER CROSSING";
  }
  if (anim_id == "tech_wrist_rotation") {
    return "3D GUIDE  \xC2\xB7  FOREARM ROTATION";
  }
  if (anim_id == "tech_arm_weight_voicing") {
    return "3D GUIDE  \xC2\xB7  ARM-WEIGHT MELODY VOICING";
  }
  if (anim_id == "tech_lh_stride_arc") {
    return "3D GUIDE  \xC2\xB7  LOW LEFT-HAND STRIDE ARC";
  }
  if (anim_id == "tech_relaxed_octaves") {
    return "3D GUIDE  \xC2\xB7  RELAXED OCTAVES & WRIST BOUNCE";
  }
  if (anim_id == "found_hand_arch") {
    return "3D GUIDE  \xC2\xB7  LEVEL FOREARM & CURVED ARCH";
  }
  if (anim_id == "found_legato_touch") {
    return "3D GUIDE  \xC2\xB7  LEGATO OVERLAP vs. STACCATO";
  }
  if (anim_id == "found_syncopated_pedal") {
    return "3D GUIDE  \xC2\xB7  SYNCOPATED SUSTAIN PEDAL";
  }
  return "3D STUDIO LOOP";
}

} // namespace

LessonBriefActions draw_lesson_brief(const core::LessonScore& score, bool already_read) {
  LessonBriefActions actions{};
  const auto& c = colors();
  const auto& meta = score.meta;
  const auto& theory = meta.theory;
  const float scale = ImGui::GetStyle().FontScaleDpi;

  ImGui::PushID(meta.id.c_str());
  if (ImGui::BeginChild("##lesson_brief_scroll")) {
    const float avail_w = ImGui::GetContentRegionAvail().x;
    const float max_w = std::min(860.0f * scale, std::max(280.0f * scale, avail_w - 8.0f * scale));
    const float left_pad = std::max(0.0f, (avail_w - max_w) * 0.5f);
    ImGui::SetCursorPosX(ImGui::GetCursorPosX() + left_pad);
    ImGui::BeginGroup();

    // 1. Hero Concept Card
    begin_card("##brief_intro", ImVec2(max_w, 0.0f), 20.0f, 16.0f, true);
    {
      ScopedFont heading(TypeStyle::Title);
      ImGui::TextWrapped("%s", theory.concept_title.empty() ? meta.title.c_str()
                                                            : theory.concept_title.c_str());
    }
    if (!meta.composer_source.empty()) {
      ScopedFont sub(TypeStyle::Subheadline);
      text_wrapped_colored(c.text_secondary, meta.composer_source);
    }
    vspace(6.0f);
    {
      ScopedFont body(TypeStyle::Body);
      const auto& introduction =
          theory.concept_paragraphs.empty() ? theory.summary : theory.concept_paragraphs.front();
      if (!introduction.empty()) {
        const std::string clean = format_editorial_arrows(introduction);
        ImGui::TextWrapped("%s", clean.c_str());
      }
      for (std::size_t i = 1U; i < theory.concept_paragraphs.size(); ++i) {
        if (!theory.concept_paragraphs[i].empty()) {
          vspace(6.0f);
          const std::string clean = format_editorial_arrows(theory.concept_paragraphs[i]);
          ImGui::TextWrapped("%s", clean.c_str());
        }
      }
    }
    vspace(10.0f);

    actions.start_practicing =
        pill_button(already_read ? "Back to Practice##start" : "Start Practicing##start",
                    ButtonTone::Primary, IconId::Play, 36.0f, 0.0f, true, "C8");

    if (!theory.audio_examples.empty()) {
      const auto& first_ex = theory.audio_examples.front();
      const char* listen_lbl = "Listen to Example##brief_ex0";
      const float btn_est_w = measure_pill_button(listen_lbl, ButtonTone::SoftAccent,
                                                  IconId::Headphones, 0.0f, true, "E7");
      (void)same_line_or_wrap(btn_est_w, 8.0f);
      if (pill_button(listen_lbl, ButtonTone::SoftAccent, IconId::Headphones, 36.0f, 0.0f, true,
                      "E7")) {
        actions.preview_playback_notes =
            core::build_chord_sequence_preview(first_ex.chords, meta.key, 780.0);
      }
    }

    if (!meta.is_imported && meta.tier > 0U) {
      const std::string guide_lbl =
          std::format("Tier {} Chapter Guide##brief_tier_guide", meta.tier);
      const float guide_w =
          measure_pill_button(guide_lbl.c_str(), ButtonTone::Secondary, IconId::Eye, 0.0f, true);
      (void)same_line_or_wrap(guide_w, 8.0f);
      if (pill_button(guide_lbl.c_str(), ButtonTone::Secondary, IconId::Eye, 36.0f, 0.0f, true)) {
        actions.open_tier_guide = true;
      }
    }
    end_card();

    // 2. Hear & Compare
    if (!theory.audio_examples.empty()) {
      vspace(10.0f);
      begin_card("##brief_hear_card", ImVec2(max_w, 0.0f), 18.0f, 14.0f, true);
      section_kicker("HEAR & COMPARE");
      vspace(6.0f);
      for (std::size_t ei = 0; ei < theory.audio_examples.size(); ++ei) {
        const auto& example = theory.audio_examples[ei];
        ImGui::PushID(static_cast<int>(ei));
        const float row_y = ImGui::GetCursorPosY();
        const float btn_h = 28.0f * scale;
        const float btn_w = measure_pill_button("Listen##brief_ex", ButtonTone::SoftAccent,
                                                IconId::VolumeOn, 86.0f, true);
        // Reserve button width so we can vertically center Listen against 2-line caption
        const ImVec2 btn_pos = ImGui::GetCursorPos();
        ImGui::SetCursorPosX(btn_pos.x + btn_w + 12.0f * scale);
        ImGui::BeginGroup();
        {
          ScopedFont hf(TypeStyle::Headline);
          const std::string clean_lbl = format_editorial_arrows(example.label);
          ImGui::TextWrapped("%s", clean_lbl.c_str());
        }
        if (!example.caption.empty()) {
          ScopedFont sf(TypeStyle::Subheadline);
          text_wrapped_colored(c.text_secondary, format_editorial_arrows(example.caption));
        }
        ImGui::EndGroup();
        const float grp_h = ImGui::GetItemRectSize().y;
        const float row_h = std::max(btn_h, grp_h);

        ImGui::SetCursorPos(ImVec2(btn_pos.x, row_center_y(row_y, row_h, btn_h)));
        if (pill_button("Listen##brief_ex", ButtonTone::SoftAccent, IconId::VolumeOn, 28.0f, 86.0f,
                        true)) {
          actions.preview_playback_notes =
              core::build_chord_sequence_preview(example.chords, meta.key, 780.0);
        }
        ImGui::SetCursorPosY(row_y + row_h);
        if (example.chords.size() >= 2U) {
          vspace(6.0f);
          const float arc_w = std::max(80.0f, ImGui::GetContentRegionAvail().x);
          const std::string arc_id = std::format("##brief_arc_{}", ei);
          if (const auto clicked_ch =
                  draw_harmonic_arc_strip(arc_id.c_str(), arc_w, example.chords, meta.key);
              clicked_ch.has_value() && *clicked_ch < example.chords.size()) {
            const std::span<const std::string> one_chord(&example.chords[*clicked_ch], 1U);
            actions.preview_playback_notes =
                core::build_chord_sequence_preview(one_chord, meta.key, 850.0);
          }
        }
        if (ei + 1U < theory.audio_examples.size()) {
          hairline_separator(6.0f);
        }
        ImGui::PopID();
      }
      end_card();
    }

    // 3. Form & Phrase Map
    const auto fallback_phrases = core::effective_phrases(score);
    if (!theory.form_map.empty() || !fallback_phrases.empty()) {
      vspace(10.0f);
      begin_card("##brief_form_card", ImVec2(max_w, 0.0f), 18.0f, 14.0f, true);
      section_kicker("FORM & PHRASE MAP");
      vspace(6.0f);

      // Proportional segmented Form-Map Scrubber (click any phrase to practice it directly)
      if (fallback_phrases.size() >= 2U && !score.measures.empty()) {
        const float bar_w = std::max(80.0f, ImGui::GetContentRegionAvail().x);
        const float bar_h = 30.0f * scale;
        const ImVec2 b0 = ImGui::GetCursorScreenPos();
        ImGui::Dummy(ImVec2(bar_w, bar_h));
        ImDrawList* dl = ImGui::GetWindowDrawList();
        const std::size_t total_bars = score.measures.size();
        const float seg_gap = 3.0f * scale;
        const float usable_w =
            std::max(40.0f, bar_w - seg_gap * static_cast<float>(fallback_phrases.size() - 1U));
        const std::array<ImVec4, 4> palette{c.accent, c.teal, c.indigo, c.warning};
        float cur_x = b0.x;
        ImFont* cap_f = font_for_style(TypeStyle::Caption);
        const float cap_px = ImGui::GetFontSize() * 0.88f;
        for (std::size_t pi = 0; pi < fallback_phrases.size(); ++pi) {
          const auto& ph = fallback_phrases[pi];
          const std::size_t ph_bars =
              (ph.end_bar >= ph.start_bar) ? (ph.end_bar - ph.start_bar + 1U) : 1U;
          const float frac = static_cast<float>(ph_bars) / static_cast<float>(total_bars);
          const float sw = std::max(26.0f * scale, usable_w * frac);
          const float sx1 = (pi + 1U == fallback_phrases.size())
                                ? (b0.x + bar_w)
                                : std::min(b0.x + bar_w, cur_x + sw);
          const ImVec2 s0(cur_x, b0.y);
          const ImVec2 s1(sx1, b0.y + bar_h);
          const ImVec4 col = palette[pi % palette.size()];
          const bool hov = ImGui::IsMouseHoveringRect(s0, s1);
          if (hov) {
            ImGui::SetMouseCursor(ImGuiMouseCursor_Hand);
            const std::string role_hint =
                (pi < theory.form_map.size() && !theory.form_map[pi].role.empty())
                    ? std::format("\n{}", format_editorial_arrows(theory.form_map[pi].role))
                    : std::string{};
            ImGui::SetTooltip("%s%s\nClick to practice this phrase", ph.label.c_str(),
                              role_hint.c_str());
            if (ImGui::IsMouseClicked(ImGuiMouseButton_Left)) {
              actions.jump_to_phrase_index = pi;
            }
          }
          dl->AddRectFilled(s0, s1, with_alpha(col, hov ? 0.28f : 0.16f), 6.0f * scale);
          dl->AddRect(s0, s1, to_u32(col), 6.0f * scale, 0, (hov ? 1.8f : 1.0f) * scale);
          const char sec_ch = static_cast<char>('A' + (pi % 26U));
          const std::string seg_lbl = (sx1 - cur_x >= 72.0f * scale)
                                          ? std::format("{}  mm.{}\xE2\x80\x93{}", sec_ch,
                                                        ph.start_bar + 1U, ph.end_bar + 1U)
                                          : std::string(1U, sec_ch);
          dl->PushClipRect(s0, s1, true);
          const ImVec2 tsz = cap_f != nullptr
                                 ? cap_f->CalcTextSizeA(cap_px, 1e6f, 0.0f, seg_lbl.c_str())
                                 : ImGui::CalcTextSize(seg_lbl.c_str());
          dl->AddText(cap_f, cap_px,
                      ImVec2(std::round((s0.x + s1.x - tsz.x) * 0.5f),
                             std::round((s0.y + s1.y - tsz.y) * 0.5f)),
                      to_u32(c.text_primary), seg_lbl.c_str());
          dl->PopClipRect();
          cur_x = sx1 + seg_gap;
        }
        vspace(8.0f);
      }
      if (theory.form_map.empty()) {
        for (const auto& phrase : fallback_phrases) {
          ScopedFont body(TypeStyle::Body);
          ImGui::TextWrapped("%s", phrase.label.c_str());
        }
      } else {
        for (std::size_t fi = 0; fi < theory.form_map.size(); ++fi) {
          const auto& item = theory.form_map[fi];
          {
            ScopedFont hf(TypeStyle::Headline);
            ImGui::TextWrapped("%s", format_editorial_arrows(item.phrase_label).c_str());
          }
          if (!item.role.empty()) {
            ScopedFont sf(TypeStyle::Subheadline);
            text_wrapped_colored(c.text_secondary, format_editorial_arrows(item.role));
          }
          if (fi + 1U < theory.form_map.size()) {
            hairline_separator(6.0f);
          }
        }
      }
      end_card();
    }

    // 4. Technique & Musicality Cues
    const bool show_ballade_link = !meta.is_imported && !theory.ballade_link.empty();
    if (!theory.pattern_tip.empty() || !theory.technique_tip.empty() || show_ballade_link) {
      vspace(10.0f);
      begin_card("##brief_cues_card", ImVec2(max_w, 0.0f), 18.0f, 14.0f, true);
      section_kicker("TECHNIQUE & MUSICALITY CUES");
      vspace(6.0f);
      bool drew_cue = false;
      auto draw_cue = [&](const char* label, const std::string& text) {
        if (text.empty()) {
          return;
        }
        if (drew_cue) {
          hairline_separator(6.0f);
        }
        drew_cue = true;
        {
          ScopedFont hf(TypeStyle::Headline);
          ImGui::TextUnformatted(label);
        }
        {
          ScopedFont bf(TypeStyle::Body);
          text_wrapped_colored(c.text_secondary, format_editorial_arrows(text));
        }
      };
      draw_cue("Pattern", theory.pattern_tip);
      draw_cue("Technique", theory.technique_tip);
      const std::string rec_anim = core::recommended_technique_animation_for_score(score);
      if (!rec_anim.empty()) {
        vspace(6.0f);
        const float anim_w = std::max(120.0f, ImGui::GetContentRegionAvail().x);
        (void)draw_technique_webp_player(rec_anim, anim_w, 196.0f,
                                         badge_label_for_animation(rec_anim));
      }
      if (show_ballade_link) {
        draw_cue("Road to Ballade", theory.ballade_link);
      }

      // Contextual 1-click Skill Lab prep drills matched to this piece
      hairline_separator(8.0f);
      section_kicker("TARGETED SKILL LABS FOR THIS PIECE");
      vspace(6.0f);
      const std::string key_name = core::format_key_name(meta.key);
      const std::string rec_rhy = core::recommended_rhythm_preset_for_score(score);
      const std::string rec_harm = core::recommended_harmony_preset_for_score(score);
      const std::string rec_cp = core::recommended_checkpoint_for_score(score);

      if (pill_button("Rhythm Tap Drill##brief_rhy", ButtonTone::Secondary, IconId::Metronome,
                      28.0f, 0.0f, true)) {
        actions.pull_rhythm_preset = rec_rhy;
      }
      const std::string harm_lbl = std::format("Harmony Lab ({})##brief_harm", key_name);
      (void)same_line_or_wrap(measure_pill_button(harm_lbl.c_str(), ButtonTone::Secondary,
                                                  IconId::Sparkles, 0.0f, true),
                              8.0f);
      if (pill_button(harm_lbl.c_str(), ButtonTone::Secondary, IconId::Sparkles, 28.0f, 0.0f,
                      true)) {
        actions.pull_harmony_preset = rec_harm;
      }
      if (!rec_cp.empty()) {
        (void)same_line_or_wrap(measure_pill_button("Technique Tip##brief_cp",
                                                    ButtonTone::Secondary, IconId::Eye, 0.0f, true),
                                8.0f);
        if (pill_button("Technique Tip##brief_cp", ButtonTone::Secondary, IconId::Eye, 28.0f, 0.0f,
                        true)) {
          actions.open_technique_checkpoint = rec_cp;
        }
      }
      end_card();
    }

    // 5. Practice Recipe (clean numbered step medallions)
    if (!theory.practice_steps.empty()) {
      vspace(10.0f);
      begin_card("##brief_recipe_card", ImVec2(max_w, 0.0f), 18.0f, 14.0f, true);
      section_kicker("PRACTICE RECIPE");
      vspace(6.0f);
      for (std::size_t si = 0; si < theory.practice_steps.size(); ++si) {
        std::string step_txt = format_editorial_arrows(theory.practice_steps[si]);
        // Strip leading "1. " or "1) " so the circular badge owns the step numeral cleanly
        std::size_t idx = 0U;
        while (idx < step_txt.size() && step_txt[idx] >= '0' && step_txt[idx] <= '9') {
          ++idx;
        }
        if (idx > 0U && idx < step_txt.size() && (step_txt[idx] == '.' || step_txt[idx] == ')')) {
          ++idx;
          while (idx < step_txt.size() && step_txt[idx] == ' ') {
            ++idx;
          }
          step_txt = step_txt.substr(idx);
        }

        const float badge_d = 22.0f * scale;
        const ImVec2 bpos = ImGui::GetCursorScreenPos();
        ImGui::Dummy(ImVec2(badge_d, badge_d));
        ImDrawList* dl = ImGui::GetWindowDrawList();
        const ImVec2 center(bpos.x + badge_d * 0.5f, bpos.y + badge_d * 0.5f);
        dl->AddCircleFilled(center, badge_d * 0.5f, to_u32(c.accent_soft), 18);
        {
          ScopedFont cf(TypeStyle::Caption);
          const std::string num = std::to_string(si + 1U);
          const ImVec2 nsz = ImGui::CalcTextSize(num.c_str());
          dl->AddText(
              ImVec2(std::round(center.x - nsz.x * 0.5f), std::round(center.y - nsz.y * 0.5f)),
              to_u32(c.accent_text), num.c_str());
        }
        ImGui::SameLine(0.0f, 10.0f * scale);
        ImGui::BeginGroup();
        {
          ScopedFont body(TypeStyle::Body);
          ImGui::TextWrapped("%s", step_txt.c_str());
        }
        ImGui::EndGroup();
        if (si + 1U < theory.practice_steps.size()) {
          vspace(6.0f);
        }
      }
      end_card();
    }

    ImGui::Dummy(ImVec2(0.0f, 16.0f * scale));
    ImGui::EndGroup();
  }
  ImGui::EndChild();
  ImGui::PopID();
  return actions;
}

[[nodiscard]] std::string_view badge_label_for_animation(std::string_view anim_id) noexcept {
  if (anim_id == "tech_thumb_under") {
    return "3D GUIDE  \xC2\xB7  THUMB-UNDER CROSSING";
  }
  if (anim_id == "tech_wrist_rotation") {
    return "3D GUIDE  \xC2\xB7  FOREARM ROTATION";
  }
  if (anim_id == "tech_arm_weight_voicing") {
    return "3D GUIDE  \xC2\xB7  ARM-WEIGHT MELODY VOICING";
  }
  if (anim_id == "tech_lh_stride_arc") {
    return "3D GUIDE  \xC2\xB7  LOW LEFT-HAND STRIDE ARC";
  }
  if (anim_id == "tech_relaxed_octaves") {
    return "3D GUIDE  \xC2\xB7  RELAXED OCTAVES & WRIST BOUNCE";
  }
  if (anim_id == "found_hand_arch") {
    return "3D GUIDE  \xC2\xB7  LEVEL FOREARM & CURVED ARCH";
  }
  if (anim_id == "found_legato_touch") {
    return "3D GUIDE  \xC2\xB7  LEGATO OVERLAP vs. STACCATO";
  }
  if (anim_id == "found_syncopated_pedal") {
    return "3D GUIDE  \xC2\xB7  SYNCOPATED SUSTAIN PEDAL";
  }
  return "3D STUDIO LOOP";
}

} // namespace selfano::ui
