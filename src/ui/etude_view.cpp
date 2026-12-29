#include "ui/etude_view.hpp"

#include "core/etude_engine.hpp"
#include "core/key_signature.hpp"
#include "core/lesson_score.hpp"
#include "core/sight_reading_corpus.hpp"
#include "core/weekly_key.hpp"

#include "midi/chord_grouper.hpp"

#include "ui/design_system.hpp"
#include "ui/icons.hpp"
#include "ui/staff_renderer.hpp"
#include "ui/virtual_piano.hpp"
#include "ui/widgets.hpp"

#include "imgui.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <format>
#include <map>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace selfano::ui {

namespace {

[[nodiscard]] NoteDuration to_ui_note_duration(core::NoteBaseDuration dur) noexcept {
  switch (dur) {
  case core::NoteBaseDuration::Sixteenth:
    return NoteDuration::Sixteenth;
  case core::NoteBaseDuration::Eighth:
    return NoteDuration::Eighth;
  case core::NoteBaseDuration::Quarter:
    return NoteDuration::Quarter;
  case core::NoteBaseDuration::Half:
    return NoteDuration::Half;
  case core::NoteBaseDuration::Whole:
    return NoteDuration::Whole;
  case core::NoteBaseDuration::ThirtySecond:
    return NoteDuration::ThirtySecond;
  }
  return NoteDuration::Quarter;
}

[[nodiscard]] RestDuration to_ui_rest_duration(core::NoteBaseDuration dur) noexcept {
  switch (dur) {
  case core::NoteBaseDuration::Sixteenth:
    return RestDuration::Sixteenth;
  case core::NoteBaseDuration::Eighth:
    return RestDuration::Eighth;
  case core::NoteBaseDuration::Quarter:
    return RestDuration::Quarter;
  case core::NoteBaseDuration::Half:
    return RestDuration::Half;
  case core::NoteBaseDuration::Whole:
    return RestDuration::Whole;
  case core::NoteBaseDuration::ThirtySecond:
    return RestDuration::ThirtySecond;
  }
  return RestDuration::Quarter;
}

[[nodiscard]] std::vector<StaffMeasure>
build_etude_staff_measures(const core::EtudeSystem& sys, core::KeySignature key, bool is_active,
                           const std::optional<std::size_t>& active_wait_idx) {
  std::vector<StaffMeasure> measures;
  measures.reserve(4);

  std::optional<std::pair<std::size_t, int>> active_wait_pos;
  if (is_active && active_wait_idx.has_value() && *active_wait_idx < sys.targets.size()) {
    active_wait_pos = {sys.targets[*active_wait_idx].bar_index,
                       sys.targets[*active_wait_idx].tick_in_bar};
  }

  const float beat_ticks = static_cast<float>(std::max(1, sys.time_signature.beat_ticks()));
  const float pulses = static_cast<float>(std::max(1, sys.time_signature.pulse_count()));
  const int measure_ticks = sys.time_signature.measure_ticks();

  for (std::size_t b = 0; b < 4; ++b) {
    const auto& em = sys.measures[b];
    StaffMeasure sm{};
    sm.beats_per_measure = pulses;
    sm.measure_ticks = measure_ticks;

    struct TickSlot {
      const core::EtudeVoiceEvent* treble{nullptr};
      const core::EtudeVoiceEvent* bass{nullptr};
    };
    std::map<int, TickSlot> slots;
    for (const auto& tev : em.treble_events) {
      slots[tev.start_tick].treble = &tev;
    }
    for (const auto& bev : em.bass_events) {
      slots[bev.start_tick].bass = &bev;
    }

    for (const auto& [tick, slot] : slots) {
      StaffChord chord{};
      chord.tick_offset = tick;
      chord.beat_offset = static_cast<float>(tick) / beat_ticks;
      chord.duration = NoteDuration::Quarter;
      if (tick == 0) {
        chord.annotation = std::format("Bar {}", em.bar_number);
      }

      if (active_wait_pos.has_value() && active_wait_pos->first == b &&
          active_wait_pos->second == tick) {
        chord.is_active_cursor = true;
      }

      NoteFeedback fb = NoteFeedback::Neutral;
      std::string played_lbl;
      if (is_active) {
        for (const auto& target : sys.targets) {
          if (target.bar_index == b && target.tick_in_bar == tick) {
            if (target.status == core::EtudeTargetStatus::Hit) {
              fb = NoteFeedback::Correct;
            } else if (target.status == core::EtudeTargetStatus::Missed) {
              fb = NoteFeedback::Incorrect;
              if (!target.played_midi.empty()) {
                played_lbl = core::format_midi_list(target.played_midi, key);
              }
            }
            break;
          }
        }
      }

      bool attached_badge = false;
      if (slot.treble != nullptr) {
        if (slot.treble->is_rest) {
          chord.treble_rest = to_ui_rest_duration(slot.treble->rhythmic_value.base);
        } else {
          const auto dur = to_ui_note_duration(slot.treble->rhythmic_value.base);
          const auto dots = slot.treble->rhythmic_value.dots;
          chord.duration = dur;
          chord.dots = dots;
          chord.dotted = (dots > 0);
          for (const auto& sn : slot.treble->notes) {
            chord.notes.push_back(StaffNote{
                .note = sn,
                .clef = core::Clef::Treble,
                .feedback = fb,
                .played_label = (!attached_badge ? played_lbl : std::string{}),
                .duration = dur,
                .dotted = (dots > 0),
                .tie_start = slot.treble->tie_start,
                .tie_stop = slot.treble->tie_stop,
                .dots = dots,
            });
            attached_badge = true;
          }
        }
      }

      if (slot.bass != nullptr) {
        if (slot.bass->is_rest) {
          chord.bass_rest = to_ui_rest_duration(slot.bass->rhythmic_value.base);
        } else {
          const auto dur = to_ui_note_duration(slot.bass->rhythmic_value.base);
          const auto dots = slot.bass->rhythmic_value.dots;
          if (slot.treble == nullptr) {
            chord.duration = dur;
            chord.dots = dots;
            chord.dotted = (dots > 0);
          }
          for (const auto& sn : slot.bass->notes) {
            chord.notes.push_back(StaffNote{
                .note = sn,
                .clef = core::Clef::Bass,
                .feedback = fb,
                .played_label = (!attached_badge ? played_lbl : std::string{}),
                .duration = dur,
                .dotted = (dots > 0),
                .tie_start = slot.bass->tie_start,
                .tie_stop = slot.bass->tie_stop,
                .dots = dots,
            });
            attached_badge = true;
          }
        }
      }

      sm.chords.push_back(std::move(chord));
    }

    measures.push_back(std::move(sm));
  }

  return measures;
}

} // namespace

