#include "ui/lesson_view.hpp"

#include "core/key_signature.hpp"
#include "core/lesson_engine.hpp"
#include "core/lesson_library.hpp"
#include "core/lesson_score.hpp"
#include "core/musicxml_importer.hpp"
#include "core/pitch.hpp"
#include "core/practice_transforms.hpp"
#include "core/profile_store.hpp"
#include "core/srs_deck.hpp"
#include "core/theory_glossary.hpp"

#include "midi/chord_grouper.hpp"
#include "midi/midi_scheduler.hpp"

#include "ui/design_system.hpp"
#include "ui/icons.hpp"
#include "ui/lesson_brief_view.hpp"
#include "ui/lesson_staff_adapter.hpp"
#include "ui/pedagogy_diagrams.hpp"
#include "ui/staff_renderer.hpp"
#include "ui/virtual_piano.hpp"
#include "ui/widgets.hpp"

#include "imgui.h"

#include <algorithm>
#include <array>
#include <cfloat>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <format>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace selfano::ui {

namespace {

std::string format_bar_number(std::uint32_t number) {
  return number == 0 ? "Pickup" : std::to_string(number);
}

std::string format_bar_range(std::uint32_t first, std::uint32_t last) {
  if (first == last) {
    return first == 0 ? "Pickup" : std::format("Bar {}", first);
  }
  return std::format("Bars {}–{}", format_bar_number(first), format_bar_number(last));
}

void append_playback_notes(double now_ms, std::span<const core::LessonPlaybackNote> notes,
                           std::vector<midi::ScheduledMidiNote>& out) {
  for (const auto& n : notes) {
    out.push_back(midi::ScheduledMidiNote{
        .note = n.midi,
        .velocity = n.velocity,
        .start_ms = now_ms + n.start_ms,
        .duration_ms = n.duration_ms,
        .channel = n.channel,
    });
  }
}

[[nodiscard]] const char* transform_short_label(core::PracticeTransform tx) noexcept {
  switch (tx) {
  case core::PracticeTransform::Straight:
    return "Straight";
  case core::PracticeTransform::DottedLongShort:
    return "Long\xE2\x80\x93Short";
  case core::PracticeTransform::DottedShortLong:
    return "Short\xE2\x80\x93Long";
  case core::PracticeTransform::Burst4Plus1:
    return "4+1 Bursts";
  case core::PracticeTransform::HandBlocking:
    return "Block Chords";
  }
  return "Straight";
}

[[nodiscard]] core::PracticeTransform suggest_speed_lab_for_spot(const core::LessonScore& score,
                                                                 const core::TroubleSpot& spot) {
  std::size_t broken_8th_16th = 0U;
  std::size_t running_subdiv = 0U;
  for (std::size_t b = spot.start_bar_index; b <= spot.end_bar_index && b < score.measures.size();
       ++b) {
    const auto& m = score.measures[b];
    for (const auto* evs : {&m.treble_events, &m.bass_events}) {
      for (const auto& ev : *evs) {
        if (!ev.is_rest && (ev.duration.base == core::NoteBaseDuration::Eighth ||
                            ev.duration.base == core::NoteBaseDuration::Sixteenth)) {
          ++running_subdiv;
          if (ev.notes.size() == 1U) {
            ++broken_8th_16th;
          }
        }
      }
    }
  }
  if (broken_8th_16th >= 6U && broken_8th_16th * 2U >= running_subdiv) {
    return core::PracticeTransform::HandBlocking;
  }
  return core::PracticeTransform::DottedLongShort;
}

} // namespace

void LessonView::load_lesson(const core::LessonScore& score, const core::LessonProgress& progress) {
  const auto step = core::suggest_next_practice_step(score, progress);
  just_mastered_banner_ = false;
  show_post_run_coach_ = false;
  pending_mastery_self_check_ = false;
  comfort_check_choice_ = 0;
  coach_focus_bar_.reset();
  last_loop_accuracy_.reset();
  trouble_spot_saved_for_run_ = false;
  linked_srs_card_id_.clear();
  pending_memory_srs_review_.reset();
  last_run_summary_.reset();
  active_harmony_explanation_.reset();
  seam_next_lesson_id_.reset();
  focus_loop_engraving_ = false;
  heatmap_dragging_ = false;
  wait_stall_sec_ = 0.0f;
  last_stall_target_idx_ = 0U;
  active_tab_ = step.open_learn_brief ? LessonViewTab::Learn : LessonViewTab::Practice;
  engine_.load_score(score, step.target_config);
}

void LessonView::load_seam_practice(const core::LessonScore& seam_score,
                                    std::string next_lesson_id) {
  just_mastered_banner_ = false;
  show_post_run_coach_ = false;
  pending_mastery_self_check_ = false;
  comfort_check_choice_ = 0;
  coach_focus_bar_.reset();
  last_loop_accuracy_.reset();
  trouble_spot_saved_for_run_ = false;
  linked_srs_card_id_.clear();
  pending_memory_srs_review_.reset();
  last_run_summary_.reset();
  active_harmony_explanation_.reset();
  seam_next_lesson_id_ = std::move(next_lesson_id);
  active_tab_ = LessonViewTab::Practice;

  core::LessonConfig cfg{};
  cfg.practice_mode = core::LessonPracticeMode::WaitForNote;
  cfg.hand_mode = core::LessonHandMode::HandsTogether;
  cfg.tempo_step = core::TempoLadderStep::Slow60;
  engine_.load_score(seam_score, cfg);
}

void LessonView::launch_trouble_spot_drill(const core::LessonScore& score,
                                           const core::LessonProgress& /*progress*/,
                                           const core::TroubleSpotCard& card) {
  just_mastered_banner_ = false;
  show_post_run_coach_ = false;
  pending_mastery_self_check_ = false;
  comfort_check_choice_ = 0;
  coach_focus_bar_.reset();
  last_loop_accuracy_.reset();
  trouble_spot_saved_for_run_ = false;
  linked_srs_card_id_.clear();
  pending_memory_srs_review_.reset();
  last_run_summary_.reset();
  active_harmony_explanation_.reset();
  active_tab_ = LessonViewTab::Practice;

  core::LessonConfig cfg{};
  cfg.practice_mode = core::LessonPracticeMode::SteadyPulse;
  cfg.hand_mode = core::LessonHandMode::HandsTogether;
  cfg.custom_bar_range = std::pair{card.start_bar_index, card.end_bar_index};
  cfg.loop_phrase = true;
  cfg.auto_tempo_ramp = true;
  cfg.ramp_step_bpm = 4.0;
  if (card.current_clean_bpm >= 40.0) {
    cfg.tempo_step = core::TempoLadderStep::Custom;
    cfg.custom_bpm = card.current_clean_bpm;
  } else {
    cfg.tempo_step = core::TempoLadderStep::Slow60;
  }
  engine_.load_score(score, cfg);
}

void LessonView::launch_memory_recall(const core::LessonScore& score,
                                      const core::LessonProgress& /*progress*/,
                                      core::MemoryFadeLevel level, std::string linked_srs_card_id) {
  just_mastered_banner_ = false;
  show_post_run_coach_ = false;
  pending_mastery_self_check_ = false;
  comfort_check_choice_ = 0;
  coach_focus_bar_.reset();
  last_loop_accuracy_.reset();
  trouble_spot_saved_for_run_ = false;
  linked_srs_card_id_ = std::move(linked_srs_card_id);
  pending_memory_srs_review_.reset();
  last_run_summary_.reset();
  active_harmony_explanation_.reset();
  active_tab_ = LessonViewTab::Practice;

  core::LessonConfig cfg{};
  cfg.practice_mode = core::LessonPracticeMode::WaitForNote;
  cfg.hand_mode = core::LessonHandMode::HandsTogether;
  cfg.tempo_step = core::TempoLadderStep::Target100;
  cfg.memory_fade = level;
  engine_.load_score(score, cfg);
}

void LessonView::start_practicing(core::UserProfile& profile, LessonViewActions& actions) {
  const auto& score = engine_.score();
  if (!score.meta.id.empty()) {
    auto& progress = profile.lesson_progress[score.meta.id];
    if (!progress.brief_read) {
      progress.brief_read = true;
      actions.profile_dirty = true;
    }
  }
  actions.stop_all_playback = true;
  set_active_tab(LessonViewTab::Practice);
}

void LessonView::set_active_tab(LessonViewTab tab) noexcept {
  if (tab == LessonViewTab::Learn) {
    engine_.stop();
    coach_focus_bar_.reset();
    active_harmony_explanation_.reset();
  }
  active_tab_ = tab;
}

void LessonView::apply_preferences(bool metronome_enabled, bool light_paper, bool show_fingerings,
                                   bool show_harmony) {
  metronome_enabled_ = metronome_enabled;
  light_paper_theme_ = light_paper;
  show_fingerings_ = show_fingerings;
  show_harmony_ = show_harmony;
}

void LessonView::set_revision_context(bool is_revision, std::string lesson_id) {
  is_revision_mode_ = is_revision;
  revision_lesson_id_ = std::move(lesson_id);
}

std::size_t LessonView::expected_chord_cardinality() const noexcept {
  const auto& targets = engine_.targets();
  const std::size_t idx = engine_.active_target_index();
  if (idx < targets.size()) {
    return std::max<std::size_t>(1U, targets[idx].expected_midi.size());
  }
  return 1U;
}

void LessonView::finalize_completed_run(core::UserProfile& profile, std::int64_t today_epoch_day,
                                        bool& out_chime, bool& out_just_mastered) {
  out_chime = true;
  trouble_spot_saved_for_run_ = false;
  comfort_check_choice_ = 0;
  const auto summary = engine_.build_run_summary();
  last_run_summary_ = summary;
  const double run_acc =
      engine_.config().loop_phrase ? engine_.last_loop_accuracy() : summary.accuracy;
  if (engine_.config().loop_phrase) {
    show_post_run_coach_ = false;
    coach_focus_bar_.reset();
    last_loop_accuracy_ = run_acc;
  } else {
    show_post_run_coach_ = true;
    last_loop_accuracy_.reset();
    const bool clean =
        run_acc >= (summary.practice_mode == core::LessonPracticeMode::ChordSkeleton ? 0.85 : 0.90);
    if (!clean) {
      if (const auto spot = core::find_trouble_spot(summary); spot.has_value()) {
        coach_focus_bar_ = spot->start_bar_index;
      } else {
        coach_focus_bar_.reset();
      }
    } else {
      coach_focus_bar_.reset();
    }
  }

  const auto& id = engine_.score().meta.id;
  if (id.empty()) {
    return;
  }
  if (const auto& range = engine_.config().custom_bar_range; range.has_value()) {
    (void)core::complete_trouble_spot_review(profile.trouble_spot_queue, id, range->first,
                                             range->second, run_acc, engine_.effective_bpm(),
                                             today_epoch_day);
  }
  auto& prog = profile.lesson_progress[id];
  const auto upd = core::apply_run_to_progress(prog, summary, engine_.score().meta.target_bpm,
                                               today_epoch_day, true);

  if (summary.memory_fade != core::MemoryFadeLevel::FullScore && !linked_srs_card_id_.empty()) {
    const std::uint32_t peeks =
        engine_.config().loop_phrase ? engine_.last_loop_peek_count() : summary.memory_peek_count;
    pending_memory_srs_review_ = {linked_srs_card_id_,
                                  core::suggest_memory_srs_rating(run_acc, peeks)};
  }

  if (is_revision_mode_ && id == revision_lesson_id_) {
    core::rate_guided_revision(prog, upd.suggested_rating, today_epoch_day);
    ++completed_revisions_;
  }
  just_mastered_banner_ = upd.just_mastered;
  if (upd.needs_mastery_self_check) {
    pending_mastery_self_check_ = true;
  }
  if (upd.just_mastered) {
    out_just_mastered = true;
  }
}

void LessonView::simulate_completed_run_for_smoke(SmokeCoachSimMode mode,
                                                  core::UserProfile& profile,
                                                  std::int64_t today_epoch_day) {
  active_tab_ = LessonViewTab::Practice;
  engine_.set_loop_phrase(false);
  engine_.set_practice_mode(core::LessonPracticeMode::SteadyPulse);
  (void)engine_.start();

  // Advance past CountIn even at slow 60% tempos (up to ~18s)
  for (int i = 0; i < 60 && engine_.playback_state() == core::LessonPlaybackState::CountIn; ++i) {
    (void)engine_.update(300.0);
  }
  if (engine_.playback_state() != core::LessonPlaybackState::Playing) {
    return;
  }

  const auto& measures = engine_.score().measures;
  const std::size_t partial_bar =
      std::min<std::size_t>(1U, measures.empty() ? 0U : (measures.size() - 1U));
  const std::size_t bad_bar_a =
      std::min<std::size_t>(2U, measures.empty() ? 0U : (measures.size() - 1U));
  const std::size_t bad_bar_b =
      std::min<std::size_t>(3U, measures.empty() ? 0U : (measures.size() - 1U));
  const double ms_per_beat = 60000.0 / std::max(30.0, engine_.effective_bpm());

  const auto& targets = engine_.targets();
  // Gather global pedal down/lift events inside the active bar range from LessonTargets' bars.
  struct GlobalPedal {
    double start_tick{0.0};
    double end_tick{0.0};
    bool pressed{false};
    bool released{false};
  };
  std::vector<GlobalPedal> slice_pedals;
  {
    std::vector<double> bar_start_ticks(measures.size(), -1.0);
    for (const auto& t : targets) {
      if (t.bar_index < measures.size() && bar_start_ticks[t.bar_index] < 0.0) {
        bar_start_ticks[t.bar_index] = static_cast<double>(t.global_tick - t.tick_in_bar);
      }
    }
    for (const auto& ps : engine_.score().pedals) {
      if (ps.start_bar < measures.size() && ps.end_bar < measures.size() &&
          bar_start_ticks[ps.start_bar] >= 0.0 && bar_start_ticks[ps.end_bar] >= 0.0) {
        slice_pedals.push_back(GlobalPedal{
            .start_tick = bar_start_ticks[ps.start_bar] + static_cast<double>(ps.start_tick),
            .end_tick = bar_start_ticks[ps.end_bar] + static_cast<double>(ps.end_tick),
        });
      }
    }
  }

  auto service_pedals = [&](double cur_tick) {
    if (mode == SmokeCoachSimMode::Virtual) {
      return;
    }
    for (auto& gp : slice_pedals) {
      if (!gp.pressed && cur_tick + 1e-3 >= gp.start_tick) {
        gp.pressed = true;
        engine_.on_damper_pedal(true, true);
      }
      if (mode == SmokeCoachSimMode::Clean && !gp.released && cur_tick + 1e-3 >= gp.end_tick) {
        gp.released = true;
        engine_.on_damper_pedal(false, true);
      }
    }
  };

  struct HeldSimNote {
    core::MidiPitch midi{0};
    double release_tick{0.0};
    bool released{false};
  };
  std::vector<HeldSimNote> held_notes;

  auto service_releases = [&](double cur_tick) {
    for (auto& hn : held_notes) {
      if (!hn.released && cur_tick + 1e-3 >= hn.release_tick) {
        hn.released = true;
        engine_.on_note_off(hn.midi);
      }
    }
  };

  auto release_all_held = [&]() {
    for (auto& hn : held_notes) {
      if (!hn.released) {
        hn.released = true;
        engine_.on_note_off(hn.midi);
      }
    }
    held_notes.clear();
  };

  for (std::size_t ti = 0; ti < targets.size(); ++ti) {
    const auto& t = targets[ti];
    const int beat_ticks = std::max(1, engine_.score().meta.time_signature.beat_ticks());
    const double target_ms =
        (static_cast<double>(t.global_tick) / static_cast<double>(beat_ticks)) * ms_per_beat;
    const double cur_ms = (engine_.elapsed_ticks() / static_cast<double>(beat_ticks)) * ms_per_beat;
    double wait_ms = target_ms - cur_ms;
    while (wait_ms > 20.0 && engine_.playback_state() == core::LessonPlaybackState::Playing) {
      const double step = std::min(25.0, wait_ms);
      (void)engine_.update(step);
      service_releases(engine_.elapsed_ticks());
      service_pedals(engine_.elapsed_ticks());
      wait_ms -= step;
    }
    if (engine_.playback_state() != core::LessonPlaybackState::Playing) {
      break;
    }
    release_all_held();
    service_pedals(engine_.elapsed_ticks());

    const bool from_hw = (mode != SmokeCoachSimMode::Virtual);
    auto build_vels = [&](const std::vector<core::MidiPitch>& notes) {
      std::vector<std::uint8_t> vels;
      vels.reserve(notes.size());
      for (const core::MidiPitch p : notes) {
        if (mode == SmokeCoachSimMode::Virtual) {
          vels.push_back(96U);
          continue;
        }
        const bool is_mel =
            !t.treble_midi.empty() &&
            ((!t.bass_midi.empty() && std::ranges::find(t.treble_midi, p) != t.treble_midi.end()) ||
             (t.treble_midi.size() >= 2U && p == t.treble_midi.back()));
        if (mode == SmokeCoachSimMode::Clean) {
          vels.push_back(is_mel ? 94U : 60U);
        } else {
          vels.push_back(is_mel ? 62U : 92U);
        }
      }
      return vels;
    };

    const std::vector<core::MidiPitch>* to_play = &t.expected_midi;
    std::vector<core::MidiPitch> sub_buf;
    if (mode == SmokeCoachSimMode::Imperfect) {
      if (t.bar_index == partial_bar && t.expected_midi.size() >= 2U) {
        sub_buf.assign(t.expected_midi.begin(), t.expected_midi.end() - 1);
        to_play = &sub_buf;
      } else if (t.bar_index == bad_bar_a || t.bar_index == bad_bar_b) {
        to_play = nullptr;
      }
    }

    if (to_play != nullptr) {
      const auto vels = build_vels(*to_play);
      (void)engine_.submit_played_notes(*to_play, vels, from_hw);

      const double hold_frac = (mode == SmokeCoachSimMode::Imperfect) ? 0.25 : 0.90;
      const double next_gap =
          (ti + 1U < targets.size())
              ? std::max(120.0, static_cast<double>(targets[ti + 1U].global_tick - t.global_tick))
              : 480.0;
      for (const core::MidiPitch pm : *to_play) {
        double dur = next_gap;
        for (const auto& [sm, sdur] : t.sustained_durations) {
          if (sm == pm) {
            dur = static_cast<double>(sdur);
            break;
          }
        }
        held_notes.push_back(HeldSimNote{
            .midi = pm,
            .release_tick = engine_.elapsed_ticks() + dur * hold_frac,
            .released = false,
        });
      }
    }
  }

  for (int i = 0; i < 400 && engine_.playback_state() == core::LessonPlaybackState::Playing; ++i) {
    const auto tk = engine_.update(25.0);
    service_releases(engine_.elapsed_ticks());
    service_pedals(engine_.elapsed_ticks());
    if (tk.phrase_completed) {
      bool dummy_chime = false;
      bool dummy_m = false;
      finalize_completed_run(profile, today_epoch_day, dummy_chime, dummy_m);
      break;
    }
  }
  if (mode != SmokeCoachSimMode::Virtual) {
    engine_.on_damper_pedal(false, true);
  }
}

bool LessonView::on_played_chord(const midi::PlayedChord& chord, core::UserProfile& profile,
                                 std::int64_t today_epoch_day, bool& out_chime,
                                 bool& out_just_mastered) {
  if (active_tab_ != LessonViewTab::Practice ||
      engine_.playback_state() == core::LessonPlaybackState::DemoPlaying || chord.notes.empty()) {
    return false;
  }
  midi_idle_sec_ = 0.0f;
  wait_stall_sec_ = 0.0f;
  if (show_post_run_coach_) {
    show_post_run_coach_ = false;
    coach_focus_bar_.reset();
    just_mastered_banner_ = false;
    engine_.stop();
    if (engine_.config().practice_mode == core::LessonPracticeMode::SteadyPulse ||
        engine_.config().practice_mode == core::LessonPracticeMode::RubatoFollow) {
      (void)engine_.start();
    }
  }
  const auto res = engine_.submit_played_notes(chord.notes, chord.velocities, chord.from_hardware);
  if (res.phrase_completed) {
    finalize_completed_run(profile, today_epoch_day, out_chime, out_just_mastered);
  }
  return res.matched;
}

void LessonView::update(double dt_ms, double now_ms, core::UserProfile& profile,
                        std::int64_t today_epoch_day, bool& out_click, bool& out_accent,
                        bool& out_chime, bool& out_just_mastered,
                        std::vector<midi::ScheduledMidiNote>& out_streamed_playback,
                        double* out_tempo_ramp_delta) {
  midi_idle_sec_ = std::min(10.0f, midi_idle_sec_ + static_cast<float>(dt_ms / 1000.0));
  if (active_tab_ == LessonViewTab::Practice && !show_post_run_coach_ &&
      engine_.config().practice_mode == core::LessonPracticeMode::WaitForNote &&
      engine_.active_target_index() < engine_.targets().size()) {
    if (engine_.active_target_index() != last_stall_target_idx_) {
      last_stall_target_idx_ = engine_.active_target_index();
      wait_stall_sec_ = 0.0f;
    } else {
      wait_stall_sec_ = std::min(10.0f, wait_stall_sec_ + static_cast<float>(dt_ms / 1000.0));
    }
  } else {
    wait_stall_sec_ = 0.0f;
  }
  const auto tick = engine_.update(dt_ms);
  if (metronome_enabled_ && tick.metronome_click) {
    out_click = true;
    out_accent = tick.metronome_accent;
  }
  if (out_tempo_ramp_delta != nullptr) {
    *out_tempo_ramp_delta = tick.tempo_ramped_delta;
  }
  append_playback_notes(now_ms, tick.playback_notes, out_streamed_playback);
  if (tick.phrase_completed) {
    finalize_completed_run(profile, today_epoch_day, out_chime, out_just_mastered);
  }
}

