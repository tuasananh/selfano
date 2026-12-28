#include "core/profile_store.hpp"

#include "core/autopilot.hpp"
#include "core/companion_matcher.hpp"
#include "core/ear_trainer.hpp"
#include "core/etude_engine.hpp"
#include "core/flashcard_engine.hpp"
#include "core/lesson_engine.hpp"
#include "core/lesson_score.hpp"
#include "core/srs_deck.hpp"
#include "core/warmup_engine.hpp"
#include "core/weekly_key.hpp"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <expected>
#include <filesystem>
#include <format>
#include <fstream>
#include <ios>
#include <limits>
#include <nlohmann/json.hpp>
#include <optional>
#include <ranges>
#include <set>
#include <span>
#include <sstream>
#include <string>
#include <string_view>
#include <system_error>
#include <type_traits>
#include <utility>

namespace selfano::core {

namespace {

using json = nlohmann::json;

[[nodiscard]] double safe_finite(double v, double fallback = 0.0) noexcept {
  return std::isfinite(v) ? v : fallback;
}

template <typename T>
[[nodiscard]] bool read_int_field(const json& obj, std::string_view key, T& out, std::string& err) {
  if (!obj.contains(key)) {
    return true;
  }
  const auto& v = obj.at(key);
  if (!v.is_number_integer()) {
    err = std::format("Field '{}' must be an integer", key);
    return false;
  }
  if constexpr (std::is_unsigned_v<T>) {
    if (!v.is_number_unsigned() && v.get<std::int64_t>() < 0) {
      err = std::format("Field '{}' must be non-negative", key);
      return false;
    }
  }
  out = v.get<T>();
  return true;
}

[[nodiscard]] bool read_double_field(const json& obj, std::string_view key, double& out,
                                     std::string& err) {
  if (!obj.contains(key)) {
    return true;
  }
  const auto& v = obj.at(key);
  if (!v.is_number()) {
    err = std::format("Field '{}' must be a number", key);
    return false;
  }
  out = v.get<double>();
  return true;
}

[[nodiscard]] bool read_bool_field(const json& obj, std::string_view key, bool& out,
                                   std::string& err) {
  if (!obj.contains(key)) {
    return true;
  }
  const auto& v = obj.at(key);
  if (!v.is_boolean()) {
    err = std::format("Field '{}' must be a boolean", key);
    return false;
  }
  out = v.get<bool>();
  return true;
}

[[nodiscard]] bool read_string_field(const json& obj, std::string_view key, std::string& out,
                                     std::string& err) {
  if (!obj.contains(key)) {
    return true;
  }
  const auto& v = obj.at(key);
  if (!v.is_string()) {
    err = std::format("Field '{}' must be a string", key);
    return false;
  }
  out = v.get<std::string>();
  return true;
}

} // namespace

UserProfile make_default_profile(std::int64_t today_epoch_day) {
  UserProfile p{};
  p.schema_version = kProfileSchemaVersion;
  p.weekly_key = WeeklyKeyState{
      .key_index = 0,
      .week_start_epoch_day = today_epoch_day,
      .manual_override = false,
  };
  p.ear_progress = EarTrainerProgress{
      .tier = EarDifficultyTier::Tier1Steps,
      .consecutive_clean_solves = 0,
      .manual_tier_override = false,
  };
  p.repertoire_phrases = {
      RepertoirePhrase{
          .id = "gate_of_steiner_a",
          .piece_name = "Gate of Steiner",
          .phrase_name = "Phrase A",
          .progression_text = "Dm -> Bb -> F -> C",
      },
      RepertoirePhrase{
          .id = "jane_doe_chorus",
          .piece_name = "Jane Doe",
          .phrase_name = "Chorus",
          .progression_text = "Am -> F -> C -> G",
      },
  };
  p.srs_cards = {
      SrsCard{
          .id = "srs_gos_intro",
          .piece_name = "Gate of Steiner",
          .section_name = "Intro",
          .chord_roadmap_hint = "Dm -> Bb -> F -> C",
          .interval_days = 0,
          .ease_factor = kDefaultEaseFactor,
          .repetitions = 0,
          .due_epoch_day = today_epoch_day,
      },
      SrsCard{
          .id = "srs_jane_doe_chorus",
          .piece_name = "Jane Doe",
          .section_name = "Chorus",
          .chord_roadmap_hint = "Am -> F -> C -> G",
          .interval_days = 0,
          .ease_factor = kDefaultEaseFactor,
          .repetitions = 0,
          .due_epoch_day = today_epoch_day,
      },
  };
  return p;
}

std::string format_epoch_day_iso(std::int64_t epoch_day) {
  // Howard Hinnant's civil_from_days algorithm (pure integer calendar math).
  const std::int64_t z = epoch_day + 719468;
  const std::int64_t era = (z >= 0 ? z : z - 146096) / 146097;
  const auto doe = static_cast<std::uint64_t>(z - era * 146097);
  const std::uint64_t yoe = (doe - doe / 1460 + doe / 36524 - doe / 146096) / 365;
  const std::int64_t y = static_cast<std::int64_t>(yoe) + era * 400;
  const std::uint64_t doy = doe - (365 * yoe + yoe / 4 - yoe / 100);
  const std::uint64_t mp = (5 * doy + 2) / 153;
  const std::uint64_t d = doy - (153 * mp + 2) / 5 + 1;
  const std::uint64_t m = mp < 10 ? mp + 3 : mp - 9;
  const std::int64_t year = y + (m <= 2 ? 1 : 0);
  return std::format("{:04d}-{:02d}-{:02d}", year, m, d);
}

int compute_practice_streak_days(std::span<const PracticeHistoryEntry> history,
                                 std::int64_t today_epoch_day) noexcept {
  if (history.empty()) {
    return 0;
  }
  std::set<std::int64_t> days;
  for (const auto& entry : history) {
    if (entry.epoch_day <= today_epoch_day) {
      days.insert(entry.epoch_day);
    }
  }
  if (days.empty()) {
    return 0;
  }

  std::int64_t cursor = today_epoch_day;
  if (!days.contains(cursor)) {
    if (today_epoch_day == std::numeric_limits<std::int64_t>::min()) {
      return 0;
    }
    cursor = today_epoch_day - 1;
    if (!days.contains(cursor)) {
      return 0;
    }
  }

  int streak = 0;
  while (days.contains(cursor)) {
    ++streak;
    if (cursor == std::numeric_limits<std::int64_t>::min()) {
      break;
    }
    --cursor;
  }
  return streak;
}

WeeklyRhythmSummary compute_weekly_rhythm(std::span<const PracticeHistoryEntry> history,
                                          std::int64_t today_epoch_day,
                                          int weekly_goal_days) noexcept {
  WeeklyRhythmSummary out{};
  out.weekly_goal_days = std::clamp(weekly_goal_days, 1, 7);
  if (history.empty()) {
    return out;
  }

  // Unix epoch_day 0 (1970-01-01) was Thursday (Monday=0 .. Sunday=6 -> 3).
  // Use modulo before adding 10 so extreme int64_t values never overflow.
  const int dow = static_cast<int>(((today_epoch_day % 7) + 10) % 7);
  const std::int64_t min_i64 = std::numeric_limits<std::int64_t>::min();
  const std::int64_t week_start =
      (today_epoch_day >= min_i64 + dow) ? (today_epoch_day - dow) : min_i64;

  std::set<std::int64_t> week_days;
  std::int64_t latest_day = -1;
  bool has_latest = false;

  for (const auto& entry : history) {
    if (entry.epoch_day > today_epoch_day) {
      continue;
    }
    ++out.total_sessions;
    if (!has_latest || entry.epoch_day > latest_day) {
      latest_day = entry.epoch_day;
      has_latest = true;
    }
    if (entry.epoch_day >= week_start) {
      week_days.insert(entry.epoch_day);
    }
  }

  out.days_practiced_this_week = static_cast<int>(week_days.size());
  if (has_latest) {
    const std::uint64_t diff =
        static_cast<std::uint64_t>(today_epoch_day) - static_cast<std::uint64_t>(latest_day);
    out.days_since_last_session = static_cast<int>(
        std::min<std::uint64_t>(diff, static_cast<std::uint64_t>(std::numeric_limits<int>::max())));
  }
  return out;
}

void record_practice_activity(UserProfile& profile, const PracticeHistoryEntry& entry) {
  PracticeHistoryEntry normalized = entry;
  if (normalized.date_iso.empty() && normalized.epoch_day > 0) {
    normalized.date_iso = format_epoch_day_iso(normalized.epoch_day);
  }
  if (normalized.session_kind.empty()) {
    normalized.session_kind = "free";
  }
  if (normalized.duration_sec < 0) {
    normalized.duration_sec = 0;
  }

  if (normalized.session_kind != "guided") {
    for (auto& hist : std::views::reverse(profile.practice_history)) {
      if (hist.epoch_day == normalized.epoch_day && hist.session_kind != "guided") {
        hist.duration_sec += normalized.duration_sec;
        hist.lesson_runs_completed += normalized.lesson_runs_completed;
        hist.lesson_revisions_completed += normalized.lesson_revisions_completed;
        hist.companion_reps += normalized.companion_reps;
        hist.srs_cards_reviewed += normalized.srs_cards_reviewed;
        hist.ear_melodies_solved += normalized.ear_melodies_solved;
        if (!normalized.key_name.empty()) {
          hist.key_name = normalized.key_name;
        }
        if (!normalized.active_lesson_title.empty()) {
          hist.active_lesson_title = normalized.active_lesson_title;
        }
        if (!normalized.active_lesson_id.empty()) {
          hist.active_lesson_id = normalized.active_lesson_id;
        }
        if (normalized.session_kind != "free") {
          hist.session_kind = normalized.session_kind;
        }
        if (normalized.flashcard_accuracy > 0.0) {
          hist.flashcard_accuracy = normalized.flashcard_accuracy;
        }
        if (normalized.flashcard_avg_rt_ms > 0.0) {
          hist.flashcard_avg_rt_ms = normalized.flashcard_avg_rt_ms;
        }
        if (normalized.etude_accuracy > 0.0) {
          hist.etude_accuracy = normalized.etude_accuracy;
        }
        return;
      }
    }
  }

  profile.practice_history.push_back(std::move(normalized));
}

bool should_offer_practice_ritual(const UserProfile& profile) noexcept {
  return profile.practice_history.size() >= 2U && profile.practice_ritual.cue_text.empty() &&
         !profile.practice_ritual.dismissed_prompt;
}

bool is_fresh_start_return(const UserProfile& profile, std::int64_t today_epoch_day) noexcept {
  if (profile.practice_history.empty()) {
    return false;
  }
  const auto rhythm = compute_weekly_rhythm(profile.practice_history, today_epoch_day,
                                            profile.preferences.weekly_goal_days);
  return rhythm.days_since_last_session >= 4;
}

NextSessionBookmark suggest_next_session_bookmark(const LessonScore& score,
                                                  const LessonProgress& progress,
                                                  const LessonConfig& last_cfg) {
  NextSessionBookmark bm{};
  bm.lesson_id = score.meta.id;
  bm.hand_mode = last_cfg.hand_mode;
  bm.practice_mode = last_cfg.practice_mode;
  bm.target_bpm =
      compute_ladder_bpm(score.meta.target_bpm, last_cfg.tempo_step, last_cfg.custom_bpm);

  auto hand_label = [](LessonHandMode h) noexcept -> const char* {
    switch (h) {
    case LessonHandMode::RightHand:
      return "Right hand";
    case LessonHandMode::LeftHand:
      return "Left hand";
    case LessonHandMode::HandsTogether:
      return "Both hands";
    }
    return "Both hands";
  };

  if (last_cfg.custom_bar_range.has_value() && !score.measures.empty()) {
    const auto [s, e] = *last_cfg.custom_bar_range;
    const std::size_t cs = std::min(s, score.measures.size() - 1U);
    const std::size_t ce = std::min(std::max(cs, e), score.measures.size() - 1U);
    bm.custom_bar_range = std::pair{cs, ce};
    bm.summary_label = std::format("Bars {}\xE2\x80\x93{} \xC2\xB7 {} \xC2\xB7 {:.0f} BPM",
                                   score.measures[cs].bar_number, score.measures[ce].bar_number,
                                   hand_label(bm.hand_mode), bm.target_bpm);
    return bm;
  }

  const auto& phrases = score.phrases;
  if (!phrases.empty()) {
    std::size_t target_idx = last_cfg.phrase_index.value_or(0U);
    target_idx = std::min(target_idx, phrases.size() - 1U);

    const bool current_cleared =
        (target_idx < 32U) && ((last_cfg.hand_mode == LessonHandMode::RightHand &&
                                ((progress.phrase_rh_mask & (1U << target_idx)) != 0U)) ||
                               (last_cfg.hand_mode == LessonHandMode::LeftHand &&
                                ((progress.phrase_lh_mask & (1U << target_idx)) != 0U)) ||
                               (last_cfg.hand_mode == LessonHandMode::HandsTogether &&
                                ((progress.phrase_both_mask & (1U << target_idx)) != 0U)));

    if (current_cleared && target_idx + 1U < phrases.size()) {
      target_idx += 1U;
    }
    bm.phrase_index = target_idx;
    bm.summary_label = std::format("{} \xC2\xB7 {} \xC2\xB7 {:.0f} BPM", phrases[target_idx].label,
                                   hand_label(bm.hand_mode), bm.target_bpm);
    return bm;
  }

  bm.summary_label = std::format("Full piece \xC2\xB7 {} \xC2\xB7 {:.0f} BPM",
                                 hand_label(bm.hand_mode), bm.target_bpm);
  return bm;
}

SessionGainsSummary compute_session_gains(const LessonScore& score, const LessonProgress& before,
                                          const LessonProgress& after, const LessonConfig& last_cfg,
                                          int focused_sec, std::string_view musicality_highlight) {
  SessionGainsSummary out{};
  out.lesson_id = score.meta.id;
  out.lesson_title = score.meta.title;
  out.focused_minutes = std::max(0, (focused_sec + 30) / 60);
  out.musicality_highlight = std::string(musicality_highlight);

  const std::size_t n_bars =
      std::max({score.measures.size(), before.bar_mastery.size(), after.bar_mastery.size()});
  out.bars_before.assign(n_bars, BarMasteryLevel::Unplayed);
  out.bars_after.assign(n_bars, BarMasteryLevel::Unplayed);
  for (std::size_t i = 0; i < n_bars; ++i) {
    if (i < before.bar_mastery.size()) {
      out.bars_before[i] = before.bar_mastery[i].level;
    }
    if (i < after.bar_mastery.size()) {
      out.bars_after[i] = after.bar_mastery[i].level;
    }
    if (static_cast<std::uint8_t>(out.bars_after[i]) >
        static_cast<std::uint8_t>(out.bars_before[i])) {
      ++out.bars_upgraded;
    }
  }

  out.bpm_delta = std::max(0.0, after.best_clean_bpm - before.best_clean_bpm);
  if (out.bpm_delta <= 0.0) {
    double max_bar_delta = 0.0;
    for (std::size_t i = 0; i < after.bar_mastery.size(); ++i) {
      const double b_prev =
          (i < before.bar_mastery.size()) ? before.bar_mastery[i].best_clean_bpm : 0.0;
      const double b_now = after.bar_mastery[i].best_clean_bpm;
      if (b_now > b_prev && b_prev > 0.0) {
        max_bar_delta = std::max(max_bar_delta, b_now - b_prev);
      }
    }
    out.bpm_delta = max_bar_delta;
  }

  if (!score.phrases.empty()) {
    int best_score = -1;
    std::optional<std::size_t> best_idx;
    for (std::size_t pi = 0; pi < score.phrases.size(); ++pi) {
      const auto& ph = score.phrases[pi];
      int ph_score = 0;
      for (std::size_t b = ph.start_bar; b <= ph.end_bar && b < out.bars_after.size(); ++b) {
        ph_score += static_cast<int>(out.bars_after[b]);
      }
      if (ph_score > 0 && ph_score > best_score) {
        best_score = ph_score;
        best_idx = pi;
      }
    }
    if (best_idx.has_value()) {
      out.encore_phrase_index = best_idx;
    } else if (last_cfg.phrase_index.has_value() && *last_cfg.phrase_index < score.phrases.size()) {
      out.encore_phrase_index = last_cfg.phrase_index;
    } else {
      out.encore_phrase_index = 0U;
    }
  }

  out.suggested_next_bookmark = suggest_next_session_bookmark(score, after, last_cfg);
  return out;
}

std::string to_json_string(const UserProfile& profile) {
  json j;
  j["schema_version"] = profile.schema_version;

  j["onboarding"] = {
      {"completed", profile.onboarding.completed},
      {"is_beginner_path", profile.onboarding.is_beginner_path},
      {"reading_level", profile.onboarding.reading_level},
      {"harmony_level", profile.onboarding.harmony_level},
      {"pinned_refresher_ids", profile.onboarding.pinned_refresher_ids},
  };

  j["journey"] = {
      {"mastered_key_indices", profile.journey.mastered_key_indices},
      {"reading_streak_for_promotion", profile.journey.reading_streak_for_promotion},
      {"step4_rotation_counter", profile.journey.step4_rotation_counter},
      {"seen_technique_checkpoints", profile.journey.seen_technique_checkpoints},
  };

  j["weekly_key"] = {
      {"key_index", profile.weekly_key.key_index},
      {"week_start_epoch_day", profile.weekly_key.week_start_epoch_day},
      {"manual_override", profile.weekly_key.manual_override},
  };

  json fc_tel = json::object();
  for (const auto& [shape_id, tel] : profile.flashcard_telemetry) {
    fc_tel[shape_id] = {
        {"attempts", tel.attempts},
        {"correct", tel.correct},
        {"ema_reaction_ms", safe_finite(tel.ema_reaction_ms)},
    };
  }
  j["flashcard_telemetry"] = std::move(fc_tel);

  json wu_bpm = json::object();
  for (const auto& [key_name, bpm] : profile.warmup_key_bpm) {
    wu_bpm[key_name] = safe_finite(bpm, 76.0);
  }
  j["warmup_key_bpm"] = std::move(wu_bpm);

  j["ear_progress"] = {
      {"tier", static_cast<int>(profile.ear_progress.tier)},
      {"consecutive_clean_solves", profile.ear_progress.consecutive_clean_solves},
      {"manual_tier_override", profile.ear_progress.manual_tier_override},
      {"drill_mode", static_cast<int>(profile.ear_progress.drill_mode)},
  };

  j["active_lesson_id"] = profile.active_lesson_id;
  if (profile.next_session_bookmark.has_value()) {
    const auto& bm = *profile.next_session_bookmark;
    json bm_j = {
        {"lesson_id", bm.lesson_id},
        {"hand_mode", static_cast<int>(bm.hand_mode)},
        {"practice_mode", static_cast<int>(bm.practice_mode)},
        {"target_bpm", safe_finite(bm.target_bpm, 72.0)},
        {"summary_label", bm.summary_label},
    };
    if (bm.phrase_index.has_value()) {
      bm_j["phrase_index"] = *bm.phrase_index;
    }
    if (bm.custom_bar_range.has_value()) {
      bm_j["custom_bar_start"] = bm.custom_bar_range->first;
      bm_j["custom_bar_end"] = bm.custom_bar_range->second;
    }
    j["next_session_bookmark"] = std::move(bm_j);
  }
  j["practice_ritual"] = {
      {"cue_text", profile.practice_ritual.cue_text},
      {"target_minutes", profile.practice_ritual.target_minutes},
      {"dismissed_prompt", profile.practice_ritual.dismissed_prompt},
  };

  json lp_obj = json::object();
  for (const auto& [lid, lp] : profile.lesson_progress) {
    json bm_arr = json::array();
    for (const auto& bm : lp.bar_mastery) {
      bm_arr.push_back({
          {"level", static_cast<int>(bm.level)},
          {"best_clean_bpm", safe_finite(bm.best_clean_bpm)},
      });
    }
    lp_obj[lid] = {
        {"status", static_cast<int>(lp.status)},
        {"best_accuracy", safe_finite(lp.best_accuracy)},
        {"best_clean_bpm", safe_finite(lp.best_clean_bpm)},
        {"ladder_60_clean", lp.ladder_60_clean},
        {"ladder_80_clean", lp.ladder_80_clean},
        {"ladder_100_clean", lp.ladder_100_clean},
        {"added_to_srs", lp.added_to_srs},
        {"review_interval_days", lp.review_interval_days},
        {"review_ease_factor", safe_finite(lp.review_ease_factor, kDefaultEaseFactor)},
        {"review_repetitions", lp.review_repetitions},
        {"review_due_epoch_day", lp.review_due_epoch_day},
        {"last_practiced_epoch_day", lp.last_practiced_epoch_day},
        {"brief_read", lp.brief_read},
        {"skeleton_clean", lp.skeleton_clean},
        {"phrase_rh_mask", lp.phrase_rh_mask},
        {"phrase_lh_mask", lp.phrase_lh_mask},
        {"phrase_both_mask", lp.phrase_both_mask},
        {"memory_map_clean", lp.memory_map_clean},
        {"memory_blank_clean", lp.memory_blank_clean},
        {"last_recorded_epoch_day", lp.last_recorded_epoch_day},
        {"recorded_bpm", safe_finite(lp.recorded_bpm)},
        {"mastery_self_check_confirmed", lp.mastery_self_check_confirmed},
        {"bar_mastery", std::move(bm_arr)},
    };
  }
  j["lesson_progress"] = std::move(lp_obj);
  j["imported_lesson_ids"] = profile.imported_lesson_ids;

  json ts_arr = json::array();
  for (const auto& ts : profile.trouble_spot_queue) {
    ts_arr.push_back({
        {"lesson_id", ts.lesson_id},
        {"start_bar_index", ts.start_bar_index},
        {"end_bar_index", ts.end_bar_index},
        {"target_bpm", safe_finite(ts.target_bpm, 80.0)},
        {"current_clean_bpm", safe_finite(ts.current_clean_bpm)},
        {"interval_days", ts.interval_days},
        {"ease_factor", safe_finite(ts.ease_factor, kDefaultEaseFactor)},
        {"repetitions", ts.repetitions},
        {"due_epoch_day", ts.due_epoch_day},
    });
  }
  j["trouble_spot_queue"] = std::move(ts_arr);

  json rep_arr = json::array();
  for (const auto& phrase : profile.repertoire_phrases) {
    rep_arr.push_back({
        {"id", phrase.id},
        {"piece_name", phrase.piece_name},
        {"phrase_name", phrase.phrase_name},
        {"progression_text", phrase.progression_text},
    });
  }
  j["repertoire_phrases"] = std::move(rep_arr);

  json srs_arr = json::array();
  for (const auto& card : profile.srs_cards) {
    srs_arr.push_back({
        {"id", card.id},
        {"piece_name", card.piece_name},
        {"section_name", card.section_name},
        {"chord_roadmap_hint", card.chord_roadmap_hint},
        {"interval_days", card.interval_days},
        {"ease_factor", safe_finite(card.ease_factor, kDefaultEaseFactor)},
        {"repetitions", card.repetitions},
        {"due_epoch_day", card.due_epoch_day},
        {"lesson_id", card.lesson_id},
    });
  }
  j["srs_cards"] = std::move(srs_arr);

  json hist_arr = json::array();
  for (const auto& h : profile.practice_history) {
    hist_arr.push_back({
        {"epoch_day", h.epoch_day},
        {"date_iso", h.date_iso},
        {"duration_sec", h.duration_sec},
        {"key_name", h.key_name},
        {"flashcard_accuracy", safe_finite(h.flashcard_accuracy)},
        {"flashcard_avg_rt_ms", safe_finite(h.flashcard_avg_rt_ms)},
        {"etude_accuracy", safe_finite(h.etude_accuracy)},
        {"lesson_runs_completed", h.lesson_runs_completed},
        {"lesson_revisions_completed", h.lesson_revisions_completed},
        {"active_lesson_title", h.active_lesson_title},
        {"companion_reps", h.companion_reps},
        {"srs_cards_reviewed", h.srs_cards_reviewed},
        {"ear_melodies_solved", h.ear_melodies_solved},
        {"session_kind", h.session_kind},
        {"active_lesson_id", h.active_lesson_id},
    });
  }
  j["practice_history"] = std::move(hist_arr);

  j["preferences"] = {
      {"default_bpm", safe_finite(profile.preferences.default_bpm, 72.0)},
      {"chord_window_ms", safe_finite(profile.preferences.chord_window_ms, 100.0)},
      {"preferred_midi_in", profile.preferences.preferred_midi_in},
      {"preferred_midi_out", profile.preferences.preferred_midi_out},
      {"hand_mode", static_cast<int>(profile.preferences.hand_mode)},
      {"minor_scale_mode", static_cast<int>(profile.preferences.minor_scale_mode)},
      {"metronome_enabled", profile.preferences.metronome_enabled},
      {"companion_chime_enabled", profile.preferences.companion_chime_enabled},
      {"companion_dwell_ms", safe_finite(profile.preferences.companion_dwell_ms, 500.0)},
      {"light_paper_staff", profile.preferences.light_paper_staff},
      {"dark_ui_theme", profile.preferences.dark_ui_theme},
      {"ui_zoom", safe_finite(profile.preferences.ui_zoom, 1.0)},
      {"piano_remote_enabled", profile.preferences.piano_remote_enabled},
      {"show_piano_remote_hints", profile.preferences.show_piano_remote_hints},
      {"my_pieces_studio_tools", profile.preferences.my_pieces_studio_tools},
      {"daily_budget_minutes", profile.preferences.daily_budget_minutes},
      {"weekly_goal_days", profile.preferences.weekly_goal_days},
      {"lesson_show_fingerings", profile.preferences.lesson_show_fingerings},
      {"lesson_show_harmony", profile.preferences.lesson_show_harmony},
      {"warmup_circuit", static_cast<int>(profile.preferences.warmup_circuit)},
      {"warmup_show_fingerings", profile.preferences.warmup_show_fingerings},
      {"flashcard_level", static_cast<int>(profile.preferences.flashcard_level)},
      {"etude_level", static_cast<int>(profile.preferences.etude_level)},
      {"etude_source_mode", static_cast<int>(profile.preferences.etude_source_mode)},
      {"autopilot_duration", static_cast<int>(profile.preferences.autopilot_duration)},
  };

  return j.dump(2);
}

std::expected<UserProfile, std::string> from_json_string(std::string_view json_text) {
  const json root = json::parse(json_text, nullptr, false);
  if (root.is_discarded()) {
    return std::unexpected("Malformed JSON syntax in profile");
  }
  if (!root.is_object()) {
    return std::unexpected("Profile root JSON must be an object");
  }

  UserProfile p{};
  std::string err;

  if (!read_int_field(root, "schema_version", p.schema_version, err)) {
    return std::unexpected(err);
  }
  if (p.schema_version < 1 || p.schema_version > kProfileSchemaVersion) {
    return std::unexpected(std::format("Unsupported schema_version: {}", p.schema_version));
  }
  if (p.schema_version < kProfileSchemaVersion) {
    // Migrate older v1 files into v2 while preserving existing user progress and seeding
    // default starter decks only when the corresponding arrays are absent.
    p = make_default_profile(0);
    p.schema_version = kProfileSchemaVersion;
  }

  if (root.contains("onboarding")) {
    const auto& ob = root.at("onboarding");
    if (!ob.is_object()) {
      return std::unexpected("Field 'onboarding' must be an object");
    }
    if (!read_bool_field(ob, "completed", p.onboarding.completed, err) ||
        !read_bool_field(ob, "is_beginner_path", p.onboarding.is_beginner_path, err) ||
        !read_int_field(ob, "reading_level", p.onboarding.reading_level, err) ||
        !read_int_field(ob, "harmony_level", p.onboarding.harmony_level, err)) {
      return std::unexpected(err);
    }
    p.onboarding.reading_level = std::clamp(p.onboarding.reading_level, 1, 5);
    p.onboarding.harmony_level = std::clamp(p.onboarding.harmony_level, 1, 3);
    if (ob.contains("pinned_refresher_ids")) {
      const auto& arr = ob.at("pinned_refresher_ids");
      if (!arr.is_array()) {
        return std::unexpected("Field 'onboarding.pinned_refresher_ids' must be an array");
      }
      for (const auto& item : arr) {
        if (!item.is_string()) {
          return std::unexpected("Pinned refresher ID must be a string");
        }
        p.onboarding.pinned_refresher_ids.push_back(item.get<std::string>());
      }
    }
  }

  if (root.contains("journey")) {
    const auto& jn = root.at("journey");
    if (!jn.is_object()) {
      return std::unexpected("Field 'journey' must be an object");
    }
    if (!read_int_field(jn, "reading_streak_for_promotion", p.journey.reading_streak_for_promotion,
                        err) ||
        !read_int_field(jn, "step4_rotation_counter", p.journey.step4_rotation_counter, err)) {
      return std::unexpected(err);
    }
    p.journey.reading_streak_for_promotion = std::max(0, p.journey.reading_streak_for_promotion);
    if (jn.contains("mastered_key_indices")) {
      const auto& arr = jn.at("mastered_key_indices");
      if (!arr.is_array()) {
        return std::unexpected("Field 'journey.mastered_key_indices' must be an array");
      }
      std::set<int> unique_keys;
      for (const auto& item : arr) {
        if (!item.is_number_integer()) {
          return std::unexpected("Mastered key index must be an integer");
        }
        const int idx = item.get<int>();
        if (idx >= 0 && idx < static_cast<int>(kWeeklyKeyCycle.size())) {
          if (unique_keys.insert(idx).second) {
            p.journey.mastered_key_indices.push_back(idx);
          }
        }
      }
    }
    if (jn.contains("seen_technique_checkpoints")) {
      const auto& arr = jn.at("seen_technique_checkpoints");
      if (!arr.is_array()) {
        return std::unexpected("Field 'journey.seen_technique_checkpoints' must be an array");
      }
      for (const auto& item : arr) {
        if (!item.is_string()) {
          return std::unexpected("Seen technique checkpoint ID must be a string");
        }
        p.journey.seen_technique_checkpoints.push_back(item.get<std::string>());
      }
    }
  }

  if (root.contains("weekly_key")) {
    const auto& wk = root.at("weekly_key");
    if (!wk.is_object()) {
      return std::unexpected("Field 'weekly_key' must be an object");
    }
    std::uint64_t idx = p.weekly_key.key_index;
    if (!read_int_field(wk, "key_index", idx, err) ||
        !read_int_field(wk, "week_start_epoch_day", p.weekly_key.week_start_epoch_day, err) ||
        !read_bool_field(wk, "manual_override", p.weekly_key.manual_override, err)) {
      return std::unexpected(err);
    }
    p.weekly_key.key_index = static_cast<std::size_t>(idx % kWeeklyKeyCycle.size());
  }

  if (root.contains("flashcard_telemetry")) {
    const auto& fc = root.at("flashcard_telemetry");
    if (!fc.is_object()) {
      return std::unexpected("Field 'flashcard_telemetry' must be an object");
    }
    for (const auto& [shape_id, val] : fc.items()) {
      if (!val.is_object()) {
        return std::unexpected("Flashcard telemetry entry must be an object");
      }
      ShapeTelemetry tel{};
      if (!read_int_field(val, "attempts", tel.attempts, err) ||
          !read_int_field(val, "correct", tel.correct, err) ||
          !read_double_field(val, "ema_reaction_ms", tel.ema_reaction_ms, err)) {
        return std::unexpected(err);
      }
      p.flashcard_telemetry[shape_id] = tel;
    }
  }

  if (root.contains("warmup_key_bpm")) {
    const auto& wu = root.at("warmup_key_bpm");
    if (!wu.is_object()) {
      return std::unexpected("Field 'warmup_key_bpm' must be an object");
    }
    for (const auto& [key_name, val] : wu.items()) {
      if (!val.is_number()) {
        return std::unexpected("Warm-up key BPM entry must be a number");
      }
      p.warmup_key_bpm[key_name] = std::clamp(val.get<double>(), 56.0, 160.0);
    }
  }

  if (root.contains("ear_progress")) {
    const auto& ep = root.at("ear_progress");
    if (!ep.is_object()) {
      return std::unexpected("Field 'ear_progress' must be an object");
    }
    int tier_int = static_cast<int>(p.ear_progress.tier);
    int drill_mode_int = static_cast<int>(p.ear_progress.drill_mode);
    if (!read_int_field(ep, "tier", tier_int, err) ||
        !read_int_field(ep, "consecutive_clean_solves", p.ear_progress.consecutive_clean_solves,
                        err) ||
        !read_bool_field(ep, "manual_tier_override", p.ear_progress.manual_tier_override, err) ||
        !read_int_field(ep, "drill_mode", drill_mode_int, err)) {
      return std::unexpected(err);
    }
    tier_int = std::clamp(tier_int, 1, 3);
    p.ear_progress.tier = static_cast<EarDifficultyTier>(tier_int);
    p.ear_progress.drill_mode = static_cast<EarDrillMode>(std::clamp(drill_mode_int, 0, 2));
  }

  if (!read_string_field(root, "active_lesson_id", p.active_lesson_id, err)) {
    return std::unexpected(err);
  }
  if (p.active_lesson_id.empty()) {
    p.active_lesson_id = "t1_01";
  }

  if (root.contains("next_session_bookmark") && !root.at("next_session_bookmark").is_null()) {
    const auto& bmj = root.at("next_session_bookmark");
    if (!bmj.is_object()) {
      return std::unexpected("Field 'next_session_bookmark' must be an object");
    }
    NextSessionBookmark bm{};
    int hm_int = static_cast<int>(bm.hand_mode);
    int pm_int = static_cast<int>(bm.practice_mode);
    if (!read_string_field(bmj, "lesson_id", bm.lesson_id, err) ||
        !read_int_field(bmj, "hand_mode", hm_int, err) ||
        !read_int_field(bmj, "practice_mode", pm_int, err) ||
        !read_double_field(bmj, "target_bpm", bm.target_bpm, err) ||
        !read_string_field(bmj, "summary_label", bm.summary_label, err)) {
      return std::unexpected(err);
    }
    if (bmj.contains("phrase_index") && !bmj.at("phrase_index").is_null()) {
      std::uint64_t pi = 0U;
      if (!read_int_field(bmj, "phrase_index", pi, err)) {
        return std::unexpected(err);
      }
      bm.phrase_index = static_cast<std::size_t>(pi);
    }
    if (bmj.contains("custom_bar_start") && bmj.contains("custom_bar_end")) {
      std::uint64_t bs = 0U;
      std::uint64_t be = 0U;
      if (!read_int_field(bmj, "custom_bar_start", bs, err) ||
          !read_int_field(bmj, "custom_bar_end", be, err)) {
        return std::unexpected(err);
      }
      bm.custom_bar_range = std::pair{static_cast<std::size_t>(std::min(bs, be)),
                                      static_cast<std::size_t>(std::max(bs, be))};
    }
    bm.hand_mode = static_cast<LessonHandMode>(std::clamp(hm_int, 0, 2));
    bm.practice_mode = static_cast<LessonPracticeMode>(std::clamp(pm_int, 0, 3));
    bm.target_bpm = std::clamp(bm.target_bpm, 0.0, 220.0);
    if (!bm.lesson_id.empty()) {
      p.next_session_bookmark = std::move(bm);
    }
  }

  if (root.contains("practice_ritual") && root.at("practice_ritual").is_object()) {
    const auto& pr = root.at("practice_ritual");
    if (!read_string_field(pr, "cue_text", p.practice_ritual.cue_text, err) ||
        !read_int_field(pr, "target_minutes", p.practice_ritual.target_minutes, err) ||
        !read_bool_field(pr, "dismissed_prompt", p.practice_ritual.dismissed_prompt, err)) {
      return std::unexpected(err);
    }
    p.practice_ritual.target_minutes = std::clamp(p.practice_ritual.target_minutes, 5, 60);
  }

  if (root.contains("lesson_progress")) {
    const auto& lp_obj = root.at("lesson_progress");
    if (!lp_obj.is_object()) {
      return std::unexpected("Field 'lesson_progress' must be an object");
    }
    for (const auto& [lid, val] : lp_obj.items()) {
      if (!val.is_object()) {
        return std::unexpected("Lesson progress entry must be an object");
      }
      LessonProgress lp{};
      int st_int = static_cast<int>(lp.status);
      if (!read_int_field(val, "status", st_int, err) ||
          !read_double_field(val, "best_accuracy", lp.best_accuracy, err) ||
          !read_double_field(val, "best_clean_bpm", lp.best_clean_bpm, err) ||
          !read_bool_field(val, "ladder_60_clean", lp.ladder_60_clean, err) ||
          !read_bool_field(val, "ladder_80_clean", lp.ladder_80_clean, err) ||
          !read_bool_field(val, "ladder_100_clean", lp.ladder_100_clean, err) ||
          !read_bool_field(val, "added_to_srs", lp.added_to_srs, err) ||
          !read_int_field(val, "review_interval_days", lp.review_interval_days, err) ||
          !read_double_field(val, "review_ease_factor", lp.review_ease_factor, err) ||
          !read_int_field(val, "review_repetitions", lp.review_repetitions, err) ||
          !read_int_field(val, "review_due_epoch_day", lp.review_due_epoch_day, err) ||
          !read_int_field(val, "last_practiced_epoch_day", lp.last_practiced_epoch_day, err) ||
          !read_bool_field(val, "brief_read", lp.brief_read, err) ||
          !read_bool_field(val, "skeleton_clean", lp.skeleton_clean, err) ||
          !read_int_field(val, "phrase_rh_mask", lp.phrase_rh_mask, err) ||
          !read_int_field(val, "phrase_lh_mask", lp.phrase_lh_mask, err) ||
          !read_int_field(val, "phrase_both_mask", lp.phrase_both_mask, err) ||
          !read_bool_field(val, "memory_map_clean", lp.memory_map_clean, err) ||
          !read_bool_field(val, "memory_blank_clean", lp.memory_blank_clean, err) ||
          !read_int_field(val, "last_recorded_epoch_day", lp.last_recorded_epoch_day, err) ||
          !read_double_field(val, "recorded_bpm", lp.recorded_bpm, err) ||
          !read_bool_field(val, "mastery_self_check_confirmed", lp.mastery_self_check_confirmed,
                           err)) {
        return std::unexpected(err);
      }
      lp.recorded_bpm = std::clamp(lp.recorded_bpm, 0.0, 260.0);
      st_int = std::clamp(st_int, 0, 3);
      lp.status = static_cast<LessonMasteryStatus>(st_int);
      lp.review_ease_factor = std::clamp(lp.review_ease_factor, kMinEaseFactor, kMaxEaseFactor);
      if (val.contains("bar_mastery") && val.at("bar_mastery").is_array()) {
        for (const auto& item : val.at("bar_mastery")) {
          if (!item.is_object()) {
            continue;
          }
          BarMasteryRecord rec{};
          int lvl = 0;
          if (!read_int_field(item, "level", lvl, err) ||
              !read_double_field(item, "best_clean_bpm", rec.best_clean_bpm, err)) {
            return std::unexpected(err);
          }
          rec.level = static_cast<BarMasteryLevel>(std::clamp(lvl, 0, 3));
          rec.best_clean_bpm = std::clamp(rec.best_clean_bpm, 0.0, 260.0);
          lp.bar_mastery.push_back(rec);
        }
      }
      p.lesson_progress[lid] = lp;
    }
  }

  if (root.contains("imported_lesson_ids")) {
    const auto& arr = root.at("imported_lesson_ids");
    if (!arr.is_array()) {
      return std::unexpected("Field 'imported_lesson_ids' must be an array");
    }
    for (const auto& item : arr) {
      if (!item.is_string()) {
        return std::unexpected("Imported lesson ID must be a string");
      }
      p.imported_lesson_ids.push_back(item.get<std::string>());
    }
  }

  if (root.contains("trouble_spot_queue")) {
    const auto& arr = root.at("trouble_spot_queue");
    if (!arr.is_array()) {
      return std::unexpected("Field 'trouble_spot_queue' must be an array");
    }
    for (const auto& item : arr) {
      if (!item.is_object()) {
        return std::unexpected("Trouble-spot card entry must be an object");
      }
      TroubleSpotCard ts{};
      std::uint64_t sb = ts.start_bar_index;
      std::uint64_t eb = ts.end_bar_index;
      if (!read_string_field(item, "lesson_id", ts.lesson_id, err) ||
          !read_int_field(item, "start_bar_index", sb, err) ||
          !read_int_field(item, "end_bar_index", eb, err) ||
          !read_double_field(item, "target_bpm", ts.target_bpm, err) ||
          !read_double_field(item, "current_clean_bpm", ts.current_clean_bpm, err) ||
          !read_int_field(item, "interval_days", ts.interval_days, err) ||
          !read_double_field(item, "ease_factor", ts.ease_factor, err) ||
          !read_int_field(item, "repetitions", ts.repetitions, err) ||
          !read_int_field(item, "due_epoch_day", ts.due_epoch_day, err)) {
        return std::unexpected(err);
      }
      ts.start_bar_index = static_cast<std::size_t>(std::min(sb, eb));
      ts.end_bar_index = static_cast<std::size_t>(std::max(sb, eb));
      ts.target_bpm = std::clamp(ts.target_bpm, 40.0, 220.0);
      ts.current_clean_bpm = std::clamp(ts.current_clean_bpm, 0.0, ts.target_bpm);
      ts.ease_factor = std::clamp(ts.ease_factor, kMinEaseFactor, kMaxEaseFactor);
      if (!ts.lesson_id.empty() && p.trouble_spot_queue.size() < kMaxTroubleSpotQueueSize) {
        p.trouble_spot_queue.push_back(std::move(ts));
      }
    }
  }

  if (root.contains("repertoire_phrases")) {
    const auto& arr = root.at("repertoire_phrases");
    if (!arr.is_array()) {
      return std::unexpected("Field 'repertoire_phrases' must be an array");
    }
    p.repertoire_phrases.clear();
    for (const auto& item : arr) {
      if (!item.is_object()) {
        return std::unexpected("Repertoire phrase entry must be an object");
      }
      RepertoirePhrase rp{};
      if (!read_string_field(item, "id", rp.id, err) ||
          !read_string_field(item, "piece_name", rp.piece_name, err) ||
          !read_string_field(item, "phrase_name", rp.phrase_name, err) ||
          !read_string_field(item, "progression_text", rp.progression_text, err)) {
        return std::unexpected(err);
      }
      p.repertoire_phrases.push_back(std::move(rp));
    }
  }

  if (root.contains("srs_cards")) {
    const auto& arr = root.at("srs_cards");
    if (!arr.is_array()) {
      return std::unexpected("Field 'srs_cards' must be an array");
    }
    p.srs_cards.clear();
    for (const auto& item : arr) {
      if (!item.is_object()) {
        return std::unexpected("SRS card entry must be an object");
      }
      SrsCard card{};
      if (!read_string_field(item, "id", card.id, err) ||
          !read_string_field(item, "piece_name", card.piece_name, err) ||
          !read_string_field(item, "section_name", card.section_name, err) ||
          !read_string_field(item, "chord_roadmap_hint", card.chord_roadmap_hint, err) ||
          !read_int_field(item, "interval_days", card.interval_days, err) ||
          !read_double_field(item, "ease_factor", card.ease_factor, err) ||
          !read_int_field(item, "repetitions", card.repetitions, err) ||
          !read_int_field(item, "due_epoch_day", card.due_epoch_day, err) ||
          !read_string_field(item, "lesson_id", card.lesson_id, err)) {
        return std::unexpected(err);
      }
      card.ease_factor = std::clamp(card.ease_factor, kMinEaseFactor, kMaxEaseFactor);
      p.srs_cards.push_back(std::move(card));
    }
  }

  if (root.contains("practice_history")) {
    const auto& arr = root.at("practice_history");
    if (!arr.is_array()) {
      return std::unexpected("Field 'practice_history' must be an array");
    }
    for (const auto& item : arr) {
      if (!item.is_object()) {
        return std::unexpected("Practice history entry must be an object");
      }
      PracticeHistoryEntry h{};
      if (!read_int_field(item, "epoch_day", h.epoch_day, err) ||
          !read_string_field(item, "date_iso", h.date_iso, err) ||
          !read_int_field(item, "duration_sec", h.duration_sec, err) ||
          !read_string_field(item, "key_name", h.key_name, err) ||
          !read_double_field(item, "flashcard_accuracy", h.flashcard_accuracy, err) ||
          !read_double_field(item, "flashcard_avg_rt_ms", h.flashcard_avg_rt_ms, err) ||
          !read_double_field(item, "etude_accuracy", h.etude_accuracy, err) ||
          !read_int_field(item, "lesson_runs_completed", h.lesson_runs_completed, err) ||
          !read_int_field(item, "lesson_revisions_completed", h.lesson_revisions_completed, err) ||
          !read_string_field(item, "active_lesson_title", h.active_lesson_title, err) ||
          !read_int_field(item, "companion_reps", h.companion_reps, err) ||
          !read_int_field(item, "srs_cards_reviewed", h.srs_cards_reviewed, err) ||
          !read_int_field(item, "ear_melodies_solved", h.ear_melodies_solved, err) ||
          !read_string_field(item, "session_kind", h.session_kind, err) ||
          !read_string_field(item, "active_lesson_id", h.active_lesson_id, err)) {
        return std::unexpected(err);
      }
      p.practice_history.push_back(std::move(h));
    }
  }

  if (root.contains("preferences")) {
    const auto& pref = root.at("preferences");
    if (!pref.is_object()) {
      return std::unexpected("Field 'preferences' must be an object");
    }
    int hm_int = static_cast<int>(p.preferences.hand_mode);
    int mm_int = static_cast<int>(p.preferences.minor_scale_mode);
    int wc_int = static_cast<int>(p.preferences.warmup_circuit);
    int fcl_int = static_cast<int>(p.preferences.flashcard_level);
    int etl_int = static_cast<int>(p.preferences.etude_level);
    int ets_int = static_cast<int>(p.preferences.etude_source_mode);
    int apd_int = static_cast<int>(p.preferences.autopilot_duration);
    if (!read_double_field(pref, "default_bpm", p.preferences.default_bpm, err) ||
        !read_double_field(pref, "chord_window_ms", p.preferences.chord_window_ms, err) ||
        !read_string_field(pref, "preferred_midi_in", p.preferences.preferred_midi_in, err) ||
        !read_string_field(pref, "preferred_midi_out", p.preferences.preferred_midi_out, err) ||
        !read_int_field(pref, "hand_mode", hm_int, err) ||
        !read_int_field(pref, "minor_scale_mode", mm_int, err) ||
        !read_bool_field(pref, "metronome_enabled", p.preferences.metronome_enabled, err) ||
        !read_bool_field(pref, "companion_chime_enabled", p.preferences.companion_chime_enabled,
                         err) ||
        !read_double_field(pref, "companion_dwell_ms", p.preferences.companion_dwell_ms, err) ||
        !read_bool_field(pref, "light_paper_staff", p.preferences.light_paper_staff, err) ||
        !read_bool_field(pref, "dark_ui_theme", p.preferences.dark_ui_theme, err) ||
        !read_double_field(pref, "ui_zoom", p.preferences.ui_zoom, err) ||
        !read_bool_field(pref, "piano_remote_enabled", p.preferences.piano_remote_enabled, err) ||
        !read_bool_field(pref, "show_piano_remote_hints", p.preferences.show_piano_remote_hints,
                         err) ||
        !read_bool_field(pref, "my_pieces_studio_tools", p.preferences.my_pieces_studio_tools,
                         err) ||
        !read_int_field(pref, "daily_budget_minutes", p.preferences.daily_budget_minutes, err) ||
        !read_int_field(pref, "weekly_goal_days", p.preferences.weekly_goal_days, err) ||
        !read_bool_field(pref, "lesson_show_fingerings", p.preferences.lesson_show_fingerings,
                         err) ||
        !read_bool_field(pref, "lesson_show_harmony", p.preferences.lesson_show_harmony, err) ||
        !read_int_field(pref, "warmup_circuit", wc_int, err) ||
        !read_bool_field(pref, "warmup_show_fingerings", p.preferences.warmup_show_fingerings,
                         err) ||
        !read_int_field(pref, "flashcard_level", fcl_int, err) ||
        !read_int_field(pref, "etude_level", etl_int, err) ||
        !read_int_field(pref, "etude_source_mode", ets_int, err) ||
        !read_int_field(pref, "autopilot_duration", apd_int, err)) {
      return std::unexpected(err);
    }
    p.preferences.default_bpm = std::clamp(p.preferences.default_bpm, 40.0, 120.0);
    p.preferences.chord_window_ms = std::clamp(p.preferences.chord_window_ms, 80.0, 120.0);
    p.preferences.companion_dwell_ms = std::clamp(p.preferences.companion_dwell_ms, 0.0, 3000.0);
    p.preferences.ui_zoom = std::clamp(p.preferences.ui_zoom, 0.75, 1.75);
    p.preferences.weekly_goal_days = std::clamp(p.preferences.weekly_goal_days, 1, 7);
    if (p.preferences.daily_budget_minutes <= 22) {
      p.preferences.daily_budget_minutes = 15;
    } else if (p.preferences.daily_budget_minutes <= 37) {
      p.preferences.daily_budget_minutes = 30;
    } else {
      p.preferences.daily_budget_minutes = 45;
    }
    p.preferences.hand_mode = static_cast<EtudeHandMode>(std::clamp(hm_int, 0, 2));
    p.preferences.minor_scale_mode = static_cast<MinorScaleMode>(std::clamp(mm_int, 0, 1));
    p.preferences.warmup_circuit = static_cast<WarmUpCircuitPreset>(std::clamp(wc_int, 0, 1));
    p.preferences.flashcard_level = static_cast<FlashcardLevel>(std::clamp(fcl_int, 0, 1));
    p.preferences.etude_level = static_cast<EtudeDifficultyLevel>(std::clamp(etl_int, 1, 5));
    p.preferences.etude_source_mode = static_cast<EtudeSourceMode>(std::clamp(ets_int, 0, 1));
    p.preferences.autopilot_duration =
        static_cast<AutopilotDurationPreset>(std::clamp(apd_int, 0, 4));
  }

  return p;
}

std::expected<UserProfile, std::string> load_profile_file(const std::filesystem::path& path) {
  std::ifstream ifs(path, std::ios::in | std::ios::binary);
  if (!ifs.is_open()) {
    return std::unexpected(std::format("Unable to open profile file: {}", path.string()));
  }
  std::ostringstream ss;
  ss << ifs.rdbuf();
  if (ifs.bad()) {
    return std::unexpected(std::format("Error reading profile file: {}", path.string()));
  }
  return from_json_string(ss.str());
}

std::expected<void, std::string> save_profile_file(const std::filesystem::path& path,
                                                   const UserProfile& profile) {
  std::error_code ec;
  if (!path.parent_path().empty()) {
    std::filesystem::create_directories(path.parent_path(), ec);
    if (ec) {
      return std::unexpected(std::format("Failed to create profile directory: {}", ec.message()));
    }
  }

  const std::filesystem::path tmp_path(path.string() + ".tmp");
  {
    std::ofstream ofs(tmp_path, std::ios::out | std::ios::binary | std::ios::trunc);
    if (!ofs.is_open()) {
      return std::unexpected(
          std::format("Failed to open temp profile file for write: {}", tmp_path.string()));
    }
    const std::string text = to_json_string(profile);
    ofs.write(text.data(), static_cast<std::streamsize>(text.size()));
    ofs.put('\n');
    ofs.flush();
    if (!ofs.good()) {
      return std::unexpected("Failed while writing profile temp file");
    }
  }

  std::filesystem::rename(tmp_path, path, ec);
  if (ec) {
    std::error_code rm_ec;
    std::filesystem::remove(tmp_path, rm_ec);
    return std::unexpected(std::format("Failed atomic profile rename: {}", ec.message()));
  }
  return {};
}

std::expected<std::filesystem::path, std::string>
backup_profile_file(const std::filesystem::path& path) {
  std::error_code ec;
  if (!std::filesystem::exists(path, ec) || ec) {
    return std::unexpected(std::format("Profile file does not exist: {}", path.string()));
  }
  std::filesystem::path backup_path(path.string() + ".bak");
  if (std::filesystem::exists(backup_path, ec) && !ec) {
    for (int i = 1; i <= 99; ++i) {
      const std::filesystem::path candidate(std::format("{}.bak.{}", path.string(), i));
      if (!std::filesystem::exists(candidate, ec) && !ec) {
        backup_path = candidate;
        break;
      }
    }
  }
  std::filesystem::copy_file(path, backup_path, std::filesystem::copy_options::overwrite_existing,
                             ec);
  if (ec) {
    return std::unexpected(std::format("Failed to create profile backup '{}': {}",
                                       backup_path.string(), ec.message()));
  }
  return backup_path;
}

} // namespace selfano::core
