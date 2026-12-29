#include "core/autopilot.hpp"
#include "core/daily_plan.hpp"
#include "core/etude_engine.hpp"
#include "core/foundations_engine.hpp"
#include "core/harmony_challenge_engine.hpp"
#include "core/key_signature.hpp"
#include "core/lesson_engine.hpp"
#include "core/onboarding.hpp"
#include "core/piano_remote.hpp"
#include "core/profile_store.hpp"
#include "core/rhythm_tap_engine.hpp"
#include "core/srs_deck.hpp"
#include "core/technique_checkpoints.hpp"
#include "core/theory_glossary.hpp"
#include "core/warmup_engine.hpp"
#include "core/weekly_key.hpp"

#include "midi/midi_engine.hpp"
#include "midi/midi_scheduler.hpp"

#include "ui/lesson_view.hpp"
#include "ui/session_closure_modal.hpp"
#include "ui/studio_view.hpp"

#include "app/app_controller.hpp"
#include "app/cli_options.hpp"

#include <array>
#include <cstddef>
#include <cstdint>
#include <format>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace selfano::app {

void AppController::repeat_current_today_step(double now_ms) {
  today_session_.step_goal_reached = false;
  if (today_session_.current_step_index == 0U) {
    if (app_mode_ == AppMode::Foundations) {
      unit0_completion_recorded_ = false;
      foundations_view_.mutable_engine().reset();
    } else if (app_mode_ == AppMode::RhythmTap) {
      rhythm_tap_view_.mutable_engine().start();
    } else if (app_mode_ == AppMode::HarmonyLab) {
      harmony_challenge_view_.mutable_engine().reset();
    }
  } else if (today_session_.current_step_index == 1U) {
    if (today_session_.step2_completed_in_wait_mode ||
        free_stage_ == core::AutopilotStage::Stage2BEtudes) {
      // Jump straight into a fresh slow Steady-Pulse passage without re-doing flashcards
      const bool was_wait_bridge = today_session_.step2_completed_in_wait_mode;
      today_session_.step2_subphase = 1;
      today_session_.step2_completed_in_wait_mode = false;
      today_session_.step2_steady_pulse_followup = true;
      today_session_.step2_etude_acc_hint_shown = false;
      auto cfg = etude_view_.engine().config();
      cfg.timing_mode = core::EtudeTimingMode::SteadyPulse;
      if (was_wait_bridge) {
        cfg.bpm = today_session_.step2_slow_pulse_bpm;
      }
      cfg.seed += 1U;
      etude_view_.mutable_engine().configure(cfg);
      free_stage_ = core::AutopilotStage::Stage2BEtudes;
      today_session_.base_etude_bars = etude_view_.engine().completed_bars();
      today_session_.base_etude_hits = etude_view_.engine().hit_targets();
      today_session_.base_etude_misses = etude_view_.engine().missed_targets();
      show_hud_toast(
          std::format("Slow Steady-Pulse ({:.0f} BPM) \xE2\x80\x94 scan first, then press Start",
                      cfg.bpm),
          now_ms);
      return;
    }
    today_session_.step2_subphase = 0;
    flashcard_view_.mutable_engine().reset_session_metrics();
    today_session_.base_flashcard_attempts = 0U;
    free_stage_ = core::AutopilotStage::Stage2AFlashcards;
  } else if (today_session_.current_step_index == 2U && app_mode_ == AppMode::Foundations) {
    unit0_completion_recorded_ = false;
    foundations_view_.mutable_engine().reset();
  }
  today_session_.base_warmup_runs = warmup_view_.engine().completed_runs();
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
  show_hud_toast("One more round — take your time", now_ms);
}

void AppController::play_onboarding_test_chord(double now_ms) {
  const std::array<midi::ScheduledMidiNote, 4> test_notes{{
      {.note = 60, .velocity = 92, .start_ms = now_ms + 0.0, .duration_ms = 650.0, .channel = 0},
      {.note = 64, .velocity = 92, .start_ms = now_ms + 70.0, .duration_ms = 580.0, .channel = 0},
      {.note = 67, .velocity = 92, .start_ms = now_ms + 140.0, .duration_ms = 510.0, .channel = 0},
      {.note = 72, .velocity = 96, .start_ms = now_ms + 210.0, .duration_ms = 440.0, .channel = 0},
  }};
  panic_and_schedule_playback(test_notes, now_ms);
  onboarding_view_.mutable_engine().confirm_audio_heard();
}

