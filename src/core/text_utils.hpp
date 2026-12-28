#pragma once

#include <cctype>
#include <cstddef>
#include <string>
#include <string_view>

namespace selfano::core {

[[nodiscard]] inline bool ascii_iequals(std::string_view a, std::string_view b) noexcept {
  if (a.size() != b.size()) {
    return false;
  }
  for (std::size_t i = 0; i < a.size(); ++i) {
    if (std::tolower(static_cast<unsigned char>(a[i])) !=
        std::tolower(static_cast<unsigned char>(b[i]))) {
      return false;
    }
  }
  return true;
}

[[nodiscard]] inline bool ascii_iends_with(std::string_view text,
                                           std::string_view suffix) noexcept {
  if (text.size() < suffix.size()) {
    return false;
  }
  return ascii_iequals(text.substr(text.size() - suffix.size()), suffix);
}

[[nodiscard]] inline std::string trim_copy(std::string_view sv) {
  while (!sv.empty() && std::isspace(static_cast<unsigned char>(sv.front())) != 0) {
    sv.remove_prefix(1);
  }
  while (!sv.empty() && std::isspace(static_cast<unsigned char>(sv.back())) != 0) {
    sv.remove_suffix(1);
  }
  return std::string(sv);
}

} // namespace selfano::core
