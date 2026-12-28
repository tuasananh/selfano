#include "core/autopilot.hpp"
#include "core/lesson_engine.hpp"
#include "core/lesson_score.hpp"
#include "core/midi_file_importer.hpp"
#include "core/musicxml_importer.hpp"
#include "core/take_recorder.hpp"

#include "ui/studio_view.hpp"

#include "app/app_controller.hpp"
#include "app/app_paths.hpp"
#include "app/cli_options.hpp"
#include "app/web_platform.hpp"

#include <algorithm>
#include <cctype>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <ios>
#include <mutex>
#include <string>
#include <string_view>
#include <system_error>
#include <utility>
#include <vector>

namespace selfano::app {

namespace {

[[nodiscard]] bool has_mxl_zip_extension(std::string_view filename) noexcept {
  if (filename.size() < 4U) {
    return false;
  }
  const std::string_view tail = filename.substr(filename.size() - 4U);
  return tail[0] == '.' && std::tolower(static_cast<unsigned char>(tail[1])) == 'm' &&
         std::tolower(static_cast<unsigned char>(tail[2])) == 'x' &&
         std::tolower(static_cast<unsigned char>(tail[3])) == 'l';
}

} // namespace

bool AppController::select_active_lesson(std::string_view lesson_id, double now_ms, bool persist,
                                         bool update_active_profile_id,
                                         bool preserve_controls_state) {
  const auto* score = lesson_library_.find_lesson(lesson_id);
  if (score == nullptr) {
    return false;
  }
  const bool prev_controls = lesson_view_.studio_tools_open();
  if (update_active_profile_id) {
    profile_.active_lesson_id = score->meta.id;
  }
  const auto prog_it = profile_.lesson_progress.find(score->meta.id);
  lesson_view_.load_lesson(
      *score, prog_it == profile_.lesson_progress.end() ? core::LessonProgress{} : prog_it->second);
  lesson_view_.set_studio_tools_open(
      preserve_controls_state
          ? prev_controls
          : (score->meta.is_imported ? profile_.preferences.my_pieces_studio_tools : false));
  lesson_view_.set_breadcrumb_origin(score->meta.is_imported ? "Studio" : "Course");
  lesson_return_target_ = score->meta.is_imported ? LessonReturnTarget::StudioMyPieces
                                                  : LessonReturnTarget::CourseRoadmap;
  lesson_view_.set_suppress_back_button(false);
  lesson_view_.set_revision_context(false);
  capture_lesson_session_baseline(now_ms);
  if (persist && !score->meta.is_imported && score->meta.tier > 0U &&
      active_technique_checkpoint_id_.empty()) {
    const std::string cp_id = core::recommended_checkpoint_for_score(*score);
    if (!cp_id.empty() && std::ranges::find(profile_.journey.seen_technique_checkpoints, cp_id) ==
                              profile_.journey.seen_technique_checkpoints.end()) {
      active_technique_checkpoint_id_ = cp_id;
    }
  }
  if (persist) {
    persist_profile_now();
  }
  return true;
}

void AppController::save_and_activate_imported_lesson(const core::LessonScore& score,
                                                      double now_ms) {
#ifdef __EMSCRIPTEN__
  if (!idbfs_hydrated_) {
    show_hud_toast("Storage still loading — try saving again in a moment", now_ms);
    return;
  }
#endif
  const auto saved = lesson_library_.save_imported_lesson(imported_lessons_dir_, score);
  if (!saved.has_value()) {
    lesson_view_.mutable_import_error() = saved.error();
    show_hud_toast("Import error: " + saved.error(), now_ms);
    return;
  }
  idbfs_sync_to_disk();
  if (std::ranges::find(profile_.imported_lesson_ids, score.meta.id) ==
      profile_.imported_lesson_ids.end()) {
    profile_.imported_lesson_ids.push_back(score.meta.id);
  }
  today_session_.active = false;
  (void)select_active_lesson(score.meta.id, now_ms, true);
  free_stage_ = core::AutopilotStage::Stage3Lessons;
  app_mode_ = AppMode::FreePractice;
  show_hud_toast("Saved to My Pieces: " + score.meta.title, now_ms);
}

void AppController::delete_imported_lesson(std::string_view lesson_id, double now_ms) {
#ifdef __EMSCRIPTEN__
  if (!idbfs_hydrated_) {
    show_hud_toast("Storage still loading — try deleting again in a moment", now_ms);
    return;
  }
#endif
  const auto del = lesson_library_.delete_imported_lesson_file(imported_lessons_dir_, lesson_id);
  if (!del.has_value()) {
    lesson_view_.mutable_import_error() = del.error();
    show_hud_toast("Delete error: " + del.error(), now_ms);
    return;
  }
  std::error_code ec;
  std::filesystem::remove(takes_dir_ / core::sanitize_take_filename(lesson_id), ec);
  idbfs_sync_to_disk();
  if (active_take_.has_value() && active_take_->lesson_id == lesson_id) {
    stop_take_replay(now_ms);
    active_take_.reset();
    active_take_saved_ = false;
  }
  std::erase(profile_.imported_lesson_ids, lesson_id);
  profile_.lesson_progress.erase(std::string(lesson_id));
  if (profile_.active_lesson_id == lesson_id) {
    if (!select_active_lesson("t1_01", now_ms, false) &&
        !lesson_library_.built_in_lessons().empty()) {
      (void)select_active_lesson(lesson_library_.built_in_lessons().front()->meta.id, now_ms,
                                 false);
    }
  }
  persist_profile_now();
  show_hud_toast("Removed from My Pieces", now_ms);
}

void SDLCALL AppController::on_open_file_dialog(void* userdata, const char* const* filelist,
                                                int filter) {
  (void)filter;
  auto* ctx = static_cast<AppController*>(userdata);
  if (ctx == nullptr) {
    return;
  }
  std::scoped_lock lock(ctx->import_dialog_mutex_);
  if (filelist == nullptr) {
    ctx->pending_import_error_ = SDL_GetError();
    return;
  }
  if (*filelist != nullptr) {
    ctx->pending_import_paths_.emplace_back(*filelist);
  }
}

void AppController::request_musicxml_file_dialog() {
#ifdef __EMSCRIPTEN__
  web_open_file_picker();
#else
  static const SDL_DialogFileFilter kFilters[] = {
      {.name = "Scores & MIDI (.mxl, .musicxml, .mid)", .pattern = "musicxml;xml;mxl;mid;midi"},
      {.name = "All Files", .pattern = "*"},
  };
  SDL_ShowOpenFileDialog(on_open_file_dialog, this, window_, kFilters, 2, nullptr, false);
#endif
}

bool AppController::handle_imported_file_path(const std::filesystem::path& path, double now_ms,
                                              bool auto_save_immediate) {
  auto report_import_err = [&](const std::string& msg) {
    lesson_view_.mutable_import_error() = msg;
    if (app_mode_ == AppMode::FreePractice && free_stage_ == core::AutopilotStage::Stage3Lessons) {
      lesson_view_.set_import_error(msg);
    } else {
      studio_view_.set_sub_tab(ui::StudioSubTab::MyPieces);
      app_mode_ = AppMode::Studio;
      show_hud_toast("Import failed — check error card in My Pieces", now_ms);
    }
  };

  if (has_midi_extension(path.filename().string())) {
    std::ifstream in(path, std::ios::binary | std::ios::ate);
    if (!in.is_open()) {
      report_import_err("Unable to open MIDI file: " + path.string());
      return false;
    }
    const auto sz = in.tellg();
    if (sz <= 0 || static_cast<std::size_t>(sz) > core::kMaxMidiFileBytes) {
      report_import_err("MIDI file is empty or exceeds 8 MiB limit.");
      return false;
    }
    in.seekg(0, std::ios::beg);
    std::vector<std::uint8_t> raw_bytes(static_cast<std::size_t>(sz));
    if (!in.read(reinterpret_cast<char*>(raw_bytes.data()), static_cast<std::streamsize>(sz))) {
      report_import_err("Failed reading MIDI file: " + path.string());
      return false;
    }
    core::MidiImportOptions opts{};
    if (path.has_stem()) {
      opts.fallback_title = path.stem().string();
    }
    auto res = core::import_midi_bytes(raw_bytes, std::move(opts));
    if (!res.has_value()) {
      report_import_err(res.error());
      return false;
    }
    res->score.meta.source_filename = path.filename().string();
    if (auto_save_immediate) {
      save_and_activate_imported_lesson(res->score, now_ms);
    } else {
      lesson_view_.open_midi_import_preview(std::move(*res), std::move(raw_bytes),
                                            path.filename().string());
    }
    return true;
  }

  const auto res = core::import_musicxml_file(path);
  if (!res.has_value()) {
    report_import_err(res.error());
    return false;
  }
  if (auto_save_immediate) {
    save_and_activate_imported_lesson(res->score, now_ms);
  } else {
    lesson_view_.open_import_preview(*res);
  }
  return true;
}

void AppController::drain_pending_imports(double now_ms) {
  std::vector<std::string> paths;
  std::string dlg_err;
  {
    std::scoped_lock lock(import_dialog_mutex_);
    paths.swap(pending_import_paths_);
    dlg_err.swap(pending_import_error_);
  }
  auto report_import_err = [&](const std::string& msg) {
    lesson_view_.mutable_import_error() = msg;
    if (app_mode_ == AppMode::FreePractice && free_stage_ == core::AutopilotStage::Stage3Lessons) {
      lesson_view_.set_import_error(msg);
    } else {
      studio_view_.set_sub_tab(ui::StudioSubTab::MyPieces);
      app_mode_ = AppMode::Studio;
      show_hud_toast("Import failed — check error card in My Pieces", now_ms);
    }
  };
  if (!dlg_err.empty()) {
    report_import_err("File dialog error: " + dlg_err);
  }
  for (const auto& p : paths) {
    handle_imported_file_path(std::filesystem::path(p), now_ms, false);
  }

  for (const auto& item : drain_web_imported_files()) {
    const std::filesystem::path fp(item.filename);
    if (item.bytes.empty()) {
      report_import_err("Imported file '" + item.filename + "' is empty.");
      continue;
    }
    if (core::is_midi_file_bytes(item.bytes) || has_midi_extension(item.filename)) {
      core::MidiImportOptions mopts{};
      if (fp.has_stem()) {
        mopts.fallback_title = fp.stem().string();
      }
      auto res = core::import_midi_bytes(item.bytes, std::move(mopts));
      if (!res.has_value()) {
        report_import_err(res.error());
      } else {
        res->score.meta.source_filename = fp.filename().string();
        lesson_view_.open_midi_import_preview(std::move(*res), item.bytes, fp.filename().string());
      }
      continue;
    }

    core::MusicXmlImportOptions opts{};
    if (fp.has_stem()) {
      opts.fallback_title = fp.stem().string();
    }
    const bool treat_as_mxl_zip =
        core::is_mxl_zip_bytes(item.bytes) || has_mxl_zip_extension(item.filename);
    auto res = treat_as_mxl_zip
                   ? core::import_mxl_bytes(item.bytes, opts)
                   : core::import_musicxml_string(
                         std::string_view(reinterpret_cast<const char*>(item.bytes.data()),
                                          item.bytes.size()),
                         opts);
    if (!res.has_value()) {
      report_import_err(res.error());
    } else {
      res->score.meta.source_filename = fp.filename().string();
      lesson_view_.open_import_preview(*res);
    }
  }
}

} // namespace selfano::app
