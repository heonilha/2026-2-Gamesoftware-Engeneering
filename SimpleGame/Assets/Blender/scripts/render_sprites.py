# 3D 에셋 → 게임 스프라이트 프레임 렌더 (Blender 5.2, --background)
#
#   blender --background --factory-startup --python render_sprites.py
#   python pack_sprites.py          (프레임 → 시트 + Tools/asset_gen/blender_index.py)
#
# 게임은 2.5D 스프라이트 아틀라스를 쓰므로, 3D 모델을 게임과 같은 투영(2:1 아이소메트릭)의
# 정사영 카메라로 미리 렌더해 프레임 PNG 로 만든다.
#   - 카메라: 고도 30도, 방위 (+X, -Y) 쪽. 블렌더 +X = 게임 +x(화면 오른쪽 아래),
#     블렌더 -Y = 게임 +y(화면 왼쪽 아래). 1 BU = 1 타일.
#   - 캐릭터·몬스터는 게임 스프라이트 크기에 맞춰 확대(CHAR_PX), 집은 실제 타일 크기(HOUSE_PX)로
#     그려서 발자국(footprint)이 충돌 상자와 정확히 맞는다.
#   - 모든 프레임은 SS 배율로 크게 렌더하고 pack_sprites.py 가 줄여서 가장자리를 부드럽게 한다.
# 결과: Assets/Blender/sprites/_frames/*.png + frames.json (기준점·발자국 포함)
import json
import math
import os
import sys

import bpy
from bpy_extras.object_utils import world_to_camera_view
from mathutils import Vector

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
from common import ROOT, bind, mat, push_nla  # noqa: E402

FRAMES_DIR = os.path.join(ROOT, "sprites", "_frames")
SS = 2                       # supersampling factor (pack_sprites.py scales back down)
CHAR_PX = 84.0 * SS          # character/monster pixels per world unit (matches the 2D sprites' size)
HOUSE_PX = 45.25 * SS        # one tile = 64 px wide diamond: sqrt(2) * 45.25
ELEV = math.radians(30.0)    # 2:1 dimetric
CAM_DIR = Vector((1.0, -1.0, math.sqrt(2.0) * math.tan(ELEV))).normalized()

# 화면 방향별 캐릭터 회전 (정면 -Y 기준): down = 카메라를 봄, up = 등, side = 화면 왼쪽
VIEWS = {"down": 45.0, "up": -135.0, "side": -45.0}

ONLY = set(a for a in sys.argv[sys.argv.index("--") + 1:]) if "--" in sys.argv else set()
frames = []


# ---------------------------------------------------------------- render setup
def setup_scene(resx, resy, samples=24):
    s = bpy.context.scene
    s.render.engine = "BLENDER_EEVEE"
    try:
        s.eevee.taa_render_samples = samples
    except AttributeError:
        pass
    s.render.resolution_x, s.render.resolution_y = resx, resy
    s.render.resolution_percentage = 100
    s.render.film_transparent = True
    s.render.image_settings.file_format = "PNG"
    s.render.image_settings.color_mode = "RGBA"
    s.render.image_settings.color_depth = "8"
    s.view_settings.view_transform = "Standard"
    s.view_settings.look = "None"
    s.view_settings.exposure = 0.0
    s.view_settings.gamma = 1.0
    if not s.world:
        s.world = bpy.data.worlds.new("SpriteWorld")
    s.world.use_nodes = True
    bg = s.world.node_tree.nodes.get("Background")
    bg.inputs[0].default_value = (0.78, 0.80, 0.86, 1.0)   # soft sky fill so shadow sides never go black
    bg.inputs[1].default_value = 0.85

    sun_d = bpy.data.lights.get("SpriteSun") or bpy.data.lights.new("SpriteSun", "SUN")
    sun = bpy.data.objects.get("SpriteSun") or bpy.data.objects.new("SpriteSun", sun_d)
    if sun.name not in s.collection.objects:
        s.collection.objects.link(sun)
    sun_d.energy = 3.2
    sun_d.color = (1.0, 0.96, 0.88)                         # warm afternoon light, like the 2D art
    sun_d.angle = math.radians(8.0)
    # from the upper left of the screen, slightly in front of the subject
    sun.rotation_euler = (math.radians(42), math.radians(-18), math.radians(-20))

    cam_d = bpy.data.cameras.get("SpriteCam") or bpy.data.cameras.new("SpriteCam")
    cam = bpy.data.objects.get("SpriteCam") or bpy.data.objects.new("SpriteCam", cam_d)
    if cam.name not in s.collection.objects:
        s.collection.objects.link(cam)
    cam_d.type = "ORTHO"
    cam_d.clip_start = 0.1
    cam_d.clip_end = 400.0
    s.camera = cam
    return s, cam


