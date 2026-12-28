#include "ui/ear_trainer_view.hpp"

#include "core/ear_trainer.hpp"
#include "core/key_signature.hpp"
#include "core/pitch.hpp"

#include "midi/chord_grouper.hpp"
#include "midi/midi_scheduler.hpp"

#include "ui/design_system.hpp"
#include "ui/icons.hpp"
#include "ui/staff_renderer.hpp"
#include "ui/virtual_piano.hpp"
#include "ui/widgets.hpp"

#include "imgui.h"

#include <algorithm>
#include <array>
#include <cfloat>
#include <cmath>
#include <cstddef>
#include <format>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace selfano::ui {

namespace {

[[nodiscard]] std::string prettify_arrows(std::string_view text) {
  std::string out;
  out.reserve(text.size() + 8U);
  for (std::size_t i = 0; i < text.size(); ++i) {
    if (i + 1U < text.size() && text[i] == '-' && text[i + 1U] == '>') {
      out += "\xE2\x86\x92";
      ++i;
    } else {
      out.push_back(text[i]);
    }
  }
  return out;
}

[[nodiscard]] const char* ear_tier_pill(core::EarDifficultyTier tier) noexcept {
  switch (tier) {
  case core::EarDifficultyTier::Tier1Steps:
    return "Tier 1 \xC2\xB7 Steps";
  case core::EarDifficultyTier::Tier2Thirds:
    return "Tier 2 \xC2\xB7 3rds";
  case core::EarDifficultyTier::Tier3Fifths:
    return "Tier 3 \xC2\xB7 5ths";
  }
  return "Tier 1";
}

} // namespace

EarTrainerView::EarTrainerView()
    : engine_(core::KeySignature{.fifths = 0, .mode = core::Mode::Major}, 2026U) {
}

void EarTrainerView::set_key(core::KeySignature key) {
  if (engine_.key() == key) {
    return;
  }
  engine_.set_key(key);
  last_guess_midi_.reset();
  status_banner_ =
      std::format("Key set to {} \xC2\xB7 Press Play to listen", core::format_key_name(key));
}

void EarTrainerView::load_progress(core::EarTrainerProgress progress) {
  engine_.load_progress(progress);
  last_guess_midi_.reset();
}

void EarTrainerView::set_drill_mode(core::EarDrillMode mode) {
  if (engine_.drill_mode() == mode) {
    return;
  }
  engine_.set_drill_mode(mode);
  last_guess_midi_.reset();
  if (mode == core::EarDrillMode::Melody) {
    status_banner_ = "Listen to the tonic anchor + melody and play it back";
  } else if (mode == core::EarDrillMode::ChordQuality) {
    status_banner_ = "Listen and select the chord quality (or play it on MIDI)";
  } else {
    status_banner_ = "Listen and identify the harmonic progression (or play on MIDI)";
  }
}

void EarTrainerView::append_playback(std::span<const core::EarPlaybackEvent> events, double now_ms,
                                     std::vector<midi::ScheduledMidiNote>& out_playback) const {
  for (const auto& ev : events) {
    out_playback.push_back(midi::ScheduledMidiNote{
        .note = ev.note,
        .velocity = ev.velocity,
        .start_ms = now_ms + ev.start_offset_ms,
        .duration_ms = ev.duration_ms,
        .channel = 0,
    });
  }
}

void EarTrainerView::trigger_replay(double now_ms,
                                    std::vector<midi::ScheduledMidiNote>& out_playback) {
  append_playback(engine_.request_replay(), now_ms, out_playback);
}

void EarTrainerView::new_melody(double now_ms, std::vector<midi::ScheduledMidiNote>& out_playback) {
  engine_.next_prompt();
  last_guess_midi_.reset();
  append_playback(engine_.build_playback_events(), now_ms, out_playback);
  status_banner_ = "Listen to the tonic anchor + melody and play it back";
}

