#include "core/journey_summary.hpp"

#include "core/foundations_engine.hpp"
#include "core/key_signature.hpp"
#include "core/lesson_engine.hpp"
#include "core/lesson_library.hpp"
#include "core/profile_store.hpp"
#include "core/weekly_key.hpp"

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <set>
#include <string>
#include <unordered_map>
#include <utility>

namespace selfano::core {

namespace {

[[nodiscard]] ConcertFreshness compute_freshness(const LessonProgress& lp,
                                                 std::int64_t today_epoch_day) noexcept {
  if (lp.review_due_epoch_day > 0) {
    const std::int64_t overdue = today_epoch_day - lp.review_due_epoch_day;
    if (overdue <= 0) {
      return ConcertFreshness::Fresh;
    }
    if (overdue <= 7) {
      return ConcertFreshness::Due;
    }
    return ConcertFreshness::Rusty;
  }

  if (lp.last_practiced_epoch_day <= 0) {
    return ConcertFreshness::Fresh;
  }
  const std::int64_t days =
      std::max<std::int64_t>(0, today_epoch_day - lp.last_practiced_epoch_day);
  if (days <= 7) {
    return ConcertFreshness::Fresh;
  }
  if (days <= 21) {
    return ConcertFreshness::Due;
  }
  return ConcertFreshness::Rusty;
}

[[nodiscard]] int freshness_sort_rank(ConcertFreshness f) noexcept {
  switch (f) {
  case ConcertFreshness::Rusty:
    return 0;
  case ConcertFreshness::Due:
    return 1;
  case ConcertFreshness::Fresh:
    return 2;
  }
  return 2;
}

} // namespace

JourneySummary compute_journey_summary(const UserProfile& profile, const LessonLibrary& library,
                                       std::int64_t today_epoch_day) {
  JourneySummary out{};

  // Pillar 1: Independent Reading Level + flashcard reaction time trend
  out.reading_level = std::clamp(profile.onboarding.reading_level, 1, 5);
  double rt_sum = 0.0;
  std::size_t rt_count = 0U;
  for (const auto& [shape_id, tel] : profile.flashcard_telemetry) {
    (void)shape_id;
    if (tel.attempts > 0U && tel.ema_reaction_ms > 0.0) {
      rt_sum += tel.ema_reaction_ms;
      ++rt_count;
    }
  }
  if (rt_count > 0U) {
    out.avg_rt_ms = rt_sum / static_cast<double>(rt_count);
  }

  // Pillar 2: Keys Mastered (0..24)
  std::set<int> valid_keys;
  for (const int idx : profile.journey.mastered_key_indices) {
    if (idx >= 0 && idx < static_cast<int>(kWeeklyKeyCycle.size())) {
      valid_keys.insert(idx);
    }
  }
  out.keys_mastered_count = static_cast<int>(valid_keys.size());
  out.mastered_key_names.reserve(valid_keys.size());
  for (const int idx : valid_keys) {
    out.mastered_key_names.push_back(format_key_name(weekly_key_at(static_cast<std::size_t>(idx))));
  }

  // Pillar 3: Course Progress (built-in lessons across Unit 0 + Tiers 1..10)
  const auto built_in = library.built_in_lessons();
  out.total_lessons = built_in.size();
  std::optional<std::uint8_t> first_unmastered_tier;
  std::uint8_t max_tier = 1U;
  for (const auto* lesson : built_in) {
    if (lesson == nullptr) {
      continue;
    }
    max_tier = std::max(max_tier, lesson->meta.tier);
    const auto it = profile.lesson_progress.find(lesson->meta.id);
    const bool mastered =
        (it != profile.lesson_progress.end() && it->second.status == LessonMasteryStatus::Mastered);
    if (mastered) {
      ++out.completed_lessons;
    } else if (!first_unmastered_tier.has_value()) {
      first_unmastered_tier = lesson->meta.tier;
    }
  }

  if (parse_foundation_lesson_id(profile.active_lesson_id).has_value()) {
    out.current_course_tier = 0U;
  } else if (const auto* active = library.find_lesson(profile.active_lesson_id);
             active != nullptr && !active->meta.is_imported) {
    out.current_course_tier = active->meta.tier;
  } else if (first_unmastered_tier.has_value()) {
    out.current_course_tier = *first_unmastered_tier;
  } else {
    out.current_course_tier = max_tier;
  }

  // Pillar 4: Concert List (every mastered piece — curriculum or imported)
  std::unordered_map<std::string, std::string> srs_by_lesson;
  for (const auto& card : profile.srs_cards) {
    if (!card.lesson_id.empty()) {
      srs_by_lesson.try_emplace(card.lesson_id, card.id);
    }
  }

  auto collect_if_mastered = [&](const LessonScore* score) {
    if (score == nullptr) {
      return;
    }
    const auto it = profile.lesson_progress.find(score->meta.id);
    if (it == profile.lesson_progress.end() || it->second.status != LessonMasteryStatus::Mastered) {
      return;
    }
    const auto& lp = it->second;
    ConcertPieceEntry entry{};
    entry.lesson_id = score->meta.id;
    entry.title = score->meta.title;
    entry.composer_source = score->meta.composer_source;
    entry.key_name = format_key_name(score->meta.key);
    entry.tier = score->meta.tier;
    entry.is_imported = score->meta.is_imported;
    entry.freshness = compute_freshness(lp, today_epoch_day);
    entry.days_since_practiced = (lp.last_practiced_epoch_day > 0)
                                     ? static_cast<int>(std::max<std::int64_t>(
                                           0, today_epoch_day - lp.last_practiced_epoch_day))
                                     : 0;
    entry.best_clean_bpm = lp.best_clean_bpm > 0.0 ? lp.best_clean_bpm : score->meta.target_bpm;
    if (const auto sit = srs_by_lesson.find(score->meta.id); sit != srs_by_lesson.end()) {
      entry.linked_srs_card_id = sit->second;
    }
    if (entry.freshness != ConcertFreshness::Fresh) {
      ++out.concert_due_count;
    }
    out.concert_list.push_back(std::move(entry));
  };

  for (const auto* l : built_in) {
    collect_if_mastered(l);
  }
  for (const auto* l : library.imported_lessons()) {
    collect_if_mastered(l);
  }

  std::ranges::sort(out.concert_list, [](const ConcertPieceEntry& a, const ConcertPieceEntry& b) {
    const int ra = freshness_sort_rank(a.freshness);
    const int rb = freshness_sort_rank(b.freshness);
    if (ra != rb) {
      return ra < rb;
    }
    return a.title < b.title;
  });

  return out;
}

} // namespace selfano::core
