#include "core/technique_checkpoints.hpp"

#include "core/profile_store.hpp"

#include <algorithm>
#include <cstdint>
#include <string_view>
#include <vector>

namespace selfano::core {

namespace {

std::vector<TechniqueCheckpoint> build_checkpoints() {
  return {
      TechniqueCheckpoint{
          .id = TechniqueCheckpointId::ThumbUnder,
          .id_str = "tech_thumb_under",
          .min_tier = 1,
          .title = "Thumb-Under Crossing",
          .subtitle = "Tier 1 Technique Checkpoint \xC2\xB7 Smooth scales without elbow jerks",
          .cues =
              {
                  "Glide your thumb horizontally underneath finger 3 while playing E — prepare "
                  "early.",
                  "Keep your elbow quiet and relaxed at your side (no 'chicken-wing' lift).",
                  "Let your wrist gently float forward so the hand shifts as one balanced unit.",
              },
          .bench_micro_drill =
              "Play RH C-D-E-F slowly 3 times, checking that your shoulders stay completely soft.",
      },
      TechniqueCheckpoint{
          .id = TechniqueCheckpointId::WristRotation,
          .id_str = "tech_wrist_rotation",
          .min_tier = 2,
          .title = "Forearm Rotation (Alberti Bass)",
          .subtitle = "Tier 2 Technique Checkpoint \xC2\xB7 Effortless broken chords",
          .cues =
              {
                  "Turn your forearm gently like turning a doorknob instead of hammering isolated "
                  "fingers.",
                  "Roll weight from pinky (5) toward thumb (1) and back without locking the wrist.",
                  "Keep unused fingers resting quietly on the key surface — zero tension.",
              },
          .bench_micro_drill =
              "Roll LH C3-G3-E3-G3 softly 4 times using tiny, relaxed doorknob rotation.",
      },
      TechniqueCheckpoint{
          .id = TechniqueCheckpointId::ArmWeightVoicing,
          .id_str = "tech_arm_weight_voicing",
          .min_tier = 5,
          .title = "Arm-Weight Melody Voicing",
          .subtitle =
              "Tier 5 Technique Checkpoint \xC2\xB7 Singing soprano over velvet accompaniment",
          .cues =
              {
                  "Lean natural arm weight gently toward the outer (pinky/4-5) side of your right "
                  "hand.",
                  "Play inner harmony notes with lighter key depth while the top note sinks to the "
                  "keybed.",
                  "Breathe out as you drop into each phrase peak — never squeeze from the forearm.",
              },
          .bench_micro_drill =
              "Play a C-E-G right-hand triad 4 times, letting only the top G sing out clearly.",
      },
      TechniqueCheckpoint{
          .id = TechniqueCheckpointId::LhStrideArc,
          .id_str = "tech_lh_stride_arc",
          .min_tier = 5,
          .title = "Wide Left-Hand Stride Arc",
          .subtitle = "Tier 5 / Tier 8 Technique Checkpoint \xC2\xB7 Chopin waltz & nocturne leaps",
          .cues =
              {
                  "Trace a low, shallow rainbow arc just above the keys rather than a high stiff "
                  "jump.",
                  "Move quickly right after striking the bass note so your fingers touch the chord "
                  "keys silently before pressing.",
                  "Feel the black-key clusters with your fingertips so your eyes can stay on the "
                  "score.",
              },
          .bench_micro_drill = "Leap LH G2 \xE2\x86\x92 (Bb3-D4) 4 times slowly: touch the chord "
                               "silently for a split "
                               "second before playing.",
      },
      TechniqueCheckpoint{
          .id = TechniqueCheckpointId::RelaxedOctaves,
          .id_str = "tech_relaxed_octaves",
          .min_tier = 9,
          .title = "Relaxed Octaves & Wrist Bounce",
          .subtitle = "Tier 9 Technique Checkpoint \xC2\xB7 Virtuosic power with zero strain",
          .cues =
              {
                  "Open the hand only at the moment of arrival, then instantly soften the bridge "
                  "between beats.",
                  "Use a small vertical wrist drop-and-bounce rather than stiffening the forearm.",
                  "Keep fingers 2-3-4 curved and loose above the keys — never splay them rigidly.",
              },
          .bench_micro_drill =
              "Play 4 gentle C4-C5 octaves on a slow pulse, releasing wrist tension after every "
              "single bounce.",
      },
  };
}

} // namespace

const std::vector<TechniqueCheckpoint>& all_technique_checkpoints() {
  static const std::vector<TechniqueCheckpoint> kList = build_checkpoints();
  return kList;
}

const TechniqueCheckpoint* find_technique_checkpoint(std::string_view id) noexcept {
  for (const auto& cp : all_technique_checkpoints()) {
    if (cp.id_str == id) {
      return &cp;
    }
  }
  return nullptr;
}

const TechniqueCheckpoint*
next_due_technique_checkpoint(const UserProfile& profile,
                              std::uint8_t current_course_tier) noexcept {
  for (const auto& cp : all_technique_checkpoints()) {
    if (cp.min_tier <= current_course_tier) {
      const bool seen = std::ranges::find(profile.journey.seen_technique_checkpoints, cp.id_str) !=
                        profile.journey.seen_technique_checkpoints.end();
      if (!seen) {
        return &cp;
      }
    }
  }
  return nullptr;
}

void mark_technique_checkpoint_seen(UserProfile& profile, std::string_view id) {
  if (id.empty()) {
    return;
  }
  auto& seen = profile.journey.seen_technique_checkpoints;
  if (std::ranges::find(seen, id) == seen.end()) {
    seen.emplace_back(id);
  }
}

} // namespace selfano::core
