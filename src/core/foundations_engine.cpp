#include "core/foundations_engine.hpp"

#include "core/pitch.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <expected>
#include <filesystem>
#include <format>
#include <fstream>
#include <ios>
#include <nlohmann/json.hpp>
#include <optional>
#include <ranges>
#include <span>
#include <sstream>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace selfano::core {

namespace {

using json = nlohmann::json;

[[nodiscard]] bool matches_midi_set(std::span<const MidiPitch> played,
                                    const std::vector<MidiPitch>& expected) {
  std::vector<MidiPitch> a(played.begin(), played.end());
  std::vector<MidiPitch> b = expected;
  std::ranges::sort(a);
  a.erase(std::ranges::unique(a).begin(), a.end());
  std::ranges::sort(b);
  b.erase(std::ranges::unique(b).begin(), b.end());
  return a == b;
}

} // namespace

std::optional<FoundationLessonId> parse_foundation_lesson_id(std::string_view id) noexcept {
  if (id == "u0_01") {
    return FoundationLessonId::PostureAndMap;
  }
  if (id == "u0_02") {
    return FoundationLessonId::Landmarks;
  }
  if (id == "u0_03") {
    return FoundationLessonId::PulseAndRhythm;
  }
  if (id == "u0_04") {
    return FoundationLessonId::AccidentalsAndKeys;
  }
  if (id == "u0_05") {
    return FoundationLessonId::ToneAndTouch;
  }
  if (id == "u0_06") {
    return FoundationLessonId::ChordsAndPedal;
  }
  return std::nullopt;
}

std::string_view foundation_lesson_id_string(FoundationLessonId id) noexcept {
  switch (id) {
  case FoundationLessonId::PostureAndMap:
    return "u0_01";
  case FoundationLessonId::Landmarks:
    return "u0_02";
  case FoundationLessonId::PulseAndRhythm:
    return "u0_03";
  case FoundationLessonId::AccidentalsAndKeys:
    return "u0_04";
  case FoundationLessonId::ToneAndTouch:
    return "u0_05";
  case FoundationLessonId::ChordsAndPedal:
    return "u0_06";
  }
  return "u0_01";
}

