"""Render Selfano Unit 0 Lesson 6 & Romantic Animation: Syncopated Sustain Pedal (found_syncopated_pedal).

Demonstrates:
  - Right foot (sculpted anatomical studio clay, zero heel-shoe distortion) with HEEL PLANTED AT Z=0
    throughout the entire loop, and BALL OF FOOT in continuous 0mm contact on the rounded satin-brass
    damper pedal tip (ebony grand piano lyre + red felt slots + stationary middle/left pedals as height reference).
  - Exact syncopated timing across 2 even chord changes (1.80s each = 3.60s loop, 90 frames @ 25 fps):
      Chord beacon strikes -> Foot dorsiflexes UP cleanly (~15 deg / 24mm travel) clearing sustain halo ->
      ~250ms later foot smoothly catches DOWN blooming the teal sustain halo while chord beacon releases!
Biomechanics grounded in Pianote studio brass-lyre close-up & Accelerando Piano barefoot side-profile anatomy.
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
from mathutils import Euler, Matrix, Vector

from studio_rig import (
    _add_capsule_loft,
    _add_ellipsoid,
    _make_principled_material,
    clear_scene,
    configure_cycles_render,
    create_aimed_camera,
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


def build_emissive_value_mat(
    name: str,
    off_rgb: Tuple[float, float, float],
    on_rgb: Tuple[float, float, float],
    max_emission: float = 2.0,
    min_alpha: float = 0.20,
    max_alpha: float = 0.92,
) -> tuple[bpy.types.Material, bpy.types.NodeSocket]:
    mat = bpy.data.materials.new(name)
    mat.use_nodes = True
    nt = mat.node_tree
    bsdf = nt.nodes.get("Principled BSDF")
    out_node = nt.nodes.get("Material Output")
    bsdf.inputs["Roughness"].default_value = 0.25

    val = nt.nodes.new("ShaderNodeValue")
    val.outputs[0].default_value = 0.0

    mix = nt.nodes.new("ShaderNodeMix")
    mix.data_type = "RGBA"
    mix.inputs["A"].default_value = (*off_rgb, 1.0)
    mix.inputs["B"].default_value = (*on_rgb, 1.0)

    alpha_map = nt.nodes.new("ShaderNodeMapRange")
    alpha_map.inputs["From Min"].default_value = 0.0
    alpha_map.inputs["From Max"].default_value = 1.0
    alpha_map.inputs["To Min"].default_value = min_alpha
    alpha_map.inputs["To Max"].default_value = max_alpha

    nt.links.clear()
    nt.links.new(val.outputs[0], mix.inputs["Factor"])
    nt.links.new(mix.outputs["Result"], bsdf.inputs["Base Color"])
    nt.links.new(val.outputs[0], alpha_map.inputs["Value"])
    nt.links.new(alpha_map.outputs["Result"], bsdf.inputs["Alpha"])
    if "Emission Color" in bsdf.inputs:
        bsdf.inputs["Emission Color"].default_value = (*on_rgb, 1.0)
        mul = nt.nodes.new("ShaderNodeMath")
        mul.operation = "MULTIPLY"
        mul.inputs[1].default_value = max_emission
        nt.links.new(val.outputs[0], mul.inputs[0])
        nt.links.new(mul.outputs[0], bsdf.inputs["Emission Strength"])
    nt.links.new(bsdf.outputs["BSDF"], out_node.inputs["Surface"])
    return mat, val.outputs[0]


def build_pedal_lyre() -> bpy.types.Object:
    """Build sleek ebony grand-piano pedal lyre + 3 satin brass pedals (damper pivots at lyre interior).

    Coordinate convention (side profile):
      Floor plane: Z = 0.0
      +X : Pianist heel (-X) -> Piano pedal lyre (+X)
      +Y : Depth (damper pedal closest to viewer at Y=-0.068, sostenuto Y=0.0, una corda Y=+0.068)
      +Z : Upward (pedal rest height Z = 0.070m, full depression Z = 0.046m -> 24mm travel!)
    """
    scene = bpy.context.scene
    mat_ebony = _make_principled_material("LyreEbonyMat", (0.025, 0.028, 0.036, 1.0), roughness=0.22, coat_weight=0.55)
    mat_brass = _make_principled_material("SatinBrassMat", (0.82, 0.62, 0.22, 1.0), roughness=0.24, metallic=0.92, coat_weight=0.20)
    mat_felt = _make_principled_material("LyreRedFeltMat", (0.36, 0.03, 0.04, 1.0), roughness=0.92)
    mat_floor_strip = _make_principled_material("StudioFloorBarMat", (0.12, 0.14, 0.18, 1.0), roughness=0.65)

    def _box(name: str, size: tuple[float, float, float], loc: tuple[float, float, float],
             mat: bpy.types.Material, bevel: float = 0.003) -> bpy.types.Object:
        mesh = bpy.data.meshes.new(name + "Mesh")
        bm = bmesh.new()
        bmesh.ops.create_cube(bm, size=1.0)
        bmesh.ops.scale(bm, vec=Vector(size), verts=bm.verts)
        bmesh.ops.bevel(bm, geom=list(bm.edges), offset=bevel, segments=2, affect="EDGES", clamp_overlap=True)
        bm.to_mesh(mesh)
        bm.free()
        obj = bpy.data.objects.new(name, mesh)
        scene.collection.objects.link(obj)
        obj.location = Vector(loc)
        obj.data.materials.append(mat)
        return obj

    # Sleek minimalist floor grounding plinth (proves planted heel Z=0 clearly on transparent alpha!)
    _box("FloorPlinth", (0.44, 0.22, 0.010), (-0.02, 0.0, -0.005), mat_floor_strip, bevel=0.0025)

    # Ebony grand piano lyre box sitting at X = +0.165 m
    _box("LyreBox", (0.072, 0.210, 0.115), (0.165, 0.0, 0.068), mat_ebony, bevel=0.004)
    # Two vertical lyre columns rising cleanly behind box
    _box("LyreColL", (0.028, 0.026, 0.130), (0.175, +0.075, 0.185), mat_ebony, bevel=0.003)
    _box("LyreColR", (0.028, 0.026, 0.130), (0.175, -0.075, 0.185), mat_ebony, bevel=0.003)
    # Red felt slot collars where brass pedals exit the ebony box
    for y_ped in (-0.066, 0.0, +0.066):
        _box(f"FeltSlot_{y_ped:+.3f}", (0.012, 0.024, 0.044), (0.129, y_ped, 0.066), mat_felt, bevel=0.001)

    def _build_brass_pedal(name: str, y_pos: float) -> bpy.types.Object:
        """Curved satin brass pedal with rounded spoon tip; origin at internal pivot X=0.165, Z=0.070."""
        bm = bmesh.new()
        # Local X runs from 0 (internal pivot) to -0.135 (rounded spoon tip at world X = +0.030!)
        # Shaft
        _add_capsule_loft(
            bm,
            Vector((0.000, 0.0, 0.000)),
            Vector((-0.095, 0.0, -0.002)),
            rx0=0.0085, rz0=0.0065,
            rx1=0.0095, rz1=0.0060,
            rings=8, segs=16, cap_start=True, cap_end=True,
        )
        # Flared rounded brass spoon tip (world X ~ +0.030 .. +0.070, top surface at Z = +0.070m rest!)
        _add_ellipsoid(bm, Vector((-0.118, 0.0, -0.002)), (0.028, 0.017, 0.0055))
        mesh = bpy.data.meshes.new(name + "Mesh")
        bm.to_mesh(mesh)
        bm.free()
        for poly in mesh.polygons:
            poly.use_smooth = True
        obj = bpy.data.objects.new(name, mesh)
        scene.collection.objects.link(obj)
        obj.location = Vector((0.165, y_pos, 0.066))
        obj.data.materials.append(mat_brass)
        return obj

    # Stationary benchmark pedals (una corda & sostenuto) + animated right damper pedal!
    _build_brass_pedal("Pedal_UnaCorda", +0.066)
    _build_brass_pedal("Pedal_Sostenuto", 0.000)
    damper_pedal = _build_brass_pedal("Pedal_Damper", -0.066)
    return damper_pedal


def build_sculpted_right_foot() -> tuple[bpy.types.Object, bpy.types.Object]:
    """Build ONE seamless sculpted studio-clay Shin + Ankle + Right Foot bound to a 2-bone Armature.

    Heel rests anchored at Z=0.000 across 100% of frames; smooth ankle skinning blends shin -> foot
    so ankle dorsiflexion/plantarflexion bends organically with ZERO detachment or seam!
    """
    scene = bpy.context.scene
    heel_x = -0.118
    ped_y = -0.066
    ankle_pt = Vector((heel_x + 0.024, ped_y, 0.066))

    # 1. Build 2-bone Armature (shin fixed -> foot pivoting organically around ankle/heel hinge)
    arm_data = bpy.data.armatures.new("FootAnkleArmature")
    arm_obj = bpy.data.objects.new("FootAnkleRig", arm_data)
    scene.collection.objects.link(arm_obj)
    bpy.context.view_layer.objects.active = arm_obj
    bpy.ops.object.mode_set(mode="EDIT")
    eb = arm_data.edit_bones

    b_shin = eb.new("shin")
    b_shin.head = Vector((heel_x - 0.004, ped_y, 0.270))
    b_shin.tail = ankle_pt
    b_shin.align_roll(Vector((1.0, 0.0, 0.0)))

    b_foot = eb.new("foot")
    b_foot.head = Vector((heel_x + 0.012, ped_y, 0.024))  # low calcaneus/ankle pivot keeps heel glued at Z=0!
    b_foot.tail = Vector((heel_x + 0.165, ped_y, 0.056))
    b_foot.parent = b_shin
    b_foot.use_connect = False
    b_foot.align_roll(Vector((0.0, 0.0, 1.0)))

    bpy.ops.object.mode_set(mode="OBJECT")
    for pb in arm_obj.pose.bones:
        pb.rotation_mode = "XYZ"

    # 2. Build ONE unified seamless Shin + Ankle + Foot mesh (rest pose = pedal FULLY DOWN at Z=0.046!)
    bm = bmesh.new()
    # Lower shin descending cleanly into ankle
    _add_capsule_loft(
        bm,
        Vector((heel_x - 0.002, ped_y, 0.255)),
        Vector((heel_x + 0.024, ped_y, 0.042)),
        rx0=0.036, rz0=0.034,
        rx1=0.025, rz1=0.025,
        rings=10, segs=22, cap_start=False, cap_end=True,
    )
    # Planted heel (calcaneus resting flat on floor plinth Z=0!)
    _add_ellipsoid(bm, Vector((heel_x + 0.020, ped_y, 0.024)), (0.031, 0.027, 0.024))
    # Sculpted instep & sole (graceful anatomical arch sloping softly up to brass pedal tip at X=+0.045!)
    _add_capsule_loft(
        bm,
        Vector((heel_x + 0.026, ped_y, 0.030)),
        Vector((heel_x + 0.155, ped_y, 0.062)),
        rx0=0.027, rz0=0.026,
        rx1=0.035, rz1=0.016,
        rings=10, segs=20, cap_start=True, cap_end=True, bulge_mid=0.002,
    )
    # Metatarsal ball pad (contacts rounded brass pedal tip cleanly at Z=+0.046!)
    _add_ellipsoid(bm, Vector((heel_x + 0.160, ped_y, 0.059)), (0.030, 0.036, 0.015))
    # Compact rounded forefoot/toe cap
    _add_capsule_loft(
        bm,
        Vector((heel_x + 0.162, ped_y + 0.002, 0.061)),
        Vector((heel_x + 0.200, ped_y + 0.004, 0.070)),
        rx0=0.034, rz0=0.013,
        rx1=0.024, rz1=0.009,
        rings=6, segs=18, cap_start=True, cap_end=True,
    )

    foot_mesh = bpy.data.meshes.new("StudioFootLegMesh")
    bm.to_mesh(foot_mesh)
    bm.free()
    foot_obj = bpy.data.objects.new("StudioFootLeg", foot_mesh)
    scene.collection.objects.link(foot_obj)
    foot_obj.parent = arm_obj

    bpy.context.view_layer.objects.active = foot_obj
    foot_obj.select_set(True)
    remesh = foot_obj.modifiers.new("VoxelFuse", type="REMESH")
    remesh.mode = "VOXEL"
    remesh.voxel_size = 0.0020
    remesh.use_smooth_shade = True
    bpy.ops.object.modifier_apply(modifier=remesh.name)
    sm = foot_obj.modifiers.new("ClaySmooth", type="SMOOTH")
    sm.factor = 0.50
    sm.iterations = 5
    bpy.ops.object.modifier_apply(modifier=sm.name)
    for poly in foot_obj.data.polygons:
        poly.use_smooth = True
    foot_obj.select_set(False)

    # Smooth analytical skinning: smooth transition across ankle crease (Z = 0.048..0.098 and X around heel+0.045)
    vg_shin = foot_obj.vertex_groups.new(name="shin")
    vg_foot = foot_obj.vertex_groups.new(name="foot")
    for v in foot_obj.data.vertices:
        p = v.co
        # Smooth blend: vertices clearly on forefoot (x > heel_x + 0.055) or low heel (z < 0.045) belong to foot;
        # vertices high up on shin (z > 0.095) belong 100% to shin; ankle zone blends smoothly!
        t_z = max(0.0, min(1.0, (p.z - 0.045) / 0.055))
        t_x = max(0.0, min(1.0, ((heel_x + 0.058) - p.x) / 0.036))
        w_shin = t_z * t_x
        w_foot = 1.0 - w_shin
        if w_shin > 0.005:
            vg_shin.add([v.index], w_shin, "REPLACE")
        if w_foot > 0.005:
            vg_foot.add([v.index], w_foot, "REPLACE")

    am = foot_obj.modifiers.new("Armature", type="ARMATURE")
    am.object = arm_obj
    cs = foot_obj.modifiers.new("CorrectiveSmooth", type="CORRECTIVE_SMOOTH")
    cs.factor = 0.65
    cs.iterations = 8
    cs.smooth_type = "LENGTH_WEIGHTED"

    foot_mat = _make_principled_material(
        "StudioFootClayMat", (0.44, 0.27, 0.19, 1.0), roughness=0.46, coat_weight=0.05, subsurface_weight=0.10
    )
    foot_obj.data.materials.append(foot_mat)

    # Sleek slate trouser cuff finishing upper shin
    bm_cuff = bmesh.new()
    _add_capsule_loft(
        bm_cuff,
        Vector((heel_x + 0.008, ped_y, 0.165)),
        Vector((heel_x - 0.008, ped_y, 0.275)),
        rx0=0.040, rz0=0.038,
        rx1=0.046, rz1=0.044,
        rings=8, segs=24, cap_start=False, cap_end=True,
    )
    cuff_mesh = bpy.data.meshes.new("LegCuffMesh")
    bm_cuff.to_mesh(cuff_mesh)
    bm_cuff.free()
    for poly in cuff_mesh.polygons:
        poly.use_smooth = True
    cuff_obj = bpy.data.objects.new("LegCuff", cuff_mesh)
    scene.collection.objects.link(cuff_obj)
    cuff_obj.data.materials.append(
        _make_principled_material("LegCuffMat", (0.11, 0.14, 0.20, 1.0), roughness=0.78)
    )

    return arm_obj, foot_obj


def build_chord_and_sustain_cues() -> tuple[bpy.types.NodeSocket, bpy.types.NodeSocket]:
    """Minimalist 3D visual sync cues:
      1. Teal Sustain Aura ring directly under the brass damper pedal tip (ON when DOWN, OFF when UP)
      2. Minimalist 3-key glowing Chord-Onset Beacon hovering cleanly above the ebony lyre
         (flashes bright warm amber RIGHT ON chord strike BEFORE the foot lifts UP & catches DOWN!)
    """
    scene = bpy.context.scene

    # 1. Translucent teal sustain halo disc on floor under damper pedal tip
    bm_halo = bmesh.new()
    bmesh.ops.create_cone(bm_halo, cap_ends=True, segments=32, radius1=0.046, radius2=0.046, depth=0.0025)
    halo_mesh = bpy.data.meshes.new("SustainHaloMesh")
    bm_halo.to_mesh(halo_mesh)
    bm_halo.free()
    halo_obj = bpy.data.objects.new("SustainHalo", halo_mesh)
    scene.collection.objects.link(halo_obj)
    halo_obj.location = Vector((0.045, -0.066, 0.0025))
    halo_obj.visible_shadow = False
    halo_mat, sustain_sock = build_emissive_value_mat(
        "SustainHaloMat", (0.10, 0.25, 0.30), (0.08, 0.78, 0.62), max_emission=2.2, min_alpha=0.04, max_alpha=0.82
    )
    halo_obj.data.materials.append(halo_mat)

    # 2. Minimalist 3-bar Chord-Strike Beacon above the lyre (visualizes "HANDS STRIKE CHORD!")
    beacon_mat, chord_sock = build_emissive_value_mat(
        "ChordBeaconMat", (0.28, 0.32, 0.38), (0.98, 0.66, 0.14), max_emission=2.6, min_alpha=0.22, max_alpha=0.96
    )
    for idx, x_off in enumerate((-0.022, 0.0, +0.022)):
        bm_b = bmesh.new()
        bmesh.ops.create_cube(bm_b, size=1.0)
        bmesh.ops.scale(bm_b, vec=Vector((0.015, 0.012, 0.036)), verts=bm_b.verts)
        bmesh.ops.bevel(bm_b, geom=list(bm_b.edges), offset=0.0025, segments=2, affect="EDGES", clamp_overlap=True)
        m = bpy.data.meshes.new(f"ChordBarMesh_{idx}")
        bm_b.to_mesh(m)
        bm_b.free()
        o = bpy.data.objects.new(f"ChordBar_{idx}", m)
        scene.collection.objects.link(o)
        o.location = Vector((0.155 + x_off, -0.066, 0.156))
        o.visible_shadow = False
        o.data.materials.append(beacon_mat)

    return sustain_sock, chord_sock


def build_scene(width: int = 640, height: int = 300, samples: int = 32, total_frames: int = 90) -> None:
    clear_scene()
    scene = configure_cycles_render(width=width, height=height, fps=25, samples=samples, transparent=True)
    scene.frame_start = 0
    scene.frame_end = total_frames - 1

    damper_pedal = build_pedal_lyre()
    foot_arm, _ = build_sculpted_right_foot()
    sustain_sock, chord_sock = build_chord_and_sustain_cues()

    # Seamless 3.60s loop (90 frames @ 25fps): 2 syncopated chord changes spaced evenly 1.80s apart!
    # Pedal UP = 0.0 (70mm rest height), Pedal DOWN = 1.0 (46mm depressed = 24mm travel)
    # Chord 1 strikes @ p=0.083 (0.30s) -> Foot UP clear @ p=0.117 (0.42s) -> Foot DOWN catch @ p=0.155 (0.56s)
    # Chord 2 strikes @ p=0.583 (2.10s) -> Foot UP clear @ p=0.617 (2.22s) -> Foot DOWN catch @ p=0.655 (2.36s)
    pedal_down_knots = [
        (0.000, 1.0),
        (0.080, 1.0),  # Chord 1 strikes -> trigger crisp UP!
        (0.117, 0.0),  # Peak UP clear (dampers drop cleanly!)
        (0.158, 1.0),  # Smooth DOWN catch (~250ms after chord onset!)
        (0.580, 1.0),  # Sustain hold (hands lift & move freely!) -> Chord 2 strikes!
        (0.617, 0.0),  # Peak UP clear
        (0.658, 1.0),  # Smooth DOWN catch
        (1.000, 1.0),  # Seamless sustain hold matching 0.000
    ]

    # Chord-Strike Beacon: lights bright right ON chord strike (0.083 & 0.583), holds while fingers hold, dims as hands move!
    chord_on_knots = [
        (0.000, 0.00),
        (0.072, 0.00),
        (0.084, 1.00),  # Chord 1 strikes!
        (0.300, 0.85),  # Fingers hold Chord 1 while foot clears & catches
        (0.350, 0.00),  # Hands lift off keys (pedal keeps sustaining!)
        (0.572, 0.00),
        (0.584, 1.00),  # Chord 2 strikes!
        (0.800, 0.85),  # Fingers hold Chord 2 while foot clears & catches
        (0.850, 0.00),  # Hands lift off keys (pedal keeps sustaining!)
        (1.000, 0.00),
    ]

    for f in range(total_frames):
        p = f / total_frames
        down = eval_piecewise(p, pedal_down_knots)
        chord_lit = eval_piecewise(p, chord_on_knots)

        # Pedal rotation around +Y (pivot at X=+0.165, tip at X=+0.045 -> local X=-0.120):
        # Rotating around +Y by angle theta: z' = -x*sin(theta) = +0.120*sin(theta).
        # At rest (down=0): angle = +2 deg (Z ~ 70mm). At depressed (down=1): angle = -10 deg (Z ~ 46mm -> 24mm travel!).
        ped_deg = lerp(+2.0, -10.0, down)
        damper_pedal.rotation_euler = Euler((0.0, math.radians(ped_deg), 0.0), "XYZ")
        damper_pedal.keyframe_insert(data_path="rotation_euler", frame=f)

        # Positive rotation around local X lifts forefoot (+X) UP (+Z) in exact 0mm lockstep with brass damper tip!
        foot_deg = lerp(+9.2, 0.0, down)
        pb_foot = foot_arm.pose.bones["foot"]
        pb_foot.rotation_euler = Euler((math.radians(foot_deg), 0.0, 0.0), "XYZ")
        pb_foot.keyframe_insert(data_path="rotation_euler", frame=f)

        # Sustain floor halo follows pedal depression crisply (extinguishes completely at UP peak!)
        sustain_val = max(0.0, min(1.0, (down - 0.25) / 0.75))
        sustain_sock.default_value = sustain_val
        sustain_sock.keyframe_insert(data_path="default_value", frame=f)

        chord_sock.default_value = chord_lit
        chord_sock.keyframe_insert(data_path="default_value", frame=f)

    # Low Side-3/4 Telephoto Close-Up framed so planted heel, brass lyre, sustain halo, AND chord beacon all sit cleanly inside frame!
    target = Vector((0.032, -0.055, 0.084))
    setup_studio_lighting(focus=target)

    dist = 0.82
    elev = math.radians(11.0)
    azim = math.radians(-16.0)
    cam_loc = (
        target.x + dist * math.cos(elev) * math.sin(azim),
        target.y - dist * math.cos(elev) * math.cos(azim),
        target.z + dist * math.sin(elev),
    )
    create_aimed_camera("MainCam", cam_loc, (target.x, target.y, target.z), lens_mm=66.0)


def render_stills(out_dir: str) -> None:
    os.makedirs(out_dir, exist_ok=True)
    scene = bpy.context.scene
    for f, name in (
        (0, "01_sustain_hold_down"),
        (8, "02_chord_strike_trigger"),
        (11, "03_pedal_up_clear"),
        (15, "04_pedal_down_catch"),
    ):
        scene.frame_set(f)
        scene.render.filepath = os.path.join(out_dir, f"{name}.png")
        bpy.ops.render.render(write_still=True)


def render_webp(out_webp: str, total_frames: int = 90, quality: int = 76) -> None:
    os.makedirs(os.path.dirname(os.path.abspath(out_webp)), exist_ok=True)
    scene = bpy.context.scene
    with tempfile.TemporaryDirectory(prefix="selfano_sp_") as tmpdir:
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
    parser.add_argument("--stills-dir", default="/home/tuasananh/.gemini/antigravity/brain/85a09268-0214-41e3-ba18-cc0a5c51fcc8/scratch/prototype_pedal")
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
