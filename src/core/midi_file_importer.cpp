#include "core/midi_file_importer.hpp"

#include "core/harmonic_analyzer.hpp"
#include "core/key_signature.hpp"
#include "core/lesson_score.hpp"
#include "core/musicxml_importer.hpp"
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
#include <map>
#include <optional>
#include <set>
#include <span>
#include <string>
#include <utility>
#include <vector>

namespace selfano::core {

namespace {

struct RawMidiNote {
  std::int64_t start_tick{0};
  std::int64_t end_tick{0};
  MidiPitch pitch{60};
  std::uint8_t velocity{80};
  std::size_t track_index{0};
  bool is_treble{true};
  bool tie_from_prev{false};
};

[[nodiscard]] std::string sanitize_utf8_text(std::span<const std::uint8_t> raw) {
  std::string out;
  out.reserve(raw.size());
  std::size_t i = 0U;
  while (i < raw.size()) {
    const std::uint8_t c = raw[i];
    if (c < 0x80U) {
      if (c >= 0x20U && c != 0x7FU) {
        out.push_back(static_cast<char>(c));
      } else if (c == '\t' || c == '\r' || c == '\n') {
        out.push_back(' ');
      }
      ++i;
      continue;
    }
    // Validate 2-, 3-, or 4-byte UTF-8 sequences; skip invalid legacy bytes (e.g.
    // Shift-JIS/Latin-1)
    if ((c & 0xE0U) == 0xC0U && i + 1U < raw.size() && (raw[i + 1U] & 0xC0U) == 0x80U &&
        c >= 0xC2U) {
      out.push_back(static_cast<char>(raw[i]));
      out.push_back(static_cast<char>(raw[i + 1U]));
      i += 2U;
    } else if ((c & 0xF0U) == 0xE0U && i + 2U < raw.size() && (raw[i + 1U] & 0xC0U) == 0x80U &&
               (raw[i + 2U] & 0xC0U) == 0x80U) {
      const std::uint32_t cp = ((static_cast<std::uint32_t>(c) & 0x0FU) << 12U) |
                               ((static_cast<std::uint32_t>(raw[i + 1U]) & 0x3FU) << 6U) |
                               (static_cast<std::uint32_t>(raw[i + 2U]) & 0x3FU);
      if (cp >= 0x0800U && (cp < 0xD800U || cp > 0xDFFFU)) {
        out.push_back(static_cast<char>(raw[i]));
        out.push_back(static_cast<char>(raw[i + 1U]));
        out.push_back(static_cast<char>(raw[i + 2U]));
      }
      i += 3U;
    } else if ((c & 0xF8U) == 0xF0U && i + 3U < raw.size() && (raw[i + 1U] & 0xC0U) == 0x80U &&
               (raw[i + 2U] & 0xC0U) == 0x80U && (raw[i + 3U] & 0xC0U) == 0x80U) {
      const std::uint32_t cp = ((static_cast<std::uint32_t>(c) & 0x07U) << 18U) |
                               ((static_cast<std::uint32_t>(raw[i + 1U]) & 0x3FU) << 12U) |
                               ((static_cast<std::uint32_t>(raw[i + 2U]) & 0x3FU) << 6U) |
                               (static_cast<std::uint32_t>(raw[i + 3U]) & 0x3FU);
      if (cp >= 0x10000U && cp <= 0x10FFFFU) {
        out.push_back(static_cast<char>(raw[i]));
        out.push_back(static_cast<char>(raw[i + 1U]));
        out.push_back(static_cast<char>(raw[i + 2U]));
        out.push_back(static_cast<char>(raw[i + 3U]));
      }
      i += 4U;
    } else {
      ++i;
    }
  }
  while (!out.empty() && out.back() == ' ') {
    out.pop_back();
  }
  std::size_t lead = 0U;
  while (lead < out.size() && out[lead] == ' ') {
    ++lead;
  }
  if (lead > 0U) {
    out.erase(0U, lead);
  }
  return out;
}

[[nodiscard]] MidiPitch fold_into_piano_range(MidiPitch p, std::size_t& folded_count) noexcept {
  int val = static_cast<int>(p);
  if (val >= static_cast<int>(kPianoLowestMidi) && val <= static_cast<int>(kPianoHighestMidi)) {
    return p;
  }
  ++folded_count;
  while (val < static_cast<int>(kPianoLowestMidi)) {
    val += 12;
  }
  while (val > static_cast<int>(kPianoHighestMidi)) {
    val -= 12;
  }
  return static_cast<MidiPitch>(val);
}

struct RawPedalEvent {
  std::int64_t tick{0};
  bool down{false};
};

struct RawTempoEvent {
  std::int64_t tick{0};
  double bpm{84.0};
};

struct RawMeterEvent {
  std::int64_t tick{0};
  TimeSignature meter{4, 4};
};

struct RawKeyEvent {
  std::int64_t tick{0};
  KeySignature key{0, Mode::Major};
};

[[nodiscard]] std::uint16_t read_u16_be(std::span<const std::uint8_t> b, std::size_t off) noexcept {
  return static_cast<std::uint16_t>((static_cast<unsigned>(b[off]) << 8U) |
                                    static_cast<unsigned>(b[off + 1U]));
}

[[nodiscard]] std::uint32_t read_u32_be(std::span<const std::uint8_t> b, std::size_t off) noexcept {
  return (static_cast<std::uint32_t>(b[off]) << 24U) |
         (static_cast<std::uint32_t>(b[off + 1U]) << 16U) |
         (static_cast<std::uint32_t>(b[off + 2U]) << 8U) | static_cast<std::uint32_t>(b[off + 3U]);
}

[[nodiscard]] bool read_vlq(std::span<const std::uint8_t> b, std::size_t& pos, std::size_t end,
                            std::uint32_t& out) noexcept {
  out = 0U;
  for (int i = 0; i < 4; ++i) {
    if (pos >= end) {
      return false;
    }
    const std::uint8_t byte = b[pos++];
    out = (out << 7U) | static_cast<std::uint32_t>(byte & 0x7FU);
    if ((byte & 0x80U) == 0U) {
      return true;
    }
  }
  return false; // VLQ exceeded 4 bytes
}

[[nodiscard]] KeySignature estimate_key_from_notes(const std::vector<RawMidiNote>& notes) noexcept {
  // Krumhansl-Schmuckler major & minor profiles.
  static constexpr std::array<double, 12> kMajorProfile{6.35, 2.23, 3.48, 2.33, 4.38, 4.09,
                                                        2.52, 5.19, 2.39, 3.66, 2.29, 2.88};
  static constexpr std::array<double, 12> kMinorProfile{6.33, 2.68, 3.52, 5.38, 2.60, 3.53,
                                                        2.54, 4.75, 3.98, 2.69, 3.34, 3.17};
  std::array<double, 12> hist{};
  for (const auto& n : notes) {
    const double weight = std::max(60.0, static_cast<double>(n.end_tick - n.start_tick));
    hist[n.pitch % 12U] += weight;
  }

  double best_score = -1e18;
  KeySignature best_key{0, Mode::Major};
  for (int fifths = -6; fifths <= 6; ++fifths) {
    for (const Mode mode : {Mode::Major, Mode::Minor}) {
      const auto ks = make_key_signature(fifths, mode);
      if (!ks.has_value()) {
        continue;
      }
      const int tonic_pc = (mode == Mode::Major) ? (((fifths * 7) % 12 + 12) % 12)
                                                 : (((fifths * 7 + 9) % 12 + 12) % 12);
      const auto& prof = (mode == Mode::Major) ? kMajorProfile : kMinorProfile;
      double score = 0.0;
      for (int pc = 0; pc < 12; ++pc) {
        score += hist[static_cast<std::size_t>((tonic_pc + pc) % 12)] *
                 prof[static_cast<std::size_t>(pc)];
      }
      // Small tie-breaker toward simpler key signatures.
      score -= static_cast<double>(std::abs(fifths)) * 0.001;
      if (score > best_score) {
        best_score = score;
        best_key = *ks;
      }
    }
  }
  return best_key;
}

[[nodiscard]] std::int64_t snap_tick(std::int64_t tick, MidiQuantizeGrid grid,
                                     bool& out_is_triplet) noexcept {
  out_is_triplet = false;
  if (grid == MidiQuantizeGrid::Eighth) {
    constexpr std::int64_t kStep = kTicksPerQuarter / 2; // 240
    return ((tick + kStep / 2) / kStep) * kStep;
  }
  constexpr std::int64_t kStep16 = kTicksPerQuarter / 4; // 120
  const std::int64_t q16 = ((tick + kStep16 / 2) / kStep16) * kStep16;
  if (grid == MidiQuantizeGrid::Sixteenth) {
    return q16;
  }
  // SixteenthAndTriplets: compare straight 16th grid vs eighth-triplet grid (160 ticks).
  constexpr std::int64_t kStepTrip = kTicksPerQuarter / 3; // 160
  const std::int64_t qtrip = ((tick + kStepTrip / 2) / kStepTrip) * kStepTrip;
  const std::int64_t dist16 = std::abs(tick - q16);
  const std::int64_t dist_trip = std::abs(tick - qtrip);
  if (dist_trip + 15 < dist16 && (qtrip % kTicksPerQuarter) != 0) {
    out_is_triplet = true;
    return qtrip;
  }
  return q16;
}

struct MeasureWindow {
  std::int64_t start_tick{0};
  int ticks{kTicksPerQuarter * 4};
  TimeSignature meter{4, 4};
};

void assign_hands(std::vector<RawMidiNote>& notes, const MidiImportOptions& options,
                  std::uint16_t format) {
  if (notes.empty()) {
    return;
  }
  // Check if Format 1 with exactly 2 melodic tracks should preserve track-to-hand assignment.
  if (format == 1U && options.preserve_two_track_split) {
    std::map<std::size_t, std::pair<double, std::size_t>> track_stats;
    for (const auto& n : notes) {
      auto& st = track_stats[n.track_index];
      st.first += static_cast<double>(n.pitch);
      st.second += 1U;
    }
    if (track_stats.size() == 2U) {
      auto it = track_stats.begin();
      const std::size_t trk_a = it->first;
      const double mean_a = it->second.first / static_cast<double>(it->second.second);
      ++it;
      const std::size_t trk_b = it->first;
      const double mean_b = it->second.first / static_cast<double>(it->second.second);
      const std::size_t treble_trk = (mean_a >= mean_b) ? trk_a : trk_b;
      for (auto& n : notes) {
        n.is_treble = (n.track_index == treble_trk);
      }
      return;
    }
  }

  // Dual-Threshold Hysteresis (split +/- 2) + Voice-Leading Pitch Continuity + <= 12 semitone span.
  std::ranges::sort(notes, [](const RawMidiNote& a, const RawMidiNote& b) {
    if (a.start_tick != b.start_tick) {
      return a.start_tick < b.start_tick;
    }
    return a.pitch < b.pitch;
  });

  const int split = static_cast<int>(options.split_point);
  const int hi_thresh = split + 2;
  const int lo_thresh = split - 2;
  double rh_centroid = static_cast<double>(split + 7);
  double lh_centroid = static_cast<double>(split - 8);

  std::size_t i = 0U;
  while (i < notes.size()) {
    const std::int64_t cluster_start = notes[i].start_tick;
    std::size_t j = i + 1U;
    while (j < notes.size() && (notes[j].start_tick - cluster_start) <= 30) {
      ++j;
    }

    int rh_min = 127;
    int rh_max = 0;
    bool has_rh = false;
    int lh_min = 127;
    int lh_max = 0;
    bool has_lh = false;

    // Pass 1: decisive outer notes outside [lo_thresh, hi_thresh].
    for (std::size_t k = i; k < j; ++k) {
      const int p = static_cast<int>(notes[k].pitch);
      if (p >= hi_thresh) {
        notes[k].is_treble = true;
        rh_min = std::min(rh_min, p);
        rh_max = std::max(rh_max, p);
        has_rh = true;
      } else if (p <= lo_thresh) {
        notes[k].is_treble = false;
        lh_min = std::min(lh_min, p);
        lh_max = std::max(lh_max, p);
        has_lh = true;
      }
    }

    // Pass 2: middle-zone notes using voice-leading centroid & <= 12-semitone span sanity.
    for (std::size_t k = i; k < j; ++k) {
      const int p = static_cast<int>(notes[k].pitch);
      if (p >= hi_thresh || p <= lo_thresh) {
        continue;
      }
      const bool rh_fits = !has_rh || (std::max(rh_max, p) - std::min(rh_min, p) <= 12);
      const bool lh_fits = !has_lh || (std::max(lh_max, p) - std::min(lh_min, p) <= 12);
      bool choose_rh = (std::abs(static_cast<double>(p) - rh_centroid) <=
                        std::abs(static_cast<double>(p) - lh_centroid));
      if (choose_rh && !rh_fits && lh_fits) {
        choose_rh = false;
      } else if (!choose_rh && !lh_fits && rh_fits) {
        choose_rh = true;
      }
      notes[k].is_treble = choose_rh;
      if (choose_rh) {
        rh_min = std::min(rh_min, p);
        rh_max = std::max(rh_max, p);
        has_rh = true;
      } else {
        lh_min = std::min(lh_min, p);
        lh_max = std::max(lh_max, p);
        has_lh = true;
      }
    }

    if (has_rh) {
      rh_centroid = 0.65 * rh_centroid + 0.35 * (0.5 * static_cast<double>(rh_min + rh_max));
    }
    if (has_lh) {
      lh_centroid = 0.65 * lh_centroid + 0.35 * (0.5 * static_cast<double>(lh_min + lh_max));
    }
    i = j;
  }
}

void append_rests(std::vector<LessonEvent>& out, int start_tick, int total_ticks) {
  if (total_ticks <= 0) {
    return;
  }
  const auto vals = split_ticks_to_values(total_ticks);
  int cursor = start_tick;
  int consumed = 0;
  for (const auto& rv : vals) {
    out.push_back(LessonEvent{
        .start_tick = cursor,
        .duration = rv,
        .is_rest = true,
        .voice = 0U,
        .notes = {},
    });
    cursor += rv.ticks();
    consumed += rv.ticks();
  }
  // If odd triplet remainder exists, attach exact tick override to keep exact measure tick sum.
  if (consumed < total_ticks) {
    const int rem = total_ticks - consumed;
    out.push_back(LessonEvent{
        .start_tick = cursor,
        .duration = RhythmicValue{NoteBaseDuration::Eighth, false, 0},
        .is_rest = true,
        .voice = 0U,
        .notes = {},
        .tuplet = TupletRatio{3, 2, 0},
        .tick_duration_override = rem,
    });
  }
}

void build_staff_events_for_measure(const std::vector<RawMidiNote>& staff_notes,
                                    const std::vector<RawMidiNote>& carried_in,
                                    const MeasureWindow& win, const MeasureWindow* next_win,
                                    const std::set<MidiPitch>& next_bar_zero_pitches,
                                    const KeySignature& key, MidiQuantizeGrid grid,
                                    std::vector<LessonEvent>& out,
                                    std::vector<RawMidiNote>& carried_out) {
  struct Bucket {
    int start_tick{0};
    int desired_end_tick{0};
    bool is_triplet{false};
    std::vector<MidiPitch> pitches{};
    std::set<MidiPitch> tie_stop_pitches{};
    std::map<MidiPitch, std::int64_t> continue_end_ticks{};
  };

  const std::int64_t win_end = win.start_tick + win.ticks;
  std::map<int, Bucket> buckets;

  auto add_note_to_bucket = [&](const RawMidiNote& n, bool is_carried) {
    const std::int64_t rel_raw =
        is_carried ? 0 : std::clamp<std::int64_t>(n.start_tick - win.start_tick, 0, win.ticks);
    bool trip = false;
    int q_start =
        is_carried
            ? 0
            : static_cast<int>(std::min<std::int64_t>(snap_tick(rel_raw, grid, trip), win.ticks));
    if (q_start >= win.ticks) {
      q_start = std::max(0, win.ticks - (kTicksPerQuarter / 4));
      trip = false;
    }
    const std::int64_t remaining_raw = std::clamp<std::int64_t>(
        n.end_tick - (win.start_tick + static_cast<std::int64_t>(q_start)), 60, win.ticks);
    bool dur_trip = false;
    int q_dur = static_cast<int>(
        std::min<std::int64_t>(snap_tick(remaining_raw, grid, dur_trip), win.ticks));
    if (q_dur <= 0) {
      q_dur = (grid == MidiQuantizeGrid::Eighth) ? (kTicksPerQuarter / 2) : (kTicksPerQuarter / 4);
    }
    const int end_t = static_cast<int>(
        std::min<std::int64_t>(win.ticks, static_cast<std::int64_t>(q_start) + q_dur));
    auto& b = buckets[q_start];
    b.start_tick = q_start;
    b.desired_end_tick = std::max(b.desired_end_tick, end_t);
    b.is_triplet = b.is_triplet || trip;
    b.pitches.push_back(n.pitch);
    if (is_carried) {
      b.tie_stop_pitches.insert(n.pitch);
    }
    if (next_win != nullptr && n.end_tick >= win_end + 60) {
      auto& existing = b.continue_end_ticks[n.pitch];
      existing = std::max(existing, n.end_tick);
    }
  };

  for (const auto& n : carried_in) {
    add_note_to_bucket(n, true);
  }
  for (const auto& n : staff_notes) {
    if (n.start_tick < win.start_tick || n.start_tick >= win_end) {
      continue;
    }
    add_note_to_bucket(n, false);
  }

  if (buckets.empty()) {
    append_rests(out, 0, win.ticks);
    return;
  }

  std::vector<Bucket> ordered;
  ordered.reserve(buckets.size());
  for (auto& [_, b] : buckets) {
    std::ranges::sort(b.pitches);
    b.pitches.erase(std::ranges::unique(b.pitches).begin(), b.pitches.end());
    ordered.push_back(std::move(b));
  }

  int cursor = 0;
  std::uint16_t next_tuplet_group = 1U;
  for (std::size_t idx = 0U; idx < ordered.size(); ++idx) {
    const auto& b = ordered[idx];
    if (b.start_tick > cursor) {
      append_rests(out, cursor, b.start_tick - cursor);
      cursor = b.start_tick;
    }
    const int next_start = (idx + 1U < ordered.size()) ? ordered[idx + 1U].start_tick : win.ticks;
    // Legato/tail cleanup: clamp note duration cleanly at the next onset to avoid messy tie chains.
    const int clamped_end = std::clamp(b.desired_end_tick, cursor + 1, next_start);
    const int dur_ticks = std::max(1, clamped_end - cursor);

    std::vector<LessonNote> base_notes;
    base_notes.reserve(b.pitches.size());
    for (const MidiPitch m : b.pitches) {
      if (const auto sp = spell_midi_in_key(m, key); sp.has_value()) {
        base_notes.push_back(LessonNote{.spelled = *sp, .midi = m});
      }
    }
    if (base_notes.empty()) {
      append_rests(out, cursor, dur_ticks);
      cursor += dur_ticks;
      continue;
    }

    std::set<MidiPitch> barline_tie_starts;
    if (next_win != nullptr && clamped_end == win.ticks && idx + 1U == ordered.size()) {
      for (const auto& [pitch, cont_end] : b.continue_end_ticks) {
        if (!next_bar_zero_pitches.contains(pitch)) {
          barline_tie_starts.insert(pitch);
          carried_out.push_back(RawMidiNote{
              .start_tick = next_win->start_tick,
              .end_tick = cont_end,
              .pitch = pitch,
              .velocity = 80U,
              .track_index = 0U,
              .is_treble = true,
              .tie_from_prev = true,
          });
        }
      }
    }

    // Check if this event fits an exact triplet slot (160 ticks = eighth triplet, 320 = quarter
    // triplet) or is shorter than the smallest standard 32nd-note value (60 ticks).
    const auto vals = split_ticks_to_values(dur_ticks);
    if (dur_ticks == 160 || dur_ticks == 320 || b.is_triplet || vals.empty()) {
      const NoteBaseDuration base_d =
          (dur_ticks >= 280)
              ? NoteBaseDuration::Quarter
              : ((dur_ticks >= 120) ? NoteBaseDuration::Eighth : NoteBaseDuration::Sixteenth);
      for (auto& ln : base_notes) {
        ln.tie_stop = b.tie_stop_pitches.contains(ln.midi);
        ln.tie_start = barline_tie_starts.contains(ln.midi);
      }
      out.push_back(LessonEvent{
          .start_tick = cursor,
          .duration = RhythmicValue{base_d, false, 0},
          .is_rest = false,
          .voice = 0U,
          .notes = std::move(base_notes),
          .tuplet = TupletRatio{3, 2, next_tuplet_group},
          .tick_duration_override = dur_ticks,
      });
      if ((cursor + dur_ticks) % kTicksPerQuarter == 0 || vals.empty()) {
        ++next_tuplet_group;
      }
      cursor += dur_ticks;
      continue;
    }

    int emitted = 0;
    for (std::size_t vi = 0U; vi < vals.size(); ++vi) {
      std::vector<LessonNote> seg_notes = base_notes;
      for (auto& ln : seg_notes) {
        ln.tie_start = (vi + 1U < vals.size()) ||
                       ((vi + 1U == vals.size()) && barline_tie_starts.contains(ln.midi));
        ln.tie_stop = (vi > 0U) || ((vi == 0U) && b.tie_stop_pitches.contains(ln.midi));
      }
      out.push_back(LessonEvent{
          .start_tick = cursor,
          .duration = vals[vi],
          .is_rest = false,
          .voice = 0U,
          .notes = std::move(seg_notes),
      });
      cursor += vals[vi].ticks();
      emitted += vals[vi].ticks();
    }
    if (emitted < dur_ticks) {
      const int rem = dur_ticks - emitted;
      // Fold sub-60-tick triplet remainder into the final note segment rather than dropping a
      // phantom rest.
      auto& last_ev = out.back();
      last_ev.tick_duration_override = last_ev.event_ticks() + rem;
      last_ev.tuplet = TupletRatio{3, 2, next_tuplet_group++};
      cursor += rem;
    }
  }

  if (cursor < win.ticks) {
    append_rests(out, cursor, win.ticks - cursor);
  }
}

} // namespace

bool is_midi_file_bytes(std::span<const std::uint8_t> bytes) noexcept {
  return bytes.size() >= 14U && bytes[0] == 'M' && bytes[1] == 'T' && bytes[2] == 'h' &&
         bytes[3] == 'd';
}

std::expected<MusicXmlImportResult, std::string>
import_midi_bytes(std::span<const std::uint8_t> bytes, MidiImportOptions options) {
  if (bytes.size() < 14U) {
    return std::unexpected("MIDI file is too short to contain an MThd header");
  }
  if (bytes.size() > kMaxMidiFileBytes) {
    return std::unexpected(std::format("MIDI file exceeds {} MiB safety limit",
                                       kMaxMidiFileBytes / (std::size_t{1024} * 1024U)));
  }
  if (!is_midi_file_bytes(bytes)) {
    return std::unexpected("Invalid MIDI header (expected 'MThd')");
  }

  const std::uint32_t header_len = read_u32_be(bytes, 4U);
  if (header_len < 6U || 8U + static_cast<std::size_t>(header_len) > bytes.size()) {
    return std::unexpected("Corrupt MIDI MThd header length");
  }
  const std::uint16_t format = read_u16_be(bytes, 8U);
  const std::uint16_t num_tracks = read_u16_be(bytes, 10U);
  const std::uint16_t division = read_u16_be(bytes, 12U);

  if (format > 1U) {
    return std::unexpected(std::format(
        "Unsupported SMF format {} (only Format 0 and Format 1 are supported)", format));
  }
  if ((division & 0x8000U) != 0U || division == 0U) {
    return std::unexpected("Unsupported SMPTE MIDI time division (expected ticks-per-quarter)");
  }

  const double tick_scale = static_cast<double>(kTicksPerQuarter) / static_cast<double>(division);
  auto scale_t = [&](std::uint64_t raw_tick) -> std::int64_t {
    return static_cast<std::int64_t>(std::llround(static_cast<double>(raw_tick) * tick_scale));
  };

  std::vector<RawMidiNote> all_notes;
  std::vector<RawPedalEvent> pedal_events;
  std::vector<RawTempoEvent> tempo_events;
  std::vector<RawMeterEvent> meter_events;
  std::vector<RawKeyEvent> key_events;
  std::string detected_title;
  std::vector<std::string> warnings;

  std::size_t pos = 8U + static_cast<std::size_t>(header_len);
  std::size_t parsed_tracks = 0U;

  while (pos + 8U <= bytes.size() && parsed_tracks < num_tracks) {
    const bool is_mtrk = (bytes[pos] == 'M' && bytes[pos + 1U] == 'T' && bytes[pos + 2U] == 'r' &&
                          bytes[pos + 3U] == 'k');
    const std::uint32_t chunk_len = read_u32_be(bytes, pos + 4U);
    pos += 8U;
    if (chunk_len > bytes.size() - pos) {
      return std::unexpected("Truncated MIDI MTrk chunk");
    }
    const std::size_t chunk_end = pos + static_cast<std::size_t>(chunk_len);
    if (!is_mtrk) {
      pos = chunk_end;
      continue;
    }

    std::uint64_t abs_tick = 0U;
    std::uint8_t running_status = 0U;
    // Active notes per (channel * 128 + pitch)
    std::array<std::optional<std::pair<std::uint64_t, std::uint8_t>>, std::size_t{16} * 128U>
        active{};

    while (pos < chunk_end) {
      std::uint32_t delta = 0U;
      if (!read_vlq(bytes, pos, chunk_end, delta)) {
        return std::unexpected("Malformed VLQ delta-time inside MIDI track");
      }
      abs_tick += delta;
      if (pos >= chunk_end) {
        break;
      }

      std::uint8_t status = bytes[pos];
      if ((status & 0x80U) != 0U) {
        ++pos;
        if (status < 0xF0U) {
          running_status = status;
        } else if (status <= 0xF7U || status == 0xFFU) {
          // Per SMF 1.0, System Common, SysEx, and Meta events cancel running status.
          running_status = 0U;
        }
        // System Realtime bytes (0xF8..0xFE) have 0 data bytes and leave running status intact.
      } else {
        if (running_status == 0U) {
          return std::unexpected("Invalid MIDI running status before any status byte");
        }
        status = running_status;
      }

      if (status >= 0xF8U && status <= 0xFEU) {
        continue;
      }

      if (status == 0xFFU) {
        if (pos >= chunk_end) {
          return std::unexpected("Truncated MIDI meta event");
        }
        const std::uint8_t meta_type = bytes[pos++];
        std::uint32_t mlen = 0U;
        if (!read_vlq(bytes, pos, chunk_end, mlen) || mlen > chunk_end - pos) {
          return std::unexpected("Truncated MIDI meta payload");
        }
        const std::size_t mstart = pos;
        pos += mlen;

        if (meta_type == 0x03U && detected_title.empty() && mlen > 0U) {
          std::string name = sanitize_utf8_text(bytes.subspan(mstart, mlen));
          if (!name.empty() && name != "Piano" && name != "Track 1" && name != "Right Hand") {
            detected_title = std::move(name);
          }
        } else if (meta_type == 0x51U && mlen == 3U) {
          const std::uint32_t us = (static_cast<std::uint32_t>(bytes[mstart]) << 16U) |
                                   (static_cast<std::uint32_t>(bytes[mstart + 1U]) << 8U) |
                                   static_cast<std::uint32_t>(bytes[mstart + 2U]);
          if (us > 0U) {
            const double bpm = std::clamp(60000000.0 / static_cast<double>(us), 30.0, 240.0);
            tempo_events.push_back(RawTempoEvent{.tick = scale_t(abs_tick), .bpm = bpm});
          }
        } else if (meta_type == 0x58U && mlen >= 2U) {
          const int num = std::clamp(static_cast<int>(bytes[mstart]), 1, 12);
          const unsigned dpow =
              static_cast<unsigned>(std::clamp(static_cast<int>(bytes[mstart + 1U]), 1, 3));
          const int denom = static_cast<int>(1U << dpow);
          meter_events.push_back(RawMeterEvent{
              .tick = scale_t(abs_tick),
              .meter =
                  TimeSignature{static_cast<std::uint8_t>(num), static_cast<std::uint8_t>(denom)},
          });
        } else if (meta_type == 0x59U && mlen == 2U) {
          const std::uint8_t raw_sf = bytes[mstart];
          const int sf =
              (raw_sf >= 0x80U) ? (static_cast<int>(raw_sf) - 256) : static_cast<int>(raw_sf);
          const Mode mode = (bytes[mstart + 1U] != 0U) ? Mode::Minor : Mode::Major;
          if (const auto ks = make_key_signature(std::clamp(sf, -7, 7), mode); ks.has_value()) {
            key_events.push_back(RawKeyEvent{.tick = scale_t(abs_tick), .key = *ks});
          }
        } else if (meta_type == 0x2FU) {
          break;
        }
        continue;
      }

      if (status == 0xF0U || status == 0xF7U) {
        std::uint32_t slen = 0U;
        if (!read_vlq(bytes, pos, chunk_end, slen) || slen > chunk_end - pos) {
          return std::unexpected("Truncated MIDI SysEx event");
        }
        pos += slen;
        continue;
      }

      if (status >= 0xF1U && status <= 0xF6U) {
        std::size_t skip_bytes = 0U;
        if (status == 0xF1U || status == 0xF3U) {
          skip_bytes = 1U;
        } else if (status == 0xF2U) {
          skip_bytes = 2U;
        }
        if (skip_bytes > chunk_end - pos) {
          return std::unexpected("Truncated MIDI System Common event");
        }
        pos += skip_bytes;
        continue;
      }

      const std::uint8_t hi = static_cast<std::uint8_t>(status & 0xF0U);
      const std::uint8_t ch = static_cast<std::uint8_t>(status & 0x0FU);
      const std::size_t data_bytes = (hi == 0xC0U || hi == 0xD0U) ? 1U : 2U;
      if (data_bytes > chunk_end - pos) {
        return std::unexpected("Truncated MIDI channel message");
      }
      const std::uint8_t d1 = bytes[pos++];
      const std::uint8_t d2 = (data_bytes == 2U) ? bytes[pos++] : 0U;

      // Ignore General MIDI percussion channel 10 (0-based channel 9).
      if (ch == 9U) {
        continue;
      }

      if (hi == 0x90U && d2 > 0U && d1 < 128U) {
        const std::size_t slot = static_cast<std::size_t>(ch) * 128U + d1;
        if (active[slot].has_value()) {
          all_notes.push_back(RawMidiNote{
              .start_tick = scale_t(active[slot]->first),
              .end_tick = std::max(scale_t(active[slot]->first) + 60, scale_t(abs_tick)),
              .pitch = d1,
              .velocity = active[slot]->second,
              .track_index = parsed_tracks,
          });
        }
        active[slot] = std::pair{abs_tick, d2};
      } else if ((hi == 0x80U || (hi == 0x90U && d2 == 0U)) && d1 < 128U) {
        const std::size_t slot = static_cast<std::size_t>(ch) * 128U + d1;
        if (active[slot].has_value()) {
          all_notes.push_back(RawMidiNote{
              .start_tick = scale_t(active[slot]->first),
              .end_tick = std::max(scale_t(active[slot]->first) + 60, scale_t(abs_tick)),
              .pitch = d1,
              .velocity = active[slot]->second,
              .track_index = parsed_tracks,
          });
          active[slot].reset();
        }
      } else if (hi == 0xB0U && d1 == 64U) {
        pedal_events.push_back(RawPedalEvent{.tick = scale_t(abs_tick), .down = (d2 >= 64U)});
      }
    }

    // Close any hanging notes cleanly at end of track.
    for (std::size_t slot = 0U; slot < active.size(); ++slot) {
      if (active[slot].has_value()) {
        const auto pitch = static_cast<MidiPitch>(slot % 128U);
        all_notes.push_back(RawMidiNote{
            .start_tick = scale_t(active[slot]->first),
            .end_tick = std::max(scale_t(active[slot]->first) + 120, scale_t(abs_tick)),
            .pitch = pitch,
            .velocity = active[slot]->second,
            .track_index = parsed_tracks,
        });
      }
    }

    pos = chunk_end;
    ++parsed_tracks;
  }

  if (all_notes.empty()) {
    return std::unexpected("MIDI file contains no playable piano notes");
  }

  // Fold any notes outside the 88-key piano range [21, 108] by octaves so DAW keyswitches or
  // synth sub-bass never fail LessonScore validation.
  std::size_t folded_notes = 0U;
  for (auto& n : all_notes) {
    n.pitch = fold_into_piano_range(n.pitch, folded_notes);
  }
  if (folded_notes > 0U) {
    warnings.push_back(std::format(
        "Folded {} out-of-range note(s) into 88-key piano range (A0–C8).", folded_notes));
  }

  // Sort meta events chronologically.
  std::ranges::stable_sort(
      tempo_events, [](const RawTempoEvent& a, const RawTempoEvent& b) { return a.tick < b.tick; });
  std::ranges::stable_sort(
      meter_events, [](const RawMeterEvent& a, const RawMeterEvent& b) { return a.tick < b.tick; });
  std::ranges::stable_sort(
      key_events, [](const RawKeyEvent& a, const RawKeyEvent& b) { return a.tick < b.tick; });
  std::ranges::stable_sort(
      pedal_events, [](const RawPedalEvent& a, const RawPedalEvent& b) { return a.tick < b.tick; });

  const double safe_default_bpm =
      std::isfinite(options.default_bpm) ? std::clamp(options.default_bpm, 30.0, 240.0) : 84.0;

  KeySignature primary_key = estimate_key_from_notes(all_notes);
  if (!key_events.empty()) {
    primary_key = key_events.front().key;
    for (const auto& ke : key_events) {
      if (ke.tick == 0) {
        primary_key = ke.key;
      } else {
        break;
      }
    }
  }

  TimeSignature primary_meter{4, 4};
  if (!meter_events.empty()) {
    primary_meter = meter_events.front().meter;
    for (const auto& me : meter_events) {
      if (me.tick == 0) {
        primary_meter = me.meter;
      } else {
        break;
      }
    }
  }

  double primary_bpm = safe_default_bpm;
  if (!tempo_events.empty()) {
    primary_bpm = tempo_events.front().bpm;
    for (const auto& te : tempo_events) {
      if (te.tick == 0) {
        primary_bpm = te.bpm;
      } else {
        break;
      }
    }
  }

  // Separate hands (2-track Format 1 preservation or Dual-Threshold Hysteresis + Voice Leading).
  assign_hands(all_notes, options, format);

  std::int64_t max_end_tick = 0;
  for (const auto& n : all_notes) {
    max_end_tick = std::max(max_end_tick, n.end_tick);
  }

  // Build measure windows respecting time-signature changes up to max_measures.
  std::vector<MeasureWindow> windows;
  std::int64_t cur_tick = 0;
  TimeSignature active_meter = primary_meter;
  std::size_t meter_idx = 0U;
  while (cur_tick < max_end_tick && windows.size() < options.max_measures) {
    while (meter_idx < meter_events.size() && meter_events[meter_idx].tick <= cur_tick) {
      active_meter = meter_events[meter_idx].meter;
      ++meter_idx;
    }
    const int mticks = std::max(kTicksPerQuarter / 2, active_meter.measure_ticks());
    windows.push_back(
        MeasureWindow{.start_tick = cur_tick, .ticks = mticks, .meter = active_meter});
    cur_tick += mticks;
  }
  if (cur_tick < max_end_tick) {
    warnings.push_back(std::format("Trimmed MIDI at {} measures (maximum supported length).",
                                   options.max_measures));
  }
  if (windows.empty()) {
    windows.push_back(MeasureWindow{
        .start_tick = 0, .ticks = primary_meter.measure_ticks(), .meter = primary_meter});
  }

  std::vector<RawMidiNote> treble_notes;
  std::vector<RawMidiNote> bass_notes;
  for (const auto& n : all_notes) {
    if (n.is_treble) {
      treble_notes.push_back(n);
    } else {
      bass_notes.push_back(n);
    }
  }

  LessonScore score{};
  score.meta.tier = 0U;
  score.meta.order_in_tier = 1U;
  const std::string safe_fallback = sanitize_utf8_text(std::span<const std::uint8_t>(
      reinterpret_cast<const std::uint8_t*>(options.fallback_title.data()),
      options.fallback_title.size()));
  score.meta.title = !detected_title.empty()
                         ? detected_title
                         : (!safe_fallback.empty() ? safe_fallback : "Imported MIDI");
  score.meta.composer_source = "Imported MIDI";
  score.meta.key = primary_key;
  score.meta.time_signature = primary_meter;
  score.meta.target_bpm = std::clamp(std::round(primary_bpm), 30.0, 240.0);
  score.meta.is_imported = true;

  auto collect_zero_pitches = [&](const std::vector<RawMidiNote>& staff,
                                  const MeasureWindow& w) -> std::set<MidiPitch> {
    std::set<MidiPitch> out_set;
    const std::int64_t w_end = w.start_tick + w.ticks;
    for (const auto& n : staff) {
      if (n.start_tick >= w.start_tick && n.start_tick < w_end) {
        bool trip = false;
        const int qs =
            static_cast<int>(snap_tick(n.start_tick - w.start_tick, options.quantize_grid, trip));
        if (qs == 0) {
          out_set.insert(n.pitch);
        }
      }
    }
    return out_set;
  };

  score.measures.reserve(windows.size());
  TimeSignature prev_meter = primary_meter;
  std::vector<RawMidiNote> treble_carried;
  std::vector<RawMidiNote> bass_carried;
  for (std::size_t mi = 0U; mi < windows.size(); ++mi) {
    const auto& win = windows[mi];
    const MeasureWindow* next_win = (mi + 1U < windows.size()) ? &windows[mi + 1U] : nullptr;
    LessonMeasure meas{};
    meas.bar_number = static_cast<std::uint32_t>(mi + 1U);
    if (mi > 0U && win.meter != prev_meter) {
      meas.meter_change = win.meter;
    }
    prev_meter = win.meter;

    // Attach any tempo changes falling inside this measure.
    for (const auto& te : tempo_events) {
      if (te.tick >= win.start_tick && te.tick < win.start_tick + win.ticks) {
        if (mi == 0U && te.tick == win.start_tick) {
          continue;
        }
        meas.tempo_changes.push_back(TempoEvent{
            .start_tick = static_cast<int>(te.tick - win.start_tick),
            .bpm = std::clamp(std::round(te.bpm), 30.0, 240.0),
        });
      }
    }

    const std::set<MidiPitch> next_treble_zero = (next_win != nullptr)
                                                     ? collect_zero_pitches(treble_notes, *next_win)
                                                     : std::set<MidiPitch>{};
    const std::set<MidiPitch> next_bass_zero =
        (next_win != nullptr) ? collect_zero_pitches(bass_notes, *next_win) : std::set<MidiPitch>{};

    std::vector<RawMidiNote> next_treble_carried;
    std::vector<RawMidiNote> next_bass_carried;
    build_staff_events_for_measure(treble_notes, treble_carried, win, next_win, next_treble_zero,
                                   primary_key, options.quantize_grid, meas.treble_events,
                                   next_treble_carried);
    build_staff_events_for_measure(bass_notes, bass_carried, win, next_win, next_bass_zero,
                                   primary_key, options.quantize_grid, meas.bass_events,
                                   next_bass_carried);
    treble_carried = std::move(next_treble_carried);
    bass_carried = std::move(next_bass_carried);
    score.measures.push_back(std::move(meas));
  }

  // Convert CC 64 damper pedal spans into PedalSpan annotations, skipping spans outside the
  // imported score window and clamping end ticks safely.
  const std::int64_t total_score_ticks = windows.back().start_tick + windows.back().ticks;
  auto locate_bar_tick = [&](std::int64_t tick) -> std::pair<std::size_t, int> {
    for (std::size_t mi = 0U; mi < windows.size(); ++mi) {
      if (tick < windows[mi].start_tick + windows[mi].ticks) {
        return {mi, static_cast<int>(std::max<std::int64_t>(0, tick - windows[mi].start_tick))};
      }
    }
    const std::size_t last = windows.size() - 1U;
    return {last, windows[last].ticks};
  };

  auto emit_pedal_span = [&](std::int64_t start_t, std::int64_t end_t) {
    if (start_t >= total_score_ticks) {
      return;
    }
    const std::int64_t clamped_end = std::min(end_t, total_score_ticks);
    if (clamped_end <= start_t + 60) {
      return;
    }
    const auto [sb, st] = locate_bar_tick(start_t);
    const auto [eb, et] = locate_bar_tick(clamped_end);
    if (sb < eb || (sb == eb && st < et)) {
      score.pedals.push_back(PedalSpan{
          .start_bar = sb,
          .start_tick = st,
          .end_bar = eb,
          .end_tick = et,
      });
    }
  };

  std::optional<std::int64_t> ped_start;
  for (const auto& pe : pedal_events) {
    if (pe.down && !ped_start.has_value()) {
      ped_start = pe.tick;
    } else if (!pe.down && ped_start.has_value()) {
      emit_pedal_span(*ped_start, pe.tick);
      ped_start.reset();
    }
  }
  if (ped_start.has_value()) {
    emit_pedal_span(*ped_start, std::min(max_end_tick, total_score_ticks));
  }

  score.phrases = auto_partition_phrases(score.measures.size());

  if (options.auto_analyze_harmony) {
    const auto analyzed = analyze_score_harmony(score);
    for (std::size_t mi = 0U; mi < score.measures.size() && mi < analyzed.size(); ++mi) {
      score.measures[mi].harmony = analyzed[mi];
    }
  }

  const std::string fp =
      std::format("mid:{}:{}:{}", bytes.size(), all_notes.size(), score.measures.size());
  score.meta.id = generate_imported_lesson_id(score.meta.title, score.measures.size(), fp);

  if (const auto valid = validate_lesson_score(score); !valid.has_value()) {
    return std::unexpected(
        std::format("Imported MIDI failed validation: {}", valid.error().front()));
  }

  return MusicXmlImportResult{.score = std::move(score), .warnings = std::move(warnings)};
}

std::expected<MusicXmlImportResult, std::string> import_midi_file(const std::filesystem::path& path,
                                                                  MidiImportOptions options) {
  std::ifstream in(path, std::ios::binary | std::ios::ate);
  if (!in.is_open()) {
    return std::unexpected(std::format("Unable to open MIDI file '{}'", path.string()));
  }
  const auto sz = in.tellg();
  if (sz <= 0) {
    return std::unexpected("MIDI file is empty");
  }
  if (static_cast<std::size_t>(sz) > kMaxMidiFileBytes) {
    return std::unexpected("MIDI file exceeds 8 MiB limit");
  }
  in.seekg(0, std::ios::beg);
  std::vector<std::uint8_t> buf(static_cast<std::size_t>(sz));
  if (!in.read(reinterpret_cast<char*>(buf.data()), static_cast<std::streamsize>(sz))) {
    return std::unexpected(std::format("Failed reading MIDI file '{}'", path.string()));
  }
  if (options.fallback_title == "Imported MIDI" && path.has_stem()) {
    options.fallback_title = path.stem().string();
  }
  auto res = import_midi_bytes(buf, std::move(options));
  if (res.has_value()) {
    res->score.meta.source_filename = path.filename().string();
  }
  return res;
}

} // namespace selfano::core
