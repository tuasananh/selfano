"""Render Selfano Technique Checkpoint #4: Wide Left-Hand Stride Arc (tech_lh_stride_arc).

Drill: Left Hand G2 (5) -> low fast skim -> SILENT PRE-TOUCH on (Bb3-D4) (3-1) -> soft chord press -> low return.
Seamless 3.60 s loop (90 frames @ 25 fps).
Biomechanics grounded in Graham Fitch, Chopin Nocturne Op. 9 No. 2 slow LH, Lisa Maria Blanco.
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


def smoothstep(t: float) -> float:
    t = max(0.0, min(1.0, t))
    return t * t * (3.0 - 2.0 * t)


def eval_piecewise(p: float, knots: list[tuple[float, float]]) -> float:
    p = p % 1.0
    for i in range(len(knots) - 1):
        t0, v0 = knots[i]
        t1, v1 = knots[i + 1]
        if t0 <= p <= t1:
            u = (p - t0) / max(1e-6, t1 - t0)
            return lerp(v0, v1, 0.5 - 0.5 * math.cos(math.pi * u))
    return knots[-1][1]


def build_scene(width: int = 640, height: int = 300, samples: int = 32, total_frames: int = 90) -> None:
    clear_scene()
    scene = configure_cycles_render(width=width, height=height, fps=25, samples=samples, transparent=True)
    scene.frame_start = 0
    scene.frame_end = total_frames - 1

    # Origin at F3 (MIDI 53) covering E2 (40) .. F4 (65) (~2.1 octaves)
    origin_midi = 53
    g2_x = key_center_x(43, origin_midi)   # -141.0 mm
    bb3_x = key_center_x(58, origin_midi)  #  +91.7 mm (black key!)
    d4_x = key_center_x(62, origin_midi)   # +117.5 mm

    keybed = PianoKeybedRig(
        midi_min=40,  # E2
        midi_max=65,  # F4
        origin_midi=origin_midi,
        highlight_midis={
            43: (0.28, 0.36, 0.94),  # G2 - rich indigo bass anchor
            58: (0.10, 0.76, 0.46),  # Bb3 - emerald black-key landmark!
            62: (0.10, 0.76, 0.46),  # D4  - emerald chord companion
        },
    )

    hand = StudioHandRig(side="L", name_prefix="LH_Stride")

    # Sleek translucent LOW shallow rainbow trajectory ribbon (~32mm apex = ~20mm over black keys!)
    ribbon_pts = []
    n_pts = 20
    for i in range(n_pts):
        t = i / (n_pts - 1)
        rx = lerp(g2_x + 0.015, bb3_x - 0.005, t)
        ry = lerp(0.030, 0.058, smoothstep(t))
        rz = 0.014 + 0.024 * math.sin(math.pi * t)  # ultra-low aerodynamic skim!
        ribbon_pts.append(Vector((rx, ry, rz)))
    _, ribbon_sock = build_motion_ribbon(
        "StrideArcRibbon", ribbon_pts, accent_rgb=(0.12, 0.62, 0.96), tube_r=0.0022, with_arrowhead=True
    )

    # Hand placement:
    # At G2 (pinky 5 at x_local ~ -45mm): root_x = g2_x + 0.044 = -0.097 m
    # At Bb3-D4 (finger 3 at x_local ~ 0mm on Bb3=+91.7mm, thumb 1 at ~+45mm near D4=+117.5mm):
    #   root_x = bb3_x - 0.005 = +0.087 m; Y shifted +24mm inward so finger 3 lands squarely on black key Bb3!
    x_bass = g2_x + 0.044
    x_chord = bb3_x - 0.006
    y_bass = -0.092
    y_chord = -0.068  # +24mm deeper into black-key zone for Bb3!
    base_z = 0.054

    # Asymmetric "Move FAST (17%->33%), SILENT PRE-TOUCH PAUSE (33%->48%), PRESS (48%->66%), FAST LOW RETURN"
    x_knots = [
        (0.00, x_bass), (0.15, x_bass),
        (0.33, x_chord), (0.68, x_chord),  # fast sweep -> steady silent pre-touch + press!
        (0.86, x_bass), (1.00, x_bass),
    ]
    y_knots = [
        (0.00, y_bass), (0.15, y_bass),
        (0.33, y_chord), (0.68, y_chord),
        (0.86, y_bass), (1.00, y_bass),
    ]
    # Ultra-low vertical clearance (~28mm lift -> fingertips skim barely ~18mm over black keys!)
    z_knots = [
        (0.00, -0.004), (0.13, -0.002),
        (0.24, +0.028),  # low shallow outbound apex
        (0.33, +0.008),  # SILENT PRE-TOUCH arrival (0mm key dip!)
        (0.48, +0.008),  # unmistakable ~0.55s silent pre-touch pause!
        (0.53, -0.003),  # gentle arm-weight chord depression
        (0.66, -0.002),
        (0.77, +0.026),  # low shallow return apex
        (0.86, +0.004),  # brief silent touch on G2
        (0.94, +0.004),
        (1.00, -0.004),
    ]

    g2_dep_knots = [
        (0.00, 1.0), (0.12, 1.0), (0.17, 0.0), (0.94, 0.0), (1.00, 1.0),
    ]
    chord_dep_knots = [
        (0.00, 0.0), (0.48, 0.0), (0.53, 1.0), (0.66, 1.0), (0.71, 0.0), (1.00, 0.0),
    ]
    # Pre-touch highlight: soft 0.42 glow during silent surface touch (33%->48%), brightening to 1.0 on press!
    chord_glow_knots = [
        (0.00, 0.00), (0.31, 0.00), (0.34, 0.45), (0.48, 0.45),
        (0.53, 1.00), (0.66, 1.00), (0.72, 0.00), (1.00, 0.00),
    ]
    ribbon_knots = [
        (0.00, 0.18), (0.14, 0.25), (0.24, 0.92), (0.36, 0.65),
        (0.54, 0.18), (0.77, 0.40), (0.90, 0.18), (1.00, 0.18),
    ]

    for f in range(total_frames):
        p = f / total_frames
        hx = eval_piecewise(p, x_knots)
        hy = eval_piecewise(p, y_knots)
        hz = eval_piecewise(p, z_knots)
        g2_dep = eval_piecewise(p, g2_dep_knots)
        ch_dep = eval_piecewise(p, chord_dep_knots)
        ch_glow = eval_piecewise(p, chord_glow_knots)
        rib_a = eval_piecewise(p, ribbon_knots)

        keybed.keyframe_key(43, f, g2_dep)
        keybed.keyframe_key(58, f, ch_dep, glow_0_1=ch_glow)
        keybed.keyframe_key(62, f, ch_dep, glow_0_1=ch_glow)

        # Whole-arm lateral transport (zero wrist lateral twist!)
        hand.set_root_transform(loc=(hx, hy, base_z + hz), frame=f)

        # Slight supination (-8 deg) into bass G2(5), neutral on chord
        roll = -8.0 * g2_dep
        hand.set_pose_bone_euler("forearm_roll", (0.0, roll, 0.0), f)
        hand.set_pose_bone_euler("wrist", (-3.5 * ch_dep, 0.0, 0.0), f)
        hand.set_pose_bone_euler("palm", (-3.5, 0.0, 0.0), f)

        # Mid-air pre-shaping factor: 0=compact bass shape, 1=open 3-1 chord shape over Bb3-D4
        chord_shape = eval_piecewise(p, [(0.00, 0.0), (0.18, 0.0), (0.31, 1.0), (0.69, 1.0), (0.82, 0.0), (1.00, 0.0)])

        # Pinky 5 (strikes G2 cleanly, softly relaxed on chord)
        hand.set_pose_bone_euler("f5_mcp", (-18.0 - 7.0 * g2_dep + 4.0 * chord_shape, 0.0, +3.0), f)
        hand.set_pose_bone_euler("f5_pip", (-28.0 - 3.0 * g2_dep, 0.0, 0.0), f)
        hand.set_pose_bone_euler("f5_dip", (-20.0, 0.0, 0.0), f)

        # Ring 4 (relaxed)
        hand.set_pose_bone_euler("f4_mcp", (-16.0, 0.0, 0.0), f)
        hand.set_pose_bone_euler("f4_pip", (-32.0, 0.0, 0.0), f)
        hand.set_pose_bone_euler("f4_dip", (-20.0, 0.0, 0.0), f)

        # Middle 3 (lands slightly higher on black key Bb3 during chord_shape, depresses cleanly on ch_dep!)
        hand.set_pose_bone_euler("f3_mcp", (-16.0 + 7.0 * chord_shape - 8.0 * ch_dep, 0.0, 0.0), f)
        hand.set_pose_bone_euler("f3_pip", (-30.0 + 4.0 * chord_shape - 3.0 * ch_dep, 0.0, 0.0), f)
        hand.set_pose_bone_euler("f3_dip", (-18.0, 0.0, 0.0), f)

        # Index 2 (relaxed)
        hand.set_pose_bone_euler("f2_mcp", (-15.0, 0.0, 0.0), f)
        hand.set_pose_bone_euler("f2_pip", (-32.0, 0.0, 0.0), f)
        hand.set_pose_bone_euler("f2_dip", (-18.0, 0.0, 0.0), f)

        # Thumb 1 (reaches gently onto white key D4 during chord_shape, zero rigid splay on G2!)
        hand.set_pose_bone_euler("f1_cmc", (-16.0 - 5.0 * ch_dep, -6.0, +4.0 - 12.0 * chord_shape), f)
        hand.set_pose_bone_euler("f1_mcp", (-8.0 - 3.0 * ch_dep, 0.0, +2.0), f)
        hand.set_pose_bone_euler("f1_ip", (-6.0, 0.0, +2.0), f)

        ribbon_sock.default_value = rib_a
        ribbon_sock.keyframe_insert(data_path="default_value", frame=f)

    # Wide oblique front-3/4 camera spanning E2..F4 (~2.1 octaves) showing horizontal travel AND low clearance!
    target = Vector((-0.015, 0.010, 0.016))
    setup_studio_lighting(focus=target)

    dist = 0.80
    elev = math.radians(23.0)
    azim = math.radians(22.0)
    cam_loc = (
        target.x - dist * math.cos(elev) * math.sin(azim),
        target.y - dist * math.cos(elev) * math.cos(azim),
        target.z + dist * math.sin(elev),
    )
    create_aimed_camera("MainCam", cam_loc, (target.x, target.y, target.z), lens_mm=54.0)

    depsgraph = bpy.context.evaluated_depsgraph_get()
    for test_f, lbl in ((0, "G2_Bass"), (22, "LowArcApex"), (36, "SilentPreTouch"), (50, "ChordPress")):
        scene.frame_set(test_f)
        depsgraph.update()
        eval_arm = hand.armature_obj.evaluated_get(depsgraph)
        mw = eval_arm.matrix_world
        t5 = mw @ eval_arm.pose.bones["f5_dip"].tail
        t3 = mw @ eval_arm.pose.bones["f3_dip"].tail
        t1 = mw @ eval_arm.pose.bones["f1_ip"].tail
        print(f"[Frame {test_f:02d} {lbl}] f5=({t5.x*1000:+.1f},{t5.z*1000:+.1f}) f3=({t3.x*1000:+.1f},{t3.z*1000:+.1f}) f1=({t1.x*1000:+.1f},{t1.z*1000:+.1f})mm | G2={g2_x*1000:+.1f} Bb3={bb3_x*1000:+.1f} D4={d4_x*1000:+.1f}")


def render_stills(out_dir: str) -> None:
    os.makedirs(out_dir, exist_ok=True)
    scene = bpy.context.scene
    for f, name in ((0, "01_g2_bass"), (22, "02_low_arc_apex"), (36, "03_silent_pretouch"), (50, "04_chord_press")):
        scene.frame_set(f)
        scene.render.filepath = os.path.join(out_dir, f"{name}.png")
        bpy.ops.render.render(write_still=True)


def render_webp(out_webp: str, total_frames: int = 90, quality: int = 76) -> None:
    os.makedirs(os.path.dirname(os.path.abspath(out_webp)), exist_ok=True)
    scene = bpy.context.scene
    with tempfile.TemporaryDirectory(prefix="selfano_sa_") as tmpdir:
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
    parser.add_argument("--stills-dir", default="/home/tuasananh/.gemini/antigravity/brain/85a09268-0214-41e3-ba18-cc0a5c51fcc8/scratch/prototype_stride")
    parser.add_argument("--out", default="")
    parser.add_argument("--samples", type=int, default=32)
    args = parser.parse_args(argv)

    build_scene(width=640, height=300, samples=args.samples, total_frames=90)
    if args.preview_stills:
        render_stills(args.stills_dir)
    if args.out:
        render_webp(args.out, total_frames=90)


if __name__ == "__main__":
    main()
