#pragma once

#include "core/key_signature.hpp"
#include "core/lesson_engine.hpp"
#include "core/lesson_library.hpp"

#include <cstdint>
#include <vector>

namespace selfano::ui {

[[nodiscard]] core::KeySignature preview_key_for_tier(std::uint8_t tier) noexcept;

// Renders the subtitle, body sections, and Hear & Compare audio cards of a TierChapterGuide.
// Returns any preview playback notes triggered by the user clicking Listen.
[[nodiscard]] std::vector<core::LessonPlaybackNote>
draw_tier_chapter_guide_body(const core::TierChapterGuide& guide, const char* id_prefix,
                             float card_width = 0.0f);

} // namespace selfano::ui