const std::array<FoundationLessonMeta, 6>& default_unit0_catalog() noexcept {
  static const std::array<FoundationLessonMeta, 6> kCatalog{{
      FoundationLessonMeta{
          .enum_id = FoundationLessonId::PostureAndMap,
          .id = "u0_01",
          .title = "Posture, Keyboard Map & Eyes-Up Feel",
          .subtitle = "Sit comfortably, find Middle C by black-key groups, and walk 5 fingers",
          .summary =
              "Sit on the front half of the bench with dropped shoulders and curved fingers. "
              "Feel groups of 2 black keys (left = C) and 3 black keys (left = F).",
          .bullets = {"Front half of bench · feet flat · level forearms",
                      "Curved hand arch like lightly holding a ball",
                      "2 black keys point left to C · 3 black keys point left to F"},
          .estimated_minutes = 3,
      },
      FoundationLessonMeta{
          .enum_id = FoundationLessonId::Landmarks,
          .id = "u0_02",
          .title = "The 3 Grand Staff Landmarks (G4, C4, F3)",
          .subtitle = "Anchor on Treble G4, Middle C4, and Bass F3, then read Steps vs. Skips",
          .summary = "Anchor your eyes on three landmark notes and read neighbors by distance: "
                     "Step (line to space) vs. Skip (line to line).",
          .bullets = {"Treble G4 sits on line 2 inside the G-clef curl",
                      "Middle C4 floats on one ledger line between both staves",
                      "Bass F3 sits on line 4 between the two bass-clef dots"},
          .estimated_minutes = 3,
      },
      FoundationLessonMeta{
          .enum_id = FoundationLessonId::PulseAndRhythm,
          .id = "u0_03",
          .title = "Pulse, Counting & Basic Rhythms",
          .subtitle = "Tap Whole, Half, Quarter, and Eighth rhythms on any key with steady pulse",
          .summary = "Separate rhythm from pitch first: tap any single comfortable key while "
                     "counting 1-2-3-4 and 1-&-2-& steadily.",
          .bullets = {"Whole = 4 beats · Half = 2 · Quarter = 1 · Eighth = 1/2",
                      "Keep your internal pulse calm and steady before tapping",
                      "Any single key works — focus purely on timing"},
          .estimated_minutes = 3,
      },
      FoundationLessonMeta{
          .enum_id = FoundationLessonId::AccidentalsAndKeys,
          .id = "u0_04",
          .title = "Black Keys, Sharps/Flats & Key Signatures",
          .subtitle = "Play half-steps up (#) and down (b), then feel persistent G-Major F#",
          .summary = "Sharp (#) moves 1 key right; flat (b) moves 1 key left. Key signatures carry "
                     "their sharps or flats automatically across the entire piece.",
          .bullets = {"Sharp (#) = +1 key right · Flat (b) = -1 key left",
                      "G Major's key signature turns every F into F# automatically",
                      "Play C->C#, B->Bb, F->F# then a 4-note G Major motif"},
          .estimated_minutes = 3,
      },
      FoundationLessonMeta{
          .enum_id = FoundationLessonId::ToneAndTouch,
          .id = "u0_05",
          .title = "Tone & Touch: Legato, Staccato & Dynamics",
          .subtitle = "Finger legato (pedal off), crisp staccato, and soft (p) vs. bold (f) tone",
          .summary = "Connect notes smoothly from finger to finger without the pedal, bounce crisp "
                     "staccato releases, and contrast gentle vs. arm-weight touch.",
          .bullets = {"Finger Legato: gap <= 50 ms, overlap <= 120 ms, sustain pedal OFF",
                      "Staccato: release cleanly in < 45% of one beat",
                      "Contrast soft (p, vel < 62) vs. bold (f, vel > 82) on hardware MIDI"},
          .estimated_minutes = 4,
      },
      FoundationLessonMeta{
          .enum_id = FoundationLessonId::ChordsAndPedal,
          .id = "u0_06",
          .title = "First Chords (I–IV–V–I) & Clean Sustain Pedal",
          .subtitle = "Play C → F → G → C with syncopated damper pedal changes",
          .summary = "Press the sustain pedal slightly AFTER playing each chord, then lift cleanly "
                     "right as the next chord sounds so harmonies never blur.",
          .bullets = {"I (C\xE2\x80\x93"
                      "E\xE2\x80\x93"
                      "G) \xC2\xB7 IV (F\xE2\x80\x93"
                      "A\xE2\x80\x93"
                      "C) \xC2\xB7 V (G\xE2\x80\x93"
                      "B\xE2\x80\x93"
                      "D) \xC2\xB7 I (C\xE2\x80\x93"
                      "E\xE2\x80\x93"
                      "G)",
                      "Syncopated Pedal: play chord \xE2\x86\x92 pedal down (20\xE2\x80\x93"
                      "350 ms) \xE2\x86\x92 lift on change",
                      "No sustain pedal? Click 'Skip pedal check' anytime"},
          .estimated_minutes = 4,
      },
  }};
  return kCatalog;
}

