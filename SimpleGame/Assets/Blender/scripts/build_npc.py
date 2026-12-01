# 모듈식 NPC: 공용 휴머노이드 리그 + 파트별 신체 라이브러리 + 프리셋 NPC
# 실행: blender --background --factory-startup --python build_npc.py
import os
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import bpy  # noqa: E402

from common import (ROOT, Animator, MeshBuilder, bind, collection, descendants,  # noqa: E402
                    ellipsoid_front_y, export_glb, make_armature, push_nla, remove_preview_rig,
                    render_preview, reset_scene)

# ---------------------------------------------------------------- 리그 (치비 2.7등신, 키 약 1.28)
BONES = [
    ("root", (0, 0, 0), (0, 0, 0.12), None),
    ("hips", (0, 0, 0.46), (0, 0, 0.56), "root"),
    ("spine", (0, 0, 0.56), (0, 0, 0.68), "hips"),
    ("chest", (0, 0, 0.68), (0, 0, 0.79), "spine"),
    ("neck", (0, 0, 0.79), (0, 0, 0.84), "chest"),
    ("head", (0, 0, 0.84), (0, 0, 1.28), "neck"),
]
for side, sx in (("L", 1), ("R", -1)):
    BONES += [
        (f"upper_arm.{side}", (0.15 * sx, 0, 0.76), (0.185 * sx, 0, 0.63), "chest"),
        (f"forearm.{side}", (0.185 * sx, 0, 0.63), (0.20 * sx, 0, 0.51), f"upper_arm.{side}"),
        (f"hand.{side}", (0.20 * sx, 0, 0.51), (0.205 * sx, 0, 0.43), f"forearm.{side}"),
        (f"thigh.{side}", (0.075 * sx, 0, 0.45), (0.075 * sx, 0, 0.26), "hips"),
        (f"shin.{side}", (0.075 * sx, 0, 0.26), (0.075 * sx, 0, 0.07), f"thigh.{side}"),
        (f"foot.{side}", (0.075 * sx, 0, 0.07), (0.075 * sx, -0.09, 0.03), f"shin.{side}"),
    ]

HEAD_C = (0, 0, 1.03)
HEAD_R = (0.25, 0.23, 0.235)
SIDES = (("L", 1), ("R", -1))


def torso_w(co):
    if co.z < 0.56:
        return {"hips": 1.0}
    if co.z < 0.68:
        return {"spine": 1.0}
    return {"chest": 1.0}


def face_y(x, z, lift=0.0):
    return ellipsoid_front_y(HEAD_C, HEAD_R, x, z) - lift


# ---------------------------------------------------------------- 파트: 머리/얼굴
def p_head_base(b):
    b.sphere("Skin_Light", HEAD_C, HEAD_R, seg=12, rings=8, bone="head")
    for _, sx in SIDES:
        b.sphere("Skin_Light", (0.245 * sx, 0.0, 1.0), (0.035, 0.025, 0.045), seg=6, rings=4, bone="head")
    b.cyl("Skin_Light", (0, 0, 0.82), 0.05, depth=0.1, seg=8, bone="neck")
    b.sphere("Skin_Light", (0, face_y(0, 0.965, -0.008), 0.965), (0.016, 0.012, 0.012), seg=6, rings=4, bone="head")


def _eye(b, sx):
    x, z = 0.085 * sx, 1.0
    y = face_y(x, z, -0.006)
    b.sphere("Eye_Dark", (x, y, z), (0.03, 0.014, 0.043), seg=8, rings=6, bone="head")
    b.sphere("Eye_White", (x + 0.009, y - 0.008, z + 0.014), (0.009, 0.006, 0.011), seg=6, rings=4, bone="head")
    b.cube("Hair_Black", (x, face_y(x, 1.075, -0.004), 1.075), (0.05, 0.012, 0.011), rot=(0, -8 * sx, 0),
           bone="head")


def _blush_mouth(b, smile=False):
    for _, sx in SIDES:
        x = 0.14 * sx
        b.sphere("Blush", (x, face_y(x, 0.94, -0.006), 0.94), (0.032, 0.008, 0.016), seg=8, rings=4, bone="head")
    y = face_y(0, 0.915, -0.005)
    if smile:
        for sx in (1, -1):
            b.cube("Mouth", (0.012 * sx, y, 0.915), (0.026, 0.01, 0.008), rot=(0, 25 * sx, 0), bone="head")
    else:
        b.sphere("Mouth", (0, y, 0.915), (0.02, 0.008, 0.009), seg=6, rings=4, bone="head")


def p_face_basic(b):
    for _, sx in SIDES:
        _eye(b, sx)
    _blush_mouth(b)


def p_face_smile(b):
    """눈웃음(^^) — 할머니, 이장님 같은 푸근한 인상."""
    for _, sx in SIDES:
        x, z = 0.085 * sx, 0.995
        y = face_y(x, z, -0.006)
        for dx in (-1, 1):
            b.cube("Eye_Dark", (x + 0.014 * dx, y, z), (0.032, 0.012, 0.01), rot=(0, 28 * dx, 0), bone="head")
        b.cube("Hair_Grey", (x, face_y(x, 1.07, -0.004), 1.07), (0.05, 0.012, 0.011), rot=(0, -8 * sx, 0),
               bone="head")
    _blush_mouth(b, smile=True)


# 대화 초상화용 표정. 눈썹은 Hair_Black 이고 초상화 렌더에서 각 인물 눈썹색으로 바꾼다.
def p_face_happy(b):
    """활짝 웃음 — 눈웃음(^^) + 벌린 입 + 진한 볼터치."""
    for _, sx in SIDES:
        x, z = 0.085 * sx, 0.998
        y = face_y(x, z, -0.006)
        for dx in (-1, 1):
            b.cube("Eye_Dark", (x + 0.015 * dx, y, z), (0.034, 0.013, 0.011), rot=(0, 30 * dx, 0), bone="head")
        b.cube("Hair_Black", (x, face_y(x, 1.088, -0.004), 1.088), (0.05, 0.012, 0.011), rot=(0, -12 * sx, 0),
               bone="head")
        xb = 0.14 * sx
        b.sphere("Blush", (xb, face_y(xb, 0.94, -0.007), 0.94), (0.038, 0.009, 0.02), seg=8, rings=4, bone="head")
    y = face_y(0, 0.93, -0.004)
    b.sphere("Mouth", (0, y, 0.93), (0.042, 0.012, 0.032), seg=10, rings=6, bone="head", keep=lambda co: co.z < 0.931)
    b.sphere("Blush", (0, y - 0.004, 0.905), (0.022, 0.008, 0.01), seg=6, rings=4, bone="head")


