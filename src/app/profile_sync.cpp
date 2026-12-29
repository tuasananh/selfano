#include "core/autopilot.hpp"
#include "core/daily_plan.hpp"
#include "core/etude_engine.hpp"
#include "core/foundations_engine.hpp"
#include "core/key_signature.hpp"
#include "core/lesson_engine.hpp"
#include "core/profile_store.hpp"
#include "core/rhythm_tap_engine.hpp"
#include "core/srs_deck.hpp"
#include "core/take_recorder.hpp"
#include "core/warmup_engine.hpp"
#include "core/weekly_key.hpp"

#include "midi/midi_engine.hpp"
#include "midi/midi_scheduler.hpp"

#include "ui/design_system.hpp"
#include "ui/lesson_view.hpp"

#include "app/app_controller.hpp"
#include "app/app_paths.hpp"
#include "app/cli_options.hpp"
#include "app/web_platform.hpp"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <format>
#include <iostream>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace selfano::app {

void AppController::apply_theme_from_profile() {
  const auto theme = cli_.theme_override.value_or(
      profile_.preferences.dark_ui_theme ? ui::AppTheme::Dark : ui::AppTheme::Light);
  ui::set_app_theme(theme);
  ui::set_ui_zoom(static_cast<float>(profile_.preferences.ui_zoom));
}

void AppController::apply_weekly_key_to_views(double now_ms) {
  const auto k = core::weekly_key_at(profile_.weekly_key.key_index);
  const auto mm = profile_.preferences.minor_scale_mode;
  const std::string key_name = core::format_key_name(k);
  double saved_bpm = core::kDefaultWarmUpBpm;
  if (const auto it = profile_.warmup_key_bpm.find(key_name); it != profile_.warmup_key_bpm.end()) {
    saved_bpm = it->second;
  }
  warmup_view_.set_weekly_key(k, mm, saved_bpm);
  flashcard_view_.set_key(k, mm, now_ms);
  etude_view_.set_key(k, mm);
  ear_trainer_view_.set_key(k);
}

void AppController::apply_profile_to_views(double now_ms) {
  apply_theme_from_profile();
  chord_grouper_.set_window_ms(profile_.preferences.chord_window_ms);
  midi_bar_state_.chord_window_ms = static_cast<float>(profile_.preferences.chord_window_ms);
  midi_bar_state_.piano_remote_enabled = profile_.preferences.piano_remote_enabled;
  apply_weekly_key_to_views(now_ms);
  warmup_view_.set_light_paper_theme(profile_.preferences.light_paper_staff);
  warmup_view_.set_metronome_enabled(profile_.preferences.metronome_enabled);
  warmup_view_.set_circuit_preset(profile_.preferences.warmup_circuit);
  warmup_view_.set_show_fingerings(profile_.preferences.warmup_show_fingerings);
  flashcard_view_.set_light_paper_theme(profile_.preferences.light_paper_staff);
  flashcard_view_.set_level(profile_.preferences.flashcard_level, now_ms);
  flashcard_view_.mutable_engine().load_telemetry(profile_.flashcard_telemetry);
  etude_view_.apply_preferences(profile_.preferences.metronome_enabled,
                                profile_.preferences.light_paper_staff,
                                profile_.preferences.default_bpm, profile_.preferences.hand_mode);
  etude_view_.set_difficulty(profile_.preferences.etude_level);
  etude_view_.set_source_mode(profile_.preferences.etude_source_mode);
  lesson_view_.apply_preferences(
      profile_.preferences.metronome_enabled, profile_.preferences.light_paper_staff,
      profile_.preferences.lesson_show_fingerings, profile_.preferences.lesson_show_harmony);
  if (!select_active_lesson(profile_.active_lesson_id, now_ms, false, false)) {
    if (!lesson_library_.built_in_lessons().empty()) {
      (void)select_active_lesson(lesson_library_.built_in_lessons().front()->meta.id, now_ms, false,
                                 false);
    }
  }
  companion_view_.set_phrases(profile_.repertoire_phrases, now_ms);
  companion_view_.apply_preferences(profile_.preferences.companion_dwell_ms,
                                    profile_.preferences.companion_chime_enabled);
  srs_view_.mutable_deck().set_cards(profile_.srs_cards);
  ear_trainer_view_.load_progress(profile_.ear_progress);
  ear_trainer_view_.set_light_paper_theme(profile_.preferences.light_paper_staff);
  onboarding_view_.set_light_paper_theme(profile_.preferences.light_paper_staff);
  foundations_view_.set_light_paper_theme(profile_.preferences.light_paper_staff);
  harmony_challenge_view_.set_light_paper_theme(profile_.preferences.light_paper_staff);
  staff_showcase_.set_light_paper_theme(profile_.preferences.light_paper_staff);
  if (profile_.journey.today_completed_epoch_day == current_epoch_day()) {
    today_session_.completed_steps = profile_.journey.today_completed_steps;
  } else {
    today_session_.completed_steps.fill(false);
  }
}

void AppController::try_open_preferred_midi_ports() {
  if (!midi_engine_.is_input_open() && !midi_bar_state_.user_selected_virtual_input) {
    const auto in_ports = midi_engine_.input_ports();
    if (!profile_.preferences.preferred_midi_in.empty()) {
      for (std::size_t i = 0; i < in_ports.size(); ++i) {
        if (in_ports[i].port_name == profile_.preferences.preferred_midi_in ||
            in_ports[i].display_name == profile_.preferences.preferred_midi_in) {
          if (const auto res = midi_engine_.open_input_port(i); res.has_value()) {
            midi_bar_state_.status_banner = "Connected: " + in_ports[i].display_name;
          } else {
            std::cerr << "Warning: failed to open preferred MIDI input port: " << res.error()
                      << '\n';
          }
          break;
        }
      }
    }
    if (!midi_engine_.is_input_open()) {
      if (const auto idx = midi::select_auto_connect_input_port(in_ports); idx.has_value()) {
        if (const auto res = midi_engine_.open_input_port(*idx); res.has_value()) {
          midi_bar_state_.status_banner = "Connected: " + in_ports[*idx].display_name;
        } else {
          std::cerr << "Warning: failed to auto-connect MIDI input port: " << res.error() << '\n';
        }
      }
    }
  }
  if (!midi_engine_.is_output_open() && !profile_.preferences.preferred_midi_out.empty()) {
    const auto out_ports = midi_engine_.output_ports();
    for (std::size_t i = 0; i < out_ports.size(); ++i) {
      if (out_ports[i].port_name == profile_.preferences.preferred_midi_out ||
          out_ports[i].display_name == profile_.preferences.preferred_midi_out) {
        if (const auto res = midi_engine_.open_output_port(i); !res.has_value()) {
          std::cerr << "Warning: failed to open preferred MIDI output port: " << res.error()
                    << '\n';
        }
        break;
      }
    }
  }
}