def aim(cam, target, px_per_bu):
    s = bpy.context.scene
    cam.data.ortho_scale = max(s.render.resolution_x, s.render.resolution_y) / px_per_bu
    cam.location = Vector(target) + CAM_DIR * 80.0
    cam.rotation_euler = (-CAM_DIR).to_track_quat("-Z", "Y").to_euler()
    bpy.context.view_layer.update()


def project(cam, point):
    s = bpy.context.scene
    co = world_to_camera_view(s, cam, Vector(point))
    return co.x * s.render.resolution_x, (1.0 - co.y) * s.render.resolution_y


def shoot(cam, name, anchor_world=(0, 0, 0), footprint=(0, 0)):
    path = os.path.join(FRAMES_DIR, name + ".png")
    bpy.context.scene.render.filepath = path
    bpy.ops.render.render(write_still=True)
    ax, ay = project(cam, anchor_world)
    frames.append(dict(name=name, file=name + ".png", ax=ax, ay=ay, fw=footprint[0], fd=footprint[1], ss=SS))


def hide_all():
    for ob in bpy.context.scene.objects:
        if ob.type in ("MESH", "ARMATURE", "EMPTY", "CURVE"):
            ob.hide_render = True


def show(objs):
    for ob in objs:
        ob.hide_render = False


def descendants(ob):
    out = [ob]
    for c in ob.children:
        out += descendants(c)
    return out


def play(rig, clip, frame):
    ad = rig.animation_data
    for t in ad.nla_tracks:
        t.mute = t.name != clip
    bpy.context.scene.frame_set(int(frame))


def wanted(group):
    return not ONLY or group in ONLY


# ---------------------------------------------------------------- characters
# 생성형 주민 외형: 파츠 라이브러리에서 골라 색만 바꾼다 (기본 재질 → 바꿀 재질).
def L(scale, skin, parts):
    return dict(scale=scale, skin=skin, parts=parts)


def sk(skin):
    return {"Skin_Light": skin}