def p_face_worried(b):
    """걱정 — 안쪽이 올라간 처진 눈썹, 물결 입, 식은땀."""
    for _, sx in SIDES:
        x, z = 0.085 * sx, 0.995
        y = face_y(x, z, -0.006)
        b.sphere("Eye_Dark", (x, y, z), (0.028, 0.014, 0.036), seg=8, rings=6, bone="head")
        b.sphere("Eye_White", (x + 0.008, y - 0.008, z + 0.011), (0.008, 0.006, 0.009), seg=6, rings=4, bone="head")
        b.cube("Hair_Black", (x, face_y(x, 1.07, -0.004), 1.07), (0.052, 0.012, 0.011), rot=(0, 24 * sx, 0),
               bone="head")
        xb = 0.14 * sx
        b.sphere("Blush", (xb, face_y(xb, 0.945, -0.006), 0.945), (0.026, 0.008, 0.012), seg=8, rings=4, bone="head")
    for i, xm in enumerate((-0.03, -0.01, 0.01, 0.03)):
        b.cube("Mouth", (xm, face_y(xm, 0.915, -0.005), 0.915), (0.024, 0.01, 0.008), rot=(0, 35 if i % 2 else -35, 0),
               bone="head")
    x, z = 0.205, 1.08
    b.sphere("Glass_Blue", (x, face_y(x, z, -0.012), z), (0.016, 0.012, 0.026), seg=6, rings=5, bone="head")
    b.cyl("Glass_Blue", (x, face_y(x, z, -0.012), z + 0.03), 0.014, 0.0, depth=0.03, seg=6, bone="head")


# ---------------------------------------------------------------- 파트: 머리카락
def _hair_cap(b, m, front_line=1.08, nape=0.86):
    c = (HEAD_C[0], HEAD_C[1] + 0.012, HEAD_C[2] + 0.02)
    r = (HEAD_R[0] * 1.08, HEAD_R[1] * 1.1, HEAD_R[2] * 1.07)
    b.sphere(m, c, r, seg=12, rings=8, bone="head",
             keep=lambda co: (co.z > front_line or co.y > -0.05) and co.z > nape)


def p_hair_short(b):
    m = "Hair_Black"
    _hair_cap(b, m, front_line=1.1, nape=0.9)
    for i, x in enumerate((-0.15, -0.075, 0.0, 0.075, 0.15)):
        z = 1.13 - abs(x) * 0.25
        b.sphere(m, (x, face_y(x, z, 0.012), z + 0.015), (0.06, 0.035, 0.04), rot=(20, 0, x * 60), seg=6,
                 rings=4, bone="head")
    for _, sx in SIDES:
        b.cube(m, (0.24 * sx, 0.03, 0.98), (0.03, 0.06, 0.08), bone="head")


def p_hair_messy(b):
    m = "Hair_Brown"
    _hair_cap(b, m, front_line=1.09, nape=0.86)
    for x in (-0.17, -0.09, 0.0, 0.09, 0.17):
        z = 1.16 - abs(x) * 0.3
        b.cyl(m, (x, face_y(x, z, 0.025), z - 0.01), 0.045, 0.0, depth=0.09, rot=(200, 0, x * 80), seg=5,
              bone="head")
    for ang in (-50, -20, 10, 40):
        b.cyl(m, (ang / 400, 0.12, 1.2), 0.05, 0.0, depth=0.14, rot=(-55, ang * 0.6, 0), seg=5, bone="head")
    for _, sx in SIDES:
        b.cube(m, (0.245 * sx, 0.03, 0.98), (0.03, 0.07, 0.1), bone="head")


def p_hair_long(b):
    m = "Hair_Chestnut"
    _hair_cap(b, m, front_line=1.1, nape=0.86)
    for x in (-0.12, -0.04, 0.04, 0.12):
        z = 1.145 - abs(x) * 0.25
        b.sphere(m, (x, face_y(x, z, 0.01), z), (0.065, 0.03, 0.05), rot=(15, 0, 0), seg=6, rings=4, bone="head")
    b.cube(m, (0, 0.13, 0.8), (0.42, 0.1, 0.42), rot=(-6, 0, 0), bone="head")
    b.cyl(m, (0, 0.14, 0.59), 0.21, 0.19, depth=0.03, scale=(1, 0.45, 1), seg=8, bone="head")
    for _, sx in SIDES:
        b.cube(m, (0.235 * sx, -0.02, 0.84), (0.06, 0.12, 0.42), rot=(0, -4 * sx, 0), bone="head")


def p_hair_bob(b):
    m = "Hair_Black"
    # 단발: 머리보다 큰 둥근 덩어리를 얼굴 앞만 파내고 아래를 턱선에서 자른다
    c = (0, 0.02, 1.0)
    b.sphere(m, c, (0.29, 0.27, 0.29), seg=14, rings=9, bone="head",
             keep=lambda co: co.z > 0.86 and (co.y > -0.06 or co.z > 1.11))
    for x in (-0.13, -0.065, 0.0, 0.065, 0.13):
        z = 1.13 - abs(x) * 0.15
        b.sphere(m, (x, face_y(x, z, 0.02), z), (0.045, 0.03, 0.05), seg=6, rings=4, bone="head")


def p_hair_perm(b):
    """뽀글이 파마 — 작은 컬 덩어리를 머리 위·뒤로 둘러 붙인다."""
    m = "Hair_Lilac"
    _hair_cap(b, m, front_line=1.12, nape=0.88)
    import math
    for ring, (z, rr, n) in enumerate(((1.24, 0.08, 4), (1.18, 0.19, 9), (1.08, 0.255, 12), (0.97, 0.26, 10))):
        for i in range(n):
            a = 2 * math.pi * (i + 0.5 * ring) / n
            x, y = rr * math.sin(a), rr * math.cos(a) * 0.95
            if z < 1.15 and y < -0.12:
                continue  # 얼굴 앞은 비운다
            b.sphere(m, (x, y + 0.01, z), 0.065, seg=6, rings=4, bone="head")


def p_hair_bald(b):
    """이장님: 정수리는 맨머리, 옆·뒤로만 흰머리."""
    m = "Hair_Grey"
    import math
    for i in range(11):
        a = math.radians(-115 + i * 23)
        x, y = 0.245 * math.sin(a), 0.225 * math.cos(a)
        b.sphere(m, (x, y + 0.01, 1.0), (0.06, 0.06, 0.08), seg=6, rings=4, bone="head")


# ---------------------------------------------------------------- 파트: 상의 (몸통)
def _torso(b, m, r_bot=0.155, r_top=0.13):
    b.cyl(m, (0, 0, 0.62), r_bot, r_top, depth=0.36, scale=(1, 0.74, 1), seg=10, bone=torso_w)
    for _, sx in SIDES:
        b.sphere(m, (0.145 * sx, 0, 0.765), (0.055, 0.05, 0.045), seg=8, rings=5, bone="chest")


def p_top_tee(b):
    _torso(b, "Cloth_Yellow")
    b.cyl("Cloth_Yellow", (0, 0, 0.8), 0.07, 0.065, depth=0.025, seg=8, bone="chest")


def p_top_cardigan(b):
    m = "Cloth_Pink"
    _torso(b, m, 0.165)
    b.cube("Cloth_White", (0, -0.113, 0.66), (0.05, 0.02, 0.26), bone=torso_w)
    for z in (0.74, 0.66, 0.58):
        b.sphere("Cloth_White", (0.035, -0.125, z), 0.012, seg=6, rings=4, bone=torso_w)
    import math
    for i in range(10):  # 꽃무늬 점
        a = math.radians(i * 36 + 18)
        z = 0.5 + (i % 3) * 0.1
        b.sphere("Cloth_White", (0.16 * math.sin(a), -0.115 * math.cos(a), z), 0.014, seg=6, rings=4,
                 bone=torso_w)


