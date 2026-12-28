#include "core/autopilot.hpp"
#include "core/profile_store.hpp"

#include "ui/app_shell_chrome.hpp"
#include "ui/design_system.hpp"
#include "ui/font_loader.hpp"
#include "ui/icons.hpp"
#include "ui/session_closure_modal.hpp"
#include "ui/widgets.hpp"

#include "imgui.h"

#include <algorithm>
#include <array>
#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>
#include <cmath>
#include <memory>
#include <string_view>

namespace {

using namespace selfano;

struct UiTestFrame {
  const std::unique_ptr<ImGuiContext, decltype(&ImGui::DestroyContext)> context{
      ImGui::CreateContext(), ImGui::DestroyContext};
  ui::AppFonts fonts;
  bool in_frame{false};

  explicit UiTestFrame(ui::AppTheme theme = ui::AppTheme::Light, float zoom = 1.0f) {
    auto& io = ImGui::GetIO();
    io.IniFilename = nullptr;
    io.DisplaySize = {1280.0f, 800.0f};
    io.BackendFlags |= ImGuiBackendFlags_RendererHasTextures;
    auto loaded = ui::load_app_fonts(io);
    REQUIRE(loaded);
    fonts = *loaded;
    ui::init_design_system(fonts, theme, 1.0f, zoom);
  }

  void begin_frame() {
    if (in_frame) {
      ImGui::EndFrame();
    }
    ImGui::NewFrame();
    in_frame = true;
  }

  ~UiTestFrame() {
    if (in_frame) {
      ImGui::EndFrame();
    }
  }
};

[[nodiscard]] float relative_luminance(ImVec4 c) {
  auto lin = [](float v) {
    return (v <= 0.03928f) ? (v / 12.92f) : std::pow((v + 0.055f) / 1.055f, 2.4f);
  };
  return 0.2126f * lin(c.x) + 0.7152f * lin(c.y) + 0.0722f * lin(c.z);
}

[[nodiscard]] ImVec4 alpha_over(ImVec4 fg, ImVec4 bg) {
  const float a = fg.w;
  return {fg.x * a + bg.x * (1.0f - a), fg.y * a + bg.y * (1.0f - a), fg.z * a + bg.z * (1.0f - a),
          1.0f};
}

[[nodiscard]] float contrast_ratio(ImVec4 a, ImVec4 b) {
  const float l1 = relative_luminance(a);
  const float l2 = relative_luminance(b);
  return (std::max(l1, l2) + 0.05f) / (std::min(l1, l2) + 0.05f);
}

} // namespace

TEST_CASE("Widget measurement helpers match rendered item widths across key hints and zoom",
          "[ui][widgets]") {
  for (const float zoom : {1.0f, 1.25f}) {
    UiTestFrame frame(ui::AppTheme::Light, zoom);
    for (const bool hints : {false, true}) {
      ui::set_show_piano_key_hints(hints);
      frame.begin_frame();
      ImGui::SetNextWindowPos(ImVec2(0.0f, 0.0f));
      ImGui::SetNextWindowSize(ImVec2(900.0f, 600.0f));
      REQUIRE(ImGui::Begin("##measure_test", nullptr, ImGuiWindowFlags_NoDecoration));

      const float pill_w = ui::measure_pill_button("Play / Replay##m1", ui::ButtonTone::Primary,
                                                   ui::IconId::Play, 0.0f, true, "E7");
      (void)ui::pill_button("Play / Replay##m1", ui::ButtonTone::Primary, ui::IconId::Play, 32.0f,
                            0.0f, true, "E7");
      CHECK(ImGui::GetItemRectSize().x == Catch::Approx(pill_w).margin(0.5f));

      const float icon_w = ui::measure_icon_button(32.0f, "G7");
      (void)ui::icon_button("##m2", ui::IconId::Refresh, nullptr, false, 32.0f,
                            ui::ButtonTone::Secondary, "G7");
      CHECK(ImGui::GetItemRectSize().x == Catch::Approx(icon_w).margin(0.5f));

      const float status_w = ui::measure_status_pill("4/4 · 76 BPM", ui::IconId::Metronome, false);
      ui::status_pill("4/4 · 76 BPM", ui::StatusTone::Accent, ui::IconId::Metronome, false);
      CHECK(ImGui::GetItemRectSize().x == Catch::Approx(status_w).margin(0.5f));

      static constexpr std::array<std::string_view, 3> kSegs = {"Melody", "Chords", "Progressions"};
      int seg_idx = 0;
      const float seg_w = ui::measure_segmented_control(kSegs);
      (void)ui::segmented_control("##m3", &seg_idx, kSegs);
      CHECK(ImGui::GetItemRectSize().x == Catch::Approx(seg_w).margin(0.5f));

      const float badge_w = ui::measure_piano_key_hint_badge("A#0");
      ui::piano_key_hint_badge("A#0");
      if (hints) {
        CHECK(ImGui::GetItemRectSize().x == Catch::Approx(badge_w).margin(0.5f));
      } else {
        CHECK(badge_w == 0.0f);
      }

      ImGui::End();
    }
  }
}

