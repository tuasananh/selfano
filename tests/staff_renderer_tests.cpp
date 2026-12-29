#include "core/key_signature.hpp"
#include "core/lesson_engine.hpp"
#include "core/lesson_library.hpp"
#include "core/lesson_score.hpp"
#include "core/pitch.hpp"

#include "ui/design_system.hpp"
#include "ui/font_loader.hpp"
#include "ui/icons.hpp"
#include "ui/lesson_staff_adapter.hpp"
#include "ui/smufl_glyphs.hpp"
#include "ui/staff_primitives.hpp"
#include "ui/staff_renderer.hpp"
#include "ui/staff_showcase.hpp"
#include "ui/widgets.hpp"

#include "imgui.h"

#include <algorithm>
#include <array>
#include <catch2/catch_test_macros.hpp>
#include <catch2/generators/catch_generators.hpp>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <memory>
#include <optional>
#include <span>
#include <utility>
#include <vector>

namespace {

using namespace selfano;

struct GlyphQuad {
  ImVec2 min, max;
};

struct StaffFrame {
  const std::unique_ptr<ImGuiContext, decltype(&ImGui::DestroyContext)> context{
      ImGui::CreateContext(), ImGui::DestroyContext};
  ui::AppFonts fonts;
  ImDrawList* draw{};
  ImVec2 size{};
  std::vector<ui::StaffHarmonicHitbox> hits;

  StaffFrame() {
    auto& io = ImGui::GetIO();
    io.IniFilename = nullptr;
    io.DisplaySize = {2048, 1600};
    io.BackendFlags |= ImGuiBackendFlags_RendererHasTextures;
    auto loaded = ui::load_app_fonts(io);
    REQUIRE(loaded);
    fonts = *loaded;
  }
  void render(std::span<const ui::StaffMeasure> measures, const ui::StaffRenderOptions& options,
              float width = 800) {
    if (draw) {
      ImGui::EndFrame();
    }
    ImGui::NewFrame();
    draw = ImGui::GetBackgroundDrawList();
    draw->Flags &= ~ImDrawListFlags_AntiAliasedLinesUseTex;
    hits.clear();
    size = ui::render_staff(draw, fonts.smufl_font, fonts.ui_font, {}, width, measures, options,
                            &hits);
  }
  ~StaffFrame() {
    if (draw) {
      ImGui::EndFrame();
    }
  }
  std::vector<GlyphQuad> glyphs(ImFont* font, float px, ImWchar code) const {
    const auto* glyph = font->GetFontBaked(px)->FindGlyphNoFallback(code);
    REQUIRE(glyph);
    std::vector<GlyphQuad> result;
    for (int i = 0; i + 3 < draw->VtxBuffer.Size; ++i) {
      const auto& v = draw->VtxBuffer[i];
      if (v.uv.x == glyph->U0 && v.uv.y == glyph->V0) {
        result.push_back({v.pos, draw->VtxBuffer[i + 2].pos});
      }
    }
    return result;
  }
  std::optional<GlyphQuad> color_bounds(ImU32 color) const {
    bool found = false;
    ImVec2 mn{1e9f, 1e9f};
    ImVec2 mx{-1e9f, -1e9f};
    for (int i = 0; i < draw->VtxBuffer.Size; ++i) {
      const auto& v = draw->VtxBuffer[i];
      if (v.col != color) {
        continue;
      }
      found = true;
      mn.x = std::min(mn.x, v.pos.x);
      mn.y = std::min(mn.y, v.pos.y);
      mx.x = std::max(mx.x, v.pos.x);
      mx.y = std::max(mx.y, v.pos.y);
    }
    if (!found) {
      return std::nullopt;
    }
    return GlyphQuad{mn, mx};
  }
  void check_digits_clear_of_strokes(const ui::StaffRenderOptions& options) const {
    const auto white = ImGui::GetFontTexUvWhitePixel();
    const auto color = ui::detail::palette_for(options.light_paper_theme, options.dim_preview).ink;
    int digits = 0;
    int stroke_triangles_checked = 0;
    for (char ch = '1'; ch <= '5'; ++ch) {
      for (const auto& digit :
           glyphs(fonts.ui_font, 9.5f, static_cast<ImWchar>(static_cast<unsigned char>(ch)))) {
        ++digits;
        CHECK(digit.min.y >= 0.0f);
        CHECK(digit.max.y < size.y);
        // Solid stroke triangles cover the ink of ledgers, stems, ties and
        // sampled slurs. Glyph quads and the paper have different UVs or color.
        for (int i = 0; i + 2 < draw->IdxBuffer.Size; i += 3) {
          const auto& a = draw->VtxBuffer[draw->IdxBuffer[i]];
          const auto& b = draw->VtxBuffer[draw->IdxBuffer[i + 1]];
          const auto& c = draw->VtxBuffer[draw->IdxBuffer[i + 2]];
          if (a.uv.x != white.x || a.uv.y != white.y ||
              (a.col != color && b.col != color && c.col != color)) {
            continue;
          }
          const bool overlaps = std::min({a.pos.x, b.pos.x, c.pos.x}) < digit.max.x &&
                                std::max({a.pos.x, b.pos.x, c.pos.x}) > digit.min.x &&
                                std::min({a.pos.y, b.pos.y, c.pos.y}) < digit.max.y &&
                                std::max({a.pos.y, b.pos.y, c.pos.y}) > digit.min.y;
          ++stroke_triangles_checked;
          if (overlaps) {
            FAIL("A fingering intersects a notation stroke");
          }
        }
      }
    }
    CHECK(digits > 0);
    CHECK(stroke_triangles_checked > 0);
  }
};

int count_rendered_dots(std::span<const ui::StaffMeasure> measures) {
  StaffFrame frame;
  const ui::StaffRenderOptions options{.view_mode = ui::StaffViewMode::TrebleOnly};
  frame.render(measures, options);
  const float size = 4 * options.staff_space * ui::kBravuraEmToPixelHeightScale;
  return static_cast<int>(frame.glyphs(frame.fonts.smufl_font, size, 0xE1E7).size());
}

} // namespace

