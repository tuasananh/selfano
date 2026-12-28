#include "app/app_controller.hpp"

#include "core/autopilot.hpp"
#include "core/daily_plan.hpp"
#include "core/etude_engine.hpp"
#include "core/foundations_engine.hpp"
#include "core/key_signature.hpp"
#include "core/lesson_engine.hpp"
#include "core/lesson_score.hpp"
#include "core/onboarding.hpp"
#include "core/piano_remote.hpp"
#include "core/profile_store.hpp"
#include "core/rhythm_tap_engine.hpp"
#include "core/sight_reading_corpus.hpp"
#include "core/srs_deck.hpp"
#include "core/take_recorder.hpp"
#include "core/technique_checkpoints.hpp"
#include "core/warmup_engine.hpp"
#include "core/weekly_key.hpp"

#include "midi/audio_synth.hpp"
#include "midi/chord_grouper.hpp"
#include "midi/midi_engine.hpp"
#include "midi/midi_event.hpp"
#include "midi/midi_scheduler.hpp"
#include "midi/qwerty_mapper.hpp"

#include "ui/app_shell_chrome.hpp"
#include "ui/autopilot_chrome.hpp"
#include "ui/course_view.hpp"
#include "ui/design_system.hpp"
#include "ui/font_loader.hpp"
#include "ui/home_dashboard.hpp"
#include "ui/icons.hpp"
#include "ui/lesson_view.hpp"
#include "ui/midi_device_bar.hpp"
#include "ui/piano_remote_overlay.hpp"
#include "ui/studio_view.hpp"
#include "ui/technique_checkpoint_card.hpp"
#include "ui/today_runner_bar.hpp"
#include "ui/virtual_piano.hpp"
#include "ui/widgets.hpp"

#include "app/app_paths.hpp"
#include "app/cli_options.hpp"
#include "app/web_platform.hpp"
#include "imgui.h"
#include "imgui_impl_sdl3.h"
#include "imgui_impl_sdlrenderer3.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <format>
#include <iostream>
#include <mutex>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#ifdef __EMSCRIPTEN__
#include "app/web_platform.hpp"

#include <emscripten.h>
#endif