void AppController::sync_profile_from_views() {
  profile_.flashcard_telemetry = flashcard_view_.engine().telemetry();
  if (const auto best_bpm = warmup_view_.best_clean_bpm(); best_bpm.has_value()) {
    const std::string key_name = core::format_key_name(warmup_view_.key());
    auto& stored = profile_.warmup_key_bpm[key_name];
    stored = std::max(stored, *best_bpm);
  }
  profile_.ear_progress = ear_trainer_view_.progress();
  profile_.repertoire_phrases = companion_view_.phrases();
  profile_.srs_cards.assign(srs_view_.deck().cards().begin(), srs_view_.deck().cards().end());
  profile_.preferences.chord_window_ms = chord_grouper_.window_ms();
  if (!today_session_.active) {
    profile_.preferences.default_bpm = etude_view_.engine().config().bpm;
    profile_.preferences.hand_mode = etude_view_.engine().config().hand_mode;
    profile_.preferences.flashcard_level = flashcard_view_.engine().level();
    profile_.preferences.etude_level = etude_view_.engine().config().difficulty;
  }
  profile_.preferences.etude_source_mode = etude_view_.engine().config().source_mode;
  profile_.preferences.minor_scale_mode = warmup_view_.minor_mode();
  profile_.preferences.warmup_circuit = warmup_view_.circuit_preset();
  profile_.preferences.warmup_show_fingerings = warmup_view_.show_fingerings();
  profile_.preferences.metronome_enabled = etude_view_.metronome_enabled();
  profile_.preferences.companion_chime_enabled = companion_view_.chime_enabled();
  profile_.preferences.companion_dwell_ms = companion_view_.matcher().config().min_dwell_ms;
  profile_.preferences.light_paper_staff = warmup_view_.light_paper_theme();
  if (!cli_.theme_override.has_value()) {
    profile_.preferences.dark_ui_theme = ui::is_dark_theme();
  }
  profile_.preferences.ui_zoom = static_cast<double>(ui::ui_zoom());
  profile_.preferences.piano_remote_enabled = midi_bar_state_.piano_remote_enabled;
  const std::int64_t today_day = current_epoch_day();
  if (profile_.journey.today_completed_epoch_day == today_day ||
      std::ranges::any_of(today_session_.completed_steps, [](bool done) { return done; })) {
    profile_.journey.today_completed_epoch_day = today_day;
    profile_.journey.today_completed_steps = today_session_.completed_steps;
  }
  // Only live-sync NextSessionBookmark while actively practicing in Stage3Lessons so custom
  // bookmarks saved via SessionClosureModal or restored from profile.json on Bench Home are
  // never clobbered.
  const bool actively_in_lessons =
      (active_practice_stage() == core::AutopilotStage::Stage3Lessons) &&
      !session_closure_modal_.is_open() && !mini_performance_context_ &&
      !lesson_view_.is_memory_recall_active();
  if (actively_in_lessons) {
    if (const auto& sc = lesson_view_.engine().score(); !sc.meta.id.empty()) {
      const auto& cfg = lesson_view_.engine().config();
      const char* hand_lbl = cfg.hand_mode == core::LessonHandMode::LeftHand    ? "Left hand"
                             : cfg.hand_mode == core::LessonHandMode::RightHand ? "Right hand"
                                                                                : "Both hands";
      std::string passage = "Full piece";
      if (cfg.custom_bar_range.has_value() && !sc.measures.empty()) {
        const auto [s, e] = *cfg.custom_bar_range;
        const auto s_num = sc.measures[std::min(s, sc.measures.size() - 1U)].bar_number;
        const auto e_num = sc.measures[std::min(e, sc.measures.size() - 1U)].bar_number;
        passage = (s_num == e_num) ? std::format("Bar {}", s_num)
                                   : std::format("Bars {}\xE2\x80\x93{}", s_num, e_num);
      } else if (cfg.phrase_index.has_value() &&
                 *cfg.phrase_index < lesson_view_.engine().phrases().size()) {
        passage = lesson_view_.engine().phrases()[*cfg.phrase_index].label;
      }
      profile_.next_session_bookmark = core::NextSessionBookmark{
          .lesson_id = sc.meta.id,
          .phrase_index = cfg.phrase_index,
          .custom_bar_range = cfg.custom_bar_range,
          .hand_mode = cfg.hand_mode,
          .practice_mode = cfg.practice_mode,
          .target_bpm = lesson_view_.engine().effective_bpm(),
          .summary_label = std::format("{} \xC2\xB7 {}", passage, hand_lbl),
      };
    }
  }
  if (midi_engine_.is_input_open()) {
    profile_.preferences.preferred_midi_in = midi_engine_.active_input_name();
  }
  if (midi_engine_.is_output_open()) {
    profile_.preferences.preferred_midi_out = midi_engine_.active_output_name();
  }
}

void AppController::persist_profile_now() {
  if (profile_load_failed_) {
    return;
  }
#ifdef __EMSCRIPTEN__
  if (!idbfs_hydrated_) {
    return;
  }
#endif
  sync_profile_from_views();
  if (const auto res = core::save_profile_file(profile_path_, profile_); res.has_value()) {
    last_saved_json_ = core::to_json_string(profile_);
    idbfs_sync_to_disk();
  }
}

void AppController::autosave_if_dirty(double now_ms) {
  if (profile_load_failed_) {
    return;
  }
  if ((now_ms - last_autosave_check_ms_) < 750.0) {
    return;
  }
  last_autosave_check_ms_ = now_ms;
#ifdef __EMSCRIPTEN__
  if (!idbfs_hydrated_) {
    return;
  }
#endif
  sync_profile_from_views();
  const std::string cur_json = core::to_json_string(profile_);
  if (cur_json != last_saved_json_) {
    if (const auto res = core::save_profile_file(profile_path_, profile_); res.has_value()) {
      last_saved_json_ = cur_json;
      idbfs_sync_to_disk();
    }
  }
}

void AppController::snapshot_free_practice_baselines() {
  free_practice_baselines_ = SessionBaselines{
      .warmup_runs = warmup_view_.engine().completed_runs(),
      .etude_bars = etude_view_.engine().completed_bars(),
      .etude_hits = etude_view_.engine().hit_targets(),
      .etude_misses = etude_view_.engine().missed_targets(),
      .lesson_runs = lesson_view_.completed_runs(),
      .lesson_revisions = lesson_view_.completed_revisions(),
      .companion_reps = companion_view_.matcher().completed_reps(),
      .srs_reviews = srs_view_.deck().session_reviews(),
      .ear_solved = ear_trainer_view_.engine().melodies_solved(),
      .flashcard_avg_rt_ms = flashcard_view_.engine().session_avg_reaction_ms(),
  };
  free_practice_elapsed_sec_ = 0.0;
}