EtudeView::EtudeView()
    : engine_(core::EtudeConfig{
          .key = core::weekly_key_at(0),
          .minor_mode = core::MinorScaleMode::Harmonic,
          .hand_mode = core::EtudeHandMode::RightHand,
          .timing_mode = core::EtudeTimingMode::WaitForNote,
          .max_jump = core::EtudeMaxJump::Thirds,
          .bpm = 48.0,
          .hit_window_fraction = 0.40,
          .seed = 1337U,
      }) {
}

void EtudeView::set_key(core::KeySignature key, core::MinorScaleMode minor_mode) {
  auto cfg = engine_.config();
  if (cfg.key == key && cfg.minor_mode == minor_mode) {
    return;
  }
  cfg.key = key;
  cfg.minor_mode = minor_mode;
  engine_.configure(cfg);
}

void EtudeView::apply_preferences(bool metronome_enabled, bool light_paper, double bpm,
                                  core::EtudeHandMode hand_mode) {
  metronome_enabled_ = metronome_enabled;
  light_paper_theme_ = light_paper;
  auto cfg = engine_.config();
  cfg.bpm = std::clamp(bpm, 40.0, 120.0);
  cfg.hand_mode = hand_mode;
  engine_.configure(cfg);
}

void EtudeView::set_corpus(const core::SightReadingCorpus* corpus) {
  engine_.set_corpus(corpus);
}

