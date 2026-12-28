#include "core/rhythm_tap_engine.hpp"

#include "core/pitch.hpp"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <format>
#include <string_view>
#include <vector>

namespace selfano::core {

namespace {

std::vector<RhythmTapPreset> build_presets() {
  std::vector<RhythmTapPreset> list;

  // 1. Tier 1: Quarter, Half & Eighth Pulse (4/4, 2 bars)
  list.push_back(RhythmTapPreset{
      .id = "rhy_t1_basics",
      .title = "Quarter, Half & Eighth Pulse",
      .subtitle = "Tap any single key steadily with the metronome — pitch off, pure groove.",
      .min_tier = 1,
      .beats_per_bar = 4,
      .beat_unit = 4,
      .total_bars = 2,
      .default_bpm = 76.0,
      .two_hand_polyrhythm = false,
      .pattern =
          {
              {.beat_pos = 0.0, .hand = RhythmHandLane::Single, .count_label = "1"},
              {.beat_pos = 1.0, .hand = RhythmHandLane::Single, .count_label = "2"},
              {.beat_pos = 2.0, .hand = RhythmHandLane::Single, .count_label = "3"},
              {.beat_pos = 4.0, .hand = RhythmHandLane::Single, .count_label = "1"},
              {.beat_pos = 5.0, .hand = RhythmHandLane::Single, .count_label = "2"},
              {.beat_pos = 5.5, .hand = RhythmHandLane::Single, .count_label = "&"},
              {.beat_pos = 6.0, .hand = RhythmHandLane::Single, .count_label = "3"},
              {.beat_pos = 7.0, .hand = RhythmHandLane::Single, .count_label = "4"},
          },
  });

  // 2. Tier 2: 3/4 Waltz Pulse (3 beats per bar, 2 bars)
  list.push_back(RhythmTapPreset{
      .id = "rhy_t2_waltz",
      .title = "3/4 Waltz Sway & Downbeat Lean",
      .subtitle = "Feel the buoyant ONE-two-three dance pulse before playing Tier 1–3 waltzes.",
      .min_tier = 2,
      .beats_per_bar = 3,
      .beat_unit = 4,
      .total_bars = 2,
      .default_bpm = 84.0,
      .two_hand_polyrhythm = false,
      .pattern =
          {
              {.beat_pos = 0.0, .hand = RhythmHandLane::Single, .count_label = "1"},
              {.beat_pos = 1.0, .hand = RhythmHandLane::Single, .count_label = "2"},
              {.beat_pos = 2.0, .hand = RhythmHandLane::Single, .count_label = "3"},
              {.beat_pos = 3.0, .hand = RhythmHandLane::Single, .count_label = "1"},
              {.beat_pos = 4.5, .hand = RhythmHandLane::Single, .count_label = "&"},
              {.beat_pos = 5.0, .hand = RhythmHandLane::Single, .count_label = "3"},
          },
  });

  // 3. Tier 2: Dotted Quarters & Eighth-Note Syncopation (4/4, 2 bars)
  list.push_back(RhythmTapPreset{
      .id = "rhy_t2_dotted",
      .title = "Dotted Quarters & Syncopation",
      .subtitle = "Feel the 1-and-2-AND sway before playing dotted melodies hands-together.",
      .min_tier = 2,
      .beats_per_bar = 4,
      .beat_unit = 4,
      .total_bars = 2,
      .default_bpm = 74.0,
      .two_hand_polyrhythm = false,
      .pattern =
          {
              {.beat_pos = 0.0, .hand = RhythmHandLane::Single, .count_label = "1"},
              {.beat_pos = 1.5, .hand = RhythmHandLane::Single, .count_label = "&"},
              {.beat_pos = 2.0, .hand = RhythmHandLane::Single, .count_label = "3"},
              {.beat_pos = 3.5, .hand = RhythmHandLane::Single, .count_label = "&"},
              {.beat_pos = 4.0, .hand = RhythmHandLane::Single, .count_label = "1"},
              {.beat_pos = 5.5, .hand = RhythmHandLane::Single, .count_label = "&"},
              {.beat_pos = 6.0, .hand = RhythmHandLane::Single, .count_label = "3"},
              {.beat_pos = 7.0, .hand = RhythmHandLane::Single, .count_label = "4"},
          },
  });

  // 4. Tier 4: 6/8 Compound Sway (6 beats per bar, 2 bars)
  list.push_back(RhythmTapPreset{
      .id = "rhy_t4_compound",
      .title = "6/8 Compound Sway",
      .subtitle = "Two big dotted pulses (1-2-3, 4-5-6) — essential for barcarolles and ballades.",
      .min_tier = 4,
      .beats_per_bar = 6,
      .beat_unit = 8,
      .total_bars = 2,
      .default_bpm = 112.0,
      .two_hand_polyrhythm = false,
      .pattern =
          {
              {.beat_pos = 0.0, .hand = RhythmHandLane::Single, .count_label = "1"},
              {.beat_pos = 2.0, .hand = RhythmHandLane::Single, .count_label = "3"},
              {.beat_pos = 3.0, .hand = RhythmHandLane::Single, .count_label = "4"},
              {.beat_pos = 5.0, .hand = RhythmHandLane::Single, .count_label = "6"},
              {.beat_pos = 6.0, .hand = RhythmHandLane::Single, .count_label = "1"},
              {.beat_pos = 7.0, .hand = RhythmHandLane::Single, .count_label = "2"},
              {.beat_pos = 8.0, .hand = RhythmHandLane::Single, .count_label = "3"},
              {.beat_pos = 9.0, .hand = RhythmHandLane::Single, .count_label = "4"},
          },
  });

  // 5. Tier 5: 16th-Note Bursts (4/4, 2 bars)
  list.push_back(RhythmTapPreset{
      .id = "rhy_t5_sixteenth_bursts",
      .title = "16th-Note Bursts (1 e & a 2)",
      .subtitle = "Lock crisp four-note bursts into the downbeat for Baroque and Classical runs.",
      .min_tier = 5,
      .beats_per_bar = 4,
      .beat_unit = 4,
      .total_bars = 2,
      .default_bpm = 64.0,
      .two_hand_polyrhythm = false,
      .pattern =
          {
              {.beat_pos = 0.0, .hand = RhythmHandLane::Single, .count_label = "1"},
              {.beat_pos = 0.25, .hand = RhythmHandLane::Single, .count_label = "e"},
              {.beat_pos = 0.5, .hand = RhythmHandLane::Single, .count_label = "&"},
              {.beat_pos = 0.75, .hand = RhythmHandLane::Single, .count_label = "a"},
              {.beat_pos = 1.0, .hand = RhythmHandLane::Single, .count_label = "2"},
              {.beat_pos = 2.0, .hand = RhythmHandLane::Single, .count_label = "3"},
              {.beat_pos = 2.25, .hand = RhythmHandLane::Single, .count_label = "e"},
              {.beat_pos = 2.5, .hand = RhythmHandLane::Single, .count_label = "&"},
              {.beat_pos = 2.75, .hand = RhythmHandLane::Single, .count_label = "a"},
              {.beat_pos = 3.0, .hand = RhythmHandLane::Single, .count_label = "4"},
              {.beat_pos = 4.0, .hand = RhythmHandLane::Single, .count_label = "1"},
              {.beat_pos = 6.0, .hand = RhythmHandLane::Single, .count_label = "3"},
          },
  });

  // 6. Tier 6: 12/8 Bel Canto Flow (4 compound beats per bar, 2 bars)
  list.push_back(RhythmTapPreset{
      .id = "rhy_t6_bel_canto_12_8",
      .title = "12/8 Bel Canto Compound Flow",
      .subtitle =
          "Four flowing triplet pulses per bar — ideal for nocturnes and Romantic cantabile.",
      .min_tier = 6,
      .beats_per_bar = 4,
      .beat_unit = 4,
      .total_bars = 2,
      .default_bpm = 62.0,
      .two_hand_polyrhythm = false,
      .pattern =
          {
              {.beat_pos = 0.0, .hand = RhythmHandLane::Single, .count_label = "1"},
              {.beat_pos = 2.0 / 3.0, .hand = RhythmHandLane::Single, .count_label = "3"},
              {.beat_pos = 1.0, .hand = RhythmHandLane::Single, .count_label = "4"},
              {.beat_pos = 2.0, .hand = RhythmHandLane::Single, .count_label = "7"},
              {.beat_pos = 2.0 + 1.0 / 3.0, .hand = RhythmHandLane::Single, .count_label = "8"},
              {.beat_pos = 2.0 + 2.0 / 3.0, .hand = RhythmHandLane::Single, .count_label = "9"},
              {.beat_pos = 3.0, .hand = RhythmHandLane::Single, .count_label = "10"},
              {.beat_pos = 4.0, .hand = RhythmHandLane::Single, .count_label = "1"},
              {.beat_pos = 5.0, .hand = RhythmHandLane::Single, .count_label = "4"},
              {.beat_pos = 6.0, .hand = RhythmHandLane::Single, .count_label = "7"},
          },
  });

  // 4. Tier 8: Chopin 3-against-2 Polyrhythm (2 beats per bar, 2 bars; LH < C4, RH >= C4)
  list.push_back(RhythmTapPreset{
      .id = "rhy_t8_poly_3_2",
      .title = "Chopin 3-against-2 Polyrhythm",
      .subtitle = "Two-key mode: LH (< C4) taps 2 steady pulses while RH (>= C4) taps 3 even "
                  "triplets ('Pass the gold-en but-ter').",
      .min_tier = 8,
      .beats_per_bar = 2,
      .beat_unit = 4,
      .total_bars = 2,
      .default_bpm = 64.0,
      .two_hand_polyrhythm = true,
      .pattern =
          {
              // Bar 1 (beats 0..2): LH at 0, 1; RH at 0, 2/3, 4/3
              {.beat_pos = 0.0, .hand = RhythmHandLane::LeftHand, .count_label = "L1"},
              {.beat_pos = 0.0, .hand = RhythmHandLane::RightHand, .count_label = "R1"},
              {.beat_pos = 2.0 / 3.0, .hand = RhythmHandLane::RightHand, .count_label = "R2"},
              {.beat_pos = 1.0, .hand = RhythmHandLane::LeftHand, .count_label = "L2"},
              {.beat_pos = 4.0 / 3.0, .hand = RhythmHandLane::RightHand, .count_label = "R3"},
              // Bar 2 (beats 2..4)
              {.beat_pos = 2.0, .hand = RhythmHandLane::LeftHand, .count_label = "L1"},
              {.beat_pos = 2.0, .hand = RhythmHandLane::RightHand, .count_label = "R1"},
              {.beat_pos = 2.0 + 2.0 / 3.0, .hand = RhythmHandLane::RightHand, .count_label = "R2"},
              {.beat_pos = 3.0, .hand = RhythmHandLane::LeftHand, .count_label = "L2"},
              {.beat_pos = 2.0 + 4.0 / 3.0, .hand = RhythmHandLane::RightHand, .count_label = "R3"},
          },
  });

  // 5. Tier 9: Chopin 4-against-3 Polyrhythm (3 beats per bar, 2 bars; LH < C4, RH >= C4)
  list.push_back(RhythmTapPreset{
      .id = "rhy_t9_poly_4_3",
      .title = "4-against-3 Polyrhythm",
      .subtitle = "Two-key mode: LH (< C4) taps 3 pulses while RH (>= C4) subdivides 4 evenly.",
      .min_tier = 9,
      .beats_per_bar = 3,
      .beat_unit = 4,
      .total_bars = 2,
      .default_bpm = 68.0,
      .two_hand_polyrhythm = true,
      .pattern =
          {
              // Bar 1 (beats 0..3): LH at 0, 1, 2; RH at 0, 0.75, 1.5, 2.25
              {.beat_pos = 0.0, .hand = RhythmHandLane::LeftHand, .count_label = "L1"},
              {.beat_pos = 0.0, .hand = RhythmHandLane::RightHand, .count_label = "R1"},
              {.beat_pos = 0.75, .hand = RhythmHandLane::RightHand, .count_label = "R2"},
              {.beat_pos = 1.0, .hand = RhythmHandLane::LeftHand, .count_label = "L2"},
              {.beat_pos = 1.5, .hand = RhythmHandLane::RightHand, .count_label = "R3"},
              {.beat_pos = 2.0, .hand = RhythmHandLane::LeftHand, .count_label = "L3"},
              {.beat_pos = 2.25, .hand = RhythmHandLane::RightHand, .count_label = "R4"},
              // Bar 2 (beats 3..6)
              {.beat_pos = 3.0, .hand = RhythmHandLane::LeftHand, .count_label = "L1"},
              {.beat_pos = 3.0, .hand = RhythmHandLane::RightHand, .count_label = "R1"},
              {.beat_pos = 3.75, .hand = RhythmHandLane::RightHand, .count_label = "R2"},
              {.beat_pos = 4.0, .hand = RhythmHandLane::LeftHand, .count_label = "L2"},
              {.beat_pos = 4.5, .hand = RhythmHandLane::RightHand, .count_label = "R3"},
              {.beat_pos = 5.0, .hand = RhythmHandLane::LeftHand, .count_label = "L3"},
              {.beat_pos = 5.25, .hand = RhythmHandLane::RightHand, .count_label = "R4"},
          },
  });

  return list;
}

} // namespace

const std::vector<RhythmTapPreset>& rhythm_tap_presets() {
  static const std::vector<RhythmTapPreset> kPresets = build_presets();
  return kPresets;
}

std::size_t recommended_rhythm_preset_for_tier(std::uint8_t tier) noexcept {
  const auto& list = rhythm_tap_presets();
  std::size_t best = 0U;
  for (std::size_t i = 0U; i < list.size(); ++i) {
    if (list[i].min_tier <= tier) {
      best = i;
    }
  }
  return best;
}

RhythmTapEngine::RhythmTapEngine() {
  select_preset(0U);
}

void RhythmTapEngine::select_preset(std::size_t index) {
  const auto& list = rhythm_tap_presets();
  preset_index_ = std::min(index, list.empty() ? 0U : list.size() - 1U);
  bpm_ = preset().default_bpm;
  stop();
}

void RhythmTapEngine::select_preset_by_id(std::string_view id) {
  const auto& list = rhythm_tap_presets();
  for (std::size_t i = 0U; i < list.size(); ++i) {
    if (list[i].id == id) {
      select_preset(i);
      return;
    }
  }
}

void RhythmTapEngine::set_bpm(double bpm) noexcept {
  bpm_ = std::isfinite(bpm) ? std::clamp(bpm, 40.0, 160.0) : 76.0;
}

void RhythmTapEngine::start() {
  rebuild_targets();
  state_ = RhythmPlaybackState::CountIn;
  count_in_remaining_ = preset().beats_per_bar;
  count_in_accum_ms_ = 0.0;
  current_beat_ = 0.0;
  last_click_beat_ = -1;
  last_feedback_ = "Listen to the count-in…";
}

void RhythmTapEngine::stop() {
  state_ = RhythmPlaybackState::Idle;
  count_in_remaining_ = 0;
  count_in_accum_ms_ = 0.0;
  current_beat_ = 0.0;
  last_click_beat_ = -1;
  rebuild_targets();
  last_feedback_ = preset().two_hand_polyrhythm
                       ? "Press Start: tap LH (< C4) and RH (>= C4) together"
                       : "Press Start and tap any key on the beat";
}

void RhythmTapEngine::rebuild_targets() {
  targets_ = preset().pattern;
  tap_markers_.clear();
  extra_tap_count_ = 0U;
}

void RhythmTapEngine::record_tap_marker(TapFeedbackMarker marker) {
  constexpr std::size_t kMaxTapMarkers = 256U;
  if (tap_markers_.size() >= kMaxTapMarkers) {
    tap_markers_.erase(tap_markers_.begin());
  }
  tap_markers_.push_back(marker);
}

const RhythmTapPreset& RhythmTapEngine::preset() const noexcept {
  return rhythm_tap_presets()[preset_index_];
}

double RhythmTapEngine::tolerance_ms() const noexcept {
  return std::clamp(beat_ms() * 0.24, 85.0, 185.0);
}

double RhythmTapEngine::total_beats() const noexcept {
  return static_cast<double>(preset().beats_per_bar * preset().total_bars);
}

RhythmTickResult RhythmTapEngine::update(double dt_ms) {
  RhythmTickResult res{};
  if (dt_ms <= 0.0 || !std::isfinite(dt_ms)) {
    return res;
  }

  const double bms = beat_ms();
  bool transitioned_from_count_in = false;
  if (state_ == RhythmPlaybackState::CountIn) {
    if (count_in_accum_ms_ == 0.0 && count_in_remaining_ == preset().beats_per_bar) {
      res.metronome_click = true;
      res.metronome_accent = true;
    }
    count_in_accum_ms_ += dt_ms;
    while (count_in_accum_ms_ >= bms) {
      count_in_accum_ms_ -= bms;
      --count_in_remaining_;
      if (count_in_remaining_ <= 0) {
        state_ = RhythmPlaybackState::Running;
        current_beat_ = count_in_accum_ms_ / bms;
        last_click_beat_ = 0;
        res.metronome_click = true;
        res.metronome_accent = true;
        last_feedback_ = "Go! Tap on each beat marker";
        transitioned_from_count_in = true;
        break;
      }
      res.metronome_click = true;
      res.metronome_accent = false;
    }
    if (!transitioned_from_count_in) {
      return res;
    }
  }

  if (state_ != RhythmPlaybackState::Running) {
    return res;
  }

  if (!transitioned_from_count_in) {
    current_beat_ += dt_ms / bms;
  }
  const int cur_whole = static_cast<int>(std::floor(current_beat_));
  if (cur_whole > last_click_beat_ && cur_whole < static_cast<int>(total_beats())) {
    last_click_beat_ = cur_whole;
    res.metronome_click = true;
    res.metronome_accent = (cur_whole % preset().beats_per_bar) == 0;
  }

  // Mark targets whose late window has passed as missed.
  const double tol_beats = tolerance_ms() / bms;
  for (auto& t : targets_) {
    if (!t.hit && !t.missed && current_beat_ > t.beat_pos + tol_beats) {
      t.missed = true;
    }
  }

  if (current_beat_ >= total_beats() + tol_beats) {
    state_ = RhythmPlaybackState::Completed;
    res.just_completed = true;
    last_feedback_ = std::format("Pass complete — {:.0f}% steady timing", accuracy() * 100.0);
  }
  return res;
}

RhythmTapResult RhythmTapEngine::on_tap(MidiPitch midi) {
  RhythmTapResult res{};
  const RhythmHandLane lane =
      preset().two_hand_polyrhythm
          ? (midi < 60U ? RhythmHandLane::LeftHand : RhythmHandLane::RightHand)
          : RhythmHandLane::Single;
  res.hand = lane;

  if (state_ == RhythmPlaybackState::CountIn) {
    // Allow slightly early beat-1 pickup during the final tolerance window of count-in.
    const double bms = beat_ms();
    const double remain_ms = (static_cast<double>(count_in_remaining_) * bms) - count_in_accum_ms_;
    if (remain_ms > tolerance_ms()) {
      res.feedback = "Wait for the count-in to finish";
      last_feedback_ = res.feedback;
      return res;
    }
    // Match beat 0 early!
    for (auto& t : targets_) {
      if (!t.hit && !t.missed && t.hand == lane && t.beat_pos <= 0.001) {
        t.hit = true;
        t.error_ms = -remain_ms;
        t.grade =
            (remain_ms <= tolerance_ms() * 0.55) ? TapTimingGrade::OnBeat : TapTimingGrade::Early;
        record_tap_marker(TapFeedbackMarker{
            .beat_pos = -remain_ms / bms, .hand = lane, .grade = t.grade, .error_ms = t.error_ms});
        res.accepted = true;
        res.grade = t.grade;
        res.error_ms = t.error_ms;
        res.feedback = (t.grade == TapTimingGrade::OnBeat) ? "Right on beat 1!" : "Slightly early";
        last_feedback_ = res.feedback;
        return res;
      }
    }
    // Beat 0 was already tapped on this lane; record an extra tap with clear feedback.
    res.accepted = false;
    res.grade = TapTimingGrade::Extra;
    res.feedback = "Extra tap before beat 1 — relax into the pulse";
    ++extra_tap_count_;
    record_tap_marker(TapFeedbackMarker{.beat_pos = -remain_ms / bms,
                                        .hand = lane,
                                        .grade = TapTimingGrade::Extra,
                                        .error_ms = 0.0});
    last_feedback_ = res.feedback;
    return res;
  }

  if (state_ != RhythmPlaybackState::Running) {
    return res;
  }

  const double bms = beat_ms();
  const double tol_ms = tolerance_ms();

  std::size_t best_idx = targets_.size();
  double best_abs_err = tol_ms + 1.0;
  double best_signed_err = 0.0;

  for (std::size_t i = 0U; i < targets_.size(); ++i) {
    const auto& t = targets_[i];
    if (t.hit || t.missed || t.hand != lane) {
      continue;
    }
    const double err_ms = (current_beat_ - t.beat_pos) * bms;
    const double abs_err = std::abs(err_ms);
    if (abs_err <= tol_ms && abs_err < best_abs_err) {
      best_abs_err = abs_err;
      best_signed_err = err_ms;
      best_idx = i;
    }
  }

  if (best_idx < targets_.size()) {
    auto& t = targets_[best_idx];
    t.hit = true;
    t.error_ms = best_signed_err;
    if (best_abs_err <= tol_ms * 0.55) {
      t.grade = TapTimingGrade::OnBeat;
      res.feedback = "Right on the beat!";
    } else if (best_signed_err < 0.0) {
      t.grade = TapTimingGrade::Early;
      res.feedback = std::format("A touch early ({:.0f} ms)", -best_signed_err);
    } else {
      t.grade = TapTimingGrade::Late;
      res.feedback = std::format("A touch late (+{:.0f} ms)", best_signed_err);
    }
    res.accepted = true;
    res.grade = t.grade;
    res.error_ms = best_signed_err;
    record_tap_marker(TapFeedbackMarker{
        .beat_pos = current_beat_, .hand = lane, .grade = t.grade, .error_ms = best_signed_err});
    last_feedback_ = res.feedback;
    return res;
  }

  res.accepted = false;
  res.grade = TapTimingGrade::Extra;
  res.feedback = "Extra tap between beats — relax into the pulse";
  ++extra_tap_count_;
  record_tap_marker(TapFeedbackMarker{
      .beat_pos = current_beat_, .hand = lane, .grade = TapTimingGrade::Extra, .error_ms = 0.0});
  last_feedback_ = res.feedback;
  return res;
}

std::size_t RhythmTapEngine::hit_count() const noexcept {
  std::size_t c = 0U;
  for (const auto& t : targets_) {
    if (t.hit) {
      ++c;
    }
  }
  return c;
}

double RhythmTapEngine::accuracy() const noexcept {
  const std::size_t denom = targets_.size() + extra_tap_count_;
  if (denom == 0U) {
    return 1.0;
  }
  return static_cast<double>(hit_count()) / static_cast<double>(denom);
}

} // namespace selfano::core