namespace selfano::app {

namespace {

[[nodiscard]] std::optional<midi::QwertyKey> sdl_key_to_qwerty(SDL_Keycode key) noexcept {
  using K = midi::QwertyKey;
  switch (key) {
  case SDLK_A:
    return K::A;
  case SDLK_W:
    return K::W;
  case SDLK_S:
    return K::S;
  case SDLK_E:
    return K::E;
  case SDLK_D:
    return K::D;
  case SDLK_F:
    return K::F;
  case SDLK_T:
    return K::T;
  case SDLK_G:
    return K::G;
  case SDLK_Y:
    return K::Y;
  case SDLK_H:
    return K::H;
  case SDLK_U:
    return K::U;
  case SDLK_J:
    return K::J;
  case SDLK_K:
    return K::K;
  case SDLK_O:
    return K::O;
  case SDLK_L:
    return K::L;
  case SDLK_P:
    return K::P;
  case SDLK_SEMICOLON:
    return K::Semicolon;
  case SDLK_APOSTROPHE:
    return K::Apostrophe;
  default:
    return std::nullopt;
  }
}

void dispatch_outbound_note(midi::MidiEngine& midi_engine, midi::AudioSynth& synth,
                            std::uint8_t note, std::uint8_t velocity, std::uint8_t channel,
                            bool is_note_on) {
  if (midi_engine.is_output_open()) {
    if (is_note_on) {
      (void)midi_engine.send_note_on(note, velocity, channel);
    } else {
      (void)midi_engine.send_note_off(note, channel);
    }
  } else {
    if (is_note_on) {
      synth.note_on(note, velocity);
    } else {
      synth.note_off(note);
    }
  }
}

[[nodiscard]] ui::ShellSection to_shell_section(AppMode mode) noexcept {
  return static_cast<ui::ShellSection>(static_cast<std::uint8_t>(mode));
}

[[nodiscard]] AppMode to_app_mode(ui::ShellSection section) noexcept {
  return static_cast<AppMode>(static_cast<std::uint8_t>(section));
}

} // namespace

void AppController::show_hud_toast(std::string text, double now_ms) {
  hud_toast_text_ = std::move(text);
  hud_toast_ms_ = now_ms;
}

void AppController::send_outbound_note_logged(std::uint8_t note, std::uint8_t velocity,
                                              std::uint8_t channel, bool is_note_on,
                                              double now_ms) {
  dispatch_outbound_note(midi_engine_, audio_synth_, note, velocity, channel, is_note_on);
  midi_monitor_view_.record_outbound_note(note, velocity, channel, is_note_on, now_ms);
}

void AppController::panic_and_schedule_playback(std::span<const midi::ScheduledMidiNote> notes,
                                                double now_ms) {
  for (const auto& act : playback_scheduler_.panic_all_notes_off()) {
    send_outbound_note_logged(act.note, 0, act.channel, false, now_ms);
  }
  playback_scheduler_.schedule_batch(notes);
}

void AppController::apply_zoom_change(float delta, bool reset, double now_ms) {
  if (reset) {
    ui::reset_ui_zoom();
    show_hud_toast("Zoom 100%", now_ms);
  } else {
    ui::adjust_ui_zoom(delta);
    show_hud_toast(std::format("Zoom {}%", static_cast<int>(std::round(ui::ui_zoom() * 100.0f))),
                   now_ms);
  }
  persist_profile_now();
}

void AppController::on_autopilot_stage_entered(double now_ms, std::int64_t today_epoch_day) {
  const auto stage = autopilot_.current_block().stage;
  if (stage == core::AutopilotStage::Stage3Lessons) {
    enter_stage3_autopilot_block(today_epoch_day, now_ms);
  } else if (stage == core::AutopilotStage::Stage4BEarTrainer) {
    ear_trainer_view_.trigger_replay(now_ms, pending_playback_);
  }
}

std::optional<core::AutopilotStage> AppController::active_practice_stage() const noexcept {
  if (app_mode_ == AppMode::Autopilot) {
    if (autopilot_.state() == core::AutopilotState::Running ||
        autopilot_.state() == core::AutopilotState::Paused) {
      return autopilot_.current_block().stage;
    }
    return std::nullopt;
  }
  if (app_mode_ == AppMode::FreePractice) {
    return free_stage_;
  }
  return std::nullopt;
}

void AppController::cleanup_stage_transitions(double now_ms) {
  flush_free_practice_activity(current_epoch_day(), false);
  take_recorder_.cancel();
  replaying_take_ = false;
  cached_replay_notes_.clear();
  mini_performance_context_ = false;
  rhythm_tap_view_.stop();
  warmup_view_.pause_transport();
  etude_view_.stop();
  lesson_view_.stop();
  audio_synth_.all_notes_off();
  std::vector<midi::MidiNoteEvent> released = qwerty_mapper_.release_all(now_ms);
  shared_piano_dock_.release_mouse_key(now_ms, released);
  phase2_sandbox_.release_virtual_piano(now_ms, released);
  midi_monitor_view_.release_virtual_piano(now_ms, released);
  for (const auto& ev : released) {
    midi_monitor_view_.record_input_event(ev);
    if (ev.is_note_message() && !ev.is_note_on) {
      foundations_view_.on_note_off(ev.note, now_ms);
      lesson_view_.on_note_off(ev.note);
      send_outbound_note_logged(ev.note, ev.velocity, ev.channel, false, now_ms);
    }
  }
  chord_grouper_.clear();
  remote_suppressed_notes_.fill(false);
  for (const auto& act : playback_scheduler_.panic_all_notes_off()) {
    send_outbound_note_logged(act.note, 0, act.channel, false, now_ms);
  }
}

void AppController::trigger_panic_all(double now_ms) {
  for (const auto& act : playback_scheduler_.panic_all_notes_off()) {
    send_outbound_note_logged(act.note, 0, act.channel, false, now_ms);
  }
  midi_engine_.send_all_notes_off();
  midi_monitor_view_.record_outbound_cc(123, 0, 0, now_ms);
  audio_synth_.all_notes_off();
  std::vector<midi::MidiNoteEvent> released = qwerty_mapper_.release_all(now_ms);
  phase2_sandbox_.release_virtual_piano(now_ms, released);
  midi_monitor_view_.release_virtual_piano(now_ms, released);
  shared_piano_dock_.release_mouse_key(now_ms, released);
  for (const auto& ev : released) {
    if (ev.is_note_message() && !ev.is_note_on) {
      foundations_view_.on_note_off(ev.note, now_ms);
      lesson_view_.on_note_off(ev.note);
    }
  }
  chord_grouper_.clear();
  midi_monitor_view_.clear_held_notes();
  remote_suppressed_notes_.fill(false);
  phase2_sandbox_.reset_feedback();
}

void AppController::handle_midi_popover_actions(const ui::MidiDeviceBarActions& bar_actions,
                                                double now_ms) {
  if (bar_actions.open_midi_monitor) {
    cleanup_stage_transitions(now_ms);
    if (app_mode_ == AppMode::Autopilot) {
      autopilot_.reset_to_idle();
    }
    app_mode_ = AppMode::MidiMonitor;
  }
  if (bar_actions.open_key_map) {
    show_piano_remote_overlay_ = true;
  }
  if (bar_actions.piano_remote_changed) {
    persist_profile_now();
  }
  if (bar_actions.test_chord_triggered) {
    const std::array<midi::ScheduledMidiNote, 4> test_notes{{
        {.note = 60, .velocity = 96, .start_ms = now_ms + 0.0, .duration_ms = 650.0, .channel = 0},
        {.note = 64, .velocity = 96, .start_ms = now_ms + 70.0, .duration_ms = 580.0, .channel = 0},
        {.note = 67,
         .velocity = 96,
         .start_ms = now_ms + 140.0,
         .duration_ms = 510.0,
         .channel = 0},
        {.note = 72,
         .velocity = 100,
         .start_ms = now_ms + 210.0,
         .duration_ms = 440.0,
         .channel = 0},
    }};
    panic_and_schedule_playback(test_notes, now_ms);
  }
  if (bar_actions.panic_triggered) {
    trigger_panic_all(now_ms);
  }
}

void AppController::handle_shell_chrome_actions(const ui::ShellChromeActions& act, double now_ms) {
  if (act.collapse_sidebar) {
    sidebar_collapsed_ = true;
  }
  if (act.expand_sidebar) {
    sidebar_collapsed_ = false;
  }
  if (act.start_autopilot) {
    start_autopilot_session(now_ms);
  }
  if (act.open_skill_lab) {
    cleanup_stage_transitions(now_ms);
    if (app_mode_ == AppMode::Autopilot) {
      autopilot_.reset_to_idle();
    }
    if (last_skill_lab_was_companion_) {
      app_mode_ = AppMode::CompanionTool;
    } else {
      free_stage_ = last_skill_lab_stage_;
      app_mode_ = AppMode::FreePractice;
    }
  }
  if (act.switch_free_stage.has_value()) {
    cleanup_stage_transitions(now_ms);
    if (app_mode_ == AppMode::Autopilot) {
      autopilot_.reset_to_idle();
    }
    free_stage_ = *act.switch_free_stage;
    app_mode_ = AppMode::FreePractice;
    if (free_stage_ != core::AutopilotStage::Stage3Lessons) {
      last_skill_lab_stage_ = free_stage_;
      last_skill_lab_was_companion_ = false;
    }
  }
  if (act.switch_section.has_value()) {
    const AppMode prev_mode = app_mode_;
    const AppMode target = to_app_mode(*act.switch_section);
    if (target != AppMode::Autopilot) {
      cleanup_stage_transitions(now_ms);
      if (prev_mode == AppMode::Autopilot) {
        autopilot_.reset_to_idle();
      }
    }
    if (target != AppMode::FreePractice) {
      today_session_.active = false;
    }
    app_mode_ = target;
    if (target == AppMode::CompanionTool) {
      last_skill_lab_was_companion_ = true;
    } else if (target == AppMode::Studio &&
               (prev_mode == AppMode::FreePractice || prev_mode == AppMode::CompanionTool ||
                prev_mode == AppMode::RhythmTap || prev_mode == AppMode::HarmonyLab)) {
      studio_view_.set_sub_tab(ui::StudioSubTab::FreeTools);
    }
    if (target == AppMode::RhythmTap) {
      rhythm_tap_view_.set_breadcrumb_origin("Studio");
    } else if (target == AppMode::HarmonyLab) {
      harmony_challenge_view_.set_breadcrumb_origin("Studio");
    }
  }
  if (act.switch_dev_subtab.has_value()) {
    dev_subtab_ = *act.switch_dev_subtab;
  }
  if (act.toggle_piano_dock) {
    show_piano_dock_ = !show_piano_dock_;
    if (!show_piano_dock_) {
      shared_piano_dock_.release_mouse_key(now_ms, virtual_events_);
    }
  }
  if (act.toggle_theme) {
    cli_.theme_override.reset();
    const auto next_theme = ui::is_dark_theme() ? ui::AppTheme::Light : ui::AppTheme::Dark;
    ui::set_app_theme(next_theme);
    profile_.preferences.dark_ui_theme = (next_theme == ui::AppTheme::Dark);
    persist_profile_now();
  }
  if (act.toggle_piano_remote_hints) {
    profile_.preferences.show_piano_remote_hints = !profile_.preferences.show_piano_remote_hints;
    persist_profile_now();
    show_hud_toast(profile_.preferences.show_piano_remote_hints ? "Piano Key Badges Shown"
                                                                : "Piano Key Badges Hidden",
                   now_ms);
  }
  if (act.reset_zoom || act.zoom_delta != 0.0f) {
    apply_zoom_change(act.zoom_delta, act.reset_zoom, now_ms);
  }
  handle_midi_popover_actions(act.midi_popover_actions, now_ms);
}

std::size_t AppController::current_expected_cardinality() const noexcept {
  if (app_mode_ == AppMode::Onboarding) {
    return onboarding_view_.expected_chord_cardinality();
  }
  if (app_mode_ == AppMode::Foundations) {
    return foundations_view_.expected_chord_cardinality();
  }
  if (app_mode_ == AppMode::HarmonyLab) {
    return harmony_challenge_view_.expected_chord_cardinality();
  }
  if (app_mode_ == AppMode::DevTools) {
    return phase2_sandbox_.expected_chord_cardinality();
  }
  const auto stage = active_practice_stage();
  if (!stage.has_value()) {
    return 1;
  }
  switch (*stage) {
  case core::AutopilotStage::Stage1WarmUp:
    return warmup_view_.expected_chord_cardinality();
  case core::AutopilotStage::Stage2AFlashcards:
    return flashcard_view_.expected_chord_cardinality();
  case core::AutopilotStage::Stage2BEtudes:
    return etude_view_.expected_chord_cardinality();
  case core::AutopilotStage::Stage4BEarTrainer:
    return ear_trainer_view_.expected_chord_cardinality();
  case core::AutopilotStage::Stage3Lessons:
    return lesson_view_.expected_chord_cardinality();
  case core::AutopilotStage::Stage4ASrs:
    return 1;
  }
  return 1;
}

void AppController::route_played_chord(const midi::PlayedChord& chord, double now_ms,
                                       std::int64_t today_epoch_day) {
  if (has_active_technique_checkpoint()) {
    return;
  }
  if (app_mode_ == AppMode::Onboarding) {
    bool chime = false;
    onboarding_view_.on_played_chord(chord, now_ms, chime);
    if (chime) {
      audio_synth_.play_confirmation_chime();
    }
    return;
  }
  if (app_mode_ == AppMode::Foundations) {
    bool chime = false;
    foundations_view_.on_played_chord(chord, now_ms, chime);
    if (chime) {
      audio_synth_.play_confirmation_chime();
      complete_unit0_lesson(foundations_view_.engine().lesson_id(), today_epoch_day, now_ms);
    }
    return;
  }
  if (app_mode_ == AppMode::HarmonyLab) {
    bool chime = false;
    harmony_challenge_view_.on_played_chord(chord, chime);
    if (chime) {
      audio_synth_.play_confirmation_chime();
    }
    return;
  }
  if (app_mode_ == AppMode::DevTools) {
    phase2_sandbox_.on_played_chord(chord, now_ms);
    return;
  }
  const auto stage = active_practice_stage();
  if (!stage.has_value()) {
    return;
  }
  switch (*stage) {
  case core::AutopilotStage::Stage1WarmUp:
    warmup_view_.resume_transport();
    if (warmup_view_.on_played_chord(chord)) {
      audio_synth_.play_confirmation_chime();
      if (const auto kidx = core::find_weekly_key_index(warmup_view_.key()); kidx.has_value()) {
        if (core::register_mastered_key(profile_, *kidx)) {
          show_hud_toast(std::format("Key Mastered: {} ({}/24)",
                                     core::format_key_name(warmup_view_.key()),
                                     profile_.journey.mastered_key_indices.size()),
                         now_ms);
        }
      }
      flush_free_practice_activity(today_epoch_day, true);
      persist_profile_now();
    }
    break;
  case core::AutopilotStage::Stage2AFlashcards:
    flashcard_view_.on_played_chord(chord, now_ms);
    break;
  case core::AutopilotStage::Stage2BEtudes:
    etude_view_.on_played_chord(chord);
    break;
  case core::AutopilotStage::Stage3Lessons: {
    if (lesson_view_.active_tab() == ui::LessonViewTab::Learn) {
      show_hud_toast("Switch to Practice to play", now_ms);
      break;
    }
    bool chime = false;
    bool just_mastered = false;
    (void)lesson_view_.on_played_chord(chord, profile_, today_epoch_day, chime, just_mastered);
    if (chime) {
      audio_synth_.play_confirmation_chime();
      flush_free_practice_activity(today_epoch_day, true);
      persist_profile_now();
    }
    if (just_mastered) {
      show_hud_toast("Piece Mastered!", now_ms);
    }
    break;
  }
  case core::AutopilotStage::Stage4BEarTrainer:
    ear_trainer_view_.on_played_chord(chord);
    break;
  case core::AutopilotStage::Stage4ASrs:
    break;
  }
}

void AppController::process_note_events(const std::vector<midi::MidiNoteEvent>& events,
                                        double now_ms, std::int64_t today_epoch_day) {
  // Iterate over a local snapshot so actions triggered during processing cannot invalidate
  // iterators if frame_events_ or virtual_events_ are modified indirectly.
  const std::vector<midi::MidiNoteEvent> batch = events;
  for (const auto& ev : batch) {
    midi_monitor_view_.record_input_event(ev);

    if (ev.is_soft_pedal) {
      bool is_actively_playing = (app_mode_ == AppMode::CompanionTool);
      if (const auto stage = active_practice_stage(); stage.has_value()) {
        switch (*stage) {
        case core::AutopilotStage::Stage3Lessons: {
          const auto st = lesson_view_.engine().playback_state();
          const auto mode = lesson_view_.engine().config().practice_mode;
          const bool untimed_in_progress =
              (mode == core::LessonPracticeMode::WaitForNote ||
               mode == core::LessonPracticeMode::ChordSkeleton) &&
              lesson_view_.active_tab() == ui::LessonViewTab::Practice &&
              lesson_view_.engine().active_target_index() > 0U &&
              st != core::LessonPlaybackState::Completed && st != core::LessonPlaybackState::Paused;
          is_actively_playing =
              (st == core::LessonPlaybackState::Playing ||
               st == core::LessonPlaybackState::CountIn ||
               st == core::LessonPlaybackState::DemoPlaying || untimed_in_progress);
          break;
        }
        case core::AutopilotStage::Stage2BEtudes: {
          const auto st = etude_view_.engine().playback_state();
          is_actively_playing =
              (st == core::EtudePlaybackState::Playing || st == core::EtudePlaybackState::CountIn);
          break;
        }
        case core::AutopilotStage::Stage1WarmUp: {
          const auto ps = warmup_view_.engine().phase_state();
          is_actively_playing =
              (ps == core::WarmUpPhaseState::CountIn ||
               (!warmup_view_.engine().is_complete() &&
                warmup_view_.engine().pacing_mode() == core::WarmUpPacingMode::GuidedPulse));
          break;
        }
        case core::AutopilotStage::Stage2AFlashcards:
        case core::AutopilotStage::Stage4ASrs:
        case core::AutopilotStage::Stage4BEarTrainer:
          break;
        }
      }

      const bool double_tapped =
          soft_pedal_tracker_.on_soft_pedal(ev.is_note_on, now_ms, is_actively_playing);
      if (app_mode_ != AppMode::MidiMonitor && double_tapped) {
        midi_bar_state_.last_soft_pedal_ms = now_ms;
        trigger_replay_for_active_view(now_ms);
      }
      continue;
    }

    if (ev.is_damper_pedal()) {
      if (has_active_technique_checkpoint()) {
        continue;
      }
      if (take_recorder_.is_recording()) {
        take_recorder_.record_damper_pedal(ev.is_note_on, now_ms);
      }
      if (app_mode_ == AppMode::Onboarding) {
        onboarding_view_.on_sustain_pedal(ev.is_note_on);
      } else if (app_mode_ == AppMode::Foundations) {
        foundations_view_.on_damper_pedal(ev.is_note_on, now_ms);
      } else {
        lesson_view_.on_damper_pedal(ev.is_note_on, ev.from_hardware);
      }
      continue;
    }

    if (!ev.is_note_message()) {
      continue;
    }

    if (!ev.is_note_on && ev.note == core::kPianoRemoteGuardKey) {
      remote_guard_key_held_ = false;
    }

    if (!ev.is_note_on && ev.note < 128U && remote_suppressed_notes_[ev.note]) {
      remote_suppressed_notes_[ev.note] = false;
      continue;
    }
    const double ev_time_ms = (ev.timestamp_ms > 0.0) ? ev.timestamp_ms : now_ms;
    const bool tech_checkpoint_gate = has_active_technique_checkpoint();
    if (!ev.is_note_on && !tech_checkpoint_gate) {
      if (take_recorder_.is_recording()) {
        take_recorder_.record_note_off(ev.note, ev_time_ms);
      }
      if (app_mode_ == AppMode::Foundations) {
        foundations_view_.on_note_off(ev.note, ev_time_ms);
      } else {
        lesson_view_.on_note_off(ev.note);
      }
    }

    if (ev.is_note_on && ev.note < 128U) {
      const bool remote_blocked_mode =
          (tech_checkpoint_gate || app_mode_ == AppMode::MidiMonitor ||
           app_mode_ == AppMode::Onboarding || app_mode_ == AppMode::Foundations ||
           app_mode_ == AppMode::RhythmTap || app_mode_ == AppMode::HarmonyLab);
      const bool in_lessons = (active_practice_stage() == core::AutopilotStage::Stage3Lessons);
      const bool score_uses_a0 =
          in_lessons && core::score_uses_remote_guard_key(lesson_view_.engine().score());
      const bool needs_shift_guard =
          (app_mode_ == AppMode::CompanionTool) ||
          (in_lessons && core::score_uses_remote_keys(lesson_view_.engine().score()));

      if (ev.note == core::kPianoRemoteGuardKey && midi_bar_state_.piano_remote_enabled &&
          !remote_blocked_mode && needs_shift_guard && !score_uses_a0) {
        remote_guard_key_held_ = true;
        remote_suppressed_notes_[ev.note] = true;
        continue;
      }

      const core::PianoRemoteContext pr_ctx{
          .enabled = midi_bar_state_.piano_remote_enabled && !remote_blocked_mode,
          .in_midi_monitor = (app_mode_ == AppMode::MidiMonitor),
          .active_stage = active_practice_stage(),
          .guard_key_held = remote_guard_key_held_,
          .require_shift_guard = needs_shift_guard,
          .score_uses_guard_key = score_uses_a0,
      };
      const auto action = core::resolve_piano_remote_action(ev.note, pr_ctx);
      if (action != core::PianoRemoteAction::None) {
        remote_suppressed_notes_[ev.note] = true;
        execute_piano_remote_action(action, now_ms, today_epoch_day);
        continue;
      }
    }

    if (!tech_checkpoint_gate) {
      if (app_mode_ == AppMode::Foundations && ev.is_note_on) {
        bool chime = false;
        foundations_view_.on_note_on(ev.note, ev.velocity, ev.from_hardware, ev_time_ms, chime);
        if (chime) {
          audio_synth_.play_confirmation_chime();
          complete_unit0_lesson(foundations_view_.engine().lesson_id(), today_epoch_day, now_ms);
        }
      }
      if (app_mode_ == AppMode::RhythmTap && ev.is_note_on) {
        rhythm_tap_view_.on_note_on(ev.note);
      }
      if (app_mode_ == AppMode::CompanionTool && ev.is_note_on) {
        bool chime = false;
        companion_view_.on_note_on(ev.note, ev_time_ms, chime);
        if (chime) {
          audio_synth_.play_confirmation_chime();
        }
      }

      if (take_recorder_.is_recording() && ev.is_note_on) {
        take_recorder_.record_note_on(ev.note, ev.velocity, ev_time_ms);
      }
    }

    chord_grouper_.push_event(ev);

    if (ev.from_hardware) {
      if (ev.is_note_on) {
        if (midi_bar_state_.monitor_midi_in) {
          audio_synth_.note_on(ev.note, ev.velocity);
        }
      } else {
        audio_synth_.note_off(ev.note);
      }
    } else {
      send_outbound_note_logged(ev.note, ev.velocity, ev.channel, ev.is_note_on, now_ms);
    }
  }
}

void AppController::flush_and_route_chords(double now_ms, std::int64_t today_epoch_day) {
  (void)chord_grouper_.flush_if_cardinality(current_expected_cardinality(), now_ms);
  chord_grouper_.update(now_ms);
  for (const auto& chord : chord_grouper_.take_completed_chords()) {
    route_played_chord(chord, now_ms, today_epoch_day);
  }
}

bool AppController::init(const CliOptions& cli_opts) {
  cli_ = cli_opts;

  if (!SDL_Init(SDL_INIT_VIDEO | SDL_INIT_AUDIO)) {
    std::cerr << "Error: SDL_Init(): " << SDL_GetError() << '\n';
    return false;
  }

#ifdef __EMSCRIPTEN__
  float main_scale = 1.0f;
  last_css_w_ = browser_viewport_width();
  last_css_h_ = browser_viewport_height();
  const int init_w = last_css_w_;
  const int init_h = last_css_h_;
  const SDL_WindowFlags window_flags = SDL_WINDOW_RESIZABLE | SDL_WINDOW_HIGH_PIXEL_DENSITY;
#else
  float main_scale = SDL_GetDisplayContentScale(SDL_GetPrimaryDisplay());
  if (main_scale <= 0.0f) {
    main_scale = 1.0f;
  }
  const int init_w = static_cast<int>(cli_.window_width.value_or(1360) * main_scale);
  const int init_h = static_cast<int>(cli_.window_height.value_or(860) * main_scale);
  const SDL_WindowFlags window_flags =
      SDL_WINDOW_RESIZABLE | SDL_WINDOW_HIDDEN | SDL_WINDOW_HIGH_PIXEL_DENSITY;
#endif

  window_ = SDL_CreateWindow("Selfano", init_w, init_h, window_flags);
  if (window_ == nullptr) {
    std::cerr << "Error: SDL_CreateWindow(): " << SDL_GetError() << '\n';
    SDL_Quit();
    return false;
  }

  renderer_ = SDL_CreateRenderer(window_, nullptr);
  if (renderer_ == nullptr) {
    std::cerr << "Error: SDL_CreateRenderer(): " << SDL_GetError() << '\n';
    SDL_DestroyWindow(window_);
    window_ = nullptr;
    SDL_Quit();
    return false;
  }
  SDL_SetRenderVSync(renderer_, 1);
#ifndef __EMSCRIPTEN__
  SDL_SetWindowPosition(window_, SDL_WINDOWPOS_CENTERED, SDL_WINDOWPOS_CENTERED);
  SDL_ShowWindow(window_);
#endif

  IMGUI_CHECKVERSION();
  ImGui::CreateContext();
  ImGuiIO& io = ImGui::GetIO();
  io.ConfigFlags =
      static_cast<ImGuiConfigFlags>(static_cast<unsigned>(io.ConfigFlags) |
                                    static_cast<unsigned>(ImGuiConfigFlags_NavEnableKeyboard));
  io.IniFilename = nullptr;

  ImGui_ImplSDL3_InitForSDLRenderer(window_, renderer_);
  ImGui_ImplSDLRenderer3_Init(renderer_);

  const auto loaded_fonts = ui::load_app_fonts(io, 14.5f);
  if (!loaded_fonts.has_value()) {
    std::cerr << "Error loading fonts: " << loaded_fonts.error() << '\n';
    ImGui_ImplSDLRenderer3_Shutdown();
    ImGui_ImplSDL3_Shutdown();
    ImGui::DestroyContext();
    SDL_DestroyRenderer(renderer_);
    renderer_ = nullptr;
    SDL_DestroyWindow(window_);
    window_ = nullptr;
    SDL_Quit();
    return false;
  }
  fonts_ = *loaded_fonts;
  font_filename_ = std::filesystem::path(fonts_.loaded_smufl_path).filename().string();

  ui::init_design_system(fonts_, cli_.theme_override.value_or(ui::AppTheme::Light), main_scale);

  if (const auto audio_res = audio_synth_.init(); !audio_res.has_value()) {
    midi_bar_state_.status_banner = audio_res.error();
  }
  if (const auto midi_err = midi_engine_.last_error(); !midi_err.empty()) {
    midi_bar_state_.status_banner = midi_err;
  }

  profile_path_ = resolve_profile_path(cli_.profile_path);
  imported_lessons_dir_ = resolve_imported_lessons_dir(profile_path_);
  takes_dir_ = resolve_takes_dir(profile_path_);
  profile_path_str_ = profile_path_.string();
  const std::int64_t boot_epoch_day = current_epoch_day();

  profile_ = core::make_default_profile(boot_epoch_day);
  prev_now_ms_ = midi::MidiEngine::now_ms();

  if (const auto lib_res = lesson_library_.load_built_in_from_directory(resolve_lessons_dir());
      !lib_res.has_value()) {
    std::cerr << "Warning: failed loading built-in lessons: " << lib_res.error() << '\n';
  }
  if (const auto unit0_path = resolve_lessons_dir() / "unit0.json";
      std::filesystem::exists(unit0_path)) {
    if (const auto u0_res = core::load_unit0_catalog_file(unit0_path); u0_res.has_value()) {
      foundations_view_.mutable_engine().set_catalog(*u0_res);
    } else {
      std::cerr << "Warning: failed loading unit0.json: " << u0_res.error() << '\n';
    }
  }
  if (const auto corpus_path = resolve_sight_reading_dir() / "corpus.json";
      std::filesystem::exists(corpus_path)) {
    if (const auto corpus_res = core::load_sight_reading_corpus(corpus_path);
        corpus_res.has_value()) {
      sight_reading_corpus_ = *corpus_res;
      etude_view_.set_corpus(&sight_reading_corpus_);
    } else {
      std::cerr << "Warning: failed loading sight-reading corpus: " << corpus_res.error() << '\n';
    }
  }

#ifdef __EMSCRIPTEN__
  idbfs_hydrated_ = false;
  idbfs_mount_and_load();
  web_install_drop_zone();
#else
  bool profile_loaded_cleanly = false;
  profile_load_failed_ = false;
  if (std::filesystem::exists(profile_path_)) {
    const auto loaded = core::load_profile_file(profile_path_);
    if (loaded.has_value()) {
      profile_ = *loaded;
      profile_loaded_cleanly = true;
    } else {
      profile_load_failed_ = true;
      std::cerr << "Warning: failed to parse profile (" << loaded.error()
                << "); using default profile without overwriting existing file\n";
      if (const auto bak = core::backup_profile_file(profile_path_); bak.has_value()) {
        std::cerr << "Backed up unreadable profile to: " << bak->string() << '\n';
      } else {
        std::cerr << "Warning: " << bak.error() << '\n';
      }
    }
  }
  profile_.weekly_key = core::sync_weekly_key(profile_.weekly_key, boot_epoch_day);
  (void)lesson_library_.load_imported_lessons_from_directory(imported_lessons_dir_,
                                                             profile_.imported_lesson_ids);
  try_open_preferred_midi_ports();
#endif

  apply_profile_to_views(prev_now_ms_);
  snapshot_free_practice_baselines();

#ifndef __EMSCRIPTEN__
  if (!profile_loaded_cleanly && !std::filesystem::exists(profile_path_)) {
    if (const auto res = core::save_profile_file(profile_path_, profile_); !res.has_value()) {
      std::cerr << "Warning: failed to save initial profile: " << res.error() << '\n';
    }
  }
#endif

  last_saved_json_ = core::to_json_string(profile_);
  last_autosave_check_ms_ = prev_now_ms_;

  prev_midi_in_open_ = midi_engine_.is_input_open();
  show_piano_dock_ = !midi_engine_.is_input_open();
  app_mode_ = cli_.initial_mode;
  free_stage_ = cli_.initial_free_stage;
  dev_subtab_ = cli_.initial_dev_subtab;
  if (cli_.initial_studio_free_tools) {
    studio_view_.set_sub_tab(ui::StudioSubTab::FreeTools);
  }
  if (cli_.initial_course_concert_list) {
    course_view_.set_sub_view(ui::CourseSubView::ConcertList);
  }
  if (cli_.showcase_preset.has_value()) {
    staff_showcase_.set_preset(*cli_.showcase_preset);
  }
  show_piano_remote_overlay_ = cli_.open_keymap;

  if (!cli_.import_lesson_path.empty()) {
    if (!handle_imported_file_path(std::filesystem::path(cli_.import_lesson_path), prev_now_ms_,
                                   !cli_.preview_import_modal)) {
      std::cerr << "Error: failed to import lesson '" << cli_.import_lesson_path << "'";
      if (!lesson_view_.mutable_import_error().empty()) {
        std::cerr << ": " << lesson_view_.mutable_import_error();
      }
      std::cerr << '\n';
      profile_load_failed_ = true;
      initialized_ = true;
      shutdown();
      return false;
    }
  }
  if (cli_.open_score_guide) {
    my_pieces_view_.set_score_guide_expanded(true);
  }
  if (!cli_.lesson_id_override.empty()) {
    if (!select_active_lesson(cli_.lesson_id_override, prev_now_ms_, false)) {
      std::cerr << "Error: unknown lesson ID '" << cli_.lesson_id_override << "'\n";
      profile_load_failed_ = true;
      initialized_ = true;
      shutdown();
      return false;
    }
  }
  if (cli_.lesson_learn_tab.has_value()) {
    lesson_view_.set_active_tab(*cli_.lesson_learn_tab ? ui::LessonViewTab::Learn
                                                       : ui::LessonViewTab::Practice);
  }
  if (cli_.open_chapter_guide_tier.has_value()) {
    lesson_view_.open_chapter_guide(*cli_.open_chapter_guide_tier);
  }
  if (cli_.open_curriculum) {
    if (lesson_view_.engine().score().meta.is_imported) {
      lesson_view_.open_my_books_tab();
    } else {
      lesson_view_.open_curriculum_browser();
    }
  }
  if (cli_.open_lesson_settings) {
    lesson_view_.set_active_tab(ui::LessonViewTab::Practice);
    lesson_view_.set_studio_tools_open(true);
    lesson_view_.request_open_settings_popover();
  }
  if (cli_.force_studio_tools) {
    lesson_view_.set_studio_tools_open(true);
  }
  if (cli_.open_theory_popover_index.has_value()) {
    lesson_view_.set_active_tab(ui::LessonViewTab::Practice);
    lesson_view_.request_open_theory_popover_index(*cli_.open_theory_popover_index);
  }
  if (cli_.lesson_mode_override.has_value()) {
    lesson_view_.mutable_engine().set_practice_mode(*cli_.lesson_mode_override);
  }
  if (cli_.lesson_hand_override.has_value()) {
    lesson_view_.mutable_engine().set_hand_mode(*cli_.lesson_hand_override);
  }
  if (cli_.practice_transform_override.has_value()) {
    lesson_view_.set_active_tab(ui::LessonViewTab::Practice);
    if (lesson_view_.engine().config().practice_mode == core::LessonPracticeMode::ChordSkeleton &&
        !cli_.lesson_mode_override.has_value()) {
      lesson_view_.mutable_engine().set_practice_mode(core::LessonPracticeMode::WaitForNote);
    }
    lesson_view_.mutable_engine().set_practice_transform(*cli_.practice_transform_override);
  }
  if (cli_.start_lesson_demo) {
    lesson_view_.start_demo_for_smoke(prev_now_ms_, pending_playback_, 550.0);
  }
  if (cli_.bar_range_override.has_value()) {
    lesson_view_.set_active_tab(ui::LessonViewTab::Practice);
    lesson_view_.mutable_engine().set_custom_bar_range(cli_.bar_range_override);
    lesson_view_.mutable_engine().set_loop_phrase(true);
  }
  if (cli_.focus_loop) {
    lesson_view_.set_active_tab(ui::LessonViewTab::Practice);
    lesson_view_.set_focus_loop_engraving(true);
  }
  if (cli_.seed_bar_mastery) {
    const std::string lid = lesson_view_.engine().score().meta.id;
    const std::size_t n = lesson_view_.engine().score().measures.size();
    auto& lp = profile_.lesson_progress[lid];
    lp.bar_mastery.resize(n);
    for (std::size_t i = 0; i < n; ++i) {
      if (i < n / 4U) {
        lp.bar_mastery[i] = {core::BarMasteryLevel::FluentAtTempo,
                             lesson_view_.engine().score().meta.target_bpm};
      } else if (i < n / 2U) {
        lp.bar_mastery[i] = {core::BarMasteryLevel::SlowClean,
                             lesson_view_.engine().score().meta.target_bpm * 0.78};
      } else if (i < (n * 3U) / 4U) {
        lp.bar_mastery[i] = {core::BarMasteryLevel::WaitClean, 0.0};
      } else {
        lp.bar_mastery[i] = {core::BarMasteryLevel::Unplayed, 0.0};
      }
    }
  }
  if (cli_.simulate_closure) {
    const auto& sc = lesson_view_.engine().score();
    const std::size_t n = sc.measures.size();
    core::LessonProgress before_sim{};
    before_sim.best_clean_bpm = 64.0;
    before_sim.bar_mastery.resize(n);
    for (std::size_t i = 0; i < n; ++i) {
      if (i < n / 4U) {
        before_sim.bar_mastery[i] = {core::BarMasteryLevel::WaitClean, 0.0};
      }
    }
    core::LessonProgress after_sim = before_sim;
    after_sim.best_clean_bpm = 76.0;
    after_sim.phrase_rh_mask = 0x1U;
    for (std::size_t i = 0; i < n; ++i) {
      if (i < n / 4U) {
        after_sim.bar_mastery[i] = {core::BarMasteryLevel::FluentAtTempo, 96.0};
      } else if (i < n / 2U) {
        after_sim.bar_mastery[i] = {core::BarMasteryLevel::SlowClean, 76.0};
      }
    }
    auto gains =
        core::compute_session_gains(sc, before_sim, after_sim, lesson_view_.engine().config(), 660,
                                    "Melody voicing balanced over left hand");
    std::string encore_lbl =
        (gains.encore_phrase_index.has_value() && *gains.encore_phrase_index < sc.phrases.size())
            ? sc.phrases[*gains.encore_phrase_index].label
            : std::string("Phrase A");
    session_closure_modal_.open(std::move(gains), false, std::move(encore_lbl));
  }
  if (cli_.simulate_lapse_days > 0) {
    // Seed 2 prior sessions ending `simulate_lapse_days` ago to showcase Fresh Start + Practice
    // Ritual
    profile_.practice_history.clear();
    core::record_practice_activity(
        profile_, core::PracticeHistoryEntry{
                      .epoch_day = boot_epoch_day - cli_.simulate_lapse_days - 2,
                      .duration_sec = 480,
                      .key_name = "G Minor",
                      .lesson_runs_completed = 2,
                      .active_lesson_title = lesson_view_.engine().score().meta.title,
                      .session_kind = "free",
                      .active_lesson_id = lesson_view_.engine().score().meta.id,
                  });
    core::record_practice_activity(
        profile_, core::PracticeHistoryEntry{
                      .epoch_day = boot_epoch_day - cli_.simulate_lapse_days,
                      .duration_sec = 540,
                      .key_name = "G Minor",
                      .lesson_runs_completed = 3,
                      .active_lesson_title = lesson_view_.engine().score().meta.title,
                      .session_kind = "free",
                      .active_lesson_id = lesson_view_.engine().score().meta.id,
                  });
    profile_.practice_ritual = core::PracticeRitual{};
  }
  capture_lesson_session_baseline(prev_now_ms_);
  if (cli_.auto_ramp) {
    lesson_view_.set_active_tab(ui::LessonViewTab::Practice);
    lesson_view_.mutable_engine().set_practice_mode(core::LessonPracticeMode::SteadyPulse);
    lesson_view_.mutable_engine().set_loop_phrase(true);
    lesson_view_.mutable_engine().set_auto_tempo_ramp(true);
  }
  if (cli_.seed_trouble_spot) {
    core::enqueue_or_update_trouble_spot(profile_.trouble_spot_queue, "t3_04", 1, 2, 112.0, 67.0,
                                         boot_epoch_day - 1);
  }
  if (!cli_.seed_srs_lesson_id.empty()) {
    if (const auto* sc = lesson_library_.find_lesson(cli_.seed_srs_lesson_id); sc != nullptr) {
      core::SrsCard card{};
      card.id = "srs_lesson_" + sc->meta.id;
      card.piece_name = sc->meta.title;
      card.section_name = std::format("Tier {} ({} bars)", sc->meta.tier, sc->measures.size());
      card.chord_roadmap_hint = "i -> iv -> V7 -> i";
      card.due_epoch_day = boot_epoch_day;
      card.lesson_id = sc->meta.id;
      if (srs_view_.deck().find_card(card.id) == nullptr) {
        (void)srs_view_.mutable_deck().add_card(std::move(card));
      }
    }
  }
  if (cli_.memory_fade_override.has_value()) {
    lesson_view_.set_active_tab(ui::LessonViewTab::Practice);
    if (lesson_view_.engine().config().practice_mode == core::LessonPracticeMode::ChordSkeleton &&
        !cli_.lesson_mode_override.has_value()) {
      lesson_view_.mutable_engine().set_practice_mode(core::LessonPracticeMode::WaitForNote);
    }
    lesson_view_.mutable_engine().set_memory_fade(*cli_.memory_fade_override);
  }
  if (!cli_.weekly_key_override.empty()) {
    for (std::size_t ki = 0; ki < core::kWeeklyKeyCycle.size(); ++ki) {
      if (core::format_key_name(core::weekly_key_at(ki)) == cli_.weekly_key_override) {
        profile_.weekly_key.key_index = ki;
        profile_.weekly_key.manual_override = true;
        apply_weekly_key_to_views(prev_now_ms_);
        break;
      }
    }
  }
  if (cli_.warmup_circuit_override.has_value()) {
    warmup_view_.set_circuit_preset(*cli_.warmup_circuit_override);
  }
  if (cli_.warmup_exercise_override.has_value()) {
    warmup_view_.set_exercise(*cli_.warmup_exercise_override);
  }
  if (cli_.flashcard_level_override.has_value()) {
    flashcard_view_.set_level(*cli_.flashcard_level_override, prev_now_ms_);
  }
  if (cli_.etude_level_override.has_value()) {
    etude_view_.set_difficulty(*cli_.etude_level_override);
  }
  if (cli_.etude_source_override.has_value()) {
    etude_view_.set_source_mode(*cli_.etude_source_override);
  }
  if (cli_.ear_mode_override.has_value()) {
    ear_trainer_view_.set_drill_mode(*cli_.ear_mode_override);
  }
  if (cli_.autopilot_preset_override.has_value()) {
    profile_.preferences.autopilot_duration = *cli_.autopilot_preset_override;
  }
  if (cli_.simulate_coach.has_value()) {
    ui::SmokeCoachSimMode sim_mode = ui::SmokeCoachSimMode::Clean;
    if (*cli_.simulate_coach == SmokeCoachMode::Imperfect) {
      sim_mode = ui::SmokeCoachSimMode::Imperfect;
    } else if (*cli_.simulate_coach == SmokeCoachMode::Virtual) {
      sim_mode = ui::SmokeCoachSimMode::Virtual;
    }
    lesson_view_.simulate_completed_run_for_smoke(sim_mode, profile_, boot_epoch_day);
  }

  if (cli_.initial_mode == AppMode::Autopilot) {
    start_autopilot_session(prev_now_ms_);
  }
  if (cli_.simulate_today_step_done) {
    launch_today_step(1U, prev_now_ms_, boot_epoch_day);
    today_session_.step2_subphase = 1;
    free_stage_ = core::AutopilotStage::Stage2BEtudes;
    today_session_.completed_steps[0] = true;
    today_session_.step_goal_reached = true;
    today_session_.evidence_summary = "8 flashcards · 2 passages · 94% notes · avg 1.4s";
    today_session_.offer_reading_promotion = true;
  }

  if (cli_.simulate_take) {
    core::TakeRecorder sim_rec;
    sim_rec.start_recording(lesson_view_.engine().score().meta.id,
                            lesson_view_.engine().effective_bpm(), 0.0);
    sim_rec.record_damper_pedal(true, 100.0);
    sim_rec.record_note_on(60, 82, 120.0);
    sim_rec.record_note_off(60, 520.0);
    sim_rec.record_note_on(64, 88, 560.0);
    sim_rec.record_note_off(64, 960.0);
    sim_rec.record_note_on(67, 92, 1000.0);
    sim_rec.record_note_off(67, 1600.0);
    sim_rec.record_damper_pedal(false, 1800.0);
    active_take_ = sim_rec.stop_recording(1900.0, boot_epoch_day, true);
    active_take_saved_ = false;
  }
  if (cli_.simulate_self_check) {
    lesson_view_.set_active_tab(ui::LessonViewTab::Practice);
    lesson_view_.set_mastery_self_check_pending(true);
  }
  if (!cli_.rhythm_preset_override.empty()) {
    rhythm_tap_view_.select_preset_by_id(cli_.rhythm_preset_override);
  }
  if (!cli_.harmony_preset_override.empty()) {
    harmony_challenge_view_.select_preset_by_id(cli_.harmony_preset_override);
  }
  if (!cli_.technique_checkpoint_override.empty()) {
    launch_today_step(0U, prev_now_ms_, boot_epoch_day);
    active_technique_checkpoint_id_ = cli_.technique_checkpoint_override;
  }

  if (cli_.unit0_lesson_override.has_value()) {
    const auto u_id =
        static_cast<core::FoundationLessonId>(std::clamp(*cli_.unit0_lesson_override - 1, 0, 5));
    launch_unit0_lesson(u_id, "Course", prev_now_ms_);
  } else if (cli_.force_onboarding) {
    app_mode_ = AppMode::Onboarding;
    sidebar_collapsed_ = true;
    onboarding_view_.reset();
    onboarding_view_.jump_to_screen(
        static_cast<core::OnboardingScreen>(cli_.onboarding_screen_override), prev_now_ms_);
  } else if (!profile_.onboarding.completed && !cli_.explicit_tab_requested &&
             cli_.lesson_id_override.empty() && cli_.import_lesson_path.empty() &&
             !cli_.simulate_today_step_done && !cli_.simulate_closure &&
             !cli_.simulate_coach.has_value() && !cli_.open_keymap && !cli_.simulate_take &&
             !cli_.simulate_self_check) {
    app_mode_ = AppMode::Onboarding;
    sidebar_collapsed_ = true;
    onboarding_view_.reset();
  }

  initialized_ = true;
  return true;
}

void AppController::handle_web_viewport_and_idbfs(double now_ms, std::int64_t today_epoch_day) {
#ifdef __EMSCRIPTEN__
  const int css_w = browser_viewport_width();
  const int css_h = browser_viewport_height();
  if (css_w != last_css_w_ || css_h != last_css_h_) {
    last_css_w_ = css_w;
    last_css_h_ = css_h;
    SDL_SetWindowSize(window_, css_w, css_h);
  }

  if (!idbfs_hydrated_ && idbfs_load_done()) {
    idbfs_hydrated_ = true;
    std::error_code ec;
    const bool exists = std::filesystem::exists(profile_path_, ec) && !ec;
    if (exists) {
      const auto loaded = core::load_profile_file(profile_path_);
      if (loaded.has_value()) {
        profile_ = *loaded;
        profile_.weekly_key = core::sync_weekly_key(profile_.weekly_key, today_epoch_day);
        (void)lesson_library_.load_imported_lessons_from_directory(imported_lessons_dir_,
                                                                   profile_.imported_lesson_ids);
        apply_profile_to_views(now_ms);
        if (profile_.onboarding.completed && app_mode_ == AppMode::Onboarding &&
            !cli_.force_onboarding) {
          app_mode_ = AppMode::Home;
          sidebar_collapsed_ = false;
        }
        try_open_preferred_midi_ports();
        last_saved_json_ = core::to_json_string(profile_);
      } else {
        profile_load_failed_ = true;
        std::cerr << "Warning: failed to parse IDBFS profile (" << loaded.error()
                  << "); keeping existing file untouched\n";
        (void)core::backup_profile_file(profile_path_);
      }
    } else {
      persist_profile_now();
    }
  }
#else
  (void)now_ms;
  (void)today_epoch_day;
#endif
}

void AppController::poll_midi_hotplug(double now_ms) {
  if (midi_engine_.poll_hotplug()) {
    if (!midi_engine_.is_input_open() || !midi_engine_.is_output_open()) {
      try_open_preferred_midi_ports();
    }
    const bool now_in_open = midi_engine_.is_input_open();
    if (prev_midi_in_open_ && !now_in_open) {
      chord_grouper_.clear();
      audio_synth_.all_notes_off();
      show_piano_dock_ = true;
      midi_bar_state_.status_banner = "MIDI IN disconnected (waiting for reconnect)";
    } else if (!prev_midi_in_open_ && now_in_open) {
      show_piano_dock_ = false;
      shared_piano_dock_.release_mouse_key(now_ms, frame_events_);
      midi_bar_state_.status_banner = "Connected: " + midi_engine_.active_input_name();
    } else {
      midi_bar_state_.status_banner = "MIDI devices updated";
    }
  }
  prev_midi_in_open_ = midi_engine_.is_input_open();
}

void AppController::poll_sdl_events(double now_ms) {
  ImGuiIO& io = ImGui::GetIO();
  if (io.WantTextInput && !prev_want_text_input_) {
    const auto rel = qwerty_mapper_.release_all(now_ms);
    frame_events_.insert(frame_events_.end(), rel.begin(), rel.end());
  }
  prev_want_text_input_ = io.WantTextInput;

  SDL_Event event{};
  while (SDL_PollEvent(&event)) {
    ImGui_ImplSDL3_ProcessEvent(&event);
    if (event.type == SDL_EVENT_QUIT || (event.type == SDL_EVENT_WINDOW_CLOSE_REQUESTED &&
                                         event.window.windowID == SDL_GetWindowID(window_))) {
      done_ = true;
    } else if (event.type == SDL_EVENT_WINDOW_FOCUS_LOST) {
      const auto rel = qwerty_mapper_.release_all(now_ms);
      frame_events_.insert(frame_events_.end(), rel.begin(), rel.end());
      phase2_sandbox_.release_virtual_piano(now_ms, frame_events_);
      shared_piano_dock_.release_mouse_key(now_ms, frame_events_);
    } else if (event.type == SDL_EVENT_KEY_UP) {
      if (const auto qk = sdl_key_to_qwerty(event.key.key); qk.has_value()) {
        if (const auto ev = qwerty_mapper_.on_key_up(*qk, now_ms); ev.has_value()) {
          frame_events_.push_back(*ev);
        }
      }
    } else if (event.type == SDL_EVENT_KEY_DOWN) {
      if (!audio_unlocked_by_gesture_) {
        audio_synth_.resume();
        audio_unlocked_by_gesture_ = true;
      }
      const bool has_zoom_mod = (event.key.mod & (SDL_KMOD_CTRL | SDL_KMOD_GUI)) != 0;
      if (has_zoom_mod && (event.key.mod & SDL_KMOD_ALT) == 0) {
        if (event.key.key == SDLK_EQUALS || event.key.key == SDLK_PLUS ||
            event.key.key == SDLK_KP_PLUS) {
          apply_zoom_change(+ui::kUiZoomStep, false, now_ms);
          continue;
        }
        if (event.key.key == SDLK_MINUS || event.key.key == SDLK_KP_MINUS) {
          apply_zoom_change(-ui::kUiZoomStep, false, now_ms);
          continue;
        }
        if (event.key.key == SDLK_0 || event.key.key == SDLK_KP_0) {
          apply_zoom_change(0.0f, true, now_ms);
          continue;
        }
      }
      const bool any_modal_open = lesson_view_.is_import_modal_open() ||
                                  lesson_view_.is_curriculum_open() || show_piano_remote_overlay_ ||
                                  session_closure_modal_.is_open() || any_imgui_popup_open_;

      const bool has_alt_only = (event.key.mod & SDL_KMOD_ALT) != 0 &&
                                (event.key.mod & (SDL_KMOD_CTRL | SDL_KMOD_GUI)) == 0;
      if (!io.WantTextInput && !any_modal_open && !event.key.repeat && has_alt_only &&
          active_practice_stage() == core::AutopilotStage::Stage3Lessons &&
          (event.key.key == SDLK_LEFT || event.key.key == SDLK_RIGHT)) {
        const std::string& cur_id = lesson_view_.engine().score().meta.id;
        const auto target_id = (event.key.key == SDLK_LEFT)
                                   ? lesson_library_.previous_lesson_id(cur_id)
                                   : lesson_library_.next_lesson_id(cur_id);
        if (target_id.has_value()) {
          for (const auto& act : playback_scheduler_.panic_all_notes_off()) {
            send_outbound_note_logged(act.note, 0, act.channel, false, now_ms);
          }
          if (select_active_lesson(*target_id, now_ms, true)) {
            if (const auto* sc = lesson_library_.find_lesson(*target_id)) {
              show_hud_toast("Lesson: " + sc->meta.title, now_ms);
            }
          }
        }
        continue;
      }
      const bool has_shortcut_mod =
          (event.key.mod & (SDL_KMOD_CTRL | SDL_KMOD_ALT | SDL_KMOD_GUI)) != 0;
      const bool shift_held = (event.key.mod & SDL_KMOD_SHIFT) != 0;
      if (!io.WantTextInput && !any_modal_open && !has_shortcut_mod) {
        bool handled_lesson_shortcut = false;
        if (!event.key.repeat) {
          const bool in_lesson_practice =
              (active_practice_stage() == core::AutopilotStage::Stage3Lessons &&
               lesson_view_.active_tab() == ui::LessonViewTab::Practice);
          // Avoid stealing QWERTY piano letter keys (A/W/D/L) while virtual keyboard is active
          // without hardware MIDI; allow them directly with hardware MIDI / hidden dock or Shift.
          const bool qwerty_piano_active = show_piano_dock_ && !midi_engine_.is_input_open();
          const bool allow_letter_hotkey = !qwerty_piano_active || shift_held;

          auto run_coach_primary_action = [&]() {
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
            }
          };

          if (event.key.key == SDLK_SPACE) {
            handled_lesson_shortcut = true;
            if (app_mode_ == AppMode::Onboarding) {
              const auto scr = onboarding_view_.engine().screen();
              if (scr == core::OnboardingScreen::MeetYourPiano) {
                const std::array<midi::ScheduledMidiNote, 4> test_notes{{
                    {.note = 60,
                     .velocity = 92,
                     .start_ms = now_ms + 0.0,
                     .duration_ms = 650.0,
                     .channel = 0},
                    {.note = 64,
                     .velocity = 92,
                     .start_ms = now_ms + 70.0,
                     .duration_ms = 580.0,
                     .channel = 0},
                    {.note = 67,
                     .velocity = 92,
                     .start_ms = now_ms + 140.0,
                     .duration_ms = 510.0,
                     .channel = 0},
                    {.note = 72,
                     .velocity = 96,
                     .start_ms = now_ms + 210.0,
                     .duration_ms = 440.0,
                     .channel = 0},
                }};
                panic_and_schedule_playback(test_notes, now_ms);
                onboarding_view_.mutable_engine().confirm_audio_heard();
              } else if (scr == core::OnboardingScreen::PlanReady) {
                onboarding_view_.engine().apply_to_profile(profile_, &lesson_library_);
                apply_profile_to_views(now_ms);
                persist_profile_now();
                app_mode_ = AppMode::Home;
                sidebar_collapsed_ = false;
                show_hud_toast("Welcome to Selfano! Your Day 1 plan is ready.", now_ms);
              }
            } else if (today_session_.active && today_session_.step_goal_reached) {
              finish_today_step_and_advance(false, now_ms, current_epoch_day());
            } else if (app_mode_ == AppMode::Home) {
              const std::int64_t today_day = current_epoch_day();
              const auto plan = core::build_daily_plan(profile_, lesson_library_, today_day,
                                                       today_session_.completed_steps);
              const std::size_t idx = plan.all_completed ? 0U : plan.next_incomplete_index;
              launch_today_step(idx, now_ms, today_day);
            } else if (app_mode_ == AppMode::RhythmTap) {
              auto& eng = rhythm_tap_view_.mutable_engine();
              if (eng.state() == core::RhythmPlaybackState::Running ||
                  eng.state() == core::RhythmPlaybackState::CountIn) {
                eng.stop();
              } else {
                eng.start();
              }
            } else if (active_practice_stage() == core::AutopilotStage::Stage2BEtudes) {
              bool click = false;
              bool accent = false;
              etude_view_.toggle_play_pause(click, accent);
              if (click) {
                audio_synth_.play_metronome_click(accent);
              }
            } else if (in_lesson_practice && lesson_view_.is_post_run_coach_visible()) {
              run_coach_primary_action();
            } else if (in_lesson_practice && (lesson_view_.engine().config().practice_mode ==
                                                  core::LessonPracticeMode::SteadyPulse ||
                                              lesson_view_.engine().config().practice_mode ==
                                                  core::LessonPracticeMode::RubatoFollow)) {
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
            } else {
              trigger_replay_for_active_view(now_ms);
            }
          } else if (in_lesson_practice) {
            if ((event.key.key == SDLK_RETURN || event.key.key == SDLK_KP_ENTER) &&
                lesson_view_.is_post_run_coach_visible()) {
              handled_lesson_shortcut = true;
              run_coach_primary_action();
            } else if (event.key.key == SDLK_R) {
              handled_lesson_shortcut = true;
              lesson_view_.reset_phrase();
              for (const auto& act : playback_scheduler_.panic_all_notes_off()) {
                send_outbound_note_logged(act.note, 0, act.channel, false, now_ms);
              }
              show_hud_toast("Passage Restarted", now_ms);
            } else if (event.key.key == SDLK_1) {
              handled_lesson_shortcut = true;
              lesson_view_.mutable_engine().set_hand_mode(core::LessonHandMode::LeftHand);
              show_hud_toast("Left Hand", now_ms);
            } else if (event.key.key == SDLK_2) {
              handled_lesson_shortcut = true;
              lesson_view_.mutable_engine().set_hand_mode(core::LessonHandMode::RightHand);
              show_hud_toast("Right Hand", now_ms);
            } else if (event.key.key == SDLK_3) {
              handled_lesson_shortcut = true;
              lesson_view_.mutable_engine().set_hand_mode(core::LessonHandMode::HandsTogether);
              show_hud_toast("Both Hands", now_ms);
            } else if (event.key.key == SDLK_MINUS || event.key.key == SDLK_COMMA) {
              handled_lesson_shortcut = true;
              const double bpm = lesson_view_.adjust_bpm(-5.0);
              show_hud_toast(std::format("{:.0f} BPM", bpm), now_ms);
            } else if (event.key.key == SDLK_EQUALS || event.key.key == SDLK_PERIOD) {
              handled_lesson_shortcut = true;
              const double bpm = lesson_view_.adjust_bpm(+5.0);
              show_hud_toast(std::format("{:.0f} BPM", bpm), now_ms);
            } else if (event.key.key == SDLK_M) {
              handled_lesson_shortcut = true;
              const bool met = lesson_view_.toggle_metronome();
              profile_.preferences.metronome_enabled = met;
              persist_profile_now();
              show_hud_toast(met ? "Metronome On" : "Metronome Off", now_ms);
            } else if (event.key.key == SDLK_LEFT || event.key.key == SDLK_RIGHT) {
              handled_lesson_shortcut = true;
              const int delta = (event.key.key == SDLK_LEFT) ? -1 : +1;
              if (shift_held && !lesson_view_.engine().score().measures.empty()) {
                const std::size_t n_bars = lesson_view_.engine().score().measures.size();
                const auto cur = lesson_view_.engine().config().custom_bar_range.value_or(
                    std::pair{lesson_view_.engine().slice_start_bar(),
                              lesson_view_.engine().slice_end_bar()});
                const std::size_t span = cur.second - cur.first;
                const std::size_t next_start =
                    (delta < 0)
                        ? (cur.first > 0U ? cur.first - 1U : 0U)
                        : std::min(n_bars - 1U - std::min(span, n_bars - 1U), cur.first + 1U);
                const std::size_t next_end = std::min(n_bars - 1U, next_start + span);
                lesson_view_.mutable_engine().set_custom_bar_range(std::pair{next_start, next_end});
                show_hud_toast(std::format("Bars {}\xE2\x80\x93{}", next_start + 1U, next_end + 1U),
                               now_ms);
              } else {
                const std::string lbl = lesson_view_.step_phrase(delta);
                show_hud_toast(lbl, now_ms);
              }
            } else if (event.key.key == SDLK_ESCAPE) {
              handled_lesson_shortcut = true;
              if (lesson_view_.is_post_run_coach_visible()) {
                lesson_view_.reset_phrase();
              } else if (!session_closure_modal_.is_open() &&
                         (lesson_view_.completed_runs() > free_practice_baselines_.lesson_runs ||
                          (now_ms - lesson_session_start_ms_) >= 60000.0)) {
                open_session_closure(now_ms, current_epoch_day());
              } else {
                sidebar_collapsed_ = !sidebar_collapsed_;
              }
            } else if (allow_letter_hotkey && event.key.key == SDLK_W) {
              handled_lesson_shortcut = true;
              const auto next_m = (lesson_view_.engine().config().practice_mode ==
                                   core::LessonPracticeMode::WaitForNote)
                                      ? core::LessonPracticeMode::SteadyPulse
                                      : core::LessonPracticeMode::WaitForNote;
              lesson_view_.mutable_engine().set_practice_mode(next_m);
              show_hud_toast(next_m == core::LessonPracticeMode::WaitForNote ? "Wait" : "Steady",
                             now_ms);
            } else if (allow_letter_hotkey && event.key.key == SDLK_L) {
              handled_lesson_shortcut = true;
              const bool looping = lesson_view_.toggle_loop();
              show_hud_toast(looping ? "Loop On" : "Loop Off", now_ms);
            } else if (allow_letter_hotkey && event.key.key == SDLK_A &&
                       lesson_view_.engine().config().hand_mode !=
                           core::LessonHandMode::HandsTogether) {
              handled_lesson_shortcut = true;
              const bool acc = lesson_view_.toggle_accomp();
              if (!acc) {
                for (const auto& act : playback_scheduler_.panic_all_notes_off()) {
                  send_outbound_note_logged(act.note, 0, act.channel, false, now_ms);
                }
              }
              show_hud_toast(acc ? "Accompaniment On" : "Accompaniment Off", now_ms);
            } else if (allow_letter_hotkey && event.key.key == SDLK_D) {
              handled_lesson_shortcut = true;
              trigger_replay_for_active_view(now_ms);
            } else if (allow_letter_hotkey && event.key.key == SDLK_F) {
              handled_lesson_shortcut = true;
              const bool focused = lesson_view_.toggle_focus_loop_engraving();
              show_hud_toast(focused ? "Focus Engraving On" : "Focus Engraving Off", now_ms);
            } else if (event.key.key == SDLK_LEFTBRACKET) {
              handled_lesson_shortcut = true;
              lesson_view_.set_loop_marker(true);
              show_hud_toast("Loop Start Set", now_ms);
            } else if (event.key.key == SDLK_RIGHTBRACKET) {
              handled_lesson_shortcut = true;
              lesson_view_.set_loop_marker(false);
              show_hud_toast("Loop End Set", now_ms);
            }
          }

          if (!handled_lesson_shortcut) {
            if (event.key.key == SDLK_Z) {
              qwerty_mapper_.shift_octave(-1);
            } else if (event.key.key == SDLK_X) {
              qwerty_mapper_.shift_octave(+1);
            }
          }
        }
        if (!handled_lesson_shortcut) {
          if (const auto qk = sdl_key_to_qwerty(event.key.key); qk.has_value()) {
            if (const auto ev = qwerty_mapper_.on_key_down(*qk, now_ms); ev.has_value()) {
              frame_events_.push_back(*ev);
            }
          }
        }
      }
    } else if (event.type == SDL_EVENT_MOUSE_BUTTON_DOWN) {
      if (!audio_unlocked_by_gesture_) {
        audio_synth_.resume();
        audio_unlocked_by_gesture_ = true;
      }
    } else if (event.type == SDL_EVENT_DROP_BEGIN) {
      drag_drop_hover_ = true;
    } else if (event.type == SDL_EVENT_DROP_COMPLETE) {
      drag_drop_hover_ = false;
    } else if (event.type == SDL_EVENT_DROP_FILE) {
      drag_drop_hover_ = false;
      if (event.drop.data != nullptr && has_supported_import_extension(event.drop.data)) {
        std::scoped_lock lock(import_dialog_mutex_);
        pending_import_paths_.emplace_back(event.drop.data);
      }
    }
  }
}