def p_top_jacket(b):
    _torso(b, "Cloth_Blue", 0.165)
    b.cube("Cloth_White", (0, -0.112, 0.67), (0.07, 0.02, 0.24), bone=torso_w)
    for _, sx in SIDES:
        b.cube("Cloth_Blue", (0.05 * sx, -0.117, 0.75), (0.05, 0.02, 0.09), rot=(0, 25 * sx, 0), bone="chest")
        b.sphere("Metal", (0.075 * sx, -0.118, 0.6), 0.012, seg=6, rings=4, bone="spine")


def p_top_vest_shirt(b):
    _torso(b, "Cloth_White")
    b.cyl("Cloth_Brown", (0, 0.01, 0.63), 0.162, 0.137, depth=0.3, scale=(1, 0.74, 1), seg=10, bone=torso_w)
    b.cube("Cloth_White", (0, -0.12, 0.7), (0.07, 0.02, 0.2), bone=torso_w)
    b.cube("Ribbon_Red", (0, -0.13, 0.7), (0.03, 0.012, 0.17), bone=torso_w)
    for z in (0.62, 0.55):
        b.sphere("Gold", (0.045, -0.125, z), 0.01, seg=6, rings=4, bone=torso_w)


def p_top_apron(b):
    _torso(b, "Cloth_White")
    w = lambda co: {"hips": 1.0} if co.z < 0.62 else {"chest": 1.0}  # noqa: E731
    b.cube("Cloth_Green", (0, -0.118, 0.56), (0.22, 0.02, 0.42), bone=w)
    b.cube("Cloth_Green", (0, 0.0, 0.5), (0.3, 0.24, 0.04), bone="hips")
    b.cube("Cloth_White", (0, -0.13, 0.52), (0.11, 0.012, 0.08), bone="hips")
    for _, sx in SIDES:
        b.cube("Cloth_Green", (0.08 * sx, 0.0, 0.79), (0.02, 0.21, 0.02), bone="chest")


def p_top_plaid_jacket(b):
    """빨강-검정 체크 작업 재킷."""
    import math
    _torso(b, "Cloth_Red", 0.165)
    b.cube("Cloth_Charcoal", (0, -0.112, 0.67), (0.07, 0.02, 0.24), bone=torso_w)
    r_at = lambda z: 0.165 + (0.13 - 0.165) * (z - 0.44) / 0.36  # noqa: E731
    for z in (0.5, 0.6, 0.7):
        b.cyl("Cloth_Charcoal", (0, 0, z), r_at(z) + 0.004, depth=0.028, scale=(1, 0.74, 1), seg=10, bone=torso_w)
    for i in range(8):
        a = math.radians(i * 45 + 22.5)
        r = r_at(0.62) + 0.004
        b.cube("Cloth_Charcoal", (r * math.sin(a), -r * math.cos(a) * 0.74, 0.62), (0.022, 0.006, 0.34),
               rot=(0, 0, math.degrees(a)), bone=torso_w)
    for _, sx in SIDES:
        b.cube("Cloth_Charcoal", (0.05 * sx, -0.117, 0.75), (0.05, 0.02, 0.09), rot=(0, 25 * sx, 0), bone="chest")


def p_top_vest_belly(b):
    """조끼 + 넥타이에 배가 나온 체형 (상단 주인)."""
    p_top_vest_shirt(b)
    b.sphere("Cloth_Brown", (0, -0.045, 0.56), (0.15, 0.115, 0.13), seg=10, rings=7, bone="spine")
    for z in (0.6, 0.53):
        b.sphere("Gold", (0.03, -0.163 + (0.6 - z) * 0.1, z), 0.011, seg=6, rings=4, bone="spine")


def p_top_durumagi(b):
    """두루마기 — 무릎 아래까지 내려오는 긴 겉옷, 흰 동정과 고름."""
    m = "Cloth_Jade"
    _torso(b, m, 0.165)
    b.cyl(m, (0, 0, 0.29), 0.235, 0.165, depth=0.36, scale=(1, 0.86, 1), seg=12, bone="hips")
    b.cyl("Cloth_White", (0, 0, 0.8), 0.088, 0.08, depth=0.03, seg=10, bone="chest")
    b.cube("Cloth_White", (0.015, -0.113, 0.71), (0.03, 0.02, 0.18), rot=(0, 32, 0), bone=torso_w)
    for sx in (1, -1):
        b.cube("Cloth_Navy", (0.055 + 0.015 * sx, -0.12, 0.6), (0.02, 0.012, 0.2), rot=(0, 8 * sx, 0), bone=torso_w)


def p_top_overalls(b):
    _torso(b, "Cloth_Cream")
    b.cyl("Cloth_Denim", (0, 0, 0.51), 0.162, 0.158, depth=0.14, scale=(1, 0.75, 1), seg=10, bone="hips")
    b.cube("Cloth_Denim", (0, -0.112, 0.64), (0.17, 0.02, 0.18), bone="spine")
    b.cube("Cloth_Denim", (0, -0.124, 0.64), (0.07, 0.01, 0.06), bone="spine")
    for _, sx in SIDES:
        b.cube("Cloth_Denim", (0.06 * sx, 0.0, 0.79), (0.03, 0.22, 0.02), bone="chest")
        b.sphere("Gold", (0.06 * sx, -0.125, 0.72), 0.012, seg=6, rings=4, bone="chest")


# ---------------------------------------------------------------- 파트: 팔
def _arm_points(sx):
    return (0.15 * sx, 0, 0.76), (0.185 * sx, 0, 0.63), (0.20 * sx, 0, 0.51), (0.205 * sx, 0, 0.47)


def _hand(b, sx, skin="Skin_Light"):
    b.sphere(skin, (0.205 * sx, 0, 0.465), (0.042, 0.038, 0.048), seg=8, rings=5, bone=f"hand.{'L' if sx > 0 else 'R'}")
    b.sphere(skin, (0.19 * sx, -0.03, 0.48), (0.016, 0.016, 0.022), seg=6, rings=4,
             bone=f"hand.{'L' if sx > 0 else 'R'}")


def p_arms_long(b):
    m = "Cloth_Blue"
    for s, sx in SIDES:
        sh, el, wr, _ = _arm_points(sx)
        b.limb(m, sh, el, 0.048, 0.044, bone=f"upper_arm.{s}")
        b.sphere(m, el, 0.044, seg=8, rings=5, bone=f"forearm.{s}")
        b.limb(m, el, wr, 0.044, 0.042, bone=f"forearm.{s}")
        b.cyl(m, (wr[0], 0, wr[2] + 0.005), 0.047, depth=0.025, seg=8, bone=f"forearm.{s}")
        _hand(b, sx)


