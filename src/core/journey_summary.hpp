#pragma once

#include "core/lesson_library.hpp"
#include "core/profile_store.hpp"

#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

namespace selfano::core {

enum class ConcertFreshness : std::uint8_t {
  Fresh = 0,
  Due = 1,
  Rusty = 2,
};

struct ConcertPieceEntry {
  std::string lesson_id{};
  std::string title{};
  std::string composer_source{};
  std::string key_name{};
  std::uint8_t tier{0};
  bool is_imported{false};
  ConcertFreshness freshness{ConcertFreshness::Fresh};
  int days_since_practiced{0};
  double best_clean_bpm{0.0};
  std::string linked_srs_card_id{};

  bool operator==(const ConcertPieceEntry&) const = default;
};

struct JourneySummary {
  int reading_level{1};
  double avg_rt_ms{0.0};
  int keys_mastered_count{0};
  std::vector<std::string> mastered_key_names{};
  std::uint8_t current_course_tier{1};
  std::size_t completed_lessons{0};
  std::size_t total_lessons{0};
  std::size_t concert_due_count{0};
  std::vector<ConcertPieceEntry> concert_list{};

  bool operator==(const JourneySummary&) const = default;
};

[[nodiscard]] JourneySummary compute_journey_summary(const UserProfile& profile,
                                                     const LessonLibrary& library,
                                                     std::int64_t today_epoch_day);

} // namespace selfano::core