std::expected<std::vector<FoundationLessonMeta>, std::string>
load_unit0_catalog_json(std::string_view json_text) {
  const json root = json::parse(json_text, nullptr, false);
  if (root.is_discarded() || !root.is_object() || !root.contains("lessons") ||
      !root.at("lessons").is_array()) {
    return std::unexpected("Invalid unit0.json structure");
  }
  std::vector<FoundationLessonMeta> out;
  for (const auto& item : root.at("lessons")) {
    if (!item.is_object() || !item.contains("id") || !item.at("id").is_string()) {
      return std::unexpected("Unit 0 lesson missing string 'id'");
    }
    const std::string id = item.at("id").get<std::string>();
    const auto parsed_id = parse_foundation_lesson_id(id);
    if (!parsed_id.has_value()) {
      return std::unexpected(std::format("Unknown Unit 0 lesson id: {}", id));
    }
    FoundationLessonMeta m{};
    m.enum_id = *parsed_id;
    m.id = id;
    if (item.contains("title")) {
      if (!item.at("title").is_string()) {
        return std::unexpected("Unit 0 lesson 'title' must be a string");
      }
      m.title = item.at("title").get<std::string>();
    }
    if (item.contains("subtitle")) {
      if (!item.at("subtitle").is_string()) {
        return std::unexpected("Unit 0 lesson 'subtitle' must be a string");
      }
      m.subtitle = item.at("subtitle").get<std::string>();
    }
    if (item.contains("summary")) {
      if (!item.at("summary").is_string()) {
        return std::unexpected("Unit 0 lesson 'summary' must be a string");
      }
      m.summary = item.at("summary").get<std::string>();
    }
    if (item.contains("estimated_minutes")) {
      if (!item.at("estimated_minutes").is_number_integer()) {
        return std::unexpected("Unit 0 lesson 'estimated_minutes' must be an integer");
      }
      m.estimated_minutes = std::clamp(item.at("estimated_minutes").get<int>(), 1, 15);
    } else {
      m.estimated_minutes = 3;
    }
    if (item.contains("bullets") && item.at("bullets").is_array()) {
      for (const auto& b : item.at("bullets")) {
        if (b.is_string()) {
          m.bullets.push_back(b.get<std::string>());
        }
      }
    }
    out.push_back(std::move(m));
  }
  return out;
}

std::expected<std::vector<FoundationLessonMeta>, std::string>
load_unit0_catalog_file(const std::filesystem::path& path) {
  std::ifstream ifs(path, std::ios::in | std::ios::binary);
  if (!ifs.is_open()) {
    return std::unexpected(std::format("Unable to open {}", path.string()));
  }
  std::ostringstream ss;
  ss << ifs.rdbuf();
  if (ifs.bad()) {
    return std::unexpected(std::format("Error reading {}", path.string()));
  }
  return load_unit0_catalog_json(ss.str());
}

FoundationsEngine::FoundationsEngine() {
  load_lesson(FoundationLessonId::PostureAndMap, 72.0);
}

void FoundationsEngine::set_catalog(std::vector<FoundationLessonMeta> catalog) {
  if (catalog.size() == 6U) {
    catalog_ = std::move(catalog);
  }
}

void FoundationsEngine::load_lesson(FoundationLessonId id, double bpm) {
  lesson_id_ = id;
  bpm_ = std::isfinite(bpm) ? std::clamp(bpm, 40.0, 140.0) : 72.0;
  build_steps_for_lesson(id);
  reset();
}

void FoundationsEngine::reset() {
  step_idx_ = 0U;
  damper_down_ = false;
  metrics_ = FoundationTouchMetrics{};
  touch_notes_.clear();
  pedal_trace_.clear();
  feedback_ = steps_.empty() ? std::string{} : steps_.front().instruction;
  feedback_positive_ = true;
  prev_legato_midi_.reset();
  pending_overlap_release_midi_.reset();
  pending_staccato_midi_.reset();
  pending_staccato_from_hardware_ = true;
  prev_legato_release_ms_ = -1.0;
  prev_legato_still_held_ = false;
  pending_overlap_next_onset_ms_ = -1.0;
  rhythm_anchor_ms_ = -1.0;
  last_chord_onset_ms_ = -1.0;
  last_pedal_up_ms_ = -1.0;
  pedal_was_down_before_chord_ = false;
  chord_lift_clean_ = true;
  awaiting_syncopated_pedal_down_ = false;
}

