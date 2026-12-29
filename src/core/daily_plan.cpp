#include "core/daily_plan.hpp"

#include "core/etude_engine.hpp"
#include "core/flashcard_engine.hpp"
#include "core/foundations_engine.hpp"
#include "core/harmony_challenge_engine.hpp"
#include "core/journey_summary.hpp"
#include "core/key_signature.hpp"
#include "core/lesson_engine.hpp"
#include "core/lesson_library.hpp"
#include "core/lesson_score.hpp"
#include "core/profile_store.hpp"
#include "core/rhythm_tap_engine.hpp"
#include "core/technique_checkpoints.hpp"
#include "core/weekly_key.hpp"

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <format>
#include <optional>
#include <set>
#include <span>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace selfano::core {

namespace {

[[nodiscard]] const LessonScore* resolve_active_course_lesson(const UserProfile& profile,
                                                              const LessonLibrary& library) {
  if (const auto* active = library.find_lesson(profile.active_lesson_id);
      active != nullptr && !active->meta.is_imported) {
    return active;
  }
  const auto built_in = library.built_in_lessons();
  for (const auto* l : built_in) {
    if (l == nullptr) {
      continue;
    }
    const auto it = profile.lesson_progress.find(l->meta.id);
    if (it == profile.lesson_progress.end() || it->second.status != LessonMasteryStatus::Mastered) {
      return l;
    }
  }
  return built_in.empty() ? nullptr : built_in.front();
}

[[nodiscard]] std::size_t pick_warmup_key_index(const UserProfile& profile,
                                                const LessonScore* active_course) {
  if (active_course != nullptr) {
    if (const auto idx = find_weekly_key_index(active_course->meta.key); idx.has_value()) {
      return *idx;
    }
    if (const auto rel_idx = find_weekly_key_index(relative_key(active_course->meta.key));
        rel_idx.has_value()) {
      return *rel_idx;
    }
  }
  std::set<int> mastered(profile.journey.mastered_key_indices.begin(),
                         profile.journey.mastered_key_indices.end());
  for (std::size_t i = 0; i < kWeeklyKeyCycle.size(); ++i) {
    if (!mastered.contains(static_cast<int>(i))) {
      return i;
    }
  }
  return profile.weekly_key.key_index % kWeeklyKeyCycle.size();
}

[[nodiscard]] std::string
friendly_refresher_title(std::string_view id, const LessonLibrary& library,
                         std::span<const FoundationLessonMeta> unit0_catalog) {
  if (const auto* sc = library.find_lesson(id); sc != nullptr && !sc->meta.title.empty()) {
    return sc->meta.title;
  }
  for (const auto& m : unit0_catalog) {
    if (m.id == id && !m.title.empty()) {
      return m.title;
    }
  }
  return std::string(id);
}

} // namespace

int normalize_daily_budget_minutes(int minutes) noexcept {
  if (minutes <= 22) {
    return 15;
  }
  if (minutes <= 37) {
    return 30;
  }
  return 45;
}

EtudeDifficultyLevel etude_level_for_reading_level(int reading_level) noexcept {
  const int lvl = std::clamp(reading_level, 1, 5);
  return static_cast<EtudeDifficultyLevel>(lvl);
}

