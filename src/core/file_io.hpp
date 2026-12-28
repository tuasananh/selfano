#pragma once

#include <expected>
#include <filesystem>
#include <string>
#include <string_view>

namespace selfano::core {

// Atomically writes `payload` to `path` via a sibling `.tmp` file and rename.
// Creates parent directories if needed and preserves any rename error without clobbering `ec`.
[[nodiscard]] std::expected<void, std::string> write_file_atomic(const std::filesystem::path& path,
                                                                 std::string_view payload,
                                                                 bool append_newline = false);

} // namespace selfano::core