TEST_CASE("Simultaneous lesson voices render only their own augmentation dots",
          "[staff_renderer]") {
  const core::LessonEvent dotted{
      .duration = {.base = core::NoteBaseDuration::Quarter, .dotted = true},
      .notes = {{.spelled = {.letter = core::NoteLetter::E, .octave = 5}, .midi = 76}},
  };
  const core::LessonEvent plain{
      .duration = {.base = core::NoteBaseDuration::Quarter},
      .voice = 1,
      .notes = {{.spelled = {.letter = core::NoteLetter::C, .octave = 4}, .midi = 60}},
  };
  core::LessonMeasure measure{};
  SECTION("The dotted voice comes first") {
    measure.treble_events = {dotted, plain};
  }
  SECTION("The undotted voice comes first") {
    measure.treble_events = {plain, dotted};
  }
  const auto staff = ui::build_lesson_staff_measures(std::span{&measure, 1}, 0, {}, true, false);
  CHECK(count_rendered_dots(staff) == 1);
}

TEST_CASE("A staff note without an explicit duration inherits chord dots", "[staff_renderer]") {
  ui::StaffMeasure measure{};
  measure.chords.push_back(ui::StaffChord{
      .notes = {ui::StaffNote{.note = {.letter = core::NoteLetter::E, .octave = 5}}},
      .duration = ui::NoteDuration::Quarter,
      .dotted = true,
  });
  CHECK(count_rendered_dots(std::span{&measure, 1}) == 1);
}

TEST_CASE("The opening five-finger lesson keeps mf clear of middle C", "[staff_renderer]") {
  core::LessonLibrary library;
  REQUIRE(library.load_built_in_from_directory(std::filesystem::path(SELFANO_SOURCE_ASSETS_DIR) /
                                               "lessons"));
  const auto* lesson = library.find_lesson("t1_01");
  REQUIRE(lesson);
  StaffFrame frame;
  const float width = GENERATE(720.0f, 1900.0f);
  for (std::size_t start : {0U, 4U}) {
    const auto measures =
        ui::build_lesson_staff_measures(std::span{lesson->measures}.subspan(start, 4), start,
                                        lesson->meta.time_signature, true, false);
    ui::StaffRenderOptions options{.view_mode = ui::StaffViewMode::TrebleOnly};
    options.show_harmony_labels = true;
    options.dim_preview = start != 0;
    options.slurs = ui::slice_system_slurs(lesson->slurs, start, start + 3, measures, true, false);
    REQUIRE_FALSE(options.slurs.empty());
    frame.render(measures, options, width);
    frame.check_digits_clear_of_strokes(options);
    const float size = 4 * options.staff_space * ui::kBravuraEmToPixelHeightScale;
    const auto notes = frame.glyphs(frame.fonts.smufl_font, size, 0xE0A4);
    const auto dynamics =
        frame.glyphs(frame.fonts.smufl_font, size * 0.85f, start == 0 ? 0xE52D : 0xE52C);
    REQUIRE_FALSE(notes.empty());
    REQUIRE_FALSE(dynamics.empty());
    CHECK(dynamics.front().min.y >= notes.front().max.y + 0.25f * options.staff_space);
    CHECK(dynamics.front().max.y < frame.size.y);
    // Verify the click target contains the actual first Roman numeral glyph.
    const auto numerals = frame.glyphs(frame.fonts.ui_font, 11, 'I');
    REQUIRE_FALSE(numerals.empty());
    REQUIRE(frame.hits.size() == 4);
    CHECK(frame.hits.front().roman_numeral == "I");
    CHECK(numerals.front().min.x >= frame.hits.front().min.x);
    CHECK(numerals.front().max.x <= frame.hits.front().max.x);
    CHECK(numerals.front().min.y >= frame.hits.front().min.y);
    CHECK(numerals.front().max.y <= frame.hits.front().max.y);
    options.show_harmony_labels = false;
    options.show_fingerings = false;
    const float annotated_height = frame.size.y;
    frame.render(measures, options, width);
    CHECK(frame.size.y < annotated_height);
    CHECK(frame.hits.empty());
    CHECK(frame.glyphs(frame.fonts.ui_font, 9.5f, '1').empty());
  }
}

TEST_CASE("Stacked bass fingerings and continued pedal and slur spans fit the staff card",
          "[staff_renderer]") {
  StaffFrame frame;
  ui::StaffMeasure measure;
  ui::StaffChord chord;
  for (const auto& [letter, finger] :
       {std::pair{core::NoteLetter::C, 5}, {core::NoteLetter::E, 3}, {core::NoteLetter::G, 1}}) {
    chord.notes.push_back({.note = {.letter = letter, .octave = 2},
                           .clef = core::Clef::Bass,
                           .finger = static_cast<std::uint8_t>(finger)});
  }
  chord.notes.push_back({.note = {.letter = core::NoteLetter::B, .octave = 2},
                         .clef = core::Clef::Bass,
                         .finger = 2,
                         .voice = 1});
  chord.notes.push_back({.note = {.letter = core::NoteLetter::C, .octave = 3}, .finger = 1});
  chord.tick_offset = 0;
  measure.chords.push_back(chord);
  measure.dynamics.push_back({});
  ui::StaffRenderOptions options;
  options.view_mode = GENERATE(ui::StaffViewMode::BassOnly, ui::StaffViewMode::GrandStaff);
  options.slurs.push_back(
      {.end_tick = measure.measure_ticks, .treble = false, .open_left = true, .open_right = true});
  options.pedals.push_back({.end_tick = measure.measure_ticks, .open_right = true});
  frame.render(std::span{&measure, 1}, options);
  frame.check_digits_clear_of_strokes(options);
  const float size = 4 * options.staff_space * ui::kBravuraEmToPixelHeightScale;
  const auto pedal = frame.glyphs(frame.fonts.smufl_font, size * 0.85f, 0xE650);
  REQUIRE(pedal.size() == 1);
  CHECK(pedal.front().max.y < frame.size.y);
  const auto heads = frame.glyphs(frame.fonts.smufl_font, size, 0xE0A4);
  REQUIRE(heads.size() >= 4);
  auto& played = measure.chords.front();
  played.is_active_cursor = true;
  played.notes.front().feedback = ui::NoteFeedback::Incorrect;
  played.notes.front().played_label = "F#2";
  options.playhead_beat = 0.5f;
  frame.render(std::span{&measure, 1}, options);
  const auto active_heads = frame.glyphs(frame.fonts.smufl_font, size, 0xE0A4);
  REQUIRE(active_heads.size() == heads.size());
  for (std::size_t i = 0; i < heads.size(); ++i) {
    CHECK(active_heads[i].min.x == heads[i].min.x);
    CHECK(active_heads[i].min.y == heads[i].min.y);
  }
}

