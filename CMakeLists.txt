cmake_minimum_required(VERSION 3.25)

project(selfano
  VERSION 0.5.0
  DESCRIPTION "Selfano - Offline C++23 Piano Trainer"
  LANGUAGES C CXX
)

set(CMAKE_CXX_STANDARD 23)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

option(SELFANO_BUILD_TESTS "Build Catch2 unit tests" ON)
option(SELFANO_WARNINGS_AS_ERRORS "Treat project compiler warnings as errors" OFF)
option(SELFANO_ENABLE_SANITIZERS "Enable AddressSanitizer and UndefinedBehaviorSanitizer on project targets" OFF)
option(SELFANO_ENABLE_CLANG_TIDY "Run clang-tidy on project targets during build" OFF)
option(SELFANO_ENABLE_CPPCHECK "Run cppcheck on project targets during build" OFF)
option(SELFANO_ENABLE_IWYU "Run include-what-you-use on project targets during build" OFF)
if(EMSCRIPTEN)
  set(SELFANO_BUILD_TESTS OFF CACHE BOOL "Build Catch2 unit tests" FORCE)
endif()

include(FetchContent)
include(cmake/CompilerWarnings.cmake)
include(cmake/StaticAnalyzers.cmake)

# --- Dependencies (pure FetchContent, pinned identical versions) ---

set(SDL_SHARED OFF CACHE BOOL "" FORCE)
set(SDL_STATIC ON CACHE BOOL "" FORCE)
set(SDL_TEST_LIBRARY OFF CACHE BOOL "" FORCE)
set(SDL_TESTS OFF CACHE BOOL "" FORCE)
set(SDL_EXAMPLES OFF CACHE BOOL "" FORCE)
set(SDL_INSTALL OFF CACHE BOOL "" FORCE)
FetchContent_Declare(
  SDL3
  GIT_REPOSITORY https://github.com/libsdl-org/SDL.git
  GIT_TAG release-3.4.20
  GIT_SHALLOW TRUE
  SYSTEM
)

FetchContent_Declare(
  imgui
  GIT_REPOSITORY https://github.com/ocornut/imgui.git
  GIT_TAG v1.93.0
  GIT_SHALLOW TRUE
  SYSTEM
)

if(NOT EMSCRIPTEN)
  # Note: libremidi v5.4.3's Emscripten backend emits periodic TypeError exceptions when WebMIDI
  # permissions are pending/denied; on Emscripten Selfano uses a dedicated safe WebMIDI EM_JS bridge.
  set(LIBREMIDI_NO_EXPORTS ON CACHE BOOL "" FORCE)
  set(LIBREMIDI_EXAMPLES OFF CACHE BOOL "" FORCE)
  set(LIBREMIDI_TESTS OFF CACHE BOOL "" FORCE)
  set(LIBREMIDI_NO_BOOST ON CACHE BOOL "" FORCE)
  # Pin past v5.4.3 to pick up upstream's MSVC 14.52 system_error2.hpp fix (1f62921ad0) and C++23 cleanup.
  FetchContent_Declare(
    libremidi
    GIT_REPOSITORY https://github.com/celtera/libremidi.git
    GIT_TAG bac20b60133516fe1ad0c09e94c310079939d622
    SYSTEM
  )
endif()

set(JSON_BuildTests OFF CACHE BOOL "" FORCE)
set(JSON_Install OFF CACHE BOOL "" FORCE)
FetchContent_Declare(
  nlohmann_json
  URL https://github.com/nlohmann/json/releases/download/v3.12.0/json.tar.xz
  DOWNLOAD_EXTRACT_TIMESTAMP TRUE
  SYSTEM
)

set(PUGIXML_BUILD_TESTS OFF CACHE BOOL "" FORCE)
set(PUGIXML_INSTALL OFF CACHE BOOL "" FORCE)
FetchContent_Declare(
  pugixml
  GIT_REPOSITORY https://github.com/zeux/pugixml.git
  GIT_TAG v1.15
  GIT_SHALLOW TRUE
  SYSTEM
)

FetchContent_Declare(
  miniz
  GIT_REPOSITORY https://github.com/richgel999/miniz.git
  GIT_TAG 3.0.2
  GIT_SHALLOW TRUE
  SOURCE_SUBDIR _skip_subdir_
  SYSTEM
)