void FoundationsEngine::build_steps_for_lesson(FoundationLessonId id) {
  steps_.clear();
  switch (id) {
  case FoundationLessonId::PostureAndMap:
    steps_ = {
        {.label = "Find C4",
         .instruction = "Feel the group of 2 black keys in the middle and play Middle C (C4)",
         .expected_midi = {60}},
        {.label = "RH 1 (C4)",
         .instruction = "Eyes on screen: Right Hand thumb (1) on C4",
         .expected_midi = {60}},
        {.label = "RH 2 (D4)",
         .instruction = "Walk up: Right Hand finger 2 on D4",
         .expected_midi = {62}},
        {.label = "RH 3 (E4)",
         .instruction = "Walk up: Right Hand finger 3 on E4",
         .expected_midi = {64}},
        {.label = "RH 4 (F4)",
         .instruction = "Walk up: Right Hand finger 4 on F4",
         .expected_midi = {65}},
        {.label = "RH 5 (G4)",
         .instruction = "Walk up: Right Hand pinky (5) on G4",
         .expected_midi = {67}},
        {.label = "LH 5 (C3)",
         .instruction = "Now Left Hand pinky (5) on C3 (one octave lower)",
         .expected_midi = {48},
         .bass_clef = true},
        {.label = "LH 3 (E3)",
         .instruction = "Left Hand finger 3 on E3",
         .expected_midi = {52},
         .bass_clef = true},
        {.label = "LH 1 (G3)",
         .instruction = "Left Hand thumb (1) on G3",
         .expected_midi = {55},
         .bass_clef = true},
    };
    break;
  case FoundationLessonId::Landmarks:
    steps_ = {
        {.label = "G4 Landmark",
         .instruction = "Play Treble Landmark G4 (line 2)",
         .expected_midi = {67}},
        {.label = "C4 Landmark",
         .instruction = "Play Middle C4 (floating ledger line)",
         .expected_midi = {60}},
        {.label = "F3 Landmark",
         .instruction = "Play Bass Landmark F3 (line 4)",
         .expected_midi = {53},
         .bass_clef = true},
        {.label = "Step Up (A4)",
         .instruction = "Step (line \xE2\x86\x92 space) up from G4 to A4",
         .expected_midi = {69}},
        {.label = "Skip Up (B4)",
         .instruction = "Skip (line \xE2\x86\x92 line) up from G4 to B4",
         .expected_midi = {71}},
        {.label = "Step Down (E3)",
         .instruction = "Step down from Bass F3 to E3",
         .expected_midi = {52},
         .bass_clef = true},
        {.label = "Skip Down (D3)",
         .instruction = "Skip down from Bass F3 to D3",
         .expected_midi = {50},
         .bass_clef = true},
    };
    break;
  case FoundationLessonId::PulseAndRhythm:
    steps_ = {
        {.label = "Beat 1 (Whole)",
         .instruction = "Tap any key on Beat 1 (count 1-2-3-4)",
         .pitch_off_rhythm = true,
         .expected_beat_offset = 0.0,
         .duration_beats = 4.0},
        {.label = "Beat 1 (Half)",
         .instruction = "Half note on Beat 1 (count 1-2)",
         .pitch_off_rhythm = true,
         .expected_beat_offset = 4.0,
         .duration_beats = 2.0},
        {.label = "Beat 3 (Half)",
         .instruction = "Half note on Beat 3 (count 3-4)",
         .pitch_off_rhythm = true,
         .expected_beat_offset = 6.0,
         .duration_beats = 2.0},
        {.label = "Beat 1 (Quarter)",
         .instruction = "Quarter note on 1",
         .pitch_off_rhythm = true,
         .expected_beat_offset = 8.0,
         .duration_beats = 1.0},
        {.label = "Beat 2 (Quarter)",
         .instruction = "Quarter note on 2",
         .pitch_off_rhythm = true,
         .expected_beat_offset = 9.0,
         .duration_beats = 1.0},
        {.label = "Beat 3 (Eighth)",
         .instruction = "Eighth note on 3",
         .pitch_off_rhythm = true,
         .expected_beat_offset = 10.0,
         .duration_beats = 0.5},
        {.label = "Beat 3& (Eighth)",
         .instruction = "Eighth note on '&' of 3",
         .pitch_off_rhythm = true,
         .expected_beat_offset = 10.5,
         .duration_beats = 0.5},
        {.label = "Beat 4 (Quarter)",
         .instruction = "Final quarter note on Beat 4!",
         .pitch_off_rhythm = true,
         .expected_beat_offset = 11.0,
         .duration_beats = 1.0},
    };
    break;
  case FoundationLessonId::AccidentalsAndKeys:
    steps_ = {
        {.label = "C4", .instruction = "Start on natural C4", .expected_midi = {60}},
        {.label = "C#4",
         .instruction = "Sharp (#): move 1 key right to C#4",
         .expected_midi = {61}},
        {.label = "B4", .instruction = "Play natural B4", .expected_midi = {71}},
        {.label = "Bb4", .instruction = "Flat (b): move 1 key left to Bb4", .expected_midi = {70}},
        {.label = "F4", .instruction = "Play natural F4", .expected_midi = {65}},
        {.label = "F#4",
         .instruction = "Sharp (#): move 1 key right to F#4",
         .expected_midi = {66}},
        {.label = "G Major: G4", .instruction = "G Major motif: play G4", .expected_midi = {67}},
        {.label = "G Major: F#4",
         .instruction = "Key signature applies automatically: play F#4!",
         .expected_midi = {66}},
        {.label = "G Major: G4",
         .instruction = "Resolve cleanly back to G4",
         .expected_midi = {67}},
    };
    break;
  case FoundationLessonId::ToneAndTouch:
    steps_ = {
        // Phase 1: Finger Legato (4 notes -> 3 transitions, pedal OFF)
        {.label = "Legato C4",
         .instruction = "Legato (pedal OFF): play C4 smoothly",
         .expected_midi = {60},
         .require_legato = true},
        {.label = "Legato D4",
         .instruction = "Connect smoothly into D4 (gap <= 50 ms)",
         .expected_midi = {62},
         .require_legato = true},
        {.label = "Legato E4",
         .instruction = "Connect smoothly into E4",
         .expected_midi = {64},
         .require_legato = true},
        {.label = "Legato F4",
         .instruction = "Connect smoothly into F4",
         .expected_midi = {65},
         .require_legato = true},
        // Phase 2: Staccato (3 crisp bounces)
        {.label = "Staccato G4",
         .instruction = "Staccato: quick light release on G4",
         .expected_midi = {67},
         .require_staccato = true},
        {.label = "Staccato F4",
         .instruction = "Staccato: quick light release on F4",
         .expected_midi = {65},
         .require_staccato = true},
        {.label = "Staccato E4",
         .instruction = "Staccato: quick light release on E4",
         .expected_midi = {64},
         .require_staccato = true},
        // Phase 3: Dynamic contrast p (<62) vs f (>82)
        {.label = "Soft (p) C4",
         .instruction = "Soft (p): press C4 gently with slow key speed",
         .expected_midi = {60},
         .require_soft_dynamics = true},
        {.label = "Bold (f) C4",
         .instruction = "Bold (f): drop relaxed arm weight into C4",
         .expected_midi = {60},
         .require_loud_dynamics = true},
    };
    break;
  case FoundationLessonId::ChordsAndPedal:
    steps_ = {
        {.label = "I \xC2\xB7 C Major",
         .instruction = "Play C Major (C4\xE2\x80\x93"
                        "E4\xE2\x80\x93"
                        "G4), then gently press sustain pedal",
         .expected_midi = {60, 64, 67},
         .require_syncopated_pedal = true},
        {.label = "IV \xC2\xB7 F Major",
         .instruction = "Lift pedal cleanly as you play F Major (C4\xE2\x80\x93"
                        "F4\xE2\x80\x93"
                        "A4), then re-press",
         .expected_midi = {60, 65, 69},
         .require_syncopated_pedal = true},
        {.label = "V \xC2\xB7 G Major",
         .instruction = "Lift cleanly as you play G Major (B3\xE2\x80\x93"
                        "D4\xE2\x80\x93"
                        "G4), then re-press",
         .expected_midi = {59, 62, 67},
         .require_syncopated_pedal = true},
        {.label = "I \xC2\xB7 C Major",
         .instruction = "Resolve cleanly to C Major (C4\xE2\x80\x93"
                        "E4\xE2\x80\x93"
                        "G4)",
         .expected_midi = {60, 64, 67},
         .require_syncopated_pedal = true},
    };
    break;
  }
}

