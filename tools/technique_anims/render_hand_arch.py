"""Render Selfano Unit 0 Lesson 1 Animation: Curved Hand Arch & Level Forearm Posture (found_hand_arch).

Demonstrates:
  - Level forearm -> neutral wrist -> smooth rounded MCP bridge (horizontal alignment filament)
  - Natural relaxed dome ("holding a soft 54mm ball" via subtle frosted-glass ghost sphere)
  - Calm breathing 5-finger legato weight-release wave across RH C4-D4-E4-F4-G4 with zero DIP collapse.
Seamless 3.20 s loop (80 frames @ 25 fps).
Biomechanics grounded in Pianote macro studio & Dr. Kate Boyd (Steinway grand).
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

import bmesh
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


def note_env(p: float, t_on: float, t_off: float, ramp: float = 0.04) -> float:
    if p < t_on - ramp or p > t_off + ramp:
        return 0.0
    if p < t_on:
        return smoothstep((p - (t_on - ramp)) / ramp)
    if p > t_off:
        return 1.0 - smoothstep((p - t_off) / ramp)
    return 1.0


def build_ghost_palm_sphere(center: Vector, radius: float = 0.025) -> bpy.types.Object:
    """Subtle frosted-glass 50-54mm soft sphere inside palm arch with Fresnel rim."""
    mesh = bpy.data.meshes.new("GhostPalmSphereMesh")
    bm = bmesh.new()
    bmesh.ops.create_uvsphere(bm, u_segments=28, v_segments=18, radius=radius)
    bm.to_mesh(mesh)
    bm.free()
    for poly in mesh.polygons:
        poly.use_smooth = True

    obj = bpy.data.objects.new("GhostPalmSphere", mesh)
    bpy.context.scene.collection.objects.link(obj)
    obj.location = center

    # Subtle Fresnel-rim frosted translucent shader (10% center, ~32% rim, zero harsh shadow)
    mat = bpy.data.materials.new("GhostPalmSphereMat")
    mat.use_nodes = True
    nt = mat.node_tree
    bsdf = nt.nodes.get("Principled BSDF")
    out_node = nt.nodes.get("Material Output")
    bsdf.inputs["Base Color"].default_value = (0.20, 0.80, 0.58, 1.0)
    bsdf.inputs["Roughness"].default_value = 0.25
    if "Emission Color" in bsdf.inputs:
        bsdf.inputs["Emission Color"].default_value = (0.16, 0.78, 0.55, 1.0)
        bsdf.inputs["Emission Strength"].default_value = 0.45

    lw = nt.nodes.new("ShaderNodeLayerWeight")
    lw.inputs["Blend"].default_value = 0.35
    mr = nt.nodes.new("ShaderNodeMapRange")
    mr.inputs["From Min"].default_value = 0.0
    mr.inputs["From Max"].default_value = 1.0
    mr.inputs["To Min"].default_value = 0.08
    mr.inputs["To Max"].default_value = 0.34
    nt.links.clear()
    nt.links.new(lw.outputs["Facing"], mr.inputs["Value"])
    nt.links.new(mr.outputs["Result"], bsdf.inputs["Alpha"])
    nt.links.new(bsdf.outputs["BSDF"], out_node.inputs["Surface"])
    obj.data.materials.append(mat)
    # Disable shadow casting so the ghost sphere never darkens the white keys!
    obj.visible_shadow = False
    return obj


def build_scene(width: int = 640, height: int = 300, samples: int = 32, total_frames: int = 80) -> None:
    clear_scene()
    scene = configure_cycles_render(width=width, height=height, fps=25, samples=samples, transparent=True)
    scene.frame_start = 0
    scene.frame_end = total_frames - 1

    # Origin at E4 (MIDI 64): C4=-47mm, D4=-23.5mm, E4=0mm, F4=+23.5mm, G4=+47mm
    origin_midi = 64
    e4_x = key_center_x(64, origin_midi)

    keybed = PianoKeybedRig(
        midi_min=59,  # B3
        midi_max=71,  # B4
        origin_midi=origin_midi,
        highlight_midis={
            60: (0.10, 0.74, 0.46),  # C4
            62: (0.12, 0.68, 0.56),  # D4
            64: (0.12, 0.62, 0.72),  # E4
            65: (0.14, 0.56, 0.88),  # F4
            67: (0.14, 0.50, 0.96),  # G4
        },
    )

    hand = StudioHandRig(side="R", name_prefix="RH_Arch")

    # Calibrated resting placement: level wrist at Z = +0.056m, all 5 curved pads kissing C4-G4
    base_x = +0.002
    base_y = -0.092
    base_z = 0.056

    # 1. Subtle horizontal forearm -> wrist -> MCP alignment guide line (proving dead-level posture!)
    guide_pts = [
        Vector((base_x - 0.042, base_y - 0.140, base_z + 0.006)),
        Vector((base_x - 0.042, base_y - 0.050, base_z + 0.006)),
        Vector((base_x - 0.042, base_y + 0.045, base_z + 0.006)),
        Vector((base_x - 0.042, base_y + 0.092, base_z + 0.006)),
    ]
    guide_obj, guide_sock = build_motion_ribbon(
        "LevelPostureGuide", guide_pts, accent_rgb=(0.14, 0.76, 0.52), tube_r=0.0014, with_arrowhead=False
    )
    guide_obj.visible_shadow = False
    guide_sock.default_value = 0.68

    # 2. Subtle frosted-glass soft sphere nestled cleanly inside the hollow palm dome (zero finger clipping)
    sphere = build_ghost_palm_sphere(Vector((base_x + 0.004, base_y + 0.078, 0.022)), radius=0.021)

    # 5-finger legato weight-transfer wave across C4 -> D4 -> E4 -> F4 -> G4 with calm rest at loop seam
    for f in range(total_frames):
        p = f / total_frames

        # Soft overlapping legato envelopes (~15% overlap between consecutive fingers!)
        d1 = note_env(p, 0.14, 0.29, ramp=0.045)  # C4 (1)
        d2 = note_env(p, 0.27, 0.43, ramp=0.045)  # D4 (2)
        d3 = note_env(p, 0.41, 0.57, ramp=0.045)  # E4 (3)
        d4 = note_env(p, 0.55, 0.71, ramp=0.045)  # F4 (4)
        d5 = note_env(p, 0.69, 0.85, ramp=0.045)  # G4 (5)

        for midi, d in ((60, d1), (62, d2), (64, d3), (65, d4), (67, d5)):
            keybed.keyframe_key(midi, f, d)

        # Gentle breathing buoyancy (+2mm inhale before C4, -2mm elastic cushion on keybed drops)
        any_down = max(d1, d2, d3, d4, d5)
        breath = 0.0020 * math.sin(2.0 * math.pi * p) - 0.0022 * any_down
        # Subtle Taubman balance roll (-3.5 deg toward thumb C4 -> +4.0 deg toward pinky G4)
        roll = -3.5 * d1 - 1.2 * d2 + 0.0 * d3 + 2.0 * d4 + 4.0 * d5

        hand.set_root_transform(loc=(base_x, base_y, base_z + breath), frame=f)
        hand.set_pose_bone_euler("forearm_roll", (0.0, roll, 0.0), f)
        hand.set_pose_bone_euler("wrist", (1.5 - any_down * 2.0, 0.0, 0.0), f)
        hand.set_pose_bone_euler("palm", (-3.5, 0.0, 0.0), f)

        # Natural open arch: MCP carries the press (+9-10 deg), PIP/DIP hold firm & convex (never clawed 90 deg!)
        # Thumb (1 on C4): radial edge contact, CMC carries drop
        hand.set_pose_bone_euler("f1_cmc", (-15.0 - 7.5 * d1, +10.0, +4.0), f)
        hand.set_pose_bone_euler("f1_mcp", (-8.0 - 2.0 * d1, 0.0, +2.0), f)
        hand.set_pose_bone_euler("f1_ip", (-6.0, 0.0, -2.0), f)

        # Index (2 on D4)
        hand.set_pose_bone_euler("f2_mcp", (-16.0 - 10.0 * d2, 0.0, 0.0), f)
        hand.set_pose_bone_euler("f2_pip", (-32.0 - 3.0 * d2, 0.0, 0.0), f)
        hand.set_pose_bone_euler("f2_dip", (-20.0 - 2.0 * d2, 0.0, 0.0), f)

        # Middle (3 on E4)
        hand.set_pose_bone_euler("f3_mcp", (-18.0 - 10.0 * d3, 0.0, 0.0), f)
        hand.set_pose_bone_euler("f3_pip", (-35.0 - 3.0 * d3, 0.0, 0.0), f)
        hand.set_pose_bone_euler("f3_dip", (-22.0 - 2.0 * d3, 0.0, 0.0), f)

        # Ring (4 on F4)
        hand.set_pose_bone_euler("f4_mcp", (-17.0 - 10.0 * d4, 0.0, 0.0), f)
        hand.set_pose_bone_euler("f4_pip", (-34.0 - 3.0 * d4, 0.0, 0.0), f)
        hand.set_pose_bone_euler("f4_dip", (-20.0 - 2.0 * d4, 0.0, 0.0), f)

        # Pinky (5 on G4): firm rounded arch, zero outer collapse
        hand.set_pose_bone_euler("f5_mcp", (-16.0 - 9.0 * d5, 0.0, -3.0), f)
        hand.set_pose_bone_euler("f5_pip", (-26.0 - 3.0 * d5, 0.0, 0.0), f)
        hand.set_pose_bone_euler("f5_dip", (-18.0 - 2.0 * d5, 0.0, 0.0), f)

        # Ghost sphere breathes softly with the hand arch
        sc = 1.0 + 0.025 * math.sin(2.0 * math.pi * p)
        sphere.scale = Vector((sc, sc, sc))
        sphere.keyframe_insert(data_path="scale", frame=f)

    # Radial Side-3/4 Camera (~56 deg bass azimuth, 16 deg elevation, 72mm lens — matches Pianote + Kate Boyd!)
    target = Vector((e4_x - 0.008, -0.020, 0.024))
    setup_studio_lighting(focus=target)

    dist = 0.68
    elev = math.radians(17.0)
    azim = math.radians(56.0)
    cam_loc = (
        target.x - dist * math.cos(elev) * math.sin(azim),
        target.y - dist * math.cos(elev) * math.cos(azim),
        target.z + dist * math.sin(elev),
    )
    create_aimed_camera("MainCam", cam_loc, (target.x, target.y, target.z), lens_mm=72.0)

    depsgraph = bpy.context.evaluated_depsgraph_get()
    for test_f, lbl in ((0, "RestDome"), (16, "C4_Thumb"), (39, "E4_Middle"), (62, "G4_Pinky")):
        scene.frame_set(test_f)
        depsgraph.update()
        eval_arm = hand.armature_obj.evaluated_get(depsgraph)
        mw = eval_arm.matrix_world
        t1 = mw @ eval_arm.pose.bones["f1_ip"].tail
        t3 = mw @ eval_arm.pose.bones["f3_dip"].tail
        t5 = mw @ eval_arm.pose.bones["f5_dip"].tail
        print(f"[Frame {test_f:02d} {lbl}] f1=({t1.x*1000:+.1f},{t1.z*1000:+.1f}) f3=({t3.x*1000:+.1f},{t3.z*1000:+.1f}) f5=({t5.x*1000:+.1f},{t5.z*1000:+.1f})mm")


def render_stills(out_dir: str) -> None:
    os.makedirs(out_dir, exist_ok=True)
    scene = bpy.context.scene
    for f, name in ((0, "01_rest_arch"), (16, "02_c4_thumb"), (39, "03_e4_middle"), (62, "04_g4_pinky")):
        scene.frame_set(f)
        scene.render.filepath = os.path.join(out_dir, f"{name}.png")
        bpy.ops.render.render(write_still=True)


def render_webp(out_webp: str, total_frames: int = 80, quality: int = 76) -> None:
    os.makedirs(os.path.dirname(os.path.abspath(out_webp)), exist_ok=True)
    scene = bpy.context.scene
    with tempfile.TemporaryDirectory(prefix="selfano_ha_") as tmpdir:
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
    parser.add_argument("--stills-dir", default="/home/tuasananh/.gemini/antigravity/brain/85a09268-0214-41e3-ba18-cc0a5c51fcc8/scratch/prototype_hand_arch")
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