TEST_CASE("MemoryFadeLevel hides noteheads without horizontal layout shift and toggles harmony",
          "[staff_renderer][phase23]") {
  core::LessonLibrary library;
  REQUIRE(library.load_built_in_from_directory(std::filesystem::path(SELFANO_SOURCE_ASSETS_DIR) /
                                               "lessons"));
  for (const auto id : {"t5_02", "t6_04"}) {
    const auto* lesson = library.find_lesson(id);
    REQUIRE(lesson);
    const auto slice = std::span{lesson->measures}.first(4);
    auto measures =
        ui::build_lesson_staff_measures(slice, 0, lesson->meta.time_signature, true, true);

    StaffFrame frame;
    ui::StaffRenderOptions full_opts{};
    full_opts.key = lesson->meta.key;
    full_opts.time_signature = lesson->meta.time_signature;
    full_opts.view_mode = ui::StaffViewMode::GrandStaff;
    full_opts.show_harmony_labels = true;
    full_opts.memory_fade = core::MemoryFadeLevel::FullScore;
    frame.render(measures, full_opts, 820.0f);
    const float full_w = frame.size.x;
    const float size = 4 * full_opts.staff_space * ui::kBravuraEmToPixelHeightScale;
    const auto full_heads = frame.glyphs(frame.fonts.smufl_font, size, 0xE0A4);
    REQUIRE_FALSE(full_heads.empty());
    REQUIRE_FALSE(frame.hits.empty());

    // HarmonyMapOnly: all hidden -> 0 black noteheads, same width, harmony hitboxes intact
    ui::StaffRenderOptions harm_opts = full_opts;
    harm_opts.memory_fade = core::MemoryFadeLevel::HarmonyMapOnly;
    frame.render(measures, harm_opts, 820.0f);
    CHECK(frame.size.x == full_w);
    CHECK(frame.glyphs(frame.fonts.smufl_font, size, 0xE0A4).empty());
    CHECK_FALSE(frame.hits.empty());

    // BlankMemory: all hidden -> 0 black noteheads, same width, 0 harmony hitboxes
    ui::StaffRenderOptions blank_opts = full_opts;
    blank_opts.memory_fade = core::MemoryFadeLevel::BlankMemory;
    frame.render(measures, blank_opts, 820.0f);
    CHECK(frame.size.x == full_w);
    CHECK(frame.glyphs(frame.fonts.smufl_font, size, 0xE0A4).empty());
    CHECK(frame.hits.empty());

    // Peek reveal on first chord: emits notehead(s) with identical width and non-empty heads
    measures[0].chords[0].memory_revealed = true;
    frame.render(measures, harm_opts, 820.0f);
    CHECK(frame.size.x == full_w);
    const auto peek_heads = frame.glyphs(frame.fonts.smufl_font, size, 0xE0A4);
    CHECK_FALSE(peek_heads.empty());
    CHECK(peek_heads.front().min.x == full_heads.front().min.x);
  }
}

TEST_CASE("A compact Ballade system gives adjacent bass events enough width", "[staff_renderer]") {
  core::LessonLibrary library;
  REQUIRE(library.load_built_in_from_directory(std::filesystem::path(SELFANO_SOURCE_ASSETS_DIR) /
                                               "lessons"));
  const auto* score = library.find_lesson("t6_04");
  REQUIRE(score);
  const auto measures = ui::build_lesson_staff_measures(std::span{score->measures}.first(4), 0,
                                                        score->meta.time_signature, true, true);
  ui::StaffRenderOptions options;
  options.key = score->meta.key;
  options.time_signature = score->meta.time_signature;
  StaffFrame frame;
  frame.render(measures, options, 690.0f);
  CHECK(frame.size.x > 690.0f);
  const float size = 4 * options.staff_space * ui::kBravuraEmToPixelHeightScale;
  const auto heads = frame.glyphs(frame.fonts.smufl_font, size, 0xE0A4);
  const auto rests = frame.glyphs(frame.fonts.smufl_font, size, 0xE4E5);
  REQUIRE_FALSE(rests.empty());
  for (const auto& rest : rests) {
    for (const auto& head : heads) {
      if (rest.min.y < head.max.y && rest.max.y > head.min.y) {
        CHECK((rest.max.x < head.min.x || head.max.x < rest.min.x));
      }
    }
  }
  frame.render(measures, options, 1900.0f);
  CHECK(frame.size.x == 1900.0f);
}