void LessonView::toggle_play_pause(bool& out_click, bool& out_accent, bool* out_stopped) {
  if (active_tab_ == LessonViewTab::Learn) {
    return;
  }
  const auto mode = engine_.config().practice_mode;
  const auto st = engine_.playback_state();
  if (mode == core::LessonPracticeMode::WaitForNote ||
      mode == core::LessonPracticeMode::ChordSkeleton) {
    // Preserve Wait / Chord Map mode — never silently hijack into Steady!
    if (st == core::LessonPlaybackState::DemoPlaying) {
      engine_.stop_demo();
      if (out_stopped != nullptr) {
        *out_stopped = true;
      }
    } else if (st == core::LessonPlaybackState::Paused) {
      engine_.resume();
    } else {
      engine_.pause();
      if (out_stopped != nullptr) {
        *out_stopped = true;
      }
    }
    return;
  }
  if (st == core::LessonPlaybackState::Stopped || st == core::LessonPlaybackState::Completed ||
      st == core::LessonPlaybackState::DemoPlaying) {
    show_post_run_coach_ = false;
    coach_focus_bar_.reset();
    const auto tick = engine_.start();
    if (metronome_enabled_ && tick.metronome_click) {
      out_click = true;
      out_accent = tick.metronome_accent;
    }
    if (st == core::LessonPlaybackState::DemoPlaying && out_stopped != nullptr) {
      *out_stopped = true;
    }
  } else if (st == core::LessonPlaybackState::Paused) {
    engine_.resume();
  } else {
    engine_.pause();
    if (out_stopped != nullptr) {
      *out_stopped = true;
    }
  }
}

void LessonView::toggle_demo(double now_ms,
                             std::vector<midi::ScheduledMidiNote>& out_streamed_playback,
                             bool& out_stopped) {
  out_stopped = false;
  if (engine_.playback_state() == core::LessonPlaybackState::DemoPlaying) {
    engine_.stop_demo();
    out_stopped = true;
    return;
  }
  active_tab_ = LessonViewTab::Practice;
  active_harmony_explanation_.reset();
  show_post_run_coach_ = false;
  coach_focus_bar_.reset();
  const auto tick = engine_.start_demo();
  append_playback_notes(now_ms, tick.playback_notes, out_streamed_playback);
}

void LessonView::start_demo_for_smoke(double now_ms,
                                      std::vector<midi::ScheduledMidiNote>& out_streamed_playback,
                                      double advance_ms) {
  active_tab_ = LessonViewTab::Practice;
  active_harmony_explanation_.reset();
  const auto start_tick = engine_.start_demo();
  append_playback_notes(now_ms, start_tick.playback_notes, out_streamed_playback);
  if (advance_ms > 0.0) {
    const auto adv = engine_.update(advance_ms);
    append_playback_notes(now_ms + advance_ms, adv.playback_notes, out_streamed_playback);
  }
}

void LessonView::reset_phrase() noexcept {
  show_post_run_coach_ = false;
  coach_focus_bar_.reset();
  last_loop_accuracy_.reset();
  wait_stall_sec_ = 0.0f;
  engine_.stop();
}

std::string LessonView::step_phrase(int delta) {
  show_post_run_coach_ = false;
  coach_focus_bar_.reset();
  last_loop_accuracy_.reset();
  const auto& phrases = engine_.phrases();
  const auto next_idx =
      core::step_phrase_index(engine_.config().phrase_index, phrases.size(), delta);
  engine_.set_phrase_index(next_idx);
  return next_idx.has_value() ? phrases[*next_idx].label : std::string("Full piece");
}

core::LessonHandMode LessonView::cycle_hand() {
  show_post_run_coach_ = false;
  coach_focus_bar_.reset();
  last_loop_accuracy_.reset();
  const auto next = core::cycle_lesson_hand(engine_.config().hand_mode);
  engine_.set_hand_mode(next);
  return next;
}

bool LessonView::toggle_loop() {
  show_post_run_coach_ = false;
  const bool next = !engine_.config().loop_phrase;
  engine_.set_loop_phrase(next);
  if (!next) {
    last_loop_accuracy_.reset();
  }
  return next;
}

bool LessonView::toggle_accomp() {
  const bool next = !engine_.config().play_other_hand_accomp;
  engine_.set_play_other_hand_accomp(next);
  return next;
}

void LessonView::set_loop_marker(bool is_start) {
  const std::size_t n_bars = engine_.score().measures.size();
  if (n_bars == 0U) {
    return;
  }
  const std::size_t cur_bar =
      std::min(n_bars - 1U, engine_.slice_start_bar() + engine_.current_bar_in_slice());
  auto range = engine_.config().custom_bar_range.value_or(
      std::pair{engine_.slice_start_bar(), engine_.slice_end_bar()});
  if (is_start) {
    range.first = cur_bar;
    if (range.second < range.first) {
      range.second = range.first;
    }
  } else {
    range.second = cur_bar;
    if (range.first > range.second) {
      range.first = range.second;
    }
  }
  engine_.set_custom_bar_range(range);
  engine_.set_loop_phrase(true);
  show_post_run_coach_ = false;
  coach_focus_bar_.reset();
  last_loop_accuracy_.reset();
}

bool LessonView::accept_coach_primary_action(const core::LessonLibrary& library,
                                             const core::LessonProgress& progress,
                                             LessonViewActions& actions) {
  if (!show_post_run_coach_) {
    return false;
  }
  const auto& score = engine_.score();
  const auto next = core::suggest_next_practice_step(score, progress);
  const auto next_lesson =
      seam_next_lesson_id_.has_value()
          ? seam_next_lesson_id_
          : (just_mastered_banner_ ? library.next_lesson_id(score.meta.id) : std::nullopt);
  const bool clean =
      last_run_summary_ &&
      last_run_summary_->accuracy >=
          (last_run_summary_->practice_mode == core::LessonPracticeMode::ChordSkeleton ? 0.85
                                                                                       : 0.90);
  const auto spot =
      last_run_summary_ && !clean ? core::find_trouble_spot(*last_run_summary_) : std::nullopt;

  actions.stop_all_playback = true;
  if (next_lesson) {
    actions.next_lesson_id = next_lesson;
  } else if (just_mastered_banner_ || clean) {
    engine_.configure(next.target_config);
  } else if (spot) {
    auto cfg = engine_.config();
    cfg.practice_mode = core::LessonPracticeMode::SteadyPulse;
    cfg.custom_bar_range = std::pair{spot->start_bar_index, spot->end_bar_index};
    cfg.tempo_step = core::TempoLadderStep::Slow60;
    cfg.loop_phrase = true;
    cfg.auto_tempo_ramp = true;
    cfg.ramp_step_bpm = 4.0;
    engine_.configure(cfg);
  } else {
    reset_phrase();
  }
  show_post_run_coach_ = false;
  coach_focus_bar_.reset();
  return true;
}

core::LessonPracticeMode LessonView::cycle_mode() {
  show_post_run_coach_ = false;
  coach_focus_bar_.reset();
  last_loop_accuracy_.reset();
  const int next = (static_cast<int>(engine_.config().practice_mode) + 1) % 4;
  const auto m = static_cast<core::LessonPracticeMode>(next);
  engine_.set_practice_mode(m);
  return m;
}

double LessonView::adjust_bpm(double delta) {
  show_post_run_coach_ = false;
  coach_focus_bar_.reset();
  const double next = std::clamp(engine_.effective_bpm() + delta, 36.0, 220.0);
  engine_.set_tempo_step(core::TempoLadderStep::Custom, next);
  return engine_.effective_bpm();
}

void LessonView::build_demo_playback(double now_ms,
                                     std::vector<midi::ScheduledMidiNote>& out) const {
  for (const auto& n : engine_.build_demo_playback()) {
    out.push_back(midi::ScheduledMidiNote{
        .note = n.midi,
        .velocity = n.velocity,
        .start_ms = now_ms + n.start_ms,
        .duration_ms = n.duration_ms,
        .channel = n.channel,
    });
  }
}

VirtualPianoHighlights
LessonView::virtual_piano_highlights(const std::array<bool, 128>& held_notes) const {
  VirtualPianoHighlights hi{};
  hi.held = held_notes;
  if (active_tab_ == LessonViewTab::Learn) {
    return hi;
  }

  if (engine_.playback_state() == core::LessonPlaybackState::DemoPlaying) {
    for (const auto m : engine_.active_demo_midi_notes()) {
      if (m < 128U) {
        hi.target[m] = true;
      }
    }
    return hi;
  }

  if (take_state_.is_replaying_take) {
    for (const auto m : take_state_.replay_active_notes) {
      if (m < 128U) {
        hi.correct[m] = true;
      }
    }
    return hi;
  }

  const auto& targets = engine_.targets();
  const std::size_t idx = engine_.active_target_index();
  if (idx < targets.size()) {
    const auto& tgt = targets[idx];
    const bool hide_target =
        (engine_.config().memory_fade != core::MemoryFadeLevel::FullScore) && !tgt.memory_peeked;
    if (!hide_target) {
      for (const auto m : tgt.expected_midi) {
        if (m < 128U) {
          hi.target[m] = true;
        }
      }
    }
    if (tgt.status == core::LessonTargetStatus::Missed) {
      for (const auto m : tgt.played_midi) {
        if (m < 128U) {
          hi.incorrect[m] = true;
        }
      }
    }
  }
  return hi;
}

void LessonView::open_import_preview(core::MusicXmlImportResult result) {
  import_modal_.open_preview(std::move(result));
}

void LessonView::open_midi_import_preview(core::MusicXmlImportResult result,
                                          std::vector<std::uint8_t> raw_midi,
                                          std::string source_filename) {
  import_modal_.open_midi_preview(std::move(result), std::move(raw_midi),
                                  std::move(source_filename));
}

void LessonView::open_edit_imported_lesson(const core::LessonScore& score) {
  import_modal_.open_edit(score);
}

void LessonView::set_import_error(std::string message) {
  import_modal_.set_error(std::move(message));
  curriculum_modal_.open_my_books();
}

void LessonView::draw_top_strip(const core::LessonLibrary& library,
                                const core::LessonProgress& prog, core::UserProfile& profile,
                                std::int64_t today_epoch_day, LessonViewActions& actions,
                                bool& out_open_settings) {
  const auto& c = colors();
  const auto& meta = engine_.score().meta;
  const float scale = ImGui::GetStyle().FontScaleDpi;
  const bool practice = active_tab_ == LessonViewTab::Practice;

  const auto pos = library.lesson_position(meta.id);
  const auto prev_id = library.previous_lesson_id(meta.id);
  const auto next_id = library.next_lesson_id(meta.id);
  const std::string all_label =
      (pos.total > 0U)
          ? (pos.is_imported ? std::format("My Pieces \xC2\xB7 {}/{}##lv_all", pos.index, pos.total)
                             : std::format("Course \xC2\xB7 {}/{}##lv_all", pos.index, pos.total))
          : std::string("Course##lv_all");

  if (!suppress_back_button_) {
    if (pill_button(all_label.c_str(), ButtonTone::Secondary, IconId::Layers, 28.0f, 0.0f, true)) {
      curriculum_modal_.open_for_lesson(meta.is_imported);
    }
    if (ImGui::IsItemHovered()) {
      ImGui::SetTooltip("Browse Course and My Pieces");
    }

    ImGui::SameLine(0.0f, 4.0f * scale);
    std::string prev_tip = "No previous piece in this track";
    if (prev_id.has_value()) {
      if (const auto* prev_score = library.find_lesson(*prev_id)) {
        prev_tip = std::format("Previous: {} (Alt+Left)", prev_score->meta.title);
      }
    }
    ImGui::BeginDisabled(!prev_id.has_value());
    if (icon_button("##lv_prev", IconId::ChevronLeft, prev_tip.c_str(), false, 28.0f,
                    ButtonTone::Secondary) &&
        prev_id.has_value()) {
      actions.select_lesson_id = *prev_id;
      actions.stop_all_playback = true;
    }
    ImGui::EndDisabled();

    ImGui::SameLine(0.0f, 3.0f * scale);
    std::string next_tip = "Last piece in this track";
    if (next_id.has_value()) {
      if (const auto* next_score = library.find_lesson(*next_id)) {
        next_tip = std::format("Next: {} (Alt+Right)", next_score->meta.title);
      }
    }
    ImGui::BeginDisabled(!next_id.has_value());
    if (icon_button("##lv_next", IconId::ChevronRight, next_tip.c_str(), false, 28.0f,
                    ButtonTone::Secondary) &&
        next_id.has_value()) {
      actions.select_lesson_id = *next_id;
      actions.stop_all_playback = true;
    }
    ImGui::EndDisabled();
  }

  const char* title_str = meta.title.empty() ? "Guided Lessons" : meta.title.c_str();
  const float row_end_x = ImGui::GetWindowPos().x + ImGui::GetWindowContentRegionMax().x;
  const bool show_brief_btn = !meta.is_imported;
  const bool in_brief_hdr = (active_tab_ == LessonViewTab::Learn);
  const float hdr_gap = 6.0f * scale;
  const char* brief_btn_id =
      in_brief_hdr ? "Back to Score##lv_brief_tog" : "Study Brief##lv_brief_tog";
  const float brief_btn_w =
      show_brief_btn ? measure_pill_button(brief_btn_id, ButtonTone::Secondary,
                                           in_brief_hdr ? IconId::Play : IconId::Eye, 0.0f, true)
                     : 0.0f;
  const float guided_btn_w = measure_pill_button(
      "Simple View##lv_guided_tog", ButtonTone::SoftAccent, IconId::Sparkles, 0.0f, true);
  const bool show_done_btn = !suppress_back_button_;
  const float done_btn_w = show_done_btn
                               ? measure_pill_button("Done##lv_end_session", ButtonTone::Secondary,
                                                     IconId::Check, 0.0f, true)
                               : 0.0f;
  const float settings_btn_w = measure_icon_button(28.0f);
  float right_controls_w = 0.0f;
  if (show_brief_btn) {
    right_controls_w += brief_btn_w;
    if (practice) {
      right_controls_w += hdr_gap;
    }
  }
  if (practice) {
    right_controls_w +=
        guided_btn_w + (show_done_btn ? (hdr_gap + done_btn_w) : 0.0f) + hdr_gap + settings_btn_w;
  }

  // Measure optional phrase breadcrumb accurately before computing title budget.
  const std::string crumb = practice ? passage_label() : std::string{};
  const bool has_phrases = practice && !engine_.phrases().empty();
  float crumb_w = 0.0f;
  if (practice) {
    ScopedFont sf(TypeStyle::Subheadline);
    crumb_w = ImGui::CalcTextSize(crumb.c_str()).x;
    if (has_phrases) {
      crumb_w += 2.0f * measure_icon_button(24.0f) + 4.0f * scale;
    }
  }
  const float rev_pill_w =
      is_revision_mode_ ? (measure_status_pill("Revision") + 6.0f * scale) : 0.0f;

  if (!suppress_back_button_) {
    ImGui::SameLine(0.0f, 10.0f * scale);
  }
  const float title_start_x = ImGui::GetCursorScreenPos().x;
  const float avail_for_mid =
      row_end_x - title_start_x - right_controls_w - 16.0f * scale - rev_pill_w;
  const bool show_inline_crumb =
      practice && (avail_for_mid - crumb_w - 10.0f * scale >= 140.0f * scale);
  const float reserved_crumb = show_inline_crumb ? (crumb_w + 10.0f * scale) : 0.0f;
  {
    ScopedFont tf(TypeStyle::Headline);
    ImGui::AlignTextToFramePadding();
    const float max_title_w = std::max(80.0f * scale, avail_for_mid - reserved_crumb);
    std::string disp_title = title_str;
    if (ImGui::CalcTextSize(disp_title.c_str()).x > max_title_w && disp_title.size() > 14U) {
      while (disp_title.size() > 10U &&
             ImGui::CalcTextSize((disp_title + "\xE2\x80\xA6").c_str()).x > max_title_w) {
        disp_title.pop_back();
      }
      disp_title += "\xE2\x80\xA6";
    }
    ImGui::TextUnformatted(disp_title.c_str());
    if (disp_title != title_str && ImGui::IsItemHovered()) {
      ImGui::SetTooltip("%s", title_str);
    }
  }

  if (show_inline_crumb) {
    ImGui::SameLine(0.0f, 10.0f * scale);
    if (has_phrases) {
      if (icon_button("##lv_ph_prev", IconId::ChevronLeft, "Previous Phrase (Left / C7)", false,
                      24.0f, ButtonTone::Ghost)) {
        (void)step_phrase(-1);
        actions.stop_all_playback = true;
      }
      ImGui::SameLine(0.0f, 2.0f * scale);
    }
    {
      ScopedFont sf(TypeStyle::Subheadline);
      ImGui::AlignTextToFramePadding();
      ImGui::TextColored(c.text_secondary, "%s", crumb.c_str());
    }
    if (has_phrases) {
      ImGui::SameLine(0.0f, 2.0f * scale);
      if (icon_button("##lv_ph_next", IconId::ChevronRight, "Next Phrase (Right / D7)", false,
                      24.0f, ButtonTone::Ghost)) {
        (void)step_phrase(+1);
        actions.stop_all_playback = true;
      }
    }
  }

  if (is_revision_mode_) {
    (void)same_line_or_wrap(measure_status_pill("Revision"), 6.0f);
    status_pill("Revision", StatusTone::Warning);
  }
  (void)prog;
  (void)today_epoch_day;

  const bool right_inline = place_right_aligned_or_wrap(right_controls_w, 8.0f);
  if (show_brief_btn) {
    const bool in_brief = (active_tab_ == LessonViewTab::Learn);
    if (pill_button(brief_btn_id, ButtonTone::Secondary, in_brief ? IconId::Play : IconId::Eye,
                    28.0f, 0.0f, true)) {
      if (in_brief) {
        start_practicing(profile, actions);
      } else {
        set_active_tab(LessonViewTab::Learn);
        actions.stop_all_playback = true;
      }
    }
  }
  if (practice) {
    if (show_brief_btn) {
      if (right_inline) {
        ImGui::SameLine(0.0f, hdr_gap);
      } else {
        (void)same_line_or_wrap(guided_btn_w, 6.0f);
      }
    }
    if (pill_button("Simple View##lv_guided_tog", ButtonTone::SoftAccent, IconId::Sparkles, 28.0f,
                    0.0f, true)) {
      studio_tools_open_ = false;
      if (meta.is_imported) {
        profile.preferences.my_pieces_studio_tools = false;
        actions.profile_dirty = true;
      }
    }
    if (show_done_btn) {
      if (right_inline) {
        ImGui::SameLine(0.0f, hdr_gap);
      } else {
        (void)same_line_or_wrap(done_btn_w, 6.0f);
      }
      if (pill_button("Done##lv_end_session", ButtonTone::Secondary, IconId::Check, 28.0f, 0.0f,
                      true)) {
        actions.request_end_session = true;
      }
      if (ImGui::IsItemHovered()) {
        ImGui::SetTooltip("Finish session, review musical gains & save tomorrow's first bar");
      }
    }
    if (right_inline) {
      ImGui::SameLine(0.0f, hdr_gap);
    } else {
      (void)same_line_or_wrap(settings_btn_w, 6.0f);
    }
    if (icon_button("##lv_settings", IconId::DotsHorizontal,
                    "Advanced Settings (Speed Lab, Memory Fade, Display)", false, 28.0f,
                    ButtonTone::Secondary)) {
      out_open_settings = true;
    }
    const ImVec2 gear_max = ImGui::GetItemRectMax();
    settings_anchor_x_ = gear_max.x;
    settings_anchor_y_ = gear_max.y + 6.0f * scale;
    has_settings_anchor_ = true;
  }
}

std::string LessonView::guided_instruction_text() const {
  using Hand = core::LessonHandMode;
  using Mode = core::LessonPracticeMode;
  const auto& cfg = engine_.config();
  const char* hand_lbl = cfg.hand_mode == Hand::RightHand  ? "Right Hand"
                         : cfg.hand_mode == Hand::LeftHand ? "Left Hand"
                                                           : "Both Hands";
  switch (cfg.practice_mode) {
  case Mode::WaitForNote:
    return std::format("{} \xC2\xB7 Take your time\xE2\x80\x94I'll wait for each note", hand_lbl);
  case Mode::SteadyPulse:
    return std::format("{} \xC2\xB7 Play smoothly with the steady beat", hand_lbl);
  case Mode::RubatoFollow:
    return std::format("{} \xC2\xB7 Play expressively\xE2\x80\x94Selfano follows your pulse",
                       hand_lbl);
  case Mode::ChordSkeleton:
    return "Chord Map \xC2\xB7 Play each chord block to hear the harmony";
  }
  return std::format("{} \xC2\xB7 Take your time\xE2\x80\x94I'll wait for each note", hand_lbl);
}