set(WEBP_BUILD_ANIM_UTILS OFF CACHE BOOL "" FORCE)
set(WEBP_BUILD_CWEBP OFF CACHE BOOL "" FORCE)
set(WEBP_BUILD_DWEBP OFF CACHE BOOL "" FORCE)
set(WEBP_BUILD_GIF2WEBP OFF CACHE BOOL "" FORCE)
set(WEBP_BUILD_IMG2WEBP OFF CACHE BOOL "" FORCE)
set(WEBP_BUILD_VWEBP OFF CACHE BOOL "" FORCE)
set(WEBP_BUILD_WEBPINFO OFF CACHE BOOL "" FORCE)
set(WEBP_BUILD_LIBWEBPMUX OFF CACHE BOOL "" FORCE)
set(WEBP_BUILD_WEBPMUX OFF CACHE BOOL "" FORCE)
set(WEBP_BUILD_EXTRAS OFF CACHE BOOL "" FORCE)
set(WEBP_BUILD_WEBP_JS OFF CACHE BOOL "" FORCE)
set(WEBP_LINK_STATIC ON CACHE BOOL "" FORCE)
set(WEBP_USE_THREAD OFF CACHE BOOL "" FORCE)
FetchContent_Declare(
  libwebp
  GIT_REPOSITORY https://github.com/webmproject/libwebp.git
  GIT_TAG v1.6.0
  GIT_SHALLOW TRUE
  SYSTEM
)

FetchContent_MakeAvailable(SDL3 imgui nlohmann_json pugixml miniz libwebp)

add_library(miniz STATIC
  ${miniz_SOURCE_DIR}/miniz.c
  ${miniz_SOURCE_DIR}/miniz_tdef.c
  ${miniz_SOURCE_DIR}/miniz_tinfl.c
  ${miniz_SOURCE_DIR}/miniz_zip.c
)
include(GenerateExportHeader)
generate_export_header(miniz EXPORT_FILE_NAME ${CMAKE_CURRENT_BINARY_DIR}/miniz_gen/miniz_export.h)
target_compile_definitions(miniz PUBLIC MINIZ_STATIC_DEFINE)
target_include_directories(miniz SYSTEM PUBLIC
  ${miniz_SOURCE_DIR}
  ${CMAKE_CURRENT_BINARY_DIR}/miniz_gen
)
if(NOT EMSCRIPTEN)
  if(UNIX AND NOT APPLE AND NOT LIBREMIDI_NO_PIPEWIRE AND NOT TARGET readerwriterqueue)
    # Provide libremidi's PipeWire dependency before its system package lookup.
    FetchContent_Declare(
      rwq
      GIT_REPOSITORY https://github.com/cameron314/readerwriterqueue
      GIT_TAG 87b1df19256d68a9e093ca1540a5ef96b69145e8
    )
    FetchContent_MakeAvailable(rwq)
  endif()
  FetchContent_MakeAvailable(libremidi)
endif()

if(SELFANO_BUILD_TESTS AND NOT EMSCRIPTEN)
  FetchContent_Declare(
    Catch2
    GIT_REPOSITORY https://github.com/catchorg/Catch2.git
    GIT_TAG v3.16.1
    GIT_SHALLOW TRUE
    SYSTEM
  )
  FetchContent_MakeAvailable(Catch2)
endif()

# Dear ImGui static library (SDL3 + SDL_Renderer3 backends)
add_library(imgui STATIC
  ${imgui_SOURCE_DIR}/imgui.cpp
  ${imgui_SOURCE_DIR}/imgui_draw.cpp
  ${imgui_SOURCE_DIR}/imgui_tables.cpp
  ${imgui_SOURCE_DIR}/imgui_widgets.cpp
  ${imgui_SOURCE_DIR}/backends/imgui_impl_sdl3.cpp
  ${imgui_SOURCE_DIR}/backends/imgui_impl_sdlrenderer3.cpp
)
target_include_directories(imgui SYSTEM PUBLIC
  ${imgui_SOURCE_DIR}
  ${imgui_SOURCE_DIR}/backends
)
target_link_libraries(imgui PUBLIC SDL3::SDL3)
set_target_properties(imgui PROPERTIES CXX_STANDARD 23 CXX_STANDARD_REQUIRED ON CXX_EXTENSIONS OFF)

# --- Project Warning Policy & Static Analyzers ---
add_library(selfano_warnings INTERFACE)
selfano_set_project_warnings(selfano_warnings ${SELFANO_WARNINGS_AS_ERRORS})
if(WIN32)
  target_compile_definitions(selfano_warnings INTERFACE NOMINMAX WIN32_LEAN_AND_MEAN)
endif()
selfano_configure_static_analyzers(${SELFANO_WARNINGS_AS_ERRORS})

add_library(selfano_sanitizers INTERFACE)
if(SELFANO_ENABLE_SANITIZERS AND NOT MSVC AND NOT EMSCRIPTEN)
  target_compile_options(selfano_sanitizers INTERFACE
    -fsanitize=address,undefined
    -fno-omit-frame-pointer
  )
  target_link_options(selfano_sanitizers INTERFACE
    -fsanitize=address,undefined
  )
endif()

# --- Project Targets ---

