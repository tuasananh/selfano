"""Render Selfano Technique Checkpoint #3: Arm-Weight Melody Voicing (tech_arm_weight_voicing).

Drill: Right Hand C4-E4-G4 triad (1-3-5), leaning natural arm weight into singing top G4 (5)
while keeping inner harmony C4 (1) & E4 (3) velvet-soft. Seamless 3.20 s loop (80 frames @ 25 fps).
Biomechanics grounded in Denis Zhdanov, Graham Fitch, Tim Stein, Penelope Roskell.
"""

from __future__ import annotations

import argparse
import math
import os
import subprocess
import sys
import tempfile

SCRIPT_DIR = os.path.dirname(os.path.abspath(__file__))
if SCRIPT_DIR not in sys.path:
    sys.path.insert(0, SCRIPT_DIR)

import bpy
from mathutils import Vector

from studio_rig import (
    PianoKeybedRig,
    StudioHandRig,
    build_motion_ribbon,
    clear_scene,
    configure_cycles_render,
    create_aimed_camera,
    key_center_x,
    setup_studio_lighting,
)


def lerp(a: float, b: float, t: float) -> float:
    return a + (b - a) * t


def eval_piecewise(p: float, knots: list[tuple[float, float]]) -> float:
    p = p % 1.0
    for i in range(len(knots) - 1):
        t0, v0 = knots[i]
        t1, v1 = knots[i + 1]
        if t0 <= p <= t1:
            u = (p - t0) / max(1e-6, t1 - t0)
            return lerp(v0, v1, 0.5 - 0.5 * math.cos(math.pi * u))
    return knots[-1][1]