void LessonView::draw_guided_header(core::UserProfile& profile, LessonViewActions& actions) {
  const auto& c = colors();
  const auto& meta = engine_.score().meta;
  const float scale = ImGui::GetStyle().FontScaleDpi;
  const float row_end_x = ImGui::GetWindowPos().x + ImGui::GetWindowContentRegionMax().x;
  const bool in_brief = (active_tab_ == LessonViewTab::Learn);

  if (!suppress_back_button_) {
    const std::string origin =
        !breadcrumb_origin_.empty() ? breadcrumb_origin_ : (meta.is_imported ? "Studio" : "Course");
    const std::string back_lbl = std::format("{}##lv_guided_back", origin);
    if (pill_button(back_lbl.c_str(), ButtonTone::Ghost, IconId::ChevronLeft, 28.0f, 0.0f, true,
                    "A0")) {
      actions.request_back_navigation = true;
      actions.stop_all_playback = true;
    }
    ImGui::SameLine(0.0f, 6.0f * scale);
  }

  const float tools_w = measure_pill_button("Practice Controls##lv_open_tools",
                                            ButtonTone::Secondary, IconId::Sliders, 0.0f, true);
  const bool show_guided_brief = !meta.is_imported;
  const char* guided_brief_lbl =
      in_brief ? "Back to Score##lv_guided_score" : "Study Brief##lv_guided_brief";
  const float brief_btn_w =
      show_guided_brief ? measure_pill_button(guided_brief_lbl, ButtonTone::Secondary,
                                              in_brief ? IconId::Play : IconId::Eye, 0.0f, true)
                        : 0.0f;
  const bool show_guided_done = !suppress_back_button_ && !in_brief;
  const float done_w = show_guided_done
                           ? measure_pill_button("Done##lv_guided_done", ButtonTone::Secondary,
                                                 IconId::Check, 0.0f, true)
                           : 0.0f;
  const float right_w = tools_w + (brief_btn_w > 0.0f ? (brief_btn_w + 6.0f * scale) : 0.0f) +
                        (done_w > 0.0f ? (done_w + 6.0f * scale) : 0.0f);
  const std::string title_str = meta.title.empty() ? "Practice" : meta.title;
  const std::string passage = in_brief ? std::string("Study Brief") : passage_label();
  const std::string prefix{};
  const std::string suffix = std::format("  \xC2\xB7  {}", passage);

  {
    ScopedFont hf(TypeStyle::Headline);
    ImGui::AlignTextToFramePadding();
    const float max_crumb_w = std::max(100.0f * scale, row_end_x - ImGui::GetCursorScreenPos().x -
                                                           right_w - 16.0f * scale);
    std::string disp_title = title_str;
    std::string disp = prefix + disp_title + suffix;
    if (ImGui::CalcTextSize(disp.c_str()).x > max_crumb_w && disp_title.size() > 10U) {
      while (disp_title.size() > 8U) {
        std::string candidate;
        candidate.reserve(prefix.size() + disp_title.size() + 3U + suffix.size());
        candidate.append(prefix);
        candidate.append(disp_title);
        candidate.append("\xE2\x80\xA6");
        candidate.append(suffix);
        if (ImGui::CalcTextSize(candidate.c_str()).x <= max_crumb_w) {
          break;
        }
        disp_title.pop_back();
      }
      disp = prefix + disp_title + "\xE2\x80\xA6" + suffix;
    }
    ImGui::TextColored(c.text_primary, "%s", disp.c_str());
    if (disp_title != title_str && ImGui::IsItemHovered()) {
      ImGui::SetTooltip("%s \xC2\xB7 %s", title_str.c_str(), passage.c_str());
    }
  }

  const bool right_inline = place_right_aligned_or_wrap(right_w, 10.0f);
  if (show_guided_brief) {
    if (pill_button(guided_brief_lbl, ButtonTone::Secondary, in_brief ? IconId::Play : IconId::Eye,
                    28.0f, 0.0f, true)) {
      if (in_brief) {
        start_practicing(profile, actions);
      } else {
        set_active_tab(LessonViewTab::Learn);
        actions.stop_all_playback = true;
      }
    }
    if (right_inline) {
      ImGui::SameLine(0.0f, 6.0f * scale);
    } else {
      (void)same_line_or_wrap(tools_w, 6.0f);
    }
  }
  if (pill_button("Practice Controls##lv_open_tools", ButtonTone::Secondary, IconId::Sliders, 28.0f,
                  0.0f, true)) {
    studio_tools_open_ = true;
    if (meta.is_imported) {
      profile.preferences.my_pieces_studio_tools = true;
      actions.profile_dirty = true;
    }
  }
  if (show_guided_done) {
    if (right_inline) {
      ImGui::SameLine(0.0f, 6.0f * scale);
    } else {
      (void)same_line_or_wrap(done_w, 6.0f);
    }
    if (pill_button("Done##lv_guided_done", ButtonTone::Secondary, IconId::Check, 28.0f, 0.0f,
                    true)) {
      actions.request_end_session = true;
    }
    if (ImGui::IsItemHovered()) {
      ImGui::SetTooltip("Finish session, review musical gains & save tomorrow's first bar");
    }
  }
  if (ImGui::IsItemHovered()) {
    ImGui::SetTooltip("Expand full controls (Hands, Modes, Loop, Speed Lab, Bar Heatmap)");
  }
}

bool LessonView::should_show_guided_record_button() const noexcept {
  if (take_state_.is_recording || take_state_.mini_performance_context ||
      pending_mastery_self_check_) {
    return true;
  }
  const auto& cfg = engine_.config();
  if (cfg.hand_mode != core::LessonHandMode::HandsTogether) {
    return false;
  }
  return cfg.practice_mode == core::LessonPracticeMode::SteadyPulse ||
         cfg.practice_mode == core::LessonPracticeMode::RubatoFollow ||
         cfg.tempo_step == core::TempoLadderStep::Target100;
}

void LessonView::draw_listen_back_bar(LessonViewActions& actions) {
  if (!take_state_.has_active_take && !take_state_.is_replaying_take) {
    return;
  }
  const auto& c = colors();
  const float scale = ImGui::GetStyle().FontScaleDpi;

  auto fmt_mmss = [](double ms) {
    const int sec = std::max(0, static_cast<int>(ms / 1000.0));
    return std::format("{}:{:02d}", sec / 60, sec % 60);
  };

  begin_card("##listen_back_bar", {}, 10.0f, 12.0f, true);
  const float lb_y = ImGui::GetCursorPosY();
  const float pill_h = status_pill_height();
  status_pill(take_state_.is_replaying_take ? "Playing Take" : "Recorded Take",
              take_state_.is_replaying_take ? StatusTone::Success : StatusTone::Accent,
              IconId::None, true);
  ImGui::SameLine(0.0f, 8.0f * scale);
  {
    ScopedFont sf(TypeStyle::Subheadline);
    ImGui::SetCursorPosY(lb_y + std::max(0.0f, (pill_h - ImGui::GetTextLineHeight()) * 0.5f));
    if (take_state_.is_replaying_take) {
      ImGui::TextColored(c.text_secondary, "%s / %s",
                         fmt_mmss(take_state_.replay_elapsed_ms).c_str(),
                         fmt_mmss(take_state_.replay_duration_ms).c_str());
    } else {
      ImGui::TextColored(c.text_secondary, "%s \xC2\xB7 Listen back with fresh ears",
                         fmt_mmss(take_state_.replay_duration_ms).c_str());
    }
  }

  ImGui::Dummy(ImVec2(0.0f, 4.0f * scale));
  const ButtonTone play_tone =
      pending_mastery_self_check_ ? ButtonTone::SoftAccent : ButtonTone::Primary;
  if (take_state_.is_replaying_take) {
    if (pill_button("Stop Take##lb_stop", play_tone, IconId::Stop, 28.0f, 0.0f, true)) {
      actions.stop_recorded_take = true;
    }
  } else {
    if (pill_button("Play My Take##lb_play", play_tone, IconId::Play, 28.0f, 0.0f, true)) {
      actions.play_recorded_take = true;
    }
  }
  (void)same_line_or_wrap(measure_pill_button("Compare with Demo##lb_demo", ButtonTone::SoftAccent,
                                              IconId::Headphones, 0.0f, true),
                          6.0f);
  if (pill_button("Compare with Demo##lb_demo", ButtonTone::SoftAccent, IconId::Headphones, 28.0f,
                  0.0f, true)) {
    actions.compare_with_demo = true;
  }
  (void)same_line_or_wrap(measure_pill_button("Record Again##lb_again", ButtonTone::Secondary,
                                              IconId::Record, 0.0f, true),
                          6.0f);
  if (pill_button("Record Again##lb_again", ButtonTone::Secondary, IconId::Record, 28.0f, 0.0f,
                  true)) {
    actions.record_again = true;
  }
  if (take_state_.active_take_saved) {
    (void)same_line_or_wrap(measure_status_pill("Saved", IconId::Check, true), 6.0f);
    status_pill("Saved", StatusTone::Success, IconId::Check, true);
  } else {
    (void)same_line_or_wrap(
        measure_pill_button("Keep##lb_keep", ButtonTone::Secondary, IconId::Check, 0.0f, true),
        6.0f);
    if (pill_button("Keep##lb_keep", ButtonTone::Secondary, IconId::Check, 28.0f, 0.0f, true)) {
      actions.keep_recorded_take = true;
    }
  }
  (void)same_line_or_wrap(
      measure_pill_button("Dismiss##lb_disc", ButtonTone::Ghost, IconId::None, 0.0f, true), 6.0f);
  if (pill_button("Dismiss##lb_disc", ButtonTone::Ghost, IconId::None, 28.0f, 0.0f, true)) {
    actions.discard_recorded_take = true;
  }
  end_card();
}

void LessonView::draw_mastery_self_check(core::UserProfile& profile, std::int64_t today_epoch_day,
                                         LessonViewActions& actions) {
  if (!pending_mastery_self_check_) {
    return;
  }
  const auto& c = colors();
  const float scale = ImGui::GetStyle().FontScaleDpi;

  begin_card("##mastery_self_check", {}, 14.0f, 14.0f, true);
  status_pill("Mastery Self-Check", StatusTone::Success, IconId::Sparkles, true);
  ImGui::Dummy(ImVec2(0.0f, 4.0f * scale));
  {
    ScopedFont hf(TypeStyle::Headline);
    ImGui::TextWrapped(
        "Play it through once & listen back \xE2\x80\x94 did it feel relaxed and musical?");
  }
  {
    ScopedFont sf(TypeStyle::Caption);
    text_wrapped_colored(c.text_secondary,
                         "Your ears are the final judge. Confirm mastery to add this piece to "
                         "your Concert List, or keep polishing.");
  }
  ImGui::Dummy(ImVec2(0.0f, 8.0f * scale));

  if (pill_button("Yes, Mastered!##msc_yes", ButtonTone::Primary, IconId::Check, 32.0f, 0.0f, true,
                  "C8")) {
    resolve_mastery_self_check(true, profile, today_epoch_day, actions);
  }
  const char* rec_btn_lbl =
      take_state_.is_recording ? "Stop Recording##msc_rec" : "Record & Listen Back##msc_rec";
  const ButtonTone rec_tone =
      take_state_.is_recording ? ButtonTone::Destructive : ButtonTone::SoftAccent;
  const IconId rec_icon = take_state_.is_recording ? IconId::Stop : IconId::Record;
  (void)same_line_or_wrap(measure_pill_button(rec_btn_lbl, rec_tone, rec_icon, 0.0f, true), 8.0f);
  if (pill_button(rec_btn_lbl, rec_tone, rec_icon, 32.0f, 0.0f, true)) {
    actions.toggle_record_take = true;
  }
  (void)same_line_or_wrap(measure_pill_button("Practice a bit more##msc_no", ButtonTone::Secondary,
                                              IconId::Refresh, 0.0f, true, "G7"),
                          8.0f);
  if (pill_button("Practice a bit more##msc_no", ButtonTone::Secondary, IconId::Refresh, 32.0f,
                  0.0f, true, "G7")) {
    resolve_mastery_self_check(false, profile, today_epoch_day, actions);
  }
  end_card();
}

void LessonView::resolve_mastery_self_check(bool mastered, core::UserProfile& profile,
                                            std::int64_t today_epoch_day,
                                            LessonViewActions& actions) {
  const auto& id = engine_.score().meta.id;
  if (mastered) {
    if (!id.empty()) {
      auto& prog = profile.lesson_progress[id];
      prog.status = core::LessonMasteryStatus::Mastered;
      prog.mastery_self_check_confirmed = true;
      if (prog.review_due_epoch_day == 0) {
        core::rate_guided_revision(prog, core::SrsRating::Good, today_epoch_day);
      }
    }
    pending_mastery_self_check_ = false;
    just_mastered_banner_ = true;
    actions.confirm_mastery_self_check = true;
    actions.profile_dirty = true;
  } else {
    if (!id.empty()) {
      auto& prog = profile.lesson_progress[id];
      prog.status = core::LessonMasteryStatus::Learning;
      prog.mastery_self_check_confirmed = false;
    }
    pending_mastery_self_check_ = false;
    just_mastered_banner_ = false;
    show_post_run_coach_ = false;
    reset_phrase();
    actions.decline_mastery_self_check = true;
    actions.profile_dirty = true;
  }
}

void LessonView::draw_guided_prompt(LessonViewActions& actions) {
  using State = core::LessonPlaybackState;
  using Mode = core::LessonPracticeMode;
  const auto& c = colors();
  const auto& cfg = engine_.config();
  const auto state = engine_.playback_state();
  const bool timed =
      (cfg.practice_mode == Mode::SteadyPulse || cfg.practice_mode == Mode::RubatoFollow);
  const bool demo = (state == State::DemoPlaying);
  const bool running = (state == State::CountIn || state == State::Playing);
  const bool show_rec = should_show_guided_record_button();
  const float scale = ImGui::GetStyle().FontScaleDpi;

  begin_card("##guided_prompt_card", {}, 10.0f, 12.0f, true);
  const float row_right = ImGui::GetWindowPos().x + ImGui::GetWindowContentRegionMax().x;

  const char* play_lbl =
      running ? "Pause##gd_play" : (state == State::Paused ? "Resume##gd_play" : "Play##gd_play");
  const int rec_sec = std::max(0, static_cast<int>(take_state_.recording_elapsed_ms / 1000.0));
  const std::string rec_lbl =
      take_state_.is_recording ? std::format("Stop ({}:{:02d})##gd_rec", rec_sec / 60, rec_sec % 60)
                               : std::string("Record##gd_rec");
  const char* listen_lbl = demo ? "Stop##gd_listen" : "Listen##gd_listen";
  const std::string tempo_lbl = std::format("{:.0f} BPM##gd_tempo", engine_.effective_bpm());

  const float btn_gap = 6.0f * scale;
  const float play_w =
      (timed && !demo)
          ? measure_pill_button(play_lbl, ButtonTone::Primary,
                                running ? IconId::Pause : IconId::Play, 0.0f, true, "F7")
          : 0.0f;
  const float rec_w =
      show_rec ? measure_pill_button(
                     rec_lbl.c_str(),
                     take_state_.is_recording ? ButtonTone::Destructive : ButtonTone::Secondary,
                     take_state_.is_recording ? IconId::Stop : IconId::Record, 0.0f, true)
               : 0.0f;
  const float listen_w =
      measure_pill_button(listen_lbl, demo ? ButtonTone::Primary : ButtonTone::SoftAccent,
                          demo ? IconId::Stop : IconId::Headphones, 0.0f, true, "E7");
  const float restart_w = measure_pill_button("Restart##gd_restart", ButtonTone::Secondary,
                                              IconId::Refresh, 0.0f, true, "G7");
  const float tempo_w = measure_pill_button(tempo_lbl.c_str(), ButtonTone::Secondary,
                                            IconId::ChevronDown, 0.0f, true);
  const float controls_w = (play_w > 0.0f ? play_w + btn_gap : 0.0f) +
                           (rec_w > 0.0f ? rec_w + btn_gap : 0.0f) + listen_w + btn_gap +
                           restart_w + btn_gap + tempo_w;

  const std::string instruction = guided_instruction_text();
  bool inline_controls = false;
  {
    ScopedFont hf(TypeStyle::Headline);
    ImGui::AlignTextToFramePadding();
    if (ImGui::GetCursorScreenPos().x + ImGui::CalcTextSize(instruction.c_str()).x + 16.0f * scale +
            controls_w <=
        row_right) {
      ImGui::TextColored(c.text_primary, "%s", instruction.c_str());
      const float gap = std::max(10.0f * scale, row_right - ImGui::GetItemRectMax().x - controls_w);
      ImGui::SameLine(0.0f, gap);
      inline_controls = true;
    } else {
      ImGui::TextWrapped("%s", instruction.c_str());
      ImGui::Dummy(ImVec2(0.0f, 4.0f * scale));
    }
  }

  bool any_btn_drawn = false;
  auto place_next_btn = [&](float next_w) {
    if (!any_btn_drawn) {
      any_btn_drawn = true;
      return;
    }
    if (inline_controls || ImGui::GetItemRectMax().x + btn_gap + next_w <= row_right) {
      ImGui::SameLine(0.0f, btn_gap);
    }
  };

  if (timed && !demo) {
    place_next_btn(play_w);
    if (pill_button(play_lbl, ButtonTone::Primary, running ? IconId::Pause : IconId::Play, 28.0f,
                    0.0f, true, "F7")) {
      bool stopped = false;
      toggle_play_pause(actions.metronome_click, actions.metronome_accent, &stopped);
      actions.stop_all_playback |= stopped;
    }
  }

  if (show_rec) {
    place_next_btn(rec_w);
    if (pill_button(rec_lbl.c_str(),
                    take_state_.is_recording ? ButtonTone::Destructive : ButtonTone::Secondary,
                    take_state_.is_recording ? IconId::Stop : IconId::Record, 28.0f, 0.0f, true)) {
      actions.toggle_record_take = true;
    }
    if (ImGui::IsItemHovered()) {
      ImGui::SetTooltip("Record your playing & listen back through your piano or synth");
    }
  }

  place_next_btn(listen_w);
  if (pill_button(listen_lbl, demo ? ButtonTone::Primary : ButtonTone::SoftAccent,
                  demo ? IconId::Stop : IconId::Headphones, 28.0f, 0.0f, true, "E7")) {
    actions.trigger_demo_playback = true;
  }
  place_next_btn(restart_w);
  if (pill_button("Restart##gd_restart", ButtonTone::Secondary, IconId::Refresh, 28.0f, 0.0f, true,
                  "G7")) {
    reset_phrase();
    actions.stop_all_playback = true;
  }
  place_next_btn(tempo_w);
  if (pill_button(tempo_lbl.c_str(), ButtonTone::Secondary, IconId::ChevronDown, 28.0f, 0.0f,
                  true)) {
    ImGui::OpenPopup("##guided_tempo_pop");
  }
  if (ImGui::BeginPopup("##guided_tempo_pop")) {
    section_kicker("TEMPO");
    ImGui::Dummy(ImVec2(0.0f, 4.0f * scale));
    for (const auto step : {core::TempoLadderStep::Slow60, core::TempoLadderStep::Medium80,
                            core::TempoLadderStep::Target100}) {
      const double bpm = core::compute_ladder_bpm(engine_.score().meta.target_bpm, step);
      const char* name = step == core::TempoLadderStep::Slow60     ? "Slow (60%)"
                         : step == core::TempoLadderStep::Medium80 ? "Steady (80%)"
                                                                   : "Full Tempo (100%)";
      const std::string item = std::format("{} \xC2\xB7 {:.0f} BPM", name, bpm);
      if (ImGui::Selectable(item.c_str(), cfg.tempo_step == step)) {
        engine_.set_tempo_step(step);
        ImGui::CloseCurrentPopup();
      }
    }
    hairline_separator(6.0f);
    if (pill_button("-5 BPM##gd_t_dec", ButtonTone::Secondary, IconId::None, 26.0f, 74.0f, false,
                    "C#7")) {
      (void)adjust_bpm(-5.0);
    }
    ImGui::SameLine(0.0f, 6.0f * scale);
    if (pill_button("+5 BPM##gd_t_inc", ButtonTone::Secondary, IconId::None, 26.0f, 74.0f, false,
                    "D#7")) {
      (void)adjust_bpm(+5.0);
    }
    ImGui::EndPopup();
  }

  if (state == State::CountIn || demo || state == State::Paused) {
    ImGui::Dummy(ImVec2(0.0f, 4.0f * scale));
    if (state == State::CountIn) {
      const int beats = engine_.count_in_beats_remaining();
      status_pill(std::format("Count-in: {} {}", beats, beats == 1 ? "beat" : "beats"),
                  StatusTone::Accent);
    } else if (demo) {
      status_pill("Listening to demo\xE2\x80\xA6", StatusTone::Accent);
    } else if (state == State::Paused) {
      status_pill("Paused", StatusTone::Warning);
    }
  }

  end_card();
}