void EtudeView::set_difficulty(core::EtudeDifficultyLevel level) {
  auto cfg = engine_.config();
  if (cfg.difficulty == level) {
    return;
  }
  cfg.difficulty = level;
  engine_.configure(cfg);
}

void EtudeView::set_source_mode(core::EtudeSourceMode mode) {
  auto cfg = engine_.config();
  if (cfg.source_mode == mode) {
    return;
  }
  cfg.source_mode = mode;
  engine_.configure(cfg);
}

bool EtudeView::is_mid_bar() const noexcept {
  if (engine_.playback_state() != core::EtudePlaybackState::Playing) {
    return false;
  }
  const double pulses =
      static_cast<double>(std::max(1, engine_.active_system().time_signature.pulse_count()));
  const double beat = std::max(0.0, engine_.playhead_beat());
  const double in_bar = std::fmod(beat, pulses);
  return in_bar > 0.25 && in_bar < (pulses - 0.15);
}

void EtudeView::on_played_chord(const midi::PlayedChord& chord) {
  if (chord.notes.empty()) {
    return;
  }
  (void)engine_.submit_played_notes(chord.notes);
}

void EtudeView::toggle_play_pause(bool& out_click, bool& out_accent) {
  const auto st = engine_.playback_state();
  if (st == core::EtudePlaybackState::Stopped) {
    const auto tick = engine_.start();
    if (metronome_enabled_ && tick.metronome_click) {
      out_click = true;
      out_accent = tick.metronome_accent;
    }
  } else if (st == core::EtudePlaybackState::Paused) {
    engine_.resume();
  } else {
    engine_.pause();
  }
}

void EtudeView::update(double dt_ms, bool& out_click, bool& out_accent) {
  const auto tick = engine_.update(dt_ms);
  if (metronome_enabled_ && tick.metronome_click) {
    out_click = true;
    out_accent = tick.metronome_accent;
  }
}

double EtudeView::adjust_bpm(double delta) {
  const double next = std::clamp(engine_.config().bpm + delta, 40.0, 120.0);
  engine_.set_bpm(next);
  return engine_.config().bpm;
}

void EtudeView::new_passage() {
  engine_.regenerate(engine_.config().seed + 1U);
}

core::EtudeTimingMode EtudeView::toggle_timing_mode() {
  const auto next = (engine_.config().timing_mode == core::EtudeTimingMode::SteadyPulse)
                        ? core::EtudeTimingMode::WaitForNote
                        : core::EtudeTimingMode::SteadyPulse;
  engine_.set_timing_mode(next);
  return next;
}

std::size_t EtudeView::expected_chord_cardinality() const noexcept {
  return engine_.expected_cardinality();
}

VirtualPianoHighlights
EtudeView::virtual_piano_highlights(const std::array<bool, 128>& held_notes) {
  VirtualPianoHighlights hi{};
  hi.held = held_notes;
  return hi;
}