VILLAGERS = {
    "farmer_a": L(1.03, "Skin_Tan", [("hair_short", {}), ("face_basic", {}), ("acc_straw_hat", {}),
                ("top_overalls", {"Cloth_Cream": "Cloth_White"}), ("arms_short", {"Cloth_Yellow": "Cloth_White"}),
                ("legs_pants", {"Cloth_Khaki": "Cloth_Olive"}), ("shoes_boots", {})]),
    "farmer_b": L(0.98, "Skin_Warm", [("hair_bob", {"Hair_Black": "Hair_Brown"}), ("face_basic", {"Hair_Black": "Hair_Brown"}),
                ("acc_straw_hat", {"Ribbon_Red": "Cloth_Green"}), ("top_tee", {"Cloth_Yellow": "Cloth_Pink"}),
                ("arms_long", {"Cloth_Blue": "Cloth_Pink"}), ("legs_pants", {"Cloth_Khaki": "Cloth_Brown"}), ("shoes_boots", {})]),
    "farmer_c": L(1.0, "Skin_Tan", [("hair_bald", {}), ("face_smile", {}),
                ("top_vest_shirt", {"Cloth_Brown": "Cloth_Olive", "Cloth_White": "Cloth_Cream", "Ribbon_Red": "Cloth_Olive"}),
                ("arms_long", {"Cloth_Blue": "Cloth_Cream"}), ("legs_pants", {}), ("shoes_gomusin", {})]),
    "fisher_a": L(1.02, "Skin_Tan", [("hair_short", {"Hair_Black": "Hair_Brown"}), ("face_basic", {"Hair_Black": "Hair_Brown"}),
                ("acc_cap", {"Cloth_Red": "Cloth_Navy"}), ("top_jacket", {"Cloth_Blue": "Cloth_Yellow"}),
                ("arms_long", {"Cloth_Blue": "Cloth_Yellow"}), ("legs_pants", {"Cloth_Khaki": "Cloth_Navy"}), ("shoes_boots", {})]),
    "fisher_b": L(1.0, "Skin_Light", [("hair_messy", {"Hair_Brown": "Hair_Black"}), ("face_basic", {}),
                ("top_tee", {"Cloth_Yellow": "Cloth_Blue"}), ("arms_short", {"Cloth_Yellow": "Cloth_Blue"}),
                ("legs_shorts", {"Cloth_Navy": "Cloth_Khaki"}), ("shoes_boots", {})]),
    "fisher_c": L(0.97, "Skin_Warm", [("hair_long", {"Hair_Chestnut": "Hair_Black"}), ("face_basic", {}), ("acc_hairpin", {}),
                ("top_cardigan", {"Cloth_Pink": "Cloth_Blue"}), ("arms_long", {}),
                ("legs_pants", {"Cloth_Khaki": "Cloth_Denim"}), ("shoes_boots", {})]),
    "merchant_a": L(1.02, "Skin_Light", [("hair_short", {"Hair_Black": "Hair_Brown"}), ("face_basic", {"Hair_Black": "Hair_Brown"}),
                  ("acc_glasses", {}), ("top_vest_shirt", {"Cloth_Brown": "Cloth_Charcoal"}),
                  ("arms_long", {"Cloth_Blue": "Cloth_White"}), ("legs_pants", {"Cloth_Khaki": "Cloth_Charcoal"}),
                  ("shoes_sneaker", {"Cloth_White": "Leather", "Cloth_Red": "Leather"}), ("acc_crossbag", {})]),
    "merchant_b": L(0.98, "Skin_Light", [("hair_long", {}), ("face_basic", {"Hair_Black": "Hair_Chestnut"}),
                  ("top_apron", {"Cloth_Green": "Cloth_Red", "Cloth_White": "Cloth_Cream"}),
                  ("arms_long", {"Cloth_Blue": "Cloth_Cream"}), ("legs_skirt", {"Cloth_Navy": "Cloth_Brown"}),
                  ("shoes_gomusin", {"Cloth_White": "Cloth_Brown"})]),
    "merchant_c": L(1.0, "Skin_Warm", [("hair_messy", {"Hair_Brown": "Hair_Black"}), ("face_basic", {}),
                  ("top_jacket", {"Cloth_Blue": "Cloth_Khaki"}), ("arms_long", {"Cloth_Blue": "Cloth_Khaki"}),
                  ("legs_pants", {"Cloth_Khaki": "Cloth_Brown"}), ("shoes_boots", {}),
                  ("acc_backpack", {"Cloth_Red": "Cloth_Brown"})]),
    "wood_a": L(1.06, "Skin_Tan", [("hair_short", {"Hair_Black": "Hair_Brown"}), ("face_basic", {"Hair_Black": "Hair_Brown"}),
              ("top_jacket", {"Cloth_Blue": "Cloth_Red", "Cloth_White": "Cloth_Charcoal"}),
              ("arms_long", {"Cloth_Blue": "Cloth_Red"}), ("legs_pants", {"Cloth_Khaki": "Cloth_Denim"}), ("shoes_boots", {})]),
    "wood_b": L(1.02, "Skin_Light", [("hair_messy", {"Hair_Brown": "Hair_Chestnut"}), ("face_basic", {"Hair_Black": "Hair_Chestnut"}),
              ("acc_cap", {"Cloth_Red": "Cloth_Green"}), ("top_tee", {"Cloth_Yellow": "Cloth_Green"}),
              ("arms_short", {"Cloth_Yellow": "Cloth_Green"}), ("legs_pants", {"Cloth_Khaki": "Cloth_Brown"}), ("shoes_boots", {})]),
    "elder_a": L(0.94, "Skin_Warm", [("hair_perm", {"Hair_Lilac": "Hair_Grey"}), ("face_smile", {}),
               ("top_cardigan", {"Cloth_Pink": "Cloth_Lilac"}), ("arms_long", {"Cloth_Blue": "Cloth_Lilac"}),
               ("legs_pants", {"Cloth_Khaki": "Cloth_Navy"}), ("shoes_gomusin", {})]),
    "elder_b": L(0.97, "Skin_Tan", [("hair_bald", {}), ("face_smile", {}), ("acc_glasses", {}),
               ("top_jacket", {"Cloth_Blue": "Cloth_Brown", "Cloth_White": "Cloth_Cream"}),
               ("arms_long", {"Cloth_Blue": "Cloth_Brown"}), ("legs_pants", {"Cloth_Khaki": "Cloth_Charcoal"}),
               ("shoes_gomusin", {})]),
    "elder_c": L(0.94, "Skin_Light", [("hair_bob", {"Hair_Black": "Hair_Grey"}), ("face_smile", {}),
               ("top_apron", {"Cloth_Green": "Cloth_Pink"}), ("arms_long", {"Cloth_Blue": "Cloth_White"}),
               ("legs_skirt", {}), ("shoes_gomusin", {})]),
    "elder_d": L(0.98, "Skin_Warm", [("hair_short", {"Hair_Black": "Hair_Grey"}), ("face_basic", {"Hair_Black": "Hair_Grey"}),
               ("acc_straw_hat", {"Ribbon_Red": "Cloth_Navy"}),
               ("top_vest_shirt", {"Cloth_Brown": "Cloth_Khaki", "Ribbon_Red": "Cloth_Khaki"}),
               ("arms_long", {"Cloth_Blue": "Cloth_White"}), ("legs_pants", {}), ("shoes_gomusin", {})]),
    "kid_a": L(0.8, "Skin_Light", [("hair_messy", {"Hair_Brown": "Hair_Black"}), ("face_basic", {}),
             ("top_tee", {"Cloth_Yellow": "Cloth_Green"}), ("arms_short", {"Cloth_Yellow": "Cloth_Green"}),
             ("legs_shorts", {}), ("shoes_sneaker", {"Cloth_Red": "Cloth_Blue"})]),
    "kid_b": L(0.8, "Skin_Warm", [("hair_bob", {"Hair_Black": "Hair_Brown"}), ("face_basic", {"Hair_Black": "Hair_Brown"}),
             ("acc_hairpin", {"Cloth_Yellow": "Cloth_Red"}), ("top_tee", {"Cloth_Yellow": "Cloth_Pink"}),
             ("arms_short", {"Cloth_Yellow": "Cloth_Pink"}), ("legs_skirt", {"Cloth_Navy": "Cloth_Red"}),
             ("shoes_sneaker", {"Cloth_Red": "Cloth_Pink"})]),
    "kid_c": L(0.82, "Skin_Tan", [("hair_short", {}), ("face_basic", {}), ("acc_cap", {"Cloth_Red": "Cloth_Blue"}),
             ("top_tee", {"Cloth_Yellow": "Cloth_Red"}), ("arms_short", {"Cloth_Yellow": "Cloth_Red"}),
             ("legs_shorts", {"Cloth_Navy": "Cloth_Khaki"}), ("shoes_sneaker", {})]),
    "guard_a": L(1.05, "Skin_Light", [("hair_short", {}), ("face_basic", {}),
               ("top_jacket", {"Cloth_Blue": "Cloth_Navy"}), ("arms_long", {"Cloth_Blue": "Cloth_Navy"}),
               ("legs_pants", {"Cloth_Khaki": "Cloth_Charcoal"}), ("shoes_boots", {}), ("weapon_sword", {})]),
    "guard_b": L(1.05, "Skin_Tan", [("hair_messy", {}), ("face_basic", {"Hair_Black": "Hair_Brown"}),
               ("acc_cap", {"Cloth_Red": "Cloth_Navy"}), ("top_jacket", {"Cloth_Blue": "Cloth_Olive", "Cloth_White": "Cloth_Cream"}),
               ("arms_long", {"Cloth_Blue": "Cloth_Olive"}), ("legs_pants", {}), ("shoes_boots", {}), ("weapon_sword", {})]),
    "young_a": L(0.98, "Skin_Light", [("hair_long", {"Hair_Chestnut": "Hair_Brown"}), ("face_basic", {"Hair_Black": "Hair_Brown"}),
               ("top_cardigan", {"Cloth_Pink": "Cloth_Cream"}), ("arms_long", {"Cloth_Blue": "Cloth_Cream"}),
               ("legs_skirt", {"Cloth_Navy": "Cloth_Lilac"}), ("shoes_sneaker", {"Cloth_Red": "Cloth_White"})]),
    "young_b": L(1.02, "Skin_Warm", [("hair_messy", {"Hair_Brown": "Hair_Black"}), ("face_basic", {}),
               ("top_tee", {"Cloth_Yellow": "Cloth_White"}), ("arms_short", {"Cloth_Yellow": "Cloth_White"}),
               ("legs_pants", {"Cloth_Khaki": "Cloth_Denim"}), ("shoes_sneaker", {}), ("acc_crossbag", {})]),
    "young_c": L(0.97, "Skin_Tan", [("hair_bob", {}), ("face_basic", {}), ("acc_glasses", {}),
               ("top_tee", {}), ("arms_long", {"Cloth_Blue": "Cloth_Yellow"}),
               ("legs_pants", {"Cloth_Khaki": "Cloth_Charcoal"}), ("shoes_sneaker", {"Cloth_Red": "Cloth_Charcoal"})]),
    "young_d": L(1.03, "Skin_Light", [("hair_short", {"Hair_Black": "Hair_Chestnut"}), ("face_basic", {"Hair_Black": "Hair_Chestnut"}),
               ("top_jacket", {"Cloth_Blue": "Cloth_Green"}), ("arms_long", {"Cloth_Blue": "Cloth_Green"}),
               ("legs_pants", {"Cloth_Khaki": "Cloth_Beige"}), ("shoes_sneaker", {})]),
}
PRESET_IDS = ["player", "elder", "sohee", "deokbae", "sunja", "kid", "man", "woman",
              "daeho", "malsun", "geumbok", "hunjang"]          # 뒤의 넷: 다른 마을 특별 NPC