void LessonView::draw_practice_settings(const core::LessonProgress& progress,
                                        LessonViewActions& actions) {
  const auto& cfg = engine_.config();
  const auto& measures = engine_.score().measures;
  const auto bar_label = [&](std::size_t i) { return format_bar_number(measures[i].bar_number); };
  const auto previous = cfg;

  const auto& c = colors();
  section_kicker("PASSAGE & TEMPO LADDER");
  vspace(4.0f);
  const auto tempo =
      std::format("{:.0f} BPM{}", engine_.effective_bpm(),
                  cfg.tempo_step == core::TempoLadderStep::Custom ? " \xC2\xB7 Custom" : "");
  ImGui::PushStyleColor(ImGuiCol_FrameBg, c.card_nested_bg);
  ImGui::PushStyleColor(ImGuiCol_Button, c.card_nested_bg);
  ImGui::PushStyleColor(ImGuiCol_ButtonHovered, c.control_hover_bg);
  ImGui::PushStyleColor(ImGuiCol_Border, c.hairline_strong);
  ImGui::PushStyleVar(ImGuiStyleVar_FrameBorderSize, 1.0f);

  {
    ScopedFont sf(TypeStyle::Caption);
    ImGui::TextColored(c.text_secondary, "Tempo Ladder");
  }
  ImGui::SetNextItemWidth(-FLT_MIN);
  if (ImGui::BeginCombo("##set_tempo_ladder", tempo.c_str())) {
    for (auto step : {core::TempoLadderStep::Slow60, core::TempoLadderStep::Medium80,
                      core::TempoLadderStep::Target100}) {
      const auto bpm = core::compute_ladder_bpm(engine_.score().meta.target_bpm, step);
      const auto label = std::format("{}% \xC2\xB7 {:.0f} BPM",
                                     step == core::TempoLadderStep::Slow60     ? 60
                                     : step == core::TempoLadderStep::Medium80 ? 80
                                                                               : 100,
                                     bpm);
      if (ImGui::Selectable(label.c_str(), cfg.tempo_step == step)) {
        engine_.set_tempo_step(step);
      }
    }
    ImGui::EndCombo();
  }

  vspace(4.0f);
  {
    ScopedFont sf(TypeStyle::Caption);
    ImGui::TextColored(c.text_secondary, "Passage");
  }
  ImGui::SetNextItemWidth(-FLT_MIN);
  if (ImGui::BeginCombo("##set_passage", passage_label().c_str())) {
    if (ImGui::Selectable("Full piece", !cfg.phrase_index && !cfg.custom_bar_range)) {
      engine_.set_phrase_index(std::nullopt);
    }
    const auto& phrases = engine_.phrases();
    for (std::size_t i = 0; i < phrases.size(); ++i) {
      const auto label = std::format(
          "{}{}##{}", phrases[i].label,
          core::is_phrase_cleared(engine_.score(), progress, i) ? " (complete)" : "", i);
      if (ImGui::Selectable(label.c_str(), cfg.phrase_index == i)) {
        engine_.set_phrase_index(i);
      }
    }
    if (!measures.empty() && ImGui::Selectable("Custom bars", cfg.custom_bar_range.has_value())) {
      const auto start = engine_.slice_start_bar();
      engine_.set_custom_bar_range(std::pair{start, std::min(start + 1, measures.size() - 1)});
      engine_.set_loop_phrase(true);
    }
    ImGui::EndCombo();
  }
  ImGui::PopStyleVar();
  ImGui::PopStyleColor(4);
  if (cfg.custom_bar_range) {
    for (bool first : {true, false}) {
      const auto [start, end] = *cfg.custom_bar_range;
      if (ImGui::BeginCombo(first ? "First bar" : "Last bar",
                            bar_label(first ? start : end).c_str())) {
        for (std::size_t i = first ? 0 : start; i <= (first ? end : measures.size() - 1); ++i) {
          ImGui::PushID(static_cast<int>(i));
          if (ImGui::Selectable(bar_label(i).c_str(), i == (first ? start : end))) {
            engine_.set_custom_bar_range(first ? std::pair{i, end} : std::pair{start, i});
          }
          ImGui::PopID();
        }
        ImGui::EndCombo();
      }
    }
  }
  if (cfg.practice_mode == core::LessonPracticeMode::SteadyPulse && cfg.loop_phrase) {
    bool auto_ramp = cfg.auto_tempo_ramp;
    const std::string ramp_lbl = std::format("Auto-ramp (+{:.0f} BPM)", cfg.ramp_step_bpm);
    if (settings_toggle_row(ramp_lbl.c_str(), "##auto_ramp", &auto_ramp)) {
      engine_.set_auto_tempo_ramp(auto_ramp);
    }
    if (auto_ramp) {
      if (pill_button("-2 BPM##lv_ramp_dec", ButtonTone::Secondary, IconId::None, 24.0f)) {
        engine_.set_ramp_step_bpm(cfg.ramp_step_bpm - 2.0);
      }
      ImGui::SameLine(0.0f, 6.0f * ImGui::GetStyle().FontScaleDpi);
      {
        ScopedFont sf(TypeStyle::Caption);
        ImGui::AlignTextToFramePadding();
        ImGui::TextColored(colors().text_secondary, "Step: +%.0f BPM / 2 clean",
                           engine_.config().ramp_step_bpm);
      }
      ImGui::SameLine(0.0f, 6.0f * ImGui::GetStyle().FontScaleDpi);
      if (pill_button("+2 BPM##lv_ramp_inc", ButtonTone::Secondary, IconId::None, 24.0f)) {
        engine_.set_ramp_step_bpm(cfg.ramp_step_bpm + 2.0);
      }
    }
  }
  if (cfg.practice_mode != core::LessonPracticeMode::ChordSkeleton) {
    const float scale = ImGui::GetStyle().FontScaleDpi;
    const float seg_unscaled_w = std::max(120.0f, ImGui::GetContentRegionAvail().x / scale);
    vspace(6.0f);
    section_kicker("SPEED LAB");
    static constexpr std::array<std::string_view, 5> kSpeedLabLabels{
        "Straight", "Long\xE2\x80\x93Short", "Short\xE2\x80\x93Long", "4+1", "Block"};
    int tx_idx = static_cast<int>(cfg.practice_transform);
    if (segmented_control("##speed_lab", &tx_idx, kSpeedLabLabels, seg_unscaled_w, 28.0f)) {
      engine_.set_practice_transform(static_cast<core::PracticeTransform>(tx_idx));
    }
    vspace(6.0f);
    section_kicker("MEMORY FADE");
    static constexpr std::array<std::string_view, 3> kMemoryFadeLabels{"Score", "Chords Only",
                                                                       "Memory"};
    int mf_idx = static_cast<int>(cfg.memory_fade);
    if (segmented_control("##memory_fade", &mf_idx, kMemoryFadeLabels, seg_unscaled_w, 28.0f)) {
      engine_.set_memory_fade(static_cast<core::MemoryFadeLevel>(mf_idx));
    }
  }
  if (previous.practice_mode != cfg.practice_mode || previous.hand_mode != cfg.hand_mode ||
      previous.phrase_index != cfg.phrase_index ||
      previous.custom_bar_range != cfg.custom_bar_range ||
      previous.practice_transform != cfg.practice_transform ||
      previous.memory_fade != cfg.memory_fade) {
    actions.stop_all_playback = true;
    last_loop_accuracy_.reset();
  }
  if (previous != cfg) {
    show_post_run_coach_ = false;
    coach_focus_bar_.reset();
  }
  vspace(6.0f);
  if (pill_button("Use recommended exercise", ButtonTone::SoftAccent, IconId::Play, 28.0f, 0.0f,
                  true)) {
    const auto step = core::suggest_next_practice_step(engine_.score(), progress);
    engine_.configure(step.target_config);
    show_post_run_coach_ = false;
    actions.stop_all_playback = true;
    ImGui::CloseCurrentPopup();
  }
}

std::string LessonView::passage_label() const {
  const auto& cfg = engine_.config();
  if (cfg.custom_bar_range) {
    const auto& measures = engine_.score().measures;
    const auto [start, end] = *cfg.custom_bar_range;
    return format_bar_range(measures[start].bar_number, measures[end].bar_number);
  }
  return cfg.phrase_index ? engine_.phrases()[*cfg.phrase_index].label : "Full piece";
}

void LessonView::draw_practice_prompt(const core::LessonProgress& /*progress*/,
                                      LessonViewActions& actions, bool& out_open_settings) {
  (void)out_open_settings;
  using State = core::LessonPlaybackState;
  using Mode = core::LessonPracticeMode;
  using Hand = core::LessonHandMode;
  const auto& cfg = engine_.config();
  const auto state = engine_.playback_state();
  const bool timed =
      (cfg.practice_mode == Mode::SteadyPulse || cfg.practice_mode == Mode::RubatoFollow);
  const bool demo = state == State::DemoPlaying;
  const bool running = state == State::CountIn || state == State::Playing;
  const float scale = ImGui::GetStyle().FontScaleDpi;

  // Soundslice-style smooth auto-dimming while MIDI notes stream
  const bool should_dim = (midi_idle_sec_ < 1.5f) && !dock_hovered_ && !show_post_run_coach_ &&
                          state != State::Paused && state != State::Completed && !demo;
  const float target_alpha = should_dim ? 0.38f : 1.0f;
  dock_alpha_ = animate_float(ImGui::GetID("##lv_dock_alpha"), target_alpha, 8.0f);

  ImGui::PushStyleVar(ImGuiStyleVar_Alpha, ImGui::GetStyle().Alpha * dock_alpha_);
  begin_card("##practice_dock", {}, 8.0f, 10.0f, true);
  dock_hovered_ = ImGui::IsWindowHovered(ImGuiHoveredFlags_AllowWhenBlockedByActiveItem);

  bool first_ctrl = true;
  auto place_ctrl = [&](float exact_w) {
    if (first_ctrl) {
      first_ctrl = false;
      return;
    }
    (void)same_line_or_wrap(exact_w, 6.0f);
  };

  // 1. Direct Hands Segmented Pill [LH | RH | Both]
  static constexpr std::array<std::string_view, 3> kHandLabels{"LH", "RH", "Both"};
  place_ctrl(measure_segmented_control(kHandLabels, 114.0f));
  int hand_ui = (cfg.hand_mode == Hand::LeftHand) ? 0 : (cfg.hand_mode == Hand::RightHand) ? 1 : 2;
  if (segmented_control("##dock_hand", &hand_ui, kHandLabels, 114.0f, 28.0f)) {
    const Hand next_hand = (hand_ui == 0)   ? Hand::LeftHand
                           : (hand_ui == 1) ? Hand::RightHand
                                            : Hand::HandsTogether;
    engine_.set_hand_mode(next_hand);
    show_post_run_coach_ = false;
    coach_focus_bar_.reset();
    last_loop_accuracy_.reset();
    actions.stop_all_playback = true;
  }
  if (ImGui::IsItemHovered()) {
    ImGui::SetTooltip("Hands: 1=LH, 2=RH, 3=Both (Piano: G#7)");
  }

  // 2. Direct Mode Segmented Pill [Wait | Steady | Rubato | Chords]
  static constexpr std::array<std::string_view, 4> kModeLabels{"Wait", "Steady", "Rubato",
                                                               "Chords"};
  place_ctrl(measure_segmented_control(kModeLabels, 212.0f));
  int mode_ui = (cfg.practice_mode == Mode::WaitForNote)    ? 0
                : (cfg.practice_mode == Mode::SteadyPulse)  ? 1
                : (cfg.practice_mode == Mode::RubatoFollow) ? 2
                                                            : 3;
  if (segmented_control("##dock_mode", &mode_ui, kModeLabels, 212.0f, 28.0f)) {
    const Mode next_mode = (mode_ui == 0)   ? Mode::WaitForNote
                           : (mode_ui == 1) ? Mode::SteadyPulse
                           : (mode_ui == 2) ? Mode::RubatoFollow
                                            : Mode::ChordSkeleton;
    engine_.set_practice_mode(next_mode);
    show_post_run_coach_ = false;
    coach_focus_bar_.reset();
    last_loop_accuracy_.reset();
    actions.stop_all_playback = true;
  }
  if (ImGui::IsItemHovered()) {
    ImGui::SetTooltip("Practice Mode: W toggles Wait/Steady (Piano: B7)");
  }

  // 3. Direct Tempo Control: [-] 72 BPM [+]
  const std::string bpm_lbl = std::format("{:.0f} BPM##dock_bpm", engine_.effective_bpm());
  const ButtonTone bpm_tone = cfg.tempo_step == core::TempoLadderStep::Custom
                                  ? ButtonTone::SoftAccent
                                  : ButtonTone::Secondary;
  const float bpm_group_w =
      measure_pill_button("-##dock_bpm_dec", ButtonTone::Secondary, IconId::None, 28.0f) +
      3.0f * scale + measure_pill_button(bpm_lbl.c_str(), bpm_tone, IconId::None, 0.0f, true) +
      3.0f * scale +
      measure_pill_button("+##dock_bpm_inc", ButtonTone::Secondary, IconId::None, 28.0f);
  place_ctrl(bpm_group_w);
  if (pill_button("-##dock_bpm_dec", ButtonTone::Secondary, IconId::None, 28.0f, 28.0f)) {
    (void)adjust_bpm(-5.0);
  }
  if (ImGui::IsItemHovered()) {
    ImGui::SetTooltip("-5 BPM (- or , · Piano: C#7)");
  }
  ImGui::SameLine(0.0f, 3.0f * scale);
  if (pill_button(bpm_lbl.c_str(), bpm_tone, IconId::None, 28.0f, 0.0f, true)) {
    const auto next_step =
        (cfg.tempo_step == core::TempoLadderStep::Slow60)     ? core::TempoLadderStep::Medium80
        : (cfg.tempo_step == core::TempoLadderStep::Medium80) ? core::TempoLadderStep::Target100
                                                              : core::TempoLadderStep::Slow60;
    engine_.set_tempo_step(next_step);
  }
  if (ImGui::IsItemHovered()) {
    ImGui::SetTooltip("Click to cycle 60%% / 80%% / 100%% tempo ladder");
  }
  ImGui::SameLine(0.0f, 3.0f * scale);
  if (pill_button("+##dock_bpm_inc", ButtonTone::Secondary, IconId::None, 28.0f, 28.0f)) {
    (void)adjust_bpm(+5.0);
  }
  if (ImGui::IsItemHovered()) {
    ImGui::SetTooltip("+5 BPM (= or . · Piano: D#7)");
  }

  // 4. Loop + Auto-Ramp + Accomp direct toggles
  const ButtonTone loop_tone = cfg.loop_phrase ? ButtonTone::SoftAccent : ButtonTone::Secondary;
  place_ctrl(measure_pill_button("Loop##dock_loop", loop_tone, IconId::Repeat, 0.0f, true, "A7"));
  if (pill_button("Loop##dock_loop", loop_tone, IconId::Repeat, 28.0f, 0.0f, true, "A7")) {
    (void)toggle_loop();
  }
  if (ImGui::IsItemHovered()) {
    ImGui::SetTooltip("Loop passage (L · Piano: A7)");
  }

  if (cfg.practice_mode == Mode::SteadyPulse && cfg.loop_phrase) {
    const int clean_loops = std::clamp(engine_.consecutive_clean_loops(), 0, 2);
    const std::string ramp_lbl = cfg.auto_tempo_ramp
                                     ? std::format("Ramp {}/2##dock_ramp", clean_loops)
                                     : std::string("Ramp##dock_ramp");
    const ButtonTone ramp_tone =
        cfg.auto_tempo_ramp ? ButtonTone::SoftAccent : ButtonTone::Secondary;
    place_ctrl(measure_pill_button(ramp_lbl.c_str(), ramp_tone, IconId::Bolt, 0.0f, true));
    if (pill_button(ramp_lbl.c_str(), ramp_tone, IconId::Bolt, 28.0f, 0.0f, true)) {
      engine_.set_auto_tempo_ramp(!cfg.auto_tempo_ramp);
    }
    if (ImGui::IsItemHovered()) {
      ImGui::SetTooltip("Auto-ramp +%.0f BPM after 2 clean loops", cfg.ramp_step_bpm);
    }
  }

  if (cfg.hand_mode != Hand::HandsTogether) {
    const ButtonTone acc_tone =
        cfg.play_other_hand_accomp ? ButtonTone::SoftAccent : ButtonTone::Secondary;
    place_ctrl(
        measure_pill_button("Accomp##dock_accomp", acc_tone, IconId::VolumeOn, 0.0f, true, "A#7"));
    if (pill_button("Accomp##dock_accomp", acc_tone, IconId::VolumeOn, 28.0f, 0.0f, true, "A#7")) {
      const bool acc = toggle_accomp();
      if (!acc) {
        actions.stop_all_playback = true;
      }
    }
    if (ImGui::IsItemHovered()) {
      ImGui::SetTooltip("Play the other hand (A · Piano: A#7)");
    }
  }

  const std::size_t slice_bars = (engine_.slice_end_bar() >= engine_.slice_start_bar())
                                     ? (engine_.slice_end_bar() - engine_.slice_start_bar() + 1U)
                                     : 0U;
  if (slice_bars > 0U && slice_bars <= 8U) {
    const ButtonTone foc_tone =
        focus_loop_engraving_ ? ButtonTone::SoftAccent : ButtonTone::Secondary;
    place_ctrl(measure_pill_button("Focus##dock_focus", foc_tone, IconId::Eye, 0.0f, true));
    if (pill_button("Focus##dock_focus", foc_tone, IconId::Eye, 28.0f, 0.0f, true)) {
      focus_loop_engraving_ = !focus_loop_engraving_;
    }
    if (ImGui::IsItemHovered()) {
      ImGui::SetTooltip("Focus Re-Engraving: enlarge isolated loop bars for bench reading (F)");
    }
  }

  if (cfg.custom_bar_range.has_value()) {
    const std::string exit_lbl = std::format("{} \xC3\x97##dock_exit_bars", passage_label());
    place_ctrl(
        measure_pill_button(exit_lbl.c_str(), ButtonTone::Warning, IconId::None, 0.0f, true));
    if (pill_button(exit_lbl.c_str(), ButtonTone::Warning, IconId::None, 28.0f, 0.0f, true)) {
      engine_.set_custom_bar_range(std::nullopt);
      engine_.set_loop_phrase(false);
      focus_loop_engraving_ = false;
      last_loop_accuracy_.reset();
      reset_phrase();
      actions.stop_all_playback = true;
    }
    if (ImGui::IsItemHovered()) {
      ImGui::SetTooltip("Exit custom bar range");
    }
  }

  // 5. Transport: [Play/Pause (timed)] [Restart] [Listen]
  if (timed && !demo) {
    const char* lbl = running ? "Pause##dock_play"
                              : (state == State::Paused ? "Resume##dock_play" : "Play##dock_play");
    const IconId play_icon = running ? IconId::Pause : IconId::Play;
    place_ctrl(measure_pill_button(lbl, ButtonTone::Primary, play_icon, 0.0f, true, "F7"));
    if (pill_button(lbl, ButtonTone::Primary, play_icon, 28.0f, 0.0f, true, "F7")) {
      bool stopped = false;
      toggle_play_pause(actions.metronome_click, actions.metronome_accent, &stopped);
      actions.stop_all_playback |= stopped;
    }
  }
  place_ctrl(measure_icon_button(28.0f, "G7"));
  if (icon_button("##dock_restart", IconId::Refresh, "Restart passage (R · Piano: G7)", false,
                  28.0f, ButtonTone::Secondary, "G7")) {
    reset_phrase();
    actions.stop_all_playback = true;
  }
  const char* demo_lbl = demo ? "Stop##dock_demo" : "Listen##dock_demo";
  const ButtonTone demo_tone = demo ? ButtonTone::Primary : ButtonTone::Secondary;
  const IconId demo_icon = demo ? IconId::Stop : IconId::Headphones;
  place_ctrl(measure_pill_button(demo_lbl, demo_tone, demo_icon, 0.0f, true, "E7"));
  if (pill_button(demo_lbl, demo_tone, demo_icon, 28.0f, 0.0f, true, "E7")) {
    actions.trigger_demo_playback = true;
  }
  // Studio Tools: [● Record] always available on the dock
  const int rec_sec = std::max(0, static_cast<int>(take_state_.recording_elapsed_ms / 1000.0));
  const std::string dock_rec_lbl =
      take_state_.is_recording
          ? std::format("Stop ({}:{:02d})##dock_rec", rec_sec / 60, rec_sec % 60)
          : std::string("Record##dock_rec");
  const ButtonTone dock_rec_tone =
      take_state_.is_recording ? ButtonTone::Destructive : ButtonTone::Secondary;
  const IconId dock_rec_icon = take_state_.is_recording ? IconId::Stop : IconId::Record;
  place_ctrl(measure_pill_button(dock_rec_lbl.c_str(), dock_rec_tone, dock_rec_icon, 0.0f, true));
  if (pill_button(dock_rec_lbl.c_str(), dock_rec_tone, dock_rec_icon, 28.0f, 0.0f, true)) {
    actions.toggle_record_take = true;
  }
  if (ImGui::IsItemHovered()) {
    ImGui::SetTooltip("Record your performance & listen back through your piano or synth");
  }

  // Compact conditional status line ONLY when count-in / demo / transform / memory fade / loop stat
  const bool show_status_line = demo || state == State::CountIn || state == State::Paused ||
                                cfg.practice_transform != core::PracticeTransform::Straight ||
                                cfg.memory_fade != core::MemoryFadeLevel::FullScore ||
                                (cfg.loop_phrase && last_loop_accuracy_.has_value());
  if (show_status_line) {
    ImGui::Dummy(ImVec2(0.0f, 2.0f * scale));
    bool first_st = true;
    auto emit_dock_status = [&](std::string_view text, StatusTone tone) {
      if (first_st) {
        first_st = false;
      } else {
        (void)same_line_or_wrap(measure_status_pill(text), 6.0f);
      }
      status_pill(text, tone);
    };
    if (state == State::CountIn) {
      const int beats = engine_.count_in_beats_remaining();
      emit_dock_status(std::format("Count-in: {} {}", beats, beats == 1 ? "beat" : "beats"),
                       StatusTone::Accent);
    } else if (demo) {
      emit_dock_status("Listening to demo\xE2\x80\xA6", StatusTone::Accent);
    } else if (state == State::Paused) {
      emit_dock_status("Paused", StatusTone::Warning);
    }
    if (cfg.practice_transform != core::PracticeTransform::Straight) {
      emit_dock_status(std::format("Speed Lab: {}", transform_short_label(cfg.practice_transform)),
                       StatusTone::Accent);
    }
    if (cfg.memory_fade != core::MemoryFadeLevel::FullScore) {
      emit_dock_status(cfg.memory_fade == core::MemoryFadeLevel::HarmonyMapOnly ? "Chords Only"
                                                                                : "Memory Mode",
                       StatusTone::Warning);
    }
    if (cfg.loop_phrase && last_loop_accuracy_.has_value()) {
      emit_dock_status(std::format("Last loop: {:.0f}%", *last_loop_accuracy_ * 100.0),
                       *last_loop_accuracy_ >= 0.90 ? StatusTone::Success : StatusTone::Accent);
    }
  }

  end_card();
  ImGui::PopStyleVar();
}

