#include "core/file_io.hpp"

#include <expected>
#include <filesystem>
#include <format>
#include <fstream>
#include <ios>
#include <string>
#include <string_view>
#include <system_error>

namespace selfano::core {

std::expected<void, std::string> write_file_atomic(const std::filesystem::path& path,
                                                   std::string_view payload, bool append_newline) {
  std::error_code ec;
  if (path.has_parent_path()) {
    std::filesystem::create_directories(path.parent_path(), ec);
    if (ec) {
      return std::unexpected(std::format("Failed to create directory '{}': {}",
                                         path.parent_path().string(), ec.message()));
    }
  }

  const std::filesystem::path tmp_path(path.string() + ".tmp");
  {
    std::ofstream ofs(tmp_path, std::ios::out | std::ios::binary | std::ios::trunc);
    if (!ofs.is_open()) {
      return std::unexpected(
          std::format("Failed to open temp file '{}' for write", tmp_path.string()));
    }
    ofs.write(payload.data(), static_cast<std::streamsize>(payload.size()));
    if (append_newline) {
      ofs.put('\n');
    }
    ofs.flush();
    if (!ofs.good()) {
      return std::unexpected(std::format("Failed while writing temp file '{}'", tmp_path.string()));
    }
  }

  std::filesystem::rename(tmp_path, path, ec);
  if (ec) {
    std::error_code rm_ec;
    std::filesystem::remove(tmp_path, rm_ec);
    return std::unexpected(std::format("Failed atomic rename '{}' -> '{}': {}", tmp_path.string(),
                                       path.string(), ec.message()));
  }
  return {};
}

} // namespace selfano::core
