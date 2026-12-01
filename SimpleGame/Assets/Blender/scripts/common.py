# 햇살마을 3D 에셋 생성 공용 헬퍼 (Blender 5.2, --background 로 실행)
#
# 좌표계: 1 BU = 1 타일 = 1m, Z 위, 캐릭터 정면은 -Y (glTF 로 내보내면 +Z 정면 / Y 위)
# 모든 메시는 로우폴리 + 플랫 셰이딩, 색은 텍스처 없이 머티리얼 단색(팔레트)으로 표현한다.
import math
import os

import bmesh
import bpy
from mathutils import Euler, Matrix, Quaternion, Vector

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.dirname(HERE)                      # Assets/Blender
EXPORT_DIR = os.path.join(ROOT, "export")
PREVIEW_DIR = os.path.join(ROOT, "previews")
FPS = 30

# ---------------------------------------------------------------- 팔레트
# 기존 2D 아틀라스(파스텔 + 따뜻한 시골 마을 톤)에서 뽑은 색. sRGB hex, 거칠기
PALETTE = {
    # 피부
    "Skin_Light":   ("#f6d7c0", 0.7),
    "Skin_Warm":    ("#eec3a0", 0.7),
    "Skin_Tan":     ("#c99272", 0.7),
    "Blush":        ("#f39a9a", 0.8),
    # 얼굴
    "Eye_Dark":     ("#2b2233", 0.3),
    "Eye_White":    ("#ffffff", 0.3),
    "Mouth":        ("#a8505a", 0.6),
    # 머리카락
    "Hair_Black":   ("#2c2a33", 0.55),
    "Hair_Brown":   ("#6b4330", 0.55),
    "Hair_Chestnut": ("#8a5a3c", 0.55),
    "Hair_Grey":    ("#c9c4cf", 0.6),
    "Hair_Lilac":   ("#b8afc6", 0.6),
    # 옷감
    "Cloth_Navy":   ("#2f4673", 0.8),
    "Cloth_Blue":   ("#3e66a8", 0.8),
    "Cloth_Denim":  ("#4d6f9c", 0.85),
    "Cloth_Green":  ("#5a8f5b", 0.8),
    "Cloth_Olive":  ("#6f7d4a", 0.85),
    "Cloth_Pink":   ("#ef9fb8", 0.8),
    "Cloth_Yellow": ("#f2c94c", 0.8),
    "Cloth_Red":    ("#d9473f", 0.8),
    "Cloth_Beige":  ("#e6d3b0", 0.85),
    "Cloth_Cream":  ("#f5eedc", 0.85),
    "Cloth_White":  ("#f4f4f2", 0.8),
    "Cloth_Brown":  ("#7a5236", 0.85),
    "Cloth_Charcoal": ("#3b3b44", 0.85),
    "Cloth_Khaki":  ("#b39d72", 0.85),
    "Cloth_Lilac":  ("#a98fc7", 0.8),
    "Cloth_Jade":   ("#bfe0d2", 0.85),
    "Lacquer_Black": ("#26252c", 0.35),
    "Leather":      ("#5b3a26", 0.6),
    "Rubber":       ("#2e2e33", 0.7),
    "Straw":        ("#e8c46a", 0.9),
    "Ribbon_Red":   ("#c83a3a", 0.7),
    "Metal":        ("#b8c0c8", 0.25),
    "Metal_Dark":   ("#5d6670", 0.35),
    "Gold":         ("#f2c12e", 0.25),
    "Gem_Red":      ("#e0405a", 0.15),
    "Gem_Blue":     ("#4aa3ff", 0.15),
    "Gem_Green":    ("#4cd18a", 0.15),
    # 몬스터
    "Slime_Green":  ("#6fcf5a", 0.2),
    "Slime_GreenDark": ("#3f9a3a", 0.3),
    "Slime_Blue":   ("#5a7ff0", 0.2),
    "Slime_BlueDark": ("#3550b8", 0.3),
    "Mush_Red":     ("#d93c3c", 0.5),
    "Mush_Spot":    ("#fbf4e6", 0.6),
    "Mush_Stem":    ("#f3e2c4", 0.75),
    "Mush_Gill":    ("#d9bf96", 0.8),
    "Boar_Fur":     ("#7b5236", 0.9),
    "Boar_FurDark": ("#4a3122", 0.9),
    "Boar_Snout":   ("#d99a8a", 0.7),
    "Hoof":         ("#2f2420", 0.6),
    "Tusk":         ("#f5ecd6", 0.4),
    # 집/소품
    "Siding_White": ("#eeeae2", 0.85),
    "Siding_Cream": ("#efe0bf", 0.85),
    "Siding_Beige": ("#e3cfa8", 0.85),
    "Siding_Red":   ("#b8362f", 0.85),
    "Trim_White":   ("#fbfaf6", 0.7),
    "Roof_Blue":    ("#36599a", 0.75),
    "Roof_Green":   ("#3f8a5a", 0.75),
    "Roof_Red":     ("#c23b33", 0.75),
    "Roof_Orange":  ("#d9773a", 0.75),
    "Roof_Charcoal": ("#3c3d47", 0.75),
    "Stone":        ("#a5a29a", 0.95),
    "Stone_Dark":   ("#7c7a74", 0.95),
    "Brick":        ("#9c4a3a", 0.9),
    "Wood":         ("#a5713f", 0.8),
    "Wood_Dark":    ("#6e4626", 0.8),
    "Wood_Light":   ("#d3a46b", 0.8),
    "Glass_Warm":   ("#ffd98a", 0.1),
    "Glass_Blue":   ("#a9d4f0", 0.1),
    "Shutter_Green": ("#3f7a4f", 0.7),
    "Shutter_Blue": ("#3c5f9a", 0.7),
    "Shutter_Red":  ("#a8433a", 0.7),
    "Flower_Pink":  ("#ff8fb1", 0.7),
    "Flower_Yellow": ("#ffd447", 0.7),
    "Flower_Red":   ("#e94848", 0.7),
    "Leaf":         ("#5aa04a", 0.8),
    "Soil":         ("#6a4a32", 0.95),
    "Awning_Red":   ("#d9473f", 0.8),
    "Fabric_Blue":  ("#7aa5d6", 0.9),
    "Fabric_Pink":  ("#f2b5c4", 0.9),
    "Fabric_Cream": ("#f2e6cc", 0.9),
    "Onggi":        ("#5a3a28", 0.4),
    "Appliance":    ("#e9ecef", 0.4),
}
EMISSIVE = {"Glass_Warm": 0.6}