void LessonView::draw_result(const core::LessonLibrary& library,
                             const core::LessonProgress& progress, core::UserProfile& profile,
                             std::int64_t today_epoch_day, LessonViewActions& actions) {
  const auto& score = engine_.score();
  const auto next = core::suggest_next_practice_step(score, progress);
  const auto tier10_next = (score.meta.tier == 10U && !seam_next_lesson_id_.has_value())
                               ? library.next_lesson_id(score.meta.id)
                               : std::nullopt;
  const auto next_lesson =
      seam_next_lesson_id_.has_value()
          ? seam_next_lesson_id_
          : (just_mastered_banner_ ? library.next_lesson_id(score.meta.id) : std::nullopt);
  const bool clean =
      last_run_summary_ &&
      last_run_summary_->accuracy >=
          (last_run_summary_->practice_mode == core::LessonPracticeMode::ChordSkeleton ? 0.85
                                                                                       : 0.90);
  const auto spot =
      last_run_summary_ && !clean ? core::find_trouble_spot(*last_run_summary_) : std::nullopt;
  std::string heading;
  std::string action_label;
  if (next_lesson) {
    heading = "Lesson mastered!";
    if (const auto* following = library.find_lesson(*next_lesson)) {
      heading += std::format(" Up next: {}", following->meta.title);
    }
    action_label = "Next lesson";
  } else if (just_mastered_banner_) {
    heading = "Lesson mastered! This piece is ready for review.";
    action_label = "Play again";
  } else if (clean) {
    const bool steady = last_run_summary_->practice_mode == core::LessonPracticeMode::SteadyPulse ||
                        last_run_summary_->practice_mode == core::LessonPracticeMode::RubatoFollow;
    heading = std::format("{:.0f}% notes \xC2\xB7 {}", last_run_summary_->accuracy * 100.0,
                          steady ? "steady rhythm" : "clean pass");
    if (next.open_learn_brief) {
      action_label = "Next: Read lesson brief";
    } else if (next.target_config.phrase_index) {
      const auto hand = next.target_config.hand_mode;
      const char* hand_s = hand == core::LessonHandMode::RightHand  ? "Right hand"
                           : hand == core::LessonHandMode::LeftHand ? "Left hand"
                                                                    : "Both hands";
      action_label = std::format("Next: {} ({})",
                                 engine_.phrases()[*next.target_config.phrase_index].label, hand_s);
    } else if (next.target_config.practice_mode == core::LessonPracticeMode::ChordSkeleton) {
      action_label = "Next: Chord shapes";
    } else {
      action_label =
          std::format("Next: {:.0f} BPM", core::compute_ladder_bpm(score.meta.target_bpm,
                                                                   next.target_config.tempo_step));
    }
  } else if (spot) {
    std::uint32_t missed_in_spot = 0U;
    if (last_run_summary_.has_value()) {
      for (const auto& bd : last_run_summary_->bar_diagnostics) {
        if (bd.bar_index >= spot->start_bar_index && bd.bar_index <= spot->end_bar_index) {
          missed_in_spot += bd.misses + bd.partial_hits;
        }
      }
    }
    const std::string bar_lbl = format_bar_range(spot->start_bar_number, spot->end_bar_number);
    heading = missed_in_spot > 0U
                  ? std::format("{} had {} missed {} \xE2\x80\x94 try looping it slower.", bar_lbl,
                                missed_in_spot, missed_in_spot == 1U ? "note" : "notes")
                  : std::format("{} felt uneven \xE2\x80\x94 try looping it slower.", bar_lbl);
    action_label = std::format("Loop {} slower", bar_lbl);
  } else {
    heading = std::format("{:.0f}% notes \xE2\x80\x94 take another calm pass.",
                          last_run_summary_ ? last_run_summary_->accuracy * 100.0 : 0.0);
    action_label = "Try again";
  }

  const float scale = ImGui::GetStyle().FontScaleDpi;
  begin_card("##lesson_result", {}, 12.0f, 12.0f, true);
  if (last_run_summary_.has_value()) {
    status_pill(std::format("{:.0f}% accuracy", last_run_summary_->accuracy * 100.0),
                clean ? StatusTone::Success : StatusTone::Warning, IconId::None, true);
    if (last_run_summary_->memory_fade != core::MemoryFadeLevel::FullScore) {
      const auto rating = core::suggest_memory_srs_rating(last_run_summary_->accuracy,
                                                          last_run_summary_->memory_peek_count);
      const char* r_name = (rating == core::SrsRating::Good)   ? "Good"
                           : (rating == core::SrsRating::Hard) ? "Hard"
                                                               : "Again";
      const StatusTone r_tone = (rating == core::SrsRating::Good)   ? StatusTone::Success
                                : (rating == core::SrsRating::Hard) ? StatusTone::Warning
                                                                    : StatusTone::Danger;
      const std::string mem_pill =
          std::format("Peeks: {} \xC2\xB7 SRS: {}", last_run_summary_->memory_peek_count, r_name);
      (void)same_line_or_wrap(measure_status_pill(mem_pill), 8.0f);
      status_pill(mem_pill, r_tone);
    }
    if (spot.has_value()) {
      const std::string ts_pill = std::format(
          "Trouble spot: {}", format_bar_range(spot->start_bar_number, spot->end_bar_number));
      (void)same_line_or_wrap(measure_status_pill(ts_pill), 8.0f);
      status_pill(ts_pill, StatusTone::Warning);
    }
    const auto& mus = last_run_summary_->musicality;
    const bool has_any_mus = mus.voicing_available || mus.evenness_available ||
                             mus.vel_smoothness_available || mus.dynamics_available ||
                             mus.sustain_available || mus.pedal_available;
    if (has_any_mus) {
      const auto& c = colors();
      vspace(6.0f);
      begin_card("##lv_mus_meters", {}, 10.0f, 10.0f, true, false);
      section_kicker("MUSICALITY STUDIO METERS");
      vspace(6.0f);
      ImDrawList* mdl = ImGui::GetWindowDrawList();
      bool first_meter = true;
      auto place_meter = [&](float w) {
        if (first_meter) {
          first_meter = false;
          return;
        }
        (void)same_line_or_wrap(w, 12.0f);
      };

      // 1. RH vs LH Voicing Opposing Balance Meter
      if (mus.voicing_available) {
        const float mw = 148.0f * scale;
        const float mh = 42.0f * scale;
        place_meter(mw);
        const ImVec2 m0 = ImGui::GetCursorScreenPos();
        ImGui::Dummy(ImVec2(mw, mh));
        const bool hov = ImGui::IsItemHovered();
        const ImVec4 vcol = mus.voicing_balanced ? c.success : c.warning;
        {
          ScopedFont cf(TypeStyle::Caption);
          const std::string hdr = std::format("Voicing {:+.0f}", mus.voicing_delta);
          mdl->AddText(ImVec2(m0.x, m0.y), to_u32(c.text_secondary), hdr.c_str());
        }
        const float bar_y = m0.y + 18.0f * scale;
        const float bar_h = 8.0f * scale;
        const float mid_x = m0.x + mw * 0.5f;
        mdl->AddRectFilled(ImVec2(m0.x, bar_y), ImVec2(m0.x + mw, bar_y + bar_h),
                           to_u32(c.control_bg), bar_h * 0.5f);
        mdl->AddLine(ImVec2(mid_x, bar_y - 2.0f * scale),
                     ImVec2(mid_x, bar_y + bar_h + 2.0f * scale), to_u32(c.hairline_strong),
                     1.2f * scale);
        const float norm = std::clamp(static_cast<float>(mus.voicing_delta) / 28.0f, -1.0f, 1.0f);
        const float fill_x = mid_x + norm * (mw * 0.46f);
        mdl->AddRectFilled(ImVec2(std::min(mid_x, fill_x), bar_y),
                           ImVec2(std::max(mid_x, fill_x), bar_y + bar_h), to_u32(vcol),
                           bar_h * 0.5f);
        {
          ScopedFont cf(TypeStyle::Caption);
          mdl->AddText(ImVec2(m0.x, bar_y + 11.0f * scale), to_u32(c.text_tertiary), "LH");
          const ImVec2 rsz = ImGui::CalcTextSize("RH");
          mdl->AddText(ImVec2(m0.x + mw - rsz.x, bar_y + 11.0f * scale), to_u32(c.text_tertiary),
                       "RH");
        }
        if (hov) {
          ImGui::SetTooltip(
              "Melody avg velocity: %.0f  \xC2\xB7  Accompaniment: %.0f (delta %+.0f)",
              mus.melody_avg_velocity, mus.accomp_avg_velocity, mus.voicing_delta);
        }
      }

      // 2. Dynamic Contour Bar (p -> f span)
      if (mus.dynamics_available) {
        const float mw = 140.0f * scale;
        const float mh = 42.0f * scale;
        place_meter(mw);
        const ImVec2 m0 = ImGui::GetCursorScreenPos();
        ImGui::Dummy(ImVec2(mw, mh));
        const bool hov = ImGui::IsItemHovered();
        const ImVec4 dcol = mus.dynamic_contrast_ok ? c.success : c.warning;
        {
          ScopedFont cf(TypeStyle::Caption);
          mdl->AddText(ImVec2(m0.x, m0.y), to_u32(c.text_secondary),
                       mus.dynamic_contrast_ok ? "Dynamics OK" : "Flat Dynamics");
        }
        const float bar_y = m0.y + 18.0f * scale;
        const float bar_h = 8.0f * scale;
        mdl->AddRectFilled(ImVec2(m0.x, bar_y), ImVec2(m0.x + mw, bar_y + bar_h),
                           to_u32(c.control_bg), bar_h * 0.5f);
        const float p_x =
            m0.x + std::clamp(static_cast<float>(mus.soft_avg_velocity) / 127.0f, 0.0f, 1.0f) * mw;
        const float f_x =
            m0.x + std::clamp(static_cast<float>(mus.loud_avg_velocity) / 127.0f, 0.0f, 1.0f) * mw;
        mdl->AddRectFilled(ImVec2(std::min(p_x, f_x), bar_y),
                           ImVec2(std::max(p_x, f_x) + 4.0f * scale, bar_y + bar_h), to_u32(dcol),
                           bar_h * 0.5f);
        {
          ScopedFont cf(TypeStyle::Caption);
          mdl->AddText(ImVec2(m0.x, bar_y + 11.0f * scale), to_u32(c.text_tertiary), "pp");
          const ImVec2 fsz = ImGui::CalcTextSize("ff");
          mdl->AddText(ImVec2(m0.x + mw - fsz.x, bar_y + 11.0f * scale), to_u32(c.text_tertiary),
                       "ff");
        }
        if (hov) {
          ImGui::SetTooltip("Soft passages avg: %.0f  \xC2\xB7  Loud passages avg: %.0f",
                            mus.soft_avg_velocity, mus.loud_avg_velocity);
        }
      }

      // 3. Circular Activity Ring Gauges (Evenness, Sustain, Pedal)
      auto draw_ring_gauge = [&](const char* label, double ratio, double ok_thresh,
                                 const std::string& tip) {
        const float gw = 74.0f * scale;
        const float gh = 42.0f * scale;
        place_meter(gw);
        const ImVec2 g0 = ImGui::GetCursorScreenPos();
        ImGui::Dummy(ImVec2(gw, gh));
        const bool hov = ImGui::IsItemHovered();
        const float r = 13.0f * scale;
        const ImVec2 center(g0.x + r + 2.0f * scale, g0.y + gh * 0.5f);
        const float frac = std::clamp(static_cast<float>(ratio), 0.0f, 1.0f);
        const ImVec4 gcol = (ratio >= ok_thresh) ? c.success : c.warning;
        progress_ring(mdl, center, r, 3.2f * scale, frac, to_u32(c.control_bg), to_u32(gcol));
        {
          ScopedFont cf(TypeStyle::Caption);
          const std::string pct = std::format("{:.0f}", frac * 100.0f);
          const ImVec2 psz = ImGui::CalcTextSize(pct.c_str());
          mdl->AddText(
              ImVec2(std::round(center.x - psz.x * 0.5f), std::round(center.y - psz.y * 0.5f)),
              to_u32(c.text_primary), pct.c_str());
          const ImVec2 lsz = ImGui::CalcTextSize(label);
          mdl->AddText(ImVec2(center.x + r + 6.0f * scale, std::round(center.y - lsz.y * 0.5f)),
                       to_u32(c.text_secondary), label);
        }
        if (hov) {
          ImGui::SetTooltip("%s", tip.c_str());
        }
      };

      if (mus.evenness_available) {
        draw_ring_gauge("Even", mus.ioi_evenness_score, 0.78,
                        std::format("Rhythmic evenness: {:.0f}% (goal >= 78%)",
                                    mus.ioi_evenness_score * 100.0));
      }
      if (mus.sustain_available) {
        draw_ring_gauge("Hold", mus.sustain_hold_rate, 0.75,
                        std::format("Held-note sustain: {}/{} ({:.0f}%)", mus.sustained_notes_held,
                                    mus.sustained_notes_checked, mus.sustain_hold_rate * 100.0));
      }
      if (mus.pedal_available) {
        draw_ring_gauge("Pedal", mus.pedal_clean_rate, 0.75,
                        std::format("Clean pedal lifts: {}/{} ({:.0f}%)", mus.pedal_changes_clean,
                                    mus.pedal_changes_checked, mus.pedal_clean_rate * 100.0));
      }
      if (mus.vel_smoothness_available) {
        const std::string sp_lbl = mus.thumb_spike_count == 0U
                                       ? std::string("Even Tone")
                                       : std::format("Accents: {}", mus.thumb_spike_count);
        place_meter(measure_status_pill(sp_lbl, IconId::None, true));
        status_pill(sp_lbl, mus.thumb_spike_count == 0U ? StatusTone::Success : StatusTone::Warning,
                    IconId::None, true);
      }
      if (!mus.coach_tip.empty()) {
        vspace(4.0f);
        ScopedFont sub(TypeStyle::Subheadline);
        text_wrapped_colored(c.text_secondary, mus.coach_tip);
      }
      end_card();
    }
    ImGui::Dummy(ImVec2(0.0f, 2.0f * scale));
  }
  {
    ScopedFont title(TypeStyle::Headline);
    ImGui::TextWrapped("%s", heading.c_str());
  }
  vspace(4.0f);
  const ButtonTone primary_tone =
      suppress_back_button_ ? ButtonTone::Secondary : ButtonTone::Primary;
  const char* primary_hint = suppress_back_button_ ? nullptr : "C8";
  if (pill_button(action_label.c_str(), primary_tone, spot ? IconId::Repeat : IconId::Play, 32.0f,
                  0.0f, true, primary_hint)) {
    (void)accept_coach_primary_action(library, progress, actions);
  }
  const bool show_try_again = (action_label != "Try again" && action_label != "Play again");
  if (show_try_again) {
    const char* secondary_lbl = clean ? "Repeat once more##coach_retry" : "Try again##coach_retry";
    (void)same_line_or_wrap(measure_pill_button(secondary_lbl, ButtonTone::Secondary,
                                                IconId::Refresh, 0.0f, true, "G7"),
                            8.0f);
    if (pill_button(secondary_lbl, ButtonTone::Secondary, IconId::Refresh, 32.0f, 0.0f, true,
                    "G7")) {
      reset_phrase();
      actions.stop_all_playback = true;
    }
  }
  // Bidirectional Human Override: never trap a learner on a picky MIDI/rubato rep
  if (!clean && !just_mastered_banner_) {
    const char* override_lbl = "Move on anyway##coach_override";
    (void)same_line_or_wrap(
        measure_pill_button(override_lbl, ButtonTone::Secondary, IconId::ChevronRight, 0.0f, true),
        8.0f);
    if (pill_button(override_lbl, ButtonTone::Secondary, IconId::ChevronRight, 32.0f, 0.0f, true,
                    nullptr, true)) {
      auto next_cfg = next.target_config;
      if (next_cfg == engine_.config() && !engine_.phrases().empty()) {
        next_cfg.phrase_index =
            core::step_phrase_index(engine_.config().phrase_index, engine_.phrases().size(), +1);
      }
      engine_.configure(next_cfg);
      show_post_run_coach_ = false;
      coach_focus_bar_.reset();
      actions.stop_all_playback = true;
    }
  }
  // Secondary options folded cleanly into More... popover to prevent button-row bloat
  const bool has_tier10_seam = [&]() {
    if (!tier10_next.has_value()) {
      return false;
    }
    const auto* nxt_sc = library.find_lesson(*tier10_next);
    return nxt_sc != nullptr && nxt_sc->meta.tier == 10U;
  }();
  (void)same_line_or_wrap(measure_pill_button("More##coach_more", ButtonTone::Ghost,
                                              IconId::DotsHorizontal, 0.0f, true),
                          8.0f);
  if (pill_button("More##coach_more", ButtonTone::Ghost, IconId::DotsHorizontal, 32.0f, 0.0f,
                  true)) {
    ImGui::OpenPopup("##coach_more_pop");
  }
  bool open_details_pop = false;
  if (ImGui::BeginPopup("##coach_more_pop")) {
    if (spot && !score.meta.id.empty()) {
      const std::string save_lbl =
          trouble_spot_saved_for_run_
              ? std::format("Saved {} for tomorrow",
                            format_bar_range(spot->start_bar_number, spot->end_bar_number))
              : std::format("Save {} for tomorrow",
                            format_bar_range(spot->start_bar_number, spot->end_bar_number));
      if (ImGui::MenuItem(save_lbl.c_str(), nullptr, false, !trouble_spot_saved_for_run_)) {
        const double clean_bpm =
            core::compute_ladder_bpm(score.meta.target_bpm, core::TempoLadderStep::Slow60);
        core::enqueue_or_update_trouble_spot(profile.trouble_spot_queue, score.meta.id,
                                             spot->start_bar_index, spot->end_bar_index,
                                             score.meta.target_bpm, clean_bpm, today_epoch_day);
        trouble_spot_saved_for_run_ = true;
        actions.profile_dirty = true;
        actions.hud_toast =
            std::format("Saved {} to Today's Focus Queue",
                        format_bar_range(spot->start_bar_number, spot->end_bar_number));
      }
      if (engine_.config().practice_transform == core::PracticeTransform::Straight) {
        const auto suggested_tx = suggest_speed_lab_for_spot(score, *spot);
        const std::string tx_btn = std::format("Try {}", transform_short_label(suggested_tx));
        if (ImGui::MenuItem(tx_btn.c_str())) {
          auto cfg = engine_.config();
          cfg.practice_mode = core::LessonPracticeMode::WaitForNote;
          cfg.custom_bar_range = std::pair{spot->start_bar_index, spot->end_bar_index};
          cfg.loop_phrase = true;
          cfg.practice_transform = suggested_tx;
          engine_.configure(cfg);
          show_post_run_coach_ = false;
          coach_focus_bar_.reset();
          actions.stop_all_playback = true;
        }
      }
    }
    if (has_tier10_seam && tier10_next.has_value() && ImGui::MenuItem("Practice Seam (8 bars)")) {
      actions.launch_seam_practice = {score.meta.id, *tier10_next};
      show_post_run_coach_ = false;
      coach_focus_bar_.reset();
      actions.stop_all_playback = true;
    }
    if (ImGui::MenuItem("Result details")) {
      open_details_pop = true;
    }
    if (ImGui::MenuItem("Dismiss")) {
      show_post_run_coach_ = false;
      coach_focus_bar_.reset();
    }
    ImGui::EndPopup();
  }
  if (open_details_pop) {
    ImGui::OpenPopup("##result_details");
  }

  // Optional 1-tap physical Comfort Check on Steady/Rubato/Speed-Lab runs
  if (last_run_summary_.has_value() &&
      (last_run_summary_->practice_mode == core::LessonPracticeMode::SteadyPulse ||
       last_run_summary_->practice_mode == core::LessonPracticeMode::RubatoFollow ||
       engine_.config().practice_transform != core::PracticeTransform::Straight)) {
    ImGui::Dummy(ImVec2(0.0f, 6.0f * scale));
    if (comfort_check_choice_ == 0) {
      {
        ScopedFont cf(TypeStyle::Caption);
        ImGui::AlignTextToFramePadding();
        ImGui::TextColored(colors().text_secondary, "Hands felt:");
      }
      ImGui::SameLine(0.0f, 8.0f * scale);
      if (pill_button("Relaxed##cc_ok", ButtonTone::Secondary, IconId::Check, 24.0f, 0.0f, true)) {
        comfort_check_choice_ = 1;
      }
      (void)same_line_or_wrap(measure_pill_button("A bit tense##cc_tense", ButtonTone::Secondary,
                                                  IconId::None, 0.0f, true),
                              6.0f);
      if (pill_button("A bit tense##cc_tense", ButtonTone::Secondary, IconId::None, 24.0f, 0.0f,
                      true)) {
        comfort_check_choice_ = 2;
        const double eased_bpm = std::max(40.0, std::round(engine_.effective_bpm() * 0.90));
        engine_.set_tempo_step(core::TempoLadderStep::Custom, eased_bpm);
        actions.hud_toast = std::format("Eased tempo to {:.0f} BPM (-10%)", eased_bpm);
      }
    } else if (comfort_check_choice_ == 1) {
      status_pill("Hands relaxed \xE2\x80\x94 great physical ease", StatusTone::Success,
                  IconId::Check, true);
    } else {
      status_pill("Tempo eased -10%", StatusTone::Accent, IconId::None, true);
      ImGui::Dummy(ImVec2(0.0f, 3.0f * scale));
      ScopedFont cf(TypeStyle::Caption);
      text_wrapped_colored(
          colors().text_secondary,
          "Shake out your wrists, drop your shoulders, and float into the next pass.");
    }
  }
  const auto viewport = ImGui::GetMainViewport()->WorkSize;
  const float width = std::min(340.0f * scale, viewport.x - 16.0f * scale);
  ImGui::SetNextWindowSizeConstraints({width, 0}, {width, viewport.y * 0.8f});
  if (ImGui::BeginPopup("##result_details")) {
    if (last_run_summary_) {
      const auto& run = *last_run_summary_;
      section_kicker("ACCURACY");
      ImGui::TextWrapped("%.0f%% · %u correct · %u partial · %u missed", run.accuracy * 100.0,
                         run.hits, run.partial_hits, run.misses);
      const auto& mus = run.musicality;
      if (mus.voicing_available || mus.evenness_available || mus.vel_smoothness_available ||
          mus.dynamics_available || mus.sustain_available || mus.pedal_available) {
        section_kicker("MUSICALITY");
        if (mus.voicing_available) {
          ImGui::TextWrapped("Melody voicing · %+.0f velocity", mus.voicing_delta);
        }
        if (mus.evenness_available) {
          ImGui::TextWrapped("Rhythmic evenness · %.0f%%", mus.ioi_evenness_score * 100.0);
        }
        if (mus.vel_smoothness_available) {
          ImGui::TextWrapped("Even tone \xC2\xB7 Uneven accents: %u", mus.thumb_spike_count);
        }
        if (mus.dynamics_available) {
          ImGui::TextWrapped("Dynamic contrast · p %.0f vs f %.0f (%s)", mus.soft_avg_velocity,
                             mus.loud_avg_velocity, mus.dynamic_contrast_ok ? "clear" : "flat");
        }
        if (mus.sustain_available) {
          ImGui::TextWrapped("Sustain · %.0f%% held", mus.sustain_hold_rate * 100.0);
        }
        if (mus.pedal_available) {
          ImGui::TextWrapped("Pedal · %.0f%% clean changes", mus.pedal_clean_rate * 100.0);
        }
        if (!mus.coach_tip.empty()) {
          ImGui::TextWrapped("%s", mus.coach_tip.c_str());
        }
      }
    }
    if (progress.status == core::LessonMasteryStatus::Mastered) {
      ImGui::TextWrapped("This piece is scheduled for guided revision.");
      draw_review_enrollment(progress, actions);
    }
    ImGui::EndPopup();
  }
  end_card();
}