void AppController::flush_free_practice_activity(std::int64_t today_epoch_day, bool force_flush) {
  const std::uint32_t d_warmup =
      warmup_view_.engine().completed_runs() - free_practice_baselines_.warmup_runs;
  const std::uint32_t d_etude_bars =
      etude_view_.engine().completed_bars() - free_practice_baselines_.etude_bars;
  const std::uint32_t d_etude_hits =
      etude_view_.engine().hit_targets() - free_practice_baselines_.etude_hits;
  const std::uint32_t d_etude_misses =
      etude_view_.engine().missed_targets() - free_practice_baselines_.etude_misses;
  const std::uint32_t d_lesson_runs =
      lesson_view_.completed_runs() - free_practice_baselines_.lesson_runs;
  const std::uint32_t d_lesson_revs =
      lesson_view_.completed_revisions() - free_practice_baselines_.lesson_revisions;
  const std::uint32_t d_companion =
      companion_view_.matcher().completed_reps() - free_practice_baselines_.companion_reps;
  const std::uint32_t d_srs =
      srs_view_.deck().session_reviews() - free_practice_baselines_.srs_reviews;
  const std::uint32_t d_ear =
      ear_trainer_view_.engine().melodies_solved() - free_practice_baselines_.ear_solved;

  const bool has_completed_activity =
      (d_warmup > 0U || d_etude_bars > 0U || d_lesson_runs > 0U || d_lesson_revs > 0U ||
       d_companion > 0U || d_srs > 0U || d_ear > 0U);
  const double min_sec = force_flush ? 10.0 : 60.0;
  if (!has_completed_activity && free_practice_elapsed_sec_ < min_sec) {
    return;
  }

  const auto& score = lesson_view_.engine().score();
  std::string kind = "free";
  std::string lesson_id{};
  std::string lesson_title{};
  std::string key_name = core::format_key_name(core::weekly_key_at(profile_.weekly_key.key_index));

  if ((app_mode_ == AppMode::FreePractice && free_stage_ == core::AutopilotStage::Stage3Lessons) ||
      d_lesson_runs > 0U || d_lesson_revs > 0U) {
    kind = score.meta.is_imported ? "my_pieces" : "curriculum";
    lesson_id = score.meta.id;
    lesson_title = score.meta.title;
    if (!score.meta.id.empty()) {
      key_name = core::format_key_name(score.meta.key);
    }
  } else if (app_mode_ == AppMode::FreePractice || app_mode_ == AppMode::CompanionTool) {
    kind = "skill_lab";
  }

  const int elapsed_sec = std::max(has_completed_activity ? 1 : 0,
                                   static_cast<int>(std::round(free_practice_elapsed_sec_)));
  const double etude_acc =
      (d_etude_hits + d_etude_misses) == 0U
          ? 0.0
          : static_cast<double>(d_etude_hits) / static_cast<double>(d_etude_hits + d_etude_misses);

  core::record_practice_activity(
      profile_, core::PracticeHistoryEntry{
                    .epoch_day = today_epoch_day,
                    .date_iso = core::format_epoch_day_iso(today_epoch_day),
                    .duration_sec = elapsed_sec,
                    .key_name = std::move(key_name),
                    .flashcard_accuracy = flashcard_view_.engine().session_accuracy(),
                    .flashcard_avg_rt_ms = flashcard_view_.engine().session_avg_reaction_ms(),
                    .etude_accuracy = etude_acc,
                    .lesson_runs_completed = d_lesson_runs,
                    .lesson_revisions_completed = d_lesson_revs,
                    .active_lesson_title = std::move(lesson_title),
                    .companion_reps = d_companion,
                    .srs_cards_reviewed = d_srs,
                    .ear_melodies_solved = d_ear,
                    .session_kind = std::move(kind),
                    .active_lesson_id = std::move(lesson_id),
                });
  snapshot_free_practice_baselines();
  persist_profile_now();
}