def p_arms_short(b):
    m = "Cloth_Yellow"
    for s, sx in SIDES:
        sh, el, wr, _ = _arm_points(sx)
        b.limb(m, sh, (0.172 * sx, 0, 0.67), 0.056, 0.053, bone=f"upper_arm.{s}")
        b.limb("Skin_Light", (0.17 * sx, 0, 0.68), el, 0.036, 0.034, bone=f"upper_arm.{s}")
        b.sphere("Skin_Light", el, 0.034, seg=8, rings=5, bone=f"forearm.{s}")
        b.limb("Skin_Light", el, wr, 0.034, 0.032, bone=f"forearm.{s}")
        _hand(b, sx)


# ---------------------------------------------------------------- 파트: 하의
def _pelvis(b, m):
    b.cyl(m, (0, 0, 0.47), 0.158, 0.155, depth=0.1, scale=(1, 0.74, 1), seg=10, bone="hips")


def _legs(b, m_thigh, m_shin, knee_cover=None):
    for s, sx in SIDES:
        x = 0.075 * sx
        b.limb(m_thigh, (x, 0, 0.45), (x, 0, 0.26), 0.064, 0.056, bone=f"thigh.{s}")
        b.sphere(knee_cover or m_shin, (x, 0, 0.26), 0.053, seg=8, rings=5, bone=f"shin.{s}")
        b.limb(m_shin, (x, 0, 0.26), (x, 0, 0.07), 0.052, 0.045, bone=f"shin.{s}")


def p_legs_pants(b):
    _pelvis(b, "Cloth_Khaki")
    _legs(b, "Cloth_Khaki", "Cloth_Khaki")


def p_legs_shorts(b):
    m = "Cloth_Navy"
    _pelvis(b, m)
    for s, sx in SIDES:
        x = 0.075 * sx
        b.limb(m, (x, 0, 0.45), (x, 0, 0.33), 0.07, 0.068, bone=f"thigh.{s}")
        b.limb("Skin_Light", (x, 0, 0.34), (x, 0, 0.26), 0.048, 0.045, bone=f"thigh.{s}")
        b.sphere("Skin_Light", (x, 0, 0.26), 0.045, seg=8, rings=5, bone=f"shin.{s}")
        b.limb("Skin_Light", (x, 0, 0.26), (x, 0, 0.07), 0.044, 0.04, bone=f"shin.{s}")


def p_legs_skirt(b):
    m = "Cloth_Navy"
    _pelvis(b, m)
    b.cyl(m, (0, 0, 0.36), 0.215, 0.155, depth=0.22, scale=(1, 0.82, 1), seg=12, bone="hips")
    for s, sx in SIDES:
        x = 0.075 * sx
        b.limb("Skin_Light", (x, 0, 0.42), (x, 0, 0.26), 0.05, 0.046, bone=f"thigh.{s}")
        b.sphere("Skin_Light", (x, 0, 0.26), 0.045, seg=8, rings=5, bone=f"shin.{s}")
        b.limb("Skin_Light", (x, 0, 0.26), (x, 0, 0.07), 0.044, 0.04, bone=f"shin.{s}")


# ---------------------------------------------------------------- 파트: 신발
def _shoe(b, s, sx, m, sole, height=0.075, toe=0.11):
    x = 0.075 * sx
    b.sphere(m, (x, -0.03, 0.035), (0.055, toe, height), seg=10, rings=6, bone=f"foot.{s}",
             keep=lambda co: co.z > 0.012)
    b.cube(sole, (x, -0.03, 0.01), (0.09, toe * 1.8, 0.02), bone=f"foot.{s}")


def p_shoes_sneaker(b):
    for s, sx in SIDES:
        _shoe(b, s, sx, "Cloth_White", "Rubber")
        b.cube("Cloth_Red", (0.075 * sx, -0.07, 0.07), (0.06, 0.04, 0.012), rot=(-30, 0, 0), bone=f"foot.{s}")


def p_shoes_boots(b):
    for s, sx in SIDES:
        _shoe(b, s, sx, "Rubber", "Rubber")
        b.cyl("Rubber", (0.075 * sx, 0, 0.13), 0.054, 0.058, depth=0.17, seg=8, bone=f"shin.{s}")


def p_shoes_gomusin(b):
    """고무신 — 앞코가 살짝 들린 납작한 신."""
    for s, sx in SIDES:
        x = 0.075 * sx
        b.sphere("Cloth_White", (x, -0.03, 0.03), (0.052, 0.115, 0.05), seg=10, rings=6, bone=f"foot.{s}",
                 keep=lambda co: co.z > 0.01)
        b.cyl("Cloth_White", (x, -0.14, 0.04), 0.022, 0.012, depth=0.04, rot=(-60, 0, 0), seg=6,
              bone=f"foot.{s}")
        b.cube("Rubber", (x, -0.03, 0.006), (0.085, 0.2, 0.012), bone=f"foot.{s}")


# ---------------------------------------------------------------- 파트: 소품/장신구
def p_acc_straw_hat(b):
    b.cyl("Straw", (0, 0.01, 1.2), 0.37, 0.35, depth=0.025, rot=(-6, 0, 0), seg=14, bone="head")
    b.cyl("Straw", (0, 0.015, 1.27), 0.19, 0.17, depth=0.13, rot=(-6, 0, 0), seg=12, bone="head")
    b.cyl("Ribbon_Red", (0, 0.012, 1.235), 0.195, depth=0.04, rot=(-6, 0, 0), seg=12, bone="head")


def p_acc_cap(b):
    m = "Cloth_Red"
    b.sphere(m, (0, 0.01, 1.1), (0.26, 0.25, 0.2), seg=12, rings=8, bone="head", keep=lambda co: co.z > 1.1)
    b.cyl(m, (0, 0.01, 1.105), 0.262, depth=0.03, scale=(1, 0.96, 1), seg=12, bone="head")
    b.cube(m, (0, -0.28, 1.11), (0.26, 0.16, 0.02), rot=(-8, 0, 0), bone="head")
    b.sphere("Cloth_White", (0, 0.01, 1.3), 0.025, seg=6, rings=4, bone="head")


def p_acc_glasses(b):
    for _, sx in SIDES:
        x, z = 0.088 * sx, 1.0
        y = face_y(x, z, 0.025)
        b.cyl("Metal_Dark", (x, y + 0.004, z), 0.052, depth=0.012, rot=(90, 0, 0), seg=10, bone="head")
        b.cyl("Glass_Blue", (x, y - 0.003, z), 0.044, depth=0.006, rot=(90, 0, 0), seg=10, bone="head")
        b.cube("Metal_Dark", (0.2 * sx, -0.08, 1.005), (0.012, 0.17, 0.012), bone="head")
    b.cube("Metal_Dark", (0, face_y(0, 1.01, 0.03), 1.01), (0.05, 0.01, 0.012), bone="head")


def p_acc_backpack(b):
    b.cube("Cloth_Red", (0, 0.17, 0.64), (0.24, 0.12, 0.26), bone="chest")
    b.cube("Cloth_Red", (0, 0.24, 0.6), (0.18, 0.04, 0.12), bone="chest")
    b.cube("Leather", (0, 0.262, 0.62), (0.05, 0.01, 0.06), bone="chest")
    for _, sx in SIDES:
        b.cube("Leather", (0.08 * sx, -0.005, 0.71), (0.03, 0.235, 0.025), rot=(0, 0, 0), bone="chest")


