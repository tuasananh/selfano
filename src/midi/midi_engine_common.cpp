#include "midi/midi_engine.hpp"

#include <array>
#include <cctype>
#include <chrono>
#include <cstddef>
#include <optional>
#include <ratio>
#include <span>
#include <string_view>

namespace selfano::midi {

namespace {

const auto kEpochStart = std::chrono::steady_clock::now();

[[nodiscard]] bool ascii_contains_icase(std::string_view haystack,
                                        std::string_view needle) noexcept {
  if (needle.empty() || haystack.size() < needle.size()) {
    return false;
  }
  const std::size_t limit = haystack.size() - needle.size();
  for (std::size_t i = 0; i <= limit; ++i) {
    bool match = true;
    for (std::size_t j = 0; j < needle.size(); ++j) {
      if (std::tolower(static_cast<unsigned char>(haystack[i + j])) !=
          std::tolower(static_cast<unsigned char>(needle[j]))) {
        match = false;
        break;
      }
    }
    if (match) {
      return true;
    }
  }
  return false;
}

[[nodiscard]] bool is_port_virtual_or_loopback(const MidiPortInfo& port) noexcept {
  return is_loopback_or_virtual_port_name(port.display_name) ||
         is_loopback_or_virtual_port_name(port.port_name);
}

} // namespace

bool is_loopback_or_virtual_port_name(std::string_view name) noexcept {
  if (name.empty()) {
    return true;
  }
  static constexpr std::array<std::string_view, 7> kIgnoredTokens{
      "midi through", "iac driver", "microsoft gs wavetable", "loopmidi",
      "loopbe",       "selfano",    "through port",
  };
  for (const std::string_view token : kIgnoredTokens) {
    if (ascii_contains_icase(name, token)) {
      return true;
    }
  }
  return false;
}

std::optional<std::size_t>
select_auto_connect_input_port(std::span<const MidiPortInfo> ports) noexcept {
  for (std::size_t i = 0; i < ports.size(); ++i) {
    if (ports[i].is_hardware && !is_port_virtual_or_loopback(ports[i])) {
      return i;
    }
  }
  for (std::size_t i = 0; i < ports.size(); ++i) {
    if (!is_port_virtual_or_loopback(ports[i])) {
      return i;
    }
  }
  return std::nullopt;
}

double MidiEngine::now_ms() noexcept {
  const auto elapsed = std::chrono::steady_clock::now() - kEpochStart;
  return std::chrono::duration<double, std::milli>(elapsed).count();
}

} // namespace selfano::midi