EtudeConfig recommended_etude_config_for_reading_level(int reading_level, KeySignature key,
                                                       MinorScaleMode minor_mode,
                                                       bool is_unit0_or_beginner) noexcept {
  const int lvl = is_unit0_or_beginner ? 1 : std::clamp(reading_level, 1, 5);
  EtudeConfig cfg{};
  cfg.key = key;
  cfg.minor_mode = minor_mode;
  cfg.difficulty = etude_level_for_reading_level(lvl);
  if (lvl <= 1) {
    cfg.hand_mode = EtudeHandMode::RightHand;
    cfg.timing_mode = EtudeTimingMode::WaitForNote;
    cfg.max_jump = is_unit0_or_beginner ? EtudeMaxJump::Steps : EtudeMaxJump::Thirds;
    cfg.bpm = 48.0;
  } else if (lvl == 2) {
    cfg.hand_mode = EtudeHandMode::EasyHandsTogether;
    cfg.timing_mode = EtudeTimingMode::WaitForNote;
    cfg.max_jump = EtudeMaxJump::Thirds;
    cfg.bpm = 52.0;
  } else if (lvl == 3) {
    cfg.hand_mode = EtudeHandMode::EasyHandsTogether;
    cfg.timing_mode = EtudeTimingMode::SteadyPulse;
    cfg.max_jump = EtudeMaxJump::Thirds;
    cfg.bpm = 58.0;
  } else if (lvl == 4) {
    cfg.hand_mode = EtudeHandMode::EasyHandsTogether;
    cfg.timing_mode = EtudeTimingMode::SteadyPulse;
    cfg.max_jump = EtudeMaxJump::Fifths;
    cfg.bpm = 66.0;
  } else {
    cfg.hand_mode = EtudeHandMode::EasyHandsTogether;
    cfg.timing_mode = EtudeTimingMode::SteadyPulse;
    cfg.max_jump = EtudeMaxJump::Fifths;
    cfg.bpm = 72.0;
  }
  return cfg;
}

FlashcardLevel flashcard_level_for_reading_level(int reading_level) noexcept {
  return (reading_level >= 4) ? FlashcardLevel::Romantic : FlashcardLevel::Foundation;
}