void EarTrainerView::on_played_chord(const midi::PlayedChord& chord) {
  if (chord.notes.empty()) {
    return;
  }
  if (engine_.drill_mode() != core::EarDrillMode::Melody) {
    const auto res = engine_.submit_chord(chord.notes);
    if (res.status == core::EarEvalStatus::Ignored) {
      return;
    }
    last_guess_midi_ = chord.notes.front();
    if (res.status == core::EarEvalStatus::WrongNote) {
      last_guess_correct_ = false;
      status_banner_ = res.hint_text;
    } else if (res.status == core::EarEvalStatus::CorrectNote) {
      last_guess_correct_ = true;
      status_banner_ = std::format("Chord {}/{} matched!", engine_.matched_count(),
                                   engine_.current_prompt().chord_sequence.size());
    } else if (res.status == core::EarEvalStatus::SolvedAndRevealed) {
      last_guess_correct_ = true;
      status_banner_ = "Harmony revealed! Press New for the next prompt";
    }
    return;
  }
  const core::MidiPitch played = chord.notes.front();
  const auto res = engine_.submit_note(played);
  if (res.status == core::EarEvalStatus::Ignored) {
    return;
  }

  last_guess_midi_ = played;
  if (res.status == core::EarEvalStatus::WrongNote) {
    last_guess_correct_ = false;
    status_banner_ = res.hint_text;
  } else if (res.status == core::EarEvalStatus::CorrectNote) {
    last_guess_correct_ = true;
    status_banner_ = std::format("Note {}/{} matched!", engine_.matched_count(),
                                 engine_.current_prompt().melody_midi.size());
  } else if (res.status == core::EarEvalStatus::SolvedAndRevealed) {
    last_guess_correct_ = true;
    status_banner_ = res.promoted_tier ? "Melody revealed! Promoted to next difficulty tier"
                                       : "Melody revealed! Press New Melody for the next prompt";
  }
}

VirtualPianoHighlights
EarTrainerView::virtual_piano_highlights(const std::array<bool, 128>& held_notes) const {
  VirtualPianoHighlights hi{};
  hi.held = held_notes;
  if (engine_.state() == core::EarTrainerState::Revealed) {
    const auto& prompt = engine_.current_prompt();
    if (prompt.mode == core::EarDrillMode::Melody) {
      for (const core::MidiPitch m : prompt.melody_midi) {
        if (m < 128U) {
          hi.correct[m] = true;
        }
      }
    } else if (!prompt.chord_sequence.empty()) {
      for (const core::MidiPitch m : prompt.chord_sequence.back().midi) {
        if (m < 128U) {
          hi.correct[m] = true;
        }
      }
    }
  } else if (last_guess_midi_.has_value() && *last_guess_midi_ < 128U) {
    if (last_guess_correct_) {
      hi.correct[*last_guess_midi_] = true;
    } else {
      hi.incorrect[*last_guess_midi_] = true;
    }
  }
  return hi;
}

