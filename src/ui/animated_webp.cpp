#include "ui/animated_webp.hpp"

#include "ui/design_system.hpp"
#include "ui/icons.hpp"

#include "imgui.h"

#include <SDL3/SDL_filesystem.h>
#include <SDL3/SDL_pixels.h>
#include <SDL3/SDL_render.h>
#include <SDL3/SDL_surface.h>
#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <expected>
#include <filesystem>
#include <format>
#include <fstream>
#include <ios>
#include <memory>
#include <span>
#include <string>
#include <string_view>
#include <system_error>
#include <unordered_map>
#include <utility>
#include <vector>
#include <webp/decode.h>
#include <webp/demux.h>

namespace selfano::ui {

namespace {

struct WebpDecoderDeleter {
  void operator()(WebPAnimDecoder* dec) const noexcept {
    if (dec != nullptr) {
      WebPAnimDecoderDelete(dec);
    }
  }
};

struct SdlTextureDeleter {
  void operator()(SDL_Texture* tex) const noexcept {
    if (tex != nullptr) {
      SDL_DestroyTexture(tex);
    }
  }
};

using UniqueWebpDecoder = std::unique_ptr<WebPAnimDecoder, WebpDecoderDeleter>;
using UniqueSdlTexture = std::unique_ptr<SDL_Texture, SdlTextureDeleter>;

[[nodiscard]] std::expected<std::vector<std::uint8_t>, std::string>
read_binary_file(std::string_view path) {
  std::ifstream file(std::filesystem::path(path), std::ios::binary | std::ios::ate);
  if (!file.is_open()) {
    return std::unexpected(std::format("Unable to open WebP file: {}", path));
  }
  const std::streamoff pos = file.tellg();
  constexpr std::streamoff kMaxWebpBytes = 32LL * 1024LL * 1024LL;
  if (pos <= 0 || pos > kMaxWebpBytes) {
    return std::unexpected(std::format("WebP file has invalid size: {}", path));
  }
  const auto byte_count = static_cast<std::size_t>(pos);
  std::vector<std::uint8_t> bytes(byte_count);
  file.seekg(0, std::ios::beg);
  if (!file.read(reinterpret_cast<char*>(bytes.data()), static_cast<std::streamsize>(byte_count))) {
    return std::unexpected(std::format("Failed reading WebP file: {}", path));
  }
  return bytes;
}

[[nodiscard]] std::expected<UniqueWebpDecoder, std::string>
create_anim_decoder(std::span<const std::uint8_t> bytes, WebPAnimInfo& out_info) {
  if (bytes.empty()) {
    return std::unexpected("WebP buffer is empty");
  }
  WebPAnimDecoderOptions dec_options{};
  if (WebPAnimDecoderOptionsInit(&dec_options) == 0) {
    return std::unexpected("WebPAnimDecoderOptionsInit failed");
  }
  dec_options.color_mode = MODE_RGBA;
  dec_options.use_threads = 0;

  WebPData data{bytes.data(), bytes.size()};
  UniqueWebpDecoder dec(WebPAnimDecoderNew(&data, &dec_options));
  if (!dec) {
    return std::unexpected("WebPAnimDecoderNew failed (corrupt or unsupported WebP)");
  }
  if (WebPAnimDecoderGetInfo(dec.get(), &out_info) == 0) {
    return std::unexpected("WebPAnimDecoderGetInfo failed");
  }
  if (out_info.canvas_width == 0U || out_info.canvas_height == 0U || out_info.frame_count == 0U) {
    return std::unexpected("WebP animation has zero dimensions or zero frames");
  }
  return dec;
}

struct AnimCacheState {
  SDL_Renderer* renderer{nullptr};
  std::unordered_map<std::string, std::unique_ptr<AnimatedWebPPlayer>> players;
  std::unordered_map<std::string, bool> failed_ids;
};

AnimCacheState& anim_cache() {
  static AnimCacheState state{};
  return state;
}

} // namespace

std::expected<WebPAnimationProbe, std::string>
probe_webp_animation_bytes(std::span<const std::uint8_t> bytes) {
  WebPAnimInfo info{};
  auto dec_res = create_anim_decoder(bytes, info);
  if (!dec_res) {
    return std::unexpected(dec_res.error());
  }
  auto& dec = *dec_res;

  WebPBitstreamFeatures feats{};
  const bool has_alpha = (WebPGetFeatures(bytes.data(), bytes.size(), &feats) == VP8_STATUS_OK) &&
                         (feats.has_alpha != 0);

  int decoded_frames = 0;
  int last_timestamp_ms = 0;
  bool observed_transparent_pixel = false;
  const std::size_t pixel_count =
      static_cast<std::size_t>(info.canvas_width) * static_cast<std::size_t>(info.canvas_height);

  while (WebPAnimDecoderHasMoreFrames(dec.get()) != 0) {
    std::uint8_t* rgba = nullptr;
    int ts_ms = 0;
    if (WebPAnimDecoderGetNext(dec.get(), &rgba, &ts_ms) == 0 || rgba == nullptr) {
      return std::unexpected(std::format("Failed decoding WebP frame {}", decoded_frames));
    }
    if (decoded_frames == 0) {
      for (std::size_t i = 0; i < pixel_count; ++i) {
        if (rgba[i * 4U + 3U] < 250U) {
          observed_transparent_pixel = true;
          break;
        }
      }
    }
    last_timestamp_ms = std::max(last_timestamp_ms, ts_ms);
    ++decoded_frames;
  }

  return WebPAnimationProbe{
      .width = static_cast<int>(info.canvas_width),
      .height = static_cast<int>(info.canvas_height),
      .frame_count = decoded_frames,
      .total_duration_ms = last_timestamp_ms,
      .has_alpha = has_alpha || observed_transparent_pixel,
  };
}

std::expected<WebPAnimationProbe, std::string> probe_webp_animation_file(std::string_view path) {
  auto bytes = read_binary_file(path);
  if (!bytes) {
    return std::unexpected(bytes.error());
  }
  return probe_webp_animation_bytes(*bytes);
}

std::string resolve_animation_asset(std::string_view filename) {
  std::vector<std::filesystem::path> candidates;
  if (const char* base_path = SDL_GetBasePath(); base_path != nullptr) {
    candidates.emplace_back(std::filesystem::path(base_path) / "assets" / "animations" / filename);
  }
  candidates.emplace_back(std::filesystem::path("assets") / "animations" / filename);
  candidates.emplace_back(std::filesystem::path("/assets") / "animations" / filename);
#ifdef SELFANO_SOURCE_ASSETS_DIR
  candidates.emplace_back(std::filesystem::path(SELFANO_SOURCE_ASSETS_DIR) / "animations" /
                          filename);
#endif

  std::error_code ec;
  for (const auto& candidate : candidates) {
    if (std::filesystem::exists(candidate, ec) && !ec) {
      return candidate.string();
    }
  }
  return {};
}

void init_animation_renderer(SDL_Renderer* renderer) noexcept {
  auto& cache = anim_cache();
  if (cache.renderer != renderer) {
    cache.players.clear();
    cache.failed_ids.clear();
    cache.renderer = renderer;
  }
}

void shutdown_animation_renderer() noexcept {
  auto& cache = anim_cache();
  cache.players.clear();
  cache.failed_ids.clear();
  cache.renderer = nullptr;
}

struct AnimatedWebPPlayer::Impl {
  std::vector<std::uint8_t> encoded_bytes;
  UniqueWebpDecoder decoder;
  UniqueSdlTexture texture;
  int width{0};
  int height{0};
  int frame_count{0};
  int total_duration_ms{0};
  int current_end_ts_ms{0};
  double elapsed_ms{0.0};
  float speed{1.0f};
  bool paused{false};