TEST_CASE("Layout helpers right-align flush or wrap cleanly without overlap", "[ui][widgets]") {
  UiTestFrame frame(ui::AppTheme::Light, 1.0f);
  ui::set_show_piano_key_hints(true);
  frame.begin_frame();

  // Wide window: right-aligned control stays inline flush with content_right_x()
  ImGui::SetNextWindowPos(ImVec2(0.0f, 0.0f));
  ImGui::SetNextWindowSize(ImVec2(800.0f, 300.0f));
  REQUIRE(ImGui::Begin("##wide_test", nullptr, ImGuiWindowFlags_NoDecoration));
  ImGui::TextUnformatted("Stage Title");
  const float title_y = ImGui::GetItemRectMin().y;
  const float right_w =
      ui::measure_pill_button("Options##w1", ui::ButtonTone::Secondary, ui::IconId::Sliders);
  const bool inline_wide = ui::place_right_aligned_or_wrap(right_w);
  CHECK(inline_wide);
  (void)ui::pill_button("Options##w1", ui::ButtonTone::Secondary, ui::IconId::Sliders);
  CHECK(ImGui::GetItemRectMin().y == Catch::Approx(title_y).margin(1.0f));
  CHECK(ui::previous_item_right_x() == Catch::Approx(ui::content_right_x()).margin(1.0f));
  ImGui::End();

  // Narrow window: right-aligned control wraps cleanly to the next row instead of overlapping
  ImGui::SetNextWindowPos(ImVec2(0.0f, 320.0f));
  ImGui::SetNextWindowSize(ImVec2(240.0f, 300.0f));
  REQUIRE(ImGui::Begin("##narrow_test", nullptr, ImGuiWindowFlags_NoDecoration));
  ImGui::TextUnformatted("Very Long Stage Header Label");
  const float narrow_title_bot = ImGui::GetItemRectMax().y;
  const bool inline_narrow = ui::place_right_aligned_or_wrap(right_w);
  CHECK_FALSE(inline_narrow);
  (void)ui::pill_button("Options##n1", ui::ButtonTone::Secondary, ui::IconId::Sliders);
  CHECK(ImGui::GetItemRectMin().y >= narrow_title_bot);
  ImGui::End();

  // Padded child window: settings_toggle_row aligns flush with content_right_x()
  ImGui::SetNextWindowPos(ImVec2(820.0f, 0.0f));
  ImGui::SetNextWindowSize(ImVec2(400.0f, 300.0f));
  ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(24.0f, 20.0f));
  REQUIRE(ImGui::Begin("##padded_toggle_test", nullptr, ImGuiWindowFlags_NoDecoration));
  bool flag = true;
  ui::settings_toggle_row("Enable option", "##tog1", &flag);
  CHECK(ui::previous_item_right_x() == Catch::Approx(ui::content_right_x()).margin(1.0f));
  ImGui::End();
  ImGui::PopStyleVar();
}

TEST_CASE("Light and Dark semantic text tokens meet WCAG AA contrast", "[ui][design_system]") {
  for (const auto theme : {ui::AppTheme::Light, ui::AppTheme::Dark}) {
    UiTestFrame frame(theme, 1.0f);
    const auto& c = ui::colors();
    const ImVec4 accent_bg = alpha_over(c.accent_soft, c.card_bg);
    const ImVec4 success_bg = alpha_over(c.success_soft, c.card_bg);
    const ImVec4 warning_bg = alpha_over(c.warning_soft, c.card_bg);
    const ImVec4 danger_bg = alpha_over(c.danger_soft, c.card_bg);

    CHECK(contrast_ratio(c.accent_text, accent_bg) >= 4.5f);
    CHECK(contrast_ratio(c.success_text, success_bg) >= 4.5f);
    CHECK(contrast_ratio(c.warning_text, warning_bg) >= 4.5f);
    CHECK(contrast_ratio(c.danger_text, danger_bg) >= 4.5f);
    CHECK(contrast_ratio(c.indigo, c.card_elevated_bg) >= 4.5f);
  }
}

TEST_CASE("Narrow 980x710 Skill Lab bar stays within bounds and SessionClosureModal Escape "
          "dismisses without saving",
          "[ui_widgets][ux]") {
  UiTestFrame frame(ui::AppTheme::Light, 1.0f);
  ImGui::GetIO().DisplaySize = {980.0f, 710.0f};
  frame.begin_frame();
  ImGui::SetNextWindowPos(ImVec2(0.0f, 0.0f));
  ImGui::SetNextWindowSize(ImVec2(720.0f, 640.0f));
  if (ImGui::Begin("##narrow_ux_test", nullptr, ImGuiWindowFlags_NoDecoration)) {
    const auto act = ui::draw_skill_lab_bar(ui::ShellSection::FreePractice,
                                            core::AutopilotStage::Stage4ASrs, 2U);
    CHECK_FALSE(act.switch_section.has_value());
    CHECK(ImGui::GetItemRectMax().x <= 720.0f + 1.0f);
  }
  ImGui::End();

  // Pressing Escape in SessionClosureModal dismisses without triggering save_and_finish
  ui::SessionClosureModal modal;
  core::SessionGainsSummary gains{};
  gains.lesson_id = "t1_01";
  gains.lesson_title = "Test Piece";
  modal.open(gains, false, "Phrase A");
  REQUIRE(modal.is_open());
  ImGui::GetIO().AddKeyEvent(ImGuiKey_Escape, true);
  frame.begin_frame();
  const auto cact = modal.draw();
  CHECK_FALSE(cact.save_and_finish);
  CHECK_FALSE(modal.is_open());
}