def build_scene(width: int = 640, height: int = 300, samples: int = 32, total_frames: int = 80) -> None:
    clear_scene()
    scene = configure_cycles_render(width=width, height=height, fps=25, samples=samples, transparent=True)
    scene.frame_start = 0
    scene.frame_end = total_frames - 1

    origin_midi = 64  # E4
    c4_x = key_center_x(60, origin_midi)  # -47mm
    e4_x = key_center_x(64, origin_midi)  #   0mm
    g4_x = key_center_x(67, origin_midi)  # +47mm

    keybed = PianoKeybedRig(
        midi_min=57,  # A3
        midi_max=72,  # C5
        origin_midi=origin_midi,
        highlight_midis={
            60: (0.45, 0.56, 0.72),  # C4 - muted cool velvet slate
            64: (0.45, 0.56, 0.72),  # E4 - muted cool velvet slate
            67: (0.96, 0.66, 0.14),  # G4 - rich warm singing golden amber!
        },
    )

    hand = StudioHandRig(side="R", name_prefix="RH_Voicing")

    # Sleek downward golden-amber arm-weight vector arrow hovering directly over 5th MCP knuckle into G4!
    arrow_pts = [
        Vector((g4_x + 0.002, -0.012, 0.102)),
        Vector((g4_x + 0.002, -0.008, 0.082)),
        Vector((g4_x + 0.002, -0.004, 0.064)),
    ]
    arrow_obj, arrow_sock = build_motion_ribbon(
        "ArmWeightArrow", arrow_pts, accent_rgb=(0.96, 0.64, 0.12), tube_r=0.0026, with_arrowhead=True
    )

    # Whole-arm aligned slightly right behind finger 5 (no wrist twist!)
    base_x = +0.011
    base_y = -0.090
    base_z = 0.060

    # Seamless curves from biomechanics_spec.md
    wrist_z_knots = [
        (0.00,  0.000),
        (0.14, +0.004),  # gentle inhale poise
        (0.26, -0.002),  # arm-weight drop
        (0.36, -0.006),  # keybed catch & exhale cushion
        (0.52, -0.002),  # exhale buoyancy during singing sustain
        (0.74, -0.001),
        (0.86, +0.004),  # buoyant wrist float release
        (1.00,  0.000),
    ]
    roll_knots = [
        (0.00, +5.0),
        (0.14, +5.5),
        (0.28, +9.0),  # gentle outward supination favoring finger 5 (thumb still rests on C4!)
        (0.54, +8.5),
        (0.76, +6.0),
        (1.00, +5.0),
    ]
    wrist_pitch_knots = [
        (0.00,  0.0),
        (0.14, +3.0),
        (0.36, -5.5),  # elastic cushion
        (0.52, -1.0),  # exhale buoyancy
        (0.86, +2.5),
        (1.00,  0.0),
    ]
    # G4 sinks faster & decisively to full 100% keybed; C4 & E4 descend softly to ~65% velvet depth!
    g4_dep_knots = [
        (0.00, 0.00), (0.14, 0.00), (0.26, 0.72), (0.36, 1.00),
        (0.68, 1.00), (0.78, 0.60), (0.88, 0.00), (1.00, 0.00),
    ]
    inner_dep_knots = [
        (0.00, 0.00), (0.16, 0.00), (0.28, 0.30), (0.38, 0.65),
        (0.66, 0.65), (0.76, 0.35), (0.86, 0.00), (1.00, 0.00),
    ]
    arrow_alpha_knots = [
        (0.00, 0.00), (0.12, 0.25), (0.26, 0.90), (0.38, 0.96),
        (0.56, 0.15), (0.64, 0.00), (1.00, 0.00),
    ]

    for f in range(total_frames):
        p = f / total_frames
        wz = eval_piecewise(p, wrist_z_knots)
        roll = eval_piecewise(p, roll_knots)
        wpitch = eval_piecewise(p, wrist_pitch_knots)
        g4_dep = eval_piecewise(p, g4_dep_knots)
        in_dep = eval_piecewise(p, inner_dep_knots)
        arr_a = eval_piecewise(p, arrow_alpha_knots)

        keybed.keyframe_key(60, f, in_dep, glow_0_1=in_dep * 0.42)
        keybed.keyframe_key(64, f, in_dep, glow_0_1=in_dep * 0.42)
        keybed.keyframe_key(67, f, g4_dep, glow_0_1=g4_dep * 1.00)

        hand.set_root_transform(loc=(base_x, base_y, base_z + wz), frame=f)
        hand.set_pose_bone_euler("forearm_roll", (0.0, roll, 0.0), f)
        hand.set_pose_bone_euler("wrist", (wpitch, 0.0, 0.0), f)
        hand.set_pose_bone_euler("palm", (-3.0, 0.0, 0.0), f)

        # Thumb (1 on C4): light continuous contact, never lifted off key!
        hand.set_pose_bone_euler("f1_cmc", (-16.0 - 4.0 * in_dep, +8.0, +10.0), f)
        hand.set_pose_bone_euler("f1_mcp", (-8.0 - 2.0 * in_dep, 0.0, +2.0), f)
        hand.set_pose_bone_euler("f1_ip", (-6.0, 0.0, -2.0), f)

        # Index (2, unused, resting softly)
        hand.set_pose_bone_euler("f2_mcp", (-14.0, 0.0, 0.0), f)
        hand.set_pose_bone_euler("f2_pip", (-32.0, 0.0, 0.0), f)
        hand.set_pose_bone_euler("f2_dip", (-18.0, 0.0, 0.0), f)

        # Middle (3 on E4): supple soft velvet press
        hand.set_pose_bone_euler("f3_mcp", (-18.0 - 5.0 * in_dep, 0.0, -2.0), f)
        hand.set_pose_bone_euler("f3_pip", (-35.0 - 2.0 * in_dep, 0.0, 0.0), f)
        hand.set_pose_bone_euler("f3_dip", (-20.0, 0.0, 0.0), f)

        # Ring (4, unused, resting softly)
        hand.set_pose_bone_euler("f4_mcp", (-15.0, 0.0, 0.0), f)
        hand.set_pose_bone_euler("f4_pip", (-32.0, 0.0, 0.0), f)
        hand.set_pose_bone_euler("f4_dip", (-18.0, 0.0, 0.0), f)

        # Pinky (5 on G4): FIRM, CONVEX C-ARCH STRUT (strictly >= 20 deg DIP flexion, zero collapse!)
        hand.set_pose_bone_euler("f5_mcp", (-20.0 - 8.0 * g4_dep, 0.0, -4.0), f)
        hand.set_pose_bone_euler("f5_pip", (-32.0 - 4.0 * g4_dep, 0.0, 0.0), f)
        hand.set_pose_bone_euler("f5_dip", (-22.0, 0.0, 0.0), f)

        # Subtle downward pulse on weight arrow synchronized with arm-weight drop
        arrow_obj.location = Vector((0.0, 0.0, -0.010 * g4_dep))
        arrow_obj.keyframe_insert(data_path="location", frame=f)
        arrow_sock.default_value = arr_a
        arrow_sock.keyframe_insert(data_path="default_value", frame=f)

    # Treble-side 3/4 rear-oblique camera (-38 deg treble azimuth, 23 deg elevation, 60mm lens)
    target = Vector((e4_x + 0.010, -0.005, 0.020))
    setup_studio_lighting(focus=target)

    dist = 0.62
    elev = math.radians(23.0)
    azim = math.radians(-38.0)  # treble/right side looking back across F5 -> F3 -> F1
    cam_loc = (
        target.x - dist * math.cos(elev) * math.sin(azim),
        target.y - dist * math.cos(elev) * math.cos(azim),
        target.z + dist * math.sin(elev),
    )
    create_aimed_camera("MainCam", cam_loc, (target.x, target.y, target.z), lens_mm=60.0)

    depsgraph = bpy.context.evaluated_depsgraph_get()
    for test_f, lbl in ((0, "Poise"), (29, "PeakDrop"), (42, "SingingHold")):
        scene.frame_set(test_f)
        depsgraph.update()
        eval_arm = hand.armature_obj.evaluated_get(depsgraph)
        mw = eval_arm.matrix_world
        t1 = mw @ eval_arm.pose.bones["f1_ip"].tail
        t3 = mw @ eval_arm.pose.bones["f3_dip"].tail
        t5 = mw @ eval_arm.pose.bones["f5_dip"].tail
        print(f"[Frame {test_f:02d} {lbl}] f1=({t1.x*1000:+.1f},{t1.z*1000:+.1f}) f3=({t3.x*1000:+.1f},{t3.z*1000:+.1f}) f5=({t5.x*1000:+.1f},{t5.z*1000:+.1f})mm | keys C4={c4_x*1000:+.1f} E4={e4_x*1000:+.1f} G4={g4_x*1000:+.1f}")