void AppController::update_autopilot(double dt_ms, double now_ms, std::int64_t today_epoch_day) {
  if (app_mode_ != AppMode::Autopilot) {
    return;
  }
  bool safe_boundary = true;
  if (autopilot_.state() == core::AutopilotState::Running) {
    const auto st = autopilot_.current_block().stage;
    if (st == core::AutopilotStage::Stage1WarmUp) {
      safe_boundary = !warmup_view_.is_mid_station();
    } else if (st == core::AutopilotStage::Stage2BEtudes) {
      safe_boundary = !etude_view_.is_mid_bar();
    } else if (st == core::AutopilotStage::Stage3Lessons) {
      safe_boundary = !lesson_view_.is_mid_bar();
      if (stage3_revision_active_) {
        stage3_subphase_elapsed_sec_ += dt_ms / 1000.0;
        if (stage3_subphase_elapsed_sec_ >= stage3_plan_.revision_duration_sec && safe_boundary) {
          stage3_revision_active_ = false;
          cleanup_stage_transitions(now_ms);
          (void)select_active_lesson(stage3_plan_.active_lesson_id, now_ms, false);
          show_hud_toast("Stage 3B: Active Lesson", now_ms);
        }
      }
    }
  }
  const auto tick_ev = autopilot_.update(dt_ms / 1000.0, safe_boundary);
  if (tick_ev.entered_transition) {
    cleanup_stage_transitions(now_ms);
  }
  if (tick_ev.stage_changed) {
    cleanup_stage_transitions(now_ms);
    on_autopilot_stage_entered(now_ms, today_epoch_day);
  }
  if (tick_ev.session_completed) {
    cleanup_stage_transitions(now_ms);
    finalize_autopilot_recap(today_epoch_day);
  }
}

