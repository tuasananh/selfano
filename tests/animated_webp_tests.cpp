#include "core/lesson_library.hpp"
#include "core/lesson_score.hpp"
#include "core/technique_checkpoints.hpp"

#include "ui/animated_webp.hpp"

#include <array>
#include <catch2/catch_test_macros.hpp>
#include <cstdint>
#include <filesystem>
#include <format>
#include <string>
#include <string_view>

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

TEST_CASE("All technique checkpoints and Foundations lessons ship valid transparent 3D WebPs",
          "[ui][webp]") {
  const auto& checkpoints = selfano::core::all_technique_checkpoints();
  REQUIRE(checkpoints.size() == 5U);

  auto verify_clip = [](std::string_view anim_id) {
    const std::string filename = std::format("{}.webp", anim_id);
    const std::string resolved = selfano::ui::resolve_animation_asset(filename);
    INFO("Checking 3D animation asset: " << filename);
    REQUIRE_FALSE(resolved.empty());

    const auto probe = selfano::ui::probe_webp_animation_file(resolved);
    REQUIRE(probe.has_value());
    CHECK(probe->width == 640);
    CHECK(probe->height == 300);
    CHECK(probe->frame_count >= 40);
    CHECK(probe->total_duration_ms >= 1200);
    CHECK(probe->has_alpha);
  };

  for (const auto& cp : checkpoints) {
    verify_clip(cp.id_str);
  }
  verify_clip("found_hand_arch");
  verify_clip("found_legato_touch");
  verify_clip("found_syncopated_pedal");
}

TEST_CASE("Every curriculum lesson maps to a shipped 3D technique animation", "[ui][webp][core]") {
  const std::filesystem::path lessons_dir =
      std::filesystem::path(SELFANO_SOURCE_ASSETS_DIR) / "lessons";
  selfano::core::LessonLibrary library;
  const auto load_res = library.load_built_in_from_directory(lessons_dir);
  REQUIRE(load_res.has_value());
  REQUIRE_FALSE(library.lessons().empty());

  for (const auto& score : library.lessons()) {
    const std::string anim_id = selfano::core::recommended_technique_animation_for_score(score);
    INFO("Lesson " << score.meta.id << " -> " << anim_id);
    REQUIRE_FALSE(anim_id.empty());
    const std::string resolved =
        selfano::ui::resolve_animation_asset(std::format("{}.webp", anim_id));
    REQUIRE_FALSE(resolved.empty());
  }
}