TEST_CASE("System-start measure numbers clear tempo and harmony labels and skip pickup bar 0",
          "[staff_renderer]") {
  core::LessonLibrary library;
  REQUIRE(library.load_built_in_from_directory(std::filesystem::path(SELFANO_SOURCE_ASSETS_DIR) /
                                               "lessons"));
  const auto* t101 = library.find_lesson("t1_01");
  REQUIRE(t101 != nullptr);
  StaffFrame frame;

  SECTION("System 1 and System 2 render measure numbers cleanly without colliding with tempo or "
          "harmony") {
    for (std::size_t start : {0U, 4U}) {
      const auto measures =
          ui::build_lesson_staff_measures(std::span{t101->measures}.subspan(start, 4U), start,
                                          t101->meta.time_signature, true, true);
      ui::StaffRenderOptions options{};
      options.key = t101->meta.key;
      options.time_signature = t101->meta.time_signature;
      options.show_harmony_labels = true;
      options.system_start_bar_number = t101->measures[start].bar_number;
      if (start == 0U) {
        options.tempo_marking = t101->meta.tempo_marking;
      }
      frame.render(measures, options, 900.0f);

      const ImWchar digit = (start == 0U) ? static_cast<ImWchar>('1') : static_cast<ImWchar>('5');
      const auto bar_nums = frame.glyphs(frame.fonts.ui_font, 10.5f, digit);
      REQUIRE(bar_nums.size() == 1U);
      const auto& bn = bar_nums.front();
      CHECK(bn.min.y >= 0.0f);
      CHECK(bn.max.y < frame.size.y);

      for (const auto& hb : frame.hits) {
        const bool overlaps = bn.min.x < hb.max.x && bn.max.x > hb.min.x && bn.min.y < hb.max.y &&
                              bn.max.y > hb.min.y;
        CHECK_FALSE(overlaps);
      }

      if (start == 0U) {
        const auto tempo_glyphs = frame.glyphs(frame.fonts.ui_font, 13.5f, 'A');
        REQUIRE_FALSE(tempo_glyphs.empty());
        CHECK(tempo_glyphs.front().max.y < bn.min.y);
      }
    }
  }

  SECTION("Pickup bar 0 omits the system-start measure number") {
    const auto* t501 = library.find_lesson("t5_01");
    REQUIRE(t501 != nullptr);
    REQUIRE(t501->measures.front().bar_number == 0U);
    const auto measures = ui::build_lesson_staff_measures(std::span{t501->measures}.first(4U), 0U,
                                                          t501->meta.time_signature, true, true);
    ui::StaffRenderOptions options{};
    options.key = t501->meta.key;
    options.time_signature = t501->meta.time_signature;
    options.system_start_bar_number = 0U;
    frame.render(measures, options, 900.0f);
    CHECK(frame.glyphs(frame.fonts.ui_font, 10.5f, '0').empty());

    options.system_start_bar_number.reset();
    frame.render(measures, options, 900.0f);
    CHECK(frame.glyphs(frame.fonts.ui_font, 10.5f, '0').empty());
  }
}

TEST_CASE("Double augmentation dots, 32nd rests, and tuplet numerals render cleanly",
          "[staff_renderer][phase24]") {
  core::LessonMeasure m{};
  m.bar_number = 1;
  auto make_n = [](core::NoteLetter l, int oct) {
    const core::SpelledNote sp{.letter = l, .accidental = core::Accidental::Natural, .octave = oct};
    return core::LessonNote{.spelled = sp, .midi = core::to_midi(sp).value()};
  };
  m.treble_events = {
      {.start_tick = 0,
       .duration = {.base = core::NoteBaseDuration::Quarter, .dotted = true, .dots = 2},
       .notes = {make_n(core::NoteLetter::E, 5)}},
      {.start_tick = 840,
       .duration = {.base = core::NoteBaseDuration::ThirtySecond},
       .is_rest = true,
       .notes = {}},
      {.start_tick = 900,
       .duration = {.base = core::NoteBaseDuration::ThirtySecond},
       .notes = {make_n(core::NoteLetter::D, 5)}},
      {.start_tick = 960,
       .duration = {.base = core::NoteBaseDuration::Quarter},
       .notes = {make_n(core::NoteLetter::C, 5)},
       .tuplet = core::TupletRatio{3, 2, 1}},
      {.start_tick = 1280,
       .duration = {.base = core::NoteBaseDuration::Quarter},
       .notes = {make_n(core::NoteLetter::D, 5)},
       .tuplet = core::TupletRatio{3, 2, 1}},
      {.start_tick = 1600,
       .duration = {.base = core::NoteBaseDuration::Quarter},
       .notes = {make_n(core::NoteLetter::E, 5)},
       .tuplet = core::TupletRatio{3, 2, 1}},
  };
  m.bass_events = {
      {.start_tick = 0,
       .duration = {.base = core::NoteBaseDuration::Whole},
       .notes = {make_n(core::NoteLetter::C, 3)}},
  };

  const auto staff = ui::build_lesson_staff_measures(std::span{&m, 1}, 0, {}, true, true);
  StaffFrame frame;
  ui::StaffRenderOptions opts{};
  frame.render(staff, opts, 800.0f);

  const float size = 4 * opts.staff_space * ui::kBravuraEmToPixelHeightScale;
  CHECK(frame.glyphs(frame.fonts.smufl_font, size, 0xE1E7).size() == 2U);         // double dots
  CHECK(frame.glyphs(frame.fonts.smufl_font, size, 0xE4E8).size() == 1U);         // 32nd rest
  CHECK(frame.glyphs(frame.fonts.smufl_font, size * 0.80f, 0xE883).size() == 1U); // italic tuplet 3
}