void AppController::update_active_stage(double dt_ms, double now_ms, std::int64_t today_epoch_day) {
  if (has_active_technique_checkpoint()) {
    return;
  }
  if (app_mode_ == AppMode::RhythmTap) {
    bool click = false;
    bool accent = false;
    bool chime = false;
    rhythm_tap_view_.update(dt_ms, click, accent, chime);
    if (click) {
      audio_synth_.play_metronome_click(accent);
    }
    if (chime) {
      audio_synth_.play_confirmation_chime();
    }
    update_today_goal_progress(now_ms, today_epoch_day);
    return;
  }
  if (app_mode_ == AppMode::HarmonyLab) {
    update_today_goal_progress(now_ms, today_epoch_day);
    return;
  }
  if (const auto stage = active_practice_stage(); stage.has_value()) {
    if (*stage == core::AutopilotStage::Stage1WarmUp) {
      bool click = false;
      bool accent = false;
      warmup_view_.update(dt_ms, click, accent);
      if (click) {
        audio_synth_.play_metronome_click(accent);
      }
    } else if (*stage == core::AutopilotStage::Stage2AFlashcards) {
      flashcard_view_.update(now_ms);
    } else if (*stage == core::AutopilotStage::Stage2BEtudes) {
      bool click = false;
      bool accent = false;
      etude_view_.update(dt_ms, click, accent);
      if (click) {
        audio_synth_.play_metronome_click(accent);
      }
    } else if (*stage == core::AutopilotStage::Stage3Lessons) {
      bool click = false;
      bool accent = false;
      bool chime = false;
      bool just_mastered = false;
      double tempo_ramp_delta = 0.0;
      std::vector<midi::ScheduledMidiNote> streamed_playback;
      lesson_view_.update(dt_ms, now_ms, profile_, today_epoch_day, click, accent, chime,
                          just_mastered, streamed_playback, &tempo_ramp_delta);
      if (click) {
        audio_synth_.play_metronome_click(accent);
      }
      if (!streamed_playback.empty()) {
        playback_scheduler_.schedule_batch(streamed_playback);
      }
      if (tempo_ramp_delta > 0.5) {
        show_hud_toast(std::format("Tempo ramped +{:.0f} BPM ({:.0f} BPM)", tempo_ramp_delta,
                                   lesson_view_.engine().effective_bpm()),
                       now_ms);
      } else if (tempo_ramp_delta < -0.5) {
        show_hud_toast(std::format("Tempo eased {:.0f} BPM ({:.0f} BPM)", tempo_ramp_delta,
                                   lesson_view_.engine().effective_bpm()),
                       now_ms);
      }
      if (chime) {
        audio_synth_.play_confirmation_chime();
        flush_free_practice_activity(today_epoch_day, true);
        persist_profile_now();
      }
      if (just_mastered) {
        show_hud_toast("Piece Mastered!", now_ms);
      }
    }
  }
  if (app_mode_ == AppMode::FreePractice || app_mode_ == AppMode::CompanionTool) {
    free_practice_elapsed_sec_ += dt_ms / 1000.0;
    if (app_mode_ == AppMode::FreePractice &&
        (free_stage_ == core::AutopilotStage::Stage2BEtudes ||
         free_stage_ == core::AutopilotStage::Stage4ASrs ||
         free_stage_ == core::AutopilotStage::Stage4BEarTrainer)) {
      const bool completed_any =
          (etude_view_.engine().completed_bars() > free_practice_baselines_.etude_bars) ||
          (srs_view_.deck().session_reviews() > free_practice_baselines_.srs_reviews) ||
          (ear_trainer_view_.engine().melodies_solved() > free_practice_baselines_.ear_solved);
      if (completed_any) {
        flush_free_practice_activity(today_epoch_day, true);
      }
    }
  }
  if (app_mode_ == AppMode::CompanionTool) {
    bool chime = false;
    companion_view_.update(now_ms, dt_ms, chime);
    if (chime) {
      audio_synth_.play_confirmation_chime();
      flush_free_practice_activity(today_epoch_day, true);
    }
  }
  update_today_goal_progress(now_ms, today_epoch_day);
}