const FoundationLessonMeta& FoundationsEngine::meta() const noexcept {
  for (const auto& m : catalog_) {
    if (m.enum_id == lesson_id_) {
      return m;
    }
  }
  return default_unit0_catalog()[static_cast<std::size_t>(lesson_id_)];
}

std::size_t FoundationsEngine::expected_chord_cardinality() const noexcept {
  if (step_idx_ < steps_.size() && !steps_[step_idx_].expected_midi.empty()) {
    return steps_[step_idx_].expected_midi.size();
  }
  return 1U;
}

void FoundationsEngine::evaluate_pending_legato_on_release(MidiPitch released_midi,
                                                           double release_ms) {
  if (prev_legato_still_held_ && pending_overlap_release_midi_.has_value() &&
      *pending_overlap_release_midi_ == released_midi && pending_overlap_next_onset_ms_ >= 0.0) {
    const double overlap_ms = std::max(0.0, release_ms - pending_overlap_next_onset_ms_);
    ++metrics_.legato_transitions;
    const bool clean = !damper_down_ && overlap_ms <= 120.0;
    if (clean) {
      ++metrics_.legato_clean;
    } else {
      feedback_positive_ = false;
      feedback_ = std::format(
          "Held previous finger {:.0f} ms too long — lift cleanly on the next note", overlap_ms);
    }
    if (!touch_notes_.empty()) {
      touch_notes_.back().legato_checked = true;
      touch_notes_.back().legato_ok = clean;
    }
    pending_overlap_release_midi_.reset();
    prev_legato_still_held_ = false;
    pending_overlap_next_onset_ms_ = -1.0;
  }
}

