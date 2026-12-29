"""Reusable Blender 5.x studio rig for Selfano 3D piano technique animations.

Coordinate system (right-handed, meters, 1 BU = 1 m):
  +X : Bass -> Treble along keyboard (origin_midi center = X=0)
  +Y : White-key front edge (Y=0) -> Fallboard/back of keys (Y=+0.148)
  +Z : Upward (white keytop rest = Z=0.0, depressed = Z=-0.0095, black keytop rest = Z=+0.0125)

Rotation around +Y (looking from pianist -Y toward keyboard +Y):
  +theta (CW)  : rolls right/treble side DOWN (LH Pronation -> thumb 1; RH Supination -> pinky 5)
  -theta (CCW) : rolls left/bass side DOWN   (LH Supination -> pinky 5; RH Pronation -> thumb 1)
"""

from __future__ import annotations

import math
from dataclasses import dataclass
from typing import Dict, List, Optional, Tuple

import bmesh
import bpy
from mathutils import Euler, Matrix, Vector

# Standard concert grand key dimensions (meters)
WHITE_KEY_PITCH = 0.0235
WHITE_KEY_WIDTH = 0.0223
WHITE_KEY_LENGTH = 0.1480
WHITE_KEY_HEIGHT = 0.0220

BLACK_KEY_WIDTH = 0.0124
BLACK_KEY_LENGTH = 0.0950
BLACK_KEY_PROUD = 0.0125
BLACK_KEY_HEIGHT = 0.0170
BLACK_KEY_FRONT_Y = WHITE_KEY_LENGTH - BLACK_KEY_LENGTH  # 0.053 m

KEY_TRAVEL_M = 0.0095  # 9.5 mm keybed travel
KEY_PIVOT_Y = 0.1950   # Rear fulcrum behind fallboard
KEY_DEPRESS_RAD = math.atan2(KEY_TRAVEL_M, KEY_PIVOT_Y - 0.015)

WHITE_PC = {0: 0, 2: 1, 4: 2, 5: 3, 7: 4, 9: 5, 11: 6}
BLACK_PC_OFFSET_IN_WHITE = {
    1: 0.92,
    3: 2.08,
    6: 3.90,
    8: 5.00,
    10: 6.10,
}


def is_black_key(midi: int) -> bool:
    return (midi % 12) not in WHITE_PC