TEST_CASE("Grace notes, mid-piece clef changes, and 8va ottava brackets render cleanly",
          "[staff_renderer][phase25]") {
  auto make_n = [](core::NoteLetter l, int oct) {
    const core::SpelledNote sp{.letter = l, .accidental = core::Accidental::Natural, .octave = oct};
    return core::LessonNote{.spelled = sp, .midi = core::to_midi(sp).value()};
  };

  core::LessonMeasure m{};
  m.bar_number = 1;
  m.clef_changes = {{.start_tick = 0, .clef = core::Clef::Treble, .treble_staff = false}};
  m.treble_events = {
      {.start_tick = 0,
       .duration = {.base = core::NoteBaseDuration::Eighth},
       .notes = {make_n(core::NoteLetter::B, 5)},
       .is_grace = true,
       .grace_slash = true},
      {.start_tick = 0,
       .duration = {.base = core::NoteBaseDuration::Half},
       .notes = {make_n(core::NoteLetter::C, 6)}},
      {.start_tick = 960,
       .duration = {.base = core::NoteBaseDuration::Half},
       .notes = {make_n(core::NoteLetter::E, 6)}},
  };
  m.bass_events = {
      {.start_tick = 0,
       .duration = {.base = core::NoteBaseDuration::Whole},
       .notes = {make_n(core::NoteLetter::C, 4)}},
  };

  const auto staff = ui::build_lesson_staff_measures(std::span{&m, 1}, 0, {}, true, true);
  StaffFrame frame;

  // Without 8va: C6 and E6 require stacked ledger lines
  ui::StaffRenderOptions no_8va{};
  no_8va.view_mode = ui::StaffViewMode::GrandStaff;
  frame.render(staff, no_8va, 800.0f);
  const float full_size = 4 * no_8va.staff_space * ui::kBravuraEmToPixelHeightScale;
  float min_y_no_8va = 1e9f;
  for (const auto& g : frame.glyphs(frame.fonts.smufl_font, full_size, 0xE0A3)) {
    min_y_no_8va = std::min(min_y_no_8va, g.min.y);
  }
  const float g_clef_no_8va = frame.glyphs(frame.fonts.smufl_font, full_size, 0xE050).front().min.y;

  // With 8va: renders "8va" label, miniature G clef on bass staff, scaled grace notehead,
  // and shifts C6/E6 down an octave (larger Y relative to G clef by ~3.5 spaces)
  ui::StaffRenderOptions with_8va = no_8va;
  with_8va.ottavas = {
      {.start_measure_idx = 0,
       .start_tick = 0,
       .end_measure_idx = 0,
       .end_tick = 1920,
       .treble = true,
       .octave_shift = 1},
  };
  frame.render(staff, with_8va, 800.0f);
  CHECK(frame.glyphs(frame.fonts.smufl_font, full_size * 0.75f, 0xE050).size() == 1U); // mid G clef
  CHECK(frame.glyphs(frame.fonts.smufl_font, full_size * 0.68f, 0xE0A4).size() == 1U); // grace head
  CHECK(frame.glyphs(frame.fonts.ui_font, 10.5f, '8').size() == 1U);                   // "8va"
  float min_y_with_8va = 1e9f;
  for (const auto& g : frame.glyphs(frame.fonts.smufl_font, full_size, 0xE0A3)) {
    min_y_with_8va = std::min(min_y_with_8va, g.min.y);
  }
  const float g_clef_with_8va =
      frame.glyphs(frame.fonts.smufl_font, full_size, 0xE050).front().min.y;
  CHECK((min_y_with_8va - g_clef_with_8va) >
        (min_y_no_8va - g_clef_no_8va) + 3.0f * with_8va.staff_space);
}

TEST_CASE("Mid-piece tempo_changes render tempo headers above the staff",
          "[staff_renderer][phase26]") {
  core::LessonMeasure m1{};
  m1.bar_number = 1;
  m1.treble_events = {
      {.start_tick = 0,
       .duration = {.base = core::NoteBaseDuration::Whole},
       .notes = {core::LessonNote{.spelled = {core::NoteLetter::C, core::Accidental::Natural, 5},
                                  .midi = 72}}}};
  core::LessonMeasure m2 = m1;
  m2.bar_number = 2;
  m2.tempo_changes = {{.start_tick = 0, .bpm = 104.0, .label = "Moderato"}};
  const std::array<core::LessonMeasure, 2> ms{m1, m2};
  const auto staff = ui::build_lesson_staff_measures(ms, 0, {}, true, false);
  ui::StaffRenderOptions opts{};
  opts.view_mode = ui::StaffViewMode::TrebleOnly;
  opts.tempo_marking = "Largo";
  StaffFrame frame;
  frame.render(staff, opts, 800.0f);
  CHECK(frame.glyphs(frame.fonts.ui_font, 13.5f, 'L').size() >= 1U);
  CHECK(frame.glyphs(frame.fonts.ui_font, 12.5f, 'M').size() >= 1U);
}

TEST_CASE("StaffShowcase clears ottava spans when switching presets",
          "[staff_renderer][regression]") {
  ui::StaffShowcase showcase;
  showcase.set_preset(ui::ShowcasePreset::RomanticNotationSpecimen);
  REQUIRE_FALSE(showcase.options().ottavas.empty());

  showcase.set_preset(ui::ShowcasePreset::Phase1Overview);
  REQUIRE(showcase.options().ottavas.empty());
}

