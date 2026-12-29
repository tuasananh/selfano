#include "core/onboarding.hpp"

#include "core/daily_plan.hpp"
#include "core/etude_engine.hpp"
#include "core/foundations_engine.hpp"
#include "core/lesson_library.hpp"
#include "core/pitch.hpp"
#include "core/profile_store.hpp"

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <format>
#include <set>
#include <span>
#include <string>
#include <utility>
#include <vector>

namespace selfano::core {

namespace {

[[nodiscard]] bool matches_exact_midi_set(std::span<const MidiPitch> played,
                                          const std::vector<MidiPitch>& expected) {
  std::vector<MidiPitch> a(played.begin(), played.end());
  std::vector<MidiPitch> b = expected;
  std::ranges::sort(a);
  a.erase(std::ranges::unique(a).begin(), a.end());
  std::ranges::sort(b);
  b.erase(std::ranges::unique(b).begin(), b.end());
  return a == b;
}

[[nodiscard]] bool matches_pitch_class_chord(std::span<const MidiPitch> played,
                                             const std::vector<int>& required_pcs,
                                             const std::vector<int>& optional_pcs) {
  if (required_pcs.empty() || played.empty()) {
    return false;
  }
  std::set<int> pcs;
  for (const MidiPitch m : played) {
    pcs.insert(static_cast<int>(m) % 12);
  }
  for (const int req : required_pcs) {
    if (!pcs.contains(req)) {
      return false;
    }
  }
  for (const int p : pcs) {
    const bool in_req = std::ranges::find(required_pcs, p) != required_pcs.end();
    const bool in_opt = std::ranges::find(optional_pcs, p) != optional_pcs.end();
    if (!in_req && !in_opt) {
      return false;
    }
  }
  return true;
}

} // namespace

OnboardingEngine::OnboardingEngine()
    : reading_prompts_{
          OnboardingReadingPrompt{
              .label = "Treble Landmark G4", .expected_midi = {67}, .bass_clef = false},
          OnboardingReadingPrompt{
              .label = "Middle C (C4)", .expected_midi = {60}, .bass_clef = false},
          OnboardingReadingPrompt{
              .label = "Bass Landmark F3", .expected_midi = {53}, .bass_clef = true},
          OnboardingReadingPrompt{
              .label = "Step above C4 (D4)", .expected_midi = {62}, .bass_clef = false},
          OnboardingReadingPrompt{
              .label = "Harmonic 3rd (C4 + E4)", .expected_midi = {60, 64}, .bass_clef = false},
          OnboardingReadingPrompt{
              .label = "Harmonic 5th (C4 + G4)", .expected_midi = {60, 67}, .bass_clef = false},
          OnboardingReadingPrompt{
              .label = "C Major Triad", .expected_midi = {60, 64, 67}, .bass_clef = false},
          OnboardingReadingPrompt{
              .label = "A Minor Triad", .expected_midi = {57, 60, 64}, .bass_clef = false},
          OnboardingReadingPrompt{
              .label = "Treble Ledger Line A5", .expected_midi = {81}, .bass_clef = false},
          OnboardingReadingPrompt{
              .label = "Key of G Major (F#4)", .expected_midi = {66}, .bass_clef = false},
      },
      // Snippet A: Tier 2 Alberti LH + simple RH melody (8 Wait steps)
      snippet_a_{
          OnboardingSnippetStep{.label = "C3 + E4", .expected_midi = {48, 64}, .bass_clef = false},
          OnboardingSnippetStep{.label = "G3", .expected_midi = {55}, .bass_clef = true},
          OnboardingSnippetStep{.label = "E3 + G4", .expected_midi = {52, 67}, .bass_clef = false},
          OnboardingSnippetStep{.label = "G3", .expected_midi = {55}, .bass_clef = true},
          OnboardingSnippetStep{.label = "F3 + A4", .expected_midi = {53, 69}, .bass_clef = false},
          OnboardingSnippetStep{.label = "C4", .expected_midi = {60}, .bass_clef = true},
          OnboardingSnippetStep{.label = "G3 + B4", .expected_midi = {55, 71}, .bass_clef = false},
          OnboardingSnippetStep{.label = "C3 + C5", .expected_midi = {48, 72}, .bass_clef = false},
      },
      // Snippet B: Tier 4 hands-independent two-voice phrase (8 Wait steps)
      snippet_b_{
          OnboardingSnippetStep{.label = "A2 + A4", .expected_midi = {45, 69}, .bass_clef = false},
          OnboardingSnippetStep{.label = "E3 + C5", .expected_midi = {52, 72}, .bass_clef = false},
          OnboardingSnippetStep{.label = "C3 + B4", .expected_midi = {48, 71}, .bass_clef = false},
          OnboardingSnippetStep{.label = "E3 + A4", .expected_midi = {52, 69}, .bass_clef = false},
          OnboardingSnippetStep{
              .label = "D3 + F4 + A4", .expected_midi = {50, 65, 69}, .bass_clef = false},
          OnboardingSnippetStep{
              .label = "E3 + G#4 + B4", .expected_midi = {52, 68, 71}, .bass_clef = false},
          OnboardingSnippetStep{.label = "F3 + A4", .expected_midi = {53, 69}, .bass_clef = false},
          OnboardingSnippetStep{
              .label = "A2 + E4 + A4", .expected_midi = {45, 64, 69}, .bass_clef = false},
      },
      // Snippet C: Tier 7/8 Romantic voicing & wide bass harmony (8 Wait steps)
      snippet_c_{
          OnboardingSnippetStep{
              .label = "D3 + F#4 + A4 + D5", .expected_midi = {50, 66, 69, 74}, .bass_clef = false},
          OnboardingSnippetStep{.label = "A3 + C#5", .expected_midi = {57, 73}, .bass_clef = false},
          OnboardingSnippetStep{
              .label = "B2 + F#4 + B4", .expected_midi = {47, 66, 71}, .bass_clef = false},
          OnboardingSnippetStep{.label = "F#3 + D5", .expected_midi = {54, 74}, .bass_clef = false},
          OnboardingSnippetStep{
              .label = "G2 + B3 + G4 + B4", .expected_midi = {43, 59, 67, 71}, .bass_clef = false},
          OnboardingSnippetStep{
              .label = "A2 + G4 + C#5", .expected_midi = {45, 67, 73}, .bass_clef = false},
          OnboardingSnippetStep{
              .label = "A2 + E4 + G4 + C#5", .expected_midi = {45, 64, 67, 73}, .bass_clef = false},
          OnboardingSnippetStep{
              .label = "D3 + F#4 + A4 + D5", .expected_midi = {50, 66, 69, 74}, .bass_clef = false},
      },
      // Check 3: Basic Chords (G7 requires root+3rd+7th: G, B, F with optional 5th D)
      chord_prompts_{
          OnboardingChordPrompt{.symbol = "C",
                                .hint = "C Major (C - E - G, any inversion)",
                                .required_pcs = {0, 4, 7},
                                .optional_pcs = {}},
          OnboardingChordPrompt{.symbol = "Am",
                                .hint = "A Minor (A - C - E, any inversion)",
                                .required_pcs = {9, 0, 4},
                                .optional_pcs = {}},
          OnboardingChordPrompt{.symbol = "G7",
                                .hint = "G Dominant 7th (G - B - F, D optional)",
                                .required_pcs = {7, 11, 5},
                                .optional_pcs = {2}},
      },
      refresher_options_{{
          BasicsRefresherOption{.id = "u0_01", .label = "Posture, bench height & eyes-up feel"},
          BasicsRefresherOption{.id = "u0_02", .label = "Reading by landmarks (G4, C4, F3)"},
          BasicsRefresherOption{.id = "u0_03", .label = "Counting rhythms & steady pulse"},
          BasicsRefresherOption{.id = "u0_04", .label = "Sharps, flats & key signatures"},
          BasicsRefresherOption{.id = "u0_05", .label = "Finger legato, staccato & soft/loud tone"},
          BasicsRefresherOption{.id = "u0_06", .label = "First chords & clean sustain pedal"},
      }} {
  reset();
}

void OnboardingEngine::reset() {
  screen_ = OnboardingScreen::MeetYourPiano;
  path_ = OnboardingPath::Undecided;
  checkin_stage_ = CheckInStage::ReadingSpeed;
  handshake_ = OnboardingHandshakeState{};
  snapshot_ = PlacementSnapshot{};
  reading_idx_ = 0U;
  prompt_start_ms_ = 0.0;
  reading_hits_ = 0;
  reading_rts_ms_.clear();
  snippet_idx_ = 0;
  snippet_step_idx_ = 0U;
  snippet_hits_ = 0;
  snippet_misses_ = 0;
  chord_idx_ = 0U;
  chord_hits_ = 0;
  selected_refreshers_.fill(false);
  rebuild_snapshot_text();
}

void OnboardingEngine::jump_to_screen(OnboardingScreen screen, double now_ms) {
  screen_ = screen;
  if (screen == OnboardingScreen::BenchCheckIn) {
    path_ = OnboardingPath::PlayedBefore;
    checkin_stage_ = CheckInStage::ReadingSpeed;
    reading_idx_ = 0U;
    reading_hits_ = 0;
    reading_rts_ms_.clear();
    prompt_start_ms_ = now_ms;
    snippet_idx_ = 0;
    snippet_step_idx_ = 0U;
    snippet_hits_ = 0;
    snippet_misses_ = 0;
    chord_idx_ = 0U;
    chord_hits_ = 0;
  }
  rebuild_snapshot_text();
}

void OnboardingEngine::on_midi_note(MidiPitch midi, bool from_hardware) noexcept {
  (void)from_hardware;
  handshake_.midi_key_seen = true;
  handshake_.last_midi_note = midi;
}

void OnboardingEngine::on_sustain_pedal(bool down) noexcept {
  if (down) {
    handshake_.pedal_seen = true;
  }
}

void OnboardingEngine::confirm_audio_heard() noexcept {
  handshake_.audio_confirmed = true;
}

void OnboardingEngine::choose_virtual_fallback() noexcept {
  handshake_.using_virtual_fallback = true;
  screen_ = OnboardingScreen::StartingPoint;
}

void OnboardingEngine::advance_from_handshake() noexcept {
  screen_ = OnboardingScreen::StartingPoint;
}

void OnboardingEngine::choose_brand_new() {
  path_ = OnboardingPath::BrandNew;
  snapshot_.reading_level = 1;
  snapshot_.course_tier = 0;
  snapshot_.harmony_level = 1;
  snapshot_.starting_lesson_id = default_lesson_id_for_tier(0);
  selected_refreshers_.fill(false);
  rebuild_snapshot_text();
  screen_ = OnboardingScreen::PlanReady;
}

void OnboardingEngine::choose_played_before(double now_ms) {
  path_ = OnboardingPath::PlayedBefore;
  checkin_stage_ = CheckInStage::ReadingSpeed;
  reading_idx_ = 0U;
  reading_hits_ = 0;
  reading_rts_ms_.clear();
  prompt_start_ms_ = now_ms;
  snippet_idx_ = 0;
  snippet_step_idx_ = 0U;
  snippet_hits_ = 0;
  snippet_misses_ = 0;
  chord_idx_ = 0U;
  chord_hits_ = 0;
  screen_ = OnboardingScreen::BenchCheckIn;
}

void OnboardingEngine::choose_manual_skip() {
  path_ = OnboardingPath::ManualPick;
  snapshot_.reading_level = 1;
  snapshot_.course_tier = 1;
  snapshot_.harmony_level = 1;
  snapshot_.starting_lesson_id = default_lesson_id_for_tier(1);
  rebuild_snapshot_text();
  screen_ = OnboardingScreen::PlanReady;
}

bool OnboardingEngine::submit_reading_notes(std::span<const MidiPitch> notes, double now_ms) {
  if (screen_ != OnboardingScreen::BenchCheckIn || checkin_stage_ != CheckInStage::ReadingSpeed ||
      reading_idx_ >= reading_prompts_.size()) {
    return false;
  }
  const bool matched = matches_exact_midi_set(notes, reading_prompts_[reading_idx_].expected_midi);
  const double elapsed = std::max(50.0, now_ms - prompt_start_ms_);
  if (matched) {
    ++reading_hits_;
    reading_rts_ms_.push_back(elapsed);
  }
  ++reading_idx_;
  prompt_start_ms_ = now_ms;
  if (reading_idx_ >= reading_prompts_.size()) {
    finish_reading_check();
  }
  return matched;
}

void OnboardingEngine::skip_reading_prompt(double now_ms) {
  if (screen_ != OnboardingScreen::BenchCheckIn || checkin_stage_ != CheckInStage::ReadingSpeed ||
      reading_idx_ >= reading_prompts_.size()) {
    return;
  }
  ++reading_idx_;
  prompt_start_ms_ = now_ms;
  if (reading_idx_ >= reading_prompts_.size()) {
    finish_reading_check();
  }
}

void OnboardingEngine::finish_reading_check() {
  const double total = static_cast<double>(std::max<std::size_t>(1U, reading_prompts_.size()));
  const double acc = static_cast<double>(reading_hits_) / total;
  double median_rt = 3000.0;
  if (!reading_rts_ms_.empty()) {
    auto sorted = reading_rts_ms_;
    std::ranges::sort(sorted);
    const std::size_t mid = sorted.size() / 2U;
    median_rt = (sorted.size() % 2U == 1U) ? sorted[mid] : 0.5 * (sorted[mid - 1U] + sorted[mid]);
  }
  snapshot_.reading_accuracy = acc;
  snapshot_.reading_median_rt_ms = median_rt;
  if (acc < 0.80 || median_rt > 1800.0) {
    snapshot_.reading_level = 1;
  } else if (acc >= 0.90 && median_rt < 900.0) {
    snapshot_.reading_level = 5;
  } else if (acc >= 0.90 && median_rt < 1300.0) {
    snapshot_.reading_level = 4;
  } else if (acc >= 0.85 && median_rt < 1600.0) {
    snapshot_.reading_level = 3;
  } else {
    snapshot_.reading_level = 2;
  }

  checkin_stage_ = CheckInStage::PlayingFeel;
  snippet_idx_ = 0;
  snippet_step_idx_ = 0U;
  snippet_hits_ = 0;
  snippet_misses_ = 0;
}

bool OnboardingEngine::submit_snippet_notes(std::span<const MidiPitch> notes) {
  if (screen_ != OnboardingScreen::BenchCheckIn || checkin_stage_ != CheckInStage::PlayingFeel) {
    return false;
  }
  const auto& snip = current_snippet();
  if (snippet_step_idx_ >= snip.size()) {
    return false;
  }
  const bool matched = matches_exact_midi_set(notes, snip[snippet_step_idx_].expected_midi);
  if (matched) {
    ++snippet_hits_;
    ++snippet_step_idx_;
    if (snippet_step_idx_ >= snip.size()) {
      finish_current_snippet();
    }
  } else {
    ++snippet_misses_;
  }
  return matched;
}

void OnboardingEngine::finish_current_snippet() {
  const int total = std::max(1, snippet_hits_ + snippet_misses_);
  const double acc = static_cast<double>(snippet_hits_) / static_cast<double>(total);
  if (snippet_idx_ == 0) {
    if (acc >= 0.85) {
      snippet_idx_ = 1;
      snippet_step_idx_ = 0U;
      snippet_hits_ = 0;
      snippet_misses_ = 0;
      return;
    }
    snapshot_.course_tier = (snapshot_.reading_accuracy < 0.50 && acc < 0.70) ? 0 : 1;
  } else if (snippet_idx_ == 1) {
    if (acc >= 0.90) {
      snippet_idx_ = 2;
      snippet_step_idx_ = 0U;
      snippet_hits_ = 0;
      snippet_misses_ = 0;
      return;
    }
    snapshot_.course_tier = (acc >= 0.85) ? 5 : 3;
  } else {
    snapshot_.course_tier = (acc >= 0.95) ? 8 : (acc >= 0.85 ? 7 : 6);
  }
  snapshot_.starting_lesson_id = default_lesson_id_for_tier(snapshot_.course_tier);
  checkin_stage_ = CheckInStage::BasicChords;
  chord_idx_ = 0U;
  chord_hits_ = 0;
}

void OnboardingEngine::mark_snippet_feels_hard() {
  if (screen_ != OnboardingScreen::BenchCheckIn || checkin_stage_ != CheckInStage::PlayingFeel) {
    return;
  }
  if (snippet_idx_ == 0) {
    snapshot_.course_tier = (snapshot_.reading_accuracy < 0.50) ? 0 : 1;
  } else if (snippet_idx_ == 1) {
    snapshot_.course_tier = 3;
  } else {
    snapshot_.course_tier = 5;
  }
  snapshot_.starting_lesson_id = default_lesson_id_for_tier(snapshot_.course_tier);
  checkin_stage_ = CheckInStage::BasicChords;
  chord_idx_ = 0U;
  chord_hits_ = 0;
}

bool OnboardingEngine::submit_chord_notes(std::span<const MidiPitch> notes) {
  if (screen_ != OnboardingScreen::BenchCheckIn || checkin_stage_ != CheckInStage::BasicChords ||
      chord_idx_ >= chord_prompts_.size()) {
    return false;
  }
  const bool matched = matches_pitch_class_chord(notes, chord_prompts_[chord_idx_].required_pcs,
                                                 chord_prompts_[chord_idx_].optional_pcs);
  if (matched) {
    ++chord_hits_;
  }
  ++chord_idx_;
  if (chord_idx_ >= chord_prompts_.size()) {
    finish_chords_check();
  }
  return matched;
}

void OnboardingEngine::skip_chord_prompt() {
  if (screen_ != OnboardingScreen::BenchCheckIn || checkin_stage_ != CheckInStage::BasicChords ||
      chord_idx_ >= chord_prompts_.size()) {
    return;
  }
  ++chord_idx_;
  if (chord_idx_ >= chord_prompts_.size()) {
    finish_chords_check();
  }
}

void OnboardingEngine::finish_chords_check() {
  snapshot_.chords_correct = chord_hits_;
  snapshot_.harmony_level = (chord_hits_ >= 2) ? 2 : 1;
  checkin_stage_ = CheckInStage::BasicsChecklist;
}

void OnboardingEngine::toggle_refresher(std::size_t index) noexcept {
  if (index < selected_refreshers_.size()) {
    selected_refreshers_[index] = !selected_refreshers_[index];
  }
}

void OnboardingEngine::finish_checklist() {
  rebuild_snapshot_text();
  screen_ = OnboardingScreen::PlanReady;
}

void OnboardingEngine::skip_whole_checkin() {
  if (snapshot_.starting_lesson_id.empty()) {
    snapshot_.starting_lesson_id = default_lesson_id_for_tier(snapshot_.course_tier);
  }
  rebuild_snapshot_text();
  screen_ = OnboardingScreen::PlanReady;
}

void OnboardingEngine::set_daily_budget(int minutes) noexcept {
  snapshot_.daily_budget_minutes = normalize_daily_budget_minutes(minutes);
}

void OnboardingEngine::nudge_reading_level(int delta) {
  snapshot_.reading_level = std::clamp(snapshot_.reading_level + delta, 1, 5);
  rebuild_snapshot_text();
}

void OnboardingEngine::nudge_course_tier(int delta) {
  snapshot_.course_tier = std::clamp(snapshot_.course_tier + delta, 0, 10);
  snapshot_.starting_lesson_id = default_lesson_id_for_tier(snapshot_.course_tier);
  rebuild_snapshot_text();
}

void OnboardingEngine::apply_to_profile(UserProfile& profile, const LessonLibrary* library) const {
  profile.onboarding.completed = true;
  profile.onboarding.is_beginner_path = (path_ == OnboardingPath::BrandNew);
  profile.onboarding.reading_level = std::clamp(snapshot_.reading_level, 1, 5);
  profile.onboarding.harmony_level = std::clamp(snapshot_.harmony_level, 1, 3);
  profile.onboarding.pinned_refresher_ids.clear();
  for (std::size_t i = 0; i < refresher_options_.size(); ++i) {
    if (selected_refreshers_[i]) {
      profile.onboarding.pinned_refresher_ids.push_back(refresher_options_[i].id);
    }
  }
  profile.preferences.daily_budget_minutes =
      normalize_daily_budget_minutes(snapshot_.daily_budget_minutes);
  profile.preferences.etude_level = etude_level_for_reading_level(profile.onboarding.reading_level);
  profile.preferences.hand_mode = (profile.onboarding.reading_level <= 1)
                                      ? EtudeHandMode::RightHand
                                      : EtudeHandMode::EasyHandsTogether;
  profile.preferences.flashcard_level =
      flashcard_level_for_reading_level(profile.onboarding.reading_level);

  std::string target_id = snapshot_.starting_lesson_id;
  const bool is_unit0_target =
      (snapshot_.course_tier == 0) || parse_foundation_lesson_id(target_id).has_value();
  if (library != nullptr && !is_unit0_target) {
    if (library->find_lesson(target_id) == nullptr) {
      const auto tier_lessons =
          library->lessons_in_tier(static_cast<std::uint8_t>(snapshot_.course_tier));
      if (!tier_lessons.empty()) {
        target_id = tier_lessons.front()->meta.id;
      } else if (!library->built_in_lessons().empty()) {
        target_id = library->built_in_lessons().front()->meta.id;
      }
    }
  }
  if (!target_id.empty()) {
    profile.active_lesson_id = std::move(target_id);
  }
}

const OnboardingReadingPrompt& OnboardingEngine::current_reading_prompt() const noexcept {
  const std::size_t idx = std::min(reading_idx_, reading_prompts_.size() - 1U);
  return reading_prompts_[idx];
}

const std::vector<OnboardingSnippetStep>& OnboardingEngine::current_snippet() const noexcept {
  if (snippet_idx_ == 0) {
    return snippet_a_;
  }
  if (snippet_idx_ == 1) {
    return snippet_b_;
  }
  return snippet_c_;
}

const OnboardingChordPrompt& OnboardingEngine::current_chord_prompt() const noexcept {
  const std::size_t idx = std::min(chord_idx_, chord_prompts_.size() - 1U);
  return chord_prompts_[idx];
}

std::size_t OnboardingEngine::expected_chord_cardinality() const noexcept {
  if (screen_ != OnboardingScreen::BenchCheckIn) {
    return 1U;
  }
  if (checkin_stage_ == CheckInStage::ReadingSpeed && reading_idx_ < reading_prompts_.size()) {
    return std::max<std::size_t>(1U, reading_prompts_[reading_idx_].expected_midi.size());
  }
  if (checkin_stage_ == CheckInStage::PlayingFeel) {
    const auto& snip = current_snippet();
    if (snippet_step_idx_ < snip.size()) {
      return std::max<std::size_t>(1U, snip[snippet_step_idx_].expected_midi.size());
    }
  }
  if (checkin_stage_ == CheckInStage::BasicChords && chord_idx_ < chord_prompts_.size()) {
    return std::max<std::size_t>(1U, chord_prompts_[chord_idx_].required_pcs.size());
  }
  return 1U;
}

void OnboardingEngine::rebuild_snapshot_text() {
  const std::string tier_str = (snapshot_.course_tier == 0)
                                   ? std::string("Unit 0 (Piano Foundations)")
                                   : std::format("Course Tier {}", snapshot_.course_tier);
  if (path_ == OnboardingPath::BrandNew) {
    snapshot_.rationale =
        "Starting fresh from posture, landmarks, and pulse in Unit 0 \xE2\x80\x94 Reading Level 1";
  } else if (path_ == OnboardingPath::ManualPick) {
    snapshot_.rationale = std::format("Custom start \xC2\xB7 Reading Level {} \xC2\xB7 {}",
                                      snapshot_.reading_level, tier_str);
  } else if (snapshot_.reading_median_rt_ms > 0.0) {
    snapshot_.rationale =
        std::format("Reading avg {:.1f}s/note ({:.0f}%) \xE2\x86\x92 Reading "
                    "Level {} \xC2\xB7 {}",
                    snapshot_.reading_median_rt_ms / 1000.0, snapshot_.reading_accuracy * 100.0,
                    snapshot_.reading_level, tier_str);
  } else {
    snapshot_.rationale =
        std::format("Reading Level {} \xC2\xB7 {}", snapshot_.reading_level, tier_str);
  }
}

std::string OnboardingEngine::default_lesson_id_for_tier(int tier) {
  if (tier <= 0) {
    return "u0_01";
  }
  const int clamped = std::clamp(tier, 1, 10);
  return std::format("t{}_01", clamped);
}

} // namespace selfano::core
