"""Render Selfano Unit 0 Lesson 5 Animation: Legato Arm-Weight Transfer vs. Crisp Staccato (found_legato_touch).

Part A (0%-52%): Smooth overlapping Legato RH C4->D4->E4->F4 (1-2-3-4) with positive KOT (~75ms overlap,
                 emerald bridged key glow, quiet idle fingers on keytops, supple wrist breath).
Part B (56%-96%): Crisp Staccato RH C4->D4->E4->F4 starting ON key surface -> compact ~16mm elastic
                  wrist-led upward rebound with unmistakable daylight gap & sky-blue short pulse.
Seamless 4.00 s loop (100 frames @ 25 fps).
Biomechanics grounded in Kate Boyd (The Piano Prof) & Graham Fitch (Pianist Magazine / Steinway).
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


def note_env(p: float, t_on: float, t_off: float, r_in: float = 0.025, r_out: float = 0.025) -> float:
    if p < t_on - r_in or p > t_off + r_out:
        return 0.0
    if p < t_on:
        return smoothstep((p - (t_on - r_in)) / r_in)
    if p > t_off:
        return 1.0 - smoothstep((p - t_off) / r_out)
    return 1.0


def build_scene(width: int = 640, height: int = 300, samples: int = 32, total_frames: int = 100) -> None:
    clear_scene()
    scene = configure_cycles_render(width=width, height=height, fps=25, samples=samples, transparent=True)
    scene.frame_start = 0
    scene.frame_end = total_frames - 1

    # Origin at E4 (MIDI 64): C4=-47mm, D4=-23.5mm, E4=0mm, F4=+23.5mm
    origin_midi = 64
    c4_x = key_center_x(60, origin_midi)
    d4_x = key_center_x(62, origin_midi)
    e4_x = key_center_x(64, origin_midi)
    f4_x = key_center_x(65, origin_midi)

    # Keys glow Emerald in Part A (Legato) and crisp Sky Blue in Part B (Staccato) via dual-color shader or clean emerald/blue highlight!
    # We'll use crisp emerald for C4..F4 key glow and switch a sleek overhead ribbon (emerald connected arc in Part A vs crisp blue bounce arrow in Part B)!
    keybed = PianoKeybedRig(
        midi_min=59,  # B3
        midi_max=70,  # Bb4
        origin_midi=origin_midi,
        highlight_midis={
            60: (0.10, 0.74, 0.46),
            62: (0.10, 0.74, 0.46),
            64: (0.10, 0.74, 0.46),
            65: (0.10, 0.74, 0.46),
        },
    )

    hand = StudioHandRig(side="R", name_prefix="RH_LegatoStaccato")

    # Visual cue 1 (Part A Legato): Smooth continuous emerald wave ribbon linking C4->D4->E4->F4 just above front key edges!
    leg_pts = [
        Vector((c4_x, 0.012, 0.008)),
        Vector((d4_x, 0.012, 0.011)),
        Vector((e4_x, 0.012, 0.011)),
        Vector((f4_x, 0.012, 0.008)),
    ]
    leg_obj, leg_sock = build_motion_ribbon(
        "LegatoBridgeRibbon", leg_pts, accent_rgb=(0.08, 0.76, 0.44), tube_r=0.0020, with_arrowhead=True
    )
    leg_obj.visible_shadow = False

    # Visual cue 2 (Part B Staccato): Crisp upward sky-blue elastic rebound arrow cleanly framed beside wrist
    stac_pts = [
        Vector((e4_x - 0.032, -0.112, 0.062)),
        Vector((e4_x - 0.032, -0.112, 0.074)),
        Vector((e4_x - 0.032, -0.112, 0.084)),
    ]
    stac_obj, stac_sock = build_motion_ribbon(
        "StaccatoBounceArrow", stac_pts, accent_rgb=(0.12, 0.56, 0.98), tube_r=0.0022, with_arrowhead=True
    )
    stac_obj.visible_shadow = False

    base_x = +0.002
    base_y = -0.092
    base_z = 0.056

    # Part A (0%..52%): Legato overlapping walking arm weight (4 notes @ ~12% each, +2.5% = ~100ms clear overlap!)
    # Part B (56%..96%): Staccato crisp key-surface press + +22mm compact elastic wrist-led bounce (clear daylight!)
    wrist_z_knots = [
        # Part A: Legato supple breath (±3.5mm, never lifting off keys!)
        (0.00,  0.000),
        (0.04, -0.003),  # C4 weight settle
        (0.15,  0.000),  # C4+D4 overlap
        (0.28, +0.002),  # D4+E4 overlap
        (0.41, +0.003),  # E4+F4 overlap
        (0.51, +0.005),  # phrase follow-through release
        (0.55,  0.000),  # settle ON key surface for Part B Staccato!
        # Part B: 4 crisp staccato pulses (start ON surface 0mm -> brief -2mm -> +22mm crisp rebound apex!)
        (0.57, -0.002),  # C4 hit
        (0.61, +0.022),  # C4 crisp rebound apex (clear ~16mm fingertip daylight!)
        (0.65,  0.000),  # D4 land ON surface
        (0.67, -0.002),  # D4 hit
        (0.71, +0.022),  # D4 crisp rebound apex
        (0.75,  0.000),  # E4 land ON surface
        (0.77, -0.002),  # E4 hit
        (0.81, +0.022),  # E4 crisp rebound apex
        (0.85,  0.000),  # F4 land ON surface
        (0.87, -0.002),  # F4 hit
        (0.92, +0.022),  # F4 final crisp rebound apex
        (0.97, +0.005),  # smooth wrap descent onto C4 surface
        (1.00,  0.000),
    ]

    # Gentle loose trailing wrist hinge (-3.5 deg on rebound so fingertips lift cleanly ~16mm off white keys!)
    wrist_pitch_knots = [
        (0.00,  0.0), (0.04, +2.0), (0.42, -1.5), (0.55,  0.0),
        (0.57, +2.5), (0.61, -3.5), (0.65,  0.0),
        (0.67, +2.5), (0.71, -3.5), (0.75,  0.0),
        (0.77, +2.5), (0.81, -3.5), (0.85,  0.0),
        (0.87, +2.5), (0.92, -3.5), (0.97, -1.5), (1.00, 0.0),
    ]

    # Subtle forearm alignment glide tracking behind active finger (1 -> 2 -> 3 -> 4)
    arm_x_knots = [
        (0.00, -0.006), (0.14, -0.002), (0.27, +0.003), (0.40, +0.008), (0.50, +0.009),
        (0.55, -0.006), (0.65, -0.002), (0.75, +0.003), (0.85, +0.008), (0.93, +0.006), (1.00, -0.006),
    ]

    for f in range(total_frames):
        p = f / total_frames

        # Part A Legato overlapping key envelopes (strict adjacent overlap: C4+D4 at p=0.14, D4+E4 at 0.27, E4+F4 at 0.40!)
        leg_c4 = note_env(p, 0.025, 0.155, r_in=0.020, r_out=0.022)
        leg_d4 = note_env(p, 0.135, 0.285, r_in=0.020, r_out=0.022)
        leg_e4 = note_env(p, 0.265, 0.415, r_in=0.020, r_out=0.022)
        leg_f4 = note_env(p, 0.395, 0.505, r_in=0.020, r_out=0.022)

        # Part B Staccato crisp short pulses (0% overlap, rapid 35ms snap release -> wide daylight gap!)
        stac_c4 = note_env(p, 0.562, 0.578, r_in=0.010, r_out=0.012)
        stac_d4 = note_env(p, 0.662, 0.678, r_in=0.010, r_out=0.012)
        stac_e4 = note_env(p, 0.762, 0.778, r_in=0.010, r_out=0.012)
        stac_f4 = note_env(p, 0.862, 0.878, r_in=0.010, r_out=0.012)

        c4 = max(leg_c4, stac_c4)
        d4 = max(leg_d4, stac_d4)
        e4 = max(leg_e4, stac_e4)
        f4 = max(leg_f4, stac_f4)

        keybed.keyframe_key(60, f, c4)
        keybed.keyframe_key(62, f, d4)
        keybed.keyframe_key(64, f, e4)
        keybed.keyframe_key(65, f, f4)

        wz = eval_piecewise(p, wrist_z_knots)
        wp = eval_piecewise(p, wrist_pitch_knots)
        ax = eval_piecewise(p, arm_x_knots)

        hand.set_root_transform(loc=(base_x + ax, base_y, base_z + wz), frame=f)

        # Subtle radial-to-ulnar weight roll (-3.5 deg on C4 -> +3.5 deg on F4)
        roll = -3.5 * c4 - 1.0 * d4 + 1.5 * e4 + 3.5 * f4
        hand.set_pose_bone_euler("forearm_roll", (0.0, roll, 0.0), f)
        hand.set_pose_bone_euler("wrist", (wp, 0.0, 0.0), f)
        hand.set_pose_bone_euler("palm", (-3.5, 0.0, 0.0), f)

        # Fingers keep intact curved arch throughout BOTH Legato and Staccato (zero typewriter lift, zero DIP collapse!)
        hand.set_pose_bone_euler("f1_cmc", (-15.0 - 7.5 * c4, +10.0, +4.0), f)
        hand.set_pose_bone_euler("f1_mcp", (-8.0 - 2.0 * c4, 0.0, +2.0), f)
        hand.set_pose_bone_euler("f1_ip", (-6.0, 0.0, -2.0), f)

        hand.set_pose_bone_euler("f2_mcp", (-16.0 - 10.0 * d4, 0.0, 0.0), f)
        hand.set_pose_bone_euler("f2_pip", (-33.0 - 3.0 * d4, 0.0, 0.0), f)
        hand.set_pose_bone_euler("f2_dip", (-20.0 - 2.0 * d4, 0.0, 0.0), f)

        hand.set_pose_bone_euler("f3_mcp", (-18.0 - 10.0 * e4, 0.0, 0.0), f)
        hand.set_pose_bone_euler("f3_pip", (-35.0 - 3.0 * e4, 0.0, 0.0), f)
        hand.set_pose_bone_euler("f3_dip", (-22.0 - 2.0 * e4, 0.0, 0.0), f)

        hand.set_pose_bone_euler("f4_mcp", (-17.0 - 10.0 * f4, 0.0, 0.0), f)
        hand.set_pose_bone_euler("f4_pip", (-34.0 - 3.0 * f4, 0.0, 0.0), f)
        hand.set_pose_bone_euler("f4_dip", (-20.0 - 2.0 * f4, 0.0, 0.0), f)

        hand.set_pose_bone_euler("f5_mcp", (-16.0, 0.0, -3.0), f)
        hand.set_pose_bone_euler("f5_pip", (-28.0, 0.0, 0.0), f)
        hand.set_pose_bone_euler("f5_dip", (-18.0, 0.0, 0.0), f)

        # Cue visibility: Emerald connected ribbon glows during Part A Legato; Blue upward bounce arrow pulses during Part B Staccato rebounds!
        leg_a = note_env(p, 0.03, 0.49, r_in=0.03, r_out=0.04) * 0.88
        leg_sock.default_value = leg_a
        leg_sock.keyframe_insert(data_path="default_value", frame=f)

        stac_bounce = max(0.0, (wz - 0.004) / 0.013) if p >= 0.55 else 0.0
        stac_sock.default_value = min(0.95, stac_bounce * 0.92)
        stac_sock.keyframe_insert(data_path="default_value", frame=f)
        stac_obj.location = Vector((0.0, 0.0, 0.008 * stac_bounce))
        stac_obj.keyframe_insert(data_path="location", frame=f)

    # Hybrid Side-3/4 Close-Up (~36 deg treble-right azimuth, 17 deg elevation, 75mm lens)
    target = Vector((0.5 * (d4_x + e4_x) + 0.005, -0.010, 0.022))
    setup_studio_lighting(focus=target)

    dist = 0.66
    elev = math.radians(17.5)
    azim = math.radians(-34.0)  # treble-right 3/4 view matching Graham Fitch + low key-edge elevation!
    cam_loc = (
        target.x - dist * math.cos(elev) * math.sin(azim),
        target.y - dist * math.cos(elev) * math.cos(azim),
        target.z + dist * math.sin(elev),
    )
    create_aimed_camera("MainCam", cam_loc, (target.x, target.y, target.z), lens_mm=74.0)

    depsgraph = bpy.context.evaluated_depsgraph_get()
    for test_f, lbl in ((14, "LegatoOverlap_C4D4"), (40, "LegatoOverlap_E4F4"), (67, "StaccatoHit_D4"), (71, "StaccatoAirGap")):
        scene.frame_set(test_f)
        depsgraph.update()
        eval_arm = hand.armature_obj.evaluated_get(depsgraph)
        mw = eval_arm.matrix_world
        t2 = mw @ eval_arm.pose.bones["f2_dip"].tail
        print(f"[Frame {test_f:02d} {lbl}] f2=({t2.x*1000:+.1f},{t2.z*1000:+.1f})mm")


def render_stills(out_dir: str) -> None:
    os.makedirs(out_dir, exist_ok=True)
    scene = bpy.context.scene
    for f, name in (
        (14, "01_legato_overlap_c4d4"),
        (40, "02_legato_overlap_e4f4"),
        (67, "03_staccato_hit_d4"),
        (71, "04_staccato_rebound_gap"),
    ):
        scene.frame_set(f)
        scene.render.filepath = os.path.join(out_dir, f"{name}.png")
        bpy.ops.render.render(write_still=True)


def render_webp(out_webp: str, total_frames: int = 100, quality: int = 76) -> None:
    os.makedirs(os.path.dirname(os.path.abspath(out_webp)), exist_ok=True)
    scene = bpy.context.scene
    with tempfile.TemporaryDirectory(prefix="selfano_lt_") as tmpdir:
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
    parser.add_argument("--stills-dir", default="/home/tuasananh/.gemini/antigravity/brain/85a09268-0214-41e3-ba18-cc0a5c51fcc8/scratch/prototype_legato_touch")
    parser.add_argument("--out", default="")
    parser.add_argument("--samples", type=int, default=32)
    args = parser.parse_args(argv)

    build_scene(width=640, height=300, samples=args.samples, total_frames=100)
    if args.preview_stills:
        render_stills(args.stills_dir)
    if args.out:
        render_webp(args.out, total_frames=100)


if __name__ == "__main__":
    main()