DailyPlan build_daily_plan(const UserProfile& profile, const LessonLibrary& library,
                           std::int64_t today_epoch_day, std::array<bool, 4> completed_steps,
                           std::span<const FoundationLessonMeta> unit0_catalog) {
  const std::span<const FoundationLessonMeta> u0_cat =
      unit0_catalog.empty() ? std::span<const FoundationLessonMeta>(default_unit0_catalog())
                            : unit0_catalog;
  DailyPlan plan{};
  plan.budget_minutes = normalize_daily_budget_minutes(profile.preferences.daily_budget_minutes);
  const bool is_15 = (plan.budget_minutes == 15);
  const bool is_45 = (plan.budget_minutes == 45);

  const LessonScore* active_course = resolve_active_course_lesson(profile, library);
  const std::size_t key_idx = pick_warmup_key_index(profile, active_course);
  const std::string key_name = format_key_name(weekly_key_at(key_idx));
  const int reading_level = std::clamp(profile.onboarding.reading_level, 1, 5);
  const JourneySummary journey = compute_journey_summary(profile, library, today_epoch_day);

  // Step 1: Arrive & Unlock
  DailyStep s1{};
  s1.kind = DailyStepKind::ArriveAndUnlock;
  s1.completed = completed_steps[0];
  s1.key_index = key_idx;
  s1.key_name = key_name;
  s1.quick_one_octave_warmup = is_15;
  s1.estimated_minutes = is_15 ? 2 : (is_45 ? 6 : 4);
  if (journey.current_course_tier > 0U) {
    if (const auto* due_cp = next_due_technique_checkpoint(profile, journey.current_course_tier);
        due_cp != nullptr) {
      s1.due_technique_checkpoint_id = due_cp->id_str;
    }
  }
  std::string valid_refresher_id;
  for (const auto& pid : profile.onboarding.pinned_refresher_ids) {
    if (parse_foundation_lesson_id(pid).has_value()) {
      valid_refresher_id = pid;
      break;
    }
  }
  bool from_brand_new_unit0 = false;
  if (valid_refresher_id.empty()) {
    if (const auto active_u0 = parse_foundation_lesson_id(profile.active_lesson_id);
        active_u0.has_value()) {
      const std::size_t start_idx = static_cast<std::size_t>(*active_u0);
      for (std::size_t i = start_idx; i < u0_cat.size(); ++i) {
        const auto it = profile.lesson_progress.find(u0_cat[i].id);
        if (it == profile.lesson_progress.end() ||
            it->second.status != LessonMasteryStatus::Mastered) {
          valid_refresher_id = u0_cat[i].id;
          from_brand_new_unit0 = true;
          break;
        }
      }
    }
  }

  if (!valid_refresher_id.empty()) {
    s1.step1_focus = Step1Focus::PinnedRefresher;
    s1.target_lesson_id = valid_refresher_id;
    s1.include_key_warmup_after_refresher = is_45;
    s1.title = from_brand_new_unit0 ? "Arrive & Unlock: Unit 0 Foundations"
                                    : "Arrive & Unlock: Foundations Refresher";
    s1.subtitle =
        is_45
            ? std::format("{} + {} key circuit",
                          friendly_refresher_title(s1.target_lesson_id, library, u0_cat), key_name)
            : friendly_refresher_title(s1.target_lesson_id, library, u0_cat);
    s1.rationale =
        from_brand_new_unit0 ? "Your next Unit 0 foundation step" : "Pinned from your basics check";
  } else {
    s1.step1_focus = Step1Focus::KeyWarmUp;
    const std::uint8_t tier_u8 =
        static_cast<std::uint8_t>(std::clamp(static_cast<int>(journey.current_course_tier), 1, 10));
    if (!is_15) {
      const bool use_rhythm = ((today_epoch_day % 2) == 0);
      if (use_rhythm) {
        const auto& presets = rhythm_tap_presets();
        if (!presets.empty()) {
          const std::size_t idx = recommended_rhythm_preset_for_tier(tier_u8);
          s1.step1_micro_drill_kind = Step1MicroDrillKind::RhythmTap;
          s1.micro_drill_id = presets[idx].id;
        }
      } else {
        const auto& presets = harmony_challenge_presets();
        if (!presets.empty()) {
          const std::size_t idx = recommended_harmony_preset_for_tier(tier_u8);
          s1.step1_micro_drill_kind = Step1MicroDrillKind::HarmonyLab;
          s1.micro_drill_id = presets[idx].id;
        }
      }
    }
    s1.title = std::format("Arrive & Unlock: {} Warm-Up", key_name);
    if (is_15) {
      s1.subtitle = "1-octave scale + voice-led cadence";
    } else if (s1.step1_micro_drill_kind == Step1MicroDrillKind::RhythmTap) {
      s1.subtitle = "Full key circuit + 2-bar Rhythm Tap warm-up";
    } else if (s1.step1_micro_drill_kind == Step1MicroDrillKind::HarmonyLab) {
      s1.subtitle = "Full key circuit + quick Harmony Lab cadence";
    } else {
      s1.subtitle = "Full key circuit (scale, arpeggio, inversions, cadence)";
    }
    s1.rationale = (active_course != nullptr) ? "Matches today's lesson key"
                                              : "Next key in your 24-key journey";
  }

  // Step 2: Sight-Reading Gym (decoupled Reading Level)
  DailyStep s2{};
  s2.kind = DailyStepKind::SightReadingGym;
  s2.completed = completed_steps[1];
  s2.key_index = key_idx;
  s2.key_name = key_name;
  s2.reading_level = reading_level;
  s2.flashcard_goal = is_15 ? 4 : (is_45 ? 10 : 8);
  s2.etude_passage_goal = is_15 ? 1 : (is_45 ? 3 : 2);
  s2.estimated_minutes = is_15 ? 3 : (is_45 ? 9 : 6);
  s2.title = "Sight-Reading Gym";
  s2.subtitle = std::format("{} flashcards + {} fresh {}", s2.flashcard_goal, s2.etude_passage_goal,
                            s2.etude_passage_goal == 1 ? "passage" : "passages");
  s2.rationale = std::format("Reading Level {}", reading_level);

  // Step 3: Course Lesson (+ due trouble spot folding, or next Unit 0 bridge for Tier 0 beginners)
  DailyStep s3{};
  s3.kind = DailyStepKind::CourseLesson;
  s3.completed = completed_steps[2];
  s3.key_index = key_idx;
  s3.key_name = key_name;
  s3.lesson_milestone_goal = is_15 ? 1 : (is_45 ? 3 : 2);
  s3.estimated_minutes = is_15 ? 8 : (is_45 ? 22 : 15);
  std::optional<FoundationLessonMeta> next_unit0_step3;
  if (parse_foundation_lesson_id(profile.active_lesson_id).has_value()) {
    for (const auto& meta : u0_cat) {
      if (meta.id == valid_refresher_id) {
        continue;
      }
      const auto it = profile.lesson_progress.find(meta.id);
      if (it == profile.lesson_progress.end() ||
          it->second.status != LessonMasteryStatus::Mastered) {
        next_unit0_step3 = meta;
        break;
      }
    }
  }
  if (next_unit0_step3.has_value()) {
    s3.target_lesson_id = next_unit0_step3->id;
    s3.lesson_milestone_goal = 1;
    s3.title = std::format("Unit 0 Foundations: {}", next_unit0_step3->title);
    s3.subtitle = next_unit0_step3->subtitle;
    s3.rationale = "Unit 0 \xC2\xB7 Piano Foundations";
  } else if (active_course != nullptr) {
    s3.target_lesson_id = active_course->meta.id;
    s3.title = std::format("Course Lesson: {}", active_course->meta.title);
    const auto due_spots = due_trouble_spot_indices(profile.trouble_spot_queue, today_epoch_day);
    for (const std::size_t q_idx : due_spots) {
      if (profile.trouble_spot_queue[q_idx].lesson_id == active_course->meta.id) {
        s3.has_due_trouble_spot = true;
        s3.trouble_spot_index = q_idx;
        break;
      }
    }
    if (s3.has_due_trouble_spot) {
      const auto& ts = profile.trouble_spot_queue[s3.trouble_spot_index];
      s3.subtitle =
          std::format("Quick Bars {}\xE2\x80\x93{} focus check + {} guided {}",
                      ts.start_bar_index + 1U, ts.end_bar_index + 1U, s3.lesson_milestone_goal,
                      s3.lesson_milestone_goal == 1 ? "milestone" : "milestones");
    } else {
      s3.subtitle =
          std::format("{} guided {} \xC2\xB7 {}", s3.lesson_milestone_goal,
                      s3.lesson_milestone_goal == 1 ? "phrase milestone" : "phrase milestones",
                      format_key_name(active_course->meta.key));
    }
    s3.rationale = (active_course->meta.tier == 0U)
                       ? std::string("Unit 0 · Piano Foundations")
                       : std::format("Tier {}", active_course->meta.tier);
  } else {
    s3.title = "Course Lesson";
    s3.subtitle = "Continue your next curriculum piece";
    s3.rationale = "Guided piano path";
  }

  // Step 4: Lock It In (Rotates Memory Recall -> Ear & Harmony -> Mini-Performance)
  DailyStep s4{};
  s4.kind = DailyStepKind::LockItIn;
  s4.completed = completed_steps[3];
  s4.key_index = key_idx;
  s4.key_name = key_name;
  s4.estimated_minutes = is_15 ? 2 : (is_45 ? 8 : 5);

  Step4Rotation rot = static_cast<Step4Rotation>(profile.journey.step4_rotation_counter % 3U);
  if ((rot == Step4Rotation::MemoryRecall || rot == Step4Rotation::MiniPerformance) &&
      journey.concert_list.empty()) {
    rot = Step4Rotation::EarAndHarmony;
  }
  s4.step4_rotation = rot;
  auto pick_concert_piece = [&]() -> const ConcertPieceEntry& {
    std::vector<std::size_t> indices;
    for (std::size_t i = 0U; i < journey.concert_list.size(); ++i) {
      if (journey.concert_list[i].freshness != ConcertFreshness::Fresh) {
        indices.push_back(i);
      }
    }
    const std::size_t cycle = static_cast<std::size_t>(profile.journey.step4_rotation_counter / 3U);
    if (!indices.empty()) {
      return journey.concert_list[indices[cycle % indices.size()]];
    }
    return journey.concert_list[cycle % journey.concert_list.size()];
  };
  if (rot == Step4Rotation::MemoryRecall) {
    const auto& pick = pick_concert_piece();
    s4.target_lesson_id = pick.lesson_id;
    s4.linked_srs_card_id = pick.linked_srs_card_id;
    s4.lock_in_goal = is_45 ? 2 : 1;
    s4.title = std::format("Lock It In: Memory Recall ({})", pick.title);
    s4.subtitle = std::format("Play {} mastered {} from chord map", s4.lock_in_goal,
                              s4.lock_in_goal == 1 ? "pass" : "passes");
    s4.rationale = "Keeps your Concert List fresh";
  } else if (rot == Step4Rotation::MiniPerformance) {
    const auto& pick = pick_concert_piece();
    s4.target_lesson_id = pick.lesson_id;
    s4.lock_in_goal = 1;
    s4.title = std::format("Lock It In: Mini-Performance ({})", pick.title);
    s4.subtitle = "Play through once cleanly & listen back";
    s4.rationale = "Builds performance confidence";
  } else {
    s4.lock_in_goal = is_15 ? 2 : (is_45 ? 4 : 3);
    s4.title = std::format("Lock It In: Ear & Harmony ({})", key_name);
    s4.subtitle = std::format("Solve {} melodic or chord ear prompts", s4.lock_in_goal);
    s4.rationale = "Connects your ear to today's key";
  }

  plan.steps = {std::move(s1), std::move(s2), std::move(s3), std::move(s4)};

  plan.next_incomplete_index = 4U;
  for (std::size_t i = 0; i < plan.steps.size(); ++i) {
    if (!plan.steps[i].completed) {
      plan.next_incomplete_index = i;
      break;
    }
  }
  plan.all_completed = (plan.next_incomplete_index == 4U);
  return plan;
}