def srgb_to_linear(c):
    return c / 12.92 if c <= 0.04045 else ((c + 0.055) / 1.055) ** 2.4


def hex_rgb(h):
    h = h.lstrip("#")
    return tuple(srgb_to_linear(int(h[i:i + 2], 16) / 255.0) for i in (0, 2, 4))


def mat(name):
    m = bpy.data.materials.get(name)
    if m:
        return m
    hx, rough = PALETTE[name]
    m = bpy.data.materials.new(name)
    rgb = hex_rgb(hx)
    m.diffuse_color = (*rgb, 1.0)
    m.use_nodes = True
    bsdf = m.node_tree.nodes.get("Principled BSDF")
    bsdf.inputs["Base Color"].default_value = (*rgb, 1.0)
    bsdf.inputs["Roughness"].default_value = rough
    if name in EMISSIVE:
        bsdf.inputs["Emission Color"].default_value = (*rgb, 1.0)
        bsdf.inputs["Emission Strength"].default_value = EMISSIVE[name]
    return m


def reset_scene():
    bpy.ops.wm.read_factory_settings(use_empty=True)
    s = bpy.context.scene
    s.render.fps = FPS
    s.unit_settings.system = "METRIC"
    return s


def collection(name, parent=None):
    c = bpy.data.collections.get(name)
    if not c:
        c = bpy.data.collections.new(name)
        (parent or bpy.context.scene.collection).children.link(c)
    return c


# ---------------------------------------------------------------- 메시 빌더
def _mtx(loc=(0, 0, 0), rot=(0, 0, 0), scale=(1, 1, 1)):
    r = Euler([math.radians(a) for a in rot], "XYZ").to_matrix().to_4x4()
    s = Matrix.Diagonal((*scale, 1.0))
    return Matrix.Translation(loc) @ r @ s