  bool decode_and_upload_next() {
    if (!decoder || !texture) {
      return false;
    }
    if (WebPAnimDecoderHasMoreFrames(decoder.get()) == 0) {
      WebPAnimDecoderReset(decoder.get());
      current_end_ts_ms = 0;
    }
    std::uint8_t* rgba = nullptr;
    int next_ts_ms = 0;
    if (WebPAnimDecoderGetNext(decoder.get(), &rgba, &next_ts_ms) == 0 || rgba == nullptr) {
      return false;
    }
    current_end_ts_ms = std::max(next_ts_ms, current_end_ts_ms + 16);
    total_duration_ms = std::max(total_duration_ms, current_end_ts_ms);
    return SDL_UpdateTexture(texture.get(), nullptr, rgba, width * 4);
  }
};

AnimatedWebPPlayer::AnimatedWebPPlayer() : impl_(std::make_unique<Impl>()) {
}
AnimatedWebPPlayer::~AnimatedWebPPlayer() = default;
AnimatedWebPPlayer::AnimatedWebPPlayer(AnimatedWebPPlayer&&) noexcept = default;
AnimatedWebPPlayer& AnimatedWebPPlayer::operator=(AnimatedWebPPlayer&&) noexcept = default;

std::expected<void, std::string> AnimatedWebPPlayer::load_file(SDL_Renderer* renderer,
                                                               std::string_view path) {
  reset();
  if (renderer == nullptr) {
    return std::unexpected("SDL_Renderer is null");
  }
  auto bytes_res = read_binary_file(path);
  if (!bytes_res) {
    return std::unexpected(bytes_res.error());
  }

  WebPAnimInfo info{};
  auto dec_res = create_anim_decoder(*bytes_res, info);
  if (!dec_res) {
    return std::unexpected(dec_res.error());
  }

  const int w = static_cast<int>(info.canvas_width);
  const int h = static_cast<int>(info.canvas_height);
  UniqueSdlTexture tex(
      SDL_CreateTexture(renderer, SDL_PIXELFORMAT_RGBA32, SDL_TEXTUREACCESS_STREAMING, w, h));
  if (!tex) {
    return std::unexpected(std::format("SDL_CreateTexture failed: {}", SDL_GetError()));
  }
  (void)SDL_SetTextureBlendMode(tex.get(), SDL_BLENDMODE_BLEND);
  (void)SDL_SetTextureScaleMode(tex.get(), SDL_SCALEMODE_LINEAR);

  impl_->encoded_bytes = std::move(*bytes_res);
  // Rebind decoder to the moved buffer owned by impl_->encoded_bytes so WebPData stays valid!
  WebPAnimInfo owned_info{};
  auto owned_dec = create_anim_decoder(impl_->encoded_bytes, owned_info);
  if (!owned_dec) {
    return std::unexpected(owned_dec.error());
  }
  impl_->decoder = std::move(*owned_dec);
  impl_->texture = std::move(tex);
  impl_->width = w;
  impl_->height = h;
  impl_->frame_count = static_cast<int>(owned_info.frame_count);
  impl_->total_duration_ms = std::max(100, impl_->frame_count * 40);
  impl_->current_end_ts_ms = 0;
  impl_->elapsed_ms = 0.0;

  if (!impl_->decode_and_upload_next()) {
    reset();
    return std::unexpected("Failed to decode first WebP animation frame");
  }
  return {};
}

void AnimatedWebPPlayer::reset() noexcept {
  if (!impl_) {
    return;
  }
  impl_->decoder.reset();
  impl_->texture.reset();
  impl_->encoded_bytes.clear();
  impl_->width = 0;
  impl_->height = 0;
  impl_->frame_count = 0;
  impl_->total_duration_ms = 0;
  impl_->current_end_ts_ms = 0;
  impl_->elapsed_ms = 0.0;
}

void AnimatedWebPPlayer::advance(float dt_sec) {
  if (!is_loaded() || impl_->paused || dt_sec <= 0.0f) {
    return;
  }
  // Clamp huge frame spikes (e.g. tab switch / debugger pause) so animation stays smooth.
  const double clamped_dt_ms = std::min(static_cast<double>(dt_sec), 0.10) * 1000.0;
  impl_->elapsed_ms += clamped_dt_ms * static_cast<double>(impl_->speed);

  int guard = 0;
  while (impl_->elapsed_ms >= static_cast<double>(impl_->current_end_ts_ms) && guard < 8) {
    ++guard;
    if (WebPAnimDecoderHasMoreFrames(impl_->decoder.get()) == 0) {
      if (impl_->current_end_ts_ms > 0) {
        impl_->total_duration_ms = impl_->current_end_ts_ms;
        impl_->elapsed_ms =
            std::fmod(impl_->elapsed_ms, static_cast<double>(impl_->current_end_ts_ms));
      } else {
        impl_->elapsed_ms = 0.0;
      }
      WebPAnimDecoderReset(impl_->decoder.get());
      impl_->current_end_ts_ms = 0;
    }
    if (!impl_->decode_and_upload_next()) {
      break;
    }
  }
}

void AnimatedWebPPlayer::set_paused(bool paused) noexcept {
  if (impl_) {
    impl_->paused = paused;
  }
}

void AnimatedWebPPlayer::toggle_paused() noexcept {
  if (impl_) {
    impl_->paused = !impl_->paused;
  }
}

bool AnimatedWebPPlayer::is_paused() const noexcept {
  return impl_ ? impl_->paused : false;
}

void AnimatedWebPPlayer::set_speed(float speed) noexcept {
  if (impl_) {
    impl_->speed = std::clamp(speed, 0.25f, 2.0f);
  }
}

float AnimatedWebPPlayer::speed() const noexcept {
  return impl_ ? impl_->speed : 1.0f;
}

bool AnimatedWebPPlayer::is_loaded() const noexcept {
  return impl_ && impl_->decoder && impl_->texture && impl_->width > 0 && impl_->height > 0;
}

int AnimatedWebPPlayer::width() const noexcept {
  return impl_ ? impl_->width : 0;
}

int AnimatedWebPPlayer::height() const noexcept {
  return impl_ ? impl_->height : 0;
}

float AnimatedWebPPlayer::progress_0_1() const noexcept {
  if (!is_loaded() || impl_->total_duration_ms <= 0) {
    return 0.0f;
  }
  return std::clamp(
      static_cast<float>(impl_->elapsed_ms / static_cast<double>(impl_->total_duration_ms)), 0.0f,
      1.0f);
}

ImTextureRef AnimatedWebPPlayer::texture_ref() const noexcept {
  if (!is_loaded()) {
    return {ImTextureID_Invalid};
  }
  return {static_cast<ImTextureID>(reinterpret_cast<std::uintptr_t>(impl_->texture.get()))};
}

bool draw_technique_webp_player(std::string_view technique_id, float avail_width,
                                float max_height_dp, std::string_view badge_label) {
  auto& cache = anim_cache();
  if (cache.renderer == nullptr || technique_id.empty()) {
    return false;
  }

  const std::string key(technique_id);
  if (cache.failed_ids.contains(key)) {
    return false;
  }

  auto it = cache.players.find(key);
  if (it == cache.players.end()) {
    const std::string path = resolve_animation_asset(std::format("{}.webp", technique_id));
    if (path.empty()) {
      cache.failed_ids[key] = true;
      return false;
    }
    auto player = std::make_unique<AnimatedWebPPlayer>();
    if (auto res = player->load_file(cache.renderer, path); !res) {
      cache.failed_ids[key] = true;
      return false;
    }
    it = cache.players.emplace(key, std::move(player)).first;
  }

  AnimatedWebPPlayer& player = *it->second;
  if (!player.is_loaded()) {
    return false;
  }

  player.advance(ImGui::GetIO().DeltaTime);

  const auto& c = colors();
  const float scale = ImGui::GetStyle().FontScaleDpi;
  const float panel_w = std::max(140.0f * scale, avail_width);
  const float aspect =
      static_cast<float>(player.width()) / static_cast<float>(std::max(1, player.height()));

  const float max_img_h = max_height_dp * scale;
  const float pad_x = 12.0f * scale;
  const float pad_top = 8.0f * scale;
  const float pad_bot = 10.0f * scale;
  float img_w = std::max(80.0f * scale, panel_w - pad_x * 2.0f);
  float img_h = img_w / aspect;
  if (img_h > max_img_h) {
    img_h = max_img_h;
    img_w = img_h * aspect;
  }
  const float panel_h = img_h + pad_top + pad_bot;
  const float rounding = 12.0f * scale;

  const ImVec2 p0 = ImGui::GetCursorScreenPos();
  const ImVec2 p1(p0.x + panel_w, p0.y + panel_h);
  ImDrawList* dl = ImGui::GetWindowDrawList();

  // Elevated Apple-HIG studio backdrop with subtle soft radial studio depth
  dl->AddRectFilled(p0, p1, to_u32(c.card_nested_bg), rounding);
  dl->AddRect(p0, p1, to_u32(c.hairline_strong), rounding, 0, 1.0f);

  const float img_x0 = std::round(p0.x + (panel_w - img_w) * 0.5f);
  const float img_y0 = std::round(p0.y + pad_top);
  dl->AddImage(player.texture_ref(), ImVec2(img_x0, img_y0),
               ImVec2(img_x0 + img_w, img_y0 + img_h));

  // Subtle 2.5px loop progress hairline inset at the bottom edge of the stage
  const float bar_pad = 14.0f * scale;
  const float bar_y = p1.y - 4.5f * scale;
  const float bar_w = std::max(20.0f * scale, panel_w - bar_pad * 2.0f);
  dl->AddLine(ImVec2(p0.x + bar_pad, bar_y), ImVec2(p0.x + bar_pad + bar_w, bar_y),
              with_alpha(c.text_tertiary, 0.22f), 2.2f * scale);
  dl->AddLine(ImVec2(p0.x + bar_pad, bar_y),
              ImVec2(p0.x + bar_pad + bar_w * player.progress_0_1(), bar_y),
              with_alpha(c.accent, 0.80f), 2.2f * scale);

  // Subtle floating Apple-HIG pill controls (Play/Pause + 0.5x Slow-Mo) in bottom-right corner
  ImFont* cap_f = font_for_style(TypeStyle::Caption);
  const float cap_px = draw_font_size(11.0f);
  const float btn_h = 24.0f * scale;
  const float gap = 6.0f * scale;
  const bool is_slow = player.speed() < 0.75f;
  const char* play_lbl = player.is_paused() ? "Play" : "Pause";
  const char* speed_lbl = is_slow ? "0.5x Slow" : "1x";

  const float play_tw =
      cap_f != nullptr ? cap_f->CalcTextSizeA(cap_px, 1000.0f, 0.0f, play_lbl).x : 34.0f * scale;
  const float speed_tw =
      cap_f != nullptr ? cap_f->CalcTextSizeA(cap_px, 1000.0f, 0.0f, speed_lbl).x : 44.0f * scale;
  const float play_w = play_tw + 28.0f * scale;
  const float speed_w = speed_tw + 18.0f * scale;

  const float ctrl_y = p1.y - btn_h - 11.0f * scale;
  const float speed_x = p1.x - 11.0f * scale - speed_w;
  const float play_x = speed_x - gap - play_w;

  auto draw_overlay_pill = [&](const char* id_suffix, float x, float y, float w, float h,
                               const char* label, IconId icon, bool active_tint) -> bool {
    ImGui::SetCursorScreenPos(ImVec2(x, y));
    const std::string btn_id = std::format("##webp_{}_{}", key, id_suffix);
    const bool clicked = ImGui::InvisibleButton(btn_id.c_str(), ImVec2(w, h));
    const bool hovered = ImGui::IsItemHovered();
    if (hovered) {
      ImGui::SetMouseCursor(ImGuiMouseCursor_Hand);
    }
    const ImVec2 b0(x, y);
    const ImVec2 b1(x + w, y + h);
    const ImU32 bg_col = active_tint ? with_alpha(c.accent, hovered ? 0.24f : 0.16f)
                                     : with_alpha(c.card_elevated_bg, hovered ? 0.96f : 0.86f);
    const ImU32 brd_col = active_tint ? with_alpha(c.accent, 0.70f) : to_u32(c.hairline_strong);
    const ImU32 fg_col = active_tint ? to_u32(c.accent_text) : to_u32(c.text_primary);
    dl->AddRectFilled(b0, b1, bg_col, h * 0.5f);
    dl->AddRect(b0, b1, brd_col, h * 0.5f, 0, 1.0f);

    float tx = x + 9.0f * scale;
    if (icon != IconId::None) {
      draw_icon(dl, icon, ImVec2(x + 13.0f * scale, y + h * 0.5f), 11.0f * scale, fg_col);
      tx = x + 22.0f * scale;
    } else {
      const float tw =
          cap_f != nullptr ? cap_f->CalcTextSizeA(cap_px, 1000.0f, 0.0f, label).x : 0.0f;
      tx = x + (w - tw) * 0.5f;
    }
    const float th =
        cap_f != nullptr ? cap_f->CalcTextSizeA(cap_px, 1000.0f, 0.0f, label).y : cap_px;
    if (cap_f != nullptr) {
      dl->AddText(cap_f, cap_px, ImVec2(std::round(tx), std::round(y + (h - th) * 0.5f)), fg_col,
                  label);
    } else {
      dl->AddText(ImVec2(std::round(tx), std::round(y + (h - th) * 0.5f)), fg_col, label);
    }
    return clicked;
  };

  if (draw_overlay_pill("play", play_x, ctrl_y, play_w, btn_h, play_lbl,
                        player.is_paused() ? IconId::Play : IconId::Pause, player.is_paused())) {
    player.toggle_paused();
  }
  if (draw_overlay_pill("speed", speed_x, ctrl_y, speed_w, btn_h, speed_lbl, IconId::None,
                        is_slow)) {
    player.set_speed(is_slow ? 1.0f : 0.5f);
  }

  // Subtle top-left frosted pill badge so caption stays legible even over dark 3D geometry
  {
    const std::string_view base_badge = badge_label.empty() ? "3D STUDIO LOOP" : badge_label;
    const std::string badge =
        is_slow ? std::format("{}  \xC2\xB7  0.5x", base_badge) : std::string(base_badge);
    const float badge_px = draw_font_size(9.5f);
    if (cap_f != nullptr) {
      const ImVec2 bsz = cap_f->CalcTextSizeA(badge_px, 1000.0f, 0.0f, badge.c_str());
      const ImVec2 bp0(p0.x + 9.0f * scale, p0.y + 7.0f * scale);
      const ImVec2 bp1(bp0.x + bsz.x + 14.0f * scale, bp0.y + bsz.y + 7.0f * scale);
      dl->AddRectFilled(bp0, bp1, with_alpha(c.card_elevated_bg, 0.84f), (bp1.y - bp0.y) * 0.5f);
      dl->AddRect(bp0, bp1, with_alpha(c.hairline_strong, 0.70f), (bp1.y - bp0.y) * 0.5f, 0, 1.0f);
      dl->AddText(cap_f, badge_px,
                  ImVec2(std::round(bp0.x + 7.0f * scale), std::round(bp0.y + 3.5f * scale)),
                  to_u32(c.text_secondary), badge.c_str());
    }
  }

  // Reserve full panel vertical layout space cleanly after floating overlay widgets
  ImGui::SetCursorScreenPos(p0);
  ImGui::Dummy(ImVec2(panel_w, panel_h));
  return true;
}

} // namespace selfano::ui