void LessonView::draw_review_enrollment(const core::LessonProgress& progress,
                                        LessonViewActions& actions) const {
  if (progress.status == core::LessonMasteryStatus::Mastered && !progress.added_to_srs &&
      pill_button("Add to retention deck", ButtonTone::Secondary, IconId::Layers, 28.0f)) {
    actions.add_to_srs_requested = true;
    actions.add_to_srs_lesson_id = engine_.score().meta.id;
  }
}

void LessonView::draw_staff_systems(ImFont* smufl_font, ImFont* ui_font,
                                    std::vector<StaffHarmonicHitbox>& out_hitboxes) const {
  const auto& measures = engine_.display_measures();
  if (measures.empty()) {
    return;
  }

  const float scale = ImGui::GetStyle().FontScaleDpi;
  const auto& meta = engine_.score().meta;
  const auto pb_st = engine_.playback_state();
  const bool is_running =
      (pb_st == core::LessonPlaybackState::CountIn || pb_st == core::LessonPlaybackState::Playing ||
       pb_st == core::LessonPlaybackState::DemoPlaying);

  const std::size_t slice_start = engine_.display_slice_start_bar();
  const std::size_t slice_end = std::min(measures.size() - 1U, engine_.display_slice_end_bar());
  const bool is_straight =
      (engine_.config().practice_transform == core::PracticeTransform::Straight);

  std::size_t active_global_bar = slice_start;
  if (show_post_run_coach_ && coach_focus_bar_.has_value() && *coach_focus_bar_ >= slice_start &&
      *coach_focus_bar_ <= slice_end) {
    active_global_bar = *coach_focus_bar_;
  } else if ((engine_.config().practice_mode == core::LessonPracticeMode::SteadyPulse ||
              engine_.config().practice_mode == core::LessonPracticeMode::RubatoFollow ||
              pb_st == core::LessonPlaybackState::DemoPlaying) &&
             is_running) {
    active_global_bar = std::min(slice_end, slice_start + engine_.current_bar_in_slice());
  } else if (engine_.active_target_index() < engine_.targets().size()) {
    active_global_bar = engine_.targets()[engine_.active_target_index()].bar_index;
  } else if (!engine_.targets().empty()) {
    active_global_bar = engine_.targets().back().bar_index;
  }

  const std::size_t rel_bar =
      (active_global_bar >= slice_start) ? (active_global_bar - slice_start) : 0U;
  const std::size_t sys1_start = slice_start + (rel_bar / 4U) * 4U;
  const std::size_t sys1_end = std::min(slice_end, sys1_start + 3U);

  LessonFeedbackMap fb_map;
  const auto& targets = engine_.targets();
  for (std::size_t ti = 0; ti < targets.size(); ++ti) {
    const auto& t = targets[ti];
    LessonTargetVisualState vst{};
    if (t.status == core::LessonTargetStatus::Hit) {
      vst.feedback = NoteFeedback::Correct;
      vst.memory_revealed = true;
    } else if (t.status == core::LessonTargetStatus::PartialHit) {
      vst.feedback = NoteFeedback::Partial;
      vst.memory_revealed = true;
      if (t.missed_midi.size() <= 2U && !t.missed_midi.empty()) {
        vst.played_label = "Missed " + core::format_midi_list(t.missed_midi, meta.key, ", ");
      } else if (!t.missed_midi.empty()) {
        vst.played_label = std::format("Missed {} notes", t.missed_midi.size());
      }
    } else if (t.status == core::LessonTargetStatus::Missed) {
      vst.feedback = NoteFeedback::Incorrect;
      vst.memory_revealed = true;
      if (!t.played_midi.empty()) {
        vst.played_label = core::format_midi_list(t.played_midi, meta.key, "+");
      }
    } else if (t.memory_peeked) {
      vst.memory_revealed = true;
    }
    if (ti == engine_.active_target_index() &&
        engine_.config().practice_mode != core::LessonPracticeMode::SteadyPulse) {
      vst.is_active_cursor = true;
      // Delayed visual pitch hint (no crutch): show after > 1.5s stall in Wait mode
      if (engine_.config().practice_mode == core::LessonPracticeMode::WaitForNote &&
          wait_stall_sec_ > 1.5f && t.status == core::LessonTargetStatus::Pending &&
          vst.played_label.empty() && !t.expected_midi.empty()) {
        vst.played_label = core::format_midi_list(t.expected_midi, meta.key, "+");
      }
    }
    fb_map[{t.bar_index, t.tick_in_bar}] = std::move(vst);
  }

  const bool show_treble = (engine_.config().hand_mode == core::LessonHandMode::RightHand ||
                            engine_.config().hand_mode == core::LessonHandMode::HandsTogether);
  const bool show_bass = (engine_.config().hand_mode == core::LessonHandMode::LeftHand ||
                          engine_.config().hand_mode == core::LessonHandMode::HandsTogether);
  const StaffViewMode view_mode =
      (show_treble && show_bass)
          ? StaffViewMode::GrandStaff
          : (show_treble ? StaffViewMode::TrebleOnly : StaffViewMode::BassOnly);

  const float avail_w = std::max(80.0f, ImGui::GetContentRegionAvail().x);
  const std::size_t slice_bar_count =
      (slice_end >= slice_start) ? (slice_end - slice_start + 1U) : 1U;
  const bool focus_active = focus_loop_engraving_ && (slice_bar_count <= 8U);
  const bool has_sys2 = !focus_active && (sys1_end + 1U <= slice_end);

  const auto mem_fade = engine_.config().memory_fade;
  const bool eff_show_harmony =
      (mem_fade == core::MemoryFadeLevel::HarmonyMapOnly)
          ? true
          : ((mem_fade == core::MemoryFadeLevel::BlankMemory) ? false : show_harmony_);

  StaffRenderOptions opts1{};
  opts1.key = meta.key;
  opts1.time_signature = meta.time_signature;
  opts1.view_mode = view_mode;
  if (focus_active) {
    const float rows_factor = (view_mode == StaffViewMode::GrandStaff) ? 23.0f : 14.0f;
    const float avail_h = std::max(180.0f, ImGui::GetContentRegionAvail().y - 108.0f * scale);
    const float max_by_h = std::max(14.5f, avail_h / (rows_factor * scale));
    const std::size_t vis_bars = (sys1_end >= sys1_start) ? (sys1_end - sys1_start + 1U) : 1U;
    const float max_by_w =
        std::max(14.0f, (avail_w / scale) / (12.0f * static_cast<float>(vis_bars) + 10.0f));
    const float target_space = (avail_w >= 1060.0f * scale) ? 19.5f : 17.5f;
    opts1.staff_space = std::clamp(target_space, 14.0f, std::min({21.0f, max_by_h, max_by_w}));
  } else {
    const float vp_h = ImGui::GetMainViewport()->WorkSize.y / scale;
    opts1.staff_space = (vp_h < 760.0f) ? 13.0f : 15.0f;
  }
  opts1.light_paper_theme = light_paper_theme_;
  opts1.show_fingerings = show_fingerings_;
  opts1.show_harmony_labels = eff_show_harmony;
  opts1.memory_fade = mem_fade;
  opts1.show_final_barline = !has_sys2;
  if (sys1_start == 0U) {
    opts1.tempo_marking = meta.tempo_marking;
  }
  if (measures[sys1_start].bar_number > 0U) {
    opts1.system_start_bar_number = measures[sys1_start].bar_number;
  }
  auto meter_at_bar = [&](std::size_t target_bar) noexcept {
    core::TimeSignature mtr = meta.time_signature;
    for (std::size_t b = 0; b <= target_bar && b < measures.size(); ++b) {
      if (measures[b].meter_change.has_value()) {
        mtr = *measures[b].meter_change;
      }
    }
    return mtr;
  };

  if (pb_st == core::LessonPlaybackState::Playing ||
      pb_st == core::LessonPlaybackState::DemoPlaying) {
    double prior_beats = 0.0;
    core::TimeSignature cur_meter = meter_at_bar(slice_start);
    for (std::size_t b = slice_start; b < sys1_start; ++b) {
      if (const auto& mc = measures[b].meter_change; mc.has_value()) {
        cur_meter = *mc;
      }
      const int eff_ticks = core::effective_measure_ticks(measures[b], cur_meter);
      prior_beats +=
          static_cast<double>(eff_ticks) / static_cast<double>(std::max(1, cur_meter.beat_ticks()));
    }
    opts1.playhead_beat = static_cast<float>(engine_.playhead_global_beat() - prior_beats);
  }

  const std::span<const core::LessonMeasure> sys1_slice(measures.data() + sys1_start,
                                                        sys1_end - sys1_start + 1U);
  const auto sm1 = build_lesson_staff_measures(sys1_slice, sys1_start, meter_at_bar(sys1_start),
                                               show_treble, show_bass, &fb_map);
  if (is_straight) {
    opts1.slurs = slice_system_slurs(engine_.score().slurs, sys1_start, sys1_end, sm1, show_treble,
                                     show_bass);
    opts1.pedals = slice_system_pedals(engine_.score().pedals, sys1_start, sys1_end, sm1);
    opts1.ottavas = slice_system_ottavas(engine_.score().ottavas, sys1_start, sys1_end, sm1,
                                         show_treble, show_bass);
    opts1.initial_treble_clef =
        resolve_clef_before_bar(measures, sys1_start, true, core::Clef::Treble);
    opts1.initial_bass_clef =
        resolve_clef_before_bar(measures, sys1_start, false, core::Clef::Bass);
  }

  draw_staff_canvas("##lv_sys1", smufl_font, ui_font, avail_w, sm1, opts1,
                    eff_show_harmony ? &out_hitboxes : nullptr);

  if (has_sys2) {
    ImGui::Dummy(ImVec2(0.0f, 8.0f * scale));
    section_kicker("UPCOMING");
    const std::size_t sys2_start = sys1_end + 1U;
    const std::size_t sys2_end = std::min(slice_end, sys2_start + 3U);
    const std::span<const core::LessonMeasure> sys2_slice(measures.data() + sys2_start,
                                                          sys2_end - sys2_start + 1U);
    const auto sm2 = build_lesson_staff_measures(sys2_slice, sys2_start, meter_at_bar(sys2_start),
                                                 show_treble, show_bass, nullptr);
    StaffRenderOptions opts2 = opts1;
    opts2.tempo_marking.clear();
    opts2.time_signature.reset();
    opts2.system_start_bar_number.reset();
    if (measures[sys2_start].bar_number > 0U) {
      opts2.system_start_bar_number = measures[sys2_start].bar_number;
    }
    opts2.playhead_beat.reset();
    opts2.dim_preview = true;
    opts2.show_final_barline = (sys2_end == slice_end);
    if (is_straight) {
      opts2.slurs = slice_system_slurs(engine_.score().slurs, sys2_start, sys2_end, sm2,
                                       show_treble, show_bass);
      opts2.pedals = slice_system_pedals(engine_.score().pedals, sys2_start, sys2_end, sm2);
      opts2.ottavas = slice_system_ottavas(engine_.score().ottavas, sys2_start, sys2_end, sm2,
                                           show_treble, show_bass);
      opts2.initial_treble_clef =
          resolve_clef_before_bar(measures, sys2_start, true, core::Clef::Treble);
      opts2.initial_bass_clef =
          resolve_clef_before_bar(measures, sys2_start, false, core::Clef::Bass);
    }

    draw_staff_canvas("##lv_sys2", smufl_font, ui_font, avail_w, sm2, opts2,
                      eff_show_harmony ? &out_hitboxes : nullptr);
  }
}

void LessonView::draw_focus_breadcrumb(LessonViewActions& actions) {
  const auto& cfg = engine_.config();
  const auto& phrases = engine_.phrases();
  const auto& measures = engine_.score().measures;
  if (measures.empty()) {
    return;
  }
  const bool has_scope = cfg.phrase_index.has_value() || cfg.custom_bar_range.has_value() ||
                         cfg.interleave_bar_ranges.has_value() || focus_loop_engraving_;
  if (!has_scope) {
    return;
  }

  const float scale = ImGui::GetStyle().FontScaleDpi;
  const auto& c = colors();
  ScopedFont cf(TypeStyle::Caption);

  auto crumb_btn = [&](const char* label, bool clickable) -> bool {
    if (!clickable) {
      ImGui::TextColored(c.text_primary, "%s", label);
      return false;
    }
    ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0, 0, 0, 0));
    ImGui::PushStyleColor(ImGuiCol_ButtonHovered, c.accent_soft);
    ImGui::PushStyleColor(ImGuiCol_ButtonActive, c.accent_soft);
    ImGui::PushStyleColor(ImGuiCol_Text, c.accent);
    ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, ImVec2(4.0f * scale, 1.0f * scale));
    ImGui::PushStyleVar(ImGuiStyleVar_FrameRounding, 4.0f * scale);
    const bool hit = ImGui::SmallButton(label);
    ImGui::PopStyleVar(2);
    ImGui::PopStyleColor(4);
    return hit;
  };

  if (crumb_btn("Whole##bc_whole", true)) {
    engine_.set_custom_bar_range(std::nullopt);
    engine_.set_phrase_index(std::nullopt);
    engine_.set_loop_phrase(false);
    focus_loop_engraving_ = false;
    reset_phrase();
    actions.stop_all_playback = true;
  }

  // Find containing phrase if custom bar range or phrase is active
  std::optional<std::size_t> container_phrase = cfg.phrase_index;
  if (!container_phrase.has_value() && cfg.custom_bar_range.has_value()) {
    const std::size_t s = cfg.custom_bar_range->first;
    for (std::size_t i = 0; i < phrases.size(); ++i) {
      if (s >= phrases[i].start_bar && s <= phrases[i].end_bar) {
        container_phrase = i;
        break;
      }
    }
  }

  if (container_phrase.has_value() && *container_phrase < phrases.size()) {
    const auto& ph = phrases[*container_phrase];
    ImGui::SameLine(0.0f, 4.0f * scale);
    ImGui::TextColored(c.text_tertiary, ">");
    ImGui::SameLine(0.0f, 4.0f * scale);
    const bool can_zoom_phrase = cfg.custom_bar_range.has_value();
    const std::string ph_lbl = can_zoom_phrase ? std::format("{}##bc_ph", ph.label) : ph.label;
    if (crumb_btn(ph_lbl.c_str(), can_zoom_phrase)) {
      engine_.set_custom_bar_range(std::nullopt);
      engine_.set_phrase_index(container_phrase);
      reset_phrase();
      actions.stop_all_playback = true;
    }
  }

  if (cfg.custom_bar_range.has_value()) {
    const auto [s, e] = *cfg.custom_bar_range;
    const std::uint32_t bn_s = measures[std::min(s, measures.size() - 1U)].bar_number;
    const std::uint32_t bn_e = measures[std::min(e, measures.size() - 1U)].bar_number;
    ImGui::SameLine(0.0f, 4.0f * scale);
    ImGui::TextColored(c.text_tertiary, ">");
    ImGui::SameLine(0.0f, 4.0f * scale);
    const std::string loop_lbl = (bn_s == bn_e)
                                     ? std::format("Loop (m. {})", bn_s)
                                     : std::format("Loop (mm. {}\xE2\x80\x93{})", bn_s, bn_e);
    ImGui::TextColored(c.accent, "%s", loop_lbl.c_str());
  }

  if (cfg.interleave_bar_ranges.has_value()) {
    const auto [a, b] = *cfg.interleave_bar_ranges;
    ImGui::SameLine(0.0f, 10.0f * scale);
    const std::string ab_txt =
        std::format("A/B Spot {} \xC2\xB7 mm. {}-{} \xE2\x86\x94 mm. {}-{}",
                    engine_.active_interleave_slot() == 0 ? "A" : "B",
                    measures[std::min(a.first, measures.size() - 1U)].bar_number,
                    measures[std::min(a.second, measures.size() - 1U)].bar_number,
                    measures[std::min(b.first, measures.size() - 1U)].bar_number,
                    measures[std::min(b.second, measures.size() - 1U)].bar_number);
    status_pill(ab_txt, StatusTone::Accent);
  }
  if (focus_loop_engraving_) {
    ImGui::SameLine(0.0f, 8.0f * scale);
    ImGui::TextColored(c.text_tertiary, "Focus Engraving");
  }
}