# 인자로 id 를 주면 그 인물만 렌더 (예: -- daeho portraits  → daeho 의 월드 스프라이트와 초상화)
PICK = [c for c in PRESET_IDS if c in ONLY]

IDLE_FRAMES = (1, 16, 31, 46)                       # Idle is 61 frames
WALK_FRAMES = (1, 5, 9, 13, 17, 21, 25, 29)         # Walk is a 32 frame cycle
ATTACK_FRAMES = (3, 7, 10, 13, 19)                  # wind-up, swing, follow-through, recover


def build_villager(lib_rig, parts, vid, spec):
    coll = bpy.data.collections.new(f"VIL_{vid}")
    bpy.context.scene.collection.children.link(coll)
    r = lib_rig.copy()
    r.name = f"VIL_{vid}"
    r.animation_data_clear()
    coll.objects.link(r)
    r.scale = (spec["scale"],) * 3
    for pname, remap in [("head_base", {})] + spec["parts"]:
        src = parts[pname]
        remap = dict(remap)
        remap.setdefault("Skin_Light", spec["skin"])
        me = src.data.copy()
        me.name = f"{vid}_{pname}"
        for i, m in enumerate(me.materials):
            if m and m.name in remap:
                me.materials[i] = mat(remap[m.name])
        ob = bpy.data.objects.new(f"{vid}_{pname}", me)
        for vg in src.vertex_groups:
            ob.vertex_groups.new(name=vg.name)
        coll.objects.link(ob)
        bind(ob, r)
    push_nla(r, [t.strips[0].action for t in lib_rig.animation_data.nla_tracks])
    return r