TEST_CASE("Active cursor highlight extends vertically to cover ledger-line notes on both staves",
          "[staff_renderer][regression]") {
  StaffFrame frame;

  SECTION("Treble-only Middle C4 is completely enclosed by the cursor while clearing mf below") {
    core::LessonLibrary library;
    REQUIRE(library.load_built_in_from_directory(std::filesystem::path(SELFANO_SOURCE_ASSETS_DIR) /
                                                 "lessons"));
    const auto* lesson = library.find_lesson("t1_01");
    REQUIRE(lesson);
    auto measures = ui::build_lesson_staff_measures(std::span{lesson->measures}.first(4U), 0U,
                                                    lesson->meta.time_signature, true, false);
    REQUIRE_FALSE(measures.empty());
    REQUIRE_FALSE(measures.front().chords.empty());
    measures.front().chords.front().is_active_cursor = true;

    ui::StaffRenderOptions options{.view_mode = ui::StaffViewMode::TrebleOnly};
    options.show_harmony_labels = true;
    frame.render(measures, options, 900.0f);

    const auto pal = ui::detail::palette_for(options.light_paper_theme, options.dim_preview);
    const auto cursor = frame.color_bounds(pal.cursor_fill);
    REQUIRE(cursor.has_value());

    const float size = 4 * options.staff_space * ui::kBravuraEmToPixelHeightScale;
    const auto heads = frame.glyphs(frame.fonts.smufl_font, size, 0xE0A4);
    const auto mf = frame.glyphs(frame.fonts.smufl_font, size * 0.85f, 0xE52D);
    REQUIRE_FALSE(heads.empty());
    REQUIRE_FALSE(mf.empty());

    // First notehead is Middle C4 on a ledger line below the treble staff.
    CHECK(cursor->min.y >= 0.0f);
    CHECK(cursor->max.y <= frame.size.y);
    CHECK(cursor->min.y <= heads.front().min.y);
    CHECK(cursor->max.y >= heads.front().max.y);
    CHECK(cursor->max.y <= mf.front().min.y);
  }

  SECTION("Grand staff cursor covers both high treble C6 and low bass C2 ledger notes") {
    ui::StaffMeasure measure{};
    ui::StaffChord chord{};
    chord.is_active_cursor = true;
    chord.tick_offset = 0;
    chord.notes.push_back(ui::StaffNote{
        .note = {.letter = core::NoteLetter::C, .octave = 6},
        .clef = core::Clef::Treble,
    });
    chord.notes.push_back(ui::StaffNote{
        .note = {.letter = core::NoteLetter::C, .octave = 2},
        .clef = core::Clef::Bass,
    });
    measure.chords.push_back(chord);

    ui::StaffRenderOptions options{.view_mode = ui::StaffViewMode::GrandStaff};
    frame.render(std::span{&measure, 1}, options, 800.0f);

    const auto pal = ui::detail::palette_for(options.light_paper_theme, options.dim_preview);
    const auto cursor = frame.color_bounds(pal.cursor_fill);
    REQUIRE(cursor.has_value());

    const float size = 4 * options.staff_space * ui::kBravuraEmToPixelHeightScale;
    const auto heads = frame.glyphs(frame.fonts.smufl_font, size, 0xE0A4);
    REQUIRE(heads.size() == 2U);
    for (const auto& head : heads) {
      CHECK(cursor->min.y <= head.min.y);
      CHECK(cursor->max.y >= head.max.y);
    }
    CHECK(cursor->min.y >= 0.0f);
    CHECK(cursor->max.y <= frame.size.y);
  }
}

TEST_CASE("measure_pill_button matches rendered pill_button width with and without key hints",
          "[widgets][regression]") {
  StaffFrame frame;
  ui::init_design_system(frame.fonts, ui::AppTheme::Light, 1.0f);

  for (const bool show_hints : {false, true}) {
    ui::set_show_piano_key_hints(show_hints);
    ImGui::NewFrame();
    ImGui::SetNextWindowSize({600.0f, 120.0f});
    REQUIRE(ImGui::Begin("##btn_measure_test"));

    const float measured_listen = ui::measure_pill_button("Listen##m_l", ui::ButtonTone::SoftAccent,
                                                          ui::IconId::Headphones, 0.0f, true, "E7");
    (void)ui::pill_button("Listen##m_l", ui::ButtonTone::SoftAccent, ui::IconId::Headphones, 28.0f,
                          0.0f, true, "E7");
    CHECK(std::abs(ImGui::GetItemRectSize().x - measured_listen) < 0.01f);

    const float measured_restart = ui::measure_pill_button(
        "Restart##m_r", ui::ButtonTone::Secondary, ui::IconId::Refresh, 0.0f, true, "G7");
    (void)ui::pill_button("Restart##m_r", ui::ButtonTone::Secondary, ui::IconId::Refresh, 28.0f,
                          0.0f, true, "G7");
    CHECK(std::abs(ImGui::GetItemRectSize().x - measured_restart) < 0.01f);

    const float measured_bpm = ui::measure_pill_button("48 BPM##m_t", ui::ButtonTone::Secondary,
                                                       ui::IconId::ChevronDown, 0.0f, true);
    (void)ui::pill_button("48 BPM##m_t", ui::ButtonTone::Secondary, ui::IconId::ChevronDown, 28.0f,
                          0.0f, true);
    CHECK(std::abs(ImGui::GetItemRectSize().x - measured_bpm) < 0.01f);

    ImGui::End();
    ImGui::EndFrame();
  }
  ui::set_show_piano_key_hints(false);
}

