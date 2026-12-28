#pragma once

#include "midi/midi_event.hpp"

#include <cstddef>
#include <cstdint>
#include <expected>
#include <memory>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace selfano::midi {

struct MidiPortInfo {
  std::string display_name;
  std::string port_name;
  bool is_hardware{false};
};

// Returns true for OS-provided virtual/loopback ports (e.g. ALSA Midi Through, macOS IAC Driver)
// that should not be auto-selected as a user's physical MIDI keyboard.
[[nodiscard]] bool is_loopback_or_virtual_port_name(std::string_view name) noexcept;

// Picks the best physical hardware MIDI input port to auto-connect on startup or hotplug.
// Prefers ports explicitly tagged as hardware, falls back to non-loopback ports (for backends
// such as WebMIDI or WinMM that do not expose transport flags), and ignores loopback ports.
[[nodiscard]] std::optional<std::size_t>
select_auto_connect_input_port(std::span<const MidiPortInfo> ports) noexcept;

// Bidirectional real-time MIDI engine wrapping libremidi behind a PIMPL.
// Input callbacks are strictly lock-free and allocation-free via an internal SPSC ring buffer.
class MidiEngine {
public:
  MidiEngine();
  ~MidiEngine();

  MidiEngine(const MidiEngine&) = delete;
  MidiEngine& operator=(const MidiEngine&) = delete;
  MidiEngine(MidiEngine&&) = delete;
  MidiEngine& operator=(MidiEngine&&) = delete;

  void refresh_ports();
  // Returns true if hotplug notifications triggered a port list refresh.
  [[nodiscard]] bool poll_hotplug();

  [[nodiscard]] std::vector<MidiPortInfo> input_ports() const;
  [[nodiscard]] std::vector<MidiPortInfo> output_ports() const;

  [[nodiscard]] std::expected<void, std::string> open_input_port(std::size_t index);
  [[nodiscard]] std::expected<void, std::string> open_output_port(std::size_t index);
  void close_input_port();
  void close_output_port();

  [[nodiscard]] bool is_input_open() const noexcept;
  [[nodiscard]] bool is_output_open() const noexcept;
  [[nodiscard]] std::optional<std::size_t> active_input_index() const noexcept;
  [[nodiscard]] std::optional<std::size_t> active_output_index() const noexcept;
  [[nodiscard]] std::string active_input_name() const;
  [[nodiscard]] std::string active_output_name() const;
  [[nodiscard]] std::string last_error() const;

  // Drains all pending RT-queued MIDI events onto the main thread.
  void drain_input_events(std::vector<MidiNoteEvent>& out);

  [[nodiscard]] bool send_note_on(std::uint8_t note, std::uint8_t velocity,
                                  std::uint8_t channel = 0);
  [[nodiscard]] bool send_note_off(std::uint8_t note, std::uint8_t channel = 0);
  [[nodiscard]] bool send_control_change(std::uint8_t controller, std::uint8_t value,
                                         std::uint8_t channel = 0);
  void send_all_notes_off();

  [[nodiscard]] static double now_ms() noexcept;

private:
  struct Impl;
  std::unique_ptr<Impl> impl_;
};

} // namespace selfano::midi