void AppController::launch_today_step(std::size_t step_index, double now_ms,
                                      std::int64_t today_epoch_day) {
  cleanup_stage_transitions(now_ms);
  const std::size_t clamped_idx = std::min<std::size_t>(step_index, 3U);
  today_session_.plan =
      core::build_daily_plan(profile_, lesson_library_, today_epoch_day,
                             today_session_.completed_steps, foundations_view_.engine().catalog());
  today_session_.active = true;
  today_session_.current_step_index = clamped_idx;
  today_session_.step_goal_reached = false;
  today_session_.evidence_summary.clear();
  today_session_.offer_reading_promotion = false;
  today_session_.step1_subphase = 0;
  today_session_.step2_subphase = 0;

  const auto& step = today_session_.plan.steps[clamped_idx];
  const auto key = core::weekly_key_at(step.key_index);
  const std::string key_name = core::format_key_name(key);

  if (clamped_idx == 0U) {
    active_technique_checkpoint_id_ = step.due_technique_checkpoint_id;
    if (step.step1_focus == core::Step1Focus::PinnedRefresher) {
      if (const auto u0 = core::parse_foundation_lesson_id(step.target_lesson_id); u0.has_value()) {
        launch_unit0_lesson(*u0, "Today \xC2\xB7 Step 1 of 4", now_ms);
        return;
      }
      if (lesson_library_.find_lesson(step.target_lesson_id) != nullptr) {
        (void)select_active_lesson(step.target_lesson_id, now_ms, false, false);
        lesson_view_.set_studio_tools_open(false);
        lesson_view_.set_breadcrumb_origin("Today \xC2\xB7 Step 1 of 4");
        lesson_view_.set_suppress_back_button(true);
        free_stage_ = core::AutopilotStage::Stage3Lessons;
      }
    } else {
      double saved_bpm = core::kDefaultWarmUpBpm;
      if (const auto it = profile_.warmup_key_bpm.find(key_name);
          it != profile_.warmup_key_bpm.end()) {
        saved_bpm = it->second;
      }
      warmup_view_.set_weekly_key(key, profile_.preferences.minor_scale_mode, saved_bpm);
      warmup_view_.set_exercise(step.quick_one_octave_warmup
                                    ? core::WarmUpExerciseKind::ScaleOnly
                                    : core::WarmUpExerciseKind::FullCircuit);
      free_stage_ = core::AutopilotStage::Stage1WarmUp;
    }
  } else if (clamped_idx == 1U) {
    flashcard_view_.mutable_engine().reset_session_metrics();
    flashcard_view_.set_level(core::flashcard_level_for_reading_level(step.reading_level), now_ms);
    flashcard_view_.set_key(key, profile_.preferences.minor_scale_mode, now_ms);
    const bool is_unit0 = core::parse_foundation_lesson_id(profile_.active_lesson_id).has_value();
    auto etude_cfg = core::recommended_etude_config_for_reading_level(
        step.reading_level, key, profile_.preferences.minor_scale_mode, is_unit0);
    etude_cfg.source_mode = etude_view_.engine().config().source_mode;
    etude_cfg.seed = etude_view_.engine().config().seed;
    today_session_.step2_slow_pulse_bpm = etude_cfg.bpm;
    etude_view_.mutable_engine().configure(etude_cfg);
    free_stage_ = core::AutopilotStage::Stage2AFlashcards;
  } else if (clamped_idx == 2U) {
    if (const auto u0 = core::parse_foundation_lesson_id(step.target_lesson_id); u0.has_value()) {
      launch_unit0_lesson(*u0, "Today \xC2\xB7 Step 3 of 4", now_ms);
      return;
    }
    if (step.has_due_trouble_spot && step.trouble_spot_index < profile_.trouble_spot_queue.size()) {
      launch_trouble_spot_drill(step.trouble_spot_index, now_ms);
    } else if (!step.target_lesson_id.empty()) {
      (void)select_active_lesson(step.target_lesson_id, now_ms, true);
    }
    lesson_view_.set_studio_tools_open(false);
    lesson_view_.set_breadcrumb_origin("Today \xC2\xB7 Step 3 of 4");
    lesson_view_.set_suppress_back_button(true);
    free_stage_ = core::AutopilotStage::Stage3Lessons;
  } else {
    if (step.step4_rotation == core::Step4Rotation::MemoryRecall &&
        !step.target_lesson_id.empty()) {
      if (const auto* sc = lesson_library_.find_lesson(step.target_lesson_id); sc != nullptr) {
        const auto it = profile_.lesson_progress.find(sc->meta.id);
        const core::LessonProgress prog =
            (it != profile_.lesson_progress.end()) ? it->second : core::LessonProgress{};
        const auto lvl = prog.memory_map_clean ? core::MemoryFadeLevel::BlankMemory
                                               : core::MemoryFadeLevel::HarmonyMapOnly;
        lesson_view_.launch_memory_recall(*sc, prog, lvl, step.linked_srs_card_id);
        lesson_view_.set_studio_tools_open(false);
        lesson_view_.set_breadcrumb_origin("Today \xC2\xB7 Step 4 of 4");
        lesson_view_.set_suppress_back_button(true);
        free_stage_ = core::AutopilotStage::Stage3Lessons;
      } else {
        ear_trainer_view_.set_key(key);
        ear_trainer_view_.trigger_replay(now_ms, pending_playback_);
        free_stage_ = core::AutopilotStage::Stage4BEarTrainer;
      }
    } else if (step.step4_rotation == core::Step4Rotation::MiniPerformance &&
               !step.target_lesson_id.empty()) {
      // Do NOT overwrite profile_.active_lesson_id when performing a mastered Concert piece.
      (void)select_active_lesson(step.target_lesson_id, now_ms, false, false);
      lesson_view_.mutable_engine().set_phrase_index(std::nullopt);
      lesson_view_.mutable_engine().set_hand_mode(core::LessonHandMode::HandsTogether);
      lesson_view_.mutable_engine().set_practice_mode(core::LessonPracticeMode::SteadyPulse);
      lesson_view_.set_studio_tools_open(false);
      lesson_view_.set_breadcrumb_origin("Today \xC2\xB7 Step 4 of 4");
      lesson_view_.set_suppress_back_button(true);
      mini_performance_context_ = true;
      free_stage_ = core::AutopilotStage::Stage3Lessons;
      show_hud_toast("Mini-Performance: press Record, play through & listen back", now_ms);
    } else {
      ear_trainer_view_.set_key(key);
      ear_trainer_view_.trigger_replay(now_ms, pending_playback_);
      free_stage_ = core::AutopilotStage::Stage4BEarTrainer;
    }
  }

  today_session_.base_warmup_runs = warmup_view_.engine().completed_runs();
  today_session_.base_flashcard_attempts = flashcard_view_.engine().session_attempts();
  today_session_.base_etude_bars = etude_view_.engine().completed_bars();
  today_session_.base_etude_hits = etude_view_.engine().hit_targets();
  today_session_.base_etude_misses = etude_view_.engine().missed_targets();
  today_session_.base_lesson_runs = lesson_view_.completed_runs();
  today_session_.last_seen_step3_runs = lesson_view_.completed_runs();
  today_session_.step3_clean_runs = 0;
  today_session_.last_seen_step4_runs = lesson_view_.completed_runs();
  today_session_.step4_clean_runs = 0;
  today_session_.base_ear_solved = ear_trainer_view_.engine().melodies_solved();
  today_session_.step2_acc_hint_shown = false;
  today_session_.step2_etude_acc_hint_shown = false;
  today_session_.step2_completed_in_wait_mode = false;
  today_session_.step2_steady_pulse_followup = false;
  app_mode_ = AppMode::FreePractice;
}

void AppController::launch_unit0_lesson(core::FoundationLessonId id, std::string origin,
                                        double now_ms) {
  cleanup_stage_transitions(now_ms);
  unit0_completion_recorded_ = false;
  foundations_view_.load_lesson(id, std::move(origin));
  app_mode_ = AppMode::Foundations;
}

void AppController::complete_unit0_lesson(core::FoundationLessonId id, std::int64_t today_epoch_day,
                                          double now_ms) {
  if (unit0_completion_recorded_) {
    return;
  }
  unit0_completion_recorded_ = true;
  const std::string id_str(core::foundation_lesson_id_string(id));
  auto& lp = profile_.lesson_progress[id_str];
  lp.status = core::LessonMasteryStatus::Mastered;
  lp.best_accuracy = 1.0;
  lp.last_practiced_epoch_day = today_epoch_day;
  std::erase(profile_.onboarding.pinned_refresher_ids, id_str);
  // Advance brand-new active_lesson_id through Unit 0 -> t1_01 as lessons finish.
  if (profile_.active_lesson_id == id_str) {
    const int next_u = static_cast<int>(id) + 1;
    if (next_u < 6) {
      profile_.active_lesson_id = std::string(
          core::foundation_lesson_id_string(static_cast<core::FoundationLessonId>(next_u)));
    } else {
      profile_.active_lesson_id = "t1_01";
    }
  }
  if (today_session_.active && today_session_.current_step_index == 0U) {
    const auto& step = today_session_.plan.steps[0];
    if (step.include_key_warmup_after_refresher && today_session_.step1_subphase == 0) {
      today_session_.step1_subphase = 1;
      const auto key = core::weekly_key_at(step.key_index);
      const std::string key_name = core::format_key_name(key);
      double saved_bpm = core::kDefaultWarmUpBpm;
      if (const auto it = profile_.warmup_key_bpm.find(key_name);
          it != profile_.warmup_key_bpm.end()) {
        saved_bpm = it->second;
      }
      warmup_view_.set_weekly_key(key, profile_.preferences.minor_scale_mode, saved_bpm);
      warmup_view_.set_exercise(core::WarmUpExerciseKind::FullCircuit);
      today_session_.base_warmup_runs = warmup_view_.engine().completed_runs();
      free_stage_ = core::AutopilotStage::Stage1WarmUp;
      app_mode_ = AppMode::FreePractice;
      persist_profile_now();
      show_hud_toast("Refresher complete! Now run your " + key_name + " key circuit", now_ms);
      return;
    }
    today_session_.completed_steps[0] = true;
    today_session_.step_goal_reached = true;
    today_session_.evidence_summary =
        std::format("Unit 0 refresher ({}) cleared", foundations_view_.engine().meta().title);
  } else if (today_session_.active && today_session_.current_step_index == 2U) {
    today_session_.completed_steps[2] = true;
    today_session_.step_goal_reached = true;
    today_session_.evidence_summary =
        std::format("Unit 0 ({}) completed", foundations_view_.engine().meta().title);
  }
  persist_profile_now();
  show_hud_toast("Unit 0 Mini-Lesson Mastered!", now_ms);
}