def p_acc_crossbag(b):
    b.cube("Leather", (0, -0.11, 0.66), (0.03, 0.02, 0.36), rot=(0, 42, 0), bone=torso_w)
    b.cube("Leather", (0, 0.11, 0.66), (0.03, 0.02, 0.36), rot=(0, -42, 0), bone=torso_w)
    b.cube("Cloth_Khaki", (-0.17, -0.02, 0.5), (0.06, 0.16, 0.12), bone="hips")


def p_acc_hairpin(b):
    x, z = 0.13, 1.14
    b.cube("Cloth_Yellow", (x, face_y(x, z, 0.03), z), (0.07, 0.015, 0.025), rot=(0, -25, 0), bone="head")


def p_acc_beard(b):
    """턱선을 따라 난 짧은 수염 + 콧수염 (벌목 반장)."""
    m = "Hair_Black"
    for i in range(9):
        x = -0.17 + i * 0.0425
        z = 0.885 - (0.17 - abs(x)) * 0.22 + abs(x) * 0.12
        b.sphere(m, (x, face_y(x, z, 0.006), z), (0.042, 0.03, 0.036), seg=6, rings=4, bone="head")
    for _, sx in SIDES:
        b.sphere(m, (0.215 * sx, face_y(0.215 * sx, 0.96, 0.012), 0.96), (0.03, 0.04, 0.05), seg=6, rings=4,
                 bone="head")
        b.cube(m, (0.028 * sx, face_y(0.028, 0.938, -0.004), 0.938), (0.05, 0.014, 0.016), rot=(0, -12 * sx, 0),
               bone="head")


def p_acc_goatee(b):
    """길게 늘어뜨린 흰 턱수염 + 팔자 콧수염 (서당 훈장)."""
    m = "Hair_Grey"
    b.cyl(m, (0, face_y(0, 0.86, 0.018), 0.79), 0.0, 0.055, depth=0.17, rot=(-12, 0, 0), seg=6, bone="head")
    for _, sx in SIDES:
        b.cube(m, (0.03 * sx, face_y(0.03, 0.936, -0.004), 0.93), (0.055, 0.014, 0.014), rot=(0, 22 * sx, 0),
               bone="head")


def p_acc_gat(b):
    """갓 — 넓은 챙과 높은 원통 모자, 턱끈 구슬."""
    m = "Lacquer_Black"
    b.cyl(m, (0, 0.01, 1.25), 0.36, 0.35, depth=0.014, rot=(-4, 0, 0), seg=16, bone="head")
    b.cyl(m, (0, 0.016, 1.322), 0.125, 0.112, depth=0.145, rot=(-4, 0, 0), seg=12, bone="head")
    b.cyl(m, (0, 0.02, 1.396), 0.112, depth=0.01, seg=12, bone="head")
    for _, sx in SIDES:
        for k in range(6):
            t = k / 5
            x = sx * (0.268 - 0.04 * t)
            z = 1.22 - 0.34 * t
            b.sphere("Wood_Light", (x, -0.02 - 0.07 * t, z), 0.016, seg=6, rings=4, bone="head")


def p_acc_axe_belt(b):
    """허리띠 + 오른쪽 뒤 허리춤의 도끼 (머리 위로 꽂음)."""
    b.cyl("Leather", (0, 0, 0.5), 0.165, 0.162, depth=0.035, scale=(1, 0.77, 1), seg=10, bone="hips")
    b.cube("Gold", (0, -0.128, 0.5), (0.05, 0.01, 0.04), bone="hips")
    b.cyl("Wood", (-0.14, 0.11, 0.45), 0.016, depth=0.36, rot=(0, 10, 0), seg=6, bone="hips")
    b.cube("Metal_Dark", (-0.15, 0.13, 0.61), (0.03, 0.06, 0.07), bone="hips")
    b.cube("Metal", (-0.15, 0.185, 0.61), (0.02, 0.05, 0.11), bone="hips")


def p_weapon_sword(b):
    """오른손에 쥔 검 — 날은 정면(-Y)으로 향한다."""
    hx, hz = -0.205, 0.462
    hb = "hand.R"
    b.cyl("Leather", (hx, 0.0, hz), 0.018, depth=0.12, rot=(90, 0, 0), seg=6, bone=hb)
    b.cube("Gold", (hx, -0.065, hz), (0.12, 0.02, 0.03), bone=hb)
    b.cube("Metal", (hx, -0.31, hz), (0.05, 0.45, 0.012), bone=hb)
    b.poly("Metal", [(hx - 0.025, -0.535, hz - 0.006), (hx + 0.025, -0.535, hz - 0.006), (hx, -0.6, hz - 0.006),
                     (hx - 0.025, -0.535, hz + 0.006), (hx + 0.025, -0.535, hz + 0.006), (hx, -0.6, hz + 0.006)],
           [(0, 1, 2), (5, 4, 3), (0, 3, 4, 1), (1, 4, 5, 2), (2, 5, 3, 0)], bone=hb)
    b.sphere("Gold", (hx, 0.065, hz), 0.022, seg=6, rings=4, bone=hb)


PARTS = {
    "Head": {"head_base": p_head_base},
    "Face": {"face_basic": p_face_basic, "face_smile": p_face_smile, "face_happy": p_face_happy,
             "face_worried": p_face_worried},
    "Hair": {"hair_short": p_hair_short, "hair_messy": p_hair_messy, "hair_long": p_hair_long,
             "hair_bob": p_hair_bob, "hair_perm": p_hair_perm, "hair_bald": p_hair_bald},
    "Top": {"top_tee": p_top_tee, "top_cardigan": p_top_cardigan, "top_jacket": p_top_jacket,
            "top_vest_shirt": p_top_vest_shirt, "top_apron": p_top_apron, "top_overalls": p_top_overalls,
            "top_plaid_jacket": p_top_plaid_jacket, "top_vest_belly": p_top_vest_belly,
            "top_durumagi": p_top_durumagi},
    "Arms": {"arms_long": p_arms_long, "arms_short": p_arms_short},
    "Legs": {"legs_pants": p_legs_pants, "legs_shorts": p_legs_shorts, "legs_skirt": p_legs_skirt},
    "Shoes": {"shoes_sneaker": p_shoes_sneaker, "shoes_boots": p_shoes_boots, "shoes_gomusin": p_shoes_gomusin},
    "Accessory": {"acc_straw_hat": p_acc_straw_hat, "acc_cap": p_acc_cap, "acc_glasses": p_acc_glasses,
                  "acc_backpack": p_acc_backpack, "acc_crossbag": p_acc_crossbag, "acc_hairpin": p_acc_hairpin,
                  "acc_beard": p_acc_beard, "acc_goatee": p_acc_goatee, "acc_gat": p_acc_gat,
                  "acc_axe_belt": p_acc_axe_belt, "weapon_sword": p_weapon_sword},
}
LIB_DEFAULT = {"head_base", "face_basic", "hair_messy", "top_jacket", "arms_long", "legs_pants", "shoes_sneaker"}