bool FoundationsEngine::on_note_on(MidiPitch midi, std::uint8_t velocity, bool from_hardware,
                                   double now_ms) {
  if (is_complete()) {
    return false;
  }
  if (!from_hardware) {
    metrics_.virtual_input_used = true;
  }
  metrics_.last_velocity = velocity;

  const auto& st = steps_[step_idx_];

  // Pitch-off rhythm tap (u0_03)
  if (st.pitch_off_rhythm) {
    const double beat_ms = 60000.0 / bpm_;
    if (rhythm_anchor_ms_ < 0.0) {
      rhythm_anchor_ms_ = now_ms - st.expected_beat_offset * beat_ms;
    }
    const double target_ms = rhythm_anchor_ms_ + st.expected_beat_offset * beat_ms;
    const double err_ms = std::abs(now_ms - target_ms);
    const double tol_ms = std::max(160.0, beat_ms * 0.42);
    if (err_ms <= tol_ms || step_idx_ == 0U) {
      feedback_positive_ = true;
      feedback_ = std::format("Steady pulse! ({:.0f} ms)", err_ms);
      ++step_idx_;
      if (is_complete()) {
        feedback_ = "Rhythm pulse locked in — Unit 0.3 complete!";
      }
      return true;
    }
    feedback_positive_ = false;
    feedback_ = (now_ms < target_ms) ? "A bit early — wait for the beat"
                                     : "A bit late — feel the steady pulse";
    return false;
  }

  // Record note for live piano-roll ribbon
  touch_notes_.push_back(TouchNoteRecord{
      .midi = midi,
      .velocity = velocity,
      .onset_ms = now_ms,
      .release_ms = 0.0,
  });
  if (touch_notes_.size() > 24U) {
    touch_notes_.erase(touch_notes_.begin());
  }

  // Single-note steps
  if (st.expected_midi.size() == 1U) {
    if (midi != st.expected_midi.front()) {
      feedback_positive_ = false;
      feedback_ = std::format("Try {}", st.label);
      return false;
    }

    if (st.require_legato) {
      if (damper_down_) {
        feedback_positive_ = false;
        feedback_ = "Lift the sustain pedal — practice pure finger legato";
        return false;
      }
      if (prev_legato_midi_.has_value()) {
        if (prev_legato_release_ms_ >= 0.0) {
          const double gap_ms = std::max(0.0, now_ms - prev_legato_release_ms_);
          ++metrics_.legato_transitions;
          const bool ok = (gap_ms <= 50.0);
          if (ok) {
            ++metrics_.legato_clean;
          }
          touch_notes_.back().legato_checked = true;
          touch_notes_.back().legato_ok = ok;
          if (!ok && from_hardware) {
            feedback_positive_ = false;
            const std::size_t back_idx = (step_idx_ > 0U) ? (step_idx_ - 1U) : 0U;
            feedback_ = std::format("Gap was {:.0f} ms — replay {} and hold until you press {}",
                                    gap_ms, steps_[back_idx].label, st.label);
            step_idx_ = back_idx;
            prev_legato_midi_.reset();
            prev_legato_release_ms_ = -1.0;
            return false;
          }
          feedback_ =
              ok ? std::format("Smooth finger legato ({:.0f} ms gap)", gap_ms)
                 : std::format("Small gap ({:.0f} ms) — hold previous finger slightly longer",
                               gap_ms);
        } else {
          pending_overlap_release_midi_ = prev_legato_midi_;
          prev_legato_still_held_ = true;
          pending_overlap_next_onset_ms_ = now_ms;
          feedback_ = "Connected! Release the previous finger cleanly";
        }
      } else {
        feedback_ = "Good start — roll smoothly into the next finger";
      }
      prev_legato_midi_ = midi;
      prev_legato_release_ms_ = -1.0;
    } else if (st.require_soft_dynamics) {
      if (from_hardware && velocity >= 62U) {
        feedback_positive_ = false;
        feedback_ = std::format("Too strong (vel {}) — press softer (< 62)", velocity);
        return false;
      }
      metrics_.soft_phrase_ok = true;
      feedback_ = from_hardware ? std::format("Velvet piano touch (vel {})!", velocity)
                                : "Virtual keyboard noted — dynamics check passed";
    } else if (st.require_loud_dynamics) {
      if (from_hardware && velocity <= 82U) {
        feedback_positive_ = false;
        feedback_ = std::format("Too gentle (vel {}) — use relaxed arm weight (> 82)", velocity);
        return false;
      }
      metrics_.loud_phrase_ok = true;
      feedback_ = from_hardware ? std::format("Bold forte arm weight (vel {})!", velocity)
                                : "Virtual keyboard noted — dynamics check passed";
    } else if (st.require_staccato) {
      if (!touch_notes_.empty()) {
        touch_notes_.back().is_staccato_target = true;
      }
      pending_staccato_midi_ = midi;
      pending_staccato_from_hardware_ = from_hardware;
      feedback_positive_ = true;
      feedback_ = "Bounce off lightly!";
      return true;
    } else {
      feedback_ = "Clean!";
    }

    feedback_positive_ = true;
    ++step_idx_;
    if (is_complete()) {
      feedback_ = std::format("{} complete!", meta().title);
    }
    return true;
  }

  return false;
}