class MeshBuilder:
    """여러 프리미티브를 한 메시에 모으면서 재질 슬롯과 본 가중치(버텍스 그룹)를 같이 기록한다.

    bone 은 문자열(그 본에 100%) 또는 함수 f(co) -> {본: 가중치} 로 줄 수 있다.
    """

    def __init__(self, name):
        self.name = name
        self.bm = bmesh.new()
        self.uv = self.bm.loops.layers.uv.new("UVMap")
        self.dl = self.bm.verts.layers.deform.verify()
        self.mats = []
        self.groups = []

    def _mi(self, m):
        if m not in self.mats:
            self.mats.append(m)
        return self.mats.index(m)

    def _gi(self, g):
        if g not in self.groups:
            self.groups.append(g)
        return self.groups.index(g)

    def _finish(self, verts, material, bone):
        verts = [v for v in verts if v.is_valid]
        vs = set(verts)
        faces = {f for v in verts for f in v.link_faces}
        mi = self._mi(material)
        for f in faces:
            f.material_index = mi
            f.smooth = False
        if bone is not None:
            for v in verts:
                w = {bone: 1.0} if isinstance(bone, str) else bone(v.co)
                for b, val in w.items():
                    if val > 1e-4:
                        v[self.dl][self._gi(b)] = val
        return verts

    def cube(self, material, loc=(0, 0, 0), size=(1, 1, 1), rot=(0, 0, 0), bone=None):
        r = bmesh.ops.create_cube(self.bm, size=1.0, matrix=_mtx(loc, rot, size), calc_uvs=True)
        return self._finish(r["verts"], material, bone)

    def sphere(self, material, loc=(0, 0, 0), radius=(1, 1, 1), rot=(0, 0, 0), seg=10, rings=7,
               bone=None, keep=None):
        if not isinstance(radius, (tuple, list)):
            radius = (radius, radius, radius)
        r = bmesh.ops.create_uvsphere(self.bm, u_segments=seg, v_segments=rings, radius=1.0,
                                      matrix=_mtx(loc, rot, radius), calc_uvs=True)
        verts = r["verts"]
        if keep:  # keep(co) 가 False 인 버텍스는 지워서 반구/캡 같은 모양을 만든다
            dead = [v for v in verts if not keep(v.co)]
            bmesh.ops.delete(self.bm, geom=dead, context="VERTS")
        return self._finish(verts, material, bone)

    def cyl(self, material, loc=(0, 0, 0), r1=0.5, r2=None, depth=1.0, rot=(0, 0, 0),
            scale=(1, 1, 1), seg=8, bone=None, caps=True):
        r2 = r1 if r2 is None else r2
        r = bmesh.ops.create_cone(self.bm, cap_ends=caps, cap_tris=False, segments=seg, radius1=r1,
                                  radius2=r2, depth=depth, matrix=_mtx(loc, rot, scale), calc_uvs=True)
        return self._finish(r["verts"], material, bone)

    def limb(self, material, p1, p2, r1, r2=None, seg=8, bone=None, caps=True):
        """p1 -> p2 를 잇는 원기둥(팔다리)."""
        p1, p2 = Vector(p1), Vector(p2)
        d = p2 - p1
        q = Vector((0, 0, 1)).rotation_difference(d.normalized())
        r2 = r1 if r2 is None else r2
        m = Matrix.Translation((p1 + p2) / 2) @ q.to_matrix().to_4x4()
        # create_cone 은 -Z 쪽이 radius1
        r = bmesh.ops.create_cone(self.bm, cap_ends=caps, cap_tris=False, segments=seg, radius1=r1,
                                  radius2=r2, depth=d.length, matrix=m, calc_uvs=True)
        return self._finish(r["verts"], material, bone)

    def poly(self, material, verts, faces, bone=None, loc=(0, 0, 0), rot=(0, 0, 0), scale=(1, 1, 1)):
        m = _mtx(loc, rot, scale)
        vs = [self.bm.verts.new(m @ Vector(v)) for v in verts]
        for f in faces:
            try:
                self.bm.faces.new([vs[i] for i in f])
            except ValueError:
                pass
        return self._finish(vs, material, bone)

    def prism(self, material, profile, depth, loc=(0, 0, 0), rot=(0, 0, 0), bone=None):
        """XZ 평면 다각형 profile 을 Y 방향으로 depth 만큼 밀어낸 기둥 (박공, 쐐기 등)."""
        n = len(profile)
        h = depth / 2
        verts = [(x, -h, z) for x, z in profile] + [(x, h, z) for x, z in profile]
        faces = [list(range(n))[::-1], list(range(n, 2 * n))]
        for i in range(n):
            j = (i + 1) % n
            faces.append([i, j, n + j, n + i])
        return self.poly(material, verts, faces, bone=bone, loc=loc, rot=rot)

    def build(self, collection_=None):
        bm = self.bm
        bmesh.ops.recalc_face_normals(bm, faces=bm.faces)
        me = bpy.data.meshes.new(self.name)
        bm.to_mesh(me)
        bm.free()
        for m in self.mats:
            me.materials.append(mat(m))
        ob = bpy.data.objects.new(self.name, me)
        for g in self.groups:
            ob.vertex_groups.new(name=g)
        (collection_ or bpy.context.scene.collection).objects.link(ob)
        return ob