void AppController::draw_stage_body(core::AutopilotStage stage, double now_ms,
                                    std::int64_t today_epoch_day) {
  switch (stage) {
  case core::AutopilotStage::Stage1WarmUp:
    if (warmup_view_.draw(fonts_.smufl_font, fonts_.ui_font, now_ms, pending_playback_)) {
      if (const auto idx = core::find_weekly_key_index(warmup_view_.key()); idx.has_value()) {
        profile_.weekly_key.key_index = *idx;
        profile_.weekly_key.manual_override = true;
      }
      profile_.preferences.minor_scale_mode = warmup_view_.minor_mode();
      apply_weekly_key_to_views(now_ms);
      persist_profile_now();
    }
    break;
  case core::AutopilotStage::Stage2AFlashcards:
    flashcard_view_.draw(fonts_.smufl_font, fonts_.ui_font, now_ms, pending_playback_);
    break;
  case core::AutopilotStage::Stage2BEtudes: {
    bool click = false;
    bool accent = false;
    etude_view_.draw(fonts_.smufl_font, fonts_.ui_font, click, accent);
    if (click) {
      audio_synth_.play_metronome_click(accent);
    }
    break;
  }
  case core::AutopilotStage::Stage3Lessons: {
    sync_take_ui_state(now_ms);
    const auto lv_act = lesson_view_.draw(fonts_.smufl_font, fonts_.ui_font, lesson_library_,
                                          profile_, today_epoch_day);
    if (lv_act.toggle_record_take) {
      toggle_take_recording(now_ms, today_epoch_day);
    }
    if (lv_act.play_recorded_take) {
      start_take_replay(now_ms);
    }
    if (lv_act.stop_recorded_take) {
      stop_take_replay(now_ms);
    }
    if (lv_act.compare_with_demo) {
      stop_take_replay(now_ms);
      bool demo_stopped = false;
      std::vector<midi::ScheduledMidiNote> demo_stream;
      lesson_view_.toggle_demo(now_ms, demo_stream, demo_stopped);
      if (!demo_stopped && !demo_stream.empty()) {
        playback_scheduler_.schedule_batch(demo_stream);
      }
    }
    if (lv_act.record_again) {
      stop_take_replay(now_ms);
      active_take_.reset();
      active_take_saved_ = false;
      toggle_take_recording(now_ms, today_epoch_day);
    }
    if (lv_act.keep_recorded_take) {
      keep_active_take(now_ms, today_epoch_day);
    }
    if (lv_act.discard_recorded_take) {
      stop_take_replay(now_ms);
      active_take_.reset();
      active_take_saved_ = false;
    }
    if (lv_act.confirm_mastery_self_check) {
      audio_synth_.play_confirmation_chime();
      show_hud_toast("Confirmed Mastered \xE2\x80\x94 added to Concert List!", now_ms);
    }
    if (lv_act.decline_mastery_self_check) {
      show_hud_toast("Kept in Learning \xE2\x80\x94 take your time", now_ms);
    }
    if (lv_act.metronome_click) {
      audio_synth_.play_metronome_click(lv_act.metronome_accent);
    }
    if (lv_act.phrase_chime) {
      audio_synth_.play_confirmation_chime();
    }
    if (lv_act.stop_all_playback) {
      for (const auto& act : playback_scheduler_.panic_all_notes_off()) {
        send_outbound_note_logged(act.note, 0, act.channel, false, now_ms);
      }
    }
    if (lv_act.trigger_demo_playback) {
      for (const auto& act : playback_scheduler_.panic_all_notes_off()) {
        send_outbound_note_logged(act.note, 0, act.channel, false, now_ms);
      }
      bool demo_stopped = false;
      std::vector<midi::ScheduledMidiNote> demo_stream;
      lesson_view_.toggle_demo(now_ms, demo_stream, demo_stopped);
      if (!demo_stopped && !demo_stream.empty()) {
        playback_scheduler_.schedule_batch(demo_stream);
      }
    }
    if (!lv_act.preview_playback_notes.empty()) {
      for (const auto& act : playback_scheduler_.panic_all_notes_off()) {
        send_outbound_note_logged(act.note, 0, act.channel, false, now_ms);
      }
      for (const auto& n : lv_act.preview_playback_notes) {
        pending_playback_.push_back(midi::ScheduledMidiNote{
            .note = n.midi,
            .velocity = n.velocity,
            .start_ms = now_ms + n.start_ms,
            .duration_ms = n.duration_ms,
            .channel = n.channel,
        });
      }
    }
    if (lv_act.select_lesson_id.has_value()) {
      for (const auto& act : playback_scheduler_.panic_all_notes_off()) {
        send_outbound_note_logged(act.note, 0, act.channel, false, now_ms);
      }
      lesson_view_.set_revision_context(false);
      (void)select_active_lesson(*lv_act.select_lesson_id, now_ms, true);
    } else if (lv_act.next_lesson_id.has_value()) {
      for (const auto& act : playback_scheduler_.panic_all_notes_off()) {
        send_outbound_note_logged(act.note, 0, act.channel, false, now_ms);
      }
      lesson_view_.set_revision_context(false);
      (void)select_active_lesson(*lv_act.next_lesson_id, now_ms, true);
    }
    if (lv_act.launch_seam_practice.has_value()) {
      const auto& [cur_id, nxt_id] = *lv_act.launch_seam_practice;
      const auto* cur_sc = lesson_library_.find_lesson(cur_id);
      const auto* nxt_sc = lesson_library_.find_lesson(nxt_id);
      if (cur_sc != nullptr && nxt_sc != nullptr) {
        if (const auto seam = core::build_seam_practice_score(*cur_sc, *nxt_sc, 4U, 4U);
            seam.has_value()) {
          for (const auto& act : playback_scheduler_.panic_all_notes_off()) {
            send_outbound_note_logged(act.note, 0, act.channel, false, now_ms);
          }
          lesson_view_.set_revision_context(false);
          lesson_view_.load_seam_practice(*seam, nxt_id);
          show_hud_toast("Seam Practice (8 bars)", now_ms);
        }
      }
    }
    if (lv_act.add_to_srs_requested) {
      promote_lesson_to_srs(lv_act.add_to_srs_lesson_id, today_epoch_day, now_ms);
    }
    if (lv_act.launch_trouble_spot_index.has_value()) {
      launch_trouble_spot_drill(*lv_act.launch_trouble_spot_index, now_ms);
    }
    if (lv_act.pull_piece_warmup) {
      launch_piece_key_warmup(now_ms);
    } else if (lv_act.pull_piece_flashcards.has_value()) {
      launch_piece_flashcards(lv_act.pull_piece_flashcards->first,
                              lv_act.pull_piece_flashcards->second, now_ms);
    } else if (lv_act.pull_piece_etude) {
      launch_piece_etude(now_ms);
    }
    if (lv_act.request_end_session) {
      open_session_closure(now_ms, today_epoch_day);
    }
    if (lv_act.request_back_navigation) {
      cleanup_stage_transitions(now_ms);
      if (today_session_.active) {
        today_session_.active = false;
        app_mode_ = AppMode::Home;
      } else if (lesson_view_.engine().score().meta.is_imported) {
        studio_view_.set_sub_tab(ui::StudioSubTab::MyPieces);
        app_mode_ = AppMode::Studio;
      } else {
        app_mode_ = AppMode::Course;
      }
      sidebar_collapsed_ = false;
    }
    if (!lv_act.hud_toast.empty()) {
      show_hud_toast(lv_act.hud_toast, now_ms);
    }
    if (lv_act.completed_memory_srs_review.has_value()) {
      const auto& [card_id, rating] = *lv_act.completed_memory_srs_review;
      (void)srs_view_.mutable_deck().review_card_by_id(card_id, rating, today_epoch_day);
      const char* r_str = (rating == core::SrsRating::Good)   ? "Good"
                          : (rating == core::SrsRating::Hard) ? "Hard"
                                                              : "Again";
      persist_profile_now();
      show_hud_toast(std::format("Memory Recall verified -> SRS rated {}", r_str), now_ms);
    }
    if (lv_act.request_import_file_dialog) {
      request_musicxml_file_dialog();
    }
    if (lv_act.save_imported_lesson.has_value()) {
      save_and_activate_imported_lesson(*lv_act.save_imported_lesson, now_ms);
    }
    if (lv_act.delete_imported_lesson_id.has_value()) {
      delete_imported_lesson(*lv_act.delete_imported_lesson_id, now_ms);
    }
    if (lv_act.profile_dirty) {
      warmup_view_.set_metronome_enabled(profile_.preferences.metronome_enabled);
      warmup_view_.set_light_paper_theme(profile_.preferences.light_paper_staff);
      flashcard_view_.set_light_paper_theme(profile_.preferences.light_paper_staff);
      etude_view_.apply_preferences(
          profile_.preferences.metronome_enabled, profile_.preferences.light_paper_staff,
          etude_view_.engine().config().bpm, etude_view_.engine().config().hand_mode);
      ear_trainer_view_.set_light_paper_theme(profile_.preferences.light_paper_staff);
      persist_profile_now();
    }
    break;
  }
  case core::AutopilotStage::Stage4ASrs: {
    const auto srs_act = srs_view_.draw(today_epoch_day, &lesson_library_);
    if (srs_act.launch_memory_lesson_id.has_value()) {
      if (const auto* sc = lesson_library_.find_lesson(*srs_act.launch_memory_lesson_id);
          sc != nullptr) {
        cleanup_stage_transitions(now_ms);
        const auto it = profile_.lesson_progress.find(sc->meta.id);
        const core::LessonProgress prog =
            (it != profile_.lesson_progress.end()) ? it->second : core::LessonProgress{};
        const auto lvl = prog.memory_map_clean ? core::MemoryFadeLevel::BlankMemory
                                               : core::MemoryFadeLevel::HarmonyMapOnly;
        lesson_view_.launch_memory_recall(*sc, prog, lvl,
                                          srs_act.launch_memory_card_id.value_or(""));
        free_stage_ = core::AutopilotStage::Stage3Lessons;
        if (app_mode_ != AppMode::Autopilot) {
          app_mode_ = AppMode::FreePractice;
        }
        show_hud_toast("Memory Recall (MIDI): " + sc->meta.title, now_ms);
      }
    }
    break;
  }
  case core::AutopilotStage::Stage4BEarTrainer:
    ear_trainer_view_.draw(fonts_.smufl_font, fonts_.ui_font, now_ms, pending_playback_);
    break;
  }
}

