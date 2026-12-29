#pragma once

#include "imgui.h"

#include <SDL3/SDL_render.h>
#include <cstdint>
#include <expected>
#include <memory>
#include <span>
#include <string>
#include <string_view>

namespace selfano::ui {

struct WebPAnimationProbe {
  int width{0};
  int height{0};
  int frame_count{0};
  int total_duration_ms{0};
  bool has_alpha{false};
};

// Pure decoder validation (no SDL_Renderer required) for Catch2 tests & asset verification.
[[nodiscard]] std::expected<WebPAnimationProbe, std::string>
probe_webp_animation_bytes(std::span<const std::uint8_t> bytes);

[[nodiscard]] std::expected<WebPAnimationProbe, std::string>
probe_webp_animation_file(std::string_view path);

// Resolves an animation asset filename (e.g. "tech_wrist_rotation.webp") across desktop
// runtime bundle, Emscripten VirtualFS (/assets/animations/), and source fallback dir.
[[nodiscard]] std::string resolve_animation_asset(std::string_view filename);

// Registers/unregisters the active SDL_Renderer used by animated UI clips.
// Must be called before destroying the SDL_Renderer on shutdown so all textures release cleanly.
void init_animation_renderer(SDL_Renderer* renderer) noexcept;
void shutdown_animation_renderer() noexcept;

// Streaming Animated WebP player backed by a single reusable SDL_Texture + WebPAnimDecoder.
class AnimatedWebPPlayer {
public:
  AnimatedWebPPlayer();
  ~AnimatedWebPPlayer();

  AnimatedWebPPlayer(const AnimatedWebPPlayer&) = delete;
  AnimatedWebPPlayer& operator=(const AnimatedWebPPlayer&) = delete;
  AnimatedWebPPlayer(AnimatedWebPPlayer&&) noexcept;
  AnimatedWebPPlayer& operator=(AnimatedWebPPlayer&&) noexcept;

  [[nodiscard]] std::expected<void, std::string> load_file(SDL_Renderer* renderer,
                                                           std::string_view path);
  void reset() noexcept;

  // Advances playback clock and uploads the next RGBA frame to the GPU texture when due.
  void advance(float dt_sec);

  void set_paused(bool paused) noexcept;
  void toggle_paused() noexcept;
  [[nodiscard]] bool is_paused() const noexcept;

  void set_speed(float speed) noexcept;
  [[nodiscard]] float speed() const noexcept;

  [[nodiscard]] bool is_loaded() const noexcept;
  [[nodiscard]] int width() const noexcept;
  [[nodiscard]] int height() const noexcept;
  [[nodiscard]] float progress_0_1() const noexcept;
  [[nodiscard]] ImTextureRef texture_ref() const noexcept;

private:
  struct Impl;
  std::unique_ptr<Impl> impl_;
};

// Draws a cached looping 3D WebP clip for an animation ID (e.g. "tech_wrist_rotation",
// "found_hand_arch", "found_legato_touch", "found_syncopated_pedal") inside an elevated
// Apple-HIG stage with Play/Pause, 0.5x Slow-Mo, and loop progress bar.
// Returns true if the animation was drawn, or false if unavailable (caller may fall back to 2D).
[[nodiscard]] bool draw_technique_webp_player(std::string_view technique_id, float avail_width,
                                              float max_height_dp = 228.0f,
                                              std::string_view badge_label = {});

} // namespace selfano::ui