def render_stills(out_dir: str) -> None:
    os.makedirs(out_dir, exist_ok=True)
    scene = bpy.context.scene
    for f, name in ((0, "01_surface_poise"), (21, "02_weight_drop"), (29, "03_g4_keybed_peak"), (42, "04_exhale_sustain")):
        scene.frame_set(f)
        scene.render.filepath = os.path.join(out_dir, f"{name}.png")
        bpy.ops.render.render(write_still=True)


def render_webp(out_webp: str, total_frames: int = 80, quality: int = 76) -> None:
    os.makedirs(os.path.dirname(os.path.abspath(out_webp)), exist_ok=True)
    scene = bpy.context.scene
    with tempfile.TemporaryDirectory(prefix="selfano_av_") as tmpdir:
        for f in range(total_frames):
            scene.frame_set(f)
            scene.render.filepath = os.path.join(tmpdir, f"frame_{f:04d}.png")
            bpy.ops.render.render(write_still=True)
        subprocess.run([
            "ffmpeg", "-y", "-framerate", "25", "-i", os.path.join(tmpdir, "frame_%04d.png"),
            "-vcodec", "libwebp_anim", "-lossless", "0", "-compression_level", "5",
            "-q:v", str(quality), "-loop", "0", "-pix_fmt", "yuva420p", out_webp,
        ], check=True)
        print(f"Encoded {out_webp} ({os.path.getsize(out_webp) / 1024.0:.1f} KB)")


def main() -> None:
    argv = sys.argv[sys.argv.index("--") + 1 :] if "--" in sys.argv else []
    parser = argparse.ArgumentParser()
    parser.add_argument("--preview-stills", action="store_true")
    parser.add_argument("--stills-dir", default="/home/tuasananh/.gemini/antigravity/brain/85a09268-0214-41e3-ba18-cc0a5c51fcc8/scratch/prototype_voicing")
    parser.add_argument("--out", default="")
    parser.add_argument("--samples", type=int, default=32)
    args = parser.parse_args(argv)

    build_scene(width=640, height=300, samples=args.samples, total_frames=80)
    if args.preview_stills:
        render_stills(args.stills_dir)
    if args.out:
        render_webp(args.out, total_frames=80)


if __name__ == "__main__":
    main()
