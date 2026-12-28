#include "ui/tier_guide_view.hpp"

#include "core/key_signature.hpp"
#include "core/lesson_engine.hpp"
#include "core/lesson_library.hpp"
#include "core/theory_glossary.hpp"

#include "ui/design_system.hpp"
#include "ui/icons.hpp"
#include "ui/pedagogy_diagrams.hpp"
#include "ui/widgets.hpp"

#include "imgui.h"

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <format>
#include <span>
#include <string>
#include <vector>

namespace selfano::ui {

core::KeySignature preview_key_for_tier(std::uint8_t tier) noexcept {
  switch (tier) {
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
}

std::vector<core::LessonPlaybackNote>
draw_tier_chapter_guide_body(const core::TierChapterGuide& guide, const char* id_prefix,
                             float card_width) {
  std::vector<core::LessonPlaybackNote> preview_notes;
  const auto& c = colors();
  const float scale = ImGui::GetStyle().FontScaleDpi;
  const float pad = (card_width > 0.0f) ? 16.0f : 14.0f;
  const float rounding = (card_width > 0.0f) ? 14.0f : 12.0f;

  {
    ScopedFont sf(TypeStyle::Body);
    text_wrapped_colored(c.text_secondary, guide.subtitle);
  }
  ImGui::Dummy(ImVec2(0.0f, 10.0f * scale));

  for (std::size_t si = 0; si < guide.sections.size(); ++si) {
    const auto& sec = guide.sections[si];
    const std::string cid = std::format("##{}_gsec_{}", id_prefix, si);
    begin_card(cid.c_str(), ImVec2(card_width, 0.0f), pad, rounding, true, true);
    {
      ScopedFont hf(TypeStyle::Headline);
      ImGui::TextWrapped("%s", sec.heading.c_str());
    }
    ImGui::Dummy(ImVec2(0.0f, 4.0f * scale));
    {
      ScopedFont bf(TypeStyle::Body);
      ImGui::TextWrapped("%s", sec.body.c_str());
    }
    end_card();
    ImGui::Dummy(ImVec2(0.0f, 8.0f * scale));
  }

  if (!guide.audio_examples.empty()) {
    const std::string audio_cid = std::format("##{}_gaudio", id_prefix);
    begin_card(audio_cid.c_str(), ImVec2(card_width, 0.0f), pad, rounding, true, true);
    section_kicker("HEAR & COMPARE");
    ImGui::Dummy(ImVec2(0.0f, 6.0f * scale));
    const auto pkey = preview_key_for_tier(guide.tier);
    for (std::size_t ei = 0; ei < guide.audio_examples.size(); ++ei) {
      const auto& ex = guide.audio_examples[ei];
      const std::string btn = std::format("Listen##{}_gex_{}", id_prefix, ei);
      if (pill_button(btn.c_str(), ButtonTone::SoftAccent, IconId::VolumeOn, 28.0f, 88.0f, true)) {
        preview_notes = core::build_chord_sequence_preview(ex.chords, pkey, 780.0);
      }
      ImGui::SameLine(0.0f, 12.0f * scale);
      ImGui::BeginGroup();
      {
        ScopedFont hf(TypeStyle::Headline);
        const std::string lbl = prettify_arrows(ex.label);
        ImGui::TextWrapped("%s", lbl.c_str());
      }
      if (!ex.caption.empty()) {
        ScopedFont sf(TypeStyle::Subheadline);
        text_wrapped_colored(c.text_secondary, prettify_arrows(ex.caption));
      }
      ImGui::EndGroup();
      if (ex.chords.size() >= 2U) {
        vspace(6.0f);
        const float arc_w = std::max(80.0f, ImGui::GetContentRegionAvail().x);
        const std::string arc_id = std::format("##{}_garc_{}", id_prefix, ei);
        if (const auto clicked_ch = draw_harmonic_arc_strip(arc_id.c_str(), arc_w, ex.chords, pkey);
            clicked_ch.has_value() && *clicked_ch < ex.chords.size()) {
          const std::span<const std::string> one_chord(&ex.chords[*clicked_ch], 1U);
          preview_notes = core::build_chord_sequence_preview(one_chord, pkey, 850.0);
        }
      }
      if (ei + 1U < guide.audio_examples.size()) {
        hairline_separator(6.0f);
      }
    }
    end_card();
  }

  return preview_notes;
}

} // namespace selfano::ui