bool register_mastered_key(UserProfile& profile, std::size_t key_index) {
  if (key_index >= kWeeklyKeyCycle.size()) {
    return false;
  }
  const int idx = static_cast<int>(key_index);
  if (std::ranges::find(profile.journey.mastered_key_indices, idx) !=
      profile.journey.mastered_key_indices.end()) {
    return false;
  }
  profile.journey.mastered_key_indices.push_back(idx);
  std::ranges::sort(profile.journey.mastered_key_indices);
  return true;
}

bool record_sight_reading_session(UserProfile& profile, double accuracy, double avg_rt_ms,
                                  bool used_steady_pulse, bool check_flashcard_rt) noexcept {
  const int cur_level = std::clamp(profile.onboarding.reading_level, 1, 5);
  if (cur_level >= 5) {
    profile.journey.reading_streak_for_promotion = 0;
    return false;
  }
  if (!used_steady_pulse) {
    // Wait-for-Note completes daily practice safely without advancing or erasing Steady-Pulse
    // promotion progress.
    return false;
  }
  const bool fast_enough = !check_flashcard_rt || (avg_rt_ms > 0.0 && avg_rt_ms <= 2000.0);
  if (accuracy >= 0.85 && fast_enough) {
    ++profile.journey.reading_streak_for_promotion;
    return profile.journey.reading_streak_for_promotion >= 3;
  }
  profile.journey.reading_streak_for_promotion = 0;
  return false;
}

bool promote_reading_level(UserProfile& profile) noexcept {
  if (profile.onboarding.reading_level >= 5) {
    profile.journey.reading_streak_for_promotion = 0;
    return false;
  }
  profile.onboarding.reading_level = std::clamp(profile.onboarding.reading_level + 1, 1, 5);
  profile.journey.reading_streak_for_promotion = 0;
  return true;
}

void defer_reading_level_promotion(UserProfile& profile) noexcept {
  profile.journey.reading_streak_for_promotion = 0;
}

void advance_step4_rotation(UserProfile& profile) noexcept {
  profile.journey.step4_rotation_counter = (profile.journey.step4_rotation_counter + 1U) % 3U;
}

} // namespace selfano::core