def render_character(cam, rig, cid, attack):
    hide_all()
    show(descendants(rig))
    rig.location = (0, 0, 0)
    aim(cam, (0, 0, 0.72), CHAR_PX)
    for view, yaw in VIEWS.items():
        rig.rotation_euler = (0, 0, math.radians(yaw))
        for k, f in enumerate(IDLE_FRAMES):
            play(rig, "Idle", f)
            shoot(cam, f"{cid}_{view}_idle_{k}")
        for k, f in enumerate(WALK_FRAMES):
            play(rig, "Walk", f)
            shoot(cam, f"{cid}_{view}_walk_{k}")
        if attack:
            for k, f in enumerate(ATTACK_FRAMES):
                play(rig, "Attack", f)
                shoot(cam, f"{cid}_attack_{view}_{k}")
    rig.rotation_euler = (0, 0, 0)


def render_npcs():
    bpy.ops.wm.open_mainfile(filepath=os.path.join(ROOT, "npc_modular.blend"))
    s, cam = setup_scene(300, 300)
    lib_rig = bpy.data.objects["NPC_Rig"]
    parts = {ob.name: ob for ob in lib_rig.children}
    if wanted("presets") or PICK:
        for cid in PICK or PRESET_IDS:
            render_character(cam, bpy.data.objects[f"NPC_{cid}"], cid, attack=cid == "player")
    if wanted("villagers"):
        for vid, spec in VILLAGERS.items():
            rig = build_villager(lib_rig, parts, vid, spec)
            render_character(cam, rig, vid, attack=vid.startswith("guard"))