TEST_CASE("Pedal lane aligns horizontally across bars and active cursor encloses whole-note "
          "accidentals",
          "[staff_renderer][regression]") {
  StaffFrame frame;

  SECTION("Multiple pedal spans in a system share one horizontal baseline") {
    std::array<ui::StaffMeasure, 2> ms{};
    // Bar 1 has a high bass note (G3), Bar 2 has a very low bass note (C2)
    ui::StaffChord c0{};
    c0.tick_offset = 0;
    c0.duration = ui::NoteDuration::Whole;
    c0.notes.push_back(ui::StaffNote{
        .note = {core::NoteLetter::G, core::Accidental::Natural, 3},
        .clef = core::Clef::Bass,
    });
    ms[0].chords.push_back(c0);

    ui::StaffChord c1{};
    c1.tick_offset = 0;
    c1.duration = ui::NoteDuration::Whole;
    c1.notes.push_back(ui::StaffNote{
        .note = {core::NoteLetter::C, core::Accidental::Natural, 2},
        .clef = core::Clef::Bass,
    });
    ms[1].chords.push_back(c1);

    ui::StaffRenderOptions opts{};
    opts.view_mode = ui::StaffViewMode::GrandStaff;
    opts.pedals = {
        {.start_measure_idx = 0, .start_tick = 0, .end_measure_idx = 0, .end_tick = 1800},
        {.start_measure_idx = 1, .start_tick = 0, .end_measure_idx = 1, .end_tick = 1800},
    };
    frame.render(ms, opts, 900.0f);
    const float ped_sz = 4 * opts.staff_space * ui::kBravuraEmToPixelHeightScale * 0.85f;
    const auto peds = frame.glyphs(frame.fonts.smufl_font, ped_sz, 0xE650);
    REQUIRE(peds.size() == 2U);
    CHECK(std::abs(peds[0].min.y - peds[1].min.y) <= 1.0f);
  }

  SECTION("Active cursor encloses whole-note accidental and high ledger note horizontally") {
    ui::StaffMeasure m{};
    ui::StaffChord c{};
    c.tick_offset = 0;
    c.duration = ui::NoteDuration::Whole;
    c.is_active_cursor = true;
    c.notes.push_back(ui::StaffNote{
        .note = {core::NoteLetter::F, core::Accidental::Sharp, 6},
        .clef = core::Clef::Treble,
    });
    m.chords.push_back(c);

    ui::StaffRenderOptions opts{};
    opts.view_mode = ui::StaffViewMode::TrebleOnly;
    frame.render(std::span{&m, 1}, opts, 800.0f);
    const auto pal = ui::detail::palette_for(opts.light_paper_theme, opts.dim_preview);
    const auto cursor = frame.color_bounds(pal.cursor_fill);
    REQUIRE(cursor.has_value());
    const float sz = 4 * opts.staff_space * ui::kBravuraEmToPixelHeightScale;
    const auto sharp = frame.glyphs(frame.fonts.smufl_font, sz, 0xE262);
    const auto head = frame.glyphs(frame.fonts.smufl_font, sz, 0xE0A2);
    REQUIRE(sharp.size() == 1U);
    REQUIRE(head.size() == 1U);
    CHECK(cursor->min.x <= sharp.front().min.x);
    CHECK(cursor->max.x >= head.front().max.x);
  }

  SECTION("Same-system tie suppresses redundant accidental on continuation bar") {
    std::array<ui::StaffMeasure, 2> ms{};
    ui::StaffChord c0{};
    c0.tick_offset = 0;
    c0.duration = ui::NoteDuration::Whole;
    c0.notes.push_back(ui::StaffNote{
        .note = {core::NoteLetter::F, core::Accidental::Sharp, 4},
        .clef = core::Clef::Treble,
        .tie_start = true,
    });
    ms[0].chords.push_back(c0);

    ui::StaffChord c1{};
    c1.tick_offset = 0;
    c1.duration = ui::NoteDuration::Whole;
    c1.notes.push_back(ui::StaffNote{
        .note = {core::NoteLetter::F, core::Accidental::Sharp, 4},
        .clef = core::Clef::Treble,
        .tie_stop = true,
    });
    ms[1].chords.push_back(c1);

    ui::StaffRenderOptions opts{};
    opts.view_mode = ui::StaffViewMode::TrebleOnly;
    frame.render(ms, opts, 800.0f);
    const float sz = 4 * opts.staff_space * ui::kBravuraEmToPixelHeightScale;
    CHECK(frame.glyphs(frame.fonts.smufl_font, sz, 0xE262).size() == 1U);
  }

  SECTION("Beat-1 forte dynamic clears preceding vertical barline") {
    std::array<ui::StaffMeasure, 2> ms{};
    for (int m = 0; m < 2; ++m) {
      ui::StaffChord c{};
      c.tick_offset = 0;
      c.duration = ui::NoteDuration::Whole;
      c.notes.push_back(ui::StaffNote{
          .note = {core::NoteLetter::G, core::Accidental::Natural, 4},
          .clef = core::Clef::Treble,
      });
      c.notes.push_back(ui::StaffNote{
          .note = {core::NoteLetter::C, core::Accidental::Natural, 3},
          .clef = core::Clef::Bass,
      });
      ms[static_cast<std::size_t>(m)].chords.push_back(std::move(c));
    }
    ms[1].dynamics.push_back(core::DynamicEvent{.start_tick = 0, .level = core::DynamicLevel::F});

    ui::StaffRenderOptions opts{};
    opts.view_mode = ui::StaffViewMode::GrandStaff;
    frame.render(ms, opts, 800.0f);
    const float sz = 4 * opts.staff_space * ui::kBravuraEmToPixelHeightScale;
    const auto f_glyphs = frame.glyphs(frame.fonts.smufl_font, sz * 0.85f, 0xE522);
    REQUIRE(f_glyphs.size() == 1U);
    const auto f_box = f_glyphs.front();
    const auto white = ImGui::GetFontTexUvWhitePixel();
    const auto bar_col = ui::detail::palette_for(opts.light_paper_theme, opts.dim_preview).ink;
    for (int i = 0; i + 2 < frame.draw->IdxBuffer.Size; i += 3) {
      const auto& a = frame.draw->VtxBuffer[frame.draw->IdxBuffer[i]];
      const auto& b = frame.draw->VtxBuffer[frame.draw->IdxBuffer[i + 1]];
      const auto& c = frame.draw->VtxBuffer[frame.draw->IdxBuffer[i + 2]];
      if (a.uv.x != white.x || a.uv.y != white.y ||
          (a.col != bar_col && b.col != bar_col && c.col != bar_col)) {
        continue;
      }
      const float x0 = std::min({a.pos.x, b.pos.x, c.pos.x});
      const float x1 = std::max({a.pos.x, b.pos.x, c.pos.x});
      const float y0 = std::min({a.pos.y, b.pos.y, c.pos.y});
      const float y1 = std::max({a.pos.y, b.pos.y, c.pos.y});
      if ((y1 - y0) > 8.0f * opts.staff_space) {
        CHECK_FALSE((x0 < f_box.max.x && x1 > f_box.min.x));
      }
    }
  }

  SECTION("Chord annotations across a system align on a single horizontal baseline") {
    ui::StaffMeasure m{};
    for (int i = 0; i < 4; ++i) {
      ui::StaffChord c{};
      c.tick_offset = i * core::kTicksPerQuarter;
      c.duration = ui::NoteDuration::Quarter;
      c.annotation = (i == 0) ? "C4" : (i == 1 ? "G4" : (i == 2 ? "A4" : "C5"));
      const core::NoteLetter letters[4] = {core::NoteLetter::C, core::NoteLetter::G,
                                           core::NoteLetter::A, core::NoteLetter::C};
      const int octs[4] = {4, 4, 4, 5};
      c.notes.push_back(ui::StaffNote{
          .note = {letters[i], core::Accidental::Natural, octs[i]},
          .clef = core::Clef::Treble,
          .finger = static_cast<std::uint8_t>(i + 1),
      });
      m.chords.push_back(std::move(c));
    }
    ui::StaffRenderOptions opts{};
    opts.view_mode = ui::StaffViewMode::TrebleOnly;
    opts.show_fingerings = true;
    frame.render(std::span{&m, 1}, opts, 800.0f);
    const auto digits = frame.glyphs(frame.fonts.ui_font, 11.5f, '4');
    REQUIRE(digits.size() >= 3U);
    float min_y = digits.front().min.y;
    float max_y = digits.front().min.y;
    for (const auto& d : digits) {
      min_y = std::min(min_y, d.min.y);
      max_y = std::max(max_y, d.min.y);
    }
    CHECK((max_y - min_y) <= 1.0f);
  }
}