def key_center_x(midi: int, origin_midi: int = 60) -> float:
    """Return X coordinate (meters) of MIDI key center relative to origin_midi."""
    def _abs_x(m: int) -> float:
        oct_idx = (m // 12) - 5
        pc = m % 12
        oct_left = oct_idx * 7.0 * WHITE_KEY_PITCH - 0.5 * WHITE_KEY_PITCH
        if pc in WHITE_PC:
            return oct_left + (WHITE_PC[pc] + 0.5) * WHITE_KEY_PITCH
        return oct_left + BLACK_PC_OFFSET_IN_WHITE[pc] * WHITE_KEY_PITCH

    return _abs_x(midi) - _abs_x(origin_midi)


def clear_scene() -> None:
    bpy.ops.wm.read_factory_settings(use_empty=True)


def configure_cycles_render(
    width: int = 720,
    height: int = 340,
    fps: int = 30,
    samples: int = 32,
    transparent: bool = True,
) -> bpy.types.Scene:
    scene = bpy.context.scene
    scene.render.engine = "CYCLES"

    prefs = bpy.context.preferences.addons["cycles"].preferences
    prefs.refresh_devices()
    used_gpu = False
    for backend in ("OPTIX", "CUDA"):
        backend_devs = [d for d in prefs.devices if d.type == backend]
        if backend_devs:
            prefs.compute_device_type = backend
            for d in prefs.devices:
                d.use = (d.type == backend)
            scene.cycles.device = "GPU"
            used_gpu = True
            break
    if not used_gpu:
        scene.cycles.device = "CPU"

    scene.cycles.samples = samples
    scene.cycles.use_adaptive_sampling = True
    scene.cycles.adaptive_threshold = 0.02
    scene.cycles.use_denoising = True
    scene.cycles.denoiser = "OPTIX" if (used_gpu and prefs.compute_device_type == "OPTIX") else "OPENIMAGEDENOISE"
    scene.cycles.max_bounces = 6
    scene.cycles.diffuse_bounces = 3
    scene.cycles.glossy_bounces = 3
    scene.cycles.transmission_bounces = 2
    scene.cycles.transparent_max_bounces = 6

    scene.render.resolution_x = width
    scene.render.resolution_y = height
    scene.render.resolution_percentage = 100
    scene.render.fps = fps
    scene.render.film_transparent = transparent
    scene.render.image_settings.file_format = "PNG"
    scene.render.image_settings.color_mode = "RGBA" if transparent else "RGB"
    scene.render.image_settings.color_depth = "8"
    scene.render.image_settings.compression = 15

    scene.view_settings.view_transform = "AgX"
    try:
        scene.view_settings.look = "AgX - Punchy"
    except TypeError:
        try:
            scene.view_settings.look = "None"
        except TypeError:
            pass
    scene.view_settings.exposure = -0.35
    return scene


def setup_studio_lighting(focus: Vector = Vector((0.0, 0.04, 0.02))) -> None:
    """Calibrated soft studio 3-point lighting with rich sculptural shadows & crisp contrast."""
    scene = bpy.context.scene
    world = bpy.data.worlds.new("StudioWorld")
    scene.world = world
    world.use_nodes = True
    bg = world.node_tree.nodes.get("Background")
    if bg:
        bg.inputs["Color"].default_value = (0.48, 0.54, 0.66, 1.0)
        bg.inputs["Strength"].default_value = 0.14

    def _add_area(name: str, loc: Tuple[float, float, float], energy: float, size: float,
                  color: Tuple[float, float, float], spread_deg: float = 95.0) -> None:
        ld = bpy.data.lights.new(name=name, type="AREA")
        ld.energy = energy
        ld.size = size
        ld.color = color
        if hasattr(ld, "spread"):
            ld.spread = math.radians(spread_deg)
        obj = bpy.data.objects.new(name, ld)
        scene.collection.objects.link(obj)
        obj.location = Vector(loc)
        direction = focus - obj.location
        obj.rotation_euler = direction.to_track_quat("-Z", "Y").to_euler()

    # Directional warm key light (upper-left-front) creates sculptural knuckle & forearm shading
    _add_area("KeyLight", (focus.x - 0.65, focus.y - 0.42, focus.z + 0.75),
              energy=7.5, size=0.40, color=(1.0, 0.96, 0.90), spread_deg=72.0)
    # Subtle cool fill from right-front so shadow side retains rich form modeling
    _add_area("FillLight", (focus.x + 0.72, focus.y - 0.30, focus.z + 0.35),
              energy=2.2, size=0.65, color=(0.78, 0.88, 1.0), spread_deg=110.0)
    # Crisp edge rim light from rear-above (separates hand & keys cleanly on Dark UI themes)
    _add_area("RimLight", (focus.x + 0.10, focus.y + 0.62, focus.z + 0.52),
              energy=4.8, size=0.36, color=(0.92, 0.96, 1.0), spread_deg=70.0)


def _make_principled_material(
    name: str,
    base_color: Tuple[float, float, float, float],
    roughness: float = 0.35,
    metallic: float = 0.0,
    coat_weight: float = 0.0,
    coat_roughness: float = 0.15,
    subsurface_weight: float = 0.0,
    emission_color: Optional[Tuple[float, float, float, float]] = None,
    emission_strength: float = 0.0,
    alpha: float = 1.0,
) -> bpy.types.Material:
    mat = bpy.data.materials.new(name=name)
    mat.use_nodes = True
    bsdf = mat.node_tree.nodes.get("Principled BSDF")
    bsdf.inputs["Base Color"].default_value = base_color
    bsdf.inputs["Roughness"].default_value = roughness
    bsdf.inputs["Metallic"].default_value = metallic
    if "Coat Weight" in bsdf.inputs:
        bsdf.inputs["Coat Weight"].default_value = coat_weight
        bsdf.inputs["Coat Roughness"].default_value = coat_roughness
    if "Subsurface Weight" in bsdf.inputs and subsurface_weight > 0.0:
        bsdf.inputs["Subsurface Weight"].default_value = subsurface_weight
        if "Subsurface Scale" in bsdf.inputs:
            bsdf.inputs["Subsurface Scale"].default_value = 0.005
    if emission_color is not None and "Emission Color" in bsdf.inputs:
        bsdf.inputs["Emission Color"].default_value = emission_color
        bsdf.inputs["Emission Strength"].default_value = emission_strength
    if alpha < 1.0 and "Alpha" in bsdf.inputs:
        bsdf.inputs["Alpha"].default_value = alpha
    return mat


def _make_key_highlight_material(
    name: str,
    base_rgb: Tuple[float, float, float],
    highlight_rgb: Tuple[float, float, float],
    roughness: float,
    coat_weight: float,
) -> Tuple[bpy.types.Material, bpy.types.NodeSocket]:
    """Material with an animatable 'Fac' highlight socket (0=normal, 1=accent tint/glow)."""
    mat = bpy.data.materials.new(name=name)
    mat.use_nodes = True
    nt = mat.node_tree
    bsdf = nt.nodes.get("Principled BSDF")
    out_node = nt.nodes.get("Material Output")
    bsdf.inputs["Roughness"].default_value = roughness
    if "Coat Weight" in bsdf.inputs:
        bsdf.inputs["Coat Weight"].default_value = coat_weight
        bsdf.inputs["Coat Roughness"].default_value = 0.12

    val = nt.nodes.new("ShaderNodeValue")
    val.outputs[0].default_value = 0.0

    mix = nt.nodes.new("ShaderNodeMix")
    mix.data_type = "RGBA"
    mix.inputs["A"].default_value = (*base_rgb, 1.0)
    mix.inputs["B"].default_value = (*highlight_rgb, 1.0)

    nt.links.clear()
    nt.links.new(val.outputs[0], mix.inputs["Factor"])
    nt.links.new(mix.outputs["Result"], bsdf.inputs["Base Color"])
    if "Emission Color" in bsdf.inputs:
        bsdf.inputs["Emission Color"].default_value = (*highlight_rgb, 1.0)
        mul = nt.nodes.new("ShaderNodeMath")
        mul.operation = "MULTIPLY"
        mul.inputs[1].default_value = 0.42
        nt.links.new(val.outputs[0], mul.inputs[0])
        nt.links.new(mul.outputs[0], bsdf.inputs["Emission Strength"])
    nt.links.new(bsdf.outputs["BSDF"], out_node.inputs["Surface"])
    return mat, val.outputs[0]


@dataclass
class PianoKeyObj:
    midi: int
    obj: bpy.types.Object
    is_black: bool
    highlight_socket: Optional[bpy.types.NodeSocket] = None


class PianoKeybedRig:
    """Real-scale grand piano keybed with animatable key depression & subtle key glow."""

    def __init__(
        self,
        midi_min: int,
        midi_max: int,
        origin_midi: int = 60,
        highlight_midis: Optional[Dict[int, Tuple[float, float, float]]] = None,
    ) -> None:
        self.midi_min = midi_min
        self.midi_max = midi_max
        self.origin_midi = origin_midi
        self.keys: Dict[int, PianoKeyObj] = {}
        self.root = bpy.data.objects.new("PianoKeybedRoot", None)
        bpy.context.scene.collection.objects.link(self.root)

        self.mat_white = _make_principled_material(
            "WhiteKeyMat", (0.86, 0.85, 0.82, 1.0), roughness=0.22, coat_weight=0.35, coat_roughness=0.12
        )
        self.mat_black = _make_principled_material(
            "BlackKeyMat", (0.016, 0.018, 0.022, 1.0), roughness=0.28, coat_weight=0.25, coat_roughness=0.16
        )
        self.mat_chassis = _make_principled_material(
            "KeybedChassisMat", (0.032, 0.036, 0.045, 1.0), roughness=0.40, coat_weight=0.15
        )
        self.mat_felt = _make_principled_material(
            "CrimsonFeltMat", (0.28, 0.025, 0.038, 1.0), roughness=0.92
        )

        self._build_keys(highlight_midis or {})
        self._build_chassis()

    def _build_keys(self, highlight_midis: Dict[int, Tuple[float, float, float]]) -> None:
        scene = bpy.context.scene
        for midi in range(self.midi_min, self.midi_max + 1):
            black = is_black_key(midi)
            cx = key_center_x(midi, self.origin_midi)

            mesh = bpy.data.meshes.new(f"KeyMesh_{midi}")
            bm = bmesh.new()
            if not black:
                hw = WHITE_KEY_WIDTH * 0.5
                y0 = -KEY_PIVOT_Y
                y1 = WHITE_KEY_LENGTH - KEY_PIVOT_Y
                z0 = -WHITE_KEY_HEIGHT
                z1 = 0.0
                verts = [
                    bm.verts.new((-hw, y0, z0)),
                    bm.verts.new((hw, y0, z0)),
                    bm.verts.new((hw, y1, z0)),
                    bm.verts.new((-hw, y1, z0)),
                    bm.verts.new((-hw, y0, z1)),
                    bm.verts.new((hw, y0, z1)),
                    bm.verts.new((hw, y1, z1)),
                    bm.verts.new((-hw, y1, z1)),
                ]
                for f in ((0, 3, 2, 1), (4, 5, 6, 7), (0, 1, 5, 4), (2, 3, 7, 6), (0, 4, 7, 3), (1, 2, 6, 5)):
                    bm.faces.new([verts[i] for i in f])
                bmesh.ops.bevel(bm, geom=list(bm.edges), offset=0.0011, segments=2, affect="EDGES", clamp_overlap=True)
            else:
                hw_bot = BLACK_KEY_WIDTH * 0.5
                hw_top = hw_bot * 0.80
                y0_bot = BLACK_KEY_FRONT_Y - KEY_PIVOT_Y
                y0_top = BLACK_KEY_FRONT_Y + 0.0085 - KEY_PIVOT_Y
                y1 = WHITE_KEY_LENGTH - KEY_PIVOT_Y
                z0 = BLACK_KEY_PROUD - BLACK_KEY_HEIGHT
                z1 = BLACK_KEY_PROUD
                verts = [
                    bm.verts.new((-hw_bot, y0_bot, z0)),
                    bm.verts.new((hw_bot, y0_bot, z0)),
                    bm.verts.new((hw_bot, y1, z0)),
                    bm.verts.new((-hw_bot, y1, z0)),
                    bm.verts.new((-hw_top, y0_top, z1)),
                    bm.verts.new((hw_top, y0_top, z1)),
                    bm.verts.new((hw_top, y1, z1)),
                    bm.verts.new((-hw_top, y1, z1)),
                ]
                for f in ((0, 3, 2, 1), (4, 5, 6, 7), (0, 1, 5, 4), (2, 3, 7, 6), (0, 4, 7, 3), (1, 2, 6, 5)):
                    bm.faces.new([verts[i] for i in f])
                bmesh.ops.bevel(bm, geom=list(bm.edges), offset=0.0009, segments=2, affect="EDGES", clamp_overlap=True)

            bm.to_mesh(mesh)
            bm.free()

            obj = bpy.data.objects.new(f"Key_{midi}", mesh)
            scene.collection.objects.link(obj)
            obj.parent = self.root
            obj.location = Vector((cx, KEY_PIVOT_Y, 0.0))

            hl_sock = None
            if midi in highlight_midis:
                base_rgb = (0.016, 0.018, 0.022) if black else (0.86, 0.85, 0.82)
                mat, hl_sock = _make_key_highlight_material(
                    f"KeyMat_{midi}",
                    base_rgb=base_rgb,
                    highlight_rgb=highlight_midis[midi],
                    roughness=0.26 if black else 0.22,
                    coat_weight=0.25 if black else 0.35,
                )
                obj.data.materials.append(mat)
            else:
                obj.data.materials.append(self.mat_black if black else self.mat_white)

            self.keys[midi] = PianoKeyObj(midi=midi, obj=obj, is_black=black, highlight_socket=hl_sock)

    def _build_chassis(self) -> None:
        xs = [key_center_x(m, self.origin_midi) for m in range(self.midi_min, self.midi_max + 1)]
        x_min = min(xs) - WHITE_KEY_PITCH * 0.65
        x_max = max(xs) + WHITE_KEY_PITCH * 0.65
        cx = 0.5 * (x_min + x_max)
        span = x_max - x_min

        def _add_box(name: str, size: Tuple[float, float, float], loc: Tuple[float, float, float],
                     mat: bpy.types.Material, bevel: float = 0.002) -> None:
            mesh = bpy.data.meshes.new(name + "Mesh")
            bm = bmesh.new()
            bmesh.ops.create_cube(bm, size=1.0)
            bmesh.ops.scale(bm, vec=Vector(size), verts=bm.verts)
            if bevel > 0:
                bmesh.ops.bevel(bm, geom=list(bm.edges), offset=bevel, segments=2, affect="EDGES", clamp_overlap=True)
            bm.to_mesh(mesh)
            bm.free()
            obj = bpy.data.objects.new(name, mesh)
            bpy.context.scene.collection.objects.link(obj)
            obj.parent = self.root
            obj.location = Vector(loc)
            obj.data.materials.append(mat)

        # Flush precision-milled piano chassis (zero corner step overhang)
        y_front = -0.005
        y_back = WHITE_KEY_LENGTH + 0.018
        y_mid = 0.5 * (y_front + y_back)
        y_len = y_back - y_front
        cheek_w = 0.012
        total_w = span + cheek_w * 2.0
        _add_box("KeyslipBase", (total_w, y_len, 0.016),
                 (cx, y_mid, -WHITE_KEY_HEIGHT - 0.007), self.mat_chassis, 0.0025)
        _add_box("FallboardRail", (total_w, 0.020, 0.042),
                 (cx, y_back - 0.010, 0.004), self.mat_chassis, 0.0025)
        _add_box("CrimsonFelt", (span, 0.005, 0.005),
                 (cx, WHITE_KEY_LENGTH - 0.001, 0.0020), self.mat_felt, 0.0008)
        _add_box("CheekLeft", (cheek_w, y_len, 0.036),
                 (x_min - cheek_w * 0.5, y_mid, -0.007), self.mat_chassis, 0.0020)
        _add_box("CheekRight", (cheek_w, y_len, 0.036),
                 (x_max + cheek_w * 0.5, y_mid, -0.007), self.mat_chassis, 0.0020)

    def keyframe_key(self, midi: int, frame: int, depth_0_1: float, glow_0_1: Optional[float] = None) -> None:
        if midi not in self.keys:
            return
        k = self.keys[midi]
        k.obj.rotation_euler = Euler((KEY_DEPRESS_RAD * depth_0_1, 0.0, 0.0), "XYZ")
        k.obj.keyframe_insert(data_path="rotation_euler", frame=frame)
        if k.highlight_socket is not None:
            g = depth_0_1 if glow_0_1 is None else glow_0_1
            k.highlight_socket.default_value = g
            k.highlight_socket.keyframe_insert(data_path="default_value", frame=frame)


# ---------------------------------------------------------------------------
# Smooth Articulated Studio Hand + Forearm Rig (Voxel-Remeshed Organic Clay)
# ---------------------------------------------------------------------------

def _add_capsule_loft(
    bm: bmesh.types.BMesh,
    p0: Vector,
    p1: Vector,
    rx0: float,
    rz0: float,
    rx1: float,
    rz1: float,
    rings: int = 8,
    segs: int = 16,
    cap_start: bool = True,
    cap_end: bool = True,
    bulge_mid: float = 0.0,
) -> None:
    axis = p1 - p0
    length = axis.length
    if length < 1e-6:
        return
    y_dir = axis / length
    ref_up = Vector((0.0, 0.0, 1.0))
    if abs(y_dir.dot(ref_up)) > 0.95:
        ref_up = Vector((1.0, 0.0, 0.0))
    x_dir = y_dir.cross(ref_up).normalized()
    z_dir = x_dir.cross(y_dir).normalized()

    ring_verts: List[List[bmesh.types.BMVert]] = []
    if cap_start:
        for k in (0.15, 0.45, 0.78):
            ang = k * (math.pi * 0.5)
            d = -math.cos(ang) * (0.5 * (rx0 + rz0))
            sc = math.sin(ang)
            c = p0 + y_dir * d
            ring_verts.append([
                bm.verts.new(c + x_dir * (math.cos(2.0 * math.pi * j / segs) * rx0 * sc)
                               + z_dir * (math.sin(2.0 * math.pi * j / segs) * rz0 * sc))
                for j in range(segs)
            ])

    for i in range(rings + 1):
        t = i / rings
        c = p0.lerp(p1, t)
        bell = math.sin(math.pi * t)
        rx = rx0 + (rx1 - rx0) * t + bulge_mid * bell
        rz = rz0 + (rz1 - rz0) * t + bulge_mid * bell * 0.85
        rv = []
        for j in range(segs):
            a = 2.0 * math.pi * j / segs
            sa = math.sin(a)
            z_mod = rz * (0.90 if sa > 0 else 1.05)
            rv.append(bm.verts.new(c + x_dir * (math.cos(a) * rx) + z_dir * (sa * z_mod)))
        ring_verts.append(rv)

    if cap_end:
        for k in (0.78, 0.45, 0.15):
            ang = k * (math.pi * 0.5)
            d = math.cos(ang) * (0.5 * (rx1 + rz1)) * 0.90
            sc = math.sin(ang)
            c = p1 + y_dir * d
            ring_verts.append([
                bm.verts.new(c + x_dir * (math.cos(2.0 * math.pi * j / segs) * rx1 * sc)
                               + z_dir * (math.sin(2.0 * math.pi * j / segs) * rz1 * sc))
                for j in range(segs)
            ])

    for r_idx in range(len(ring_verts) - 1):
        r0, r1 = ring_verts[r_idx], ring_verts[r_idx + 1]
        for j in range(segs):
            jn = (j + 1) % segs
            bm.faces.new((r0[j], r0[jn], r1[jn], r1[j]))

    if cap_start:
        pole0 = bm.verts.new(p0 - y_dir * (0.5 * (rx0 + rz0)))
        for j in range(segs):
            bm.faces.new((pole0, ring_verts[0][(j + 1) % segs], ring_verts[0][j]))
    else:
        bm.faces.new(list(reversed(ring_verts[0])))

    if cap_end:
        pole1 = bm.verts.new(p1 + y_dir * (0.5 * (rx1 + rz1) * 0.90))
        for j in range(segs):
            bm.faces.new((ring_verts[-1][j], ring_verts[-1][(j + 1) % segs], pole1))
    else:
        bm.faces.new(ring_verts[-1])


def _add_ellipsoid(
    bm: bmesh.types.BMesh,
    center: Vector,
    radii: Tuple[float, float, float],
    rot_euler: Tuple[float, float, float] = (0.0, 0.0, 0.0),
) -> None:
    res = bmesh.ops.create_uvsphere(bm, u_segments=16, v_segments=10, radius=1.0)
    rot_m = Euler(rot_euler, "XYZ").to_matrix().to_4x4()
    scale_m = Matrix.Diagonal((radii[0], radii[1], radii[2], 1.0))
    trans_m = Matrix.Translation(center)
    bmesh.ops.transform(bm, matrix=trans_m @ rot_m @ scale_m, verts=res["verts"])


def _point_to_segment_dist(p: Vector, a: Vector, b: Vector) -> Tuple[float, float]:
    ab = b - a
    len_sq = ab.length_squared
    if len_sq < 1e-10:
        return (p - a).length, 0.0
    t = max(0.0, min(1.0, (p - a).dot(ab) / len_sq))
    return (p - (a + ab * t)).length, t


class StudioHandRig:
    """Smooth sculpted studio-clay forearm + hand rigged cleanly to an Armature.

    Proportions match an adult pianist's relaxed 5-finger span (~94 mm from pinky 5 to thumb 1 = C3..G3).
    Rest pose extends along +Y from wrist at (0,0,0):
      - side='L': pinky 5 on -X (bass), thumb 1 on +X (treble)
      - side='R': thumb 1 on -X (bass), pinky 5 on +X (treble)
    """

    def __init__(self, side: str = "L", name_prefix: str = "Hand") -> None:
        assert side in ("L", "R")
        self.side = side
        self.sx = 1.0 if side == "L" else -1.0
        self.name_prefix = name_prefix
        self.joints: Dict[str, Tuple[Vector, Vector]] = {}
        self._define_skeleton_coords()

        self.armature_obj = self._build_armature()
        self.mesh_obj = self._build_organic_mesh()
        self._bind_mesh_to_armature()
        self._build_fingernails()
        self._build_cuff_sleeve()

    def _p(self, x_lh: float, y: float, z: float) -> Vector:
        return Vector((x_lh * self.sx, y, z))

    def _define_skeleton_coords(self) -> None:
        # Forearm roll axis runs along ulnar/4th-finger alignment (anatomical radioulnar pivot)
        ulnar_x = -0.011
        self.joints["forearm_roll"] = (self._p(ulnar_x, -0.235, 0.002), self._p(ulnar_x, 0.000, 0.000))
        self.joints["forearm_upper"] = (self._p(0.000, -0.245, 0.003), self._p(0.000, -0.006, 0.000))
        self.joints["wrist"] = (self._p(0.000, -0.006, 0.000), self._p(0.000, 0.020, 0.002))
        self.joints["palm"] = (self._p(0.000, 0.020, 0.002), self._p(0.000, 0.086, 0.004))

        # 5-finger natural pianist spacing (pinky 5 at -44mm -> middle 3 at +0mm -> index 2 at +23mm -> thumb 1 at +47mm)
        finger_specs = [
            # (tag, mcp_x_lh, mcp_y, mcp_z, len_prox, len_mid, len_dist, splay_x)
            ("f2", +0.023, 0.085, 0.004, 0.041, 0.024, 0.019, +0.003),
            ("f3", +0.001, 0.089, 0.006, 0.045, 0.027, 0.020, +0.000),
            ("f4", -0.020, 0.085, 0.004, 0.042, 0.025, 0.019, -0.003),
            ("f5", -0.041, 0.077, 0.002, 0.034, 0.021, 0.017, -0.006),
        ]
        for tag, mx, my, mz, l1, l2, l3, spx in finger_specs:
            p0 = self._p(mx, my, mz)
            p1 = self._p(mx + spx * 0.4, my + l1, mz + 0.001)
            p2 = self._p(mx + spx * 0.8, my + l1 + l2, mz - 0.001)
            p3 = self._p(mx + spx * 1.1, my + l1 + l2 + l3, mz - 0.003)
            self.joints[f"{tag}_mcp"] = (p0, p1)
            self.joints[f"{tag}_pip"] = (p1, p2)
            self.joints[f"{tag}_dip"] = (p2, p3)

        # Thumb (1): natural pianist thumb running gently forward parallel to white key G3
        t0 = self._p(+0.021, 0.022, -0.002)
        t1 = self._p(+0.040, 0.062, -0.003)
        t2 = self._p(+0.047, 0.095, -0.004)
        t3 = self._p(+0.047, 0.123, -0.005)
        self.joints["f1_cmc"] = (t0, t1)
        self.joints["f1_mcp"] = (t1, t2)
        self.joints["f1_ip"] = (t2, t3)

    def _build_armature(self) -> bpy.types.Object:
        arm_data = bpy.data.armatures.new(f"{self.name_prefix}_Armature")
        arm_obj = bpy.data.objects.new(f"{self.name_prefix}_Rig", arm_data)
        bpy.context.scene.collection.objects.link(arm_obj)
        bpy.context.view_layer.objects.active = arm_obj
        bpy.ops.object.mode_set(mode="EDIT")

        eb = arm_data.edit_bones

        def _make_bone(name: str, head: Vector, tail: Vector, parent_name: Optional[str],
                       connected: bool = False) -> bpy.types.EditBone:
            b = eb.new(name)
            b.head = head
            b.tail = tail
            if parent_name:
                b.parent = eb[parent_name]
                b.use_connect = connected
            b.align_roll(Vector((0.0, 0.0, 1.0)))
            return b

        _make_bone("root_arm", self._p(0.0, -0.05, 0.0), self._p(0.0, 0.0, 0.0), None)
        _make_bone("forearm_roll", *self.joints["forearm_roll"], "root_arm", False)
        _make_bone("forearm_upper", *self.joints["forearm_upper"], "forearm_roll", False)
        _make_bone("wrist", *self.joints["wrist"], "forearm_roll", False)
        _make_bone("palm", *self.joints["palm"], "wrist", True)

        _make_bone("f1_cmc", *self.joints["f1_cmc"], "palm", False)
        _make_bone("f1_mcp", *self.joints["f1_mcp"], "f1_cmc", True)
        _make_bone("f1_ip", *self.joints["f1_ip"], "f1_mcp", True)

        for tag in ("f2", "f3", "f4", "f5"):
            _make_bone(f"{tag}_mcp", *self.joints[f"{tag}_mcp"], "palm", False)
            _make_bone(f"{tag}_pip", *self.joints[f"{tag}_pip"], f"{tag}_mcp", True)
            _make_bone(f"{tag}_dip", *self.joints[f"{tag}_dip"], f"{tag}_pip", True)

        bpy.ops.object.mode_set(mode="OBJECT")
        for pb in arm_obj.pose.bones:
            pb.rotation_mode = "XYZ"
        return arm_obj

    def _build_organic_mesh(self) -> bpy.types.Object:
        bm = bmesh.new()

        # 1. Refined anatomical forearm (slimmer, graceful wrist taper)
        _add_capsule_loft(
            bm,
            self._p(0.0, -0.245, 0.003),
            self._p(0.0, -0.002, 0.000),
            rx0=0.032, rz0=0.025,
            rx1=0.024, rz1=0.015,
            rings=12, segs=22, cap_start=False, cap_end=True, bulge_mid=0.0025,
        )

        # 2. Sculpted Palm Bridge (convex dorsal arch, slim graceful profile)
        _add_capsule_loft(
            bm,
            self._p(-0.004, -0.002, 0.000),
            self._p(-0.008, 0.083, 0.004),
            rx0=0.025, rz0=0.015,
            rx1=0.042, rz1=0.0125,
            rings=10, segs=22, cap_start=True, cap_end=True, bulge_mid=0.0015,
        )
        # Thenar & hypothenar anatomical pads
        _add_ellipsoid(bm, self._p(+0.022, 0.036, -0.005), (0.017, 0.028, 0.012), (0.0, 0.0, -0.22 * self.sx))
        _add_ellipsoid(bm, self._p(-0.028, 0.036, -0.004), (0.013, 0.030, 0.011), (0.0, 0.0, 0.10 * self.sx))
        for tag, r_knuck in (("f2", 0.0102), ("f3", 0.0108), ("f4", 0.0100), ("f5", 0.0092)):
            head, _ = self.joints[f"{tag}_mcp"]
            _add_ellipsoid(bm, head + Vector((0.0, -0.004, 0.001)), (r_knuck, 0.011, 0.0105))

        # 3. Crisp tapered fingers 2..5 (distinct inter-finger gaps!)
        radii_map = {
            "f2": (0.0082, 0.0070, 0.0063, 0.0056),
            "f3": (0.0086, 0.0074, 0.0066, 0.0059),
            "f4": (0.0080, 0.0068, 0.0061, 0.0054),
            "f5": (0.0072, 0.0061, 0.0054, 0.0048),
        }
        for tag, (r0, r1, r2, r3) in radii_map.items():
            a0, a1 = self.joints[f"{tag}_mcp"]
            _, a2 = self.joints[f"{tag}_pip"]
            _, a3 = self.joints[f"{tag}_dip"]
            _add_capsule_loft(bm, a0, a1, r0, r0 * 0.94, r1, r1 * 0.94, rings=6, segs=16, bulge_mid=-0.0005)
            _add_capsule_loft(bm, a1, a2, r1 * 1.03, r1 * 0.96, r2, r2 * 0.94, rings=5, segs=16, bulge_mid=-0.0004)
            _add_capsule_loft(bm, a2, a3, r2 * 1.02, r2 * 0.95, r3, r3 * 0.88, rings=5, segs=16, bulge_mid=-0.0002)

        # 4. Thumb (1)
        t0, t1 = self.joints["f1_cmc"]
        _, t2 = self.joints["f1_mcp"]
        _, t3 = self.joints["f1_ip"]
        _add_capsule_loft(bm, t0, t1, 0.0122, 0.0112, 0.0098, 0.0092, rings=6, segs=16)
        _add_capsule_loft(bm, t1, t2, 0.0098, 0.0092, 0.0086, 0.0080, rings=5, segs=16)
        _add_capsule_loft(bm, t2, t3, 0.0086, 0.0080, 0.0074, 0.0066, rings=5, segs=16)

        mesh = bpy.data.meshes.new(f"{self.name_prefix}_Mesh")
        bm.to_mesh(mesh)
        bm.free()

        obj = bpy.data.objects.new(f"{self.name_prefix}_Mesh", mesh)
        bpy.context.scene.collection.objects.link(obj)

        bpy.context.view_layer.objects.active = obj
        obj.select_set(True)
        remesh = obj.modifiers.new("VoxelFuse", type="REMESH")
        remesh.mode = "VOXEL"
        remesh.voxel_size = 0.0016
        remesh.use_smooth_shade = True
        bpy.ops.object.modifier_apply(modifier=remesh.name)

        smooth = obj.modifiers.new("ClaySmooth", type="SMOOTH")
        smooth.factor = 0.48
        smooth.iterations = 4
        bpy.ops.object.modifier_apply(modifier=smooth.name)

        for poly in obj.data.polygons:
            poly.use_smooth = True

        # Warm sculptural terracotta-bisque studio clay (rich linear albedo -> crisp 3D form on Light & Dark!)
        clay_mat = _make_principled_material(
            f"{self.name_prefix}_ClayMat",
            base_color=(0.44, 0.27, 0.19, 1.0),
            roughness=0.46,
            coat_weight=0.05,
            coat_roughness=0.35,
            subsurface_weight=0.10,
        )
        obj.data.materials.append(clay_mat)
        obj.select_set(False)
        return obj

    def _bind_mesh_to_armature(self) -> None:
        obj = self.mesh_obj
        arm = self.armature_obj
        obj.parent = arm

        bone_names = [
            "forearm_upper", "wrist", "palm",
            "f1_cmc", "f1_mcp", "f1_ip",
            "f2_mcp", "f2_pip", "f2_dip",
            "f3_mcp", "f3_pip", "f3_dip",
            "f4_mcp", "f4_pip", "f4_dip",
            "f5_mcp", "f5_pip", "f5_dip",
        ]
        vgroups = {bn: obj.vertex_groups.new(name=bn) for bn in bone_names}
        segs = {bn: self.joints[bn] for bn in bone_names}

        finger_groups = {
            "f1": ("f1_cmc", "f1_mcp", "f1_ip"),
            "f2": ("f2_mcp", "f2_pip", "f2_dip"),
            "f3": ("f3_mcp", "f3_pip", "f3_dip"),
            "f4": ("f4_mcp", "f4_pip", "f4_dip"),
            "f5": ("f5_mcp", "f5_pip", "f5_dip"),
        }

        for v in obj.data.vertices:
            p = v.co
            weights: Dict[str, float] = {}

            if p.y < -0.012:
                if p.y > -0.032:
                    t = (p.y - (-0.032)) / 0.020
                    weights["forearm_upper"] = 1.0 - t * 0.35
                    weights["wrist"] = t * 0.35
                else:
                    weights["forearm_upper"] = 1.0
            else:
                best_f = None
                best_d = 1e9
                for fk, bns in finger_groups.items():
                    d_min = min(_point_to_segment_dist(p, *segs[bn])[0] for bn in bns)
                    if d_min < best_d:
                        best_d = d_min
                        best_f = fk

                in_thumb = (best_f == "f1" and (p.x * self.sx) > 0.028 and p.y > 0.020 and best_d < 0.019)
                in_digit = (best_f in ("f2", "f3", "f4", "f5") and p.y > 0.073 and best_d < 0.015)

                if in_thumb or in_digit:
                    chain = finger_groups[best_f]
                    raw = {}
                    for bn in chain:
                        d, _ = _point_to_segment_dist(p, *segs[bn])
                        raw[bn] = math.exp(-((d / 0.0080) ** 2))
                    base_head = segs[chain[0]][0]
                    if in_digit:
                        palm_blend = max(0.0, min(1.0, (0.088 - p.y) / 0.016))
                        if palm_blend > 0.0:
                            raw["palm"] = palm_blend * 1.4
                    else:
                        d_cmc = (p - base_head).length
                        if d_cmc < 0.022:
                            raw["palm"] = max(0.0, (0.022 - d_cmc) / 0.022) * 1.3
                    weights = raw
                else:
                    if p.y < 0.016:
                        t = max(0.0, min(1.0, (p.y - (-0.012)) / 0.028))
                        weights["forearm_upper"] = (1.0 - t) * 0.55
                        weights["wrist"] = 0.45 + 0.35 * (1.0 - abs(2.0 * t - 1.0))
                        weights["palm"] = t * 0.55
                    else:
                        weights["palm"] = 1.0

            total = sum(weights.values())
            if total > 1e-8:
                for bn, w in weights.items():
                    if w / total > 0.005:
                        vgroups[bn].add([v.index], w / total, "REPLACE")

        arm_mod = obj.modifiers.new("Armature", type="ARMATURE")
        arm_mod.object = arm

        cs = obj.modifiers.new("CorrectiveSmooth", type="CORRECTIVE_SMOOTH")
        cs.factor = 0.65
        cs.iterations = 6
        cs.smooth_type = "LENGTH_WEIGHTED"

    def _build_fingernails(self) -> None:
        """Add subtle satin nail accents (one clean object per distal bone -> zero vertex stretching)."""
        nail_mat = _make_principled_material(
            f"{self.name_prefix}_NailMat",
            base_color=(0.62, 0.46, 0.38, 1.0),
            roughness=0.24,
            coat_weight=0.30,
        )
        nail_specs = [
            ("f1_ip", 0.0050, 0.0064, 0.0056),
            ("f2_dip", 0.0040, 0.0055, 0.0047),
            ("f3_dip", 0.0043, 0.0058, 0.0050),
            ("f4_dip", 0.0038, 0.0053, 0.0046),
            ("f5_dip", 0.0033, 0.0046, 0.0040),
        ]
        for bn, rx, ry, z_off in nail_specs:
            h, t = self.joints[bn]
            c = h.lerp(t, 0.66) + Vector((0.0, 0.0, z_off))
            bm = bmesh.new()
            _add_ellipsoid(bm, c, (rx, ry, 0.0013))
            mesh = bpy.data.meshes.new(f"{self.name_prefix}_Nail_{bn}_Mesh")
            bm.to_mesh(mesh)
            bm.free()
            for poly in mesh.polygons:
                poly.use_smooth = True
            obj = bpy.data.objects.new(f"{self.name_prefix}_Nail_{bn}", mesh)
            bpy.context.scene.collection.objects.link(obj)
            obj.parent = self.armature_obj
            vg = obj.vertex_groups.new(name=bn)
            vg.add(list(range(len(mesh.vertices))), 1.0, "REPLACE")
            am = obj.modifiers.new("Armature", type="ARMATURE")
            am.object = self.armature_obj
            obj.data.materials.append(nail_mat)

    def _build_cuff_sleeve(self) -> None:
        bm = bmesh.new()
        _add_capsule_loft(
            bm,
            self._p(0.0, -0.265, 0.004),
            self._p(0.0, -0.195, 0.002),
            rx0=0.036, rz0=0.029,
            rx1=0.034, rz1=0.027,
            rings=8, segs=24, cap_start=True, cap_end=False,
        )
        mesh = bpy.data.meshes.new(f"{self.name_prefix}_CuffMesh")
        bm.to_mesh(mesh)
        bm.free()
        for poly in mesh.polygons:
            poly.use_smooth = True
        cuff_obj = bpy.data.objects.new(f"{self.name_prefix}_Cuff", mesh)
        bpy.context.scene.collection.objects.link(cuff_obj)
        cuff_obj.parent = self.armature_obj
        vg = cuff_obj.vertex_groups.new(name="forearm_upper")
        vg.add(list(range(len(mesh.vertices))), 1.0, "REPLACE")
        am = cuff_obj.modifiers.new("Armature", type="ARMATURE")
        am.object = self.armature_obj

        cuff_mat = _make_principled_material(
            f"{self.name_prefix}_CuffMat",
            base_color=(0.11, 0.14, 0.20, 1.0),
            roughness=0.78,
        )
        cuff_obj.data.materials.append(cuff_mat)

    def set_pose_bone_euler(self, bone_name: str, deg_xyz: Tuple[float, float, float], frame: int) -> None:
        pb = self.armature_obj.pose.bones[bone_name]
        pb.rotation_euler = Euler(tuple(math.radians(a) for a in deg_xyz), "XYZ")
        pb.keyframe_insert(data_path="rotation_euler", frame=frame)

    def set_root_transform(
        self,
        loc: Tuple[float, float, float],
        frame: int,
        rot_deg: Tuple[float, float, float] = (0.0, 0.0, 0.0),
    ) -> None:
        pb = self.armature_obj.pose.bones["root_arm"]
        pb.location = Vector(loc)
        pb.rotation_euler = Euler(tuple(math.radians(a) for a in rot_deg), "XYZ")
        pb.keyframe_insert(data_path="location", frame=frame)
        pb.keyframe_insert(data_path="rotation_euler", frame=frame)


def build_rotation_arc_indicator(
    parent_armature: bpy.types.Object,
    parent_bone: str,
    center_local: Vector,
    radius: float = 0.044,
    span_deg: float = 68.0,
) -> Tuple[bpy.types.Object, bpy.types.NodeSocket, bpy.types.NodeSocket]:
    """Build sleek translucent coronal forearm rotation arc (CCW blue + CW emerald)."""
    def _build_half_arc(name: str, deg_start: float, deg_end: float, arrow_dir: int,
                        accent_rgb: Tuple[float, float, float]) -> Tuple[bpy.types.Object, bpy.types.NodeSocket]:
        bm = bmesh.new()
        steps = 18
        tube_r = 0.0023
        ring_segs = 10
        rings: List[List[bmesh.types.BMVert]] = []
        for i in range(steps + 1):
            t = i / steps
            ang = math.radians(deg_start + (deg_end - deg_start) * t)
            c = Vector((
                center_local.x + math.sin(ang) * radius,
                center_local.y,
                center_local.z + math.cos(ang) * radius,
            ))
            radial = Vector((math.sin(ang), 0.0, math.cos(ang))).normalized()
            y_ax = Vector((0.0, 1.0, 0.0))
            rad_scale = 0.65 + 0.35 * math.sin(min(1.0, t * 2.5) * math.pi * 0.5)
            rings.append([
                bm.verts.new(c + radial * (math.cos(2.0 * math.pi * j / ring_segs) * tube_r * rad_scale)
                               + y_ax * (math.sin(2.0 * math.pi * j / ring_segs) * tube_r * rad_scale))
                for j in range(ring_segs)
            ])

        for i in range(len(rings) - 1):
            r0, r1 = rings[i], rings[i + 1]
            for j in range(ring_segs):
                jn = (j + 1) % ring_segs
                bm.faces.new((r0[j], r0[jn], r1[jn], r1[j]))

        tip_ang = math.radians(deg_end if arrow_dir > 0 else deg_start)
        tip_base = Vector((
            center_local.x + math.sin(tip_ang) * radius,
            center_local.y,
            center_local.z + math.cos(tip_ang) * radius,
        ))
        tang = Vector((math.cos(tip_ang) * arrow_dir, 0.0, -math.sin(tip_ang) * arrow_dir)).normalized()
        radial = Vector((math.sin(tip_ang), 0.0, math.cos(tip_ang))).normalized()
        y_ax = Vector((0.0, 1.0, 0.0))
        cone_r = 0.0056
        cone_l = 0.0115
        base_ring = [
            bm.verts.new(tip_base + radial * (math.cos(2.0 * math.pi * j / ring_segs) * cone_r)
                                  + y_ax * (math.sin(2.0 * math.pi * j / ring_segs) * cone_r))
            for j in range(ring_segs)
        ]
        apex = bm.verts.new(tip_base + tang * cone_l)
        for j in range(ring_segs):
            jn = (j + 1) % ring_segs
            bm.faces.new((base_ring[j], base_ring[jn], apex))
        bm.faces.new(list(reversed(base_ring)))

        mesh = bpy.data.meshes.new(name + "Mesh")
        bm.to_mesh(mesh)
        bm.free()
        for poly in mesh.polygons:
            poly.use_smooth = True

        obj = bpy.data.objects.new(name, mesh)
        bpy.context.scene.collection.objects.link(obj)
        obj.parent = parent_armature
        vg = obj.vertex_groups.new(name=parent_bone)
        vg.add(list(range(len(mesh.vertices))), 1.0, "REPLACE")
        am = obj.modifiers.new("Armature", type="ARMATURE")
        am.object = parent_armature

        mat = bpy.data.materials.new(name + "Mat")
        mat.use_nodes = True
        nt = mat.node_tree
        bsdf = nt.nodes.get("Principled BSDF")
        out_node = nt.nodes.get("Material Output")
        bsdf.inputs["Roughness"].default_value = 0.30

        val = nt.nodes.new("ShaderNodeValue")
        val.outputs[0].default_value = 0.25

        mix_col = nt.nodes.new("ShaderNodeMix")
        mix_col.data_type = "RGBA"
        mix_col.inputs["A"].default_value = (0.30, 0.36, 0.44, 1.0)
        mix_col.inputs["B"].default_value = (*accent_rgb, 1.0)

        alpha_map = nt.nodes.new("ShaderNodeMapRange")
        alpha_map.inputs["From Min"].default_value = 0.0
        alpha_map.inputs["From Max"].default_value = 1.0
        alpha_map.inputs["To Min"].default_value = 0.24
        alpha_map.inputs["To Max"].default_value = 0.96

        nt.links.clear()
        nt.links.new(val.outputs[0], mix_col.inputs["Factor"])
        nt.links.new(mix_col.outputs["Result"], bsdf.inputs["Base Color"])
        nt.links.new(val.outputs[0], alpha_map.inputs["Value"])
        nt.links.new(alpha_map.outputs["Result"], bsdf.inputs["Alpha"])
        if "Emission Color" in bsdf.inputs:
            bsdf.inputs["Emission Color"].default_value = (*accent_rgb, 1.0)
            em_mul = nt.nodes.new("ShaderNodeMath")
            em_mul.operation = "MULTIPLY"
            em_mul.inputs[1].default_value = 1.6
            nt.links.new(val.outputs[0], em_mul.inputs[0])
            nt.links.new(em_mul.outputs[0], bsdf.inputs["Emission Strength"])
        nt.links.new(bsdf.outputs["BSDF"], out_node.inputs["Surface"])

        obj.data.materials.append(mat)
        return obj, val.outputs[0]

    half = span_deg * 0.5
    ccw_obj, ccw_sock = _build_half_arc("RotArc_CCW", -half, -5.0, -1, (0.04, 0.45, 0.96))
    cw_obj, cw_sock = _build_half_arc("RotArc_CW", 5.0, half, +1, (0.08, 0.68, 0.38))
    return ccw_obj, ccw_sock, cw_sock


def build_motion_ribbon(
    name: str,
    points: List[Vector],
    accent_rgb: Tuple[float, float, float],
    tube_r: float = 0.0020,
    with_arrowhead: bool = True,
) -> Tuple[bpy.types.Object, bpy.types.NodeSocket]:
    """Build a sleek translucent 3D trajectory ribbon/arrow along arbitrary world-space points."""
    bm = bmesh.new()
    ring_segs = 10
    rings: List[List[bmesh.types.BMVert]] = []
    n = len(points)
    for i, p in enumerate(points):
        if i == 0:
            tang = (points[1] - points[0]).normalized()
        elif i == n - 1:
            tang = (points[-1] - points[-2]).normalized()
        else:
            tang = (points[i + 1] - points[i - 1]).normalized()
        ref = Vector((0.0, 0.0, 1.0))
        if abs(tang.dot(ref)) > 0.92:
            ref = Vector((0.0, 1.0, 0.0))
        u = tang.cross(ref).normalized()
        v = tang.cross(u).normalized()
        t = i / max(1, n - 1)
        taper = 0.45 + 0.55 * math.sin(min(1.0, t * 2.5) * math.pi * 0.5)
        rings.append([
            bm.verts.new(p + u * (math.cos(2.0 * math.pi * j / ring_segs) * tube_r * taper)
                           + v * (math.sin(2.0 * math.pi * j / ring_segs) * tube_r * taper))
            for j in range(ring_segs)
        ])

    for i in range(len(rings) - 1):
        r0, r1 = rings[i], rings[i + 1]
        for j in range(ring_segs):
            jn = (j + 1) % ring_segs
            bm.faces.new((r0[j], r0[jn], r1[jn], r1[j]))

    if with_arrowhead and n >= 2:
        tip_base = points[-1]
        tang = (points[-1] - points[-2]).normalized()
        ref = Vector((0.0, 0.0, 1.0))
        if abs(tang.dot(ref)) > 0.92:
            ref = Vector((0.0, 1.0, 0.0))
        u = tang.cross(ref).normalized()
        v = tang.cross(u).normalized()
        cone_r = tube_r * 2.6
        cone_l = tube_r * 5.2
        base_ring = [
            bm.verts.new(tip_base + u * (math.cos(2.0 * math.pi * j / ring_segs) * cone_r)
                                  + v * (math.sin(2.0 * math.pi * j / ring_segs) * cone_r))
            for j in range(ring_segs)
        ]
        apex = bm.verts.new(tip_base + tang * cone_l)
        for j in range(ring_segs):
            jn = (j + 1) % ring_segs
            bm.faces.new((base_ring[j], base_ring[jn], apex))
        bm.faces.new(list(reversed(base_ring)))

    mesh = bpy.data.meshes.new(name + "Mesh")
    bm.to_mesh(mesh)
    bm.free()
    for poly in mesh.polygons:
        poly.use_smooth = True

    obj = bpy.data.objects.new(name, mesh)
    bpy.context.scene.collection.objects.link(obj)

    mat = bpy.data.materials.new(name + "Mat")
    mat.use_nodes = True
    nt = mat.node_tree
    bsdf = nt.nodes.get("Principled BSDF")
    out_node = nt.nodes.get("Material Output")
    bsdf.inputs["Base Color"].default_value = (*accent_rgb, 1.0)
    bsdf.inputs["Roughness"].default_value = 0.28

    val = nt.nodes.new("ShaderNodeValue")
    val.outputs[0].default_value = 0.8

    nt.links.clear()
    nt.links.new(val.outputs[0], bsdf.inputs["Alpha"])
    if "Emission Color" in bsdf.inputs:
        bsdf.inputs["Emission Color"].default_value = (*accent_rgb, 1.0)
        mul = nt.nodes.new("ShaderNodeMath")
        mul.operation = "MULTIPLY"
        mul.inputs[1].default_value = 1.6
        nt.links.new(val.outputs[0], mul.inputs[0])
        nt.links.new(mul.outputs[0], bsdf.inputs["Emission Strength"])
    nt.links.new(bsdf.outputs["BSDF"], out_node.inputs["Surface"])
    obj.data.materials.append(mat)
    return obj, val.outputs[0]


def create_aimed_camera(
    name: str,
    location: Tuple[float, float, float],
    target: Tuple[float, float, float],
    lens_mm: float = 65.0,
) -> bpy.types.Object:
    cam_data = bpy.data.cameras.new(name)
    cam_data.lens = lens_mm
    cam_data.clip_start = 0.01
    cam_data.clip_end = 20.0
    cam_obj = bpy.data.objects.new(name, cam_data)
    bpy.context.scene.collection.objects.link(cam_obj)
    cam_obj.location = Vector(location)
    direction = Vector(target) - cam_obj.location
    cam_obj.rotation_euler = direction.to_track_quat("-Z", "Y").to_euler()
    bpy.context.scene.camera = cam_obj
    return cam_obj
