#include "midi/midi_engine.hpp"

#include <array>
#include <cctype>
#include <chrono>
#include <cstddef>
#include <optional>
#include <ratio>
#include <span>
#include <string>
#include <string_view>

namespace selfano::midi {

namespace {

const auto kEpochStart = std::chrono::steady_clock::now();

[[nodiscard]] std::string to_lower_ascii(std::string_view text) {
  std::string out;
  out.reserve(text.size());
  for (const char ch : text) {
    out.push_back(static_cast<char>(std::tolower(static_cast<unsigned char>(ch))));
  }
  return out;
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
  const std::string lower = to_lower_ascii(name);
  for (const std::string_view token : kIgnoredTokens) {
    if (lower.find(token) != std::string::npos) {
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
