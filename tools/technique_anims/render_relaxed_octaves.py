"""Render Selfano Technique Checkpoint #5: Relaxed Octaves & Wrist Bounce (tech_relaxed_octaves).

Drill: Right Hand C4-C5 octave (1-5) on a gentle slow pulse: open only at arrival, firm bridge + small
elastic wrist drop-and-bounce (~2.2 cm), instant softening & passive narrowing between beats, fingers 2-3-4
softly curled downward (zero rigid splaying). Seamless 1.80 s single-pulse loop (45 frames @ 25 fps).
Biomechanics grounded in Dominic Cheli, Robert Durso (Taubman), Penelope Roskell, Jeffrey Biegel, Graham Fitch.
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


def build_scene(width: int = 640, height: int = 300, samples: int = 32, total_frames: int = 45) -> None:
    clear_scene()
    scene = configure_cycles_render(width=width, height=height, fps=25, samples=samples, transparent=True)
    scene.frame_start = 0
    scene.frame_end = total_frames - 1

    # Origin at F4 (MIDI 65): C4=-70.5mm, C5=+94.0mm (midpoint = +11.75mm, span = 164.5mm)
    origin_midi = 65
    c4_x = key_center_x(60, origin_midi)  # -70.5 mm
    c5_x = key_center_x(72, origin_midi)  # +94.0 mm
    mid_x = 0.5 * (c4_x + c5_x)           # +11.75 mm

    keybed = PianoKeybedRig(
        midi_min=57,  # A3
        midi_max=76,  # E5
        origin_midi=origin_midi,
        highlight_midis={
            60: (0.12, 0.50, 0.96),  # C4 (1) - Selfano accent blue
            72: (0.10, 0.74, 0.44),  # C5 (5) - Selfano emerald green
        },
    )

    hand = StudioHandRig(side="R", name_prefix="RH_Octaves")

    # Subtle vertical elastic bounce arrow cleanly beside the wrist (never intersecting thumb!)
    bounce_pts = [
        Vector((mid_x - 0.042, -0.122, 0.052)),
        Vector((mid_x - 0.042, -0.122, 0.068)),
        Vector((mid_x - 0.042, -0.122, 0.084)),
    ]
    _, bounce_sock = build_motion_ribbon(
        "WristBounceArrow", bounce_pts, accent_rgb=(0.10, 0.74, 0.44), tube_r=0.0022, with_arrowhead=True
    )

    # Positioned so thumb hits C4 (-70.5mm) and pinky hits C5 (+94mm) with natural curved octave span
    base_x = mid_x + 0.012
    base_y = -0.096
    base_z = 0.060

    # Single seamless pulse curves (0..1 = 1.80s @ 25fps = 45 frames)
    wrist_z_knots = [
        (0.00, +0.020),  # relaxed hover poise (+2.0cm)
        (0.20, +0.013),  # gentle descent
        (0.34, +0.004),  # open right at arrival
        (0.42, -0.005),  # keybed impact + subtle -0.5cm elastic shock-absorber yield
        (0.54, +0.009),  # instant elastic wrist-led rebound
        (0.72, +0.022),  # buoyant bounce apex (+2.2cm)
        (0.88, +0.021),  # float & breathe (zero tension reset)
        (1.00, +0.020),
    ]
    wrist_pitch_knots = [
        (0.00,  -8.0),  # gentle relaxed hand dangle
        (0.20,  -4.0),
        (0.34,   0.0),  # level at keytop arrival
        (0.42,  +6.0),  # subtle shock-absorber dip
        (0.54, -11.0),  # wrist leads upward ahead of fingertips!
        (0.72, -12.0),  # soft trailing hand
        (0.88,  -9.0),
        (1.00,  -8.0),
    ]
    # Open ONLY at arrival (0=narrowed relaxed 75% span, 1=full C4-C5 octave span)
    open_knots = [
        (0.00, 0.05),
        (0.18, 0.12),
        (0.34, 0.96),  # opens smoothly right on descent/arrival
        (0.44, 1.00),  # full C4-C5 octave contact
        (0.56, 0.72),  # instantly unlocks on rebound
        (0.74, 0.08),  # passively narrowed between beats!
        (0.88, 0.00),
        (1.00, 0.05),
    ]
    key_dep_knots = [
        (0.00, 0.0), (0.34, 0.0), (0.42, 1.0), (0.48, 0.85), (0.56, 0.0), (1.00, 0.0),
    ]

    for f in range(total_frames):
        p = f / total_frames
        wz = eval_piecewise(p, wrist_z_knots)
        wpitch = eval_piecewise(p, wrist_pitch_knots)
        op = eval_piecewise(p, open_knots)
        kdep = eval_piecewise(p, key_dep_knots)
        # Secondary follow-through lag (~65ms) on middle fingers 2-3-4
        wz_lag = eval_piecewise((p - 0.04) % 1.0, wrist_z_knots)

        keybed.keyframe_key(60, f, kdep)
        keybed.keyframe_key(72, f, kdep)

        hand.set_root_transform(loc=(base_x, base_y, base_z + wz), frame=f)
        # Subtle weight support toward pinky (+4 deg) on arrival, neutral in air
        hand.set_pose_bone_euler("forearm_roll", (0.0, 4.0 * kdep, 0.0), f)
        hand.set_pose_bone_euler("wrist", (wpitch, 0.0, 0.0), f)
        hand.set_pose_bone_euler("palm", (-3.0 - 2.0 * kdep, 0.0, 0.0), f)

        # Thumb (1 on C4): opens naturally onto C4 right at arrival without hyperextension
        hand.set_pose_bone_euler("f1_cmc", (-18.0 - 4.0 * op, +10.0, +2.0 + 18.0 * op), f)
        hand.set_pose_bone_euler("f1_mcp", (-10.0, 0.0, +4.0 * op), f)
        hand.set_pose_bone_euler("f1_ip", (-8.0, 0.0, +2.0 * op), f)

        # Pinky (5 on C5): opens smoothly onto C5 with firm convex arch
        hand.set_pose_bone_euler("f5_mcp", (-16.0 - 4.0 * kdep, 0.0, -4.0 - 20.0 * op), f)
        hand.set_pose_bone_euler("f5_pip", (-24.0 - 2.0 * kdep, 0.0, -3.0 * op), f)
        hand.set_pose_bone_euler("f5_dip", (-18.0, 0.0, 0.0), f)

        # Fingers 2-3-4: SOFTLY CURLED DOWNWARD & LOOSE clearly above white keys (zero rigid splaying!)
        lag_curl = 4.0 * (wz_lag / 0.022)
        for tag, base_m, base_p in (("f2", -20.0, -34.0), ("f3", -22.0, -36.0), ("f4", -20.0, -34.0)):
            hand.set_pose_bone_euler(f"{tag}_mcp", (base_m - lag_curl, 0.0, 0.0), f)
            hand.set_pose_bone_euler(f"{tag}_pip", (base_p - lag_curl, 0.0, 0.0), f)
            hand.set_pose_bone_euler(f"{tag}_dip", (-20.0, 0.0, 0.0), f)

        # Pulse bounce arrow softly during elastic upward release (44% -> 76%)
        b_alpha = eval_piecewise(p, [(0.00, 0.16), (0.40, 0.18), (0.56, 0.90), (0.74, 0.55), (0.88, 0.16), (1.00, 0.16)])
        bounce_sock.default_value = b_alpha
        bounce_sock.keyframe_insert(data_path="default_value", frame=f)

    # Bass-to-treble Side-3/4 Profile (~38 deg bass azimuth, 24 deg elevation, 66mm lens) across A3..E5!
    target = Vector((mid_x, -0.005, 0.024))
    setup_studio_lighting(focus=target)

    dist = 0.72
    elev = math.radians(24.0)
    azim = math.radians(38.0)
    cam_loc = (
        target.x - dist * math.cos(elev) * math.sin(azim),
        target.y - dist * math.cos(elev) * math.cos(azim),
        target.z + dist * math.sin(elev),
    )
    create_aimed_camera("MainCam", cam_loc, (target.x, target.y, target.z), lens_mm=66.0)

    depsgraph = bpy.context.evaluated_depsgraph_get()
    for test_f, lbl in ((0, "HoverNarrow"), (19, "ImpactC4C5"), (32, "ReboundApex")):
        scene.frame_set(test_f)
        depsgraph.update()
        eval_arm = hand.armature_obj.evaluated_get(depsgraph)
        mw = eval_arm.matrix_world
        t1 = mw @ eval_arm.pose.bones["f1_ip"].tail
        t5 = mw @ eval_arm.pose.bones["f5_dip"].tail
        span_mm = abs(t5.x - t1.x) * 1000.0
        print(f"[Frame {test_f:02d} {lbl}] f1=({t1.x*1000:+.1f},{t1.z*1000:+.1f}) f5=({t5.x*1000:+.1f},{t5.z*1000:+.1f})mm span={span_mm:.1f}mm | C4={c4_x*1000:+.1f} C5={c5_x*1000:+.1f}")


def render_stills(out_dir: str) -> None:
    os.makedirs(out_dir, exist_ok=True)
    scene = bpy.context.scene
    for f, name in ((0, "01_hover_narrow"), (15, "02_open_arrival"), (19, "03_keybed_impact"), (32, "04_rebound_apex")):
        scene.frame_set(f)
        scene.render.filepath = os.path.join(out_dir, f"{name}.png")
        bpy.ops.render.render(write_still=True)


def render_webp(out_webp: str, total_frames: int = 45, quality: int = 76) -> None:
    os.makedirs(os.path.dirname(os.path.abspath(out_webp)), exist_ok=True)
    scene = bpy.context.scene
    with tempfile.TemporaryDirectory(prefix="selfano_oct_") as tmpdir:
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
    parser.add_argument("--stills-dir", default="/home/tuasananh/.gemini/antigravity/brain/85a09268-0214-41e3-ba18-cc0a5c51fcc8/scratch/prototype_octaves")
    parser.add_argument("--out", default="")
    parser.add_argument("--samples", type=int, default=32)
    args = parser.parse_args(argv)

    build_scene(width=640, height=300, samples=args.samples, total_frames=45)
    if args.preview_stills:
        render_stills(args.stills_dir)
    if args.out:
        render_webp(args.out, total_frames=45)


if __name__ == "__main__":
    main()
