#pragma once

#include "core/lesson_score.hpp"
#include "core/musicxml_importer.hpp"
#include "core/pitch.hpp"

#include <cstddef>
#include <cstdint>
#include <expected>
#include <filesystem>
#include <span>
#include <string>

namespace selfano::core {

inline constexpr std::size_t kMaxMidiFileBytes = std::size_t{8} * 1024U * 1024U;

enum class MidiQuantizeGrid : std::uint8_t {
  Eighth = 0,
  Sixteenth = 1,
  SixteenthAndTriplets = 2,
};

struct MidiImportOptions {
  std::string fallback_title{"Imported MIDI"};
  double default_bpm{84.0};
  std::size_t max_measures{kDefaultMaxImportMeasures};
  MidiPitch split_point{60}; // C4 default; UI supports G3 (55) .. G4 (67)
  MidiQuantizeGrid quantize_grid{MidiQuantizeGrid::SixteenthAndTriplets};
  bool auto_analyze_harmony{true};
  bool preserve_two_track_split{true};
};

[[nodiscard]] bool is_midi_file_bytes(std::span<const std::uint8_t> bytes) noexcept;

[[nodiscard]] std::expected<MusicXmlImportResult, std::string>
import_midi_bytes(std::span<const std::uint8_t> bytes, MidiImportOptions options = {});

[[nodiscard]] std::expected<MusicXmlImportResult, std::string>
import_midi_file(const std::filesystem::path& path, MidiImportOptions options = {});

} // namespace selfano::core
