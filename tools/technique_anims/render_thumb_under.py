"""Render Selfano Technique Checkpoint #1: Thumb-Under Crossing (tech_thumb_under).

Drill: Right Hand C4 (1) -> D4 (2) -> E4 (3, thumb prepares/glides under) -> F4 (1, unit shift),
seamless 3.60 s loop (90 frames @ 25 fps).
Biomechanics grounded in Graham Fitch, Kate Boyd, Edna Golandsky (Taubman).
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


def smoothstep(t: float) -> float:
    t = max(0.0, min(1.0, t))
    return t * t * (3.0 - 2.0 * t)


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


def note_envelope(p: float, t_on: float, t_off: float, ramp: float = 0.035) -> float:
    if p < t_on - ramp or p > t_off + ramp:
        return 0.0
    if p < t_on:
        return smoothstep((p - (t_on - ramp)) / ramp)
    if p > t_off:
        return 1.0 - smoothstep((p - t_off) / ramp)
    return 1.0


def build_scene(width: int = 640, height: int = 300, samples: int = 32, total_frames: int = 90) -> None:
    clear_scene()
    scene = configure_cycles_render(width=width, height=height, fps=25, samples=samples, transparent=True)
    scene.frame_start = 0
    scene.frame_end = total_frames - 1

    # Origin at E4 (MIDI 64): C4=-47mm, D4=-23.5mm, E4=0mm, F4=+23.5mm, G4=+47mm
    origin_midi = 64
    c4_x = key_center_x(60, origin_midi)
    d4_x = key_center_x(62, origin_midi)
    e4_x = key_center_x(64, origin_midi)
    f4_x = key_center_x(65, origin_midi)

    keybed = PianoKeybedRig(
        midi_min=57,  # A3
        midi_max=74,  # D5
        origin_midi=origin_midi,
        highlight_midis={
            60: (0.14, 0.52, 0.96),  # C4 (1)
            62: (0.28, 0.62, 0.96),  # D4 (2)
            64: (0.28, 0.62, 0.96),  # E4 (3)
            65: (0.10, 0.74, 0.44),  # F4 (1) - target thumb landing emerald!
        },
    )

    hand = StudioHandRig(side="R", name_prefix="RH_ThumbUnder")

    # Sleek translucent emerald horizontal glide arrow underneath finger 3's bridge (C4 -> F4)
    glide_pts = [
        Vector((c4_x + 0.008, 0.022, 0.008)),
        Vector((d4_x,         0.017, 0.007)),
        Vector((e4_x + 0.004, 0.015, 0.007)),
        Vector((f4_x - 0.006, 0.020, 0.008)),
    ]
    _, ribbon_sock = build_motion_ribbon(
        "ThumbGlideRibbon", glide_pts, accent_rgb=(0.08, 0.74, 0.44), tube_r=0.0018, with_arrowhead=True
    )

    # Base wrist placement for RH C4-G4 5-finger position (thumb 1 at C4=-47mm, finger 2 at D4, finger 3 at E4)
    base_x = +0.002
    base_y = -0.090
    base_z = 0.052

    # Smooth piecewise curves matching biomechanics_spec.md (0..1 seamless loop)
    # Lateral whole-arm X shift: calm tracking through D4/E4, full smooth unit shift onto F4-C5, gentle float back
    arm_x_knots = [
        (0.00, 0.000),
        (0.14, 0.003),
        (0.24, 0.009),
        (0.38, 0.017),
        (0.48, 0.024),
        (0.58, 0.064),  # unit shift right onto F4..C5!
        (0.72, 0.068),  # calm settled reward beat
        (0.84, 0.034),  # soft floating return
        (0.95, 0.002),
        (1.00, 0.000),
    ]
    # In-and-out keyboard depth Y: +13mm inward during D4-E4 opens horizontal tunnel under finger 3
    arm_y_knots = [
        (0.00, 0.000),
        (0.22, 0.010),
        (0.38, 0.014),
        (0.48, 0.010),
        (0.58, 0.001),
        (0.74, 0.000),
        (1.00, 0.000),
    ]
    # Subtle wrist float Z (+12mm buoyant arch on E4, +18mm gentle reset lift)
    arm_z_knots = [
        (0.00, 0.000),
        (0.16, 0.003),
        (0.38, 0.011),  # subtle wrist float clearing thumb under finger 3
        (0.48, 0.010),
        (0.58, 0.001),  # light settle onto F4 (zero slam!)
        (0.72, 0.000),
        (0.84, 0.018),  # buoyant floating reset
        (0.95, 0.002),
        (1.00, 0.000),
    ]
    # Thumb horizontal CMC sweep under palm (negative Z rotation on RH swings thumb rightward toward F4!)
    thumb_sweep_knots = [
        (0.00,  +4.0),  # open radial C4
        (0.16,  +2.0),
        (0.26, -12.0),  # early prep during D4!
        (0.40, -34.0),  # gliding horizontally underneath finger 3 during E4!
        (0.50, -40.0),  # poised right over F4!
        (0.59,  +2.0),  # hand shifts right -> CMC unwinds smoothly to open C-arch on F4!
        (0.74,  +4.0),
        (1.00,  +4.0),
    ]

    for f in range(total_frames):
        p = f / total_frames

        # Legato-overlapped key envelopes (C4 -> D4 -> E4 -> F4)
        dep_c4 = max(note_envelope(p, 0.00, 0.14), note_envelope(p, 0.96, 1.00))
        dep_d4 = note_envelope(p, 0.13, 0.35)
        dep_e4 = note_envelope(p, 0.34, 0.56)
        dep_f4 = note_envelope(p, 0.54, 0.76)

        keybed.keyframe_key(60, f, dep_c4)
        keybed.keyframe_key(62, f, dep_d4)
        keybed.keyframe_key(64, f, dep_e4)
        keybed.keyframe_key(65, f, dep_f4)

        ax = eval_piecewise(p, arm_x_knots)
        ay = eval_piecewise(p, arm_y_knots)
        az = eval_piecewise(p, arm_z_knots)
        t_sweep = eval_piecewise(p, thumb_sweep_knots)

        hand.set_root_transform(loc=(base_x + ax, base_y + ay, base_z + az), frame=f)

        # Subtle forearm alignment (slight -4 deg pronation onto thumb on C4/F4, neutral on D4/E4, 0 deg wrist kink!)
        pron = -4.0 * max(dep_c4, dep_f4)
        hand.set_pose_bone_euler("forearm_roll", (0.0, pron, 0.0), f)
        wrist_pitch = -6.0 * (az / 0.014)  # gentle wrist buoyancy matching vertical float
        hand.set_pose_bone_euler("wrist", (wrist_pitch, 0.0, 0.0), f)
        hand.set_pose_bone_euler("palm", (-3.5, 0.0, 0.0), f)

        # Thumb (1): elongated horizontal glide from CMC base, IP stays nearly straight (~8-12 deg), radial edge contact
        t_press = max(dep_c4, dep_f4)
        t_drop = -15.0 - 6.0 * t_press + 4.0 * dep_e4  # glides ~5mm above white keys during E4
        hand.set_pose_bone_euler("f1_cmc", (t_drop, +10.0, t_sweep), f)
        hand.set_pose_bone_euler("f1_mcp", (-6.0 - 2.5 * t_press, 0.0, -4.0), f)
        hand.set_pose_bone_euler("f1_ip", (-8.0, 0.0, -3.0), f)

        # Finger 2 (D4)
        hand.set_pose_bone_euler("f2_mcp", (-16.0 - 9.0 * dep_d4, 0.0, 0.0), f)
        hand.set_pose_bone_euler("f2_pip", (-33.0 - 3.0 * dep_d4, 0.0, 0.0), f)
        hand.set_pose_bone_euler("f2_dip", (-20.0, 0.0, 0.0), f)

        # Finger 3 (E4 — tall stable bridge arch while thumb glides underneath!)
        hand.set_pose_bone_euler("f3_mcp", (-16.0 - 11.0 * dep_e4, 0.0, 0.0), f)
        hand.set_pose_bone_euler("f3_pip", (-35.0 - 4.0 * dep_e4, 0.0, 0.0), f)
        hand.set_pose_bone_euler("f3_dip", (-22.0, 0.0, 0.0), f)

        # Fingers 4 & 5: softly curved, quiet, zero rigid splaying
        hand.set_pose_bone_euler("f4_mcp", (-17.0, 0.0, 0.0), f)
        hand.set_pose_bone_euler("f4_pip", (-34.0, 0.0, 0.0), f)
        hand.set_pose_bone_euler("f4_dip", (-20.0, 0.0, 0.0), f)

        hand.set_pose_bone_euler("f5_mcp", (-18.0, 0.0, -3.0), f)
        hand.set_pose_bone_euler("f5_pip", (-28.0, 0.0, 0.0), f)
        hand.set_pose_bone_euler("f5_dip", (-18.0, 0.0, 0.0), f)

        # Glow emerald glide arrow during thumb prep & under-crossing (18% -> 60%)
        ribbon_alpha = note_envelope(p, 0.20, 0.56, ramp=0.06) * 0.90 + 0.14
        ribbon_sock.default_value = min(0.95, ribbon_alpha)
        ribbon_sock.keyframe_insert(data_path="default_value", frame=f)

    # Bass-side 3/4 radial camera (~40 deg left/bass azimuth, 24 deg elevation) looking right into thumb pocket!
    target = Vector((e4_x + 0.015, 0.005, 0.016))
    setup_studio_lighting(focus=target)

    dist = 0.64
    elev = math.radians(23.0)
    azim = math.radians(40.0)
    cam_loc = (
        target.x - dist * math.cos(elev) * math.sin(azim),
        target.y - dist * math.cos(elev) * math.cos(azim),
        target.z + dist * math.sin(elev),
    )
    create_aimed_camera("MainCam", cam_loc, (target.x, target.y, target.z), lens_mm=60.0)

    depsgraph = bpy.context.evaluated_depsgraph_get()
    for test_f, lbl in ((0, "C4(1)"), (22, "D4(2)"), (38, "E4(3)+ThumbUnder"), (54, "F4(1)Shift")):
        scene.frame_set(test_f)
        depsgraph.update()
        eval_arm = hand.armature_obj.evaluated_get(depsgraph)
        mw = eval_arm.matrix_world
        t1 = mw @ eval_arm.pose.bones["f1_ip"].tail
        t3 = mw @ eval_arm.pose.bones["f3_dip"].tail
        print(f"[Frame {test_f:02d} {lbl}] thumb1=({t1.x*1000:+.1f},{t1.y*1000:+.1f},{t1.z*1000:+.1f})mm f3=({t3.x*1000:+.1f},{t3.y*1000:+.1f},{t3.z*1000:+.1f})mm | C4={c4_x*1000:+.1f} E4={e4_x*1000:+.1f} F4={f4_x*1000:+.1f}")


def render_stills(out_dir: str) -> None:
    os.makedirs(out_dir, exist_ok=True)
    scene = bpy.context.scene
    for f, name in ((0, "01_c4_start"), (22, "02_d4_prep"), (38, "03_e4_thumb_under"), (54, "04_f4_shift")):
        scene.frame_set(f)
        scene.render.filepath = os.path.join(out_dir, f"{name}.png")
        bpy.ops.render.render(write_still=True)


def render_webp(out_webp: str, total_frames: int = 90, quality: int = 76) -> None:
    os.makedirs(os.path.dirname(os.path.abspath(out_webp)), exist_ok=True)
    scene = bpy.context.scene
    with tempfile.TemporaryDirectory(prefix="selfano_tu_") as tmpdir:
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
    parser.add_argument("--stills-dir", default="/home/tuasananh/.gemini/antigravity/brain/85a09268-0214-41e3-ba18-cc0a5c51fcc8/scratch/prototype_thumb_under")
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