void AppController::draw_today_runner_bar_section(double now_ms, std::int64_t today_epoch_day) {
  const auto& cur_step = today_session_.plan.steps[today_session_.current_step_index];
  std::string progress_detail;
  if (today_session_.current_step_index == 0U) {
    if (app_mode_ == AppMode::RhythmTap) {
      progress_detail = "Rhythm Tap micro-drill";
    } else if (app_mode_ == AppMode::HarmonyLab) {
      progress_detail = "Harmony Lab cadence";
    } else if (app_mode_ == AppMode::Foundations) {
      progress_detail = "Unit 0 refresher";
    } else {
      progress_detail = std::format("{} warm-up", cur_step.key_name);
    }
  } else if (today_session_.current_step_index == 1U) {
    if (today_session_.step2_subphase == 0) {
      const std::uint32_t done_fc =
          flashcard_view_.engine().session_attempts() - today_session_.base_flashcard_attempts;
      progress_detail = std::format(
          "{}/{} flashcards", std::min<int>(static_cast<int>(done_fc), cur_step.flashcard_goal),
          cur_step.flashcard_goal);
    } else {
      const int done_passages = static_cast<int>(
          (etude_view_.engine().completed_bars() - today_session_.base_etude_bars) / 4U);
      progress_detail =
          std::format("{}/{} passages", std::min(done_passages, cur_step.etude_passage_goal),
                      cur_step.etude_passage_goal);
    }
  } else if (today_session_.current_step_index == 2U) {
    const int done_runs =
        static_cast<int>(lesson_view_.completed_runs() - today_session_.base_lesson_runs);
    progress_detail =
        std::format("{}/{} milestones", std::min(done_runs, cur_step.lesson_milestone_goal),
                    cur_step.lesson_milestone_goal);
  } else {
    if (cur_step.step4_rotation == core::Step4Rotation::EarAndHarmony) {
      const int done_ear = static_cast<int>(ear_trainer_view_.engine().melodies_solved() -
                                            today_session_.base_ear_solved);
      progress_detail = std::format("{}/{} prompts", std::min(done_ear, cur_step.lock_in_goal),
                                    cur_step.lock_in_goal);
    } else {
      const int done_runs =
          static_cast<int>(lesson_view_.completed_runs() - today_session_.base_lesson_runs);
      progress_detail = std::format("{}/{} passes", std::min(done_runs, cur_step.lock_in_goal),
                                    cur_step.lock_in_goal);
    }
  }

  const std::string next_lbl =
      (today_session_.current_step_index + 1U < 4U)
          ? today_session_.plan.steps[today_session_.current_step_index + 1U].title
          : std::string{};
  const ui::TodayRunnerBarState tr_state{
      .step_index = today_session_.current_step_index,
      .step_title = cur_step.title,
      .progress_detail = progress_detail,
      .step_goal_reached = today_session_.step_goal_reached,
      .evidence_summary = today_session_.evidence_summary,
      .next_step_label = next_lbl,
      .is_final_step = (today_session_.current_step_index == 3U),
      .offer_reading_promotion = today_session_.offer_reading_promotion,
      .next_reading_level = std::min(5, profile_.onboarding.reading_level + 1),
  };
  const auto tr_act = ui::draw_today_runner_bar(tr_state);
  if (tr_act.return_to_today) {
    cleanup_stage_transitions(now_ms);
    today_session_.active = false;
    app_mode_ = AppMode::Home;
    sidebar_collapsed_ = false;
  } else if (tr_act.skip_step) {
    finish_today_step_and_advance(true, now_ms, today_epoch_day);
  } else if (tr_act.advance_next_step) {
    finish_today_step_and_advance(false, now_ms, today_epoch_day);
  } else if (tr_act.repeat_one_more_round) {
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
      today_session_.step2_subphase = 0;
      flashcard_view_.mutable_engine().reset_session_metrics();
      today_session_.base_flashcard_attempts = 0U;
      free_stage_ = core::AutopilotStage::Stage2AFlashcards;
    }
    today_session_.base_warmup_runs = warmup_view_.engine().completed_runs();
    today_session_.base_etude_bars = etude_view_.engine().completed_bars();
    today_session_.base_lesson_runs = lesson_view_.completed_runs();
    today_session_.base_ear_solved = ear_trainer_view_.engine().melodies_solved();
    show_hud_toast("One more round — take your time", now_ms);
  } else if (tr_act.accept_reading_promotion) {
    if (core::promote_reading_level(profile_)) {
      today_session_.offer_reading_promotion = false;
      persist_profile_now();
      show_hud_toast(std::format("Reading Level {} unlocked!", profile_.onboarding.reading_level),
                     now_ms);
    }
  } else if (tr_act.defer_reading_promotion) {
    core::defer_reading_level_promotion(profile_);
    today_session_.offer_reading_promotion = false;
    persist_profile_now();
    show_hud_toast("Staying at current Reading Level", now_ms);
  }
}

bool AppController::has_active_technique_checkpoint() const noexcept {
  if (!today_session_.active || today_session_.current_step_index != 0U ||
      active_technique_checkpoint_id_.empty()) {
    return false;
  }
  return core::find_technique_checkpoint(active_technique_checkpoint_id_) != nullptr;
}

bool AppController::draw_due_technique_checkpoint(double now_ms) {
  if (!has_active_technique_checkpoint()) {
    return false;
  }
  const auto* cp = core::find_technique_checkpoint(active_technique_checkpoint_id_);
  if (cp == nullptr) {
    return false;
  }
  const float scale = ImGui::GetStyle().FontScaleDpi;
  const float avail_w = ImGui::GetContentRegionAvail().x;
  const float cp_w = std::min(780.0f * scale, std::max(360.0f * scale, avail_w - 8.0f * scale));
  const float left_pad = std::max(0.0f, (avail_w - cp_w) * 0.5f);

  ImGui::Dummy(ImVec2(0.0f, 12.0f * scale));
  ImGui::SetCursorPosX(ImGui::GetCursorPosX() + left_pad);
  const auto cp_act = ui::draw_technique_checkpoint_card(*cp, cp_w);
  if (cp_act.acknowledged) {
    core::mark_technique_checkpoint_seen(profile_, active_technique_checkpoint_id_);
    active_technique_checkpoint_id_.clear();
    chord_grouper_.clear();
    persist_profile_now();
    show_hud_toast("Technique checkpoint noted!", now_ms);
  } else if (cp_act.dismissed) {
    active_technique_checkpoint_id_.clear();
    chord_grouper_.clear();
  }
  ImGui::Dummy(ImVec2(0.0f, 12.0f * scale));
  return true;
}