void AppController::handle_session_closure_actions(const ui::SessionClosureActions& closure_act,
                                                   double now_ms, std::int64_t today_epoch_day) {
  if (closure_act.play_encore_phrase.has_value()) {
    encore_completed_this_session_ = true;
    lesson_view_.mutable_engine().set_custom_bar_range(std::nullopt);
    lesson_view_.mutable_engine().set_phrase_index(closure_act.play_encore_phrase);
    lesson_view_.mutable_engine().set_practice_mode(core::LessonPracticeMode::WaitForNote);
    lesson_view_.mutable_engine().set_loop_phrase(false);
    lesson_view_.reset_phrase();
    free_stage_ = core::AutopilotStage::Stage3Lessons;
    app_mode_ = AppMode::FreePractice;
    show_hud_toast("Encore: play once cleanly", now_ms);
  } else if (closure_act.save_and_finish) {
    if (!closure_act.confirmed_bookmark.lesson_id.empty()) {
      profile_.next_session_bookmark = closure_act.confirmed_bookmark;
    }
    flush_free_practice_activity(today_epoch_day, true);
    persist_profile_now();
    session_baseline_lesson_id_.clear();
    return_to_piece_title_.reset();
    today_session_.active = false;
    app_mode_ = AppMode::Home;
    sidebar_collapsed_ = false;
    show_hud_toast("Bookmark saved for next session", now_ms);
  } else if (closure_act.one_more_loop) {
    show_hud_toast("One more loop", now_ms);
  }
}

void AppController::trigger_replay_for_active_view(double now_ms) {
  std::vector<midi::ScheduledMidiNote> preview;
  if (app_mode_ == AppMode::Onboarding) {
    if (onboarding_view_.engine().screen() == core::OnboardingScreen::MeetYourPiano) {
      play_onboarding_test_chord(now_ms);
    }
    return;
  }
  if (app_mode_ == AppMode::Foundations) {
    preview = foundations_view_.build_current_step_preview(now_ms);
  } else if (app_mode_ == AppMode::HarmonyLab) {
    const auto raw = harmony_challenge_view_.engine().build_example_playback();
    preview.reserve(raw.size());
    for (const auto& n : raw) {
      preview.push_back(midi::ScheduledMidiNote{
          .note = n.midi,
          .velocity = n.velocity,
          .start_ms = now_ms + n.start_ms,
          .duration_ms = n.duration_ms,
          .channel = n.channel,
      });
    }
  } else if (app_mode_ == AppMode::CompanionTool) {
    companion_view_.reset_phrase(now_ms);
  } else if (const auto stage = active_practice_stage(); stage.has_value()) {
    switch (*stage) {
    case core::AutopilotStage::Stage1WarmUp:
      if (warmup_view_.engine().is_complete()) {
        warmup_view_.reset_pass();
        show_hud_toast("Warm-Up Pass Reset", now_ms);
      } else {
        preview = warmup_view_.build_current_step_preview(now_ms);
      }
      break;
    case core::AutopilotStage::Stage2AFlashcards:
      preview = flashcard_view_.build_current_prompt_preview(now_ms);
      break;
    case core::AutopilotStage::Stage3Lessons: {
      if (lesson_view_.active_tab() == ui::LessonViewTab::Learn) {
        const auto& sc = lesson_view_.engine().score();
        if (!sc.meta.theory.audio_examples.empty()) {
          const auto raw = core::build_chord_sequence_preview(
              sc.meta.theory.audio_examples.front().chords, sc.meta.key, 780.0);
          preview.reserve(raw.size());
          for (const auto& n : raw) {
            preview.push_back(midi::ScheduledMidiNote{
                .note = n.midi,
                .velocity = n.velocity,
                .start_ms = now_ms + n.start_ms,
                .duration_ms = n.duration_ms,
                .channel = n.channel,
            });
          }
          break;
        }
      }
      bool stopped = false;
      lesson_view_.toggle_demo(now_ms, preview, stopped);
      if (stopped) {
        for (const auto& act : playback_scheduler_.panic_all_notes_off()) {
          send_outbound_note_logged(act.note, 0, act.channel, false, now_ms);
        }
      }
      break;
    }
    case core::AutopilotStage::Stage4BEarTrainer:
      ear_trainer_view_.trigger_replay(now_ms, preview);
      break;
    case core::AutopilotStage::Stage2BEtudes:
    case core::AutopilotStage::Stage4ASrs:
      break;
    }
  }
  if (!preview.empty()) {
    panic_and_schedule_playback(preview, now_ms);
  }
}

