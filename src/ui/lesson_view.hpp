#pragma once

#include "core/lesson_engine.hpp"
#include "core/lesson_library.hpp"
#include "core/lesson_score.hpp"
#include "core/musicxml_importer.hpp"
#include "core/pitch.hpp"
#include "core/profile_store.hpp"
#include "core/theory_glossary.hpp"

#include "midi/chord_grouper.hpp"
#include "midi/midi_scheduler.hpp"

#include "ui/curriculum_modal.hpp"
#include "ui/import_lesson_modal.hpp"
#include "ui/staff_renderer.hpp"
#include "ui/virtual_piano.hpp"

#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

struct ImFont;

namespace selfano::ui {

enum class LessonViewTab : std::uint8_t {
  Learn = 0,
  Practice = 1,
};

enum class SmokeCoachSimMode : std::uint8_t { Clean = 0, Imperfect = 1, Virtual = 2 };

struct TakeUiState {
  bool is_recording{false};
  double recording_elapsed_ms{0.0};
  std::size_t recording_note_count{0};
  bool has_active_take{false};
  bool active_take_saved{false};
  bool is_replaying_take{false};
  double replay_elapsed_ms{0.0};
  double replay_duration_ms{0.0};
  bool mini_performance_context{false};
  std::vector<core::MidiPitch> replay_active_notes{};
};

struct LessonViewActions {
  bool metronome_click{false};
  bool metronome_accent{false};
  bool trigger_demo_playback{false};
  bool stop_all_playback{false};
  bool profile_dirty{false};
  std::optional<std::string> select_lesson_id{};
  bool add_to_srs_requested{false};
  std::string add_to_srs_lesson_id{};
  std::optional<std::string> next_lesson_id{};
  bool request_import_file_dialog{false};
  std::optional<core::LessonScore> save_imported_lesson{};
  std::optional<std::string> delete_imported_lesson_id{};
  std::vector<core::LessonPlaybackNote> preview_playback_notes{};
  std::optional<std::size_t> launch_trouble_spot_index{};
  std::string hud_toast{};
  std::optional<std::pair<std::string, core::SrsRating>> completed_memory_srs_review{};
  std::optional<std::pair<std::string, std::string>> launch_seam_practice{};
  bool pull_piece_warmup{false};
  std::optional<std::pair<std::size_t, std::size_t>> pull_piece_flashcards{};
  bool pull_piece_etude{false};
  std::optional<std::string> pull_rhythm_preset{};
  std::optional<std::string> pull_harmony_preset{};
  std::optional<std::string> open_technique_checkpoint{};
  bool request_end_session{false};
  bool request_back_navigation{false};
  bool toggle_record_take{false};
  bool play_recorded_take{false};
  bool stop_recorded_take{false};
  bool compare_with_demo{false};
  bool record_again{false};
  bool keep_recorded_take{false};
  bool discard_recorded_take{false};
  bool confirm_mastery_self_check{false};
  bool decline_mastery_self_check{false};
};

class LessonView {
public:
  LessonView() = default;

  void load_lesson(const core::LessonScore& score, const core::LessonProgress& progress);
  void load_seam_practice(const core::LessonScore& seam_score, std::string next_lesson_id);
  void launch_trouble_spot_drill(const core::LessonScore& score,
                                 const core::LessonProgress& progress,
                                 const core::TroubleSpotCard& card);
  void launch_memory_recall(const core::LessonScore& score, const core::LessonProgress& progress,
                            core::MemoryFadeLevel level, std::string linked_srs_card_id = {});
  void start_practicing(core::UserProfile& profile, LessonViewActions& actions);
  void set_active_tab(LessonViewTab tab) noexcept;
  [[nodiscard]] LessonViewTab active_tab() const noexcept { return active_tab_; }
  void set_studio_tools_open(bool open) noexcept { studio_tools_open_ = open; }
  [[nodiscard]] bool studio_tools_open() const noexcept { return studio_tools_open_; }
  void set_breadcrumb_origin(std::string origin) { breadcrumb_origin_ = std::move(origin); }
  void set_suppress_back_button(bool suppress) noexcept { suppress_back_button_ = suppress; }
  [[nodiscard]] bool is_curriculum_open() const noexcept { return curriculum_modal_.is_open(); }
  [[nodiscard]] bool is_memory_recall_active() const noexcept {
    return engine_.config().memory_fade != core::MemoryFadeLevel::FullScore;
  }
  void set_take_state(TakeUiState state) { take_state_ = std::move(state); }
  void set_mastery_self_check_pending(bool pending) noexcept {
    pending_mastery_self_check_ = pending;
  }
  [[nodiscard]] bool is_mastery_self_check_pending() const noexcept {
    return pending_mastery_self_check_;
  }
  void resolve_mastery_self_check(bool mastered, core::UserProfile& profile,
                                  std::int64_t today_epoch_day, LessonViewActions& actions);
  [[nodiscard]] bool should_show_guided_record_button() const noexcept;
  void open_chapter_guide(std::uint8_t tier) noexcept {
    curriculum_modal_.open_chapter_guide(tier);
  }
  void request_open_theory_popover_index(std::size_t index) noexcept {
    pending_cli_popover_idx_ = index;
  }
  void simulate_completed_run_for_smoke(SmokeCoachSimMode mode, core::UserProfile& profile,
                                        std::int64_t today_epoch_day);
  void apply_preferences(bool metronome_enabled, bool light_paper, bool show_fingerings,
                         bool show_harmony);
  void set_revision_context(bool is_revision, std::string lesson_id = {});

