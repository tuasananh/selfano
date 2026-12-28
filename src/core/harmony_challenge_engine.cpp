#include "core/harmony_challenge_engine.hpp"

#include "core/key_signature.hpp"
#include "core/lesson_engine.hpp"
#include "core/pitch.hpp"

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <format>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace selfano::core {

namespace {

std::vector<HarmonyChallengePreset> build_harmony_presets() {
  std::vector<HarmonyChallengePreset> list;

  // 1. Tier 1: Primary Cadence in C Major (I - IV - V7 - I)
  list.push_back(HarmonyChallengePreset{
      .id = "harm_t1_primary",
      .title = "Primary Cadence (I \xE2\x80\x93 IV \xE2\x80\x93 V7 \xE2\x80\x93 I)",
      .subtitle = "Feel the home \xE2\x86\x92 away \xE2\x86\x92 tension \xE2\x86\x92 home arc in C "
                  "Major.",
      .min_tier = 1,
      .key = *make_key_signature(0, Mode::Major),
      .steps =
          {
              {.roman = "I",
               .chord_name = "C Major",
               .plain_hint = "Play C, E, and G anywhere on the keyboard.",
               .required_pitch_classes = {0, 4, 7},
               .required_bass_pc = std::nullopt,
               .example_voicing = {48, 60, 64, 67}},
              {.roman = "IV",
               .chord_name = "F Major",
               .plain_hint = "Move up to F, A, and C — warm subdominant color.",
               .required_pitch_classes = {5, 9, 0},
               .required_bass_pc = std::nullopt,
               .example_voicing = {53, 60, 65, 69}},
              {.roman = "V7",
               .chord_name = "G7",
               .plain_hint = "Play G, B, and F (D optional) — hear B and F pull back to C and E!",
               .required_pitch_classes = {7, 11, 5},
               .optional_pitch_classes = {2},
               .required_bass_pc = std::nullopt,
               .example_voicing = {55, 59, 65, 67}},
              {.roman = "I",
               .chord_name = "C Major",
               .plain_hint = "Resolve cleanly home to C, E, and G.",
               .required_pitch_classes = {0, 4, 7},
               .required_bass_pc = std::nullopt,
               .example_voicing = {48, 60, 64, 67}},
          },
  });

  // 2. Tier 2: Smooth Inversions (I6 - IV - I6/4 - V7 - I)
  list.push_back(HarmonyChallengePreset{
      .id = "harm_t2_inversions",
      .title = "Inversions & Bass Lines (I6 \xE2\x80\x93 IV \xE2\x80\x93 I6/4 \xE2\x80\x93 V7)",
      .subtitle = "Put the 3rd or 5th in your lowest (bass) note to create a singing bass line.",
      .min_tier = 2,
      .key = *make_key_signature(0, Mode::Major),
      .steps =
          {
              {.roman = "I6",
               .chord_name = "C / E",
               .plain_hint = "Play C-E-G with E as your lowest bass note (1st inversion).",
               .required_pitch_classes = {0, 4, 7},
               .required_bass_pc = 4,
               .example_voicing = {52, 60, 67}},
              {.roman = "IV",
               .chord_name = "F Major",
               .plain_hint = "Step the bass up a half-step from E to F (F-A-C).",
               .required_pitch_classes = {5, 9, 0},
               .required_bass_pc = 5,
               .example_voicing = {53, 60, 65, 69}},
              {.roman = "I6/4",
               .chord_name = "C / G",
               .plain_hint = "Cadential 6/4: play C-E-G with G in the bass!",
               .required_pitch_classes = {0, 4, 7},
               .required_bass_pc = 7,
               .example_voicing = {55, 60, 64, 67}},
              {.roman = "V7",
               .chord_name = "G7",
               .plain_hint = "Hold G in the bass and resolve upper voices to B and F.",
               .required_pitch_classes = {7, 11, 5},
               .optional_pitch_classes = {2},
               .required_bass_pc = 7,
               .example_voicing = {55, 59, 65, 67}},
              {.roman = "I",
               .chord_name = "C Major",
               .plain_hint = "Drop the bass to C (C-E-G) for a complete cadence.",
               .required_pitch_classes = {0, 4, 7},
               .required_bass_pc = 0,
               .example_voicing = {48, 60, 64, 67}},
          },
  });

  // 3. Tier 3: Harmonic Minor Cadence in A Minor (i - iv - V7 - i)
  list.push_back(HarmonyChallengePreset{
      .id = "harm_t3_minor_cadence",
      .title = "Harmonic Minor Cadence (i \xE2\x80\x93 iv \xE2\x80\x93 V7 \xE2\x80\x93 i)",
      .subtitle = "Feel the raised 7th (G#) pull magnetically home into A Minor.",
      .min_tier = 3,
      .key = *make_key_signature(0, Mode::Minor),
      .steps =
          {
              {.roman = "i",
               .chord_name = "A Minor",
               .plain_hint = "Establish A Minor (A-C-E).",
               .required_pitch_classes = {9, 0, 4},
               .required_bass_pc = std::nullopt,
               .example_voicing = {45, 57, 60, 64}},
              {.roman = "iv",
               .chord_name = "D Minor",
               .plain_hint = "Move gently to D Minor (D-F-A).",
               .required_pitch_classes = {2, 5, 9},
               .required_bass_pc = std::nullopt,
               .example_voicing = {50, 57, 62, 65}},
              {.roman = "V7",
               .chord_name = "E7",
               .plain_hint = "Play E, G#, and D (B optional) — hear G# pull up to A!",
               .required_pitch_classes = {4, 8, 2},
               .optional_pitch_classes = {11},
               .required_bass_pc = std::nullopt,
               .example_voicing = {52, 56, 62, 64}},
              {.roman = "i",
               .chord_name = "A Minor",
               .plain_hint = "Resolve cleanly home to A Minor (A-C-E).",
               .required_pitch_classes = {9, 0, 4},
               .required_bass_pc = std::nullopt,
               .example_voicing = {45, 57, 60, 64}},
          },
  });

  // 4. Tier 4: Secondary Dominant (I - V7/V - V - I)
  list.push_back(HarmonyChallengePreset{
      .id = "harm_t4_sec_dom",
      .title = "Secondary Dominant (V7/V \xE2\x86\x92 V)",
      .subtitle = "Borrow the dominant of G (D7 with F#) to give V a bright lift.",
      .min_tier = 4,
      .key = *make_key_signature(0, Mode::Major),
      .steps =
          {
              {.roman = "I",
               .chord_name = "C Major",
               .plain_hint = "Establish C Major (C-E-G).",
               .required_pitch_classes = {0, 4, 7},
               .required_bass_pc = std::nullopt,
               .example_voicing = {48, 60, 64, 67}},
              {.roman = "V7/V",
               .chord_name = "D7",
               .plain_hint = "Play D, F#, and C (A optional) — hear F# pull brightly up to G!",
               .required_pitch_classes = {2, 6, 0},
               .optional_pitch_classes = {9},
               .required_bass_pc = std::nullopt,
               .example_voicing = {50, 60, 66, 69}},
              {.roman = "V",
               .chord_name = "G Major",
               .plain_hint = "Resolve F# up to G and C down to B (G-B-D).",
               .required_pitch_classes = {7, 11, 2},
               .required_bass_pc = std::nullopt,
               .example_voicing = {55, 59, 62, 67}},
              {.roman = "I",
               .chord_name = "C Major",
               .plain_hint = "Return home to C Major (C-E-G).",
               .required_pitch_classes = {0, 4, 7},
               .required_bass_pc = std::nullopt,
               .example_voicing = {48, 60, 64, 67}},
          },
  });

  // 5. Tier 5: Modal Mixture (I - iv - V7 - I)
  list.push_back(HarmonyChallengePreset{
      .id = "harm_t5_modal_mixture",
      .title = "Borrowed Minor iv (I \xE2\x80\x93 iv \xE2\x80\x93 V7 \xE2\x80\x93 I)",
      .subtitle = "Borrow F Minor (Ab) inside C Major for bittersweet Romantic longing.",
      .min_tier = 5,
      .key = *make_key_signature(0, Mode::Major),
      .steps =
          {
              {.roman = "I",
               .chord_name = "C Major",
               .plain_hint = "Establish warm C Major (C-E-G).",
               .required_pitch_classes = {0, 4, 7},
               .required_bass_pc = std::nullopt,
               .example_voicing = {48, 60, 64, 67}},
              {.roman = "iv",
               .chord_name = "F Minor",
               .plain_hint = "Lower A to Ab (F-Ab-C) — feel the bittersweet Romantic sigh!",
               .required_pitch_classes = {5, 8, 0},
               .required_bass_pc = std::nullopt,
               .example_voicing = {53, 60, 65, 68}},
              {.roman = "V7",
               .chord_name = "G7",
               .plain_hint = "Step Ab down to G in G7 (G-B-F, D optional).",
               .required_pitch_classes = {7, 11, 5},
               .optional_pitch_classes = {2},
               .required_bass_pc = std::nullopt,
               .example_voicing = {55, 59, 65, 67}},
              {.roman = "I",
               .chord_name = "C Major",
               .plain_hint = "Resolve warmly home to C Major (C-E-G).",
               .required_pitch_classes = {0, 4, 7},
               .required_bass_pc = std::nullopt,
               .example_voicing = {48, 60, 64, 67}},
          },
  });

  // 6. Tier 6: Neapolitan Sixth in G Minor (i - bII6 - V7 - i) — Chopin Op. 23 signature!
  list.push_back(HarmonyChallengePreset{
      .id = "harm_t6_neapolitan",
      .title = "Neapolitan Sixth (bII6 \xE2\x86\x92 V7 \xE2\x86\x92 i)",
      .subtitle = "The dramatic lowered-2nd chord in G Minor (Ab/C) — Chopin's Ballade opening!",
      .min_tier = 6,
      .key = *make_key_signature(-2, Mode::Minor),
      .steps =
          {
              {.roman = "i",
               .chord_name = "G Minor",
               .plain_hint = "Establish G Minor (G-Bb-D).",
               .required_pitch_classes = {7, 10, 2},
               .required_bass_pc = std::nullopt,
               .example_voicing = {43, 55, 58, 62}},
              {.roman = "bII6",
               .chord_name = "Ab / C",
               .plain_hint = "Play Ab-C-Eb with C in the bass — luminous Romantic color!",
               .required_pitch_classes = {8, 0, 3},
               .required_bass_pc = 0,
               .example_voicing = {48, 56, 60, 63}},
              {.roman = "V7",
               .chord_name = "D7",
               .plain_hint = "Drop Ab straight to F# for D7 (D-F#-C, A optional).",
               .required_pitch_classes = {2, 6, 0},
               .optional_pitch_classes = {9},
               .required_bass_pc = std::nullopt,
               .example_voicing = {50, 54, 60, 62}},
              {.roman = "i",
               .chord_name = "G Minor",
               .plain_hint = "Resolve home to G Minor (G-Bb-D).",
               .required_pitch_classes = {7, 10, 2},
               .required_bass_pc = std::nullopt,
               .example_voicing = {43, 55, 58, 62}},
          },
  });

  // 7. Tier 8: Romantic Minor Predominant (i - VI - iiø7 - V7 - i) in G Minor
  list.push_back(HarmonyChallengePreset{
      .id = "harm_t8_deceptive_aug6",
      .title = "Romantic Half-Dim Cadence (i \xE2\x80\x93 VI \xE2\x80\x93 ii\xC3\xB8"
               "7 \xE2\x80\x93 V7 \xE2\x80\x93 i)",
      .subtitle = "Chopin's rich minor-mode arc through Eb Major and A half-diminished 7th.",
      .min_tier = 8,
      .key = *make_key_signature(-2, Mode::Minor),
      .steps =
          {
              {.roman = "i",
               .chord_name = "G Minor",
               .plain_hint = "Establish G Minor (G-Bb-D).",
               .required_pitch_classes = {7, 10, 2},
               .required_bass_pc = std::nullopt,
               .example_voicing = {43, 55, 58, 62}},
              {.roman = "VI",
               .chord_name = "Eb Major",
               .plain_hint = "Lift into luminous Eb Major (Eb-G-Bb).",
               .required_pitch_classes = {3, 7, 10},
               .required_bass_pc = std::nullopt,
               .example_voicing = {51, 58, 63, 67}},
              {.roman = "ii\xC3\xB8"
                        "7",
               .chord_name = "Am7b5",
               .plain_hint = "Play A, C, Eb, and G — aching Romantic predominant tension.",
               .required_pitch_classes = {9, 0, 3, 7},
               .required_bass_pc = std::nullopt,
               .example_voicing = {45, 57, 60, 63, 67}},
              {.roman = "V7",
               .chord_name = "D7",
               .plain_hint = "Resolve into D7 (D-F#-C, A optional).",
               .required_pitch_classes = {2, 6, 0},
               .optional_pitch_classes = {9},
               .required_bass_pc = std::nullopt,
               .example_voicing = {50, 54, 60, 62}},
              {.roman = "i",
               .chord_name = "G Minor",
               .plain_hint = "Resolve home to G Minor (G-Bb-D).",
               .required_pitch_classes = {7, 10, 2},
               .required_bass_pc = std::nullopt,
               .example_voicing = {43, 55, 58, 62}},
          },
  });

  return list;
}

std::string pitch_class_label(int pc, const KeySignature& key) {
  const int norm = ((pc % 12) + 12) % 12;
  if (const auto sp = spell_midi_in_key(static_cast<MidiPitch>(60 + norm), key); sp.has_value()) {
    return std::format("{}{}", letter_char(sp->letter), accidental_ascii(sp->accidental));
  }
  return "note";
}

} // namespace

const std::vector<HarmonyChallengePreset>& harmony_challenge_presets() {
  static const std::vector<HarmonyChallengePreset> kPresets = build_harmony_presets();
  return kPresets;
}

std::size_t recommended_harmony_preset_for_tier(std::uint8_t tier) noexcept {
  const auto& list = harmony_challenge_presets();
  std::size_t best = 0U;
  for (std::size_t i = 0U; i < list.size(); ++i) {
    if (list[i].min_tier <= tier) {
      best = i;
    }
  }
  return best;
}

HarmonyChallengeEngine::HarmonyChallengeEngine() {
  select_preset(0U);
}

void HarmonyChallengeEngine::select_preset(std::size_t index) {
  const auto& list = harmony_challenge_presets();
  preset_index_ = std::min(index, list.empty() ? 0U : list.size() - 1U);
  target_key_.reset();
  rebuild_active_preset();
  reset();
}

void HarmonyChallengeEngine::select_preset_by_id(std::string_view id) {
  const auto& list = harmony_challenge_presets();
  for (std::size_t i = 0U; i < list.size(); ++i) {
    if (list[i].id == id) {
      select_preset(i);
      return;
    }
  }
}

void HarmonyChallengeEngine::set_target_key(KeySignature target_key) {
  target_key_ = target_key;
  rebuild_active_preset();
  reset();
}

void HarmonyChallengeEngine::clear_target_key() {
  if (!target_key_.has_value()) {
    return;
  }
  target_key_.reset();
  rebuild_active_preset();
  reset();
}

void HarmonyChallengeEngine::rebuild_active_preset() {
  const auto& base = harmony_challenge_presets()[preset_index_];
  active_preset_ = base;
  if (!target_key_.has_value()) {
    return;
  }
  const KeySignature tgt = *target_key_;
  const auto key_tonic_pc = [](KeySignature k) noexcept -> int {
    const auto t = tonic_of(k);
    return static_cast<int>(
        pitch_class(SpelledNote{.letter = t.letter, .accidental = t.accidental, .octave = 4}));
  };
  const int base_tonic = key_tonic_pc(base.key);
  const int tgt_tonic = key_tonic_pc(tgt);
  const int raw_delta = ((tgt_tonic - base_tonic) % 12 + 12) % 12;
  if (raw_delta == 0) {
    return;
  }
  const int shift = (raw_delta > 6) ? (raw_delta - 12) : raw_delta;
  active_preset_.key = tgt;
  active_preset_.subtitle =
      std::format("Transposed to {} \xC2\xB7 {}", format_key_name(tgt), base.subtitle);

  for (auto& step : active_preset_.steps) {
    const bool is_half_dim = (step.chord_name.find("m7b5") != std::string::npos);
    const bool is_dom7 = (!is_half_dim && step.chord_name.find('7') != std::string::npos);
    const bool is_minor =
        (!is_half_dim && !is_dom7 && step.chord_name.find("Minor") != std::string::npos);
    for (int& pc : step.required_pitch_classes) {
      pc = ((pc + shift) % 12 + 12) % 12;
    }
    for (int& pc : step.optional_pitch_classes) {
      pc = ((pc + shift) % 12 + 12) % 12;
    }
    if (step.required_bass_pc.has_value()) {
      *step.required_bass_pc = ((*step.required_bass_pc + shift) % 12 + 12) % 12;
    }
    for (MidiPitch& m : step.example_voicing) {
      m = static_cast<MidiPitch>(std::clamp(static_cast<int>(m) + shift, 36, 84));
    }

    if (!step.required_pitch_classes.empty()) {
      const int root_pc = step.required_pitch_classes.front();
      const std::string root_lbl = pitch_class_label(root_pc, tgt);
      std::string name = root_lbl;
      if (is_half_dim) {
        name += "m7b5";
      } else if (is_dom7) {
        name += '7';
      } else if (is_minor) {
        name += " Minor";
      } else if (!step.required_bass_pc.has_value() || *step.required_bass_pc == root_pc) {
        name += " Major";
      }
      if (step.required_bass_pc.has_value() && *step.required_bass_pc != root_pc) {
        name += " / " + pitch_class_label(*step.required_bass_pc, tgt);
      }
      step.chord_name = std::move(name);

      std::string tones;
      for (std::size_t ti = 0U; ti < step.required_pitch_classes.size(); ++ti) {
        if (ti > 0U) {
          tones += '-';
        }
        tones += pitch_class_label(step.required_pitch_classes[ti], tgt);
      }
      if (step.required_bass_pc.has_value()) {
        step.plain_hint = std::format("Play {} with {} as your lowest bass note.", tones,
                                      pitch_class_label(*step.required_bass_pc, tgt));
      } else {
        step.plain_hint =
            std::format("Play {} ({}) in {}.", tones, step.chord_name, format_key_name(tgt));
      }
    }
  }
}

void HarmonyChallengeEngine::reset() {
  step_index_ = 0U;
  completed_ = false;
  last_feedback_ = std::format("Play {} ({})", current_step().roman, current_step().chord_name);
}

const HarmonyChallengePreset& HarmonyChallengeEngine::preset() const noexcept {
  return active_preset_;
}

const HarmonyPromptStep& HarmonyChallengeEngine::current_step() const noexcept {
  const auto& st = preset().steps;
  return st[std::min(step_index_, st.size() - 1U)];
}

HarmonyEvalResult HarmonyChallengeEngine::submit_chord(std::span<const MidiPitch> played_midi) {
  HarmonyEvalResult res{};
  if (played_midi.empty()) {
    return res;
  }
  if (completed_) {
    reset();
  }

  const auto& step = current_step();
  std::vector<int> played_pcs;
  played_pcs.reserve(played_midi.size());
  MidiPitch lowest = played_midi.front();
  for (const MidiPitch m : played_midi) {
    lowest = std::min(lowest, m);
    played_pcs.push_back(static_cast<int>(m % 12U));
  }

  std::vector<int> missing;
  for (const int req : step.required_pitch_classes) {
    if (std::ranges::find(played_pcs, req) == played_pcs.end()) {
      missing.push_back(req);
    }
  }

  if (!missing.empty()) {
    res.matched = false;
    res.feedback =
        std::format("Almost! Add {} for {} ({}).", pitch_class_label(missing.front(), preset().key),
                    step.roman, step.chord_name);
    last_feedback_ = res.feedback;
    return res;
  }

  for (const int pc : played_pcs) {
    const bool in_req =
        std::ranges::find(step.required_pitch_classes, pc) != step.required_pitch_classes.end();
    const bool in_opt =
        std::ranges::find(step.optional_pitch_classes, pc) != step.optional_pitch_classes.end();
    if (!in_req && !in_opt) {
      res.matched = false;
      res.feedback = std::format("Extra note {} outside {} ({}) — try clean chord tones.",
                                 pitch_class_label(pc, preset().key), step.roman, step.chord_name);
      last_feedback_ = res.feedback;
      return res;
    }
  }

  if (step.required_bass_pc.has_value()) {
    const int lowest_pc = static_cast<int>(lowest % 12U);
    if (lowest_pc != *step.required_bass_pc) {
      res.matched = false;
      res.bass_mismatch = true;
      res.feedback =
          std::format("Great chord tones — now put {} as your lowest bass note for {}.",
                      pitch_class_label(*step.required_bass_pc, preset().key), step.roman);
      last_feedback_ = res.feedback;
      return res;
    }
  }

  res.matched = true;
  if (step_index_ + 1U < preset().steps.size()) {
    ++step_index_;
    res.feedback = std::format("Clean {}! Now resolve to {} ({}).", step.roman,
                               current_step().roman, current_step().chord_name);
  } else {
    completed_ = true;
    res.preset_completed = true;
    res.feedback = std::format("Progression complete! You just played {}.", preset().title);
  }
  last_feedback_ = res.feedback;
  return res;
}

std::vector<LessonPlaybackNote> HarmonyChallengeEngine::build_example_playback() const {
  std::vector<LessonPlaybackNote> notes;
  const auto& steps = preset().steps;
  if (steps.empty()) {
    return notes;
  }
  const std::size_t first = std::min(step_index_, steps.size() - 1U);
  const std::size_t count = (first + 1U < steps.size()) ? 2U : 1U;
  for (std::size_t k = 0U; k < count; ++k) {
    const double start_ms = static_cast<double>(k) * 850.0;
    for (const MidiPitch m : steps[first + k].example_voicing) {
      notes.push_back(LessonPlaybackNote{
          .midi = m,
          .velocity = 84U,
          .start_ms = start_ms,
          .duration_ms = 760.0,
          .channel = 0U,
      });
    }
  }
  return notes;
}

} // namespace selfano::core