# ---------------------------------------------------------------- 프리셋 (기존 2D 캐릭터와 같은 인물)
# (파트, {원래 재질: 바꿀 재질})
def skin(s):
    return {"Skin_Light": s}


PRESETS = {
    "player": dict(scale=1.0, parts=[
        ("head_base", {}), ("face_basic", {}), ("hair_messy", {}), ("top_jacket", {}), ("arms_long", {}),
        ("legs_pants", {}), ("shoes_sneaker", {}), ("acc_backpack", {}), ("weapon_sword", {})]),
    "sunja": dict(scale=0.95, parts=[
        ("head_base", skin("Skin_Warm")), ("face_smile", {"Hair_Grey": "Hair_Lilac"}), ("hair_perm", {}),
        ("top_cardigan", {}), ("arms_long", {"Cloth_Blue": "Cloth_Pink", **skin("Skin_Warm")}),
        ("legs_pants", {"Cloth_Khaki": "Cloth_Lilac"}), ("shoes_gomusin", {})]),
    "deokbae": dict(scale=1.05, parts=[
        ("head_base", skin("Skin_Tan")), ("face_basic", {}), ("hair_short", {}), ("acc_straw_hat", {}),
        ("top_overalls", {}), ("arms_short", {"Cloth_Yellow": "Cloth_Cream", **skin("Skin_Tan")}),
        ("legs_pants", {"Cloth_Khaki": "Cloth_Denim"}), ("shoes_boots", {})]),
    "sohee": dict(scale=1.0, parts=[
        ("head_base", {}), ("face_basic", {"Hair_Black": "Hair_Chestnut"}), ("hair_long", {}),
        ("acc_hairpin", {}), ("top_apron", {}), ("arms_long", {"Cloth_Blue": "Cloth_White"}),
        ("legs_pants", {"Cloth_Khaki": "Cloth_Denim"}), ("shoes_sneaker", {"Cloth_Red": "Cloth_Green"})]),
    "elder": dict(scale=1.0, parts=[
        ("head_base", skin("Skin_Warm")), ("face_smile", {}), ("hair_bald", {}), ("acc_glasses", {}),
        ("top_vest_shirt", {}), ("arms_long", {"Cloth_Blue": "Cloth_White", **skin("Skin_Warm")}),
        ("legs_pants", {"Cloth_Khaki": "Cloth_Charcoal"}),
        ("shoes_sneaker", {"Cloth_White": "Leather", "Cloth_Red": "Leather"})]),
    "kid": dict(scale=0.82, parts=[
        ("head_base", {}), ("face_basic", {}), ("hair_short", {}), ("acc_cap", {}), ("top_tee", {}),
        ("arms_short", {}), ("legs_shorts", {}), ("shoes_sneaker", {"Cloth_White": "Cloth_Red", "Cloth_Red": "Cloth_White"})]),
    "man": dict(scale=1.04, parts=[
        ("head_base", {}), ("face_basic", {}), ("hair_short", {}), ("acc_glasses", {}),
        ("top_tee", {"Cloth_Yellow": "Cloth_Green"}), ("arms_long", {"Cloth_Blue": "Cloth_Green"}),
        ("legs_pants", {"Cloth_Khaki": "Cloth_Charcoal"}), ("shoes_sneaker", {"Cloth_Red": "Cloth_Charcoal"}),
        ("acc_crossbag", {})]),
    "woman": dict(scale=0.98, parts=[
        ("head_base", {}), ("face_basic", {}), ("hair_bob", {}), ("top_tee", {"Cloth_Yellow": "Cloth_Beige"}),
        ("arms_long", {"Cloth_Blue": "Cloth_Beige"}), ("legs_skirt", {}),
        ("shoes_gomusin", {"Cloth_White": "Cloth_Brown"})]),
    # 다른 마을의 특별 NPC
    "daeho": dict(scale=1.08, parts=[      # 솔바람 벌목 반장 강대호
        ("head_base", skin("Skin_Tan")), ("face_basic", {}), ("hair_short", {}), ("acc_beard", {}),
        ("top_plaid_jacket", {}), ("arms_long", {"Cloth_Blue": "Cloth_Red", **skin("Skin_Tan")}),
        ("legs_pants", {"Cloth_Khaki": "Cloth_Brown"}), ("shoes_boots", {}), ("acc_axe_belt", {})]),
    "malsun": dict(scale=0.96, parts=[     # 물안개 어부댁 오말순
        ("head_base", skin("Skin_Warm")), ("face_smile", {"Hair_Grey": "Hair_Brown"}),
        ("hair_perm", {"Hair_Lilac": "Hair_Brown"}),
        ("top_apron", {"Cloth_Green": "Cloth_Blue", "Cloth_White": "Cloth_Cream"}),
        ("arms_long", {"Cloth_Blue": "Cloth_Cream", **skin("Skin_Warm")}),
        ("legs_pants", {"Cloth_Khaki": "Cloth_Pink"}), ("shoes_boots", {})]),
    "geumbok": dict(scale=0.95, parts=[    # 장터 황금상단 주인 황금복
        ("head_base", {}), ("face_smile", {"Hair_Grey": "Hair_Black"}), ("hair_short", {}), ("acc_glasses", {}),
        ("top_vest_belly", {"Ribbon_Red": "Gold"}), ("arms_long", {"Cloth_Blue": "Cloth_White"}),
        ("legs_pants", {"Cloth_Khaki": "Cloth_Brown"}),
        ("shoes_sneaker", {"Cloth_White": "Leather", "Cloth_Red": "Leather"}), ("acc_crossbag", {})]),
    "hunjang": dict(scale=1.0, parts=[     # 돌담 서당 훈장 권도윤
        ("head_base", skin("Skin_Warm")), ("face_basic", {"Hair_Black": "Hair_Grey"}), ("hair_bald", {}),
        ("acc_gat", {}), ("acc_goatee", {}), ("top_durumagi", {}),
        ("arms_long", {"Cloth_Blue": "Cloth_Jade", **skin("Skin_Warm")}),
        ("legs_pants", {"Cloth_Khaki": "Cloth_White"}), ("shoes_gomusin", {})]),
}


# ---------------------------------------------------------------- 애니메이션
def mirror(spec):
    out = {}
    for n, d in spec.items():
        m = n.replace(".L", ".~").replace(".R", ".L").replace(".~", ".R")
        nd = {}
        if "r" in d:
            x, y, z = d["r"]
            nd["r"] = (x, -y, -z)
        if "t" in d:
            x, y, z = d["t"]
            nd["t"] = (-x, y, z)
        if "s" in d:
            nd["s"] = d["s"]
        out[m] = nd
    return out


def cycle(an, name, keys, length):
    """keys: [(프레임, spec)] 반 주기만 적으면 나머지 반은 좌우 반전해서 채운다."""
    an.begin(name)
    half = length // 2
    for f, sp in keys:
        an.pose(f, sp)
        an.pose(f + half, mirror(sp))
    an.pose(length + 1, keys[0][1])
    return an.end(length + 1, cyclic=True)