# ---------------------------------------------------------------- dialogue portraits
# 대화창 초상화: 프리셋 NPC 의 정면 상반신. 이름은 <id>_<표정>, 기준점은 아래 가운데.
# 표정은 얼굴 파츠를 갈아 끼운다. normal 은 프리셋 원래 얼굴(이장님·순자 할머니는 원래 눈웃음).
PORTRAIT_IDS = ["elder", "sohee", "deokbae", "sunja", "kid", "woman", "man",
                "daeho", "malsun", "geumbok", "hunjang"]
PORTRAIT_FACES = {"happy": "face_happy", "worried": "face_worried"}
PORTRAIT_PX = 480.0 * SS          # pixels per world unit at scale 1 (old 2D portraits are ~300x380)
PORTRAIT_RES = (440 * SS, 400 * SS)
PORTRAIT_BOTTOM = 0.6             # crop line (world z at scale 1): mid torso
PORTRAIT_YAW = 14.0               # turned a little toward the dialogue text (screen right)
# 표정마다 머리 기울기 (아마추어 축 기준 도): happy 는 갸웃, worried 는 살짝 숙임
PORTRAIT_HEAD = {"normal": (0, 0, 0), "happy": (0, -6, 4), "worried": (7, 4, 0)}


def pose_head(rig, rot):
    from mathutils import Euler
    pb = rig.pose.bones["head"]
    rq = rig.data.bones["head"].matrix_local.to_quaternion()
    qa = Euler([math.radians(a) for a in rot], "XYZ").to_quaternion()
    pb.rotation_mode = "QUATERNION"
    pb.rotation_quaternion = rq.inverted() @ qa @ rq