void EtudeView::draw(ImFont* smufl_font, ImFont* ui_font, bool& out_click, bool& out_accent) {
  auto cfg = engine_.config();
  bool rebuild = false;
  const auto& c = colors();
  const float scale = ImGui::GetStyle().FontScaleDpi;

  // Single Slim Stage Header
  const float hdr_y = ImGui::GetCursorPosY();
  const float ctrl_h = 32.0f * scale;
  const float pill_h = status_pill_height();
  const float pill_y = hdr_y + std::max(0.0f, (ctrl_h - pill_h) * 0.5f);
  const bool is_wait_mode = (cfg.timing_mode == core::EtudeTimingMode::WaitForNote);
  {
    ScopedFont tf(TypeStyle::Title);
    ImGui::SetCursorPosY(hdr_y + std::max(0.0f, (ctrl_h - ImGui::GetTextLineHeight()) * 0.5f));
    ImGui::TextUnformatted("Continuous Etudes");
  }
  const char* hand_label =
      (cfg.hand_mode == core::EtudeHandMode::RightHand)
          ? "Right Hand"
          : ((cfg.hand_mode == core::EtudeHandMode::LeftHand)
                 ? "Left Hand"
                 : ((cfg.difficulty == core::EtudeDifficultyLevel::Level2AlternatingHands)
                        ? "Alternating"
                        : "Both Hands"));
  const std::string tier_pill =
      std::format("L{} \xC2\xB7 {}/{} \xC2\xB7 {}", static_cast<int>(cfg.difficulty),
                  engine_.active_system().time_signature.numerator,
                  engine_.active_system().time_signature.denominator, hand_label);
  if (same_line_or_wrap(measure_status_pill(tier_pill), 12.0f)) {
    ImGui::SetCursorPosY(pill_y);
  }
  status_pill(tier_pill, StatusTone::Neutral);

  if (!is_wait_mode) {
    const std::string bpm_pill = std::format("{:.0f} BPM", cfg.bpm);
    if (same_line_or_wrap(measure_status_pill(bpm_pill, IconId::Metronome), 6.0f)) {
      ImGui::SetCursorPosY(pill_y);
    }
    status_pill(bpm_pill, StatusTone::Accent, IconId::Metronome);
    if (show_piano_key_hints()) {
      if (same_line_or_wrap(measure_piano_key_hint_badge("C#7/D#7"), 5.0f)) {
        ImGui::SetCursorPosY(hdr_y + std::max(0.0f, (ctrl_h - 19.0f * scale) * 0.5f));
      }
      piano_key_hint_badge("C#7/D#7");
    }
  }

  static constexpr std::array<std::string_view, 2> kTimings{"Wait-for-Note", "Steady-Pulse"};
  int timing_idx = static_cast<int>(cfg.timing_mode);
  const float timing_w =
      measure_segmented_control(kTimings, 214.0f) +
      (show_piano_key_hints() ? (5.0f * scale + measure_piano_key_hint_badge("B7")) : 0.0f);
  const bool timing_inline = same_line_or_wrap(timing_w, 10.0f);
  if (timing_inline) {
    ImGui::SetCursorPosY(hdr_y + std::max(0.0f, (ctrl_h - 30.0f * scale) * 0.5f));
  }
  const float timing_row_y = ImGui::GetCursorPosY();
  if (segmented_control("##etude_timing_seg", &timing_idx, kTimings, 214.0f, 30.0f)) {
    engine_.set_timing_mode(static_cast<core::EtudeTimingMode>(timing_idx));
    cfg = engine_.config();
  }
  if (show_piano_key_hints()) {
    ImGui::SameLine(0.0f, 5.0f * scale);
    ImGui::SetCursorPosY(timing_row_y + std::max(0.0f, (30.0f * scale - 19.0f * scale) * 0.5f));
    piano_key_hint_badge("B7");
  }

  // Right-aligned Transport + Options Popover
  const auto st = engine_.playback_state();
  const bool running =
      (st == core::EtudePlaybackState::CountIn || st == core::EtudePlaybackState::Playing);
  const bool show_transport = (cfg.timing_mode != core::EtudeTimingMode::WaitForNote ||
                               st != core::EtudePlaybackState::Stopped);
  const char* play_lbl =
      running ? "Pause##et_play"
              : (st == core::EtudePlaybackState::Paused ? "Resume##et_play" : "Start##et_play");
  const ButtonTone play_tone = running ? ButtonTone::Warning : ButtonTone::Primary;
  const IconId play_icon = running ? IconId::Pause : IconId::Play;
  const float play_w = measure_pill_button(play_lbl, play_tone, play_icon, 0.0f, true, "F7");
  const float stop_w = measure_icon_button(32.0f, "G7");
  const float regen_w = measure_icon_button(32.0f, "A7");
  const float opts_w =
      measure_pill_button("Options##et_opts", ButtonTone::Secondary, IconId::Sliders, 0.0f, true);
  const float gap_w = 6.0f * scale;
  const float right_w =
      (show_transport ? (play_w + gap_w + stop_w + gap_w) : 0.0f) + regen_w + gap_w + opts_w;
  const bool right_inline = place_right_aligned_or_wrap(right_w, 12.0f);
  if (right_inline) {
    ImGui::SetCursorPosY(timing_inline ? hdr_y : timing_row_y);
  }
  const float act_y = ImGui::GetCursorPosY();

  bool placed_any_right = false;
  if (show_transport) {
    if (pill_button(play_lbl, play_tone, play_icon, 32.0f, 0.0f, true, "F7")) {
      toggle_play_pause(out_click, out_accent);
    }
    placed_any_right = true;
    if (right_inline) {
      ImGui::SameLine(0.0f, gap_w);
      ImGui::SetCursorPosY(act_y);
    } else if (same_line_or_wrap(stop_w, 6.0f)) {
      ImGui::SetCursorPosY(act_y);
    }
    if (icon_button("##et_stop", IconId::Stop, "Stop Playback", false, 32.0f, ButtonTone::Secondary,
                    "G7", true)) {
      engine_.stop();
    }
  }
  if (placed_any_right) {
    if (right_inline) {
      ImGui::SameLine(0.0f, gap_w);
      ImGui::SetCursorPosY(act_y);
    } else if (same_line_or_wrap(regen_w, 6.0f)) {
      ImGui::SetCursorPosY(act_y);
    }
  }
  if (icon_button("##et_regen", IconId::Refresh, "Generate New Passage", false, 32.0f,
                  ButtonTone::Secondary, "A7", true)) {
    engine_.regenerate(cfg.seed + 1U);
    cfg = engine_.config();
  }
  if (right_inline) {
    ImGui::SameLine(0.0f, gap_w);
    ImGui::SetCursorPosY(act_y);
  } else if (same_line_or_wrap(opts_w, 6.0f)) {
    ImGui::SetCursorPosY(act_y);
  }
  if (pill_button("Options##et_opts", ButtonTone::Secondary, IconId::Sliders, 32.0f, 0.0f, true)) {
    ImGui::OpenPopup("##etude_options_pop");
  }
  if (ImGui::IsItemHovered()) {
    ImGui::SetTooltip("Tempo, hands, jump range, reading tier, and repertoire source");
  }

  if (ImGui::BeginPopup("##etude_options_pop")) {
    const float pop_w = 290.0f * scale;
    section_kicker("ETUDE OPTIONS");
    ImGui::Spacing();

    {
      ScopedFont sub(TypeStyle::Subheadline);
      ImGui::TextColored(c.text_secondary, "Tempo (%.0f BPM)", cfg.bpm);
    }
    auto bpm_f = static_cast<float>(cfg.bpm);
    ImGui::SetNextItemWidth(pop_w);
    if (ImGui::SliderFloat("##et_bpm_pop", &bpm_f, 40.0f, 120.0f, "%.0f BPM") &&
        std::isfinite(bpm_f)) {
      engine_.set_bpm(static_cast<double>(bpm_f));
      cfg = engine_.config();
    }

    ImGui::Spacing();
    {
      ScopedFont sub(TypeStyle::Subheadline);
      ImGui::TextColored(c.text_secondary, "Hands");
    }
    static constexpr std::array<std::string_view, 3> kHands{"RH", "LH", "Easy Both"};
    int hand_idx = static_cast<int>(cfg.hand_mode);
    if (segmented_control("##et_hand_seg", &hand_idx, kHands, pop_w / scale, 28.0f)) {
      cfg.hand_mode = static_cast<core::EtudeHandMode>(hand_idx);
      rebuild = true;
    }

    ImGui::Spacing();
    {
      ScopedFont sub(TypeStyle::Subheadline);
      ImGui::TextColored(c.text_secondary, "Max Melodic Jump");
    }
    int jump_idx = 1;
    switch (cfg.max_jump) {
    case core::EtudeMaxJump::Steps:
      jump_idx = 0;
      break;
    case core::EtudeMaxJump::Thirds:
      jump_idx = 1;
      break;
    case core::EtudeMaxJump::Fifths:
      jump_idx = 2;
      break;
    case core::EtudeMaxJump::ChordSkips:
      jump_idx = 3;
      break;
    }
    static constexpr std::array<std::string_view, 4> kJumps{"2nds", "3rds", "5ths", "Skips"};
    if (segmented_control("##et_jump_seg", &jump_idx, kJumps, pop_w / scale, 28.0f)) {
      constexpr std::array<core::EtudeMaxJump, 4> kJumpVals{
          core::EtudeMaxJump::Steps,
          core::EtudeMaxJump::Thirds,
          core::EtudeMaxJump::Fifths,
          core::EtudeMaxJump::ChordSkips,
      };
      cfg.max_jump = kJumpVals[static_cast<std::size_t>(jump_idx)];
      rebuild = true;
    }

    hairline_separator(8.0f);
    {
      ScopedFont sub(TypeStyle::Subheadline);
      ImGui::TextColored(c.text_secondary, "Sight-Reading Tier");
    }
    static constexpr std::array<std::string_view, 5> kDiffs{"L1", "L2", "L3", "L4", "L5"};
    int diff_idx = std::clamp(static_cast<int>(cfg.difficulty) - 1, 0, 4);
    if (segmented_control("##et_diff_seg", &diff_idx, kDiffs, pop_w / scale, 28.0f)) {
      cfg.difficulty = static_cast<core::EtudeDifficultyLevel>(diff_idx + 1);
      rebuild = true;
    }
    static constexpr std::array<const char*, 5> kDiffDescs{
        "L1: 5-finger single hand (4/4)",  "L2: 5-finger alternating hands (4/4)",
        "L3: Gentle hands-together (3/4)", "L4: Compound 6/8 & 4/4 Alberti",
        "L5: Romantic textures (6/4)",
    };
    {
      ScopedFont cap(TypeStyle::Caption);
      ImGui::TextColored(c.text_secondary, "%s", kDiffDescs[static_cast<std::size_t>(diff_idx)]);
    }

    ImGui::Spacing();
    {
      ScopedFont sub(TypeStyle::Subheadline);
      ImGui::TextColored(c.text_secondary, "Repertoire Source");
    }
    static constexpr std::array<std::string_view, 2> kSources{"Procedural", "Hybrid Classical"};
    int src_idx = static_cast<int>(cfg.source_mode);
    if (segmented_control("##et_src_seg", &src_idx, kSources, pop_w / scale, 28.0f)) {
      cfg.source_mode = static_cast<core::EtudeSourceMode>(src_idx);
      rebuild = true;
    }

    hairline_separator(8.0f);
    settings_toggle_row("Metronome Click", "##et_metro_sw", &metronome_enabled_, nullptr, "F#7");
    settings_toggle_row("Warm Ivory Paper Staff", "##et_paper_sw", &light_paper_theme_);
    ImGui::EndPopup();
  }

  if (rebuild) {
    engine_.configure(cfg);
  }

  ImGui::Dummy(ImVec2(0.0f, 4.0f * scale));

  // Reset spoiler whenever a new passage is generated, promoted, or reconfigured
  const std::uint32_t cur_bar_num = engine_.active_system().measures[0].bar_number;
  const std::uint32_t cur_seed = engine_.config().seed;
  const int cur_tier = static_cast<int>(engine_.config().difficulty);
  if (cur_bar_num != hint_passage_bar_ || cur_seed != hint_passage_seed_ ||
      cur_tier != hint_passage_tier_) {
    hint_revealed_ = false;
    hint_passage_bar_ = cur_bar_num;
    hint_passage_seed_ = cur_seed;
    hint_passage_tier_ = cur_tier;
  }

  // Calm Transport Status Strip + 4-Beat Count-In Dots
  const float st_row_y = ImGui::GetCursorPosY();
  const auto cur_state = engine_.playback_state();
  const bool wait_mode_now = (engine_.config().timing_mode == core::EtudeTimingMode::WaitForNote);
  if (cur_state == core::EtudePlaybackState::CountIn) {
    const int beat = engine_.count_in_beat_number();
    status_pill(std::format("Count-In  \xC2\xB7  Beat {} of 4", beat), StatusTone::Warning,
                IconId::Metronome);
    ImGui::SameLine(0.0f, 10.0f * scale);
    const ImVec2 dpos = ImGui::GetCursorScreenPos();
    ImGui::Dummy(ImVec2(64.0f * scale, pill_h));
    ImDrawList* dl = ImGui::GetWindowDrawList();
    for (int i = 0; i < 4; ++i) {
      const bool lit = (i < beat);
      dl->AddCircleFilled(ImVec2(dpos.x + 8.0f * scale + static_cast<float>(i) * 16.0f * scale,
                                 dpos.y + pill_h * 0.5f),
                          4.5f * scale, to_u32(lit ? c.warning : c.control_bg), 12);
    }
  } else if (cur_state == core::EtudePlaybackState::Playing) {
    if (!wait_mode_now) {
      status_pill("Playing Steady-Pulse \xC2\xB7 Keep going through mistakes", StatusTone::Success,
                  IconId::None, true);
    } else {
      status_pill("Wait-for-Note \xC2\xB7 Play highlighted beat at your own pace",
                  StatusTone::Accent, IconId::None, true);
    }
  } else if (cur_state == core::EtudePlaybackState::Paused) {
    status_pill("Paused", StatusTone::Warning, IconId::Pause);
  } else if (wait_mode_now) {
    status_pill(std::format("Scan {}  \xC2\xB7  Play highlighted note to begin",
                            core::format_key_name(engine_.config().key)),
                StatusTone::Accent, IconId::None, true);
  } else {
    status_pill(std::format("Scan {}  \xC2\xB7  Press Start when ready",
                            core::format_key_name(engine_.config().key)),
                StatusTone::Neutral, IconId::None, true);
  }

  // Pre-Reading Scan Position Hint spoiler (closed by default, auto-reveals after 2 Beat-1 misses)
  const std::string& pos_hint = engine_.active_system().hand_position_hint;
  if (!pos_hint.empty()) {
    const bool auto_revealed = (engine_.first_target_misses() >= 2U);
    const bool show_hint = hint_revealed_ || auto_revealed;
    const std::string hint_btn_lbl = show_hint ? std::format("{}##et_pos_hint", pos_hint)
                                               : std::string("Position Hint##et_pos_hint");
    const ButtonTone hint_tone = show_hint ? ButtonTone::SoftAccent : ButtonTone::Secondary;
    const IconId hint_icon = show_hint ? IconId::None : IconId::Eye;
    const float hint_w =
        measure_pill_button(hint_btn_lbl.c_str(), hint_tone, hint_icon, 0.0f, true);
    if (same_line_or_wrap(hint_w, 8.0f)) {
      ImGui::SetCursorPosY(st_row_y + std::max(0.0f, (pill_h - 24.0f * scale) * 0.5f));
    }
    if (pill_button(hint_btn_lbl.c_str(), hint_tone, hint_icon, 24.0f, 0.0f, true)) {
      hint_revealed_ = !show_hint;
    }
    if (ImGui::IsItemHovered()) {
      ImGui::SetTooltip(show_hint
                            ? "Click to hide hand-position hint"
                            : "Scan the first note and range yourself first, then click to check");
    }
  }

  const bool has_attempts = (engine_.hit_targets() + engine_.missed_targets()) > 0U;
  const std::string stats_line =
      has_attempts ? std::format("Bars: {}  \xC2\xB7  Hits: {}  \xC2\xB7  {:.0f}% accuracy",
                                 engine_.completed_bars(), engine_.hit_targets(),
                                 engine_.accuracy_ratio() * 100.0)
                   : (wait_mode_now ? std::format("Bars: {}  \xC2\xB7  No timer — take your time",
                                                  engine_.completed_bars())
                                    : std::format("Bars: {}", engine_.completed_bars()));
  {
    ScopedFont sub(TypeStyle::Subheadline);
    const float sw = ImGui::CalcTextSize(stats_line.c_str()).x;
    if (same_line_or_wrap(sw, 12.0f)) {
      ImGui::SetCursorPosY(st_row_y + std::max(0.0f, (pill_h - ImGui::GetTextLineHeight()) * 0.5f));
      ImGui::TextColored(c.text_secondary, "%s", stats_line.c_str());
    } else {
      text_wrapped_colored(c.text_secondary, stats_line);
    }
  }

  ImGui::Dummy(ImVec2(0.0f, 6.0f * scale));

  const StaffViewMode view_mode =
      (engine_.config().hand_mode == core::EtudeHandMode::RightHand)
          ? StaffViewMode::TrebleOnly
          : ((engine_.config().hand_mode == core::EtudeHandMode::LeftHand)
                 ? StaffViewMode::BassOnly
                 : StaffViewMode::GrandStaff);

  std::optional<std::size_t> wait_cursor;
  if (wait_mode_now && cur_state != core::EtudePlaybackState::Paused) {
    wait_cursor = engine_.wait_target_index();
  }

  const bool show_preview_system = !wait_mode_now;
  const float canvas_w = std::max(80.0f, ImGui::GetContentRegionAvail().x);
  const float avail_y = ImGui::GetContentRegionAvail().y;
  const float staves_spaces = (view_mode == StaffViewMode::GrandStaff) ? (8.0f + 5.2f) : 4.0f;
  const float per_system_spaces = 5.4f + staves_spaces + 5.0f;
  const float reserved_label_h = show_preview_system ? (28.0f * scale) : (8.0f * scale);
  const float system_divisor = show_preview_system ? 2.0f : 1.0f;
  const float space_by_h = (avail_y - reserved_label_h) / (system_divisor * per_system_spaces);
  const float space_by_w = (canvas_w / std::max(0.5f, scale)) / (11.5f * 4.0f + 12.0f);
  const float staff_space = std::clamp(std::min(space_by_h, space_by_w), 9.5f, 15.0f);

  // System 1 (Top): Active 4 Bars
  const auto active_measures =
      build_etude_staff_measures(engine_.active_system(), engine_.config().key, true, wait_cursor);
  StaffRenderOptions top_opts{};
  top_opts.key = engine_.config().key;
  top_opts.view_mode = view_mode;
  top_opts.staff_space = staff_space;
  top_opts.grand_staff_gap_spaces = 5.2f;
  top_opts.light_paper_theme = light_paper_theme_;
  top_opts.show_final_barline = false;
  top_opts.time_signature = engine_.active_system().time_signature;
  if ((cur_state == core::EtudePlaybackState::Playing ||
       cur_state == core::EtudePlaybackState::Paused) &&
      engine_.playhead_beat() >= 0.0) {
    top_opts.playhead_beat = static_cast<float>(engine_.playhead_beat());
  }

  if (!engine_.active_system().source_label.empty()) {
    ScopedFont cap(TypeStyle::Caption);
    text_wrapped_colored(c.text_secondary, engine_.active_system().source_label);
  }

  draw_staff_canvas("##etude_active_staff", smufl_font, ui_font, canvas_w, active_measures,
                    top_opts);

  if (show_preview_system) {
    ImGui::Dummy(ImVec2(0.0f, 6.0f * scale));
    if (!engine_.preview_system().source_label.empty()) {
      const auto kicker =
          std::format("UPCOMING 4 BARS \xC2\xB7 {}", engine_.preview_system().source_label);
      section_kicker(kicker.c_str());
    } else {
      section_kicker("UPCOMING 4 BARS");
    }
    ImGui::Spacing();

    // System 2 (Bottom): Preview 4 Bars (rolling lookahead for Steady-Pulse)
    const auto preview_measures = build_etude_staff_measures(
        engine_.preview_system(), engine_.config().key, false, std::nullopt);
    StaffRenderOptions bot_opts = top_opts;
    bot_opts.playhead_beat.reset();
    bot_opts.time_signature.reset();
    bot_opts.dim_preview = true;

    draw_staff_canvas("##etude_preview_staff", smufl_font, ui_font, canvas_w, preview_measures,
                      bot_opts);
  }
}

} // namespace selfano::ui