TEST_CASE("Steady-pulse playhead glides continuously across barlines while aligning to noteheads",
          "[staff_renderer][regression]") {
  StaffFrame frame;

  auto playhead_center_x = [&](std::span<const ui::StaffMeasure> measures,
                               ui::StaffRenderOptions opts, float beat, float width = 920.0f) {
    opts.playhead_beat = beat;
    frame.render(measures, opts, width);
    const auto pal = ui::detail::palette_for(opts.light_paper_theme, opts.dim_preview);
    const auto bounds = frame.color_bounds(pal.playhead);
    REQUIRE(bounds.has_value());
    return 0.5f * (bounds->min.x + bounds->max.x);
  };

  SECTION("Quarter-note 4-bar system aligns on every beat and does not jump at barlines") {
    std::array<ui::StaffMeasure, 4> ms{};
    for (auto& m : ms) {
      m.beats_per_measure = 4.0f;
      m.measure_ticks = 4 * core::kTicksPerQuarter;
      for (int i = 0; i < 4; ++i) {
        ui::StaffChord c{};
        c.tick_offset = i * core::kTicksPerQuarter;
        c.beat_offset = static_cast<float>(i);
        c.duration = ui::NoteDuration::Quarter;
        c.notes.push_back(ui::StaffNote{
            .note = {core::NoteLetter::C, core::Accidental::Natural, 4},
            .clef = core::Clef::Treble,
        });
        m.chords.push_back(std::move(c));
      }
    }

    ui::StaffRenderOptions opts{};
    opts.view_mode = ui::StaffViewMode::TrebleOnly;
    opts.time_signature = core::TimeSignature{.numerator = 4, .denominator = 4};

    // Collect rendered notehead centers from a single frame.
    frame.render(ms, opts, 920.0f);
    const float head_sz = 4 * opts.staff_space * ui::kBravuraEmToPixelHeightScale;
    auto heads = frame.glyphs(frame.fonts.smufl_font, head_sz, 0xE0A4);
    REQUIRE(heads.size() == 16U);
    std::ranges::sort(heads,
                      [](const GlyphQuad& a, const GlyphQuad& b) { return a.min.x < b.min.x; });

    // Every beat onset aligns with its notehead center.
    for (std::size_t b = 0; b < 16U; ++b) {
      const float px = playhead_center_x(ms, opts, static_cast<float>(b));
      const float head_cx = 0.5f * (heads[b].min.x + heads[b].max.x);
      CHECK(std::abs(px - head_cx) <= 2.0f);
    }

    // No teleport across barlines (beats 4, 8, 12).
    for (const float boundary : {4.0f, 8.0f, 12.0f}) {
      const float before = playhead_center_x(ms, opts, boundary - 0.01f);
      const float exact = playhead_center_x(ms, opts, boundary);
      const float after = playhead_center_x(ms, opts, boundary + 0.01f);
      CHECK(before <= exact + 1.0f);
      CHECK(exact <= after + 1.0f);
      CHECK((exact - before) <= 4.0f);
      CHECK((after - exact) <= 4.0f);
    }

    // Strictly non-decreasing across the full system.
    float prev_x = playhead_center_x(ms, opts, 0.0f);
    for (int step = 1; step <= 160; ++step) {
      const float x = playhead_center_x(ms, opts, static_cast<float>(step) * 0.1f);
      CHECK(x >= prev_x - 1.0f);
      prev_x = x;
    }
  }

  SECTION("Whole-note bar and mid-system meter change stay continuous across barline") {
    std::array<ui::StaffMeasure, 2> ms{};
    ms[0].beats_per_measure = 4.0f;
    ms[0].measure_ticks = 4 * core::kTicksPerQuarter;
    {
      ui::StaffChord c{};
      c.tick_offset = 0;
      c.duration = ui::NoteDuration::Whole;
      c.notes.push_back(ui::StaffNote{
          .note = {core::NoteLetter::G, core::Accidental::Natural, 4},
          .clef = core::Clef::Treble,
      });
      ms[0].chords.push_back(std::move(c));
    }

    ms[1].beats_per_measure = 3.0f;
    ms[1].measure_ticks = 3 * core::kTicksPerQuarter;
    ms[1].time_signature = core::TimeSignature{.numerator = 3, .denominator = 4};
    for (int i = 0; i < 3; ++i) {
      ui::StaffChord c{};
      c.tick_offset = i * core::kTicksPerQuarter;
      c.duration = ui::NoteDuration::Quarter;
      c.notes.push_back(ui::StaffNote{
          .note = {core::NoteLetter::E, core::Accidental::Natural, 4},
          .clef = core::Clef::Treble,
      });
      ms[1].chords.push_back(std::move(c));
    }

    ui::StaffRenderOptions opts{};
    opts.view_mode = ui::StaffViewMode::TrebleOnly;
    opts.time_signature = core::TimeSignature{.numerator = 4, .denominator = 4};

    const float b0 = playhead_center_x(ms, opts, 0.0f);
    const float b2 = playhead_center_x(ms, opts, 2.0f);
    const float b4_before = playhead_center_x(ms, opts, 3.99f);
    const float b4_exact = playhead_center_x(ms, opts, 4.0f);
    const float b4_after = playhead_center_x(ms, opts, 4.01f);

    CHECK(std::abs(b2 - 0.5f * (b0 + b4_exact)) <= 2.0f);
    CHECK((b4_exact - b4_before) <= 4.0f);
    CHECK((b4_after - b4_exact) <= 4.0f);
  }
}
