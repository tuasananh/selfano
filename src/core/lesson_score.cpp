#include "core/lesson_score.hpp"

#include "core/chord_symbol.hpp"
#include "core/key_signature.hpp"
#include "core/pitch.hpp"

#include <algorithm>
#include <array>
#include <cctype>
#include <charconv>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <expected>
#include <format>
#include <map>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <system_error>
#include <utility>
#include <vector>

namespace selfano::core {

namespace {

inline constexpr std::array<RhythmicValue, 17> kQuantizeRhythmicValuesDesc{{
    {.base = NoteBaseDuration::Whole, .dotted = true, .dots = 2},
    {.base = NoteBaseDuration::Whole, .dotted = true, .dots = 1},
    {.base = NoteBaseDuration::Whole, .dotted = false, .dots = 0},
    {.base = NoteBaseDuration::Half, .dotted = true, .dots = 2},
    {.base = NoteBaseDuration::Half, .dotted = true, .dots = 1},
    {.base = NoteBaseDuration::Half, .dotted = false, .dots = 0},
    {.base = NoteBaseDuration::Quarter, .dotted = true, .dots = 2},
    {.base = NoteBaseDuration::Quarter, .dotted = true, .dots = 1},
    {.base = NoteBaseDuration::Quarter, .dotted = false, .dots = 0},
    {.base = NoteBaseDuration::Eighth, .dotted = true, .dots = 2},
    {.base = NoteBaseDuration::Eighth, .dotted = true, .dots = 1},
    {.base = NoteBaseDuration::Eighth, .dotted = false, .dots = 0},
    {.base = NoteBaseDuration::Sixteenth, .dotted = true, .dots = 2},
    {.base = NoteBaseDuration::Sixteenth, .dotted = true, .dots = 1},
    {.base = NoteBaseDuration::Sixteenth, .dotted = false, .dots = 0},
    {.base = NoteBaseDuration::ThirtySecond, .dotted = true, .dots = 1},
    {.base = NoteBaseDuration::ThirtySecond, .dotted = false, .dots = 0},
}};

inline constexpr std::array<RhythmicValue, 12> kRhythmicValuesDesc{{
    {.base = NoteBaseDuration::Whole, .dotted = true, .dots = 1},
    {.base = NoteBaseDuration::Whole, .dotted = false, .dots = 0},
    {.base = NoteBaseDuration::Half, .dotted = true, .dots = 1},
    {.base = NoteBaseDuration::Half, .dotted = false, .dots = 0},
    {.base = NoteBaseDuration::Quarter, .dotted = true, .dots = 1},
    {.base = NoteBaseDuration::Quarter, .dotted = false, .dots = 0},
    {.base = NoteBaseDuration::Eighth, .dotted = true, .dots = 1},
    {.base = NoteBaseDuration::Eighth, .dotted = false, .dots = 0},
    {.base = NoteBaseDuration::Sixteenth, .dotted = true, .dots = 1},
    {.base = NoteBaseDuration::Sixteenth, .dotted = false, .dots = 0},
    {.base = NoteBaseDuration::ThirtySecond, .dotted = true, .dots = 1},
    {.base = NoteBaseDuration::ThirtySecond, .dotted = false, .dots = 0},
}};

void validate_staff_events(std::uint32_t bar_number, std::string_view staff_name,
                           std::span<const LessonEvent> events, int measure_ticks,
                           std::vector<MidiPitch>& open_ties, std::vector<std::string>& errors) {
  std::map<std::uint8_t, std::vector<std::pair<int, int>>> voice_spans;
  for (std::size_t idx = 0; idx < events.size(); ++idx) {
    const auto& ev = events[idx];
    if (ev.tuplet.has_value() && !ev.tuplet->is_valid()) {
      errors.push_back(std::format("Bar {} {} event {} has invalid tuplet ratio {}:{}", bar_number,
                                   staff_name, idx, ev.tuplet->actual, ev.tuplet->normal));
    }
    const int dur = ev.event_ticks();
    if (ev.is_grace) {
      if (ev.start_tick < 0 || ev.start_tick >= measure_ticks) {
        errors.push_back(std::format("Bar {} {} grace event {} start_tick {} out of [0, {})",
                                     bar_number, staff_name, idx, ev.start_tick, measure_ticks));
      }
      if (ev.is_rest || ev.notes.empty()) {
        errors.push_back(std::format("Bar {} {} grace event {} must have non-empty notes",
                                     bar_number, staff_name, idx));
      }
    } else {
      const std::int64_t end_tick64 =
          static_cast<std::int64_t>(ev.start_tick) + static_cast<std::int64_t>(dur);
      if (dur <= 0 || ev.start_tick < 0 || end_tick64 > static_cast<std::int64_t>(measure_ticks)) {
        errors.push_back(
            std::format("Bar {} {} event {} tick span [{}, {}) exceeds measure [0, {})", bar_number,
                        staff_name, idx, ev.start_tick, end_tick64, measure_ticks));
      } else {
        voice_spans[ev.voice].emplace_back(ev.start_tick, static_cast<int>(end_tick64));
      }

      if (ev.is_rest && !ev.notes.empty()) {
        errors.push_back(std::format("Bar {} {} rest event {} must have empty notes", bar_number,
                                     staff_name, idx));
      }
      if (!ev.is_rest && ev.notes.empty()) {
        errors.push_back(
            std::format("Bar {} {} non-rest event {} has no notes", bar_number, staff_name, idx));
      }
    }

    for (const auto& n : ev.notes) {
      if (n.midi < kPianoLowestMidi || n.midi > kPianoHighestMidi) {
        errors.push_back(std::format("Bar {} {} MIDI {} outside piano range [21, 108]", bar_number,
                                     staff_name, n.midi));
      }
      const auto expected_midi = to_midi(n.spelled);
      if (!expected_midi.has_value() || *expected_midi != n.midi) {
        errors.push_back(std::format("Bar {} {} spelled note {} does not match MIDI {}", bar_number,
                                     staff_name, format_note(n.spelled), n.midi));
      }
      if (n.finger > 5U) {
        errors.push_back(std::format("Bar {} {} fingering {} must be in 0..5", bar_number,
                                     staff_name, n.finger));
      }
    }
  }

  for (auto& [voice, spans] : voice_spans) {
    std::ranges::sort(spans);
    std::int64_t sum = 0;
    int prev_end = 0;
    for (const auto& [s, e] : spans) {
      if (s < prev_end) {
        errors.push_back(std::format("Bar {} {} voice {} has overlapping events", bar_number,
                                     staff_name, voice));
      }
      sum += static_cast<std::int64_t>(e) - static_cast<std::int64_t>(s);
      prev_end = std::max(prev_end, e);
    }
    if (voice == 0U && sum != static_cast<std::int64_t>(measure_ticks)) {
      errors.push_back(std::format("Bar {} {} voice 0 tick sum {} != measure_ticks {}", bar_number,
                                   staff_name, sum, measure_ticks));
    }
    if (voice > 0U && sum > static_cast<std::int64_t>(measure_ticks)) {
      errors.push_back(std::format("Bar {} {} voice {} tick sum {} exceeds measure_ticks {}",
                                   bar_number, staff_name, voice, sum, measure_ticks));
    }
  }

  if (!voice_spans.contains(0U)) {
    errors.push_back(std::format("Bar {} {} missing primary voice 0", bar_number, staff_name));
  }

  // Tie verification in chronological order per staff
  std::vector<std::size_t> order(events.size());
  for (std::size_t i = 0; i < events.size(); ++i) {
    order[i] = i;
  }
  std::ranges::sort(order, [&](std::size_t a, std::size_t b) {
    if (events[a].start_tick != events[b].start_tick) {
      return events[a].start_tick < events[b].start_tick;
    }
    return events[a].voice < events[b].voice;
  });

  for (const std::size_t idx : order) {
    const auto& ev = events[idx];
    for (const auto& n : ev.notes) {
      if (n.tie_stop) {
        const auto it = std::ranges::find(open_ties, n.midi);
        if (it == open_ties.end()) {
          errors.push_back(std::format("Bar {} {} has orphan tie_stop on MIDI {}", bar_number,
                                       staff_name, n.midi));
        } else {
          open_ties.erase(it);
        }
      }
    }
    for (const auto& n : ev.notes) {
      if (n.tie_start) {
        open_ties.push_back(n.midi);
      }
    }
  }
}

} // namespace

std::expected<SpelledNote, std::string> parse_spelled_note(std::string_view text) {
  if (text.size() < 2U) {
    return std::unexpected(std::format("Note string too short: '{}'", text));
  }

  NoteLetter letter{};
  switch (static_cast<char>(std::toupper(static_cast<unsigned char>(text[0])))) {
  case 'C':
    letter = NoteLetter::C;
    break;
  case 'D':
    letter = NoteLetter::D;
    break;
  case 'E':
    letter = NoteLetter::E;
    break;
  case 'F':
    letter = NoteLetter::F;
    break;
  case 'G':
    letter = NoteLetter::G;
    break;
  case 'A':
    letter = NoteLetter::A;
    break;
  case 'B':
    letter = NoteLetter::B;
    break;
  default:
    return std::unexpected(std::format("Invalid note letter in '{}'", text));
  }

  std::size_t pos = 1U;
  Accidental acc = Accidental::Natural;
  if (text.substr(pos).starts_with("##") || text.substr(pos).starts_with('x')) {
    acc = Accidental::DoubleSharp;
    pos += text.substr(pos).starts_with("##") ? 2U : 1U;
  } else if (text.substr(pos).starts_with("bb")) {
    acc = Accidental::DoubleFlat;
    pos += 2U;
  } else if (pos < text.size() && text[pos] == '#') {
    acc = Accidental::Sharp;
    pos += 1U;
  } else if (pos < text.size() && text[pos] == 'b') {
    acc = Accidental::Flat;
    pos += 1U;
  }

  if (pos >= text.size()) {
    return std::unexpected(std::format("Missing octave in '{}'", text));
  }

  int octave = 0;
  const char* begin = text.data() + pos;
  const char* end = text.data() + text.size();
  const auto [ptr, ec] = std::from_chars(begin, end, octave);
  if (ec != std::errc{} || ptr != end || octave < -1 || octave > 9) {
    return std::unexpected(std::format("Invalid octave in '{}'", text));
  }

  return SpelledNote{.letter = letter, .accidental = acc, .octave = octave};
}

std::optional<RhythmicValue> quantize_ticks_to_rhythmic_value(int ticks) noexcept {
  for (const auto& rv : kQuantizeRhythmicValuesDesc) {
    if (rv.ticks() == ticks) {
      return rv;
    }
  }
  return std::nullopt;
}

std::vector<RhythmicValue> split_ticks_to_values(int total_ticks) {
  std::vector<RhythmicValue> out;
  int rem = total_ticks;
  while (rem >= 60) {
    bool matched = false;
    for (const auto& rv : kRhythmicValuesDesc) {
      const int t = rv.ticks();
      if (t <= rem && (rem - t == 0 || rem - t >= 60)) {
        out.push_back(rv);
        rem -= t;
        matched = true;
        break;
      }
    }
    if (!matched) {
      for (const auto& rv : kRhythmicValuesDesc) {
        const int t = rv.ticks();
        if (t <= rem) {
          out.push_back(rv);
          rem -= t;
          matched = true;
          break;
        }
      }
    }
    if (!matched) {
      break;
    }
  }
  return out;
}

std::expected<void, std::vector<std::string>> validate_lesson_score(const LessonScore& score) {
  std::vector<std::string> errors;
  if (score.meta.id.empty()) {
    errors.emplace_back("LessonMetadata id must not be empty");
  }
  if (score.meta.title.empty()) {
    errors.emplace_back("LessonMetadata title must not be empty");
  }
  if (score.meta.key.fifths < -7 || score.meta.key.fifths > 7) {
    errors.emplace_back("LessonMetadata key fifths must be in [-7, 7]");
  }
  if (!score.meta.time_signature.is_valid()) {
    errors.emplace_back("LessonMetadata time_signature is invalid");
  }
  if (!std::isfinite(score.meta.target_bpm) || score.meta.target_bpm <= 0.0 ||
      score.meta.target_bpm > 300.0) {
    errors.emplace_back("LessonMetadata target_bpm must be in (0, 300]");
  }
  if (score.measures.empty()) {
    errors.emplace_back("LessonScore must contain at least one measure");
    return std::unexpected(std::move(errors));
  }

  TimeSignature cur_meter = score.meta.time_signature;
  std::vector<MidiPitch> treble_open_ties;
  std::vector<MidiPitch> bass_open_ties;
  std::vector<int> bar_ticks;
  bar_ticks.reserve(score.measures.size());

  for (const auto& m : score.measures) {
    if (m.key_change.has_value() && (m.key_change->fifths < -7 || m.key_change->fifths > 7)) {
      errors.push_back(std::format("Bar {} invalid key_change fifths", m.bar_number));
    }
    if (m.meter_change.has_value()) {
      if (!m.meter_change->is_valid()) {
        errors.push_back(std::format("Bar {} invalid meter_change", m.bar_number));
      } else {
        cur_meter = *m.meter_change;
      }
    }
    const int full_mticks = cur_meter.measure_ticks();
    if (m.pickup_ticks.has_value() && (*m.pickup_ticks <= 0 || *m.pickup_ticks >= full_mticks)) {
      errors.push_back(std::format("Bar {} pickup_ticks {} must be in (0, {})", m.bar_number,
                                   *m.pickup_ticks, full_mticks));
    }
    const int mticks =
        (m.pickup_ticks.has_value() && *m.pickup_ticks > 0 && *m.pickup_ticks < full_mticks)
            ? *m.pickup_ticks
            : full_mticks;
    bar_ticks.push_back(mticks);
    validate_staff_events(m.bar_number, "treble", m.treble_events, mticks, treble_open_ties,
                          errors);
    validate_staff_events(m.bar_number, "bass", m.bass_events, mticks, bass_open_ties, errors);

    for (const auto& ha : m.harmony) {
      if (ha.start_tick < 0 || ha.start_tick >= mticks) {
        errors.push_back(
            std::format("Bar {} harmony start_tick {} out of range", m.bar_number, ha.start_tick));
      }
      if (!ha.chord_symbol.empty()) {
        const auto parsed = parse_chord_symbol(ha.chord_symbol);
        if (!parsed.has_value()) {
          errors.push_back(std::format("Bar {} invalid chord_symbol '{}': {}", m.bar_number,
                                       ha.chord_symbol, parsed.error().message));
        }
      }
    }

    for (const auto& dyn : m.dynamics) {
      if (dyn.start_tick < 0 || dyn.start_tick >= mticks) {
        errors.push_back(std::format("Bar {} dynamic start_tick {} out of [0, {})", m.bar_number,
                                     dyn.start_tick, mticks));
      }
    }
    for (const auto& hp : m.hairpins) {
      if (hp.start_tick < 0 || hp.end_tick <= hp.start_tick || hp.end_tick > mticks) {
        errors.push_back(std::format("Bar {} hairpin span [{}, {}) out of [0, {}]", m.bar_number,
                                     hp.start_tick, hp.end_tick, mticks));
      }
    }
    for (const auto& cc : m.clef_changes) {
      if (cc.start_tick < 0 || cc.start_tick >= mticks) {
        errors.push_back(std::format("Bar {} clef_change start_tick {} out of [0, {})",
                                     m.bar_number, cc.start_tick, mticks));
      }
    }
    for (const auto& tc : m.tempo_changes) {
      if (tc.start_tick < 0 || tc.start_tick >= mticks) {
        errors.push_back(std::format("Bar {} tempo_change start_tick {} out of [0, {})",
                                     m.bar_number, tc.start_tick, mticks));
      }
      if (!std::isfinite(tc.bpm) || tc.bpm < 20.0 || tc.bpm > 300.0) {
        errors.push_back(
            std::format("Bar {} tempo_change bpm {} out of [20, 300]", m.bar_number, tc.bpm));
      }
    }
  }

  for (const MidiPitch p : treble_open_ties) {
    errors.push_back(std::format("Dangling treble tie_start on MIDI {}", p));
  }
  for (const MidiPitch p : bass_open_ties) {
    errors.push_back(std::format("Dangling bass tie_start on MIDI {}", p));
  }

  for (std::size_t si = 0; si < score.slurs.size(); ++si) {
    const auto& sl = score.slurs[si];
    if (sl.start_bar >= score.measures.size() || sl.end_bar >= score.measures.size() ||
        sl.start_bar > sl.end_bar || (sl.start_bar == sl.end_bar && sl.start_tick >= sl.end_tick) ||
        sl.start_tick < 0 || sl.start_tick > bar_ticks[sl.start_bar] || sl.end_tick < 0 ||
        sl.end_tick > bar_ticks[sl.end_bar]) {
      errors.push_back(std::format("Slur {} has invalid span ({}:{} -> {}:{})", si, sl.start_bar,
                                   sl.start_tick, sl.end_bar, sl.end_tick));
    }
  }
  for (std::size_t pi = 0; pi < score.pedals.size(); ++pi) {
    const auto& pd = score.pedals[pi];
    if (pd.start_bar >= score.measures.size() || pd.end_bar >= score.measures.size() ||
        pd.start_bar > pd.end_bar || (pd.start_bar == pd.end_bar && pd.start_tick >= pd.end_tick) ||
        pd.start_tick < 0 || pd.start_tick > bar_ticks[pd.start_bar] || pd.end_tick < 0 ||
        pd.end_tick > bar_ticks[pd.end_bar]) {
      errors.push_back(std::format("Pedal {} has invalid span ({}:{} -> {}:{})", pi, pd.start_bar,
                                   pd.start_tick, pd.end_bar, pd.end_tick));
    }
  }
  for (std::size_t oi = 0; oi < score.ottavas.size(); ++oi) {
    const auto& ov = score.ottavas[oi];
    if ((ov.octave_shift != 1 && ov.octave_shift != -1) || ov.start_bar >= score.measures.size() ||
        ov.end_bar >= score.measures.size() || ov.start_bar > ov.end_bar ||
        (ov.start_bar == ov.end_bar && ov.start_tick >= ov.end_tick) || ov.start_tick < 0 ||
        ov.start_tick > bar_ticks[ov.start_bar] || ov.end_tick < 0 ||
        ov.end_tick > bar_ticks[ov.end_bar]) {
      errors.push_back(std::format("Ottava {} has invalid span or shift ({}:{} -> {}:{}, {})", oi,
                                   ov.start_bar, ov.start_tick, ov.end_bar, ov.end_tick,
                                   ov.octave_shift));
    }
  }

  for (std::size_t p = 0; p < score.phrases.size(); ++p) {
    const auto& ph = score.phrases[p];
    if (ph.label.empty()) {
      errors.push_back(std::format("Phrase {} label must not be empty", p));
    }
    if (ph.start_bar > ph.end_bar || ph.end_bar >= score.measures.size()) {
      errors.push_back(std::format("Phrase '{}' has invalid bar range [{}, {}]", ph.label,
                                   ph.start_bar, ph.end_bar));
    }
  }

  if (!errors.empty()) {
    return std::unexpected(std::move(errors));
  }
  return {};
}

std::vector<LessonPhrase> auto_partition_phrases(std::size_t bar_count) {
  std::vector<LessonPhrase> out;
  if (bar_count == 0U) {
    return out;
  }
  const std::size_t chunk = (bar_count <= 24U) ? 4U : 8U;
  std::size_t start = 0U;
  std::size_t idx = 0U;
  while (start < bar_count) {
    std::size_t end = std::min(bar_count - 1U, start + chunk - 1U);
    if (bar_count - (end + 1U) == 1U) {
      end = bar_count - 1U;
    }
    const char letter = static_cast<char>('A' + static_cast<int>(idx % 26U));
    out.push_back(LessonPhrase{
        .label = std::format("Phrase {} (Bars {}-{})", letter, start + 1U, end + 1U),
        .start_bar = start,
        .end_bar = end,
    });
    start = end + 1U;
    ++idx;
  }
  return out;
}

std::vector<LessonPhrase> effective_phrases(const LessonScore& score) {
  if (!score.phrases.empty()) {
    return score.phrases;
  }
  return auto_partition_phrases(score.measures.size());
}

std::expected<LessonScore, std::string> build_seam_practice_score(const LessonScore& current,
                                                                  const LessonScore& next,
                                                                  std::size_t tail_bars,
                                                                  std::size_t head_bars) {
  if (current.measures.empty() || next.measures.empty()) {
    return std::unexpected("Cannot build seam practice score from empty measures");
  }
  const std::size_t n_tail =
      std::min(std::max<std::size_t>(1U, tail_bars), current.measures.size());
  const std::size_t n_head = std::min(std::max<std::size_t>(1U, head_bars), next.measures.size());
  const std::size_t tail_start = current.measures.size() - n_tail;

  KeySignature cur_key = current.meta.key;
  TimeSignature cur_meter = current.meta.time_signature;
  double cur_bpm = current.meta.target_bpm;
  Clef cur_treble_clef = Clef::Treble;
  Clef cur_bass_clef = Clef::Bass;

  for (std::size_t i = 0; i < tail_start; ++i) {
    const auto& m = current.measures[i];
    if (m.key_change.has_value()) {
      cur_key = *m.key_change;
    }
    if (m.meter_change.has_value()) {
      cur_meter = *m.meter_change;
    }
    for (const auto& tc : m.tempo_changes) {
      cur_bpm = tc.bpm;
    }
    for (const auto& cc : m.clef_changes) {
      if (cc.treble_staff) {
        cur_treble_clef = cc.clef;
      } else {
        cur_bass_clef = cc.clef;
      }
    }
  }

  LessonScore out{};
  out.meta.id = std::format("seam_{}_{}", current.meta.id, next.meta.id);
  out.meta.tier = current.meta.tier;
  out.meta.order_in_tier = current.meta.order_in_tier;
  out.meta.title = std::format("Seam Practice: {} -> {}", current.meta.title, next.meta.title);
  out.meta.composer_source = current.meta.composer_source;
  out.meta.key = cur_key;
  out.meta.time_signature = cur_meter;
  out.meta.target_bpm = cur_bpm;
  out.meta.tempo_marking = current.meta.tempo_marking;
  out.meta.theory.summary =
      std::format("Focused {}-bar seam transition bridging the end of '{}' into '{}'.",
                  n_tail + n_head, current.meta.title, next.meta.title);
  out.meta.theory.pattern_tip =
      "Watch for key, meter, tempo, and clef transitions right across the middle seam.";
  out.meta.theory.technique_tip =
      "Keep your hands relaxed and anticipate the upcoming hand position one beat before the seam.";
  out.meta.theory.ballade_link = current.meta.theory.ballade_link;
  out.meta.theory.concept_title = "Seam Stitching Across Ballade No. 1 Modules";
  out.meta.theory.concept_paragraphs = {
      out.meta.theory.summary,
      "Practicing 4 bars before and 4 bars after each module boundary prevents hesitation when "
      "performing the complete 264-bar Ballade end-to-end.",
  };

  auto strip_ties_at_boundary = [](std::vector<LessonEvent>& evs, bool clear_stop,
                                   bool clear_start) {
    for (auto& ev : evs) {
      for (auto& n : ev.notes) {
        if (clear_stop) {
          n.tie_stop = false;
        }
        if (clear_start) {
          n.tie_start = false;
        }
      }
    }
  };

  KeySignature exit_key = cur_key;
  TimeSignature exit_meter = cur_meter;
  double exit_bpm = cur_bpm;
  Clef exit_treble_clef = cur_treble_clef;
  Clef exit_bass_clef = cur_bass_clef;

  for (std::size_t i = tail_start; i < current.measures.size(); ++i) {
    LessonMeasure m = current.measures[i];
    if (m.key_change.has_value()) {
      exit_key = *m.key_change;
    }
    if (m.meter_change.has_value()) {
      exit_meter = *m.meter_change;
    }
    for (const auto& tc : m.tempo_changes) {
      exit_bpm = tc.bpm;
    }
    for (const auto& cc : m.clef_changes) {
      if (cc.treble_staff) {
        exit_treble_clef = cc.clef;
      } else {
        exit_bass_clef = cc.clef;
      }
    }
    if (i == tail_start) {
      if (cur_treble_clef != Clef::Treble) {
        m.clef_changes.insert(
            m.clef_changes.begin(),
            ClefChange{.start_tick = 0, .clef = cur_treble_clef, .treble_staff = true});
      }
      if (cur_bass_clef != Clef::Bass) {
        m.clef_changes.insert(
            m.clef_changes.begin(),
            ClefChange{.start_tick = 0, .clef = cur_bass_clef, .treble_staff = false});
      }
    }
    const bool is_first = (i == tail_start);
    const bool is_last_tail = (i + 1U == current.measures.size());
    strip_ties_at_boundary(m.treble_events, is_first, is_last_tail);
    strip_ties_at_boundary(m.bass_events, is_first, is_last_tail);
    out.measures.push_back(std::move(m));
  }

  for (std::size_t j = 0; j < n_head; ++j) {
    LessonMeasure m = next.measures[j];
    if (j == 0U) {
      if (next.meta.key != exit_key && !m.key_change.has_value()) {
        m.key_change = next.meta.key;
      }
      if (next.meta.time_signature != exit_meter && !m.meter_change.has_value()) {
        m.meter_change = next.meta.time_signature;
      }
      if (std::abs(next.meta.target_bpm - exit_bpm) > 0.5 && m.tempo_changes.empty()) {
        m.tempo_changes.push_back(TempoEvent{
            .start_tick = 0, .bpm = next.meta.target_bpm, .label = next.meta.tempo_marking});
      }
      if (exit_treble_clef != Clef::Treble) {
        m.clef_changes.insert(
            m.clef_changes.begin(),
            ClefChange{.start_tick = 0, .clef = Clef::Treble, .treble_staff = true});
      }
      if (exit_bass_clef != Clef::Bass) {
        m.clef_changes.insert(
            m.clef_changes.begin(),
            ClefChange{.start_tick = 0, .clef = Clef::Bass, .treble_staff = false});
      }
    }
    const bool is_first_head = (j == 0U);
    const bool is_last = (j + 1U == n_head);
    strip_ties_at_boundary(m.treble_events, is_first_head, is_last);
    strip_ties_at_boundary(m.bass_events, is_first_head, is_last);
    out.measures.push_back(std::move(m));
  }

  out.phrases = {
      LessonPhrase{.label = std::format("Ending of {}", current.meta.title),
                   .start_bar = 0U,
                   .end_bar = n_tail - 1U},
      LessonPhrase{.label = std::format("Entry of {}", next.meta.title),
                   .start_bar = n_tail,
                   .end_bar = n_tail + n_head - 1U},
  };

  auto remap_spans = [&](const LessonScore& src, std::size_t src_start, std::size_t src_end,
                         std::size_t dst_offset, std::span<const int> bar_ticks) {
    for (const auto& sl : src.slurs) {
      if (sl.end_bar < src_start || sl.start_bar > src_end) {
        continue;
      }
      const std::size_t sb =
          dst_offset + (sl.start_bar < src_start ? 0U : sl.start_bar - src_start);
      const std::size_t eb =
          dst_offset + (sl.end_bar > src_end ? (src_end - src_start) : sl.end_bar - src_start);
      const int st = (sl.start_bar < src_start) ? 0 : std::clamp(sl.start_tick, 0, bar_ticks[sb]);
      const int et =
          (sl.end_bar > src_end) ? bar_ticks[eb] : std::clamp(sl.end_tick, 0, bar_ticks[eb]);
      if (sb < eb || (sb == eb && st < et)) {
        out.slurs.push_back(SlurSpan{
            .start_bar = sb, .start_tick = st, .end_bar = eb, .end_tick = et, .treble = sl.treble});
      }
    }
    for (const auto& pd : src.pedals) {
      if (pd.end_bar < src_start || pd.start_bar > src_end) {
        continue;
      }
      const std::size_t sb =
          dst_offset + (pd.start_bar < src_start ? 0U : pd.start_bar - src_start);
      const std::size_t eb =
          dst_offset + (pd.end_bar > src_end ? (src_end - src_start) : pd.end_bar - src_start);
      const int st = (pd.start_bar < src_start) ? 0 : std::clamp(pd.start_tick, 0, bar_ticks[sb]);
      const int et =
          (pd.end_bar > src_end) ? bar_ticks[eb] : std::clamp(pd.end_tick, 0, bar_ticks[eb]);
      if (sb < eb || (sb == eb && st < et)) {
        out.pedals.push_back(
            PedalSpan{.start_bar = sb, .start_tick = st, .end_bar = eb, .end_tick = et});
      }
    }
    for (const auto& ov : src.ottavas) {
      if (ov.end_bar < src_start || ov.start_bar > src_end) {
        continue;
      }
      const std::size_t sb =
          dst_offset + (ov.start_bar < src_start ? 0U : ov.start_bar - src_start);
      const std::size_t eb =
          dst_offset + (ov.end_bar > src_end ? (src_end - src_start) : ov.end_bar - src_start);
      const int st = (ov.start_bar < src_start) ? 0 : std::clamp(ov.start_tick, 0, bar_ticks[sb]);
      const int et =
          (ov.end_bar > src_end) ? bar_ticks[eb] : std::clamp(ov.end_tick, 0, bar_ticks[eb]);
      if (sb < eb || (sb == eb && st < et)) {
        out.ottavas.push_back(OttavaSpan{.start_bar = sb,
                                         .start_tick = st,
                                         .end_bar = eb,
                                         .end_tick = et,
                                         .treble = ov.treble,
                                         .octave_shift = ov.octave_shift});
      }
    }
  };

  std::vector<int> out_bar_ticks;
  out_bar_ticks.reserve(out.measures.size());
  TimeSignature m_run = out.meta.time_signature;
  for (const auto& m : out.measures) {
    if (m.meter_change.has_value()) {
      m_run = *m.meter_change;
    }
    out_bar_ticks.push_back(effective_measure_ticks(m, m_run));
  }
  remap_spans(current, tail_start, current.measures.size() - 1U, 0U, out_bar_ticks);
  remap_spans(next, 0U, n_head - 1U, n_tail, out_bar_ticks);

  return out;
}

ReachPieceSummary analyze_reach_piece(const LessonScore& score) {
  ReachPieceSummary out{};
  out.accidental_count = std::abs(static_cast<int>(score.meta.key.fifths));
  out.phrase_count = effective_phrases(score).size();

  bool has_fast_subdivisions = false;
  auto scan_events = [&](const std::vector<LessonEvent>& evs) {
    for (const auto& ev : evs) {
      if (ev.is_rest || ev.notes.empty()) {
        continue;
      }
      if (ev.duration.base == NoteBaseDuration::Sixteenth ||
          ev.duration.base == NoteBaseDuration::ThirtySecond || ev.tuplet.has_value()) {
        has_fast_subdivisions = true;
      }
      if (ev.notes.size() >= 2U) {
        int lo = static_cast<int>(ev.notes.front().midi);
        int hi = lo;
        for (const auto& n : ev.notes) {
          lo = std::min(lo, static_cast<int>(n.midi));
          hi = std::max(hi, static_cast<int>(n.midi));
        }
        out.max_hand_span_semitones = std::max(out.max_hand_span_semitones, hi - lo);
      }
    }
  };

  for (const auto& m : score.measures) {
    scan_events(m.treble_events);
    scan_events(m.bass_events);
  }

  const bool dense_key = out.accidental_count >= 4;
  const bool wide_span = out.max_hand_span_semitones > 9;
  const bool long_piece = score.measures.size() >= 24U;
  out.is_reach_piece = dense_key || wide_span || has_fast_subdivisions || long_piece;

  if (!out.is_reach_piece) {
    out.coach_note =
        "Comfortable reading range. Start right in with Phrase 1 right hand in Wait mode.";
    return out;
  }

  std::string traits;
  auto append_trait = [&](std::string_view t) {
    if (!traits.empty()) {
      traits += " \xC2\xB7 ";
    }
    traits += t;
  };
  if (dense_key) {
    append_trait(
        std::format("{} {}", out.accidental_count, score.meta.key.fifths > 0 ? "sharps" : "flats"));
  }
  if (wide_span) {
    append_trait("wide hand spans");
  }
  if (has_fast_subdivisions) {
    append_trait("fast subdivisions");
  }
  if (long_piece) {
    append_trait(std::format("{} bars", score.measures.size()));
  }

  out.coach_note = std::format(
      "Ambitious Reach Piece ({}). Start with Phrase 1 right hand at 60% for a quick musical win.",
      traits);

  const auto meter = score.meta.time_signature;
  if (meter.numerator == 3 && meter.denominator == 4) {
    out.suggested_bridge_lesson_id = (score.meta.key.mode == Mode::Minor) ? "t5_04" : "t2_02";
  } else if ((meter.numerator == 6 && meter.denominator == 8) ||
             (meter.numerator == 6 && meter.denominator == 4)) {
    out.suggested_bridge_lesson_id = "t4_05";
  } else if (score.meta.key.mode == Mode::Minor && (out.accidental_count >= 3 || wide_span)) {
    out.suggested_bridge_lesson_id = "t5_02";
  } else if (has_fast_subdivisions) {
    out.suggested_bridge_lesson_id = "t4_01";
  } else {
    out.suggested_bridge_lesson_id = "t3_03";
  }
  return out;
}

std::string recommended_rhythm_preset_for_score(const LessonScore& score) {
  if (!score.meta.theory.recommended_rhythm_preset.empty()) {
    return score.meta.theory.recommended_rhythm_preset;
  }
  const auto meter = score.meta.time_signature;
  if (score.meta.tier >= 9U) {
    return "rhy_t9_poly_4_3";
  }
  if (score.meta.tier >= 8U) {
    return "rhy_t8_poly_3_2";
  }
  if (meter.numerator == 12 && meter.denominator == 8) {
    return "rhy_t6_bel_canto_12_8";
  }
  if ((meter.numerator == 6 && meter.denominator == 8) ||
      (meter.numerator == 6 && meter.denominator == 4)) {
    return "rhy_t4_compound";
  }
  if (meter.numerator == 3 && meter.denominator == 4) {
    return "rhy_t2_waltz";
  }
  if (score.meta.tier >= 5U) {
    return "rhy_t5_sixteenth_bursts";
  }
  if (score.meta.tier >= 2U) {
    return "rhy_t2_dotted";
  }
  return "rhy_t1_basics";
}

std::string recommended_harmony_preset_for_score(const LessonScore& score) {
  if (!score.meta.theory.recommended_harmony_preset.empty()) {
    return score.meta.theory.recommended_harmony_preset;
  }
  const bool is_minor = (score.meta.key.mode == Mode::Minor);
  if (score.meta.tier >= 8U && is_minor) {
    return "harm_t8_deceptive_aug6";
  }
  if (score.meta.tier >= 6U && is_minor) {
    return "harm_t6_neapolitan";
  }
  if (score.meta.tier >= 5U && !is_minor) {
    return "harm_t5_modal_mixture";
  }
  if (score.meta.tier >= 4U && !is_minor) {
    return "harm_t4_sec_dom";
  }
  if (is_minor && score.meta.tier >= 3U) {
    return "harm_t3_minor_cadence";
  }
  if (score.meta.tier >= 2U) {
    return "harm_t2_inversions";
  }
  return "harm_t1_primary";
}

std::string recommended_checkpoint_for_score(const LessonScore& score) {
  if (!score.meta.theory.recommended_checkpoint.empty()) {
    return score.meta.theory.recommended_checkpoint;
  }
  if (score.meta.tier >= 9U) {
    return "tech_relaxed_octaves";
  }
  if (score.meta.tier >= 5U) {
    const auto meter = score.meta.time_signature;
    if ((meter.numerator == 3 && meter.denominator == 4) ||
        (meter.numerator == 6 && meter.denominator == 4)) {
      return "tech_lh_stride_arc";
    }
    return "tech_arm_weight_voicing";
  }
  if (score.meta.tier >= 2U) {
    return "tech_wrist_rotation";
  }
  if (score.meta.tier >= 1U) {
    return "tech_thumb_under";
  }
  return {};
}

std::string recommended_technique_animation_for_score(const LessonScore& score) {
  if (!score.meta.theory.recommended_checkpoint.empty()) {
    return score.meta.theory.recommended_checkpoint;
  }

  std::string tip_lower = score.meta.theory.technique_tip;
  for (char& ch : tip_lower) {
    if (ch >= 'A' && ch <= 'Z') {
      ch = static_cast<char>(ch - 'A' + 'a');
    }
  }
  auto has = [&](std::string_view needle) { return tip_lower.find(needle) != std::string::npos; };

  if (has("octave") || has("wrist bounce")) {
    return "tech_relaxed_octaves";
  }
  if (has("alberti") || has("forearm rotation") || has("rotat")) {
    return "tech_wrist_rotation";
  }
  if (has("thumb-under") || has("thumb under") || has("scale")) {
    return "tech_thumb_under";
  }
  if (has("voic") || has("soprano") || has("pinky")) {
    return "tech_arm_weight_voicing";
  }
  if (has("leap") || has("stride") || has("bass-to-chord") || has("waltz")) {
    return "tech_lh_stride_arc";
  }
  const bool explicit_no_pedal = has("zero sustain pedal") || has("no pedal") || has("no sustain");
  if (!explicit_no_pedal && has("pedal")) {
    return "found_syncopated_pedal";
  }
  if (has("legato") || has("staccato") || has("detached") || has("transfer arm weight")) {
    return "found_legato_touch";
  }
  if (has("c4-g4") || has("rest gently") || has("curved") || has("posture") || has("arch")) {
    return "found_hand_arch";
  }
  if (!score.pedals.empty() && score.meta.tier >= 5U) {
    return "found_syncopated_pedal";
  }
  const std::string fallback = recommended_checkpoint_for_score(score);
  return fallback.empty() ? std::string("found_hand_arch") : fallback;
}

} // namespace selfano::core