void AppController::toggle_take_recording(double now_ms, std::int64_t today_epoch_day) {
  if (take_recorder_.is_recording()) {
    core::RecordedTake take = take_recorder_.stop_recording(now_ms, today_epoch_day, true);
    if (take.events.empty()) {
      show_hud_toast("No notes captured — play a phrase while recording", now_ms);
      return;
    }
    active_take_ = std::move(take);
    active_take_saved_ = false;
    show_hud_toast("Take captured — press Play My Take to listen back", now_ms);
  } else {
    stop_take_replay(now_ms);
    for (const auto& act : playback_scheduler_.panic_all_notes_off()) {
      send_outbound_note_logged(act.note, 0, act.channel, false, now_ms);
    }
    const auto& sc = lesson_view_.engine().score();
    take_recorder_.start_recording(sc.meta.id, lesson_view_.engine().effective_bpm(), now_ms);
    active_take_.reset();
    active_take_saved_ = false;
    show_hud_toast("Recording started — play freely, press Stop when done", now_ms);
  }
}

void AppController::start_take_replay(double now_ms) {
  if (!active_take_.has_value()) {
    return;
  }
  auto replay_notes = core::build_playback_notes(*active_take_);
  for (const auto& act : playback_scheduler_.panic_all_notes_off()) {
    send_outbound_note_logged(act.note, 0, act.channel, false, now_ms);
  }
  cached_replay_notes_ = std::move(replay_notes);
  if (cached_replay_notes_.empty()) {
    show_hud_toast("Nothing to play back in this take", now_ms);
    return;
  }
  std::vector<midi::ScheduledMidiNote> batch;
  batch.reserve(cached_replay_notes_.size());
  for (const auto& n : cached_replay_notes_) {
    batch.push_back(midi::ScheduledMidiNote{
        .note = n.midi,
        .velocity = n.velocity,
        .start_ms = now_ms + n.start_ms,
        .duration_ms = n.duration_ms,
        .channel = n.channel,
    });
  }
  playback_scheduler_.schedule_batch(batch);
  replaying_take_ = true;
  take_replay_start_ms_ = now_ms;
}

void AppController::stop_take_replay(double now_ms) {
  if (!replaying_take_) {
    return;
  }
  replaying_take_ = false;
  cached_replay_notes_.clear();
  for (const auto& act : playback_scheduler_.panic_all_notes_off()) {
    send_outbound_note_logged(act.note, 0, act.channel, false, now_ms);
  }
}

void AppController::keep_active_take(double now_ms, std::int64_t today_epoch_day) {
  if (!active_take_.has_value() || active_take_->lesson_id.empty()) {
    return;
  }
#ifdef __EMSCRIPTEN__
  if (!idbfs_hydrated_) {
    show_hud_toast("Storage still loading — try saving take again in a moment", now_ms);
    return;
  }
#endif
  const std::filesystem::path take_path =
      takes_dir_ / core::sanitize_take_filename(active_take_->lesson_id);
  const auto saved = core::save_take_file(take_path, *active_take_);
  if (!saved.has_value()) {
    show_hud_toast("Could not save take: " + saved.error(), now_ms);
    return;
  }
  idbfs_sync_to_disk();
  auto& lp = profile_.lesson_progress[active_take_->lesson_id];
  lp.last_recorded_epoch_day = today_epoch_day;
  lp.recorded_bpm = active_take_->bpm;
  active_take_saved_ = true;

  if (today_session_.active && today_session_.current_step_index == 3U &&
      today_session_.plan.steps[3].step4_rotation == core::Step4Rotation::MiniPerformance) {
    today_session_.step_goal_reached = true;
    today_session_.completed_steps[3] = true;
    today_session_.evidence_summary = "Mini-Performance recorded & saved";
    core::advance_step4_rotation(profile_);
  }

  persist_profile_now();
  audio_synth_.play_confirmation_chime();
  show_hud_toast("Take saved locally!", now_ms);
}

void AppController::play_saved_take_for_lesson(std::string_view lesson_id, double now_ms) {
  const std::filesystem::path take_path = takes_dir_ / core::sanitize_take_filename(lesson_id);
  const auto loaded = core::load_take_file(take_path);
  if (!loaded.has_value()) {
    show_hud_toast("No saved take found for this piece yet", now_ms);
    return;
  }
  active_take_ = *loaded;
  active_take_saved_ = true;
  start_take_replay(now_ms);
  show_hud_toast("Playing your last saved take", now_ms);
}

void AppController::sync_take_ui_state(double now_ms) {
  const std::string& cur_id = lesson_view_.engine().score().meta.id;
  if (active_take_.has_value() && !cur_id.empty() && active_take_->lesson_id != cur_id &&
      !replaying_take_) {
    active_take_.reset();
    active_take_saved_ = false;
  }
  ui::TakeUiState st{};
  st.is_recording = take_recorder_.is_recording();
  st.recording_elapsed_ms = take_recorder_.elapsed_ms(now_ms);
  st.recording_note_count = take_recorder_.recorded_note_count();
  st.has_active_take = active_take_.has_value();
  st.active_take_saved = active_take_saved_;
  st.is_replaying_take = replaying_take_;
  if (active_take_.has_value()) {
    st.replay_duration_ms = active_take_->duration_ms;
    if (replaying_take_) {
      st.replay_elapsed_ms = std::clamp(now_ms - take_replay_start_ms_, 0.0, st.replay_duration_ms);
      if (st.replay_elapsed_ms >= st.replay_duration_ms && st.replay_duration_ms > 0.0) {
        replaying_take_ = false;
        cached_replay_notes_.clear();
        st.is_replaying_take = false;
      } else {
        st.replay_active_notes = core::active_replay_midi_notes(
            std::span<const core::LessonPlaybackNote>(cached_replay_notes_), st.replay_elapsed_ms);
      }
    }
  }
  st.mini_performance_context = mini_performance_context_;
  lesson_view_.set_take_state(std::move(st));
}