def build_actions(rig):
    an = Animator(rig)
    acts = []

    # 기본 포즈: 모든 동작의 시작/끝. 방향 전환이나 동작 블렌딩 때 기준이 되는 자세
    an.begin("BasePose")
    an.pose(1)
    an.pose(2)
    acts.append(an.end(2))

    an.begin("Idle")
    an.pose(1)
    an.pose(31, {"chest": dict(r=(-2, 0, 0)), "head": dict(r=(2, 0, 0)), "root": dict(t=(0, 0, -0.004)),
                 "upper_arm.L": dict(r=(0, -3, 0)), "upper_arm.R": dict(r=(0, 3, 0))})
    an.pose(61)
    acts.append(an.end(61, cyclic=True))

    walk = [
        (1, {"root": dict(t=(0, 0, -0.018)), "hips": dict(r=(0, 0, -6)), "chest": dict(r=(3, 0, 8)),
             "thigh.L": dict(r=(-28, 0, 0)), "shin.L": dict(r=(5, 0, 0)), "foot.L": dict(r=(22, 0, 0)),
             "thigh.R": dict(r=(22, 0, 0)), "shin.R": dict(r=(12, 0, 0)), "foot.R": dict(r=(-12, 0, 0)),
             "upper_arm.L": dict(r=(22, 0, 0)), "forearm.L": dict(r=(-8, 0, 0)),
             "upper_arm.R": dict(r=(-24, 0, 0)), "forearm.R": dict(r=(-18, 0, 0))}),
        (5, {"root": dict(t=(0, 0, -0.03)), "hips": dict(r=(0, 0, -4)), "chest": dict(r=(3, 0, 5)),
             "thigh.L": dict(r=(-18, 0, 0)), "shin.L": dict(r=(14, 0, 0)), "foot.L": dict(r=(4, 0, 0)),
             "thigh.R": dict(r=(16, 0, 0)), "shin.R": dict(r=(30, 0, 0)), "foot.R": dict(r=(-10, 0, 0)),
             "upper_arm.L": dict(r=(14, 0, 0)), "upper_arm.R": dict(r=(-15, 0, 0)), "forearm.R": dict(r=(-14, 0, 0))}),
        (9, {"root": dict(t=(0, 0, 0.012)), "chest": dict(r=(3, 0, 0)),
             "thigh.L": dict(r=(2, 0, 0)), "shin.L": dict(r=(4, 0, 0)),
             "thigh.R": dict(r=(-22, 0, 0)), "shin.R": dict(r=(55, 0, 0)), "foot.R": dict(r=(-18, 0, 0))}),
        (13, {"root": dict(t=(0, 0, 0.02)), "hips": dict(r=(0, 0, 3)), "chest": dict(r=(3, 0, -4)),
              "thigh.L": dict(r=(16, 0, 0)), "shin.L": dict(r=(6, 0, 0)), "foot.L": dict(r=(-14, 0, 0)),
              "thigh.R": dict(r=(-32, 0, 0)), "shin.R": dict(r=(30, 0, 0)), "foot.R": dict(r=(6, 0, 0)),
              "upper_arm.L": dict(r=(-12, 0, 0)), "upper_arm.R": dict(r=(12, 0, 0))}),
    ]
    acts.append(cycle(an, "Walk", walk, 32))

    run = [
        (1, {"root": dict(t=(0, 0, -0.03)), "spine": dict(r=(12, 0, 0)), "hips": dict(r=(0, 0, -9)),
             "chest": dict(r=(0, 0, 12)), "head": dict(r=(-8, 0, 0)),
             "thigh.L": dict(r=(-45, 0, 0)), "shin.L": dict(r=(22, 0, 0)), "foot.L": dict(r=(22, 0, 0)),
             "thigh.R": dict(r=(32, 0, 0)), "shin.R": dict(r=(45, 0, 0)), "foot.R": dict(r=(-20, 0, 0)),
             "upper_arm.L": dict(r=(42, 0, 0)), "forearm.L": dict(r=(-70, 0, 0)),
             "upper_arm.R": dict(r=(-48, 0, 0)), "forearm.R": dict(r=(-80, 0, 0))}),
        (6, {"root": dict(t=(0, 0, 0.07)), "spine": dict(r=(12, 0, 0)), "head": dict(r=(-8, 0, 0)),
             "thigh.L": dict(r=(8, 0, 0)), "shin.L": dict(r=(30, 0, 0)),
             "thigh.R": dict(r=(-50, 0, 0)), "shin.R": dict(r=(95, 0, 0)), "foot.R": dict(r=(-20, 0, 0)),
             "upper_arm.L": dict(r=(5, 0, 0)), "forearm.L": dict(r=(-75, 0, 0)),
             "upper_arm.R": dict(r=(-5, 0, 0)), "forearm.R": dict(r=(-75, 0, 0))}),
    ]
    acts.append(cycle(an, "Run", run, 20))

    def turn(name, deg, steps, length):
        an.begin(name)
        an.pose(1)
        n = len(steps)
        for i, f in enumerate(steps):
            s = "L" if (i % 2 == 0) == (deg > 0) else "R"
            a = deg * (i + 1) / (n + 0.4)
            an.pose(f, {"root": dict(r=(0, 0, a), t=(0, 0, 0.012)), "head": dict(r=(0, 0, deg * 0.18)),
                        f"thigh.{s}": dict(r=(-22, 0, 0)), f"shin.{s}": dict(r=(38, 0, 0)),
                        f"foot.{s}": dict(r=(-12, 0, 0)),
                        "upper_arm.L": dict(r=(0, -6, 0)), "upper_arm.R": dict(r=(0, 6, 0))})
        an.pose(length, {"root": dict(r=(0, 0, deg))})
        return an.end(length)

    acts.append(turn("Turn_L90", 90, (5, 10), 16))
    acts.append(turn("Turn_R90", -90, (5, 10), 16))
    acts.append(turn("Turn_180", 180, (5, 10, 15), 22))

    an.begin("Attack")
    an.pose(1)
    an.pose(7, {"chest": dict(r=(0, 0, -22)), "spine": dict(r=(-8, 0, 0)), "head": dict(r=(0, 0, 12)),
                "upper_arm.R": dict(r=(-150, 0, 8)), "forearm.R": dict(r=(-30, 0, 0)), "hand.R": dict(r=(20, 0, 0)),
                "upper_arm.L": dict(r=(-30, -10, 0)), "forearm.L": dict(r=(-40, 0, 0)),
                "thigh.L": dict(r=(-14, 0, 0)), "shin.L": dict(r=(10, 0, 0)),
                "thigh.R": dict(r=(16, 0, 0)), "shin.R": dict(r=(12, 0, 0))})
    an.pose(11, {"root": dict(t=(0, -0.09, -0.03)), "chest": dict(r=(0, 0, 26)), "spine": dict(r=(16, 0, 0)),
                 "head": dict(r=(-6, 0, -14)),
                 "upper_arm.R": dict(r=(-40, 0, -6)), "forearm.R": dict(r=(-8, 0, 0)), "hand.R": dict(r=(-25, 0, 0)),
                 "upper_arm.L": dict(r=(25, 8, 0)), "forearm.L": dict(r=(-30, 0, 0)),
                 "thigh.L": dict(r=(-38, 0, 0)), "shin.L": dict(r=(32, 0, 0)), "foot.L": dict(r=(6, 0, 0)),
                 "thigh.R": dict(r=(24, 0, 0)), "shin.R": dict(r=(10, 0, 0)), "foot.R": dict(r=(-14, 0, 0))})
    an.pose(15, {"root": dict(t=(0, -0.09, -0.03)), "chest": dict(r=(0, 0, 20)), "spine": dict(r=(12, 0, 0)),
                 "upper_arm.R": dict(r=(12, 0, -4)), "forearm.R": dict(r=(-6, 0, 0)), "hand.R": dict(r=(-20, 0, 0)),
                 "upper_arm.L": dict(r=(20, 6, 0)), "forearm.L": dict(r=(-25, 0, 0)),
                 "thigh.L": dict(r=(-36, 0, 0)), "shin.L": dict(r=(30, 0, 0)), "foot.L": dict(r=(6, 0, 0)),
                 "thigh.R": dict(r=(22, 0, 0)), "shin.R": dict(r=(10, 0, 0)), "foot.R": dict(r=(-12, 0, 0))})
    an.pose(25)
    acts.append(an.end(25))

    crouch = {"root": dict(t=(0, 0, -0.09)), "spine": dict(r=(14, 0, 0)), "head": dict(r=(-10, 0, 0)),
              "upper_arm.L": dict(r=(35, 0, 0)), "upper_arm.R": dict(r=(35, 0, 0)),
              "forearm.L": dict(r=(-20, 0, 0)), "forearm.R": dict(r=(-20, 0, 0))}
    for s in "LR":
        crouch.update({f"thigh.{s}": dict(r=(-45, 0, 0)), f"shin.{s}": dict(r=(80, 0, 0)),
                       f"foot.{s}": dict(r=(-35, 0, 0))})
    an.begin("Jump")
    an.pose(1)
    an.pose(6, crouch)
    an.pose(10, {"root": dict(t=(0, 0, 0.14)), "spine": dict(r=(-4, 0, 0)),
                 "upper_arm.L": dict(r=(-150, 0, 0)), "upper_arm.R": dict(r=(-150, 0, 0)),
                 "thigh.L": dict(r=(4, 0, 0)), "thigh.R": dict(r=(4, 0, 0)),
                 "foot.L": dict(r=(25, 0, 0)), "foot.R": dict(r=(25, 0, 0))})
    an.pose(16, {"root": dict(t=(0, 0, 0.45)), "upper_arm.L": dict(r=(-100, -15, 0)),
                 "upper_arm.R": dict(r=(-100, 15, 0)), "thigh.L": dict(r=(-45, 0, 0)), "shin.L": dict(r=(70, 0, 0)),
                 "thigh.R": dict(r=(-20, 0, 0)), "shin.R": dict(r=(50, 0, 0))})
    an.pose(22, {"root": dict(t=(0, 0, 0.2)), "upper_arm.L": dict(r=(-55, -20, 0)),
                 "upper_arm.R": dict(r=(-55, 20, 0)), "thigh.L": dict(r=(-15, 0, 0)), "shin.L": dict(r=(22, 0, 0)),
                 "thigh.R": dict(r=(-10, 0, 0)), "shin.R": dict(r=(18, 0, 0))})
    land = {k: dict(v) for k, v in crouch.items()}
    land["upper_arm.L"] = dict(r=(-20, -15, 0))
    land["upper_arm.R"] = dict(r=(-20, 15, 0))
    an.pose(25, land)
    an.pose(32)
    acts.append(an.end(32))
    return acts