  [[nodiscard]] std::size_t expected_chord_cardinality() const noexcept;
  [[nodiscard]] bool on_played_chord(const midi::PlayedChord& chord, core::UserProfile& profile,
                                     std::int64_t today_epoch_day, bool& out_chime,
                                     bool& out_just_mastered);
  void on_note_off(core::MidiPitch midi) noexcept { engine_.on_note_off(midi); }
  void on_damper_pedal(bool down, bool from_hardware) noexcept {
    engine_.on_damper_pedal(down, from_hardware);
  }

  void update(double dt_ms, double now_ms, core::UserProfile& profile, std::int64_t today_epoch_day,
              bool& out_click, bool& out_accent, bool& out_chime, bool& out_just_mastered,
              std::vector<midi::ScheduledMidiNote>& out_streamed_playback,
              double* out_tempo_ramp_delta = nullptr);

  void toggle_play_pause(bool& out_click, bool& out_accent, bool* out_stopped = nullptr);
  void toggle_demo(double now_ms, std::vector<midi::ScheduledMidiNote>& out_streamed_playback,
                   bool& out_stopped);
  void start_demo_for_smoke(double now_ms,
                            std::vector<midi::ScheduledMidiNote>& out_streamed_playback,
                            double advance_ms = 550.0);
  void stop() noexcept { engine_.stop(); }
  void reset_phrase() noexcept;
  [[nodiscard]] std::string step_phrase(int delta);
  [[nodiscard]] core::LessonHandMode cycle_hand();
  [[nodiscard]] bool toggle_loop();
  [[nodiscard]] bool toggle_accomp();
  [[nodiscard]] bool toggle_focus_loop_engraving() noexcept {
    focus_loop_engraving_ = !focus_loop_engraving_;
    return focus_loop_engraving_;
  }
  void set_focus_loop_engraving(bool enabled) noexcept { focus_loop_engraving_ = enabled; }
  void set_loop_marker(bool is_start);
  [[nodiscard]] core::LessonPracticeMode cycle_mode();
  [[nodiscard]] double adjust_bpm(double delta);
  [[nodiscard]] bool accept_coach_primary_action(const core::LessonLibrary& library,
                                                 const core::LessonProgress& progress,
                                                 LessonViewActions& actions);
  [[nodiscard]] bool toggle_metronome() noexcept {
    metronome_enabled_ = !metronome_enabled_;
    return metronome_enabled_;
  }

  void build_demo_playback(double now_ms, std::vector<midi::ScheduledMidiNote>& out) const;

  [[nodiscard]] bool is_mid_bar() const noexcept { return engine_.is_mid_bar(); }
  [[nodiscard]] std::uint32_t completed_runs() const noexcept { return engine_.completed_runs(); }
  [[nodiscard]] double last_run_accuracy() const noexcept {
    return last_run_summary_.has_value() ? last_run_summary_->accuracy : 0.0;
  }
  [[nodiscard]] std::uint32_t last_run_memory_peeks() const noexcept {
    return last_run_summary_.has_value() ? last_run_summary_->memory_peek_count : 0U;
  }
  [[nodiscard]] std::uint32_t completed_revisions() const noexcept { return completed_revisions_; }
  [[nodiscard]] bool is_post_run_coach_visible() const noexcept { return show_post_run_coach_; }
  [[nodiscard]] std::optional<std::size_t> coach_focus_bar() const noexcept {
    return coach_focus_bar_;
  }
  [[nodiscard]] std::optional<double> last_loop_accuracy() const noexcept {
    return last_loop_accuracy_;
  }
  [[nodiscard]] std::string_view last_musicality_highlight() const noexcept;

  [[nodiscard]] core::LessonEngine& mutable_engine() noexcept { return engine_; }
  [[nodiscard]] const core::LessonEngine& engine() const noexcept { return engine_; }
  [[nodiscard]] bool metronome_enabled() const noexcept { return metronome_enabled_; }
  [[nodiscard]] bool light_paper_theme() const noexcept { return light_paper_theme_; }

  [[nodiscard]] VirtualPianoHighlights
  virtual_piano_highlights(const std::array<bool, 128>& held_notes) const;

  [[nodiscard]] LessonViewActions draw(ImFont* smufl_font, ImFont* ui_font,
                                       const core::LessonLibrary& library,
                                       core::UserProfile& profile, std::int64_t today_epoch_day);