void LessonView::draw_bar_heatmap_strip(const core::LessonProgress& prog,
                                        const core::UserProfile& profile,
                                        LessonViewActions& actions) {
  const auto& measures = engine_.score().measures;
  if (measures.size() < 2U) {
    return;
  }

  const float scale = ImGui::GetStyle().FontScaleDpi;
  const auto& c = colors();
  const std::size_t n_bars = measures.size();
  const float avail_w = std::max(80.0f, ImGui::GetContentRegionAvail().x);
  const auto& phrases = engine_.phrases();
  const bool show_phrase_tags = phrases.size() > 1U;
  const float tag_band_h = show_phrase_tags ? (13.0f * scale) : 0.0f;
  const float strip_h = 26.0f * scale;
  const float total_h = tag_band_h + strip_h;

  // Build quick lookup masks for saved trouble spots & last-run error heat
  std::vector<bool> trouble_bar(n_bars, false);
  const std::string& lesson_id = engine_.score().meta.id;
  for (const auto& card : profile.trouble_spot_queue) {
    if (card.lesson_id == lesson_id) {
      const std::size_t s = std::min(card.start_bar_index, n_bars - 1U);
      const std::size_t e = std::min(card.end_bar_index, n_bars - 1U);
      for (std::size_t bi = s; bi <= e; ++bi) {
        trouble_bar[bi] = true;
      }
    }
  }
  std::vector<std::uint32_t> err_count(n_bars, 0U);
  if (last_run_summary_.has_value()) {
    for (const auto& bd : last_run_summary_->bar_diagnostics) {
      if (bd.bar_index < n_bars) {
        err_count[bd.bar_index] += bd.misses + bd.partial_hits;
      }
    }
  }

  // Header caption + tiny legend
  {
    ScopedFont cf(TypeStyle::Caption);
    ImGui::TextColored(c.text_tertiary, "BAR MAP (%zu bars \xC2\xB7 click to jump, drag to loop)",
                       n_bars);
    const float r = 4.0f * scale;
    const float swatch_w = r * 2.0f + 4.0f * scale;
    const float legend_w = (swatch_w + ImGui::CalcTextSize("Wait").x) + 10.0f * scale +
                           (swatch_w + ImGui::CalcTextSize("Slow").x) + 10.0f * scale +
                           (swatch_w + ImGui::CalcTextSize("Fluent").x);
    if (place_right_aligned_or_wrap(legend_w, 12.0f)) {
      ImDrawList* dl = ImGui::GetWindowDrawList();
      auto legend_dot = [&](const char* lbl, ImVec4 col) {
        const ImVec2 p = ImGui::GetCursorScreenPos();
        const float cy = p.y + ImGui::GetTextLineHeight() * 0.5f;
        dl->AddRectFilled(ImVec2(p.x, cy - r), ImVec2(p.x + r * 2.0f, cy + r), to_u32(col),
                          2.0f * scale);
        ImGui::Dummy(ImVec2(swatch_w, 1.0f));
        ImGui::SameLine(0.0f, 0.0f);
        ImGui::TextColored(c.text_tertiary, "%s", lbl);
      };
      legend_dot("Wait", c.accent);
      ImGui::SameLine(0.0f, 10.0f * scale);
      legend_dot("Slow", c.warning);
      ImGui::SameLine(0.0f, 10.0f * scale);
      legend_dot("Fluent", c.success);
    }
  }

  const ImVec2 full_origin = ImGui::GetCursorScreenPos();
  const ImVec2 origin(full_origin.x, full_origin.y + tag_band_h);
  ImGui::InvisibleButton("##lv_bar_heatmap", ImVec2(avail_w, total_h));
  const bool hovered = ImGui::IsItemHovered();
  const ImVec2 mouse = ImGui::GetMousePos();

  auto bar_index_at_x = [&](float x) -> std::size_t {
    const float rel = std::clamp((x - origin.x) / std::max(1.0f, avail_w), 0.0f, 0.9999f);
    return std::min(n_bars - 1U, static_cast<std::size_t>(rel * static_cast<float>(n_bars)));
  };

  if (hovered && ImGui::IsMouseClicked(ImGuiMouseButton_Left)) {
    heatmap_dragging_ = true;
    heatmap_drag_start_bar_ = bar_index_at_x(mouse.x);
    heatmap_drag_cur_bar_ = heatmap_drag_start_bar_;
  }
  if (heatmap_dragging_) {
    heatmap_drag_cur_bar_ = bar_index_at_x(mouse.x);
    if (!ImGui::IsMouseDown(ImGuiMouseButton_Left)) {
      heatmap_dragging_ = false;
      const std::size_t a = std::min(heatmap_drag_start_bar_, heatmap_drag_cur_bar_);
      const std::size_t b = std::max(heatmap_drag_start_bar_, heatmap_drag_cur_bar_);
      if (a != b) {
        engine_.set_custom_bar_range(std::pair{a, b});
        engine_.set_loop_phrase(true);
        show_post_run_coach_ = false;
        coach_focus_bar_.reset();
        last_loop_accuracy_.reset();
        actions.stop_all_playback = true;
      } else {
        // Single click: jump to phrase containing bar `a` (or isolate bar if single-phrase)
        std::optional<std::size_t> target_phrase;
        for (std::size_t pi = 0; pi < phrases.size(); ++pi) {
          if (a >= phrases[pi].start_bar && a <= phrases[pi].end_bar) {
            target_phrase = pi;
            break;
          }
        }
        if (target_phrase.has_value() && phrases.size() > 1U) {
          engine_.set_custom_bar_range(std::nullopt);
          engine_.set_phrase_index(target_phrase);
        } else {
          engine_.set_custom_bar_range(std::pair{a, std::min(n_bars - 1U, a + 3U)});
        }
        show_post_run_coach_ = false;
        coach_focus_bar_.reset();
        last_loop_accuracy_.reset();
        actions.stop_all_playback = true;
      }
    }
  }

  ImDrawList* dl = ImGui::GetWindowDrawList();
  const float gap = (n_bars <= 48U) ? (2.5f * scale) : (n_bars <= 120U ? 1.0f * scale : 0.5f);
  const float tile_w = std::max(2.0f, (avail_w - gap * static_cast<float>(n_bars - 1U)) /
                                          static_cast<float>(n_bars));
  const float radius = (tile_w >= 8.0f) ? (4.0f * scale) : (2.0f * scale);

  // Phrase tags (A / B / C) above the bar strip
  if (show_phrase_tags) {
    ScopedFont cf(TypeStyle::Caption);
    for (std::size_t pi = 0; pi < phrases.size(); ++pi) {
      const std::size_t sb = std::min(phrases[pi].start_bar, n_bars - 1U);
      const float tx = origin.x + static_cast<float>(sb) * (tile_w + gap) + 2.0f * scale;
      const char sec_ch = static_cast<char>('A' + (pi % 26U));
      const std::string tag(1U, sec_ch);
      const bool is_active_ph =
          engine_.config().phrase_index.has_value() && *engine_.config().phrase_index == pi;
      dl->AddText(ImVec2(tx, full_origin.y), to_u32(is_active_ph ? c.accent_text : c.text_tertiary),
                  tag.c_str());
    }
  }

  const std::size_t active_bar =
      std::min(n_bars - 1U, engine_.slice_start_bar() + engine_.current_bar_in_slice());
  const std::size_t slice_s = engine_.slice_start_bar();
  const std::size_t slice_e = std::min(n_bars - 1U, engine_.slice_end_bar());

  // Translucent active phrase slice backing so the active window stands out clearly
  if (slice_s <= slice_e) {
    const float sx0 = origin.x + static_cast<float>(slice_s) * (tile_w + gap) - 1.5f;
    const float sx1 = std::min(origin.x + avail_w,
                               origin.x + static_cast<float>(slice_e) * (tile_w + gap) + tile_w) +
                      1.5f;
    dl->AddRectFilled(ImVec2(sx0, origin.y + 1.0f), ImVec2(sx1, origin.y + strip_h - 1.0f),
                      with_alpha(c.accent, is_dark_theme() ? 0.14f : 0.10f), 4.5f * scale);
  }

  {
    ScopedFont cf(TypeStyle::Caption);
    for (std::size_t i = 0; i < n_bars; ++i) {
      const float x0 = origin.x + static_cast<float>(i) * (tile_w + gap);
      const float x1 = std::min(origin.x + avail_w, x0 + tile_w);
      const float y0 = origin.y + 3.0f * scale;
      const float y1 = origin.y + strip_h - 3.0f * scale;

      core::BarMasteryRecord rec{};
      if (i < prog.bar_mastery.size()) {
        rec = prog.bar_mastery[i];
      }
      auto [base_col, alpha] = [&]() -> std::pair<ImVec4, float> {
        switch (rec.level) {
        case core::BarMasteryLevel::Unplayed: {
          const ImVec4 col = is_dark_theme() ? ImVec4(1.0f, 1.0f, 1.0f, 0.10f) : c.control_bg;
          return {col, col.w};
        }
        case core::BarMasteryLevel::WaitClean:
          return {c.accent, is_dark_theme() ? 0.68f : 0.84f};
        case core::BarMasteryLevel::SlowClean:
          return {c.warning, is_dark_theme() ? 0.78f : 0.88f};
        case core::BarMasteryLevel::FluentAtTempo:
          return {c.success, is_dark_theme() ? 0.82f : 0.88f};
        }
        return {c.control_bg, c.control_bg.w};
      }();
      const bool in_slice = (i >= slice_s && i <= slice_e);
      if (!in_slice) {
        alpha *= (rec.level == core::BarMasteryLevel::Unplayed) ? 0.85f : 0.72f;
      }
      dl->AddRectFilled(ImVec2(x0, y0), ImVec2(x1, y1), with_alpha(base_col, alpha), radius);
      if (i == active_bar) {
        dl->AddRect(ImVec2(x0, y0), ImVec2(x1, y1), to_u32(c.accent), radius, 0, 2.0f * scale);
      } else if (tile_w >= 8.0f) {
        dl->AddRect(ImVec2(x0, y0), ImVec2(x1, y1), to_u32(c.hairline), radius, 0, 1.0f);
      }
      // Post-run error-heat crimson underline
      if (err_count[i] > 0U) {
        dl->AddRectFilled(ImVec2(x0 + 1.0f, y1 - 2.6f * scale), ImVec2(x1 - 1.0f, y1),
                          to_u32(c.danger), 1.5f * scale);
      }
      // Saved trouble-spot amber dot at top-right of tile
      if (trouble_bar[i]) {
        const float dot_r = std::clamp(tile_w * 0.16f, 2.0f * scale, 3.0f * scale);
        dl->AddCircleFilled(ImVec2(x1 - dot_r - 1.5f * scale, y0 + dot_r + 1.0f * scale), dot_r,
                            to_u32(c.warning), 10);
      }
      // Bar number inside wide tiles (explicit Caption font)
      if (tile_w >= 22.0f * scale && n_bars <= 32U) {
        const std::string bn = std::to_string(measures[i].bar_number);
        const ImVec2 tsz = ImGui::CalcTextSize(bn.c_str());
        const ImVec4 txt_col =
            (rec.level == core::BarMasteryLevel::Unplayed) ? c.text_secondary : c.text_on_accent;
        dl->AddText(ImVec2(x0 + (x1 - x0 - tsz.x) * 0.5f, y0 + (y1 - y0 - tsz.y) * 0.5f),
                    to_u32(txt_col), bn.c_str());
      }
    }
  }

  // Subtle phrase dividers
  for (std::size_t pi = 1U; pi < phrases.size(); ++pi) {
    const std::size_t b = phrases[pi].start_bar;
    if (b > 0U && b < n_bars) {
      const float dx = origin.x + static_cast<float>(b) * (tile_w + gap) - gap * 0.5f;
      dl->AddLine(ImVec2(dx, origin.y + 1.0f), ImVec2(dx, origin.y + strip_h - 1.0f),
                  to_u32(c.hairline_strong), 1.5f * scale);
    }
  }

  // Translucent loop bracket (active custom_bar_range or live drag selection)
  std::optional<std::pair<std::size_t, std::size_t>> bracket_range;
  if (heatmap_dragging_) {
    bracket_range = std::pair{std::min(heatmap_drag_start_bar_, heatmap_drag_cur_bar_),
                              std::max(heatmap_drag_start_bar_, heatmap_drag_cur_bar_)};
  } else if (engine_.config().custom_bar_range.has_value()) {
    bracket_range = engine_.config().custom_bar_range;
  }
  if (bracket_range.has_value()) {
    const std::size_t ba = std::min(bracket_range->first, n_bars - 1U);
    const std::size_t bb = std::min(bracket_range->second, n_bars - 1U);
    const float bx0 = origin.x + static_cast<float>(ba) * (tile_w + gap) - 1.0f;
    const float bx1 =
        std::min(origin.x + avail_w, origin.x + static_cast<float>(bb) * (tile_w + gap) + tile_w) +
        1.0f;
    dl->AddRectFilled(ImVec2(bx0, origin.y), ImVec2(bx1, origin.y + strip_h),
                      with_alpha(c.accent, 0.22f), 5.0f * scale);
    dl->AddRect(ImVec2(bx0, origin.y), ImVec2(bx1, origin.y + strip_h), to_u32(c.accent),
                5.0f * scale, 0, 2.0f * scale);
  }

  if (hovered) {
    ImGui::SetMouseCursor(ImGuiMouseCursor_Hand);
    const std::size_t hb = bar_index_at_x(mouse.x);
    core::BarMasteryRecord rec{};
    if (hb < prog.bar_mastery.size()) {
      rec = prog.bar_mastery[hb];
    }
    const char* lvl_str = [&]() noexcept -> const char* {
      switch (rec.level) {
      case core::BarMasteryLevel::Unplayed:
        return "Unplayed";
      case core::BarMasteryLevel::WaitClean:
        return "Wait-Cleared";
      case core::BarMasteryLevel::SlowClean:
        return "Slow Clean";
      case core::BarMasteryLevel::FluentAtTempo:
        return "Fluent at Tempo";
      }
      return "Unplayed";
    }();
    std::string extra;
    if (trouble_bar[hb]) {
      extra += " \xC2\xB7 Saved focus spot";
    }
    if (err_count[hb] > 0U) {
      extra += std::format(" \xC2\xB7 {} missed last run", err_count[hb]);
    }
    if (rec.best_clean_bpm > 0.0) {
      ImGui::SetTooltip("Bar %u \xC2\xB7 Best clean: %.0f BPM \xC2\xB7 %s%s",
                        measures[hb].bar_number, rec.best_clean_bpm, lvl_str, extra.c_str());
    } else {
      ImGui::SetTooltip("Bar %u \xC2\xB7 %s%s (Click to jump \xC2\xB7 Drag to loop)",
                        measures[hb].bar_number, lvl_str, extra.c_str());
    }
  }
}

void LessonView::draw_pull_lenses_strip(const core::UserProfile& profile,
                                        LessonViewActions& actions) {
  const auto& meta = engine_.score().meta;
  const auto& measures = engine_.score().measures;
  if (measures.empty()) {
    return;
  }

  const auto& c = colors();
  const std::string key_name = core::format_key_name(meta.key);

  // Gather saved trouble spots for this active piece
  std::vector<const core::TroubleSpotCard*> piece_spots;
  for (const auto& card : profile.trouble_spot_queue) {
    if (card.lesson_id == meta.id) {
      piece_spots.push_back(&card);
    }
  }

  const std::size_t flash_start = engine_.config().custom_bar_range.has_value()
                                      ? engine_.config().custom_bar_range->first
                                      : (!piece_spots.empty() ? piece_spots.front()->start_bar_index
                                                              : engine_.slice_start_bar());
  const std::size_t flash_end =
      engine_.config().custom_bar_range.has_value()
          ? engine_.config().custom_bar_range->second
          : (!piece_spots.empty() ? piece_spots.front()->end_bar_index : engine_.slice_end_bar());

  ImGui::PushStyleVar(ImGuiStyleVar_Alpha, ImGui::GetStyle().Alpha * dock_alpha_);
  begin_card("##lv_pull_lenses", {}, 6.0f, 10.0f, true);
  const float lens_h = 26.0f * ImGui::GetStyle().FontScaleDpi;
  {
    ScopedFont cf(TypeStyle::Caption);
    const ImVec2 lsz = ImGui::CalcTextSize("LENSES");
    const ImVec2 lp = ImGui::GetCursorScreenPos();
    ImGui::Dummy(ImVec2(lsz.x, lens_h));
    ImGui::GetWindowDrawList()->AddText(ImVec2(lp.x, std::round(lp.y + (lens_h - lsz.y) * 0.5f)),
                                        to_u32(c.text_tertiary), "LENSES");
  }

  // 1. 90s {Key} Warm-Up
  const std::string wu_lbl = std::format("90s {} Warm-Up##pl_wu", key_name);
  (void)same_line_or_wrap(
      measure_pill_button(wu_lbl.c_str(), ButtonTone::Secondary, IconId::Flame, 0.0f, true), 8.0f);
  if (pill_button(wu_lbl.c_str(), ButtonTone::Secondary, IconId::Flame, 26.0f, 0.0f, true)) {
    actions.pull_piece_warmup = true;
  }
  if (ImGui::IsItemHovered()) {
    ImGui::SetTooltip("1-octave scale, arpeggio & cadence in %s without changing your Weekly Key",
                      key_name.c_str());
  }

  // 2. Drill Missed Shapes (30s)
  const bool highlight_shapes =
      !piece_spots.empty() || engine_.config().custom_bar_range.has_value();
  const ButtonTone shapes_tone = highlight_shapes ? ButtonTone::SoftAccent : ButtonTone::Secondary;
  (void)same_line_or_wrap(measure_pill_button("Drill Missed Shapes (30s)##pl_fc", shapes_tone,
                                              IconId::Bolt, 0.0f, true),
                          8.0f);
  if (pill_button("Drill Missed Shapes (30s)##pl_fc", shapes_tone, IconId::Bolt, 26.0f, 0.0f,
                  true)) {
    actions.pull_piece_flashcards = std::pair{flash_start, flash_end};
  }
  if (ImGui::IsItemHovered()) {
    ImGui::SetTooltip("Seed a 30-second reading drill from Bars %zu\xE2\x80\x93%zu of this piece",
                      flash_start + 1U, flash_end + 1U);
  }

  // 3. Sight-Read in {Key}
  const std::string sr_lbl = std::format("Sight-Read in {}##pl_et", key_name);
  (void)same_line_or_wrap(
      measure_pill_button(sr_lbl.c_str(), ButtonTone::Secondary, IconId::MusicNote, 0.0f, true),
      8.0f);
  if (pill_button(sr_lbl.c_str(), ButtonTone::Secondary, IconId::MusicNote, 26.0f, 0.0f, true)) {
    actions.pull_piece_etude = true;
  }
  if (ImGui::IsItemHovered()) {
    ImGui::SetTooltip("8-bar sight-reading etude matching %s and %d/%d meter", key_name.c_str(),
                      meta.time_signature.numerator, meta.time_signature.denominator);
  }

  // 4. Rhythm Tap Drill (matched to piece meter/tier)
  const std::string rec_rhy = core::recommended_rhythm_preset_for_score(engine_.score());
  (void)same_line_or_wrap(measure_pill_button("Rhythm Tap##pl_rhy", ButtonTone::Secondary,
                                              IconId::Metronome, 0.0f, true),
                          8.0f);
  if (pill_button("Rhythm Tap##pl_rhy", ButtonTone::Secondary, IconId::Metronome, 26.0f, 0.0f,
                  true)) {
    actions.pull_rhythm_preset = rec_rhy;
  }
  if (ImGui::IsItemHovered()) {
    ImGui::SetTooltip("Tap this piece's rhythm pulse cleanly before playing notes");
  }

  // 5. Harmony Lab (transposed to this piece's key)
  const std::string rec_harm = core::recommended_harmony_preset_for_score(engine_.score());
  const std::string hl_lbl = std::format("Harmony ({})##pl_hl", key_name);
  (void)same_line_or_wrap(
      measure_pill_button(hl_lbl.c_str(), ButtonTone::Secondary, IconId::Sparkles, 0.0f, true),
      8.0f);
  if (pill_button(hl_lbl.c_str(), ButtonTone::Secondary, IconId::Sparkles, 26.0f, 0.0f, true)) {
    actions.pull_harmony_preset = rec_harm;
  }
  if (ImGui::IsItemHovered()) {
    ImGui::SetTooltip("Practice this piece's harmonic cadence transposed to %s", key_name.c_str());
  }

  // 6. Technique Checkpoint tip (on demand)
  const std::string rec_cp = core::recommended_checkpoint_for_score(engine_.score());
  if (!rec_cp.empty()) {
    (void)same_line_or_wrap(
        measure_pill_button("Technique Tip##pl_cp", ButtonTone::Secondary, IconId::Eye, 0.0f, true),
        8.0f);
    if (pill_button("Technique Tip##pl_cp", ButtonTone::Secondary, IconId::Eye, 26.0f, 0.0f,
                    true)) {
      actions.open_technique_checkpoint = rec_cp;
    }
    if (ImGui::IsItemHovered()) {
      ImGui::SetTooltip("Open the matching physical technique cue card for this piece");
    }
  }

  // 7. Ear / Audiation (Veiled recall toggle)
  const bool ear_recall_on =
      (engine_.config().memory_fade == core::MemoryFadeLevel::HarmonyMapOnly);
  const char* ear_lbl = ear_recall_on ? "Show Score##pl_ear" : "Ear / Audiation##pl_ear";
  const ButtonTone ear_tone = ear_recall_on ? ButtonTone::SoftAccent : ButtonTone::Secondary;
  (void)same_line_or_wrap(measure_pill_button(ear_lbl, ear_tone, IconId::Headphones, 0.0f, true),
                          8.0f);
  if (pill_button(ear_lbl, ear_tone, IconId::Headphones, 26.0f, 0.0f, true)) {
    if (ear_recall_on) {
      engine_.set_memory_fade(core::MemoryFadeLevel::FullScore);
    } else {
      engine_.set_memory_fade(core::MemoryFadeLevel::HarmonyMapOnly);
      actions.trigger_demo_playback = true;
    }
  }
  if (ImGui::IsItemHovered()) {
    ImGui::SetTooltip("Hear the phrase and play back with veiled staff notes");
  }

  // 5. Alternate 2 Focus Spots (when >= 2 saved trouble spots exist for this piece)
  if (piece_spots.size() >= 2U) {
    const bool interleaving = engine_.config().interleave_bar_ranges.has_value();
    const char* ab_lbl =
        interleaving ? "Stop A/B Alternate##pl_ab" : "Alternate 2 Focus Spots##pl_ab";
    const ButtonTone ab_tone = interleaving ? ButtonTone::SoftAccent : ButtonTone::Secondary;
    (void)same_line_or_wrap(measure_pill_button(ab_lbl, ab_tone, IconId::Repeat, 0.0f, true), 8.0f);
    if (pill_button(ab_lbl, ab_tone, IconId::Repeat, 26.0f, 0.0f, true)) {
      if (interleaving) {
        engine_.set_interleave_bar_ranges(std::nullopt);
      } else {
        engine_.set_interleave_bar_ranges(std::pair{
            std::pair{piece_spots[0]->start_bar_index, piece_spots[0]->end_bar_index},
            std::pair{piece_spots[1]->start_bar_index, piece_spots[1]->end_bar_index},
        });
        show_post_run_coach_ = false;
        coach_focus_bar_.reset();
        actions.stop_all_playback = true;
      }
    }
    if (ImGui::IsItemHovered()) {
      ImGui::SetTooltip("Alternate between 2 trouble spots every 2 clean looped passes");
    }
  }

  end_card();
  ImGui::PopStyleVar();
}