def ellipsoid_front_y(center, radius, x, z):
    """타원체 앞면(-Y) 표면의 y 좌표 — 얼굴 부품을 머리 표면에 붙일 때 사용."""
    cx, cy, cz = center
    rx, ry, rz = radius
    t = 1 - ((x - cx) / rx) ** 2 - ((z - cz) / rz) ** 2
    return cy - ry * math.sqrt(max(t, 0.0))


# ---------------------------------------------------------------- 리그
def make_armature(name, bones, coll):
    """bones: [(이름, head, tail, parent)]  — roll 0, 연결 여부는 head==부모 tail 이면 자동."""
    arm = bpy.data.armatures.new(name)
    arm.display_type = "STICK"
    ob = bpy.data.objects.new(name, arm)
    coll.objects.link(ob)
    bpy.context.view_layer.objects.active = ob
    bpy.ops.object.mode_set(mode="EDIT")
    for bname, h, t, parent in bones:
        eb = arm.edit_bones.new(bname)
        eb.head, eb.tail, eb.roll = h, t, 0.0
        if parent:
            eb.parent = arm.edit_bones[parent]
            eb.use_connect = (Vector(h) - eb.parent.tail).length < 1e-5
    bpy.ops.object.mode_set(mode="OBJECT")
    for pb in ob.pose.bones:
        pb.rotation_mode = "QUATERNION"
    return ob


def bind(mesh_ob, arm_ob):
    mesh_ob.parent = arm_ob
    mod = mesh_ob.modifiers.new("Armature", "ARMATURE")
    mod.object = arm_ob
    return mesh_ob


class Animator:
    """본 회전/이동을 '아마추어 공간 축(X=캐릭터 왼쪽, -Y=정면, Z=위)' 으로 적고 키를 찍는다.

    pose(frame, {본: dict(r=(x,y,z)도, t=(x,y,z), s=(x,y,z))})
    지정 안 한 본은 그 프레임에 기본(레스트) 포즈로 키가 찍히므로, 모든 동작은
    기본 포즈에서 출발해 기본 포즈로 돌아오고 동작 간 보간이 깔끔하게 된다.
    """

    def __init__(self, arm_ob):
        self.ob = arm_ob
        self.rest = {b.name: b.matrix_local.to_quaternion() for b in arm_ob.data.bones}
        self.names = [b.name for b in arm_ob.data.bones]

    def begin(self, name):
        ad = self.ob.animation_data or self.ob.animation_data_create()
        act = bpy.data.actions.new(name)
        act.use_fake_user = True
        ad.action = act
        self.act = act
        return act

    def pose(self, frame, spec=None, keyall=True):
        spec = spec or {}
        names = self.names if keyall else list(spec)
        for n in names:
            pb = self.ob.pose.bones[n]
            d = spec.get(n, {})
            rq = self.rest[n]
            r = d.get("r", (0, 0, 0))
            qa = Euler([math.radians(a) for a in r], "XYZ").to_quaternion()
            pb.rotation_quaternion = rq.inverted() @ qa @ rq
            t = Vector(d.get("t", (0, 0, 0)))
            pb.location = rq.inverted() @ t
            s = d.get("s", (1, 1, 1))
            sm = rq.inverted().to_matrix() @ Matrix.Diagonal(s) @ rq.to_matrix()
            pb.scale = (abs(sm[0][0]), abs(sm[1][1]), abs(sm[2][2]))
            for p in ("rotation_quaternion", "location", "scale"):
                pb.keyframe_insert(p, frame=frame, group=n)

    def end(self, frame_end, cyclic=False):
        act = self.act
        act.frame_range = (1, frame_end)
        act.use_frame_range = True
        act.use_cyclic = cyclic
        self.ob.animation_data.action = None
        return act