void AppController::execute_piano_remote_action(core::PianoRemoteAction action, double now_ms,
                                                std::int64_t today_epoch_day) {
  using A = core::PianoRemoteAction;
  using S = core::AutopilotStage;

  // 1. Key Map overlay intercept
  if (show_piano_remote_overlay_) {
    if (action == A::ToggleCheatSheet || action == A::ConfirmOrGood || action == A::GoHome) {
      show_piano_remote_overlay_ = false;
    }
    return;
  }

  // Always allow toggling the Key Map guide from any screen
  if (action == A::ToggleCheatSheet) {
    show_piano_remote_overlay_ = true;
    return;
  }

  // 2. Session Closure modal intercept
  if (session_closure_modal_.is_open()) {
    if (action == A::ConfirmOrGood) {
      handle_session_closure_actions(session_closure_modal_.trigger_save_and_finish(), now_ms,
                                     today_epoch_day);
    } else if (action == A::ResetOrRepeatPass) {
      handle_session_closure_actions(session_closure_modal_.trigger_one_more_loop(), now_ms,
                                     today_epoch_day);
    } else if (action == A::ReplayOrHear) {
      if (const auto enc = session_closure_modal_.trigger_play_encore(); enc.has_value()) {
        handle_session_closure_actions(*enc, now_ms, today_epoch_day);
      }
    } else if (action == A::NextStageOrSkipBlock) {
      if (session_closure_modal_.trigger_skip_encore()) {
        show_hud_toast("Encore skipped", now_ms);
      }
    }
    return;
  }

  // 3. Pre-step Technique Checkpoint card intercept
  if (has_active_technique_checkpoint()) {
    if (action == A::ConfirmOrGood) {
      core::mark_technique_checkpoint_seen(profile_, active_technique_checkpoint_id_);
      active_technique_checkpoint_id_.clear();
      chord_grouper_.clear();
      persist_profile_now();
      show_hud_toast("Technique checkpoint noted!", now_ms);
    } else if (action == A::NextStageOrSkipBlock) {
      active_technique_checkpoint_id_.clear();
      chord_grouper_.clear();
      show_hud_toast("Technique checkpoint dismissed", now_ms);
    } else if (action == A::GoHome) {
      cleanup_stage_transitions(now_ms);
      today_session_.active = false;
      active_technique_checkpoint_id_.clear();
      app_mode_ = AppMode::Home;
      sidebar_collapsed_ = false;
      show_hud_toast("Today", now_ms);
    }
    return;
  }

  // 4. Onboarding screens (Steps 1-4)
  if (app_mode_ == AppMode::Onboarding) {
    auto& ob = onboarding_view_.mutable_engine();
    const auto scr = ob.screen();
    if (scr == core::OnboardingScreen::MeetYourPiano) {
      if (action == A::ConfirmOrGood) {
        ob.advance_from_handshake();
      } else if (action == A::NextStageOrSkipBlock) {
        ob.choose_virtual_fallback();
      } else if (action == A::ReplayOrHear) {
        play_onboarding_test_chord(now_ms);
        show_hud_toast("Played C Major test chord", now_ms);
      } else if (action == A::ResetOrRepeatPass) {
        midi_engine_.refresh_ports();
        if (!midi_engine_.is_input_open()) {
          try_open_preferred_midi_ports();
        }
        show_hud_toast(midi_engine_.is_input_open()
                           ? ("Connected: " + midi_engine_.active_input_name())
                           : std::format("MIDI ports: {} in, {} out",
                                         midi_engine_.input_ports().size(),
                                         midi_engine_.output_ports().size()),
                       now_ms);
      }
    } else if (scr == core::OnboardingScreen::StartingPoint) {
      if (action == A::ConfirmOrGood) {
        ob.choose_played_before(now_ms);
      } else if (action == A::ContextToggle) {
        ob.choose_brand_new();
      } else if (action == A::NextStageOrSkipBlock) {
        ob.choose_manual_skip();
      }
    } else if (scr == core::OnboardingScreen::BenchCheckIn) {
      if (action == A::NextPromptOrPassage) {
        ob.skip_whole_checkin();
      } else if (action == A::NextStageOrSkipBlock) {
        switch (ob.checkin_stage()) {
        case core::CheckInStage::ReadingSpeed:
          ob.skip_reading_prompt(now_ms);
          break;
        case core::CheckInStage::PlayingFeel:
          ob.mark_snippet_feels_hard();
          break;
        case core::CheckInStage::BasicChords:
          ob.skip_chord_prompt();
          break;
        case core::CheckInStage::BasicsChecklist:
          ob.finish_checklist();
          break;
        }
      } else if (action == A::ConfirmOrGood &&
                 ob.checkin_stage() == core::CheckInStage::BasicsChecklist) {
        ob.finish_checklist();
      }
    } else if (scr == core::OnboardingScreen::PlanReady) {
      if (action == A::ConfirmOrGood) {
        ob.apply_to_profile(profile_, &lesson_library_);
        apply_profile_to_views(now_ms);
        persist_profile_now();
        app_mode_ = AppMode::Home;
        sidebar_collapsed_ = false;
        show_hud_toast("Welcome to Selfano! Your Day 1 plan is ready.", now_ms);
      }
    }
    return;
  }

  // 5. Today Runner Bar Reading-Level Promotion Offer (non-blocking)
  if (today_session_.active && today_session_.offer_reading_promotion) {
    if (action == A::NextPromptOrPassage) {
      if (core::promote_reading_level(profile_)) {
        today_session_.offer_reading_promotion = false;
        persist_profile_now();
        show_hud_toast(std::format("Reading Level {} unlocked!", profile_.onboarding.reading_level),
                       now_ms);
        return;
      }
    } else if (action == A::ContextToggle) {
      core::defer_reading_level_promotion(profile_);
      today_session_.offer_reading_promotion = false;
      persist_profile_now();
      show_hud_toast("Staying at current Reading Level", now_ms);
      return;
    }
  }

  // 6. Today Runner Bar Step Complete banner (C8 = Next Step, G7 = Do one more round)
  if (today_session_.active && today_session_.step_goal_reached) {
    if (action == A::ConfirmOrGood) {
      finish_today_step_and_advance(false, now_ms, today_epoch_day);
      return;
    }
    if (action == A::ResetOrRepeatPass) {
      repeat_current_today_step(now_ms);
      return;
    }
  }

  // 7. Unit 0 Foundations
  if (app_mode_ == AppMode::Foundations) {
    if (action == A::GoHome) {
      cleanup_stage_transitions(now_ms);
      if (today_session_.active) {
        today_session_.active = false;
        app_mode_ = AppMode::Home;
        sidebar_collapsed_ = false;
        show_hud_toast("Today", now_ms);
      } else {
        app_mode_ = AppMode::Course;
        show_hud_toast("Course", now_ms);
      }
      return;
    }
    if (action == A::NextStageOrSkipBlock && today_session_.active) {
      finish_today_step_and_advance(true, now_ms, today_epoch_day);
      return;
    }
    if (action == A::ReplayOrHear) {
      trigger_replay_for_active_view(now_ms);
      show_hud_toast("Hear Target", now_ms);
      return;
    }
    if (action == A::ResetOrRepeatPass) {
      foundations_view_.mutable_engine().reset();
      unit0_completion_recorded_ = false;
      show_hud_toast("Mini-lesson restarted", now_ms);
      return;
    }
    if (action == A::ContextToggle &&
        foundations_view_.engine().lesson_id() == core::FoundationLessonId::ChordsAndPedal &&
        !foundations_view_.engine().touch_metrics().pedal_skipped) {
      foundations_view_.mutable_engine().skip_pedal_requirement();
      show_hud_toast("Pedal check skipped", now_ms);
      return;
    }
    if (action == A::ConfirmOrGood && foundations_view_.engine().is_complete()) {
      complete_unit0_lesson(foundations_view_.engine().lesson_id(), today_epoch_day, now_ms);
      if (today_session_.active && app_mode_ == AppMode::Foundations) {
        finish_today_step_and_advance(false, now_ms, today_epoch_day);
      } else {
        app_mode_ = AppMode::Course;
      }
      return;
    }
    if (action == A::NextPromptOrPassage && foundations_view_.engine().is_complete() &&
        !today_session_.active) {
      const int cur_ord = static_cast<int>(foundations_view_.engine().lesson_id());
      if (cur_ord < 5) {
        complete_unit0_lesson(foundations_view_.engine().lesson_id(), today_epoch_day, now_ms);
        launch_unit0_lesson(static_cast<core::FoundationLessonId>(cur_ord + 1), "Course", now_ms);
      }
      return;
    }
    if (action == A::SrsGoodOrPanic) {
      trigger_panic_all(now_ms);
      show_hud_toast("All Notes Off", now_ms);
    }
    return;
  }

  // 8. Rhythm Tap Lab
  if (app_mode_ == AppMode::RhythmTap) {
    auto& eng = rhythm_tap_view_.mutable_engine();
    if (action == A::GoHome) {
      eng.stop();
      cleanup_stage_transitions(now_ms);
      if (today_session_.active) {
        today_session_.active = false;
        app_mode_ = AppMode::Home;
        sidebar_collapsed_ = false;
        show_hud_toast("Today", now_ms);
      } else {
        studio_view_.set_sub_tab(ui::StudioSubTab::FreeTools);
        app_mode_ = AppMode::Studio;
        show_hud_toast("Studio", now_ms);
      }
      return;
    }
    if (action == A::PlayPauseTransport) {
      const bool running = (eng.state() == core::RhythmPlaybackState::CountIn ||
                            eng.state() == core::RhythmPlaybackState::Running);
      if (running) {
        eng.stop();
        show_hud_toast("Rhythm Pulse Stopped", now_ms);
      } else {
        eng.start();
        show_hud_toast("Rhythm Pulse Started", now_ms);
      }
      return;
    }
    if (action == A::DecreaseTempoOrKey) {
      eng.set_bpm(eng.bpm() - 5.0);
      show_hud_toast(std::format("{:.0f} BPM", eng.bpm()), now_ms);
      return;
    }
    if (action == A::IncreaseTempoOrKey) {
      eng.set_bpm(eng.bpm() + 5.0);
      show_hud_toast(std::format("{:.0f} BPM", eng.bpm()), now_ms);
      return;
    }
    if (action == A::ResetOrRepeatPass) {
      eng.stop();
      eng.start();
      show_hud_toast("Rhythm Pulse Restarted", now_ms);
      return;
    }
    if (action == A::NextStageOrSkipBlock) {
      if (today_session_.active) {
        finish_today_step_and_advance(true, now_ms, today_epoch_day);
      } else {
        const std::size_t n = core::rhythm_tap_presets().size();
        if (n > 0U) {
          eng.select_preset((eng.preset_index() + 1U) % n);
          show_hud_toast(eng.preset().title, now_ms);
        }
      }
      return;
    }
    if (action == A::PrevStage) {
      const std::size_t n = core::rhythm_tap_presets().size();
      if (n > 0U) {
        eng.select_preset((eng.preset_index() + n - 1U) % n);
        show_hud_toast(eng.preset().title, now_ms);
      }
      return;
    }
    return;
  }

  // 9. Harmony Lab
  if (app_mode_ == AppMode::HarmonyLab) {
    auto& eng = harmony_challenge_view_.mutable_engine();
    if (action == A::GoHome) {
      cleanup_stage_transitions(now_ms);
      if (today_session_.active) {
        today_session_.active = false;
        app_mode_ = AppMode::Home;
        sidebar_collapsed_ = false;
        show_hud_toast("Today", now_ms);
      } else {
        studio_view_.set_sub_tab(ui::StudioSubTab::FreeTools);
        app_mode_ = AppMode::Studio;
        show_hud_toast("Studio", now_ms);
      }
      return;
    }
    if (action == A::ReplayOrHear) {
      trigger_replay_for_active_view(now_ms);
      show_hud_toast("Hear Example & Resolution", now_ms);
      return;
    }
    if (action == A::ResetOrRepeatPass) {
      eng.reset();
      show_hud_toast("Progression Restarted", now_ms);
      return;
    }
    if (action == A::NextStageOrSkipBlock) {
      if (today_session_.active) {
        finish_today_step_and_advance(true, now_ms, today_epoch_day);
      } else {
        const std::size_t n = core::harmony_challenge_presets().size();
        if (n > 0U) {
          eng.select_preset((eng.preset_index() + 1U) % n);
          show_hud_toast(eng.preset().title, now_ms);
        }
      }
      return;
    }
    if (action == A::PrevStage) {
      const std::size_t n = core::harmony_challenge_presets().size();
      if (n > 0U) {
        eng.select_preset((eng.preset_index() + n - 1U) % n);
        show_hud_toast(eng.preset().title, now_ms);
      }
      return;
    }
    return;
  }

  const auto stage = active_practice_stage();

  auto cycle_free_stage = [&](int delta) {
    struct StageEntry {
      core::AutopilotStage stage;
      std::string_view title;
    };
    static constexpr std::array<StageEntry, 6> kStages{{
        {core::AutopilotStage::Stage1WarmUp, "Key & Harmony Warm-Up"},
        {core::AutopilotStage::Stage2AFlashcards, "Adaptive Flashcards"},
        {core::AutopilotStage::Stage2BEtudes, "Sight-Reading"},
        {core::AutopilotStage::Stage3Lessons, "Guided Lessons"},
        {core::AutopilotStage::Stage4ASrs, "Memory Review"},
        {core::AutopilotStage::Stage4BEarTrainer, "Ear Training"},
    }};
    constexpr std::size_t kCount = kStages.size();
    std::size_t idx = 0;
    if (app_mode_ == AppMode::FreePractice) {
      for (std::size_t i = 0; i < kCount; ++i) {
        if (kStages[i].stage == free_stage_) {
          idx = i;
          break;
        }
      }
      idx = (idx + kCount + static_cast<std::size_t>(delta + static_cast<int>(kCount))) % kCount;
    } else {
      idx = (delta < 0) ? (kCount - 1U) : 0U;
    }
    cleanup_stage_transitions(now_ms);
    free_stage_ = kStages[idx].stage;
    app_mode_ = AppMode::FreePractice;
    show_hud_toast(std::string(kStages[idx].title), now_ms);
  };

  auto shift_weekly_key = [&](int delta) {
    const std::size_t n = core::kWeeklyKeyCycle.size();
    profile_.weekly_key.key_index = (profile_.weekly_key.key_index + n +
                                     static_cast<std::size_t>(delta + static_cast<int>(n))) %
                                    n;
    profile_.weekly_key.manual_override = true;
    apply_weekly_key_to_views(now_ms);
    persist_profile_now();
    show_hud_toast("Key: " +
                       core::format_key_name(core::weekly_key_at(profile_.weekly_key.key_index)),
                   now_ms);
  };

  switch (action) {
  case A::None:
    break;
  case A::GoHome:
    cleanup_stage_transitions(now_ms);
    today_session_.active = false;
    app_mode_ = AppMode::Home;
    sidebar_collapsed_ = false;
    show_hud_toast("Today", now_ms);
    break;
  case A::ToggleCheatSheet:
    show_piano_remote_overlay_ = !show_piano_remote_overlay_;
    break;
  case A::ToggleAutopilot:
    if (!today_session_.active) {
      const auto plan = core::build_daily_plan(profile_, lesson_library_, today_epoch_day,
                                               today_session_.completed_steps,
                                               foundations_view_.engine().catalog());
      launch_today_step(plan.all_completed ? 0U : plan.next_incomplete_index, now_ms,
                        today_epoch_day);
      show_hud_toast("Today's Guided Plan Started", now_ms);
    } else {
      cleanup_stage_transitions(now_ms);
      today_session_.active = false;
      app_mode_ = AppMode::Home;
      sidebar_collapsed_ = false;
      show_hud_toast("Returned to Today", now_ms);
    }
    break;
  case A::PrevStage:
    if (stage == S::Stage3Lessons) {
      const std::string lbl = lesson_view_.step_phrase(-1);
      show_hud_toast(lbl, now_ms);
    } else {
      cycle_free_stage(-1);
    }
    break;
  case A::NextStageOrSkipBlock:
    if (today_session_.active) {
      finish_today_step_and_advance(true, now_ms, today_epoch_day);
    } else if (stage == S::Stage3Lessons) {
      const std::string lbl = lesson_view_.step_phrase(+1);
      show_hud_toast(lbl, now_ms);
    } else {
      cycle_free_stage(+1);
    }
    break;
  case A::ReplayOrHear:
    trigger_replay_for_active_view(now_ms);
    show_hud_toast("Replay / Hear", now_ms);
    break;
  case A::PlayPauseTransport:
    if (stage == S::Stage1WarmUp) {
      const bool paused = warmup_view_.toggle_pause();
      show_hud_toast(paused ? "Warm-Up Paused" : "Warm-Up Resumed", now_ms);
    } else if (stage == S::Stage2BEtudes) {
      bool click = false;
      bool accent = false;
      etude_view_.toggle_play_pause(click, accent);
      if (click) {
        audio_synth_.play_metronome_click(accent);
      }
      show_hud_toast(etude_view_.engine().playback_state() == core::EtudePlaybackState::Paused
                         ? "Etude Paused"
                         : "Etude Playing",
                     now_ms);
    } else if (stage == S::Stage3Lessons) {
      if (lesson_view_.active_tab() == ui::LessonViewTab::Learn) {
        ui::LessonViewActions actions;
        lesson_view_.start_practicing(profile_, actions);
        panic_and_schedule_playback({}, now_ms);
        if (actions.profile_dirty) {
          persist_profile_now();
        }
      }
      bool click = false;
      bool accent = false;
      bool stopped = false;
      lesson_view_.toggle_play_pause(click, accent, &stopped);
      if (stopped) {
        for (const auto& act : playback_scheduler_.panic_all_notes_off()) {
          send_outbound_note_logged(act.note, 0, act.channel, false, now_ms);
        }
      }
      if (click) {
        audio_synth_.play_metronome_click(accent);
      }
      const auto st = lesson_view_.engine().playback_state();
      show_hud_toast(st == core::LessonPlaybackState::Paused ? "Lesson Paused" : "Practice Active",
                     now_ms);
    } else if (app_mode_ == AppMode::CompanionTool) {
      const bool running = companion_view_.toggle_timer();
      show_hud_toast(running ? "Chunk Timer Started" : "Chunk Timer Paused", now_ms);
    } else if (app_mode_ == AppMode::Home) {
      const auto plan = core::build_daily_plan(profile_, lesson_library_, today_epoch_day,
                                               today_session_.completed_steps,
                                               foundations_view_.engine().catalog());
      if (core::is_fresh_start_return(profile_, today_epoch_day)) {
        resume_active_piece_from_bench(now_ms, true);
      } else {
        launch_today_step(plan.all_completed ? 0U : plan.next_incomplete_index, now_ms,
                          today_epoch_day);
        show_hud_toast("Today's Practice Started", now_ms);
      }
    } else {
      trigger_replay_for_active_view(now_ms);
      show_hud_toast("Hear Target", now_ms);
    }
    break;
  case A::ResetOrRepeatPass:
    if (stage == S::Stage1WarmUp) {
      warmup_view_.reset_pass();
      show_hud_toast("Warm-Up Pass Reset", now_ms);
    } else if (stage == S::Stage2BEtudes) {
      etude_view_.stop();
      show_hud_toast("Etude Reset", now_ms);
    } else if (stage == S::Stage3Lessons) {
      if (lesson_view_.is_mastery_self_check_pending()) {
        ui::LessonViewActions act{};
        lesson_view_.resolve_mastery_self_check(false, profile_, today_epoch_day, act);
        if (act.profile_dirty) {
          persist_profile_now();
        }
        show_hud_toast("Keep polishing — phrase reset", now_ms);
      } else {
        lesson_view_.reset_phrase();
        for (const auto& act : playback_scheduler_.panic_all_notes_off()) {
          send_outbound_note_logged(act.note, 0, act.channel, false, now_ms);
        }
        show_hud_toast("Phrase Reset", now_ms);
      }
    } else if (app_mode_ == AppMode::CompanionTool) {
      companion_view_.reset_phrase(now_ms);
      show_hud_toast("Phrase Reset to Bar 1", now_ms);
    } else if (stage == S::Stage4BEarTrainer) {
      ear_trainer_view_.trigger_replay(now_ms, pending_playback_);
      show_hud_toast("Ear Melody Replayed", now_ms);
    }
    break;
  case A::NextPromptOrPassage:
    if (stage == S::Stage2AFlashcards) {
      flashcard_view_.skip_card(now_ms);
      show_hud_toast("Next Flashcard", now_ms);
    } else if (stage == S::Stage2BEtudes) {
      etude_view_.new_passage();
      show_hud_toast("New Etude Passage", now_ms);
    } else if (stage == S::Stage3Lessons) {
      const bool looping = lesson_view_.toggle_loop();
      show_hud_toast(looping ? "Loop On" : "Loop Off", now_ms);
    } else if (stage == S::Stage4BEarTrainer) {
      ear_trainer_view_.new_melody(now_ms, pending_playback_);
      show_hud_toast("New Ear Melody", now_ms);
    } else if (app_mode_ == AppMode::CompanionTool) {
      const std::string name = companion_view_.next_phrase(now_ms);
      show_hud_toast(name.empty() ? "No Phrases" : ("Phrase: " + name), now_ms);
    } else if (stage == S::Stage1WarmUp) {
      warmup_view_.reset_pass();
      show_hud_toast("Warm-Up Pass Reset", now_ms);
    } else if (app_mode_ == AppMode::Home) {
      studio_view_.set_sub_tab(ui::StudioSubTab::MyPieces);
      app_mode_ = AppMode::Studio;
      show_hud_toast("My Pieces", now_ms);
    }
    break;
  case A::ContextToggle:
    if (stage == S::Stage2BEtudes) {
      const auto m = etude_view_.toggle_timing_mode();
      show_hud_toast(m == core::EtudeTimingMode::SteadyPulse ? "Steady-Pulse" : "Wait-for-Note",
                     now_ms);
    } else if (stage == S::Stage1WarmUp) {
      const int octs = warmup_view_.toggle_octaves();
      show_hud_toast(std::format("{} Octave{}", octs, octs == 2 ? "s" : ""), now_ms);
    } else if (stage == S::Stage3Lessons) {
      const auto m = lesson_view_.cycle_mode();
      const char* name =
          (m == core::LessonPracticeMode::ChordSkeleton)
              ? "Chord Map"
              : (m == core::LessonPracticeMode::WaitForNote
                     ? "Wait"
                     : (m == core::LessonPracticeMode::RubatoFollow ? "Rubato" : "Steady"));
      show_hud_toast(name, now_ms);
    } else if (stage == S::Stage4ASrs) {
      const bool shown = srs_view_.toggle_hint();
      show_hud_toast(shown ? "Chord Hint Shown" : "Chord Hint Hidden", now_ms);
    } else {
      sidebar_collapsed_ = !sidebar_collapsed_;
      show_hud_toast(sidebar_collapsed_ ? "Focus Mode On" : "Sidebar Shown", now_ms);
    }
    break;
  case A::ConfirmOrGood:
    if (stage == S::Stage3Lessons) {
      if (lesson_view_.active_tab() == ui::LessonViewTab::Learn) {
        ui::LessonViewActions act{};
        lesson_view_.start_practicing(profile_, act);
        panic_and_schedule_playback({}, now_ms);
        if (act.profile_dirty) {
          persist_profile_now();
        }
        show_hud_toast("Practice Started", now_ms);
      } else if (lesson_view_.is_mastery_self_check_pending()) {
        ui::LessonViewActions act{};
        lesson_view_.resolve_mastery_self_check(true, profile_, today_epoch_day, act);
        if (act.profile_dirty) {
          persist_profile_now();
        }
        show_hud_toast("Mastery Confirmed!", now_ms);
      } else {
        const auto& lid = lesson_view_.engine().score().meta.id;
        const auto it = profile_.lesson_progress.find(lid);
        const core::LessonProgress prog =
            (it != profile_.lesson_progress.end()) ? it->second : core::LessonProgress{};
        ui::LessonViewActions coach_act{};
        if (lesson_view_.accept_coach_primary_action(lesson_library_, prog, coach_act)) {
          if (coach_act.stop_all_playback) {
            for (const auto& act : playback_scheduler_.panic_all_notes_off()) {
              send_outbound_note_logged(act.note, 0, act.channel, false, now_ms);
            }
          }
          if (coach_act.next_lesson_id.has_value()) {
            (void)select_active_lesson(*coach_act.next_lesson_id, now_ms, true);
          }
          show_hud_toast("Coach Action Applied", now_ms);
        } else if (!lid.empty() && profile_.lesson_progress.contains(lid) &&
                   profile_.lesson_progress.at(lid).status == core::LessonMasteryStatus::Mastered &&
                   !profile_.lesson_progress.at(lid).added_to_srs) {
          promote_lesson_to_srs(lid, today_epoch_day, now_ms);
        } else {
          lesson_view_.reset_phrase();
          show_hud_toast("Phrase Reset", now_ms);
        }
      }
    } else if (stage == S::Stage4ASrs) {
      if (const auto lbl = srs_view_.rate_active_card(core::SrsRating::Good, today_epoch_day);
          lbl.has_value()) {
        persist_profile_now();
        show_hud_toast(*lbl, now_ms);
      }
    } else if (stage == S::Stage1WarmUp) {
      if (warmup_view_.engine().phase_state() == core::WarmUpPhaseState::PassTransition) {
        warmup_view_.skip_transition_now();
        show_hud_toast("Starting Next Pass", now_ms);
      } else {
        warmup_view_.reset_pass();
        show_hud_toast("Warm-Up Pass Reset", now_ms);
      }
    } else if (app_mode_ == AppMode::Home) {
      const auto plan = core::build_daily_plan(profile_, lesson_library_, today_epoch_day,
                                               today_session_.completed_steps,
                                               foundations_view_.engine().catalog());
      if (plan.all_completed) {
        app_mode_ = AppMode::Course;
        show_hud_toast("Course Roadmap", now_ms);
      } else {
        launch_today_step(plan.next_incomplete_index, now_ms, today_epoch_day);
        show_hud_toast(std::format("Step {} of 4", plan.next_incomplete_index + 1U), now_ms);
      }
    }
    break;
  case A::DecreaseTempoOrKey:
    if (stage == S::Stage2BEtudes) {
      const double bpm = etude_view_.adjust_bpm(-5.0);
      show_hud_toast(std::format("{:.0f} BPM", bpm), now_ms);
    } else if (stage == S::Stage3Lessons) {
      const double bpm = lesson_view_.adjust_bpm(-5.0);
      show_hud_toast(std::format("{:.0f} BPM", bpm), now_ms);
    } else {
      shift_weekly_key(-1);
    }
    break;
  case A::IncreaseTempoOrKey:
    if (stage == S::Stage2BEtudes) {
      const double bpm = etude_view_.adjust_bpm(+5.0);
      show_hud_toast(std::format("{:.0f} BPM", bpm), now_ms);
    } else if (stage == S::Stage3Lessons) {
      const double bpm = lesson_view_.adjust_bpm(+5.0);
      show_hud_toast(std::format("{:.0f} BPM", bpm), now_ms);
    } else {
      shift_weekly_key(+1);
    }
    break;
  case A::SrsAgainOrMetronome:
    if (stage == S::Stage4ASrs) {
      if (const auto lbl = srs_view_.rate_active_card(core::SrsRating::Again, today_epoch_day);
          lbl.has_value()) {
        persist_profile_now();
        show_hud_toast(*lbl, now_ms);
      }
    } else if (app_mode_ == AppMode::CompanionTool) {
      const bool ch = companion_view_.toggle_chime();
      show_hud_toast(ch ? "Chime On" : "Chime Off", now_ms);
    } else if (stage == S::Stage1WarmUp) {
      const bool met = warmup_view_.toggle_metronome();
      show_hud_toast(met ? "Metronome On" : "Metronome Off", now_ms);
    } else if (stage == S::Stage3Lessons) {
      const bool met = lesson_view_.toggle_metronome();
      profile_.preferences.metronome_enabled = met;
      warmup_view_.set_metronome_enabled(met);
      etude_view_.apply_preferences(met, profile_.preferences.light_paper_staff,
                                    etude_view_.engine().config().bpm,
                                    etude_view_.engine().config().hand_mode);
      persist_profile_now();
      show_hud_toast(met ? "Metronome On" : "Metronome Off", now_ms);
    } else {
      const bool met = etude_view_.toggle_metronome();
      show_hud_toast(met ? "Metronome On" : "Metronome Off", now_ms);
    }
    break;
  case A::SrsHardOrFocusMode:
    if (stage == S::Stage4ASrs) {
      if (const auto lbl = srs_view_.rate_active_card(core::SrsRating::Hard, today_epoch_day);
          lbl.has_value()) {
        persist_profile_now();
        show_hud_toast(*lbl, now_ms);
      }
    } else if (stage == S::Stage3Lessons) {
      const auto next_hand = lesson_view_.cycle_hand();
      const char* h_lbl = (next_hand == core::LessonHandMode::RightHand)  ? "Right Hand"
                          : (next_hand == core::LessonHandMode::LeftHand) ? "Left Hand"
                                                                          : "Both Hands";
      show_hud_toast(h_lbl, now_ms);
    } else {
      sidebar_collapsed_ = !sidebar_collapsed_;
      show_hud_toast(sidebar_collapsed_ ? "Focus Mode On" : "Sidebar Shown", now_ms);
    }
    break;
  case A::SrsGoodOrPanic:
    if (stage == S::Stage4ASrs) {
      if (const auto lbl = srs_view_.rate_active_card(core::SrsRating::Good, today_epoch_day);
          lbl.has_value()) {
        persist_profile_now();
        show_hud_toast(*lbl, now_ms);
      }
    } else if (stage == S::Stage3Lessons &&
               lesson_view_.engine().config().hand_mode != core::LessonHandMode::HandsTogether) {
      const bool acc = lesson_view_.toggle_accomp();
      if (!acc) {
        for (const auto& act : playback_scheduler_.panic_all_notes_off()) {
          send_outbound_note_logged(act.note, 0, act.channel, false, now_ms);
        }
      }
      show_hud_toast(acc ? "Accompaniment On" : "Accompaniment Off", now_ms);
    } else {
      trigger_panic_all(now_ms);
      show_hud_toast("All Notes Off", now_ms);
    }
    break;
  }
}

} // namespace selfano::app