void AppController::render_ui(double now_ms, std::int64_t today_epoch_day) {
  ImGui_ImplSDLRenderer3_NewFrame();
  ImGui_ImplSDL3_NewFrame();
  ImGui::NewFrame();

  const ImGuiViewport* viewport = ImGui::GetMainViewport();
  const float scale = ImGui::GetStyle().FontScaleDpi;
  ImGui::SetNextWindowPos(viewport->WorkPos);
  ImGui::SetNextWindowSize(viewport->WorkSize);
  constexpr auto kRootFlags =
      static_cast<ImGuiWindowFlags>(static_cast<unsigned>(ImGuiWindowFlags_NoDecoration) |
                                    static_cast<unsigned>(ImGuiWindowFlags_NoMove) |
                                    static_cast<unsigned>(ImGuiWindowFlags_NoResize) |
                                    static_cast<unsigned>(ImGuiWindowFlags_NoSavedSettings) |
                                    static_cast<unsigned>(ImGuiWindowFlags_NoBringToFrontOnFocus) |
                                    static_cast<unsigned>(ImGuiWindowFlags_NoScrollbar) |
                                    static_cast<unsigned>(ImGuiWindowFlags_NoScrollWithMouse));

  ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(0.0f, 0.0f));
  ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, ImVec2(0.0f, 0.0f));

  if (ImGui::Begin("SelfanoRoot", nullptr, kRootFlags)) {
    const bool hide_sidebar_for_onboarding = (app_mode_ == AppMode::Onboarding);
    const float sidebar_w = (sidebar_collapsed_ || hide_sidebar_for_onboarding)
                                ? 0.0f
                                : std::min(232.0f * scale, viewport->WorkSize.x * 0.34f);
    if (!sidebar_collapsed_ && !hide_sidebar_for_onboarding) {
      std::size_t due_lessons = 0;
      for (const auto& [lid, lp] : profile_.lesson_progress) {
        (void)lid;
        if (core::effective_mastery_status(lp, today_epoch_day) ==
            core::LessonMasteryStatus::NeedsReview) {
          ++due_lessons;
        }
      }
      const ui::SidebarViewState sb_state{
          .active_section = to_shell_section(app_mode_),
          .active_free_stage = free_stage_,
          .active_lesson_is_imported = lesson_view_.engine().score().meta.is_imported,
          .in_today_session = today_session_.active,
          .autopilot_preset = profile_.preferences.autopilot_duration,
          .show_piano_dock = show_piano_dock_,
          .show_piano_remote_hints = profile_.preferences.show_piano_remote_hints,
          .imported_pieces_count = lesson_library_.imported_lessons().size(),
          .due_srs_count = srs_view_.deck().due_cards(today_epoch_day).size(),
          .due_lessons_count = due_lessons,
          .font_filename = font_filename_,
          .profile_path = profile_path_str_,
      };
      const auto sb_act =
          ui::draw_sidebar(sb_state, autopilot_, midi_engine_, audio_synth_, chord_grouper_,
                           midi_bar_state_, qwerty_mapper_.base_octave(), now_ms, sidebar_w);
      handle_shell_chrome_actions(sb_act, now_ms);
      ImGui::SameLine(0.0f, 0.0f);
    }

    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(24.0f * scale, 18.0f * scale));
    ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, ImVec2(10.0f * scale, 8.0f * scale));
    if (ImGui::BeginChild("##selfano_workspace", ImVec2(0.0f, 0.0f),
                          ImGuiChildFlags_AlwaysUseWindowPadding,
                          ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse)) {
      if (sidebar_collapsed_ && app_mode_ != AppMode::Autopilot &&
          app_mode_ != AppMode::Onboarding) {
        const bool in_lessons = (active_practice_stage() == core::AutopilotStage::Stage3Lessons);
        const auto focus_act = ui::draw_focus_mode_strip(
            show_piano_dock_, midi_engine_, audio_synth_, chord_grouper_, midi_bar_state_,
            qwerty_mapper_.base_octave(), now_ms, in_lessons);
        handle_shell_chrome_actions(focus_act, now_ms);
      }

      const bool dock_visible =
          show_piano_dock_ &&
          (active_practice_stage().has_value() || app_mode_ == AppMode::CompanionTool ||
           app_mode_ == AppMode::Foundations || app_mode_ == AppMode::RhythmTap ||
           app_mode_ == AppMode::HarmonyLab);
      const float piano_h = std::min(114.0f * scale, viewport->WorkSize.y * 0.24f);
      const float dock_reserve_h = dock_visible ? (piano_h + 36.0f * scale) : 0.0f;

      if (app_mode_ == AppMode::Onboarding) {
        const auto ob_act = onboarding_view_.draw(
            fonts_.smufl_font, fonts_.ui_font, midi_engine_, audio_synth_, chord_grouper_,
            midi_bar_state_, qwerty_mapper_.base_octave(), now_ms, virtual_events_);
        handle_midi_popover_actions(ob_act.midi_bar_actions, now_ms);
        if (ob_act.midi_bar_actions.test_chord_triggered) {
          onboarding_view_.mutable_engine().confirm_audio_heard();
        }
        if (ob_act.play_test_chord) {
          const std::array<midi::ScheduledMidiNote, 4> test_notes{{
              {.note = 60,
               .velocity = 92,
               .start_ms = now_ms + 0.0,
               .duration_ms = 650.0,
               .channel = 0},
              {.note = 64,
               .velocity = 92,
               .start_ms = now_ms + 70.0,
               .duration_ms = 580.0,
               .channel = 0},
              {.note = 67,
               .velocity = 92,
               .start_ms = now_ms + 140.0,
               .duration_ms = 510.0,
               .channel = 0},
              {.note = 72,
               .velocity = 96,
               .start_ms = now_ms + 210.0,
               .duration_ms = 440.0,
               .channel = 0},
          }};
          panic_and_schedule_playback(test_notes, now_ms);
        }
        if (ob_act.completed_and_apply) {
          onboarding_view_.engine().apply_to_profile(profile_, &lesson_library_);
          apply_profile_to_views(now_ms);
          persist_profile_now();
          app_mode_ = AppMode::Home;
          sidebar_collapsed_ = false;
          show_hud_toast("Welcome to Selfano! Your Day 1 plan is ready.", now_ms);
        }
      } else if (app_mode_ == AppMode::Home) {
        if (ImGui::BeginChild("##home_scroll", ImVec2(0.0f, 0.0f))) {
          sync_profile_from_views();
          const auto home_actions =
              ui::draw_home_dashboard(profile_, flashcard_view_.engine(), today_epoch_day,
                                      &lesson_library_, today_session_.completed_steps);
          if (home_actions.profile_dirty) {
            persist_profile_now();
          }
          if (home_actions.start_today_plan) {
            const auto plan = core::build_daily_plan(profile_, lesson_library_, today_epoch_day,
                                                     today_session_.completed_steps);
            const std::size_t idx = plan.all_completed ? 0U : plan.next_incomplete_index;
            launch_today_step(idx, now_ms, today_epoch_day);
          } else if (home_actions.launch_today_step.has_value()) {
            launch_today_step(*home_actions.launch_today_step, now_ms, today_epoch_day);
          } else if (home_actions.quick_two_min_run) {
            resume_active_piece_from_bench(now_ms, true);
          } else if (home_actions.open_my_pieces) {
            cleanup_stage_transitions(now_ms);
            today_session_.active = false;
            studio_view_.set_sub_tab(ui::StudioSubTab::MyPieces);
            app_mode_ = AppMode::Studio;
          } else if (home_actions.open_course) {
            cleanup_stage_transitions(now_ms);
            today_session_.active = false;
            app_mode_ = AppMode::Course;
          }
        }
        ImGui::EndChild();
      } else if (app_mode_ == AppMode::Autopilot) {
        if (autopilot_.state() == core::AutopilotState::Completed) {
          if (ImGui::BeginChild("##ap_recap_scroll", ImVec2(0.0f, 0.0f))) {
            const auto recap_act = ui::draw_autopilot_recap(autopilot_.summary());
            if (recap_act.return_home) {
              autopilot_.reset_to_idle();
              app_mode_ = AppMode::Home;
              sidebar_collapsed_ = false;
            } else if (recap_act.start_another) {
              start_autopilot_session(now_ms);
            }
          }
          ImGui::EndChild();
        } else {
          const auto ap_act = ui::draw_autopilot_bar(autopilot_, sidebar_collapsed_);
          if (ap_act.toggle_sidebar) {
            sidebar_collapsed_ = !sidebar_collapsed_;
          }
          if (ap_act.toggle_pause) {
            autopilot_.toggle_pause();
          }
          if (ap_act.repeat_block) {
            autopilot_.repeat_block();
          }
          if (ap_act.skip_block) {
            const auto res = autopilot_.skip_block();
            cleanup_stage_transitions(now_ms);
            if (res.stage_changed) {
              on_autopilot_stage_entered(now_ms, today_epoch_day);
            }
            if (res.session_completed) {
              finalize_autopilot_recap(today_epoch_day);
            }
          }
          if (ap_act.end_early) {
            (void)autopilot_.end_early();
            cleanup_stage_transitions(now_ms);
            finalize_autopilot_recap(today_epoch_day);
          }

          ImGui::Dummy(ImVec2(0.0f, 8.0f * scale));

          if (autopilot_.state() == core::AutopilotState::TransitionBanner) {
            if (ui::draw_autopilot_transition(autopilot_)) {
              autopilot_.dismiss_transition();
              cleanup_stage_transitions(now_ms);
              on_autopilot_stage_entered(now_ms, today_epoch_day);
            }
          } else if (autopilot_.state() != core::AutopilotState::Completed) {
            if (ImGui::BeginChild("##autopilot_stage_body", ImVec2(0.0f, -dock_reserve_h))) {
              draw_stage_body(autopilot_.current_block().stage, now_ms, today_epoch_day);
            }
            ImGui::EndChild();
          }
        }
      } else if (app_mode_ == AppMode::Course) {
        ui::CourseReplayState replay_st{};
        if (replaying_take_ && active_take_.has_value()) {
          replay_st.duration_ms = active_take_->duration_ms;
          replay_st.elapsed_ms =
              std::clamp(now_ms - take_replay_start_ms_, 0.0, active_take_->duration_ms);
          if (replay_st.elapsed_ms >= replay_st.duration_ms && replay_st.duration_ms > 0.0) {
            replaying_take_ = false;
            cached_replay_notes_.clear();
          } else {
            replay_st.is_replaying = true;
            if (const auto* sc = lesson_library_.find_lesson(active_take_->lesson_id);
                sc != nullptr) {
              replay_st.lesson_title = sc->meta.title;
            }
          }
        }
        const auto cv_act =
            course_view_.draw(lesson_library_, profile_, today_epoch_day, replay_st);
        if (cv_act.stop_take_replay) {
          stop_take_replay(now_ms);
        }
        if (!cv_act.preview_playback_notes.empty()) {
          for (const auto& act : playback_scheduler_.panic_all_notes_off()) {
            send_outbound_note_logged(act.note, 0, act.channel, false, now_ms);
          }
          for (const auto& n : cv_act.preview_playback_notes) {
            pending_playback_.push_back(midi::ScheduledMidiNote{
                .note = n.midi,
                .velocity = n.velocity,
                .start_ms = now_ms + n.start_ms,
                .duration_ms = n.duration_ms,
                .channel = n.channel,
            });
          }
        }
        if (cv_act.open_lesson_id.has_value()) {
          cleanup_stage_transitions(now_ms);
          if (const auto u0 = core::parse_foundation_lesson_id(*cv_act.open_lesson_id);
              u0.has_value()) {
            launch_unit0_lesson(*u0, "Course", now_ms);
          } else if (select_active_lesson(*cv_act.open_lesson_id, now_ms, true)) {
            free_stage_ = core::AutopilotStage::Stage3Lessons;
            app_mode_ = AppMode::FreePractice;
          }
        } else if (cv_act.play_from_memory.has_value()) {
          const auto& [lid, card_id] = *cv_act.play_from_memory;
          if (const auto* sc = lesson_library_.find_lesson(lid); sc != nullptr) {
            cleanup_stage_transitions(now_ms);
            const auto it = profile_.lesson_progress.find(sc->meta.id);
            const core::LessonProgress prog =
                (it != profile_.lesson_progress.end()) ? it->second : core::LessonProgress{};
            const auto lvl = prog.memory_map_clean ? core::MemoryFadeLevel::BlankMemory
                                                   : core::MemoryFadeLevel::HarmonyMapOnly;
            lesson_view_.launch_memory_recall(*sc, prog, lvl, card_id);
            lesson_view_.set_breadcrumb_origin("Course \xC2\xB7 Concert List");
            lesson_view_.set_suppress_back_button(false);
            free_stage_ = core::AutopilotStage::Stage3Lessons;
            app_mode_ = AppMode::FreePractice;
            show_hud_toast("Concert Recall: " + sc->meta.title, now_ms);
          }
        } else if (cv_act.record_take_lesson_id.has_value()) {
          cleanup_stage_transitions(now_ms);
          if (select_active_lesson(*cv_act.record_take_lesson_id, now_ms, false, false)) {
            lesson_view_.mutable_engine().set_phrase_index(std::nullopt);
            lesson_view_.mutable_engine().set_hand_mode(core::LessonHandMode::HandsTogether);
            lesson_view_.mutable_engine().set_practice_mode(core::LessonPracticeMode::SteadyPulse);
            lesson_view_.set_studio_tools_open(false);
            lesson_view_.set_breadcrumb_origin("Course \xC2\xB7 Concert List");
            mini_performance_context_ = true;
            free_stage_ = core::AutopilotStage::Stage3Lessons;
            app_mode_ = AppMode::FreePractice;
            toggle_take_recording(now_ms, today_epoch_day);
          }
        } else if (cv_act.play_last_take_lesson_id.has_value()) {
          play_saved_take_for_lesson(*cv_act.play_last_take_lesson_id, now_ms);
        } else if (cv_act.rerun_checkin_requested) {
          cleanup_stage_transitions(now_ms);
          onboarding_view_.reset();
          onboarding_view_.jump_to_screen(core::OnboardingScreen::StartingPoint, now_ms);
          app_mode_ = AppMode::Onboarding;
          sidebar_collapsed_ = true;
        }
      } else if (app_mode_ == AppMode::Foundations) {
        if (today_session_.active) {
          draw_today_runner_bar_section(now_ms, today_epoch_day);
        }
        if (ImGui::BeginChild("##foundations_body", ImVec2(0.0f, -dock_reserve_h))) {
          if (!draw_due_technique_checkpoint(now_ms)) {
            const auto fv_act =
                foundations_view_.draw(fonts_.smufl_font, fonts_.ui_font,
                                       chord_grouper_.held_notes(), now_ms, today_session_.active);
            if (!fv_act.preview_playback.empty()) {
              panic_and_schedule_playback(fv_act.preview_playback, now_ms);
            }
            if (fv_act.lesson_completed_and_continue) {
              complete_unit0_lesson(foundations_view_.engine().lesson_id(), today_epoch_day,
                                    now_ms);
              if (!today_session_.active && fv_act.select_next_unit0.has_value()) {
                launch_unit0_lesson(*fv_act.select_next_unit0, "Course", now_ms);
              } else if (today_session_.active && app_mode_ == AppMode::Foundations) {
                finish_today_step_and_advance(false, now_ms, today_epoch_day);
              } else if (!today_session_.active) {
                app_mode_ = AppMode::Course;
              }
            } else if (fv_act.back_requested) {
              cleanup_stage_transitions(now_ms);
              if (today_session_.active) {
                today_session_.active = false;
                app_mode_ = AppMode::Home;
              } else {
                app_mode_ = AppMode::Course;
              }
            }
          }
        }
        ImGui::EndChild();
      } else if (app_mode_ == AppMode::RhythmTap) {
        if (today_session_.active) {
          draw_today_runner_bar_section(now_ms, today_epoch_day);
        }
        if (ImGui::BeginChild("##rhythm_tap_body", ImVec2(0.0f, -dock_reserve_h))) {
          if (!draw_due_technique_checkpoint(now_ms)) {
            const auto rt_act = rhythm_tap_view_.draw();
            if (rt_act.back_requested) {
              cleanup_stage_transitions(now_ms);
              if (today_session_.active) {
                today_session_.active = false;
                app_mode_ = AppMode::Home;
              } else {
                studio_view_.set_sub_tab(ui::StudioSubTab::FreeTools);
                app_mode_ = AppMode::Studio;
              }
            }
          }
        }
        ImGui::EndChild();
      } else if (app_mode_ == AppMode::HarmonyLab) {
        if (today_session_.active) {
          draw_today_runner_bar_section(now_ms, today_epoch_day);
        }
        if (ImGui::BeginChild("##harmony_lab_body", ImVec2(0.0f, -dock_reserve_h))) {
          if (!draw_due_technique_checkpoint(now_ms)) {
            const auto hc_act = harmony_challenge_view_.draw(fonts_.smufl_font, fonts_.ui_font);
            if (!hc_act.preview_playback.empty()) {
              std::vector<midi::ScheduledMidiNote> batch;
              batch.reserve(hc_act.preview_playback.size());
              for (const auto& n : hc_act.preview_playback) {
                batch.push_back(midi::ScheduledMidiNote{
                    .note = n.midi,
                    .velocity = n.velocity,
                    .start_ms = now_ms + n.start_ms,
                    .duration_ms = n.duration_ms,
                    .channel = n.channel,
                });
              }
              panic_and_schedule_playback(batch, now_ms);
            }
            if (hc_act.back_requested) {
              cleanup_stage_transitions(now_ms);
              if (today_session_.active) {
                today_session_.active = false;
                app_mode_ = AppMode::Home;
              } else {
                studio_view_.set_sub_tab(ui::StudioSubTab::FreeTools);
                app_mode_ = AppMode::Studio;
              }
            }
          }
        }
        ImGui::EndChild();
      } else if (app_mode_ == AppMode::Studio || app_mode_ == AppMode::MyPieces) {
        const auto st_act = studio_view_.draw(
            my_pieces_view_, lesson_library_, profile_, profile_.active_lesson_id, today_epoch_day,
            srs_view_.deck().due_cards(today_epoch_day).size(), lesson_view_.mutable_import_error(),
            lesson_view_.is_import_modal_open());
        if (st_act.my_pieces.request_import_dialog) {
          request_musicxml_file_dialog();
        }
        if (st_act.my_pieces.open_lesson_id.has_value()) {
          cleanup_stage_transitions(now_ms);
          if (select_active_lesson(*st_act.my_pieces.open_lesson_id, now_ms, true)) {
            free_stage_ = core::AutopilotStage::Stage3Lessons;
            app_mode_ = AppMode::FreePractice;
          }
        }
        if (st_act.my_pieces.record_lesson_id.has_value()) {
          cleanup_stage_transitions(now_ms);
          if (select_active_lesson(*st_act.my_pieces.record_lesson_id, now_ms, true)) {
            lesson_view_.mutable_engine().set_phrase_index(std::nullopt);
            lesson_view_.mutable_engine().set_hand_mode(core::LessonHandMode::HandsTogether);
            lesson_view_.mutable_engine().set_practice_mode(core::LessonPracticeMode::SteadyPulse);
            lesson_view_.set_studio_tools_open(false);
            lesson_view_.set_breadcrumb_origin("Studio");
            mini_performance_context_ = true;
            free_stage_ = core::AutopilotStage::Stage3Lessons;
            app_mode_ = AppMode::FreePractice;
            toggle_take_recording(now_ms, today_epoch_day);
          }
        }
        if (st_act.my_pieces.open_bridge_lesson_id.has_value()) {
          cleanup_stage_transitions(now_ms);
          if (select_active_lesson(*st_act.my_pieces.open_bridge_lesson_id, now_ms, true)) {
            free_stage_ = core::AutopilotStage::Stage3Lessons;
            app_mode_ = AppMode::FreePractice;
          }
        }
        if (st_act.my_pieces.edit_lesson.has_value()) {
          lesson_view_.open_edit_imported_lesson(*st_act.my_pieces.edit_lesson);
        }
        if (st_act.my_pieces.delete_lesson_id.has_value()) {
          delete_imported_lesson(*st_act.my_pieces.delete_lesson_id, now_ms);
        }
        if (st_act.open_companion_tool) {
          cleanup_stage_transitions(now_ms);
          last_skill_lab_was_companion_ = true;
          app_mode_ = AppMode::CompanionTool;
        } else if (st_act.open_rhythm_tap) {
          cleanup_stage_transitions(now_ms);
          rhythm_tap_view_.set_breadcrumb_origin("Studio");
          app_mode_ = AppMode::RhythmTap;
        } else if (st_act.open_harmony_lab) {
          cleanup_stage_transitions(now_ms);
          harmony_challenge_view_.set_breadcrumb_origin("Studio");
          app_mode_ = AppMode::HarmonyLab;
        } else if (st_act.open_free_stage.has_value()) {
          cleanup_stage_transitions(now_ms);
          free_stage_ = *st_act.open_free_stage;
          if (free_stage_ == core::AutopilotStage::Stage1WarmUp) {
            warmup_view_.set_exercise(core::WarmUpExerciseKind::FullCircuit);
          }
          last_skill_lab_stage_ = free_stage_;
          last_skill_lab_was_companion_ = false;
          app_mode_ = AppMode::FreePractice;
        }
      } else if (app_mode_ == AppMode::FreePractice) {
        if (today_session_.active) {
          draw_today_runner_bar_section(now_ms, today_epoch_day);
        } else if (free_stage_ != core::AutopilotStage::Stage3Lessons) {
          if (return_to_piece_title_.has_value()) {
            ui::begin_card("##return_piece_bar", {}, 6.0f, 10.0f, true, true);
            const std::string back_lbl =
                std::format("\xE2\x86\x90 Back to {}##back_to_piece", *return_to_piece_title_);
            if (ui::pill_button(back_lbl.c_str(), ui::ButtonTone::Primary, ui::IconId::None, 28.0f,
                                0.0f, true)) {
              cleanup_stage_transitions(now_ms);
              if (flashcard_view_.engine().has_custom_deck()) {
                flashcard_view_.mutable_engine().clear_custom_deck(now_ms);
              }
              return_to_piece_title_.reset();
              free_stage_ = core::AutopilotStage::Stage3Lessons;
            }
            ImGui::SameLine(0.0f, 10.0f * scale);
            {
              ui::ScopedFont sf(ui::TypeStyle::Caption);
              ImGui::AlignTextToFramePadding();
              ImGui::TextColored(
                  ui::colors().text_secondary,
                  "Pull lens active \xC2\xB7 returns to your exact bar, hand & tempo");
            }
            ui::end_card();
            ImGui::Dummy(ImVec2(0.0f, 6.0f * scale));
          }
          const auto sl_act =
              ui::draw_skill_lab_bar(to_shell_section(app_mode_), free_stage_,
                                     srs_view_.deck().due_cards(today_epoch_day).size());
          handle_shell_chrome_actions(sl_act, now_ms);
        }
        if (ImGui::BeginChild("##free_stage_body", ImVec2(0.0f, -dock_reserve_h))) {
          if (!draw_due_technique_checkpoint(now_ms)) {
            draw_stage_body(free_stage_, now_ms, today_epoch_day);
          }
        }
        ImGui::EndChild();
      } else if (app_mode_ == AppMode::CompanionTool) {
        const auto sl_act =
            ui::draw_skill_lab_bar(to_shell_section(app_mode_), free_stage_,
                                   srs_view_.deck().due_cards(today_epoch_day).size());
        handle_shell_chrome_actions(sl_act, now_ms);
        if (ImGui::BeginChild("##companion_tool_body", ImVec2(0.0f, -dock_reserve_h))) {
          bool chime = false;
          companion_view_.draw(fonts_.ui_font, now_ms, chime);
          if (chime) {
            audio_synth_.play_confirmation_chime();
          }
        }
        ImGui::EndChild();
      } else if (app_mode_ == AppMode::MidiMonitor) {
        if (ImGui::BeginChild("##midi_monitor_body", ImVec2(0.0f, 0.0f))) {
          const auto mon_act =
              midi_monitor_view_.draw(midi_engine_, audio_synth_, now_ms, virtual_events_,
                                      pending_playback_, midi_bar_state_.status_banner);
          if (mon_act.panic_triggered) {
            trigger_panic_all(now_ms);
          }
          if (mon_act.open_key_map) {
            show_piano_remote_overlay_ = true;
          }
          if (mon_act.test_sustain_pulse) {
            (void)midi_engine_.send_control_change(64, 127, mon_act.test_channel);
            midi_monitor_view_.record_outbound_cc(64, 127, mon_act.test_channel, now_ms);
            (void)midi_engine_.send_control_change(64, 0, mon_act.test_channel);
            midi_monitor_view_.record_outbound_cc(64, 0, mon_act.test_channel, now_ms);
            show_hud_toast("Sent Sustain CC 64 Pulse", now_ms);
          }
        }
        ImGui::EndChild();
      } else {
        {
          ui::ScopedFont tf(ui::TypeStyle::Title);
          ImGui::AlignTextToFramePadding();
          ImGui::TextUnformatted("Developer Tools");
        }
        ImGui::SameLine(0.0f, 16.0f * scale);
        static constexpr std::array<std::string_view, 2> kDevTabs{"MIDI Sandbox", "Staff Showcase"};
        ui::segmented_control("##dev_seg", &dev_subtab_, kDevTabs, 270.0f, 30.0f);
        ui::hairline_separator(8.0f);

        if (ImGui::BeginChild("##dev_body", ImVec2(0.0f, 0.0f))) {
          if (dev_subtab_ == 0) {
            phase2_sandbox_.draw(fonts_.smufl_font, fonts_.ui_font, chord_grouper_.held_notes(),
                                 midi_bar_state_.piano_mode, now_ms, virtual_events_,
                                 pending_playback_);
          } else {
            staff_showcase_.draw_contents(fonts_.smufl_font, fonts_.ui_font);
          }
        }
        ImGui::EndChild();
      }

      if (dock_visible) {
        ui::draw_virtual_piano_dock_header(shared_piano_dock_.is_showing_88_keys(),
                                           qwerty_mapper_.base_octave());
        const auto stage = active_practice_stage();
        ui::VirtualPianoHighlights hi{};
        hi.held = chord_grouper_.held_notes();
        if (replaying_take_ && active_take_.has_value()) {
          const double el =
              std::clamp(now_ms - take_replay_start_ms_, 0.0, active_take_->duration_ms);
          for (const auto m : core::active_replay_midi_notes(
                   std::span<const core::LessonPlaybackNote>(cached_replay_notes_), el)) {
            if (m < 128U) {
              hi.correct[m] = true;
            }
          }
        } else if (stage.has_value()) {
          switch (*stage) {
          case core::AutopilotStage::Stage1WarmUp:
            hi = warmup_view_.virtual_piano_highlights(chord_grouper_.held_notes());
            break;
          case core::AutopilotStage::Stage2AFlashcards:
            hi = flashcard_view_.virtual_piano_highlights(chord_grouper_.held_notes());
            break;
          case core::AutopilotStage::Stage2BEtudes:
            hi = etude_view_.virtual_piano_highlights(chord_grouper_.held_notes());
            break;
          case core::AutopilotStage::Stage3Lessons:
            hi = lesson_view_.virtual_piano_highlights(chord_grouper_.held_notes());
            break;
          case core::AutopilotStage::Stage4BEarTrainer:
            hi = ear_trainer_view_.virtual_piano_highlights(chord_grouper_.held_notes());
            break;
          case core::AutopilotStage::Stage4ASrs:
            break;
          }
        } else if (app_mode_ == AppMode::Foundations) {
          hi = foundations_view_.virtual_piano_highlights(chord_grouper_.held_notes());
        } else if (app_mode_ == AppMode::RhythmTap) {
          hi = rhythm_tap_view_.virtual_piano_highlights(chord_grouper_.held_notes());
        } else if (app_mode_ == AppMode::HarmonyLab) {
          hi = harmony_challenge_view_.virtual_piano_highlights(chord_grouper_.held_notes());
        } else if (app_mode_ == AppMode::CompanionTool) {
          hi = companion_view_.virtual_piano_highlights(chord_grouper_.held_notes());
        }
        shared_piano_dock_.draw("##shared_virtual_piano", midi_bar_state_.piano_mode, hi, now_ms,
                                virtual_events_, piano_h);
      }
    }
    ImGui::EndChild();
    ImGui::PopStyleVar(2);

    const bool shift_guard_active =
        (app_mode_ == AppMode::CompanionTool) ||
        (active_practice_stage() == core::AutopilotStage::Stage3Lessons &&
         core::score_uses_remote_keys(lesson_view_.engine().score()));
    if (ui::draw_piano_remote_overlay(show_piano_remote_overlay_,
                                      midi_bar_state_.piano_remote_enabled,
                                      profile_.preferences.show_piano_remote_hints,
                                      active_practice_stage(), shift_guard_active)) {
      persist_profile_now();
    }

    const bool lesson_view_drew_import =
        (active_practice_stage() == core::AutopilotStage::Stage3Lessons);
    if (!lesson_view_drew_import) {
      if (const auto saved_score = lesson_view_.draw_import_modal(); saved_score.has_value()) {
        save_and_activate_imported_lesson(*saved_score, now_ms);
        free_stage_ = core::AutopilotStage::Stage3Lessons;
        app_mode_ = AppMode::FreePractice;
      }
    }

    if (drag_drop_hover_ || web_is_file_drag_active()) {
      ui::draw_drop_overlay();
    }

    const auto closure_act = session_closure_modal_.draw();
    if (closure_act.play_encore_phrase.has_value()) {
      encore_completed_this_session_ = true;
      lesson_view_.mutable_engine().set_custom_bar_range(std::nullopt);
      lesson_view_.mutable_engine().set_phrase_index(*closure_act.play_encore_phrase);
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
    }

    ui::draw_hud_toast(hud_toast_text_, now_ms - hud_toast_ms_);
    any_imgui_popup_open_ = ImGui::IsPopupOpen(nullptr, ImGuiPopupFlags_AnyPopupId);
  }
  ImGui::End();
  ImGui::PopStyleVar(2);
}