void AppController::update_today_goal_progress(double now_ms, std::int64_t today_epoch_day) {
  (void)today_epoch_day;
  if (!today_session_.active || today_session_.step_goal_reached) {
    return;
  }
  const auto& step = today_session_.plan.steps[today_session_.current_step_index];

  if (today_session_.current_step_index == 0U) {
    if (app_mode_ == AppMode::RhythmTap &&
        rhythm_tap_view_.engine().state() == core::RhythmPlaybackState::Completed) {
      today_session_.step_goal_reached = true;
      today_session_.completed_steps[0] = true;
      today_session_.evidence_summary =
          std::format("{} warm-up + Rhythm Tap ({:.0f}%)", step.key_name,
                      rhythm_tap_view_.engine().accuracy() * 100.0);
      return;
    }
    if (app_mode_ == AppMode::HarmonyLab && harmony_challenge_view_.engine().is_complete()) {
      today_session_.step_goal_reached = true;
      today_session_.completed_steps[0] = true;
      today_session_.evidence_summary =
          std::format("{} warm-up + Harmony Lab complete", step.key_name);
      return;
    }
    if (app_mode_ != AppMode::FreePractice) {
      return;
    }
    if (step.step1_focus == core::Step1Focus::PinnedRefresher &&
        free_stage_ == core::AutopilotStage::Stage3Lessons) {
      if (lesson_view_.completed_runs() > today_session_.base_lesson_runs) {
        today_session_.step_goal_reached = true;
        today_session_.completed_steps[0] = true;
        today_session_.evidence_summary = "Refresher cleared cleanly";
        std::erase(profile_.onboarding.pinned_refresher_ids, step.target_lesson_id);
        persist_profile_now();
      }
    } else if (warmup_view_.engine().completed_runs() > today_session_.base_warmup_runs) {
      if (today_session_.step1_subphase == 0 &&
          step.step1_micro_drill_kind == core::Step1MicroDrillKind::RhythmTap &&
          !step.micro_drill_id.empty()) {
        today_session_.step1_subphase = 1;
        rhythm_tap_view_.select_preset_by_id(step.micro_drill_id);
        app_mode_ = AppMode::RhythmTap;
        show_hud_toast("Warm-up done! Quick 2-bar Rhythm Tap", now_ms);
      } else if (today_session_.step1_subphase == 0 &&
                 step.step1_micro_drill_kind == core::Step1MicroDrillKind::HarmonyLab &&
                 !step.micro_drill_id.empty()) {
        today_session_.step1_subphase = 1;
        harmony_challenge_view_.select_preset_by_id(step.micro_drill_id);
        app_mode_ = AppMode::HarmonyLab;
        show_hud_toast("Warm-up done! Quick Harmony Lab cadence", now_ms);
      } else {
        today_session_.step_goal_reached = true;
        today_session_.completed_steps[0] = true;
        today_session_.evidence_summary = std::format("{} warm-up complete", step.key_name);
      }
    }
  } else if (app_mode_ != AppMode::FreePractice) {
    return;
  } else if (today_session_.current_step_index == 1U) {
    if (today_session_.step2_subphase == 0) {
      const int done_fc = static_cast<int>(flashcard_view_.engine().session_attempts() -
                                           today_session_.base_flashcard_attempts);
      const double fc_acc = flashcard_view_.engine().session_accuracy();
      const bool acc_met = (fc_acc >= 0.75) || (done_fc >= step.flashcard_goal * 2);
      if (done_fc >= step.flashcard_goal && acc_met) {
        today_session_.step2_subphase = 1;
        today_session_.base_etude_bars = etude_view_.engine().completed_bars();
        today_session_.base_etude_hits = etude_view_.engine().hit_targets();
        today_session_.base_etude_misses = etude_view_.engine().missed_targets();
        free_stage_ = core::AutopilotStage::Stage2BEtudes;
        const bool wait_mode =
            (etude_view_.engine().config().timing_mode == core::EtudeTimingMode::WaitForNote);
        show_hud_toast(wait_mode ? "Flashcards done! Play the highlighted note at your own pace"
                                 : "Flashcards done! Now read fresh passages in steady pulse",
                       now_ms);
      } else if (done_fc >= step.flashcard_goal && !today_session_.step2_acc_hint_shown) {
        today_session_.step2_acc_hint_shown = true;
        show_hud_toast("Aim for 75%+ accuracy — keep drilling a few more shapes", now_ms);
      }
    } else {
      const int done_bars =
          static_cast<int>(etude_view_.engine().completed_bars() - today_session_.base_etude_bars);
      const std::uint32_t e_hits =
          etude_view_.engine().hit_targets() - today_session_.base_etude_hits;
      const std::uint32_t e_misses =
          etude_view_.engine().missed_targets() - today_session_.base_etude_misses;
      const double etude_acc = (e_hits + e_misses > 0U) ? static_cast<double>(e_hits) /
                                                              static_cast<double>(e_hits + e_misses)
                                                        : 1.0;

      if (today_session_.step2_steady_pulse_followup) {
        if (done_bars >= 4) {
          etude_view_.stop();
          today_session_.step_goal_reached = true;
          today_session_.completed_steps[1] = true;
          today_session_.step2_completed_in_wait_mode = false;
          today_session_.step2_steady_pulse_followup = false;
          const bool used_steady_pulse =
              (etude_view_.engine().config().timing_mode == core::EtudeTimingMode::SteadyPulse);
          today_session_.evidence_summary =
              used_steady_pulse
                  ? std::format("Steady-Pulse ({:.0f} BPM) \xC2\xB7 1 passage \xC2\xB7 {:.0f}% "
                                "accuracy",
                                etude_view_.engine().config().bpm, etude_acc * 100.0)
                  : std::format("Wait-for-Note \xC2\xB7 1 passage \xC2\xB7 {:.0f}% accuracy",
                                etude_acc * 100.0);
          if (core::record_sight_reading_session(profile_, etude_acc, 0.0, used_steady_pulse,
                                                 false)) {
            today_session_.offer_reading_promotion = true;
          }
          persist_profile_now();
        }
      } else {
        const int target_bars = step.etude_passage_goal * 4;
        const bool acc_met = (etude_acc >= 0.80) || (done_bars >= target_bars * 2);
        if (done_bars >= target_bars && acc_met) {
          etude_view_.stop();
          today_session_.step_goal_reached = true;
          today_session_.completed_steps[1] = true;
          const bool used_steady_pulse =
              (etude_view_.engine().config().timing_mode == core::EtudeTimingMode::SteadyPulse);
          today_session_.step2_completed_in_wait_mode = !used_steady_pulse;
          const double fc_acc = flashcard_view_.engine().session_accuracy();
          const double combined_acc = std::min(fc_acc, etude_acc);
          const double rt = flashcard_view_.engine().session_avg_reaction_ms();
          const int done_passages = std::max(step.etude_passage_goal, done_bars / 4);
          today_session_.evidence_summary = std::format(
              "{} flashcards \xC2\xB7 {} {} \xC2\xB7 {:.0f}% accuracy", step.flashcard_goal,
              done_passages, done_passages == 1 ? "passage" : "passages", combined_acc * 100.0);
          if (core::record_sight_reading_session(profile_, combined_acc, rt, used_steady_pulse,
                                                 true)) {
            today_session_.offer_reading_promotion = true;
          }
          persist_profile_now();
        } else if (done_bars >= target_bars && !today_session_.step2_etude_acc_hint_shown) {
          today_session_.step2_etude_acc_hint_shown = true;
          show_hud_toast("Aim for 80%+ accuracy \xE2\x80\x94 try one cleaner passage", now_ms);
        }
      }
    }
  } else if (today_session_.current_step_index == 2U) {
    const std::uint32_t cur_runs = lesson_view_.completed_runs();
    if (cur_runs > today_session_.last_seen_step3_runs) {
      today_session_.last_seen_step3_runs = cur_runs;
      if (lesson_view_.last_run_accuracy() >= 0.85) {
        ++today_session_.step3_clean_runs;
      } else {
        show_hud_toast("Aim for 85%+ accuracy to log this guided pass", now_ms);
      }
    }
    if (today_session_.step3_clean_runs >= step.lesson_milestone_goal) {
      today_session_.step_goal_reached = true;
      today_session_.completed_steps[2] = true;
      today_session_.evidence_summary =
          std::format("{} clean guided {} completed", today_session_.step3_clean_runs,
                      today_session_.step3_clean_runs == 1 ? "pass" : "passes");
      persist_profile_now();
    }
  } else if (today_session_.current_step_index == 3U) {
    if (step.step4_rotation == core::Step4Rotation::EarAndHarmony) {
      const int done_ear = static_cast<int>(ear_trainer_view_.engine().melodies_solved() -
                                            today_session_.base_ear_solved);
      if (done_ear >= step.lock_in_goal) {
        today_session_.step_goal_reached = true;
        today_session_.completed_steps[3] = true;
        today_session_.evidence_summary =
            std::format("{} ear prompts solved in {}", done_ear, step.key_name);
        core::advance_step4_rotation(profile_);
        persist_profile_now();
      }
    } else {
      const std::uint32_t cur_runs = lesson_view_.completed_runs();
      if (cur_runs > today_session_.last_seen_step4_runs) {
        today_session_.last_seen_step4_runs = cur_runs;
        const bool is_mem = (step.step4_rotation == core::Step4Rotation::MemoryRecall);
        const bool clean_pass = is_mem ? (lesson_view_.last_run_accuracy() >= 0.80 &&
                                          lesson_view_.last_run_memory_peeks() <= 2U)
                                       : (lesson_view_.last_run_accuracy() >= 0.80);
        if (clean_pass) {
          ++today_session_.step4_clean_runs;
        } else if (is_mem) {
          show_hud_toast("Aim for 80%+ recall with 2 or fewer peeks", now_ms);
        } else {
          show_hud_toast("Aim for 80%+ accuracy on your mini-performance", now_ms);
        }
      }
      if (today_session_.step4_clean_runs >= step.lock_in_goal) {
        today_session_.step_goal_reached = true;
        today_session_.completed_steps[3] = true;
        today_session_.evidence_summary = "Lock-it-in playthrough complete";
        core::advance_step4_rotation(profile_);
        persist_profile_now();
      }
    }
  }
}