  void open_curriculum_browser() noexcept { curriculum_modal_.open(); }
  void open_my_books_tab() noexcept { curriculum_modal_.open_my_books(); }
  void request_open_settings_popover() noexcept { pending_open_settings_ = true; }
  void open_import_preview(core::MusicXmlImportResult result);
  void open_midi_import_preview(core::MusicXmlImportResult result,
                                std::vector<std::uint8_t> raw_midi, std::string source_filename);
  void open_edit_imported_lesson(const core::LessonScore& score);
  void set_import_error(std::string message);
  [[nodiscard]] std::string& mutable_import_error() noexcept {
    return import_modal_.mutable_error();
  }
  [[nodiscard]] bool is_import_modal_open() const noexcept { return import_modal_.is_open(); }
  [[nodiscard]] std::optional<core::LessonScore> draw_import_modal() {
    return import_modal_.draw();
  }

private:
  void finalize_completed_run(core::UserProfile& profile, std::int64_t today_epoch_day,
                              bool& out_chime, bool& out_just_mastered);
  void draw_top_strip(const core::LessonLibrary& library, const core::LessonProgress& prog,
                      core::UserProfile& profile, std::int64_t today_epoch_day,
                      LessonViewActions& actions, bool& out_open_settings);
  void draw_guided_header(core::UserProfile& profile, LessonViewActions& actions);
  void draw_guided_prompt(LessonViewActions& actions);
  void draw_listen_back_bar(LessonViewActions& actions);
  void draw_mastery_self_check(core::UserProfile& profile, std::int64_t today_epoch_day,
                               LessonViewActions& actions);
  [[nodiscard]] std::string guided_instruction_text() const;
  void draw_practice_settings(const core::LessonProgress& prog, LessonViewActions& actions);
  void draw_practice_prompt(const core::LessonProgress& prog, LessonViewActions& actions,
                            bool& out_open_settings);
  [[nodiscard]] std::string passage_label() const;
  void draw_result(const core::LessonLibrary& library, const core::LessonProgress& progress,
                   core::UserProfile& profile, std::int64_t today_epoch_day,
                   LessonViewActions& actions);
  void draw_review_enrollment(const core::LessonProgress& progress,
                              LessonViewActions& actions) const;
  void draw_staff_systems(ImFont* smufl_font, ImFont* ui_font,
                          std::vector<StaffHarmonicHitbox>& out_hitboxes) const;
  void draw_focus_breadcrumb(LessonViewActions& actions);
  void draw_bar_heatmap_strip(const core::LessonProgress& prog, const core::UserProfile& profile,
                              LessonViewActions& actions);
  void draw_pull_lenses_strip(const core::UserProfile& profile, LessonViewActions& actions);
  void draw_harmony_popover(LessonViewActions& actions);

  core::LessonEngine engine_{};
  bool metronome_enabled_{true};
  bool light_paper_theme_{true};
  bool show_fingerings_{true};
  bool show_harmony_{true};
  bool studio_tools_open_{false};
  bool suppress_back_button_{false};
  std::string breadcrumb_origin_{"Course"};
  LessonViewTab active_tab_{LessonViewTab::Practice};
  CurriculumModal curriculum_modal_{};
  ImportLessonModal import_modal_{};
  bool just_mastered_banner_{false};
  bool is_revision_mode_{false};
  std::string revision_lesson_id_{};
  std::uint32_t completed_revisions_{0};
  std::optional<core::HarmonyExplanation> active_harmony_explanation_{};
  float popover_anchor_x_{0.0f};
  float popover_anchor_y_{0.0f};
  float settings_anchor_x_{0.0f};
  float settings_anchor_y_{0.0f};
  bool has_settings_anchor_{false};
  std::optional<std::size_t> pending_cli_popover_idx_{};
  std::optional<core::LessonRunSummary> last_run_summary_{};
  bool show_post_run_coach_{false};
  std::optional<std::size_t> coach_focus_bar_{};
  std::optional<double> last_loop_accuracy_{};
  bool trouble_spot_saved_for_run_{false};
  std::string linked_srs_card_id_{};
  std::optional<std::pair<std::string, core::SrsRating>> pending_memory_srs_review_{};
  bool pending_open_settings_{false};
  std::optional<std::string> seam_next_lesson_id_{};
  float midi_idle_sec_{10.0f};
  float dock_alpha_{1.0f};
  bool dock_hovered_{false};
  bool focus_loop_engraving_{false};
  bool heatmap_dragging_{false};
  std::size_t heatmap_drag_start_bar_{0};
  std::size_t heatmap_drag_cur_bar_{0};
  float wait_stall_sec_{0.0f};
  std::size_t last_stall_target_idx_{0};
  TakeUiState take_state_{};
  bool pending_mastery_self_check_{false};
  int comfort_check_choice_{0}; // 0=unanswered, 1=relaxed, 2=tense
};

} // namespace selfano::ui
