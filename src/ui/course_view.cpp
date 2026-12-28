#include "ui/course_view.hpp"

#include "core/foundations_engine.hpp"
#include "core/journey_summary.hpp"
#include "core/key_signature.hpp"
#include "core/lesson_engine.hpp"
#include "core/lesson_library.hpp"
#include "core/profile_store.hpp"
#include "core/technique_checkpoints.hpp"
#include "core/weekly_key.hpp"

#include "ui/design_system.hpp"
#include "ui/icons.hpp"
#include "ui/technique_checkpoint_card.hpp"
#include "ui/tier_guide_view.hpp"
#include "ui/widgets.hpp"

#include "imgui.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <format>
#include <numbers>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace selfano::ui {

namespace {

[[nodiscard]] const char* mastery_label(core::LessonMasteryStatus st) noexcept {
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

[[nodiscard]] StatusTone mastery_tone(core::LessonMasteryStatus st) noexcept {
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

[[nodiscard]] const char* freshness_label(core::ConcertFreshness f) noexcept {
  switch (f) {
  case core::ConcertFreshness::Fresh:
    return "Fresh";
  case core::ConcertFreshness::Due:
    return "Due";
  case core::ConcertFreshness::Rusty:
    return "Rusty";
  }
  return "Fresh";
}

[[nodiscard]] StatusTone freshness_tone(core::ConcertFreshness f) noexcept {
  switch (f) {
  case core::ConcertFreshness::Fresh:
    return StatusTone::Success;
  case core::ConcertFreshness::Due:
    return StatusTone::Warning;
  case core::ConcertFreshness::Rusty:
    return StatusTone::Danger;
  }
  return StatusTone::Success;
}

} // namespace

CourseViewActions CourseView::draw(const core::LessonLibrary& library,
                                   const core::UserProfile& profile, std::int64_t today_epoch_day,
                                   const CourseReplayState& replay_state,
                                   std::span<const core::FoundationLessonMeta> unit0_catalog) {
  CourseViewActions actions{};
  const auto& c = colors();
  const float scale = ImGui::GetStyle().FontScaleDpi;
  const core::JourneySummary journey =
      core::compute_journey_summary(profile, library, today_epoch_day);

  if (!last_current_tier_.has_value() || *last_current_tier_ != journey.current_course_tier) {
    expanded_tiers_.insert(journey.current_course_tier);
    last_current_tier_ = journey.current_course_tier;
  }

  if (ImGui::BeginChild("##course_scroll", ImVec2(0.0f, 0.0f))) {
    const float avail_w = ImGui::GetContentRegionAvail().x;
    const float max_w = std::min(1080.0f * scale, std::max(80.0f, avail_w - 6.0f * scale));
    const float left_pad = std::max(0.0f, (avail_w - max_w) * 0.5f);
    ImGui::SetCursorPosX(ImGui::GetCursorPosX() + left_pad);
    const float col_right = ImGui::GetCursorScreenPos().x + max_w;
    ImGui::BeginGroup();
    ImGui::PushItemWidth(max_w);

    // Inline Tier Chapter Guide Reader (if opened)
    if (active_guide_tier_.has_value()) {
      if (const auto* guide = library.find_tier_guide(*active_guide_tier_); guide != nullptr) {
        const float guide_hdr_y = ImGui::GetCursorPosY();
        const float guide_btn_h = 30.0f * scale;
        const float pill_h = status_pill_height();
        if (pill_button("Back to Roadmap##cv_guide_back", ButtonTone::Secondary,
                        IconId::ChevronLeft, 30.0f, 0.0f, true)) {
          active_guide_tier_.reset();
        }
        ImGui::SameLine(0.0f, 12.0f * scale);
        {
          ScopedFont tf(TypeStyle::Title);
          ImGui::SetCursorPosY(guide_hdr_y +
                               std::max(0.0f, (guide_btn_h - ImGui::GetTextLineHeight()) * 0.5f));
          ImGui::TextUnformatted(guide->title.c_str());
        }
        const float read_w = measure_status_pill(guide->reading_time, IconId::None, true);
        if (same_line_or_wrap(read_w, 10.0f)) {
          ImGui::SetCursorPosY(guide_hdr_y + std::max(0.0f, (guide_btn_h - pill_h) * 0.5f));
        }
        status_pill(guide->reading_time, StatusTone::Accent, IconId::None, true);
        ImGui::Dummy(ImVec2(0.0f, 4.0f * scale));
        actions.preview_playback_notes = draw_tier_chapter_guide_body(*guide, "cv", max_w);

        ImGui::PopItemWidth();
        ImGui::EndGroup();
        ImGui::EndChild();
        return actions;
      }
      active_guide_tier_.reset();
    }

    // Header Row: Title + [Roadmap | Concert List] + [Re-run Check-In]
    const float hdr_y = ImGui::GetCursorPosY();
    float title_h = 0.0f;
    {
      ScopedFont lt(TypeStyle::LargeTitle);
      title_h = ImGui::GetTextLineHeight();
      ImGui::TextUnformatted("Course");
    }

    const std::string concert_tab =
        journey.concert_list.empty()
            ? std::string("Concert List")
            : std::format("Concert List ({})", journey.concert_list.size());
    const std::array<std::string_view, 2> kSubTabs{"Roadmap", concert_tab};
    int sub_idx = static_cast<int>(sub_view_);
    const float seg_w = measure_segmented_control(kSubTabs, 248.0f);
    const float checkin_w = measure_pill_button("Re-run Check-In##cv_checkin",
                                                ButtonTone::Secondary, IconId::Sliders, 0.0f, true);
    const float ctrl_h = 32.0f * scale;
    const float ctrl_y = hdr_y + std::max(0.0f, (title_h - ctrl_h) * 0.5f);
    if (ImGui::GetItemRectMax().x + 16.0f * scale + seg_w <= col_right) {
      ImGui::SameLine(0.0f, 16.0f * scale);
      ImGui::SetCursorPosY(ctrl_y);
    }
    if (segmented_control("##course_sub_seg", &sub_idx, kSubTabs, 248.0f, 32.0f)) {
      sub_view_ = static_cast<CourseSubView>(sub_idx);
    }
    if (ImGui::GetItemRectMax().x + 12.0f * scale + checkin_w <= col_right) {
      ImGui::SameLine(0.0f,
                      std::max(12.0f * scale, col_right - ImGui::GetItemRectMax().x - checkin_w));
      ImGui::SetCursorPosY(ctrl_y);
    }
    if (pill_button("Re-run Check-In##cv_checkin", ButtonTone::Secondary, IconId::Sliders, 32.0f,
                    0.0f, true)) {
      last_current_tier_.reset();
      actions.rerun_checkin_requested = true;
    }

    ImGui::Dummy(ImVec2(0.0f, 12.0f * scale));

    // 4-Pillar Journey Strip (reset cached height whenever layout dimensions/zoom change)
    const bool two_by_two = (max_w < 780.0f * scale);
    const int pillar_cols = two_by_two ? 2 : 4;
    const int cache_w = static_cast<int>(std::round(max_w));
    const int cache_scale = static_cast<int>(std::round(scale * 100.0f));
    if (pillar_cols != pillar_cache_cols_ || std::abs(cache_w - pillar_cache_w_) > 4 ||
        cache_scale != pillar_cache_scale_) {
      pillar_min_h_ = 0.0f;
      pillar_cache_cols_ = pillar_cols;
      pillar_cache_w_ = cache_w;
      pillar_cache_scale_ = cache_scale;
    }
    auto draw_pillar_card = [&](const char* id, const char* kicker, const std::string& value,
                                const std::string& detail, ImVec4 val_color, float min_h,
                                float frac, int pip_filled = 0, int pip_total = 0,
                                ImVec4 bar_color = ImVec4(0, 0, 0, 0)) -> float {
      if (min_h > 0.0f) {
        ImGui::SetNextWindowSizeConstraints(ImVec2(0.0f, min_h), ImVec2(1e6f, 1e6f));
      }
      begin_card(id, ImVec2(0.0f, 0.0f), 14.0f, 12.0f, true, true);
      section_kicker(kicker);
      vspace(3.0f);
      {
        ScopedFont tf(TypeStyle::Title);
        ImGui::TextColored(val_color, "%s", value.c_str());
      }
      {
        ScopedFont sf(TypeStyle::Caption);
        ImGui::PushStyleColor(ImGuiCol_Text, c.text_secondary);
        ImGui::TextWrapped("%s", detail.c_str());
        ImGui::PopStyleColor();
      }
      // Pin footer micro-visual to the bottom of the card so all 4 pillars share one baseline
      const float vis_h = 5.0f * scale;
      if (min_h > 0.0f) {
        const float rem = ImGui::GetContentRegionAvail().y - vis_h;
        if (rem > 2.0f * scale) {
          ImGui::SetCursorPosY(ImGui::GetCursorPosY() + rem);
        } else {
          vspace(6.0f);
        }
      } else {
        vspace(8.0f);
      }
      const float bw = ImGui::GetContentRegionAvail().x;
      const ImVec2 p0 = ImGui::GetCursorScreenPos();
      ImGui::Dummy(ImVec2(bw, vis_h));
      ImDrawList* dl = ImGui::GetWindowDrawList();
      const ImVec4 fill_col = (bar_color.w > 0.0f) ? bar_color : c.accent;
      if (pip_total > 0) {
        const float gap = 4.0f * scale;
        const float pw =
            (bw - gap * static_cast<float>(pip_total - 1)) / static_cast<float>(pip_total);
        for (int p = 0; p < pip_total; ++p) {
          const float px = p0.x + static_cast<float>(p) * (pw + gap);
          dl->AddRectFilled(ImVec2(px, p0.y), ImVec2(px + pw, p0.y + vis_h),
                            to_u32(p < pip_filled ? fill_col : c.control_bg), vis_h * 0.5f);
        }
      } else {
        dl->AddRectFilled(p0, ImVec2(p0.x + bw, p0.y + vis_h), to_u32(c.control_bg), vis_h * 0.5f);
        if (frac > 0.0f) {
          const float fw = std::max(vis_h, bw * std::clamp(frac, 0.0f, 1.0f));
          dl->AddRectFilled(p0, ImVec2(p0.x + std::min(bw, fw), p0.y + vis_h), to_u32(fill_col),
                            vis_h * 0.5f);
        }
      }
      end_card();
      return ImGui::GetItemRectSize().y;
    };

    const std::string p1_val = std::format("Level {}", journey.reading_level);
    const std::string p1_det = journey.avg_rt_ms > 0.0
                                   ? std::format("Avg {:.1f}s per note", journey.avg_rt_ms / 1000.0)
                                   : std::string("Independent of course tier");

    const std::string p2_val = std::format("{} / 24", journey.keys_mastered_count);
    const std::string p2_det = journey.keys_mastered_count > 0 ? "Major & minor keys cleared"
                                                               : "Warm up cleanly to master keys";

    const std::string p3_val = (journey.current_course_tier == 0U)
                                   ? std::string("Unit 0")
                                   : std::format("Tier {}", journey.current_course_tier);
    const std::string p3_det =
        std::format("{} / {} lessons completed", journey.completed_lessons, journey.total_lessons);
    const float p3_frac = journey.total_lessons > 0U
                              ? static_cast<float>(journey.completed_lessons) /
                                    static_cast<float>(journey.total_lessons)
                              : 0.0f;

    const std::string p4_val = std::format("{} {}", journey.concert_list.size(),
                                           journey.concert_list.size() == 1U ? "piece" : "pieces");
    const std::string p4_det =
        journey.concert_list.empty()
            ? std::string("Mastered pieces live here")
            : (journey.concert_due_count > 0U
                   ? std::format("{} due for a quick refresh", journey.concert_due_count)
                   : std::string("All repertoire fresh"));

    const float p4_frac =
        journey.concert_list.empty()
            ? 0.0f
            : static_cast<float>(journey.concert_list.size() -
                                 std::min(journey.concert_due_count, journey.concert_list.size())) /
                  static_cast<float>(journey.concert_list.size());

    ImGui::PushStyleVar(ImGuiStyleVar_CellPadding, ImVec2(6.0f * scale, 6.0f * scale));
    const int cols = two_by_two ? 2 : 4;
    if (ImGui::BeginTable("##course_pillars", cols,
                          ImGuiTableFlags_SizingStretchSame | ImGuiTableFlags_NoPadOuterX,
                          ImVec2(max_w, 0.0f))) {
      float max_h = 0.0f;
      ImGui::TableNextRow();
      ImGui::TableSetColumnIndex(0);
      max_h =
          std::max(max_h, draw_pillar_card("##cp_read", "READING LEVEL", p1_val, p1_det,
                                           c.accent_text, pillar_min_h_, 0.0f,
                                           std::clamp(journey.reading_level, 1, 5), 5, c.accent));
      ImGui::TableSetColumnIndex(1);
      {
        if (pillar_min_h_ > 0.0f) {
          ImGui::SetNextWindowSizeConstraints(ImVec2(0.0f, pillar_min_h_), ImVec2(1e6f, 1e6f));
        }
        begin_card("##cp_keys", ImVec2(0.0f, 0.0f), 14.0f, 12.0f, true, true);
        section_kicker("KEYS MASTERED");
        vspace(3.0f);
        const float ring_d = 54.0f * scale;
        const float avail_card_w = ImGui::GetContentRegionAvail().x;
        const bool ring_inline = (avail_card_w >= 175.0f * scale);
        ImGui::BeginGroup();
        {
          ScopedFont tf(TypeStyle::Title);
          ImGui::TextColored(c.text_primary, "%s", p2_val.c_str());
        }
        {
          ScopedFont sf(TypeStyle::Caption);
          ImGui::PushTextWrapPos(
              ImGui::GetCursorPosX() +
              std::max(80.0f * scale,
                       avail_card_w - (ring_inline ? ring_d + 10.0f * scale : 0.0f)));
          ImGui::PushStyleColor(ImGuiCol_Text, c.text_secondary);
          ImGui::TextWrapped("%s", p2_det.c_str());
          ImGui::PopStyleColor();
          ImGui::PopTextWrapPos();
        }
        ImGui::EndGroup();

        if (ring_inline) {
          const float gx = ImGui::GetItemRectMax().x;
          const float card_r = ImGui::GetWindowPos().x + ImGui::GetWindowContentRegionMax().x;
          ImGui::SameLine(0.0f, std::max(8.0f * scale, card_r - gx - ring_d));
        } else {
          vspace(4.0f);
        }

        // Interactive 24-Key Circle-of-Fifths Dual Ring (outer = 12 Major, inner = 12 Minor)
        const ImVec2 rp0 = ImGui::GetCursorScreenPos();
        ImGui::Dummy(ImVec2(ring_d, ring_d));
        const bool ring_hov = ImGui::IsItemHovered();
        ImDrawList* rdl = ImGui::GetWindowDrawList();
        const ImVec2 rcenter(rp0.x + ring_d * 0.5f, rp0.y + ring_d * 0.5f);
        const float r_out = ring_d * 0.44f;
        const float r_in = ring_d * 0.27f;
        const float thick_out = 5.0f * scale;
        const float thick_in = 4.2f * scale;
        constexpr std::array<int, 12> kCircleFifths{0, 1, 2, 3, 4, 5, 6, -5, -4, -3, -2, -1};
        constexpr float kTwoPi = 2.0f * std::numbers::pi_v<float>;
        constexpr float kStep = kTwoPi / 12.0f;
        constexpr float kStartOffset = -std::numbers::pi_v<float> * 0.5f - kStep * 0.5f;
        const float gap_rad = 0.055f;

        std::array<bool, 24> key_mastered{};
        for (const int idx : profile.journey.mastered_key_indices) {
          if (idx >= 0 && idx < 24) {
            key_mastered[static_cast<std::size_t>(idx)] = true;
          }
        }
        auto is_key_mastered = [&](core::KeySignature ks) -> bool {
          if (const auto idx = core::find_weekly_key_index(ks); idx.has_value() && *idx < 24U) {
            return key_mastered[*idx];
          }
          return false;
        };

        for (std::size_t s = 0; s < 12U; ++s) {
          const float a0 = kStartOffset + static_cast<float>(s) * kStep + gap_rad;
          const float a1 = kStartOffset + static_cast<float>(s + 1U) * kStep - gap_rad;
          const core::KeySignature maj_k{.fifths = kCircleFifths[s], .mode = core::Mode::Major};
          const core::KeySignature min_k{.fifths = kCircleFifths[s], .mode = core::Mode::Minor};
          const bool maj_ok = is_key_mastered(maj_k);
          const bool min_ok = is_key_mastered(min_k);

          rdl->PathClear();
          rdl->PathArcTo(rcenter, r_out, a0, a1, 8);
          rdl->PathStroke(to_u32(maj_ok ? c.teal : c.control_bg), ImDrawFlags_None, thick_out);

          rdl->PathClear();
          rdl->PathArcTo(rcenter, r_in, a0, a1, 8);
          rdl->PathStroke(to_u32(min_ok ? c.accent : c.control_bg), ImDrawFlags_None, thick_in);
        }

        if (ring_hov) {
          const ImVec2 m = ImGui::GetMousePos();
          const float dx = m.x - rcenter.x;
          const float dy = m.y - rcenter.y;
          const float dist = std::hypot(dx, dy);
          float ang = std::atan2(dy, dx) - kStartOffset;
          while (ang < 0.0f) {
            ang += kTwoPi;
          }
          while (ang >= kTwoPi) {
            ang -= kTwoPi;
          }
          const std::size_t sector =
              std::min<std::size_t>(11U, static_cast<std::size_t>(ang / kStep));
          const bool inner = (dist < (r_in + r_out) * 0.5f);
          const core::KeySignature ks{.fifths = kCircleFifths[sector],
                                      .mode = inner ? core::Mode::Minor : core::Mode::Major};
          const bool ok = is_key_mastered(ks);
          ImGui::SetTooltip("Circle of Fifths \xC2\xB7 %s (%s)", core::format_key_name(ks).c_str(),
                            ok ? "Mastered" : "Not yet mastered");
        }

        end_card();
        max_h = std::max(max_h, ImGui::GetItemRectSize().y);
      }
      if (two_by_two) {
        ImGui::TableNextRow();
        ImGui::TableSetColumnIndex(0);
      } else {
        ImGui::TableSetColumnIndex(2);
      }
      max_h =
          std::max(max_h, draw_pillar_card("##cp_prog", "COURSE PROGRESS", p3_val, p3_det,
                                           c.text_primary, pillar_min_h_, p3_frac, 0, 0, c.accent));
      ImGui::TableSetColumnIndex(two_by_two ? 1 : 3);
      max_h = std::max(
          max_h, draw_pillar_card("##cp_conc", "CONCERT LIST", p4_val, p4_det,
                                  journey.concert_due_count > 0U ? c.warning_text : c.success_text,
                                  pillar_min_h_, p4_frac, 0, 0,
                                  journey.concert_due_count > 0U ? c.warning : c.success));
      pillar_min_h_ = max_h;
      ImGui::EndTable();
    }
    ImGui::PopStyleVar();

    ImGui::Dummy(ImVec2(0.0f, 14.0f * scale));

    if (sub_view_ == CourseSubView::Roadmap) {
      const float pill_h = status_pill_height();
      // Connected U0 -> T1..T10 Tier Journey Ribbon with per-tier progress rings
      {
        const std::span<const core::FoundationLessonMeta> u0_cat_ribbon =
            unit0_catalog.empty()
                ? std::span<const core::FoundationLessonMeta>(core::default_unit0_catalog())
                : unit0_catalog;
        std::size_t u0_mastered = 0U;
        for (const auto& m : u0_cat_ribbon) {
          if (const auto it = profile.lesson_progress.find(m.id);
              it != profile.lesson_progress.end() &&
              it->second.status == core::LessonMasteryStatus::Mastered) {
            ++u0_mastered;
          }
        }

        struct RibbonNode {
          int tier_id{0};
          std::string label;
          std::string title;
          std::size_t done{0};
          std::size_t total{0};
        };
        std::vector<RibbonNode> nodes;
        nodes.push_back(RibbonNode{
            .tier_id = 0,
            .label = "U0",
            .title = "Unit 0 \xE2\x80\x94 Piano Foundations",
            .done = u0_mastered,
            .total = std::max<std::size_t>(1U, u0_cat_ribbon.size()),
        });
        for (const auto& t : library.tiers()) {
          const auto t_lessons = library.lessons_in_tier(t.tier);
          std::size_t td = 0U;
          for (const auto* sc : t_lessons) {
            if (const auto it = profile.lesson_progress.find(sc->meta.id);
                it != profile.lesson_progress.end() &&
                it->second.status == core::LessonMasteryStatus::Mastered) {
              ++td;
            }
          }
          nodes.push_back(RibbonNode{
              .tier_id = static_cast<int>(t.tier),
              .label = std::format("T{}", t.tier),
              .title = std::format("Tier {} \xE2\x80\x94 {}", t.tier, t.title),
              .done = td,
              .total = std::max<std::size_t>(1U, t_lessons.size()),
          });
        }

        begin_card("##cv_journey_ribbon", ImVec2(max_w, 0.0f), 10.0f, 12.0f, true, false);
        const float r_row_y = ImGui::GetCursorPosY();
        const float node_d = 34.0f * scale;
        ImGui::SetCursorPosY(row_center_y(r_row_y, node_d, 26.0f * scale));
        if (pill_button("All##cv_tf_all",
                        tier_filter_ == -1 ? ButtonTone::Primary : ButtonTone::Secondary,
                        IconId::None, 26.0f, 44.0f, true)) {
          tier_filter_ = -1;
        }
        ImGui::SameLine(0.0f, 10.0f * scale);
        ImGui::SetCursorPosY(r_row_y);

        const float ribbon_w = std::max(120.0f * scale, ImGui::GetContentRegionAvail().x);
        const ImVec2 rp0 = ImGui::GetCursorScreenPos();
        const float ribbon_h = node_d + 10.0f * scale;
        ImGui::Dummy(ImVec2(ribbon_w, ribbon_h));
        ImDrawList* dl = ImGui::GetWindowDrawList();
        const float cy = rp0.y + node_d * 0.5f;
        const float r = std::min(
            node_d * 0.44f, (ribbon_w / std::max(1.0f, static_cast<float>(nodes.size()))) * 0.40f);
        const float step_x = (nodes.size() > 1U) ? (ribbon_w - r * 2.0f - 4.0f * scale) /
                                                       static_cast<float>(nodes.size() - 1U)
                                                 : 0.0f;

        // Track connecting all tier nodes
        if (nodes.size() > 1U) {
          const float first_x = rp0.x + r + 2.0f * scale;
          const float last_x = first_x + step_x * static_cast<float>(nodes.size() - 1U);
          dl->AddLine(ImVec2(first_x, cy), ImVec2(last_x, cy), to_u32(c.hairline_strong),
                      2.0f * scale);
        }

        {
          ScopedFont cf(TypeStyle::Caption);
          for (std::size_t ni = 0; ni < nodes.size(); ++ni) {
            const auto& nd = nodes[ni];
            const float cx = rp0.x + r + 2.0f * scale + static_cast<float>(ni) * step_x;
            const ImVec2 center(cx, cy);
            const ImVec2 h0(cx - r - 2.0f * scale, cy - r - 2.0f * scale);
            const ImVec2 h1(cx + r + 2.0f * scale, cy + r + 2.0f * scale);
            const bool sel = (tier_filter_ == nd.tier_id);
            const bool is_cur =
                (static_cast<std::uint8_t>(nd.tier_id) == journey.current_course_tier);
            const bool hov = ImGui::IsMouseHoveringRect(h0, h1);
            if (hov) {
              ImGui::SetMouseCursor(ImGuiMouseCursor_Hand);
              ImGui::SetTooltip("%s (%zu/%zu mastered)", nd.title.c_str(), nd.done, nd.total);
              if (ImGui::IsMouseClicked(ImGuiMouseButton_Left)) {
                tier_filter_ = nd.tier_id;
                expanded_tiers_.insert(static_cast<std::uint8_t>(nd.tier_id));
              }
            }

            const float frac = static_cast<float>(nd.done) / static_cast<float>(nd.total);
            dl->AddCircleFilled(
                center, r, to_u32(sel ? c.accent : (hov ? c.control_hover_bg : c.card_bg)), 20);
            progress_ring(dl, center, r, 2.8f * scale, frac, to_u32(c.control_bg),
                          to_u32(frac >= 0.999f ? c.success : (sel ? c.text_on_accent : c.accent)));
            if (is_cur) {
              dl->AddCircleFilled(ImVec2(cx, cy + r + 5.0f * scale), 2.3f * scale, to_u32(c.accent),
                                  10);
            }
            const ImVec2 lsz = ImGui::CalcTextSize(nd.label.c_str());
            dl->AddText(ImVec2(std::round(cx - lsz.x * 0.5f), std::round(cy - lsz.y * 0.5f)),
                        to_u32(sel ? c.text_on_accent : c.text_primary), nd.label.c_str());
          }
        }
        end_card();
      }
      ImGui::Dummy(ImVec2(0.0f, 10.0f * scale));

      // Collapsible Unit 0 — Piano Foundations (0/6) at top of Roadmap
      if (tier_filter_ == -1 || tier_filter_ == 0) {
        const std::span<const core::FoundationLessonMeta> u0_catalog =
            unit0_catalog.empty()
                ? std::span<const core::FoundationLessonMeta>(core::default_unit0_catalog())
                : unit0_catalog;
        std::size_t u0_done = 0U;
        for (const auto& m : u0_catalog) {
          if (const auto it = profile.lesson_progress.find(m.id);
              it != profile.lesson_progress.end() &&
              it->second.status == core::LessonMasteryStatus::Mastered) {
            ++u0_done;
          }
        }
        const bool u0_expanded = (tier_filter_ == 0) || expanded_tiers_.contains(0U);
        begin_card("##cv_unit0", ImVec2(max_w, 0.0f), 14.0f, 12.0f, true, true);
        const float u0_hdr_y = ImGui::GetCursorPosY();
        const float tog_h = 26.0f * scale;
        if (icon_button("##cv_tog_u0", u0_expanded ? IconId::ChevronDown : IconId::ChevronRight,
                        u0_expanded ? "Collapse Unit 0" : "Expand Unit 0", false, 26.0f,
                        ButtonTone::Ghost)) {
          if (expanded_tiers_.contains(0U)) {
            expanded_tiers_.erase(0U);
          } else {
            expanded_tiers_.insert(0U);
          }
        }
        ImGui::SameLine(0.0f, 8.0f * scale);
        {
          ScopedFont hf(TypeStyle::Headline);
          ImGui::SetCursorPosY(u0_hdr_y +
                               std::max(0.0f, (tog_h - ImGui::GetTextLineHeight()) * 0.5f));
          ImGui::TextUnformatted("Unit 0 \xE2\x80\x94 Piano Foundations");
        }
        ImGui::SameLine(0.0f, 8.0f * scale);
        ImGui::SetCursorPosY(u0_hdr_y + std::max(0.0f, (tog_h - pill_h) * 0.5f));
        status_pill(std::format("{} / 6", u0_done),
                    u0_done == 6U ? StatusTone::Success : StatusTone::Neutral);
        ensure_cursor_y(u0_hdr_y + tog_h);
        {
          ScopedFont cf(TypeStyle::Caption);
          ImGui::SetCursorPosX(ImGui::GetCursorPosX() + 34.0f * scale);
          text_wrapped_colored(
              c.text_secondary,
              "Day-1 posture, 3 landmarks, pulse, accidentals, finger legato & pedal");
        }
        if (u0_expanded) {
          hairline_separator(8.0f);
          for (std::size_t ui = 0; ui < u0_catalog.size(); ++ui) {
            const auto& m = u0_catalog[ui];
            const auto pit = profile.lesson_progress.find(m.id);
            const bool mastered = (pit != profile.lesson_progress.end() &&
                                   pit->second.status == core::LessonMasteryStatus::Mastered);
            const bool pinned = std::ranges::find(profile.onboarding.pinned_refresher_ids, m.id) !=
                                profile.onboarding.pinned_refresher_ids.end();
            ImGui::PushID(m.id.c_str());
            const float r_y = ImGui::GetCursorPosY();
            const float r_h = 28.0f * scale;
            const std::string btn = std::format("Open##cv_u0_{}", ui);
            const ButtonTone u0_tone = pinned ? ButtonTone::Primary : ButtonTone::Secondary;
            const float btn_w =
                measure_pill_button(btn.c_str(), u0_tone, IconId::ChevronRight, 0.0f, true);
            const float left_max_w = std::max(
                180.0f * scale, content_right_x() - ImGui::GetCursorPosX() - btn_w - 16.0f * scale);
            ImGui::BeginGroup();
            {
              const float line1_y = ImGui::GetCursorPosY();
              ImGui::SetCursorPosY(row_center_y(line1_y, pill_h, pill_h));
              status_pill(mastered ? "Mastered" : (pinned ? "Pinned" : "New"),
                          mastered ? StatusTone::Success
                                   : (pinned ? StatusTone::Warning : StatusTone::Neutral),
                          IconId::None, true);
              ImGui::SameLine(0.0f, 10.0f * scale);
              ScopedFont hf(TypeStyle::Headline);
              ImGui::SetCursorPosY(row_center_y(line1_y, pill_h, ImGui::GetTextLineHeight()));
              ImGui::TextUnformatted(m.title.c_str());
            }
            {
              ScopedFont sf(TypeStyle::Caption);
              ImGui::PushTextWrapPos(ImGui::GetCursorPosX() + left_max_w);
              text_wrapped_colored(c.text_secondary, std::format("{}  \xC2\xB7  ~{} min",
                                                                 m.subtitle, m.estimated_minutes));
              ImGui::PopTextWrapPos();
            }
            ImGui::EndGroup();
            const float grp_h = ImGui::GetItemRectSize().y;
            if (place_right_aligned_or_wrap(btn_w, 12.0f)) {
              ImGui::SetCursorPosY(row_center_y(r_y, std::max(grp_h, r_h), r_h));
            }
            if (pill_button(btn.c_str(), u0_tone, IconId::ChevronRight, 28.0f, 0.0f, true, nullptr,
                            true)) {
              actions.open_lesson_id = m.id;
            }
            ensure_cursor_y(r_y + std::max(grp_h, r_h));
            if (ui + 1U < u0_catalog.size()) {
              hairline_separator(6.0f);
            }
            ImGui::PopID();
          }
        }
        end_card();
        ImGui::Dummy(ImVec2(0.0f, 8.0f * scale));
      }

      // Collapsible Tiers (Zero locked tiers; current tier expanded by default)
      for (const auto& tier : library.tiers()) {
        if (tier_filter_ >= 0 && tier.tier != static_cast<std::uint8_t>(tier_filter_)) {
          continue;
        }
        const auto lessons = library.lessons_in_tier(tier.tier);
        if (lessons.empty()) {
          continue;
        }

        std::size_t mastered_in_tier = 0U;
        for (const auto* l : lessons) {
          if (const auto it = profile.lesson_progress.find(l->meta.id);
              it != profile.lesson_progress.end() &&
              it->second.status == core::LessonMasteryStatus::Mastered) {
            ++mastered_in_tier;
          }
        }

        const bool expanded = (tier_filter_ >= 0) || expanded_tiers_.contains(tier.tier);
        const bool is_current_tier = (tier.tier == journey.current_course_tier);
        const std::string tier_card_id = std::format("##cv_tier_{}", tier.tier);
        begin_card(tier_card_id.c_str(), ImVec2(max_w, 0.0f), 14.0f, 12.0f, true, true,
                   is_current_tier);

        // Tier Header Row
        const float th_y = ImGui::GetCursorPosY();
        const float th_h = 26.0f * scale;
        const std::string tog_id = std::format("##cv_tog_{}", tier.tier);
        if (icon_button(tog_id.c_str(), expanded ? IconId::ChevronDown : IconId::ChevronRight,
                        expanded ? "Collapse tier" : "Expand tier", false, 26.0f,
                        ButtonTone::Ghost)) {
          if (expanded_tiers_.contains(tier.tier)) {
            expanded_tiers_.erase(tier.tier);
          } else {
            expanded_tiers_.insert(tier.tier);
          }
        }
        ImGui::SameLine(0.0f, 8.0f * scale);
        {
          // Normalize ASCII " - " separator to typographic em-dash " — " for editorial polish
          std::string display_title = tier.title;
          if (const std::size_t dash_pos = display_title.find(" - ");
              dash_pos != std::string::npos) {
            display_title.replace(dash_pos, 3U, " \xE2\x80\x94 ");
          }
          ScopedFont hf(TypeStyle::Headline);
          ImGui::SetCursorPosY(row_center_y(th_y, th_h, ImGui::GetTextLineHeight()));
          ImGui::TextUnformatted(display_title.c_str());
        }
        ImGui::SameLine(0.0f, 8.0f * scale);
        ImGui::SetCursorPosY(row_center_y(th_y, th_h, pill_h));
        status_pill(std::format("{} / {}", mastered_in_tier, lessons.size()),
                    mastered_in_tier == lessons.size() ? StatusTone::Success : StatusTone::Neutral);

        if (library.find_tier_guide(tier.tier) != nullptr) {
          const std::string gb = std::format("Tier Guide##cv_tg_{}", tier.tier);
          const float gw =
              measure_pill_button(gb.c_str(), ButtonTone::SoftAccent, IconId::Eye, 0.0f, true);
          if (place_right_aligned_or_wrap(gw, 8.0f)) {
            ImGui::SetCursorPosY(th_y);
          }
          if (pill_button(gb.c_str(), ButtonTone::SoftAccent, IconId::Eye, 26.0f, 0.0f, true)) {
            active_guide_tier_ = tier.tier;
          }
        } else {
          ensure_cursor_y(th_y + th_h);
        }
        {
          ScopedFont cf(TypeStyle::Caption);
          ImGui::SetCursorPosX(ImGui::GetCursorPosX() + 34.0f * scale);
          text_wrapped_colored(c.text_secondary,
                               std::format("{}  \xC2\xB7  {}", tier.subtitle, tier.focus));
        }

        if (expanded) {
          hairline_separator(8.0f);
          for (std::size_t li = 0; li < lessons.size(); ++li) {
            const auto* lesson = lessons[li];
            const auto pit = profile.lesson_progress.find(lesson->meta.id);
            const core::LessonProgress prog =
                (pit != profile.lesson_progress.end()) ? pit->second : core::LessonProgress{};
            const auto eff_st = core::effective_mastery_status(prog, today_epoch_day);
            const bool is_active = (lesson->meta.id == profile.active_lesson_id);

            const std::string row_id = std::format("##cv_lrow_{}", lesson->meta.id);
            ImGui::PushID(row_id.c_str());
            const float lr_y = ImGui::GetCursorPosY();
            const float lr_h = 28.0f * scale;
            const std::string open_lbl = is_active
                                             ? std::format("Continue##cv_open_{}", lesson->meta.id)
                                             : std::format("Open##cv_open_{}", lesson->meta.id);
            const ButtonTone open_tone = is_active ? ButtonTone::Primary : ButtonTone::Secondary;
            const IconId open_icon = is_active ? IconId::Play : IconId::ChevronRight;
            const float btn_w =
                measure_pill_button(open_lbl.c_str(), open_tone, open_icon, 0.0f, true);
            const float left_max_w = std::max(
                180.0f * scale, content_right_x() - ImGui::GetCursorPosX() - btn_w - 16.0f * scale);

            ImGui::BeginGroup();
            {
              const float line1_y = ImGui::GetCursorPosY();
              if (is_active) {
                status_pill("Current", StatusTone::Accent, IconId::Play);
                if (eff_st != core::LessonMasteryStatus::New) {
                  ImGui::SameLine(0.0f, 6.0f * scale);
                  status_pill(mastery_label(eff_st), mastery_tone(eff_st), IconId::None, true);
                }
              } else {
                status_pill(mastery_label(eff_st), mastery_tone(eff_st), IconId::None, true);
              }
              ImGui::SameLine(0.0f, 10.0f * scale);
              ScopedFont hf(TypeStyle::Headline);
              ImGui::SetCursorPosY(row_center_y(line1_y, pill_h, ImGui::GetTextLineHeight()));
              ImGui::TextUnformatted(lesson->meta.title.c_str());
            }
            {
              ScopedFont sf(TypeStyle::Caption);
              ImGui::PushTextWrapPos(ImGui::GetCursorPosX() + left_max_w);
              text_wrapped_colored(
                  c.text_secondary,
                  std::format(
                      "{}  \xC2\xB7  {}  \xC2\xB7  {}/{}  \xC2\xB7  {:.0f} BPM  \xC2\xB7  {} {}",
                      lesson->meta.composer_source, core::format_key_name(lesson->meta.key),
                      lesson->meta.time_signature.numerator,
                      lesson->meta.time_signature.denominator, lesson->meta.target_bpm,
                      lesson->measures.size(), lesson->measures.size() == 1U ? "bar" : "bars"));
              ImGui::PopTextWrapPos();
            }
            ImGui::EndGroup();
            const float grp_h = ImGui::GetItemRectSize().y;

            if (place_right_aligned_or_wrap(btn_w, 12.0f)) {
              ImGui::SetCursorPosY(row_center_y(lr_y, std::max(grp_h, lr_h), lr_h));
            }
            if (pill_button(open_lbl.c_str(), open_tone, open_icon, 28.0f, 0.0f, true, nullptr,
                            !is_active)) {
              actions.open_lesson_id = lesson->meta.id;
            }
            ensure_cursor_y(lr_y + std::max(grp_h, lr_h));

            if (li + 1U < lessons.size()) {
              hairline_separator(6.0f);
            }
            ImGui::PopID();
          }
        }
        end_card();
        ImGui::Dummy(ImVec2(0.0f, 8.0f * scale));
      }

      // Revisit Physical Technique Checkpoints (Phase 47 Slice 47.2)
      const auto& all_cps = core::all_technique_checkpoints();
      if (!all_cps.empty()) {
        ImGui::Dummy(ImVec2(0.0f, 6.0f * scale));
        begin_card("##cv_tech_cps", ImVec2(max_w, 0.0f), 14.0f, 12.0f, true, true);
        const float cp_y = ImGui::GetCursorPosY();
        const float cp_h = 26.0f * scale;
        {
          ScopedFont cf(TypeStyle::Caption);
          ImGui::SetCursorPosY(cp_y + std::max(0.0f, (cp_h - ImGui::GetTextLineHeight()) * 0.5f));
        }
        section_kicker("PHYSICAL TECHNIQUE CHECKPOINTS");
        const std::string viewed_lbl = std::format(
            "{}/{} viewed", profile.journey.seen_technique_checkpoints.size(), all_cps.size());
        if (same_line_or_wrap(measure_status_pill(viewed_lbl), 10.0f)) {
          ImGui::SetCursorPosY(cp_y + std::max(0.0f, (cp_h - pill_h) * 0.5f));
        }
        status_pill(viewed_lbl, StatusTone::Neutral);
        const char* cp_btn = checkpoints_expanded_ ? "Hide##cv_cp_tog" : "Revisit##cv_cp_tog";
        const float tog_w =
            measure_pill_button(cp_btn, ButtonTone::Secondary, IconId::Eye, 0.0f, true);
        if (place_right_aligned_or_wrap(tog_w, 10.0f)) {
          ImGui::SetCursorPosY(cp_y);
        }
        if (pill_button(cp_btn, ButtonTone::Secondary, IconId::Eye, 26.0f, 0.0f, true)) {
          checkpoints_expanded_ = !checkpoints_expanded_;
        }
        if (checkpoints_expanded_) {
          ImGui::Dummy(ImVec2(0.0f, 8.0f * scale));
          const float inner_w = ImGui::GetContentRegionAvail().x;
          for (const auto& cp : all_cps) {
            (void)draw_technique_checkpoint_card(cp, inner_w, false, false);
            ImGui::Dummy(ImVec2(0.0f, 8.0f * scale));
          }
        }
        end_card();
      }
    } else {
      // Concert List Sub-View
      const float pill_h = status_pill_height();
      if (replay_state.is_replaying) {
        auto fmt_mmss = [](double ms) {
          const int sec = std::max(0, static_cast<int>(ms / 1000.0));
          return std::format("{}:{:02d}", sec / 60, sec % 60);
        };
        begin_card("##cv_replay_bar", ImVec2(max_w, 0.0f), 12.0f, 10.0f, true, true);
        const float rb_y = ImGui::GetCursorPosY();
        const float rb_h = 28.0f * scale;
        ImGui::SetCursorPosY(rb_y + std::max(0.0f, (rb_h - pill_h) * 0.5f));
        status_pill("Playing Saved Take", StatusTone::Success, IconId::Headphones, true);
        ImGui::SameLine(0.0f, 10.0f * scale);
        {
          ScopedFont hf(TypeStyle::Headline);
          ImGui::SetCursorPosY(rb_y + std::max(0.0f, (rb_h - ImGui::GetTextLineHeight()) * 0.5f));
          ImGui::Text("%s  (%s / %s)",
                      replay_state.lesson_title.empty() ? "Last Take"
                                                        : replay_state.lesson_title.c_str(),
                      fmt_mmss(replay_state.elapsed_ms).c_str(),
                      fmt_mmss(replay_state.duration_ms).c_str());
        }
        const float stop_w = measure_pill_button("Stop Take##cv_stop_take", ButtonTone::Destructive,
                                                 IconId::Stop, 0.0f, true);
        if (place_right_aligned_or_wrap(stop_w, 10.0f)) {
          ImGui::SetCursorPosY(rb_y);
        }
        if (pill_button("Stop Take##cv_stop_take", ButtonTone::Destructive, IconId::Stop, 28.0f,
                        0.0f, true)) {
          actions.stop_take_replay = true;
        }
        const float frac = replay_state.duration_ms > 0.0
                               ? static_cast<float>(std::clamp(
                                     replay_state.elapsed_ms / replay_state.duration_ms, 0.0, 1.0))
                               : 0.0f;
        ImGui::Dummy(ImVec2(0.0f, 6.0f * scale));
        const float pw = ImGui::GetContentRegionAvail().x;
        const float ph = 5.0f * scale;
        const ImVec2 pp0 = ImGui::GetCursorScreenPos();
        ImGui::Dummy(ImVec2(pw, ph));
        ImDrawList* dl = ImGui::GetWindowDrawList();
        dl->AddRectFilled(pp0, ImVec2(pp0.x + pw, pp0.y + ph), to_u32(c.control_bg), ph * 0.5f);
        dl->AddRectFilled(pp0, ImVec2(pp0.x + pw * frac, pp0.y + ph), to_u32(c.success), ph * 0.5f);
        end_card();
        ImGui::Dummy(ImVec2(0.0f, 10.0f * scale));
      }
      if (journey.concert_list.empty()) {
        begin_card("##cv_concert_empty", ImVec2(max_w, 0.0f), 22.0f, 16.0f, true, true);
        {
          ScopedFont tf(TypeStyle::Title);
          ImGui::TextUnformatted("Your Concert List grows as you master pieces");
        }
        ImGui::Dummy(ImVec2(0.0f, 4.0f * scale));
        {
          ScopedFont bf(TypeStyle::Body);
          text_wrapped_colored(
              c.text_secondary,
              "Every Course lesson or personal piece you master appears here with its memory "
              "freshness so you never forget music you worked hard to learn.");
        }
        ImGui::Dummy(ImVec2(0.0f, 12.0f * scale));
        if (pill_button("Open Current Lesson##cv_empty_cta", ButtonTone::Primary, IconId::Play,
                        36.0f, 0.0f, true)) {
          actions.open_lesson_id = profile.active_lesson_id;
        }
        end_card();
      } else {
        section_kicker(std::format("PLAYABLE REPERTOIRE  \xC2\xB7  {} {}",
                                   journey.concert_list.size(),
                                   journey.concert_list.size() == 1U ? "PIECE" : "PIECES")
                           .c_str());
        ImGui::Dummy(ImVec2(0.0f, 6.0f * scale));
        for (const auto& item : journey.concert_list) {
          const std::string cid = std::format("##cv_conc_{}", item.lesson_id);
          begin_card(cid.c_str(), ImVec2(max_w, 0.0f), 14.0f, 12.0f, true, true);

          // Row 1: Title + Composer/Metadata lead the card cleanly
          {
            ScopedFont hf(TypeStyle::Headline);
            ImGui::TextWrapped("%s", item.title.c_str());
          }
          {
            ScopedFont sf(TypeStyle::Caption);
            const std::string days_txt =
                item.days_since_practiced == 0
                    ? std::string("Practiced today")
                    : std::format("{}d since last played", item.days_since_practiced);
            text_wrapped_colored(c.text_secondary,
                                 std::format("{}  \xC2\xB7  {}  \xC2\xB7  {:.0f} BPM  \xC2\xB7  {}",
                                             item.composer_source, item.key_name,
                                             item.best_clean_bpm, days_txt));
          }

          ImGui::Dummy(ImVec2(0.0f, 6.0f * scale));

          // Row 2: Status pills + trailing actions
          const float cr_y = ImGui::GetCursorPosY();
          const float cr_h = 28.0f * scale;
          const float cp_y = cr_y + std::max(0.0f, (cr_h - pill_h) * 0.5f);
          ImGui::SetCursorPosY(cp_y);
          status_pill(freshness_label(item.freshness), freshness_tone(item.freshness), IconId::None,
                      true);
          ImGui::SameLine(0.0f, 6.0f * scale);
          ImGui::SetCursorPosY(cp_y);
          status_pill(item.is_imported ? std::string("My Pieces")
                                       : (item.tier == 0U ? std::string("Unit 0")
                                                          : std::format("Tier {}", item.tier)),
                      StatusTone::Neutral);

          const auto lp_it = profile.lesson_progress.find(item.lesson_id);
          const bool has_take =
              (lp_it != profile.lesson_progress.end() && lp_it->second.last_recorded_epoch_day > 0);

          const std::string mem_btn = std::format("Play from Memory##cv_mem_{}", item.lesson_id);
          const std::string rec_btn = std::format("Record Take##cv_rec_{}", item.lesson_id);
          const std::string play_btn = std::format("Play Last Take##cv_ptk_{}", item.lesson_id);
          const std::string prac_btn = std::format("Practice##cv_prac_{}", item.lesson_id);
          const float b1_w =
              measure_pill_button(mem_btn.c_str(), ButtonTone::Primary, IconId::Play, 0.0f, true);
          const float b2_w = measure_pill_button(rec_btn.c_str(), ButtonTone::SoftAccent,
                                                 IconId::Record, 0.0f, true);
          const float b3_w = has_take ? measure_pill_button(play_btn.c_str(), ButtonTone::Secondary,
                                                            IconId::Headphones, 0.0f, true)
                                      : 0.0f;
          const float b4_w = measure_pill_button(prac_btn.c_str(), ButtonTone::Secondary,
                                                 IconId::None, 0.0f, true);
          const float gap_w = 6.0f * scale;
          const float total_act_w =
              b1_w + gap_w + b2_w + (has_take ? (gap_w + b3_w) : 0.0f) + gap_w + b4_w;
          if (place_right_aligned_or_wrap(total_act_w, 12.0f)) {
            ImGui::SetCursorPosY(cr_y);
          } else {
            ImGui::Dummy(ImVec2(0.0f, 4.0f * scale));
          }
          const float act_y = ImGui::GetCursorPosY();

          if (pill_button(mem_btn.c_str(), ButtonTone::Primary, IconId::Play, 28.0f, 0.0f, true)) {
            actions.play_from_memory = {item.lesson_id, item.linked_srs_card_id};
          }
          if (same_line_or_wrap(b2_w, 6.0f)) {
            ImGui::SetCursorPosY(act_y);
          }
          if (pill_button(rec_btn.c_str(), ButtonTone::SoftAccent, IconId::Record, 28.0f, 0.0f,
                          true)) {
            actions.record_take_lesson_id = item.lesson_id;
          }
          if (has_take) {
            if (same_line_or_wrap(b3_w, 6.0f)) {
              ImGui::SetCursorPosY(act_y);
            }
            if (pill_button(play_btn.c_str(), ButtonTone::Secondary, IconId::Headphones, 28.0f,
                            0.0f, true)) {
              actions.play_last_take_lesson_id = item.lesson_id;
            }
          }
          if (same_line_or_wrap(b4_w, 6.0f)) {
            ImGui::SetCursorPosY(act_y);
          }
          if (pill_button(prac_btn.c_str(), ButtonTone::Secondary, IconId::None, 28.0f, 0.0f,
                          true)) {
            actions.open_lesson_id = item.lesson_id;
          }
          end_card();
          ImGui::Dummy(ImVec2(0.0f, 8.0f * scale));
        }
      }
    }

    ImGui::PopItemWidth();
    ImGui::EndGroup();
  }
  ImGui::EndChild();
  return actions;
}

} // namespace selfano::ui
