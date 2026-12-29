#include "core/technique_checkpoints.hpp"

#include "ui/animated_webp.hpp"

#include <array>
#include <catch2/catch_test_macros.hpp>
#include <cstdint>
#include <format>
#include <string>

TEST_CASE("AnimatedWebP rejects empty and corrupt byte buffers", "[ui][webp]") {
  const std::array<std::uint8_t, 0> empty{};
  const auto empty_res = selfano::ui::probe_webp_animation_bytes(empty);
  REQUIRE_FALSE(empty_res.has_value());

  const std::array<std::uint8_t, 12> junk{0x01, 0x02, 0x03, 0x04, 0x05, 0x06,
                                          0x07, 0x08, 0x09, 0x0A, 0x0B, 0x0C};
  const auto junk_res = selfano::ui::probe_webp_animation_bytes(junk);
  REQUIRE_FALSE(junk_res.has_value());

  const auto missing_res = selfano::ui::probe_webp_animation_file("/nonexistent/technique.webp");
  REQUIRE_FALSE(missing_res.has_value());
}

TEST_CASE("All technique checkpoints ship valid transparent 3D Animated WebP clips", "[ui][webp]") {
  const auto& checkpoints = selfano::core::all_technique_checkpoints();
  REQUIRE(checkpoints.size() == 5U);

  for (const auto& cp : checkpoints) {
    const std::string filename = std::format("{}.webp", cp.id_str);
    const std::string resolved = selfano::ui::resolve_animation_asset(filename);
    INFO("Checking technique animation: " << filename);
    REQUIRE_FALSE(resolved.empty());

    const auto probe = selfano::ui::probe_webp_animation_file(resolved);
    REQUIRE(probe.has_value());
    CHECK(probe->width == 640);
    CHECK(probe->height == 300);
    CHECK(probe->frame_count >= 40);
    CHECK(probe->total_duration_ms >= 1200);
    CHECK(probe->has_alpha);
  }
}