void LessonView::draw_harmony_popover(LessonViewActions& actions) {
  if (!active_harmony_explanation_.has_value()) {
    return;
  }
  const auto& c = colors();
  const float scale = ImGui::GetStyle().FontScaleDpi;
  const ImGuiViewport* vp = ImGui::GetMainViewport();
  const float est_w = std::min(430.0f * scale, vp->WorkSize.x - 24.0f * scale);
  const float est_h = 260.0f * scale;
  const float px = std::clamp(popover_anchor_x_, vp->WorkPos.x + 12.0f * scale,
                              std::max(vp->WorkPos.x + 12.0f * scale,
                                       vp->WorkPos.x + vp->WorkSize.x - est_w - 12.0f * scale));
  const float py = std::clamp(popover_anchor_y_, vp->WorkPos.y + 12.0f * scale,
                              std::max(vp->WorkPos.y + 12.0f * scale,
                                       vp->WorkPos.y + vp->WorkSize.y - est_h - 12.0f * scale));

  ImGui::SetNextWindowPos(ImVec2(px, py), ImGuiCond_Always);
  ImGui::SetNextWindowSize(ImVec2(est_w, 0.0f), ImGuiCond_Always);
  ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(16.0f * scale, 14.0f * scale));
  ImGui::PushStyleVar(ImGuiStyleVar_PopupRounding, 14.0f * scale);
  ImGui::PushStyleColor(ImGuiCol_PopupBg, c.card_elevated_bg);
  ImGui::PushStyleColor(ImGuiCol_Border, c.hairline_strong);
  if (ImGui::BeginPopup("##lv_harmony_popover")) {
    const auto& exp = *active_harmony_explanation_;
    ImGui::PushTextWrapPos(ImGui::GetCursorPosX() + est_w - 32.0f * scale);

    StatusTone fn_tone = StatusTone::Accent;
    switch (exp.function) {
    case core::HarmonicFunction::Tonic:
      fn_tone = StatusTone::Success;
      break;
    case core::HarmonicFunction::Predominant:
      fn_tone = StatusTone::Accent;
      break;
    case core::HarmonicFunction::Dominant:
      fn_tone = StatusTone::Warning;
      break;
    case core::HarmonicFunction::Chromatic:
      fn_tone = StatusTone::Accent;
      break;
    }

    status_pill(exp.function_label, fn_tone, IconId::None, true);
    if (!exp.chord_symbol.empty()) {
      ImGui::SameLine(0.0f, 8.0f * scale);
      status_pill(exp.chord_symbol, StatusTone::Neutral);
    }
    vspace(4.0f);
    {
      ScopedFont hf(TypeStyle::Headline);
      ImGui::TextWrapped("%s", exp.title.c_str());
    }
    if (!exp.spelled_notes.empty()) {
      ScopedFont cf(TypeStyle::Subheadline);
      text_wrapped_colored(c.text_secondary, std::format("Notes: {}", exp.spelled_notes));
    }

    hairline_separator(6.0f);
    {
      ScopedFont bf(TypeStyle::Body);
      ImGui::TextWrapped("%s", exp.explanation.c_str());
    }

    // Interactive chord voicing mini-keyboard (click any key to hear it)
    const float pop_inner_w = std::max(120.0f * scale, est_w - 32.0f * scale);
    const auto& key = engine_.score().meta.key;
    const auto chord_pitches = core::chord_symbol_voicing_pitches(exp.chord_symbol, key);
    if (!chord_pitches.empty()) {
      vspace(6.0f);
      const auto [min_it, max_it] = std::ranges::minmax_element(chord_pitches);
      const int min_oct = std::clamp((static_cast<int>(*min_it) / 12) - 1, 2, 4);
      const int max_oct = std::clamp((static_cast<int>(*max_it) / 12) - 1, min_oct + 1, 5);
      const MiniKeyboardSpec kb_spec{
          .start_octave = min_oct,
          .octaves = std::clamp(max_oct - min_oct + 1, 2, 2),
          .target_notes = std::span<const core::MidiPitch>(chord_pitches),
          .bass_midi = *min_it,
          .show_b_and_black_labels = true,
      };
      if (const auto clicked_midi =
              draw_interactive_mini_keyboard("##lv_hpop_kb", pop_inner_w, 68.0f * scale, kb_spec);
          clicked_midi.has_value()) {
        actions.preview_playback_notes = {core::LessonPlaybackNote{
            .midi = *clicked_midi,
            .velocity = 84,
            .start_ms = 0.0,
            .duration_ms = 550.0,
            .channel = 0,
        }};
      }
    }

    if (!exp.resolution_caption.empty()) {
      vspace(6.0f);
      std::vector<std::string> path_chords;
      {
        const std::string_view src(exp.resolution_caption);
        std::size_t pos = 0U;
        while (pos < src.size()) {
          std::size_t sep = src.find("->", pos);
          std::size_t sep_len = 2U;
          if (const std::size_t uni = src.find("\xE2\x86\x92", pos);
              uni != std::string_view::npos && (sep == std::string_view::npos || uni < sep)) {
            sep = uni;
            sep_len = 3U;
          }
          std::string_view tok =
              (sep == std::string_view::npos) ? src.substr(pos) : src.substr(pos, sep - pos);
          while (!tok.empty() && tok.front() == ' ') {
            tok.remove_prefix(1U);
          }
          while (!tok.empty() && tok.back() == ' ') {
            tok.remove_suffix(1U);
          }
          if (!tok.empty()) {
            path_chords.emplace_back(tok);
          }
          if (sep == std::string_view::npos) {
            break;
          }
          pos = sep + sep_len;
        }
      }
      if (path_chords.size() >= 2U) {
        if (const auto clicked_ch =
                draw_harmonic_arc_strip("##lv_hpop_arc", pop_inner_w, path_chords, key, 0U);
            clicked_ch.has_value() && *clicked_ch < path_chords.size()) {
          const std::span<const std::string> one_chord(&path_chords[*clicked_ch], 1U);
          actions.preview_playback_notes =
              core::build_chord_sequence_preview(one_chord, key, 800.0);
        }
      } else {
        ScopedFont sf(TypeStyle::Subheadline);
        text_wrapped_colored(
            c.indigo, std::format("Typical path: {}", prettify_arrows(exp.resolution_caption)));
      }
    }

    ImGui::Dummy(ImVec2(0.0f, 8.0f * scale));
    if (!exp.preview_notes.empty()) {
      if (pill_button("Play Chord & Resolution##lv_hpop_play", ButtonTone::SoftAccent,
                      IconId::VolumeOn, 30.0f, 0.0f, true)) {
        actions.preview_playback_notes = exp.preview_notes;
      }
      (void)same_line_or_wrap(measure_pill_button("Close##lv_hpop_close", ButtonTone::Secondary,
                                                  IconId::None, 76.0f, true),
                              8.0f);
    }
    if (pill_button("Close##lv_hpop_close", ButtonTone::Secondary, IconId::None, 30.0f, 76.0f,
                    true)) {
      active_harmony_explanation_.reset();
      ImGui::CloseCurrentPopup();
    }

    ImGui::PopTextWrapPos();
    ImGui::EndPopup();
  } else {
    active_harmony_explanation_.reset();
  }
  ImGui::PopStyleColor(2);
  ImGui::PopStyleVar(2);
}

LessonViewActions LessonView::draw(ImFont* smufl_font, ImFont* ui_font,
                                   const core::LessonLibrary& library, core::UserProfile& profile,
                                   std::int64_t today_epoch_day) {
  LessonViewActions actions{};
  const float scale = ImGui::GetStyle().FontScaleDpi;
  const auto& meta = engine_.score().meta;
  const auto prog_it = profile.lesson_progress.find(meta.id);
  const core::LessonProgress prog =
      (prog_it != profile.lesson_progress.end()) ? prog_it->second : core::LessonProgress{};

  bool open_settings = pending_open_settings_;
  pending_open_settings_ = false;
  if (open_settings) {
    studio_tools_open_ = true;
  }
  const bool guided_chrome = !studio_tools_open_;
  if (guided_chrome) {
    draw_guided_header(profile, actions);
  } else {
    draw_top_strip(library, prog, profile, today_epoch_day, actions, open_settings);
  }
  ImGui::Dummy(ImVec2(0.0f, 2.0f * scale));

  if (active_tab_ == LessonViewTab::Learn) {
    const auto brief_act = draw_lesson_brief(engine_.score(), prog.brief_read);
    if (!brief_act.preview_playback_notes.empty()) {
      actions.preview_playback_notes = brief_act.preview_playback_notes;
    }
    if (brief_act.open_tier_guide && meta.tier > 0U) {
      curriculum_modal_.open_chapter_guide(meta.tier);
    }
    if (brief_act.pull_rhythm_preset.has_value()) {
      actions.pull_rhythm_preset = brief_act.pull_rhythm_preset;
    }
    if (brief_act.pull_harmony_preset.has_value()) {
      actions.pull_harmony_preset = brief_act.pull_harmony_preset;
    }
    if (brief_act.open_technique_checkpoint.has_value()) {
      actions.open_technique_checkpoint = brief_act.open_technique_checkpoint;
    }
    if (brief_act.jump_to_phrase_index.has_value() &&
        *brief_act.jump_to_phrase_index < engine_.phrases().size()) {
      engine_.set_custom_bar_range(std::nullopt);
      engine_.set_phrase_index(brief_act.jump_to_phrase_index);
      show_post_run_coach_ = false;
      coach_focus_bar_.reset();
      start_practicing(profile, actions);
    } else if (brief_act.start_practicing) {
      start_practicing(profile, actions);
    }
  } else {
    if (pending_mastery_self_check_) {
      draw_mastery_self_check(profile, today_epoch_day, actions);
      ImGui::Dummy(ImVec2(0.0f, 4.0f * scale));
    } else if (show_post_run_coach_) {
      draw_result(library, prog, profile, today_epoch_day, actions);
    } else if (guided_chrome) {
      draw_guided_prompt(actions);
    } else {
      if (!engine_.config().custom_bar_range.has_value()) {
        const auto due_spots =
            core::due_trouble_spot_indices(profile.trouble_spot_queue, today_epoch_day);
        std::optional<std::size_t> local_spot_idx;
        for (const std::size_t q_idx : due_spots) {
          if (profile.trouble_spot_queue[q_idx].lesson_id == meta.id) {
            local_spot_idx = q_idx;
            break;
          }
        }
        if (local_spot_idx.has_value()) {
          const std::size_t q_idx = *local_spot_idx;
          const auto& card = profile.trouble_spot_queue[q_idx];
          const std::string bar_txt =
              format_bar_range(static_cast<std::uint32_t>(card.start_bar_index + 1U),
                               static_cast<std::uint32_t>(card.end_bar_index + 1U));
          begin_card("##lv_due_ts_cue", {}, 8.0f, 10.0f, true);
          const float ts_y = ImGui::GetCursorPosY();
          const float ts_h = 26.0f * scale;
          ImGui::SetCursorPosY(ts_y + std::max(0.0f, (ts_h - status_pill_height()) * 0.5f));
          status_pill("Focus Spot", StatusTone::Warning);
          ImGui::SameLine(0.0f, 8.0f * scale);
          {
            ScopedFont sf(TypeStyle::Subheadline);
            ImGui::SetCursorPosY(ts_y + std::max(0.0f, (ts_h - ImGui::GetTextLineHeight()) * 0.5f));
            ImGui::Text(
                "%s  \xC2\xB7  %.0f / %.0f BPM", bar_txt.c_str(),
                card.current_clean_bpm >= 40.0
                    ? card.current_clean_bpm
                    : core::compute_ladder_bpm(card.target_bpm, core::TempoLadderStep::Slow60),
                card.target_bpm);
          }
          if (same_line_or_wrap(measure_pill_button("Drill Now##lv_ts_drill",
                                                    ButtonTone::SoftAccent, IconId::Repeat, 0.0f,
                                                    true),
                                10.0f)) {
            ImGui::SetCursorPosY(ts_y);
          }
          if (pill_button("Drill Now##lv_ts_drill", ButtonTone::SoftAccent, IconId::Repeat, 26.0f,
                          0.0f, true)) {
            actions.launch_trouble_spot_index = q_idx;
          }
          end_card();
          ImGui::Dummy(ImVec2(0.0f, 4.0f * scale));
        }
      }
      draw_practice_prompt(prog, actions, open_settings);
    }
    if (take_state_.has_active_take || take_state_.is_replaying_take) {
      ImGui::Dummy(ImVec2(0.0f, 4.0f * scale));
      draw_listen_back_bar(actions);
    }
    ImGui::Dummy(ImVec2(0.0f, 2.0f * scale));

    if (!guided_chrome) {
      draw_focus_breadcrumb(actions);
    }

    std::vector<StaffHarmonicHitbox> hitboxes;
    draw_staff_systems(smufl_font, ui_font, hitboxes);
    const float staff_card_bottom_y = ImGui::GetItemRectMax().y;
    if (!guided_chrome) {
      ImGui::Dummy(ImVec2(0.0f, 4.0f * scale));
      draw_bar_heatmap_strip(prog, profile, actions);
      ImGui::Dummy(ImVec2(0.0f, 4.0f * scale));
      draw_pull_lenses_strip(profile, actions);
      if (show_harmony_ && !hitboxes.empty()) {
        ScopedFont cf(TypeStyle::Caption);
        text_wrapped_colored(colors().text_tertiary,
                             "Tip: click any chord or Roman numeral to hear and explain it");
      }
    } else if (engine_.score().measures.size() >= 8U) {
      // Compact 8px read-only bar progress strip in Simple View for multi-phrase pieces
      const std::size_t total_b = engine_.score().measures.size();
      const std::size_t cur_b =
          std::min(total_b - 1U, engine_.slice_start_bar() + engine_.current_bar_in_slice());
      const float frac = static_cast<float>(cur_b + 1U) / static_cast<float>(total_b);
      vspace(6.0f);
      const float pw = std::max(80.0f, ImGui::GetContentRegionAvail().x);
      progress_bar_capsule(frac, ImVec2(pw, 8.0f * scale), colors().accent);
      if (ImGui::IsItemHovered()) {
        ImGui::SetTooltip("Bar %u of %zu", engine_.score().measures[cur_b].bar_number, total_b);
      }
    }

    const bool can_trigger_hitbox =
        !curriculum_modal_.is_open() && !import_modal_.is_open() && !hitboxes.empty();
    if (can_trigger_hitbox && pending_cli_popover_idx_.has_value()) {
      const std::size_t idx = std::min(*pending_cli_popover_idx_, hitboxes.size() - 1U);
      const auto& hb = hitboxes[idx];
      pending_cli_popover_idx_.reset();
      active_harmony_explanation_ =
          core::explain_harmony(hb.roman_numeral, hb.chord_symbol, meta.key);
      popover_anchor_x_ = hb.min.x;
      popover_anchor_y_ = std::max(hb.max.y + 8.0f * scale, staff_card_bottom_y + 10.0f * scale);
      ImGui::OpenPopup("##lv_harmony_popover");
    } else if (can_trigger_hitbox && !ImGui::IsPopupOpen(nullptr, ImGuiPopupFlags_AnyPopupId)) {
      for (const auto& hb : hitboxes) {
        if (ImGui::IsMouseHoveringRect(hb.min, hb.max)) {
          ImGui::SetMouseCursor(ImGuiMouseCursor_Hand);
          if (ImGui::IsMouseClicked(ImGuiMouseButton_Left)) {
            active_harmony_explanation_ =
                core::explain_harmony(hb.roman_numeral, hb.chord_symbol, meta.key);
            popover_anchor_x_ = hb.min.x;
            popover_anchor_y_ =
                std::max(hb.max.y + 8.0f * scale, staff_card_bottom_y + 10.0f * scale);
            ImGui::OpenPopup("##lv_harmony_popover");
            break;
          }
        }
      }
    }
    draw_harmony_popover(actions);
  }

  if (open_settings) {
    ImGui::OpenPopup("##lesson_settings_pop");
  }
  const ImGuiViewport* vp = ImGui::GetMainViewport();
  const float settings_w = std::min(436.0f * scale, vp->WorkSize.x - 16.0f * scale);
  if (has_settings_anchor_) {
    const float sx =
        std::clamp(settings_anchor_x_ - settings_w, vp->WorkPos.x + 8.0f * scale,
                   std::max(vp->WorkPos.x + 8.0f * scale,
                            vp->WorkPos.x + vp->WorkSize.x - settings_w - 8.0f * scale));
    const float sy = std::clamp(
        settings_anchor_y_, vp->WorkPos.y + 8.0f * scale,
        std::max(vp->WorkPos.y + 8.0f * scale, vp->WorkPos.y + vp->WorkSize.y - 160.0f * scale));
    ImGui::SetNextWindowPos(ImVec2(sx, sy), ImGuiCond_Appearing);
  }
  ImGui::SetNextWindowSizeConstraints({settings_w, 0.0f}, {settings_w, vp->WorkSize.y * 0.83f});
  if (ImGui::BeginPopup("##lesson_settings_pop")) {
    const auto& c = colors();
    auto& progress = profile.lesson_progress[meta.id];
    draw_practice_settings(progress, actions);
    hairline_separator(6.0f);
    section_kicker("DISPLAY & PREFERENCES");
    if (settings_toggle_row("Finger numbers", "##fing",
                            &profile.preferences.lesson_show_fingerings)) {
      show_fingerings_ = profile.preferences.lesson_show_fingerings;
      actions.profile_dirty = true;
    }
    if (settings_toggle_row("Chord and Roman numeral labels", "##harm",
                            &profile.preferences.lesson_show_harmony)) {
      show_harmony_ = profile.preferences.lesson_show_harmony;
      actions.profile_dirty = true;
    }
    if (settings_toggle_row("Light staff paper", "##paper",
                            &profile.preferences.light_paper_staff)) {
      light_paper_theme_ = profile.preferences.light_paper_staff;
      actions.profile_dirty = true;
    }
    if (settings_toggle_row("Metronome", "##met", &metronome_enabled_, nullptr, "F#7")) {
      profile.preferences.metronome_enabled = metronome_enabled_;
      actions.profile_dirty = true;
    }

    hairline_separator(6.0f);
    section_kicker("LESSON PROGRESS");
    const auto summary = core::summarize_lesson_progress(engine_.score(), progress);
    status_pill(summary.milestone_label,
                summary.milestone_index == 4U ? StatusTone::Success : StatusTone::Accent,
                IconId::None, true);
    {
      ScopedFont sf(TypeStyle::Subheadline);
      if (!meta.is_imported && !meta.theory.concept_title.empty()) {
        ImGui::TextColored(summary.brief_done ? c.success_text : c.text_secondary, "Brief: %s",
                           summary.brief_done ? "Read" : "Unread");
      }
      if (summary.skeleton_applicable) {
        ImGui::TextColored(summary.skeleton_done ? c.success_text : c.text_secondary,
                           "Chord Map: %s", summary.skeleton_done ? "Cleared (>=85%)" : "Optional");
      }
      ImGui::TextColored(
          (summary.phrases_total > 0U && summary.phrases_cleared >= summary.phrases_total)
              ? c.success_text
              : c.text_secondary,
          "Phrases: %zu / %zu cleared", summary.phrases_cleared, summary.phrases_total);
      ImGui::TextColored(summary.ladder_cleared >= 3U ? c.success_text : c.text_secondary,
                         "Tempo ladder: 60%% %s \xC2\xB7 80%% %s \xC2\xB7 100%% %s",
                         progress.ladder_60_clean ? "ok" : "\xE2\x80\x94",
                         progress.ladder_80_clean ? "ok" : "\xE2\x80\x94",
                         progress.ladder_100_clean ? "ok" : "\xE2\x80\x94");
      if (progress.best_accuracy > 0.0) {
        ImGui::TextColored(c.text_secondary, "Best: %.0f%% accuracy%s",
                           progress.best_accuracy * 100.0,
                           progress.best_clean_bpm > 0.0
                               ? std::format(" · {:.0f} BPM clean", progress.best_clean_bpm).c_str()
                               : "");
      } else {
        ImGui::TextColored(c.text_tertiary, "No completed run recorded yet");
      }
    }
    draw_review_enrollment(progress, actions);
    if (progress.status != core::LessonMasteryStatus::Mastered &&
        pill_button("Mark lesson as mastered", ButtonTone::Secondary, IconId::Check)) {
      progress.status = core::LessonMasteryStatus::Mastered;
      progress.ladder_100_clean = true;
      if (progress.review_due_epoch_day == 0) {
        core::rate_guided_revision(progress, core::SrsRating::Good, today_epoch_day);
      }
      reset_phrase();
      just_mastered_banner_ = true;
      show_post_run_coach_ = true;
      last_run_summary_.reset();
      actions.stop_all_playback = true;
      actions.profile_dirty = true;
      ImGui::CloseCurrentPopup();
    }
    ImGui::EndPopup();
  }

  const auto cm_act =
      curriculum_modal_.draw(library, profile, meta.id, today_epoch_day,
                             import_modal_.mutable_error(), import_modal_.is_open());
  if (cm_act.select_lesson_id.has_value()) {
    actions.select_lesson_id = cm_act.select_lesson_id;
  }
  if (cm_act.edit_imported_lesson.has_value()) {
    import_modal_.open_edit(*cm_act.edit_imported_lesson);
  }
  if (cm_act.delete_imported_lesson_id.has_value()) {
    actions.delete_imported_lesson_id = cm_act.delete_imported_lesson_id;
  }
  if (cm_act.request_import_file_dialog) {
    actions.request_import_file_dialog = true;
  }
  if (!cm_act.preview_playback_notes.empty()) {
    actions.preview_playback_notes = cm_act.preview_playback_notes;
  }

  if (const auto saved_score = import_modal_.draw(); saved_score.has_value()) {
    actions.save_imported_lesson = *saved_score;
    curriculum_modal_.close();
  }
  if (pending_memory_srs_review_.has_value()) {
    actions.completed_memory_srs_review = pending_memory_srs_review_;
    pending_memory_srs_review_.reset();
  }
  return actions;
}

std::string_view LessonView::last_musicality_highlight() const noexcept {
  if (!last_run_summary_.has_value()) {
    return {};
  }
  const auto& m = last_run_summary_->musicality;
  if (m.voicing_available && m.voicing_balanced) {
    return "Melody voicing balanced over left hand";
  }
  if (m.pedal_available && m.pedal_clean_rate >= 0.85) {
    return "Clean damper pedal lifts on harmony changes";
  }
  if (m.evenness_available && m.ioi_evenness_score >= 0.85) {
    return "Even rhythmic pulse across subdivisions";
  }
  if (m.dynamics_available && m.dynamic_contrast_ok) {
    return "Expressive dynamic contrast";
  }
  return {};
}

} // namespace selfano::ui