void EarTrainerView::draw(ImFont* smufl_font, ImFont* ui_font, double now_ms,
                          std::vector<midi::ScheduledMidiNote>& out_playback) {
  const auto& c = colors();
  const float scale = ImGui::GetStyle().FontScaleDpi;
  const auto& prog = engine_.progress();
  const auto& prompt = engine_.current_prompt();

  // Single Slim Stage Header
  const float hdr_y = ImGui::GetCursorPosY();
  const float ctrl_h = 32.0f * scale;
  const float pill_h = status_pill_height();
  const float pill_y = hdr_y + std::max(0.0f, (ctrl_h - pill_h) * 0.5f);
  {
    ScopedFont tf(TypeStyle::Title);
    ImGui::SetCursorPosY(hdr_y + std::max(0.0f, (ctrl_h - ImGui::GetTextLineHeight()) * 0.5f));
    ImGui::TextUnformatted("Ear Trainer");
  }
  static constexpr std::array<std::string_view, 3> kModes{"Melody", "Chords", "Progressions"};
  int mode_idx = static_cast<int>(prog.drill_mode);
  const float seg_w = measure_segmented_control(kModes, 260.0f);
  const bool seg_inline = same_line_or_wrap(seg_w, 12.0f);
  if (seg_inline) {
    ImGui::SetCursorPosY(hdr_y + std::max(0.0f, (ctrl_h - 30.0f * scale) * 0.5f));
  }
  const float seg_row_y = ImGui::GetCursorPosY();
  if (segmented_control("##ear_mode_seg", &mode_idx, kModes, 260.0f, 30.0f)) {
    set_drill_mode(static_cast<core::EarDrillMode>(mode_idx));
    append_playback(engine_.build_playback_events(), now_ms, out_playback);
  }
  const float cur_pill_y =
      seg_inline ? pill_y : (seg_row_y + std::max(0.0f, (30.0f * scale - pill_h) * 0.5f));
  if (prog.drill_mode == core::EarDrillMode::Melody) {
    const char* tier_txt = ear_tier_pill(prog.tier);
    if (same_line_or_wrap(measure_status_pill(tier_txt), 8.0f)) {
      ImGui::SetCursorPosY(cur_pill_y);
    }
    status_pill(tier_txt, StatusTone::Accent);
  }
  const std::string tonic_txt = std::format("Tonic {}", prompt.tonic_chord_symbol);
  if (same_line_or_wrap(measure_status_pill(tonic_txt), 8.0f)) {
    ImGui::SetCursorPosY(cur_pill_y);
  }
  status_pill(tonic_txt, StatusTone::Neutral);

  const char* new_lbl =
      (prog.drill_mode == core::EarDrillMode::Melody)
          ? "New Melody##ear_new"
          : ((prog.drill_mode == core::EarDrillMode::ChordQuality) ? "New Chord##ear_new"
                                                                   : "New Progression##ear_new");
  const float play_w = measure_pill_button("Play / Replay##ear_play", ButtonTone::Primary,
                                           IconId::VolumeOn, 0.0f, true, "E7");
  const float new_w =
      measure_pill_button(new_lbl, ButtonTone::Secondary, IconId::Refresh, 0.0f, true, "A7");
  const float opts_w =
      measure_pill_button("Options##ear_opts", ButtonTone::Secondary, IconId::Sliders, 0.0f, true);
  const float gap_w = 8.0f * scale;
  const float right_w = play_w + gap_w + new_w + gap_w + opts_w;
  const bool right_inline = place_right_aligned_or_wrap(right_w, 12.0f);
  if (right_inline) {
    ImGui::SetCursorPosY(seg_inline ? hdr_y : seg_row_y);
  }
  const float act_y = ImGui::GetCursorPosY();

  if (pill_button("Play / Replay##ear_play", ButtonTone::Primary, IconId::VolumeOn, 32.0f, 0.0f,
                  true, "E7")) {
    trigger_replay(now_ms, out_playback);
  }
  if (ImGui::IsItemHovered()) {
    ImGui::SetTooltip("Replay prompt audio (Space / CC 67 / Piano: E7)");
  }
  if (right_inline) {
    ImGui::SameLine(0.0f, gap_w);
    ImGui::SetCursorPosY(act_y);
  } else if (same_line_or_wrap(new_w, 8.0f)) {
    ImGui::SetCursorPosY(act_y);
  }
  if (pill_button(new_lbl, ButtonTone::Secondary, IconId::Refresh, 32.0f, 0.0f, true, "A7")) {
    engine_.next_prompt();
    last_guess_midi_.reset();
    append_playback(engine_.build_playback_events(), now_ms, out_playback);
    if (prog.drill_mode == core::EarDrillMode::Melody) {
      status_banner_ = "Listen to the tonic anchor + melody and play it back";
    } else if (prog.drill_mode == core::EarDrillMode::ChordQuality) {
      status_banner_ = "Listen and select the chord quality (or play it on MIDI)";
    } else {
      status_banner_ = "Listen and identify the harmonic progression (or play on MIDI)";
    }
  }
  if (right_inline) {
    ImGui::SameLine(0.0f, gap_w);
    ImGui::SetCursorPosY(act_y);
  } else if (same_line_or_wrap(opts_w, 8.0f)) {
    ImGui::SetCursorPosY(act_y);
  }
  if (pill_button("Options##ear_opts", ButtonTone::Secondary, IconId::Sliders, 32.0f, 0.0f, true)) {
    ImGui::OpenPopup("##ear_options_pop");
  }
  if (ImGui::IsItemHovered()) {
    ImGui::SetTooltip("Adaptive tier, difficulty override, and staff paper theme");
  }

  if (ImGui::BeginPopup("##ear_options_pop")) {
    const float pop_w = 270.0f * scale;
    section_kicker("EAR TRAINER OPTIONS");
    ImGui::Spacing();
    bool auto_adaptive = !prog.manual_tier_override;
    if (settings_toggle_row("Auto-Adaptive Tier", "##ear_auto_sw", &auto_adaptive)) {
      engine_.set_manual_tier_override(!auto_adaptive, prog.tier);
      last_guess_midi_.reset();
    }
    ImGui::Spacing();
    {
      ScopedFont sub(TypeStyle::Subheadline);
      ImGui::TextColored(c.text_secondary, "Difficulty Tier");
    }
    static constexpr std::array<std::string_view, 3> kTiers{"Tier 1", "Tier 2", "Tier 3"};
    int tier_idx = static_cast<int>(prog.tier) - 1;
    if (segmented_control("##ear_tier_seg", &tier_idx, kTiers, pop_w / scale, 28.0f)) {
      const auto chosen = static_cast<core::EarDifficultyTier>(tier_idx + 1);
      engine_.set_manual_tier_override(true, chosen);
      last_guess_midi_.reset();
      status_banner_ = "Switched difficulty tier";
    }
    hairline_separator(8.0f);
    settings_toggle_row("Warm Ivory Paper Staff", "##ear_paper_sw", &light_paper_theme_);
    ImGui::EndPopup();
  }

  ImGui::Dummy(ImVec2(0.0f, 6.0f * scale));

  // Visual Progress Slots + Hint Pill
  const std::size_t total_notes = (prompt.mode == core::EarDrillMode::Melody)
                                      ? prompt.melody_midi.size()
                                      : prompt.chord_sequence.size();
  const std::size_t matched = engine_.matched_count();
  const float slot_r = 14.0f * scale;
  const float slot_gap = 10.0f * scale;
  const float slots_w = static_cast<float>(total_notes) * (slot_r * 2.0f) +
                        static_cast<float>(total_notes > 0 ? total_notes - 1U : 0U) * slot_gap;
  const float slot_row_y = ImGui::GetCursorPosY();
  const float slot_row_h = slot_r * 2.0f + 4.0f * scale;
  const ImVec2 slot_pos = ImGui::GetCursorScreenPos();
  ImGui::Dummy(ImVec2(slots_w, slot_row_h));
  ImDrawList* dl = ImGui::GetWindowDrawList();
  ImFont* sb_font = (ds().fonts.ui_semibold != nullptr) ? ds().fonts.ui_semibold : ui_font;
  const float num_px = draw_font_size(12.0f);

  for (std::size_t i = 0; i < total_notes; ++i) {
    const ImVec2 sc(slot_pos.x + slot_r + static_cast<float>(i) * (slot_r * 2.0f + slot_gap),
                    slot_pos.y + slot_r + 2.0f * scale);
    if (i < matched) {
      dl->AddCircleFilled(sc, slot_r, to_u32(c.success), 24);
      draw_icon(dl, IconId::Check, sc, 13.0f * scale, to_u32(c.text_on_accent), 2.0f);
    } else if (i == matched) {
      dl->AddCircleFilled(sc, slot_r, to_u32(c.accent_soft), 24);
      dl->AddCircle(sc, slot_r, to_u32(c.accent), 24, 1.8f);
      if (sb_font != nullptr) {
        const std::string n = std::format("{}", i + 1);
        const ImVec2 sz = sb_font->CalcTextSizeA(num_px, FLT_MAX, 0.0f, n.c_str());
        dl->AddText(sb_font, num_px, ImVec2(sc.x - sz.x * 0.5f, sc.y - sz.y * 0.5f),
                    to_u32(c.accent_text), n.c_str());
      }
    } else {
      dl->AddCircleFilled(sc, slot_r, to_u32(c.control_bg), 24);
      if (sb_font != nullptr) {
        const std::string n = std::format("{}", i + 1);
        const ImVec2 sz = sb_font->CalcTextSizeA(num_px, FLT_MAX, 0.0f, n.c_str());
        dl->AddText(sb_font, num_px, ImVec2(sc.x - sz.x * 0.5f, sc.y - sz.y * 0.5f),
                    to_u32(c.text_tertiary), n.c_str());
      }
    }
  }

  StatusTone banner_tone = StatusTone::Neutral;
  if (engine_.state() == core::EarTrainerState::Revealed) {
    banner_tone = StatusTone::Success;
  } else if (!engine_.last_hint().empty()) {
    banner_tone = StatusTone::Warning;
  }
  const bool banner_inline =
      same_line_or_wrap(measure_status_pill(status_banner_, IconId::None, true), 16.0f);
  if (banner_inline) {
    ImGui::SetCursorPosY(slot_row_y + std::max(0.0f, (slot_row_h - pill_h) * 0.5f));
  }
  const float banner_row_y = ImGui::GetCursorPosY();
  status_pill(status_banner_, banner_tone, IconId::None, true);

  const std::string streak_line =
      std::format("Streak: {}/3  \xC2\xB7  Solved: {}  \xC2\xB7  Replays: {}",
                  prog.consecutive_clean_solves, engine_.melodies_solved(), engine_.replay_count());
  {
    ScopedFont sub(TypeStyle::Subheadline);
    const float sw = ImGui::CalcTextSize(streak_line.c_str()).x;
    if (same_line_or_wrap(sw, 12.0f)) {
      ImGui::SetCursorPosY(banner_row_y +
                           std::max(0.0f, (pill_h - ImGui::GetTextLineHeight()) * 0.5f));
      ImGui::TextColored(c.text_secondary, "%s", streak_line.c_str());
    } else {
      text_wrapped_colored(c.text_secondary, streak_line);
    }
  }

  ImGui::Dummy(ImVec2(0.0f, 10.0f * scale));

  const float canvas_w = std::max(80.0f, ImGui::GetContentRegionAvail().x);
  StaffRenderOptions opts{};
  opts.key = engine_.key();
  opts.view_mode = StaffViewMode::GrandStaff;
  opts.staff_space = std::clamp(15.0f * scale, 11.0f, 22.0f);
  opts.grand_staff_gap_spaces = 6.5f;
  opts.light_paper_theme = light_paper_theme_;

  if (engine_.state() == core::EarTrainerState::Listening) {
    static constexpr std::array<core::EarChordQuality, 6> kQuals{
        core::EarChordQuality::Major,           core::EarChordQuality::Minor,
        core::EarChordQuality::Dominant7,       core::EarChordQuality::Diminished7,
        core::EarChordQuality::HalfDiminished7, core::EarChordQuality::Neapolitan6,
    };
    bool chord_two_rows = false;
    if (prompt.mode == core::EarDrillMode::ChordQuality) {
      float max_q_w = 0.0f;
      for (std::size_t i = 0; i < kQuals.size(); ++i) {
        const std::string lbl =
            std::format("{}##eq_{}", core::ear_chord_quality_label(kQuals[i]), i);
        max_q_w = std::max(max_q_w, measure_pill_button(lbl.c_str(), ButtonTone::Secondary,
                                                        IconId::None, 0.0f, true));
      }
      chord_two_rows = (max_q_w * 6.0f + 8.0f * scale * 5.0f > canvas_w);
    }
    const float choices_reserve =
        (prompt.mode == core::EarDrillMode::Melody)
            ? (12.0f * scale)
            : ((prompt.mode == core::EarDrillMode::ChordQuality && !chord_two_rows)
                   ? (64.0f * scale)
                   : (116.0f * scale));
    const float listen_h =
        std::clamp(ImGui::GetContentRegionAvail().y - choices_reserve,
                   std::min(300.0f * scale, 18.0f * opts.staff_space), 440.0f * scale);
    const ImVec2 p0 = ImGui::GetCursorScreenPos();
    const ImVec2 p1(p0.x + canvas_w, p0.y + listen_h);
    const bool replay_card_clicked =
        ImGui::InvisibleButton("##ear_hidden_staff", ImVec2(canvas_w, listen_h));
    const bool replay_card_hovered = ImGui::IsItemHovered();
    if (replay_card_hovered) {
      ImGui::SetMouseCursor(ImGuiMouseCursor_Hand);
    }
    if (replay_card_clicked) {
      trigger_replay(now_ms, out_playback);
    }
    draw_card_shadow(dl, p0, p1, 16.0f * scale, 1.0f);
    dl->AddRectFilled(p0, p1, to_u32(c.card_bg), 16.0f * scale);
    dl->AddRect(p0, p1, to_u32(replay_card_hovered ? c.accent : c.hairline), 16.0f * scale, 0,
                replay_card_hovered ? 1.5f : 1.0f);

    const ImVec2 mid(p0.x + canvas_w * 0.5f, p0.y + listen_h * 0.43f);
    dl->AddCircleFilled(mid, 36.0f * scale,
                        with_alpha(c.accent, replay_card_hovered ? 0.24f : 0.14f), 36);
    draw_icon(dl, IconId::Headphones, mid, 30.0f * scale, to_u32(c.accent), 2.0f);

    // Subtle decorative soundwave bars flanking the icon
    static constexpr std::array<float, 4> kBarHeights{14.0f, 24.0f, 18.0f, 10.0f};
    for (std::size_t b = 0; b < kBarHeights.size(); ++b) {
      const float bh = kBarHeights[b] * scale;
      const float dx = (50.0f + static_cast<float>(b) * 10.0f) * scale;
      const ImU32 bcol = with_alpha(c.accent, 0.35f - static_cast<float>(b) * 0.06f);
      dl->AddRectFilled(ImVec2(mid.x - dx - 2.0f * scale, mid.y - bh * 0.5f),
                        ImVec2(mid.x - dx + 2.0f * scale, mid.y + bh * 0.5f), bcol, 2.0f);
      dl->AddRectFilled(ImVec2(mid.x + dx - 2.0f * scale, mid.y - bh * 0.5f),
                        ImVec2(mid.x + dx + 2.0f * scale, mid.y + bh * 0.5f), bcol, 2.0f);
    }

    if (sb_font != nullptr && ui_font != nullptr) {
      const char* hdr = (prompt.mode == core::EarDrillMode::Melody)
                            ? "Listen & Play Back by Ear"
                            : ((prompt.mode == core::EarDrillMode::ChordQuality)
                                   ? "Identify the Chord Quality"
                                   : "Identify the Harmonic Progression");
      const float h_px = draw_font_size(18.0f);
      const ImVec2 hsz = sb_font->CalcTextSizeA(h_px, FLT_MAX, 0.0f, hdr);
      dl->AddText(sb_font, h_px,
                  ImVec2(std::round(mid.x - hsz.x * 0.5f), std::round(mid.y + 46.0f * scale)),
                  to_u32(c.text_primary), hdr);

      const char* sub =
          (prompt.mode == core::EarDrillMode::Melody)
              ? "Notation stays hidden until you match every note  \xC2\xB7  Press Space or CC "
                "67 to replay"
              : "Choose an answer below or play the harmony on your MIDI piano  \xC2\xB7  Space / "
                "CC 67 to replay";
      const float s_px = draw_font_size(13.5f);
      const float wrap_w = std::max(200.0f * scale, canvas_w - 48.0f * scale);
      const ImVec2 ssz = ui_font->CalcTextSizeA(s_px, FLT_MAX, wrap_w, sub);
      dl->AddText(ui_font, s_px,
                  ImVec2(std::round(mid.x - ssz.x * 0.5f), std::round(mid.y + 72.0f * scale)),
                  to_u32(c.text_secondary), sub, nullptr, wrap_w);
    }

    if (prompt.mode == core::EarDrillMode::ChordQuality) {
      ImGui::Dummy(ImVec2(0.0f, 10.0f * scale));
      const float gap = 8.0f * scale;
      const std::size_t cols = chord_two_rows ? 3U : 6U;
      const float pill_w =
          (canvas_w - gap * static_cast<float>(cols - 1U)) / static_cast<float>(cols);
      for (std::size_t i = 0; i < kQuals.size(); ++i) {
        if (i % cols != 0U) {
          ImGui::SameLine(0.0f, gap);
        }
        const std::string lbl =
            std::format("{}##eq_{}", core::ear_chord_quality_label(kQuals[i]), i);
        if (pill_button(lbl.c_str(), ButtonTone::Secondary, IconId::None, 36.0f, pill_w / scale,
                        true)) {
          const auto res = engine_.submit_quality_choice(kQuals[i]);
          if (res.status == core::EarEvalStatus::WrongNote) {
            status_banner_ = res.hint_text;
          } else if (res.status == core::EarEvalStatus::SolvedAndRevealed) {
            status_banner_ = "Chord quality identified! Notation revealed below";
          }
        }
      }
    } else if (prompt.mode == core::EarDrillMode::Progression) {
      ImGui::Dummy(ImVec2(0.0f, 10.0f * scale));
      const float gap = 10.0f * scale;
      const float col_w = (canvas_w - gap) * 0.5f;
      for (std::size_t i = 0; i < prompt.progression_choices.size(); ++i) {
        if (i % 2U == 1U) {
          ImGui::SameLine(0.0f, gap);
        }
        const std::string lbl =
            std::format("{}##ep_{}", prettify_arrows(prompt.progression_choices[i]), i);
        if (pill_button(lbl.c_str(), ButtonTone::Secondary, IconId::None, 36.0f, col_w / scale,
                        true)) {
          const auto res = engine_.submit_progression_choice(i);
          if (res.status == core::EarEvalStatus::WrongNote) {
            status_banner_ = res.hint_text;
          } else if (res.status == core::EarEvalStatus::SolvedAndRevealed) {
            status_banner_ = "Progression identified! Notation revealed below";
          }
        }
      }
    }
    return;
  }

  // Revealed state: Bar 1 = Tonic Anchor Chord, Bar 2 = Solved Melody or Harmonic Sequence
  StaffMeasure m_tonic{};
  StaffChord tonic_chord{};
  tonic_chord.duration = NoteDuration::Whole;
  tonic_chord.annotation = std::format("Tonic: {}", prompt.tonic_chord_symbol);
  for (const auto& sn : prompt.tonic_chord_notes) {
    tonic_chord.notes.push_back(StaffNote{
        .note = sn,
        .clef = core::Clef::Treble,
        .feedback = NoteFeedback::Neutral,
        .played_label = {},
        .duration = std::nullopt,
    });
  }
  m_tonic.chords.push_back(std::move(tonic_chord));

  StaffMeasure m_melody{};
  if (prompt.mode == core::EarDrillMode::Melody) {
    for (const auto& sn : prompt.melody_notes) {
      StaffChord c_note{};
      c_note.duration = NoteDuration::Quarter;
      c_note.annotation = core::format_note(sn);
      c_note.notes.push_back(StaffNote{
          .note = sn,
          .clef = core::Clef::Treble,
          .feedback = NoteFeedback::Correct,
          .played_label = {},
          .duration = std::nullopt,
      });
      m_melody.chords.push_back(std::move(c_note));
    }
  } else {
    for (const auto& ev : prompt.chord_sequence) {
      StaffChord c_chord{};
      c_chord.duration = (prompt.mode == core::EarDrillMode::ChordQuality) ? NoteDuration::Whole
                                                                           : NoteDuration::Quarter;
      c_chord.annotation = (prompt.mode == core::EarDrillMode::ChordQuality)
                               ? std::format("{} ({})", ev.roman_label, ev.chord_symbol)
                               : ev.roman_label;
      for (std::size_t n = 0; n < ev.spelled.size(); ++n) {
        const core::MidiPitch mp = (n < ev.midi.size()) ? ev.midi[n] : 60U;
        c_chord.notes.push_back(StaffNote{
            .note = ev.spelled[n],
            .clef = (mp < 60U) ? core::Clef::Bass : core::Clef::Treble,
            .feedback = NoteFeedback::Correct,
            .played_label = {},
            .duration = std::nullopt,
        });
      }
      m_melody.chords.push_back(std::move(c_chord));
    }
  }

  std::array<StaffMeasure, 2> measures{std::move(m_tonic), std::move(m_melody)};
  draw_staff_canvas("##ear_revealed_staff", smufl_font, ui_font, canvas_w, measures, opts);
}

} // namespace selfano::ui