void AppController::finish_today_step_and_advance(bool skip, double now_ms,
                                                  std::int64_t today_epoch_day) {
  if (!today_session_.active) {
    return;
  }
  if (!skip) {
    today_session_.completed_steps[today_session_.current_step_index] = true;
    persist_profile_now();
  }
  if (today_session_.current_step_index + 1U < 4U) {
    launch_today_step(today_session_.current_step_index + 1U, now_ms, today_epoch_day);
  } else {
    cleanup_stage_transitions(now_ms);
    today_session_.active = false;
    flush_free_practice_activity(today_epoch_day, true);
    persist_profile_now();
    app_mode_ = AppMode::Home;
    sidebar_collapsed_ = false;
    if (!skip && !lesson_view_.engine().score().meta.id.empty()) {
      open_session_closure(now_ms, today_epoch_day);
    } else {
      show_hud_toast("Today's practice complete!", now_ms);
    }
  }
}

void AppController::promote_lesson_to_srs(std::string_view lesson_id, std::int64_t today_epoch_day,
                                          double now_ms) {
  const auto* score = lesson_library_.find_lesson(lesson_id);
  if (score == nullptr) {
    return;
  }
  std::string hint;
  for (std::size_t b = 0; b < score->measures.size() && b < 4U; ++b) {
    for (const auto& ha : score->measures[b].harmony) {
      if (!ha.chord_symbol.empty()) {
        if (!hint.empty()) {
          hint += " -> ";
        }
        hint += ha.chord_symbol;
      }
    }
  }
  if (hint.empty()) {
    hint = core::format_key_name(score->meta.key);
  }
  core::SrsCard card{};
  card.id = "srs_lesson_" + score->meta.id;
  card.piece_name = score->meta.title;
  card.section_name = std::format("Tier {} ({} bars)", score->meta.tier, score->measures.size());
  card.chord_roadmap_hint = hint;
  card.due_epoch_day = today_epoch_day + 1;
  card.lesson_id = score->meta.id;
  if (srs_view_.deck().find_card(card.id) == nullptr) {
    (void)srs_view_.mutable_deck().add_card(std::move(card));
  }
  profile_.lesson_progress[score->meta.id].added_to_srs = true;
  persist_profile_now();
  show_hud_toast("Added to Memory Review", now_ms);
}