# ---------------------------------------------------------------- 조립
def build_part(name, fn, coll):
    b = MeshBuilder(name)
    fn(b)
    return b.build(coll)


def remap_copy(src, remap, name):
    me = src.data.copy()
    me.name = name
    for i, m in enumerate(me.materials):
        if m and m.name in remap:
            from common import mat
            me.materials[i] = mat(remap[m.name])
    ob = bpy.data.objects.new(name, me)
    for vg in src.vertex_groups:
        ob.vertex_groups.new(name=vg.name)
    return ob


def main():
    reset_scene()
    lib_c = collection("NPC_PartsLibrary")
    rig = make_armature("NPC_Rig", BONES, lib_c)
    parts = {}
    for cat, fns in PARTS.items():
        cc = collection(f"Parts_{cat}", lib_c)
        for name, fn in fns.items():
            ob = build_part(name, fn, cc)
            bind(ob, rig)
            ob["npc_part_category"] = cat
            parts[name] = ob

    actions = build_actions(rig)
    push_nla(rig, actions)
    export_glb([rig] + list(parts.values()), "npc_parts_library")

    # 프리셋 NPC — 같은 리그 데이터와 같은 애니메이션을 공유한다
    presets_c = collection("NPC_Presets")
    rigs = {}
    for i, (pname, p) in enumerate(PRESETS.items()):
        c = collection(f"NPC_{pname}", presets_c)
        r = rig.copy()
        r.name = f"NPC_{pname}"
        r.animation_data_clear()
        c.objects.link(r)
        r.scale = (p["scale"],) * 3
        for part, remap in p["parts"]:
            ob = remap_copy(parts[part], remap, f"{pname}_{part}")
            c.objects.link(ob)
            bind(ob, r)
        push_nla(r, actions)
        r.location = (0, 0, 0)
        export_glb(descendants(r), f"npc_{pname}")
        r.location = (1.0 + i * 0.8, 0, 0)
        rigs[pname] = r

    # 라이브러리 파트는 기본 조합만 보이게
    for n, ob in parts.items():
        ob.hide_set(n not in LIB_DEFAULT)

    # 미리보기: 프리셋 줄세우기 (라이브러리는 숨김)
    lib_c.hide_render = True
    mid = 1.0 + (len(PRESETS) - 1) * 0.4
    render_preview("npc_presets", target=(mid, 0, 0.6), dist=12, ortho=len(PRESETS) * 0.62 + 1.2, res=(1600, 900))
    # 동작 확인용 시트: player 한 명에 각 동작 대표 프레임
    for c in presets_c.children:
        c.hide_render = c.name != "NPC_player"
    pr = rigs["player"]
    pr.location = (0, 0, 0)
    ad = pr.animation_data
    for t in ad.nla_tracks:
        t.mute = True
    for act_name, frame in (("Walk", 1), ("Run", 6), ("Attack", 7), ("Attack", 11), ("Jump", 16), ("Turn_L90", 10)):
        for t in ad.nla_tracks:
            t.mute = t.name != act_name
        render_preview(f"npc_pose_{act_name}_{frame}", target=(0, 0, 0.75), dist=4, ortho=2.0, res=(500, 600),
                       frame=frame)
    for t in ad.nla_tracks:
        t.mute = False
    for c in presets_c.children:
        c.hide_render = False
    lib_c.hide_render = False
    pr.location = (1.0, 0, 0)
    remove_preview_rig()
    bpy.context.scene.frame_set(1)
    bpy.ops.wm.save_as_mainfile(filepath=os.path.join(ROOT, "npc_modular.blend"))


main()