def render_portraits():
    bpy.ops.wm.open_mainfile(filepath=os.path.join(ROOT, "npc_modular.blend"))
    s, cam = setup_scene(*PORTRAIT_RES, samples=32)
    lib = {ob.name: ob for ob in bpy.data.objects["NPC_Rig"].children}
    # 정면 카메라 (살짝 위에서), 빛은 기존 스프라이트처럼 왼쪽 위 앞에서
    cam_dir = Vector((0.0, -1.0, math.tan(math.radians(6)))).normalized()
    sun = bpy.data.objects["SpriteSun"]
    sun.rotation_euler = (math.radians(50), math.radians(-28), 0.0)
    for cid in [c for c in PORTRAIT_IDS if c in PICK] or PORTRAIT_IDS:
        rig = bpy.data.objects[f"NPC_{cid}"]
        objs = descendants(rig)
        face = next(o for o in objs if o.name.startswith(f"{cid}_face_"))
        brow_to = next((m.name for m in face.data.materials if m and m.name.startswith("Hair_")), "Hair_Black")
        skin = next(m.name for m in next(o for o in objs if o.name.endswith("_head_base")).data.materials
                    if m.name.startswith("Skin_"))
        variants = {"normal": face}
        for expr, part in PORTRAIT_FACES.items():
            me = lib[part].data.copy()
            for i, m in enumerate(me.materials):
                if m and m.name == "Hair_Black":
                    me.materials[i] = mat(brow_to)
                elif m and m.name == "Skin_Light":
                    me.materials[i] = mat(skin)
            ob = bpy.data.objects.new(f"{cid}_{part}", me)
            for vg in lib[part].vertex_groups:
                ob.vertex_groups.new(name=vg.name)
            face.users_collection[0].objects.link(ob)
            bind(ob, rig)
            variants[expr] = ob
        hide_all()
        show(o for o in objs if o.name != face.name and "weapon" not in o.name and "backpack" not in o.name)
        rig.location = (0, 0, 0)
        rig.rotation_euler = (0, 0, math.radians(PORTRAIT_YAW))
        for t in rig.animation_data.nla_tracks:
            t.mute = True
        for pb in rig.pose.bones:  # 애니메이션 없이 기본 포즈에서 머리만 기울인다
            pb.location = (0, 0, 0)
            pb.rotation_quaternion = (1, 0, 0, 0)
            pb.scale = (1, 1, 1)
        k = rig.scale[0]
        bottom = PORTRAIT_BOTTOM * k
        cam.data.ortho_scale = max(PORTRAIT_RES) / (PORTRAIT_PX / k)
        cy = bottom + cam.data.ortho_scale * PORTRAIT_RES[1] / max(PORTRAIT_RES) / 2
        cam.location = Vector((0, 0, cy)) + cam_dir * 80.0
        cam.rotation_euler = (-cam_dir).to_track_quat("-Z", "Y").to_euler()
        for expr, ob in variants.items():
            for o in variants.values():
                o.hide_render = o is not ob
            pose_head(rig, PORTRAIT_HEAD[expr])
            bpy.context.view_layer.update()
            name = f"{cid}_{expr}"
            bpy.context.scene.render.filepath = os.path.join(FRAMES_DIR, name + ".png")
            bpy.ops.render.render(write_still=True)
            frames.append(dict(name=name, file=name + ".png", ax=PORTRAIT_RES[0] / 2, ay=PORTRAIT_RES[1],
                               fw=0, fd=0, ss=SS, sheet="portraits"))
        pose_head(rig, (0, 0, 0))
        rig.rotation_euler = (0, 0, 0)


# ---------------------------------------------------------------- monsters
# idle / move / attack(예고, 공격) / hurt — 게임 몬스터 프레임 이름 규칙과 같다. 화면 왼쪽을 본다.
MONSTERS = {
    "slime": dict(idle=("Idle", 6), move=("Jump", 8), attack=("Attack", (8, 17)), hurt=("Jump", 6)),
    "king": dict(idle=("Idle", 6), move=("Jump", 8), attack=("Attack", (8, 17)), hurt=("Jump", 6)),
    "mushroom": dict(idle=("Idle", 6), move=("Walk", 8), attack=("Attack", (9, 15)), hurt=("Jump", 5)),
    "boar": dict(idle=("Idle", 6), move=("Run", 8), attack=("Attack", (14, 30)), hurt=("Jump", 6)),
}


def clip_len(rig, clip):
    for t in rig.animation_data.nla_tracks:
        if t.name == clip:
            a = t.strips[0].action
            return int(a.frame_range[1] - a.frame_range[0])
    return 30


def render_monsters():
    bpy.ops.wm.open_mainfile(filepath=os.path.join(ROOT, "monsters.blend"))
    s, cam = setup_scene(440, 400)
    for mid, spec in MONSTERS.items():
        rig = bpy.data.objects[f"{mid}_rig"]
        hide_all()
        show(descendants(rig))
        rig.location = (0, 0, 0)
        rig.rotation_euler = (0, 0, math.radians(VIEWS["side"]))
        aim(cam, (0, 0, 0.5 if mid != "king" else 0.8), CHAR_PX)
        clip, n = spec["idle"]
        length = clip_len(rig, clip)
        for k in range(n):
            play(rig, clip, 1 + k * length / n)
            shoot(cam, f"{mid}_idle_{k}")
        clip, n = spec["move"]
        length = clip_len(rig, clip)
        for k in range(n):
            play(rig, clip, 1 + k * length / n)
            shoot(cam, f"{mid}_move_{k}")
        clip, fs = spec["attack"]
        for k, f in enumerate(fs):
            play(rig, clip, f)
            shoot(cam, f"{mid}_attack_{k}")
        clip, f = spec["hurt"]
        play(rig, clip, f)
        shoot(cam, f"{mid}_hurt_0")