def push_nla(arm_ob, actions):
    """액션마다 NLA 트랙을 하나씩 만든다 (glTF NLA_TRACKS 모드로 동작별 애니메이션이 나간다)."""
    ad = arm_ob.animation_data or arm_ob.animation_data_create()
    ad.action = None
    for t in list(ad.nla_tracks):
        ad.nla_tracks.remove(t)
    for act in actions:
        tr = ad.nla_tracks.new()
        tr.name = act.get("clip", act.name)  # 동작 이름(Walk 등)은 모든 에셋 공통
        st = tr.strips.new(act.name, int(act.frame_range[0]), act)
        if len(act.slots):
            try:
                st.action_slot = act.slots[0]
            except Exception:
                pass
        tr.mute = False
        tr.is_solo = False


# ---------------------------------------------------------------- 내보내기 / 미리보기
def select_only(objs):
    bpy.ops.object.select_all(action="DESELECT")
    for o in objs:
        o.hide_set(False)
        o.select_set(True)
    bpy.context.view_layer.objects.active = objs[0]


def descendants(ob):
    out = [ob]
    for c in ob.children:
        out += descendants(c)
    return out


def export_glb(objs, name, animated=True):
    os.makedirs(EXPORT_DIR, exist_ok=True)
    select_only(objs)
    path = os.path.join(EXPORT_DIR, name + ".glb")
    kw = dict(filepath=path, export_format="GLB", use_selection=True, export_yup=True,
              export_apply=False, export_skins=animated, export_animations=animated)
    if animated:
        kw.update(export_animation_mode="NLA_TRACKS", export_optimize_animation_size=False,
                  export_anim_slide_to_zero=True)
    bpy.ops.export_scene.gltf(**kw)
    return path


def render_preview(name, target=(0, 0, 0.6), dist=4.0, ortho=3.0, res=(900, 700), frame=None):
    """쿼터뷰(게임 시점과 비슷한 45도) 정사영 미리보기."""
    s = bpy.context.scene
    os.makedirs(PREVIEW_DIR, exist_ok=True)
    cam_d = bpy.data.cameras.get("PreviewCam") or bpy.data.cameras.new("PreviewCam")
    cam = bpy.data.objects.get("PreviewCam") or bpy.data.objects.new("PreviewCam", cam_d)
    if cam.name not in s.collection.objects:
        s.collection.objects.link(cam)
    cam_d.type = "ORTHO"
    cam_d.ortho_scale = ortho
    tgt = Vector(target)
    d = Vector((1.0, -1.0, 0.95)).normalized() * dist
    cam.location = tgt + d
    cam.rotation_euler = (-d).to_track_quat("-Z", "Y").to_euler()
    s.camera = cam
    sun_d = bpy.data.lights.get("PreviewSun") or bpy.data.lights.new("PreviewSun", "SUN")
    sun = bpy.data.objects.get("PreviewSun") or bpy.data.objects.new("PreviewSun", sun_d)
    if sun.name not in s.collection.objects:
        s.collection.objects.link(sun)
    sun_d.energy = 3.5
    sun.rotation_euler = (math.radians(50), math.radians(10), math.radians(30))
    if not s.world:
        s.world = bpy.data.worlds.new("World")
    s.world.use_nodes = True
    bg = s.world.node_tree.nodes.get("Background")
    bg.inputs[0].default_value = (0.55, 0.62, 0.72, 1)
    bg.inputs[1].default_value = 0.9
    s.render.engine = "BLENDER_EEVEE"
    s.render.resolution_x, s.render.resolution_y = res
    s.render.film_transparent = False
    s.view_settings.view_transform = "Standard"
    if frame is not None:
        s.frame_set(frame)
    s.render.filepath = os.path.join(PREVIEW_DIR, name + ".png")
    bpy.ops.render.render(write_still=True)
    return s.render.filepath


def remove_preview_rig():
    for n in ("PreviewCam", "PreviewSun"):
        o = bpy.data.objects.get(n)
        if o:
            bpy.data.objects.remove(o)
