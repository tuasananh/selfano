"""Render Selfano Technique Checkpoint #2: Forearm Rotation (Alberti Bass).

Drill: Left Hand C3 (5) -> G3 (1) -> E3 (3) -> G3 (1), seamless 3.20 s loop (2 cycles @ 30 fps = 96 frames).
Biomechanics grounded in verified real-human reference footage (Denis Zhdanov, Penelope Roskell,
Edna Golandsky / Taubman, Graham Fitch).

Usage:
  blender -b -P tools/technique_anims/render_wrist_rotation.py -- --preview-stills
  blender -b -P tools/technique_anims/render_wrist_rotation.py -- --out assets/animations/tech_wrist_rotation.webp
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
    build_rotation_arc_indicator,
    clear_scene,
    configure_cycles_render,
    create_aimed_camera,
    key_center_x,
    setup_studio_lighting,
)


def smoothstep(t: float) -> float:
    t = max(0.0, min(1.0, t))
    return t * t * (3.0 - 2.0 * t)


def eval_alberti_state(phase_0_1: float) -> dict:
    """Evaluate exact smooth biomechanics at normalized phase in [0, 1) for 1 cycle (C3-G3-E3-G3)."""
    p = phase_0_1 % 1.0
    slots = [
        # (t, roll_deg, wrist_z_m, forearm_y_m)
        (0.00, -16.0, 0.000,  0.000),  # C3 (5) - supination (CCW)
        (0.25, +15.0, 0.000, +0.002),  # G3 (1) - pronation (CW)
        (0.50,  -4.0, 0.003, -0.003),  # E3 (3) - gentle supination + +3mm Golandsky crest
        (0.75, +15.0, 0.000, +0.002),  # G3 (1) - pronation (CW)
        (1.00, -16.0, 0.000,  0.000),  # wrap -> C3 (5)
    ]

    idx = min(3, int(p * 4.0))
    t0, r0, z0, y0 = slots[idx]
    t1, r1, z1, y1 = slots[idx + 1]
    u = (p - t0) / (t1 - t0)
    w = 0.5 - 0.5 * math.cos(math.pi * u)
    dw_du = 0.5 * math.pi * math.sin(math.pi * u)

    roll = r0 + (r1 - r0) * w
    droll_dt = (r1 - r0) * dw_du
    wrist_z = z0 + (z1 - z0) * w
    forearm_y = y0 + (y1 - y0) * w

    def _note_env(center_t: float, width: float = 0.23) -> float:
        dt = abs(((p - center_t + 0.5) % 1.0) - 0.5)
        if dt < 0.065:
            return 1.0
        if dt < width * 0.5 + 0.03:
            return 1.0 - smoothstep((dt - 0.065) / (width * 0.5 + 0.03 - 0.065))
        return 0.0

    return {
        "roll_deg": roll,
        "droll_dt": droll_dt,
        "wrist_z": wrist_z,
        "forearm_y": forearm_y,
        "dep_c3": _note_env(0.00),
        "dep_e3": _note_env(0.50),
        "dep_g3": max(_note_env(0.25), _note_env(0.75)),
    }


def build_scene(width: int = 720, height: int = 340, samples: int = 32, total_frames: int = 96) -> None:
    clear_scene()
    scene = configure_cycles_render(width=width, height=height, fps=30, samples=samples, transparent=True)
    scene.frame_start = 0
    scene.frame_end = total_frames - 1

    # Origin at E3 (MIDI 52) so LH C3..G3 spans [-47mm, +47mm] centered at X=0
    origin_midi = 52
    c3_x = key_center_x(48, origin_midi)  # -0.047 m
    e3_x = key_center_x(52, origin_midi)  #  0.000 m
    g3_x = key_center_x(55, origin_midi)  # +0.047 m

    keybed = PianoKeybedRig(
        midi_min=45,
        midi_max=60,
        origin_midi=origin_midi,
        highlight_midis={
            48: (0.12, 0.48, 0.96),  # C3 (5) - Selfano accent blue
            52: (0.26, 0.62, 0.94),  # E3 (3) - sky blue
            55: (0.10, 0.72, 0.42),  # G3 (1) - Selfano emerald green
        },
    )

    hand = StudioHandRig(side="L", name_prefix="LH_Alberti")

    # Sleek translucent coronal rotation arc floating cleanly above distal forearm/wrist
    _, ccw_sock, cw_sock = build_rotation_arc_indicator(
        parent_armature=hand.armature_obj,
        parent_bone="root_arm",
        center_local=Vector((-0.004, -0.056, 0.018)),
        radius=0.044,
        span_deg=76.0,
    )

    # Calibrated base wrist placement so curved fingertips rest squarely over C3..G3 white-key apron
    base_x = e3_x - 0.004
    base_y = -0.090
    base_z = 0.052

    for f in range(total_frames):
        # 1 seamless cycle (C3-G3-E3-G3) = 48 frames @ 30fps (1.60s) -> loops infinitely with zero seam & half the file size!
        cycle_phase = (f / total_frames) % 1.0
        st = eval_alberti_state(cycle_phase)

        keybed.keyframe_key(48, f, st["dep_c3"])
        keybed.keyframe_key(52, f, st["dep_e3"])
        keybed.keyframe_key(55, f, st["dep_g3"])

        # Lateral coupling keeps pinky 5 anchored over C3 (-47mm) and thumb 1 over G3 (+47mm) throughout forearm roll
        roll_rad = math.radians(st["roll_deg"])
        comp_x = 0.024 * math.sin(roll_rad)
        comp_z = 0.006 * max(0.0, math.sin(roll_rad)) - 0.003 * st["dep_e3"]

        hand.set_root_transform(
            loc=(base_x + comp_x, base_y + st["forearm_y"], base_z + st["wrist_z"] + comp_z),
            frame=f,
        )

        # Pure forearm radioulnar roll (0 deg wrist lateral deviation!)
        hand.set_pose_bone_euler("forearm_roll", (0.0, st["roll_deg"], 0.0), f)
        hand.set_pose_bone_euler("wrist", (2.0 - st["wrist_z"] * 500.0, 0.0, 0.0), f)
        hand.set_pose_bone_euler("palm", (-3.5, 0.0, 0.0), f)

        # Fingers act as relaxed curved spokes with subtle alive contact flexion (zero isolated hammering)
        f5_press = st["dep_c3"]
        hand.set_pose_bone_euler("f5_mcp", (-16.0 - 4.5 * f5_press, 0.0, +4.0), f)
        hand.set_pose_bone_euler("f5_pip", (-27.0 - 2.0 * f5_press, 0.0, 0.0), f)
        hand.set_pose_bone_euler("f5_dip", (-19.0, 0.0, 0.0), f)

        # Ring 4 (resting softly curved over D3)
        hand.set_pose_bone_euler("f4_mcp", (-15.0, 0.0, +1.0), f)
        hand.set_pose_bone_euler("f4_pip", (-33.0, 0.0, 0.0), f)
        hand.set_pose_bone_euler("f4_dip", (-20.0, 0.0, 0.0), f)

        # Middle 3 (E3)
        f3_press = st["dep_e3"]
        hand.set_pose_bone_euler("f3_mcp", (-17.0 - 7.5 * f3_press, 0.0, 0.0), f)
        hand.set_pose_bone_euler("f3_pip", (-34.0 - 2.5 * f3_press, 0.0, 0.0), f)
        hand.set_pose_bone_euler("f3_dip", (-22.0, 0.0, 0.0), f)

        # Index 2 (resting softly curved over F3)
        hand.set_pose_bone_euler("f2_mcp", (-15.0, 0.0, -1.0), f)
        hand.set_pose_bone_euler("f2_pip", (-33.0, 0.0, 0.0), f)
        hand.set_pose_bone_euler("f2_dip", (-20.0, 0.0, 0.0), f)

        # Thumb 1 (G3 - aligned squarely over green G3 key at X ~ +44mm, low quiet hover on C3)
        f1_press = st["dep_g3"]
        hand.set_pose_bone_euler("f1_cmc", (-15.0 - 5.0 * f1_press, -6.0, -14.0), f)
        hand.set_pose_bone_euler("f1_mcp", (-8.0 - 2.0 * f1_press, 0.0, -2.0), f)
        hand.set_pose_bone_euler("f1_ip", (-5.0, 0.0, +2.0), f)

        # Drive rotation arc indicator from roll velocity (CCW blue -> pinky, CW emerald -> thumb)
        vel_norm = max(-1.0, min(1.0, st["droll_dt"] / 34.0))
        ccw_sock.default_value = max(0.0, -vel_norm)
        ccw_sock.keyframe_insert(data_path="default_value", frame=f)
        cw_sock.default_value = max(0.0, vel_norm)
        cw_sock.keyframe_insert(data_path="default_value", frame=f)

    # Elevated rear-3/4 axial camera: shows forearm axis, rotation arc, pinky C3, middle E3, AND thumb G3 cleanly!
    target = Vector((e3_x + 0.002, -0.010, 0.018))
    setup_studio_lighting(focus=target)

    dist = 0.64
    elev = math.radians(34.0)
    azim = math.radians(9.0)
    cam_loc = (
        target.x - dist * math.cos(elev) * math.sin(azim),
        target.y - dist * math.cos(elev) * math.cos(azim),
        target.z + dist * math.sin(elev),
    )
    create_aimed_camera("MainCam", cam_loc, (target.x, target.y, target.z), lens_mm=62.0)

    depsgraph = bpy.context.evaluated_depsgraph_get()
    for test_f, label in ((0, "C3(5)"), (12, "G3(1)"), (24, "E3(3)")):
        scene.frame_set(test_f)
        depsgraph.update()
        eval_arm = hand.armature_obj.evaluated_get(depsgraph)
        mw = eval_arm.matrix_world
        tips = {}
        for tag, bn in (("5", "f5_dip"), ("3", "f3_dip"), ("1", "f1_ip")):
            pt = mw @ eval_arm.pose.bones[bn].tail
            tips[tag] = f"({pt.x*1000:+.1f}, {pt.y*1000:+.1f}, {pt.z*1000:+.1f})mm"
        print(f"[Frame {test_f:02d} {label}] tips={tips} | keys X: C3={c3_x*1000:+.1f}, E3={e3_x*1000:+.1f}, G3={g3_x*1000:+.1f}mm")


def render_stills(out_dir: str) -> None:
    os.makedirs(out_dir, exist_ok=True)
    scene = bpy.context.scene
    for f, name in (
        (0, "01_c3_pinky5_supination"),
        (6, "02_roll_cw_mid"),
        (12, "03_g3_thumb1_pronation"),
        (24, "04_e3_middle3_crest"),
    ):
        scene.frame_set(f)
        scene.render.filepath = os.path.join(out_dir, f"{name}.png")
        bpy.ops.render.render(write_still=True)


def render_webp(out_webp: str, total_frames: int = 96, quality: int = 80) -> None:
    os.makedirs(os.path.dirname(os.path.abspath(out_webp)), exist_ok=True)
    scene = bpy.context.scene
    with tempfile.TemporaryDirectory(prefix="selfano_wr_") as tmpdir:
        for f in range(total_frames):
            scene.frame_set(f)
            scene.render.filepath = os.path.join(tmpdir, f"frame_{f:04d}.png")
            bpy.ops.render.render(write_still=True)

        cmd = [
            "ffmpeg", "-y",
            "-framerate", "30",
            "-i", os.path.join(tmpdir, "frame_%04d.png"),
            "-vcodec", "libwebp_anim",
            "-lossless", "0",
            "-compression_level", "5",
            "-q:v", str(quality),
            "-loop", "0",
            "-pix_fmt", "yuva420p",
            out_webp,
        ]
        subprocess.run(cmd, check=True)
        size_kb = os.path.getsize(out_webp) / 1024.0
        print(f"Encoded {out_webp} ({size_kb:.1f} KB)")


def main() -> None:
    argv = sys.argv
    if "--" in argv:
        argv = argv[argv.index("--") + 1 :]
    else:
        argv = []

    parser = argparse.ArgumentParser()
    parser.add_argument("--preview-stills", action="store_true")
    parser.add_argument("--stills-dir", default="/home/tuasananh/.gemini/antigravity/brain/85a09268-0214-41e3-ba18-cc0a5c51fcc8/scratch/prototype_wrist_rotation")
    parser.add_argument("--out", default="")
    parser.add_argument("--samples", type=int, default=32)
    args = parser.parse_args(argv)

    build_scene(width=640, height=300, samples=args.samples, total_frames=48)
    if args.preview_stills:
        render_stills(args.stills_dir)
    if args.out:
        render_webp(args.out, total_frames=48, quality=76)


if __name__ == "__main__":
    main()