# 1. Pure C++23 core (zero SDL / ImGui / libremidi / Emscripten dependencies)
add_library(piano_core STATIC
  src/core/pitch.cpp
  src/core/key_signature.cpp
  src/core/theory.cpp
  src/core/staff_layout.cpp
  src/core/weekly_key.cpp
  src/core/warmup_engine.cpp
  src/core/flashcard_engine.cpp
  src/core/sight_reading_corpus.cpp
  src/core/etude_engine.cpp
  src/core/chord_symbol.cpp
  src/core/companion_matcher.cpp
  src/core/srs_deck.cpp
  src/core/ear_trainer.cpp
  src/core/file_io.cpp
  src/core/profile_store.cpp
  src/core/journey_summary.cpp
  src/core/daily_plan.cpp
  src/core/onboarding.cpp
  src/core/foundations_engine.cpp
  src/core/take_recorder.cpp
  src/core/rhythm_tap_engine.cpp
  src/core/harmony_challenge_engine.cpp
  src/core/technique_checkpoints.cpp
  src/core/piano_remote.cpp
  src/core/lesson_score.cpp
  src/core/lesson_score_json.cpp
  src/core/lesson_progress.cpp
  src/core/lesson_engine.cpp
  src/core/practice_transforms.cpp
  src/core/lesson_library.cpp
  src/core/theory_glossary.cpp
  src/core/harmonic_analyzer.cpp
  src/core/mxl_archive.cpp
  src/core/musicxml_importer.cpp
  src/core/midi_file_importer.cpp
)
target_include_directories(piano_core PUBLIC
  ${CMAKE_CURRENT_SOURCE_DIR}/src
)
target_link_libraries(piano_core
  PRIVATE
    nlohmann_json::nlohmann_json
    pugixml::static
    miniz
    selfano_warnings
    selfano_sanitizers
)
selfano_enable_static_analyzers(piano_core)

# 2. MIDI & audio bridge
add_library(piano_midi STATIC
  src/midi/chord_grouper.cpp
  src/midi/midi_scheduler.cpp
  src/midi/audio_synth.cpp
  src/midi/midi_engine_common.cpp
  $<$<BOOL:${EMSCRIPTEN}>:src/midi/midi_engine_web.cpp>
  $<$<NOT:$<BOOL:${EMSCRIPTEN}>>:src/midi/midi_engine_native.cpp>
  src/midi/qwerty_mapper.cpp
)
target_include_directories(piano_midi PUBLIC
  ${CMAKE_CURRENT_SOURCE_DIR}/src
)
target_link_libraries(piano_midi
  PUBLIC
    piano_core
  PRIVATE
    $<$<NOT:$<BOOL:${EMSCRIPTEN}>>:libremidi>
    SDL3::SDL3
    selfano_warnings
    selfano_sanitizers
)
selfano_enable_static_analyzers(piano_midi)

# 3. Dear ImGui + SDL3 UI layer
add_library(piano_ui STATIC
  src/ui/font_loader.cpp
  src/ui/design_system.cpp
  src/ui/icons.cpp
  src/ui/widgets.cpp
  src/ui/staff_ink.cpp
  src/ui/staff_primitives.cpp
  src/ui/staff_renderer.cpp
  src/ui/lesson_staff_adapter.cpp
  src/ui/staff_showcase.cpp
  src/ui/virtual_piano.cpp
  src/ui/midi_device_bar.cpp
  src/ui/midi_monitor_view.cpp
  src/ui/piano_remote_overlay.cpp
  src/ui/app_shell_chrome.cpp
  src/ui/warmup_view.cpp
  src/ui/flashcard_view.cpp
  src/ui/etude_view.cpp
  src/ui/curriculum_modal.cpp
  src/ui/tier_guide_view.cpp
  src/ui/import_lesson_modal.cpp
  src/ui/lesson_brief_view.cpp
  src/ui/lesson_view.cpp
  src/ui/my_pieces_view.cpp
  src/ui/course_view.cpp
  src/ui/studio_view.cpp
  src/ui/today_runner_bar.cpp
  src/ui/onboarding_view.cpp
  src/ui/pedagogy_diagrams.cpp
  src/ui/animated_webp.cpp
  src/ui/foundations_view.cpp
  src/ui/technique_checkpoint_card.cpp
  src/ui/rhythm_tap_view.cpp
  src/ui/harmony_challenge_view.cpp
  src/ui/session_closure_modal.cpp
  src/ui/companion_view.cpp
  src/ui/srs_view.cpp
  src/ui/ear_trainer_view.cpp
  src/ui/home_dashboard.cpp
)
target_include_directories(piano_ui PUBLIC
  ${CMAKE_CURRENT_SOURCE_DIR}/src
)
target_compile_definitions(piano_ui PRIVATE
  SELFANO_SOURCE_ASSETS_DIR="${CMAKE_CURRENT_SOURCE_DIR}/assets"
)
target_link_libraries(piano_ui
  PUBLIC
    piano_core
    piano_midi
    imgui
    SDL3::SDL3
  PRIVATE
    webpdemux
    webpdecoder
    selfano_warnings
    selfano_sanitizers
)
selfano_enable_static_analyzers(piano_ui)