void FoundationsEngine::on_note_off(MidiPitch midi, double now_ms) {
  evaluate_pending_legato_on_release(midi, now_ms);
  if (prev_legato_midi_.has_value() && *prev_legato_midi_ == midi) {
    prev_legato_release_ms_ = now_ms;
  }

  const double beat_ms = 60000.0 / bpm_;
  for (auto& note : std::views::reverse(touch_notes_)) {
    if (note.midi == midi && !note.released) {
      note.released = true;
      note.release_ms = now_ms;
      const double dur_ms = std::max(0.0, now_ms - note.onset_ms);
      if (lesson_id_ == FoundationLessonId::ToneAndTouch && note.is_staccato_target) {
        ++metrics_.staccato_notes;
        const bool crisp = dur_ms < 0.45 * beat_ms;
        note.staccato_checked = true;
        note.staccato_ok = crisp;
        if (crisp) {
          ++metrics_.staccato_clean;
        }
        if (pending_staccato_midi_.has_value() && *pending_staccato_midi_ == midi &&
            !is_complete() && steps_[step_idx_].require_staccato) {
          pending_staccato_midi_.reset();
          if (crisp || !pending_staccato_from_hardware_) {
            feedback_positive_ = true;
            feedback_ = std::format("Crisp staccato ({:.0f} ms)!", dur_ms);
            ++step_idx_;
            if (is_complete()) {
              feedback_ = std::format("{} complete!", meta().title);
            }
          } else {
            feedback_positive_ = false;
            feedback_ = std::format("Held {:.0f} ms — bounce off faster (< {:.0f} ms) on {}",
                                    dur_ms, 0.45 * beat_ms, steps_[step_idx_].label);
          }
        }
      }
      break;
    }
  }
}