# ---------------------------------------------------------------- houses
# (스프라이트 이름, 원본 집, 발자국 폭, 깊이, 벽, 지붕, 덧문) — None 이면 원본 색 유지
HOUSE_SIZES = {"blue": (4, 3), "orange": (4, 3), "red": (4, 3), "green": (3, 3), "shop": (5, 4),
               "village_hall": (6, 4), "barn": (5, 4)}
HOUSES = [
    ("house_blue", "blue", None, None, None),
    ("house_orange", "orange", None, None, None),
    ("house_red", "red", None, None, None),
    ("house_green", "green", None, None, None),
    ("shop", "shop", None, None, None),
    ("village_hall", "village_hall", None, None, None),
    ("barn", "barn", None, None, None),
    # 마을별 변형: 솔바람(통나무·짙은 지붕), 물안개(흰 벽·파란 지붕), 장터(상점가), 돌담(돌벽·기와색)
    ("house_log", "orange", "Wood", "Roof_Charcoal", "Shutter_Green"),
    ("house_log2", "green", "Wood_Light", "Roof_Green", "Shutter_Red"),
    ("house_fisher", "blue", "Siding_White", "Roof_Blue", "Shutter_Blue"),
    ("house_fisher2", "red", "Siding_White", "Roof_Charcoal", "Shutter_Blue"),
    ("house_market", "red", "Siding_Beige", "Roof_Orange", "Shutter_Green"),
    ("shop_market", "shop", "Siding_Cream", "Roof_Red", None),
    ("house_stone", "blue", "Stone", "Roof_Charcoal", "Shutter_Red"),
    ("house_stone2", "green", "Stone_Dark", "Roof_Red", "Shutter_Green"),
    ("hall_stone", "village_hall", "Stone", "Roof_Charcoal", None),
]


def recolor(objs, walls, roof, shutter):
    for ob in objs:
        if ob.type != "MESH":
            continue
        for slot in ob.material_slots:
            m = slot.material
            if not m:
                continue
            new = None
            if walls and m.name.startswith("Siding_"):
                new = walls
            elif roof and m.name.startswith("Roof_"):
                new = roof
            elif shutter and m.name.startswith("Shutter_"):
                new = shutter
            if new:
                slot.link = "OBJECT"
                slot.material = mat(new)


def render_houses():
    bpy.ops.wm.open_mainfile(filepath=os.path.join(ROOT, "house_kit.blend"))
    s, cam = setup_scene(960, 960, samples=32)
    for sprite, base, walls, roof, shutter in HOUSES:
        root = bpy.data.objects[f"house_{base}"]
        w, d = HOUSE_SIZES[base]
        objs = descendants(root)
        hide_all()
        show(objs)
        old = root.location.copy()
        root.location = (0, 0, 0)
        recolor(objs, walls, roof, shutter)
        aim(cam, (0, 0, 1.4), HOUSE_PX)
        shoot(cam, sprite, (0, 0, 0), (w, d))
        # undo per-object overrides so the next variant starts from the original colours
        for ob in objs:
            if ob.type == "MESH":
                for slot in ob.material_slots:
                    slot.link = "DATA"
        root.location = old


def main():
    os.makedirs(FRAMES_DIR, exist_ok=True)
    if wanted("presets") or wanted("villagers") or PICK:
        render_npcs()
    if wanted("portraits"):
        render_portraits()
    if wanted("monsters"):
        render_monsters()
    if wanted("houses"):
        render_houses()
    index = os.path.join(FRAMES_DIR, "frames.json")
    old = []
    if ONLY and os.path.exists(index):
        with open(index, encoding="utf-8") as f:
            old = [fr for fr in json.load(f) if fr["name"] not in {n["name"] for n in frames}]
    with open(index, "w", encoding="utf-8") as f:
        json.dump(old + frames, f, ensure_ascii=False, indent=0)
    print("RENDERED", len(frames), "frames")


main()