# 4. Application executable
add_executable(selfano
  src/main.cpp
  src/app/cli_options.cpp
  src/app/app_paths.cpp
  src/app/web_platform.cpp
  src/app/app_controller.cpp
  src/app/piano_remote_dispatcher.cpp
  src/app/profile_sync.cpp
  src/app/lesson_import_controller.cpp
)
target_include_directories(selfano PRIVATE
  ${CMAKE_CURRENT_SOURCE_DIR}/src
)
target_link_libraries(selfano
  PRIVATE
    piano_ui
    piano_midi
    piano_core
    selfano_warnings
    selfano_sanitizers
)
selfano_enable_static_analyzers(selfano)

if(NOT EMSCRIPTEN)
  add_custom_target(selfano_sync_assets ALL
    COMMAND ${CMAKE_COMMAND} -E copy_directory_if_different
      ${CMAKE_CURRENT_SOURCE_DIR}/assets
      $<TARGET_FILE_DIR:selfano>/assets
    COMMENT "Syncing assets to runtime directory"
  )
  add_dependencies(selfano selfano_sync_assets)
else()
  file(GLOB SELFANO_LESSON_FILES CONFIGURE_DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/assets/lessons/*.json")
  file(GLOB SELFANO_SIGHT_READING_FILES CONFIGURE_DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/assets/sight_reading/*.json")
  file(GLOB SELFANO_ANIM_FILES CONFIGURE_DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/assets/animations/*.webp")
  set_target_properties(selfano PROPERTIES
    SUFFIX ".html"
    LINK_DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/web/shell.html;${SELFANO_LESSON_FILES};${SELFANO_SIGHT_READING_FILES};${SELFANO_ANIM_FILES}"
  )
  target_link_options(selfano PRIVATE
    "--shell-file=${CMAKE_CURRENT_SOURCE_DIR}/web/shell.html"
    "--preload-file=${CMAKE_CURRENT_SOURCE_DIR}/assets@/assets"
    "-lidbfs.js"
    "-sFORCE_FILESYSTEM=1"
    "-sALLOW_MEMORY_GROWTH=1"
    "-sMAXIMUM_MEMORY=1gb"
    "-sEXPORTED_RUNTIME_METHODS=FS,IDBFS,UTF8ToString,stringToUTF8,lengthBytesUTF8,HEAPU8"
  )
endif()

# 5. Unit Tests
if(SELFANO_BUILD_TESTS AND NOT EMSCRIPTEN)
  list(APPEND CMAKE_MODULE_PATH ${catch2_SOURCE_DIR}/extras)
  include(CTest)
  include(Catch)

  add_executable(selfano_tests
    tests/pitch_tests.cpp
    tests/key_signature_tests.cpp
    tests/theory_tests.cpp
    tests/staff_layout_tests.cpp
    tests/staff_renderer_tests.cpp
    tests/ui_widgets_tests.cpp
    tests/animated_webp_tests.cpp
    tests/warmup_tests.cpp
    tests/flashcard_tests.cpp
    tests/etude_tests.cpp
    tests/companion_tests.cpp
    tests/srs_tests.cpp
    tests/ear_trainer_tests.cpp
    tests/profile_store_tests.cpp
    tests/journey_summary_tests.cpp
    tests/daily_plan_tests.cpp
    tests/onboarding_tests.cpp
    tests/foundations_tests.cpp
    tests/take_recorder_tests.cpp
    tests/rhythm_tap_tests.cpp
    tests/harmony_challenge_tests.cpp
    tests/piano_remote_tests.cpp
    tests/lesson_view_tests.cpp
    tests/lesson_score_tests.cpp
    tests/lesson_engine_tests.cpp
    tests/practice_transforms_tests.cpp
    tests/lesson_library_tests.cpp
    tests/theory_glossary_tests.cpp
    tests/harmonic_analyzer_tests.cpp
    tests/musicxml_importer_tests.cpp
    tests/midi_file_importer_tests.cpp
    tests/midi_tests.cpp
  )
  target_compile_definitions(selfano_tests PRIVATE
    SELFANO_SOURCE_ASSETS_DIR="${CMAKE_CURRENT_SOURCE_DIR}/assets"
  )
  target_link_libraries(selfano_tests
    PRIVATE
      piano_core
      piano_midi
      piano_ui
      miniz
      Catch2::Catch2WithMain
      selfano_warnings
      selfano_sanitizers
  )
  selfano_enable_static_analyzers(selfano_tests)
  catch_discover_tests(selfano_tests)
endif()