void AppController::present_and_capture() {
  ImGuiIO& io = ImGui::GetIO();
  ImGui::Render();
  const ImVec4 clear_color = ui::colors().canvas_bg;
  SDL_SetRenderScale(renderer_, io.DisplayFramebufferScale.x, io.DisplayFramebufferScale.y);
  SDL_SetRenderDrawColorFloat(renderer_, clear_color.x, clear_color.y, clear_color.z,
                              clear_color.w);
  SDL_RenderClear(renderer_);
  ImGui_ImplSDLRenderer3_RenderDrawData(ImGui::GetDrawData(), renderer_);

  ++rendered_frames_;
#ifndef __EMSCRIPTEN__
  const bool should_capture = !cli_.screenshot_path.empty() && !screenshot_saved_ &&
                              ((cli_.smoke_frames > 0 && rendered_frames_ >= cli_.smoke_frames) ||
                               (cli_.smoke_frames == 0 && rendered_frames_ >= 3));
  if (should_capture) {
    SDL_Surface* surface = SDL_RenderReadPixels(renderer_, nullptr);
    if (surface != nullptr) {
      if (!SDL_SaveBMP(surface, cli_.screenshot_path.c_str())) {
        std::cerr << "Error saving screenshot: " << SDL_GetError() << '\n';
      }
      SDL_DestroySurface(surface);
    } else {
      std::cerr << "Error reading pixels: " << SDL_GetError() << '\n';
    }
    screenshot_saved_ = true;
  }
#endif

  SDL_RenderPresent(renderer_);

  if (cli_.smoke_frames > 0 && rendered_frames_ >= cli_.smoke_frames) {
    done_ = true;
#ifdef __EMSCRIPTEN__
    emscripten_cancel_main_loop();
#endif
  }
}

void AppController::tick() {
  if (done_) {
    return;
  }

  const double now_ms = midi::MidiEngine::now_ms();
  const double dt_ms = std::clamp(now_ms - prev_now_ms_, 0.0, 100.0);
  prev_now_ms_ = now_ms;
  const std::int64_t today_epoch_day = current_epoch_day();
  ui::begin_design_system_frame(static_cast<float>(dt_ms / 1000.0));

  handle_web_viewport_and_idbfs(now_ms, today_epoch_day);

  frame_events_.clear();
  virtual_events_.clear();
  pending_playback_.clear();

  poll_midi_hotplug(now_ms);
  poll_sdl_events(now_ms);
  drain_pending_imports(now_ms);

  midi_engine_.drain_input_events(frame_events_);

  if (!injected_cli_notes_ && !cli_.inject_notes.empty() && rendered_frames_ == 1) {
    injected_cli_notes_ = true;
    double offset = 0.0;
    for (const std::uint8_t n : cli_.inject_notes) {
      frame_events_.push_back(midi::MidiNoteEvent{
          .note = n,
          .velocity = 96,
          .is_note_on = true,
          .is_soft_pedal = false,
          .from_hardware = false,
          .timestamp_ms = now_ms + offset,
      });
      offset += 10.0;
    }
  }

  process_note_events(frame_events_, now_ms, today_epoch_day);
  flush_and_route_chords(now_ms, today_epoch_day);

  update_autopilot(dt_ms, now_ms, today_epoch_day);
  update_active_stage(dt_ms, now_ms, today_epoch_day);
  if (replaying_take_ && active_take_.has_value() &&
      (now_ms - take_replay_start_ms_) >= active_take_->duration_ms + 120.0) {
    replaying_take_ = false;
  }

  for (const auto& act : playback_scheduler_.update(now_ms)) {
    send_outbound_note_logged(act.note, act.velocity, act.channel, act.is_note_on, now_ms);
  }

  ui::set_show_piano_key_hints(
      (profile_.preferences.show_piano_remote_hints || cli_.force_key_hints) &&
      midi_bar_state_.piano_remote_enabled && (app_mode_ != AppMode::MidiMonitor));

  render_ui(now_ms, today_epoch_day);

  if (!virtual_events_.empty()) {
    process_note_events(virtual_events_, now_ms, today_epoch_day);
    flush_and_route_chords(now_ms, today_epoch_day);
  }
  if (!pending_playback_.empty()) {
    panic_and_schedule_playback(pending_playback_, now_ms);
  }

  autosave_if_dirty(now_ms);
  present_and_capture();
}

void AppController::shutdown() {
  if (!initialized_) {
    return;
  }
  flush_free_practice_activity(current_epoch_day(), true);
  persist_profile_now();

  midi_engine_.send_all_notes_off();
  audio_synth_.shutdown();

  ImGui_ImplSDLRenderer3_Shutdown();
  ImGui_ImplSDL3_Shutdown();
  ImGui::DestroyContext();

  if (renderer_ != nullptr) {
    SDL_DestroyRenderer(renderer_);
    renderer_ = nullptr;
  }
  if (window_ != nullptr) {
    SDL_DestroyWindow(window_);
    window_ = nullptr;
  }
  SDL_Quit();
  initialized_ = false;
}

} // namespace selfano::app