void AppController::launch_trouble_spot_drill(std::size_t queue_index, double now_ms) {
  if (queue_index >= profile_.trouble_spot_queue.size()) {
    return;
  }
  const core::TroubleSpotCard card = profile_.trouble_spot_queue[queue_index];
  const core::LessonScore* score = lesson_library_.find_lesson(card.lesson_id);
  if (score == nullptr) {
    return;
  }
  cleanup_stage_transitions(now_ms);
  profile_.active_lesson_id = score->meta.id;
  const auto it = profile_.lesson_progress.find(score->meta.id);
  const core::LessonProgress prog =
      (it != profile_.lesson_progress.end()) ? it->second : core::LessonProgress{};
  lesson_view_.launch_trouble_spot_drill(*score, prog, card);
  free_stage_ = core::AutopilotStage::Stage3Lessons;
  app_mode_ = AppMode::FreePractice;
  persist_profile_now();
  show_hud_toast(std::format("Focus spot: {} (Bars {}-{})", score->meta.title,
                             card.start_bar_index + 1U, card.end_bar_index + 1U),
                 now_ms);
}

void AppController::resume_active_piece_from_bench(double now_ms, bool two_min_quick_run) {
  cleanup_stage_transitions(now_ms);
  std::string target_id = profile_.active_lesson_id;
  if (profile_.next_session_bookmark.has_value() &&
      lesson_library_.find_lesson(profile_.next_session_bookmark->lesson_id) != nullptr) {
    target_id = profile_.next_session_bookmark->lesson_id;
  }
  if (!select_active_lesson(target_id, now_ms, false)) {
    if (!lesson_library_.built_in_lessons().empty()) {
      (void)select_active_lesson(lesson_library_.built_in_lessons().front()->meta.id, now_ms,
                                 false);
    }
  }
  if (two_min_quick_run) {
    auto cfg = lesson_view_.engine().config();
    cfg.practice_mode = core::LessonPracticeMode::WaitForNote;
    cfg.loop_phrase = false;
    cfg.custom_bar_range.reset();
    if (!lesson_view_.engine().phrases().empty() && !cfg.phrase_index.has_value()) {
      cfg.phrase_index = 0U;
    }
    lesson_view_.mutable_engine().configure(cfg);
    show_hud_toast("2-Min Quick Run: 1 clean pass", now_ms);
  } else if (profile_.next_session_bookmark.has_value() &&
             profile_.next_session_bookmark->lesson_id == lesson_view_.engine().score().meta.id) {
    const auto& bm = *profile_.next_session_bookmark;
    auto cfg = lesson_view_.engine().config();
    cfg.practice_mode = bm.practice_mode;
    cfg.hand_mode = bm.hand_mode;
    cfg.phrase_index = bm.phrase_index;
    cfg.custom_bar_range = bm.custom_bar_range;
    if (bm.target_bpm >= 36.0) {
      cfg.tempo_step = core::TempoLadderStep::Custom;
      cfg.custom_bpm = bm.target_bpm;
    }
    lesson_view_.mutable_engine().configure(cfg);
  }
  lesson_view_.set_active_tab(ui::LessonViewTab::Practice);
  free_stage_ = core::AutopilotStage::Stage3Lessons;
  app_mode_ = AppMode::FreePractice;
}

void AppController::launch_piece_key_warmup(double now_ms) {
  cleanup_stage_transitions(now_ms);
  const auto& sc = lesson_view_.engine().score();
  if (!sc.meta.id.empty()) {
    warmup_view_.mutable_engine().configure_for_piece(sc);
    return_to_piece_title_ = sc.meta.title;
  } else {
    const core::KeySignature k = core::weekly_key_at(profile_.weekly_key.key_index);
    const std::string key_name = core::format_key_name(k);
    double saved_bpm = core::kDefaultWarmUpBpm;
    if (const auto it = profile_.warmup_key_bpm.find(key_name);
        it != profile_.warmup_key_bpm.end()) {
      saved_bpm = it->second;
    }
    warmup_view_.set_weekly_key(k, profile_.preferences.minor_scale_mode, saved_bpm);
  }
  const std::string key_name = core::format_key_name(warmup_view_.key());
  free_stage_ = core::AutopilotStage::Stage1WarmUp;
  app_mode_ = AppMode::FreePractice;
  show_hud_toast("90s Warm-Up: " + key_name, now_ms);
}

void AppController::launch_piece_flashcards(std::size_t start_bar, std::size_t end_bar,
                                            double now_ms) {
  cleanup_stage_transitions(now_ms);
  const auto& sc = lesson_view_.engine().score();
  const std::size_t count =
      flashcard_view_.mutable_engine().seed_from_score_bars(sc, start_bar, end_bar, now_ms);
  return_to_piece_title_ = sc.meta.title;
  free_stage_ = core::AutopilotStage::Stage2AFlashcards;
  app_mode_ = AppMode::FreePractice;
  show_hud_toast(std::format("Drilling {} Shapes (Bars {}\xE2\x80\x93{})", count, start_bar + 1U,
                             end_bar + 1U),
                 now_ms);
}

void AppController::launch_piece_etude(double now_ms) {
  cleanup_stage_transitions(now_ms);
  const auto& sc = lesson_view_.engine().score();
  etude_view_.mutable_engine().configure_for_piece(sc);
  return_to_piece_title_ = sc.meta.title;
  free_stage_ = core::AutopilotStage::Stage2BEtudes;
  app_mode_ = AppMode::FreePractice;
  show_hud_toast("Sight-Reading in " + core::format_key_name(sc.meta.key), now_ms);
}

void AppController::capture_lesson_session_baseline(double now_ms) {
  const std::string& lid = lesson_view_.engine().score().meta.id;
  if (lid.empty()) {
    return;
  }
  if (session_baseline_lesson_id_ != lid) {
    session_baseline_lesson_id_ = lid;
    const auto it = profile_.lesson_progress.find(lid);
    session_baseline_progress_ =
        (it != profile_.lesson_progress.end()) ? it->second : core::LessonProgress{};
    lesson_session_start_ms_ = now_ms;
    encore_completed_this_session_ = false;
  }
}

void AppController::open_session_closure(double now_ms, std::int64_t today_epoch_day) {
  (void)today_epoch_day;
  const auto& sc = lesson_view_.engine().score();
  if (sc.meta.id.empty()) {
    return;
  }
  capture_lesson_session_baseline(now_ms);
  const auto it = profile_.lesson_progress.find(sc.meta.id);
  const core::LessonProgress after_prog =
      (it != profile_.lesson_progress.end()) ? it->second : core::LessonProgress{};
  const int focused_sec =
      std::max(0, static_cast<int>((now_ms - lesson_session_start_ms_) / 1000.0));
  const auto gains = core::compute_session_gains(sc, session_baseline_progress_, after_prog,
                                                 lesson_view_.engine().config(), focused_sec,
                                                 lesson_view_.last_musicality_highlight());
  std::string encore_label;
  if (gains.encore_phrase_index.has_value() && *gains.encore_phrase_index < sc.phrases.size()) {
    encore_label = sc.phrases[*gains.encore_phrase_index].label;
  }
  session_closure_modal_.open(gains, encore_completed_this_session_, std::move(encore_label));
}

} // namespace selfano::app