bool FoundationsEngine::on_played_chord(std::span<const MidiPitch> notes,
                                        std::span<const std::uint8_t> velocities,
                                        bool from_hardware, double now_ms) {
  if (is_complete() || notes.empty()) {
    return false;
  }
  if (!from_hardware) {
    metrics_.virtual_input_used = true;
  }
  const auto& st = steps_[step_idx_];
  if (st.pitch_off_rhythm || st.expected_midi.size() == 1U) {
    const std::uint8_t vel = velocities.empty() ? 84U : velocities.front();
    return on_note_on(notes.front(), vel, from_hardware, now_ms);
  }

  if (!matches_midi_set(notes, st.expected_midi)) {
    feedback_positive_ = false;
    feedback_ = std::format("Check chord tones for {}", st.label);
    return false;
  }

  pedal_trace_.push_back(PedalTracePoint{
      .time_ms = now_ms,
      .pedal_down = damper_down_,
      .is_chord_onset = true,
  });
  if (pedal_trace_.size() > 48U) {
    pedal_trace_.erase(pedal_trace_.begin());
  }

  if (st.require_syncopated_pedal && !metrics_.pedal_skipped) {
    if (last_chord_onset_ms_ >= 0.0 && pedal_was_down_before_chord_) {
      chord_lift_clean_ =
          (last_pedal_up_ms_ >= 0.0 && std::abs(now_ms - last_pedal_up_ms_) <= 180.0);
    } else {
      chord_lift_clean_ = true;
    }
    last_chord_onset_ms_ = now_ms;
    awaiting_syncopated_pedal_down_ = true;
    feedback_positive_ = true;
    feedback_ = std::format("{} clean — now press the sustain pedal slightly after!", st.label);
    return true;
  }

  feedback_positive_ = true;
  feedback_ = std::format("{} clean!", st.label);
  ++step_idx_;
  if (is_complete()) {
    feedback_ = "I-IV-V-I progression complete!";
  }
  return true;
}

void FoundationsEngine::on_damper_pedal(bool down, double now_ms) {
  damper_down_ = down;
  pedal_trace_.push_back(PedalTracePoint{
      .time_ms = now_ms,
      .pedal_down = down,
      .is_chord_onset = false,
  });
  if (pedal_trace_.size() > 48U) {
    pedal_trace_.erase(pedal_trace_.begin());
  }

  if (!down) {
    last_pedal_up_ms_ = now_ms;
    if (last_chord_onset_ms_ >= 0.0 && (now_ms - last_chord_onset_ms_) <= 180.0) {
      chord_lift_clean_ = true;
    }
  } else if (awaiting_syncopated_pedal_down_ && last_chord_onset_ms_ >= 0.0) {
    const double delay_ms = now_ms - last_chord_onset_ms_;
    ++metrics_.pedal_changes_total;
    if (delay_ms >= 20.0 && delay_ms <= 350.0 && chord_lift_clean_) {
      ++metrics_.pedal_changes_clean;
      feedback_positive_ = true;
      feedback_ = std::format("Clean syncopated pedal (+{:.0f} ms after chord)!", delay_ms);
      if (!is_complete()) {
        ++step_idx_;
        if (is_complete()) {
          feedback_ = "I-IV-V-I with clean syncopated pedal complete!";
        }
      }
    } else {
      feedback_positive_ = false;
      feedback_ =
          !chord_lift_clean_
              ? "Lift the pedal cleanly right as the new chord lands, then press — try again"
              : "Press pedal 20–350 ms AFTER playing the chord — try this chord again";
    }
    pedal_was_down_before_chord_ = true;
    awaiting_syncopated_pedal_down_ = false;
  }
}

void FoundationsEngine::skip_pedal_requirement() {
  metrics_.pedal_skipped = true;
  if (awaiting_syncopated_pedal_down_ && !is_complete()) {
    awaiting_syncopated_pedal_down_ = false;
    ++step_idx_;
  }
  feedback_positive_ = true;
  feedback_ = is_complete() ? "I-IV-V-I progression complete!"
                            : "Pedal check skipped — complete the I-IV-V-I chords cleanly!";
}

} // namespace selfano::core
