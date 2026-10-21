# 뒷산 몬스터 (rpg.txt 의 slime / king / mushroom / boar) — 로우폴리 스켈레탈 메시 + 동작 세트
# 실행: blender --background --factory-startup --python build_monsters.py
#
# 동작은 모두 제자리(in-place). 돌진·점프 공격의 실제 이동은 게임 코드(dash_speed 등)가 맡고,
# 애니메이션은 루트를 살짝만 움직인다. 회전 동작만 루트 yaw 를 ±90/180 돌려 끝난다.
import math
import os
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import bpy  # noqa: E402

from common import (ROOT, Animator, MeshBuilder, bind, collection, descendants,  # noqa: E402
                    ellipsoid_front_y, export_glb, make_armature, push_nla, remove_preview_rig,
                    render_preview, reset_scene)

STD = ("BasePose", "Idle", "Walk", "Run", "Turn_L90", "Turn_R90", "Turn_180", "Attack", "Jump")


def smooth(a, b, x):
    t = min(max((x - a) / (b - a), 0.0), 1.0)
    return t * t * (3 - 2 * t)


def base_pose(an):
    an.begin("BasePose")
    an.pose(1)
    an.pose(2)
    return an.end(2)


def mirror(spec):
    out = {}
    for n, d in spec.items():
        m = n.replace(".L", ".~").replace(".R", ".L").replace(".~", ".R")
        nd = dict(d)
        if "r" in d:
            x, y, z = d["r"]
            nd["r"] = (x, -y, -z)
        if "t" in d:
            x, y, z = d["t"]
            nd["t"] = (-x, y, z)
        out[m] = nd
    return out


def merge(*specs):
    out = {}
    for s in specs:
        for k, v in s.items():
            out[k] = {**out.get(k, {}), **v}
    return out


# ================================================================ 슬라임 / 왕슬라임
SLIME_BONES = [
    ("root", (0, 0, 0), (0, 0, 0.1), None),
    ("body", (0, 0, 0.02), (0, 0, 0.3), "root"),
    ("top", (0, 0, 0.3), (0, 0, 0.6), "body"),
]
SL_C, SL_R = (0, 0, 0.2), (0.42, 0.38, 0.36)


def slime_w(co):
    t = smooth(0.1, 0.45, co.z)
    return {"body": 1 - t, "top": t}


def build_slime_mesh(name, coll, main, dark, king=False):
    b = MeshBuilder(name)
    vs = b.sphere(main, SL_C, SL_R, seg=14, rings=10, bone=slime_w)
    for v in vs:
        if v.co.z < 0.0:
            v.co.z = 0.0
        if v.co.z > 0.4:  # 위쪽을 살짝 뾰족하게 — 물방울(젤리) 실루엣
            v.co.z += (v.co.z - 0.4) * 0.35
    # 바닥 쪽 테두리: 몸통보다 살짝 진한 띠 (2D 슬라임의 아랫부분 그림자)
    b.cyl(dark, (0, 0, 0.03), 0.405, 0.4, depth=0.06, scale=(1, 0.9, 1), seg=14, bone="body")
    fy = lambda x, z, lift=0.0: ellipsoid_front_y(SL_C, SL_R, x, z) - lift  # noqa: E731
    for sx in (1, -1):
        x, z = 0.1 * sx, 0.29
        b.sphere("Eye_Dark", (x, fy(x, z, -0.012), z), (0.045, 0.022, 0.065), seg=8, rings=6, bone="top")
        b.sphere("Eye_White", (x + 0.015, fy(x, z, 0.004) - 0.006, z + 0.024), (0.014, 0.008, 0.018), seg=6,
                 rings=4, bone="top")
        x2 = 0.2 * sx
        b.sphere("Blush", (x2, fy(x2, 0.21, -0.01), 0.21), (0.05, 0.012, 0.025), seg=8, rings=4, bone="top")
    b.sphere("Mouth", (0, fy(0, 0.2, -0.006), 0.2), (0.03, 0.01, 0.014), seg=8, rings=4, bone="top",
             keep=lambda co: co.z < 0.203)
    b.sphere("Eye_White", (-0.17, -0.18, 0.44), (0.07, 0.04, 0.035), rot=(0, 30, 35), seg=8, rings=4, bone="top")
    if king:
        z0 = 0.58
        b.cyl("Gold", (0, 0.02, z0), 0.17, 0.18, depth=0.08, seg=10, bone="top")
        for i in range(5):
            a = math.radians(i * 72 + 18)
            p = (0.165 * math.sin(a), 0.02 - 0.165 * math.cos(a), z0 + 0.1)
            b.cyl("Gold", p, 0.045, 0.0, depth=0.13, seg=5, bone="top")
            b.sphere("Gold", (p[0], p[1], p[2] + 0.075), 0.022, seg=6, rings=4, bone="top")
        for i, g in enumerate(("Gem_Red", "Gem_Blue", "Gem_Green", "Gem_Blue", "Gem_Red")):
            a = math.radians(i * 72 + 54)
            b.sphere(g, (0.18 * math.sin(a), 0.02 - 0.18 * math.cos(a), z0), 0.03, seg=6, rings=4, bone="top")
    return b.build(coll)


def slime_actions(rig, prefix):
    an = Animator(rig)
    acts = [base_pose(an)]
    sq = lambda k: (1 + k, 1 + k, 1 - k * 1.3)  # noqa: E731   k>0 납작, k<0 길쭉

    an.begin("Idle")
    an.pose(1)
    an.pose(21, {"body": dict(s=sq(0.04)), "top": dict(r=(3, 0, 0))})
    an.pose(41)
    acts.append(an.end(41, cyclic=True))

    def hop(name, length, height, lean):
        an.begin(name)
        f = lambda x: 1 + round(x * length)  # noqa: E731
        an.pose(f(0))
        an.pose(f(0.17), {"body": dict(s=sq(0.15))})
        an.pose(f(0.4), {"root": dict(t=(0, 0, height * 0.85)), "body": dict(s=sq(-0.1)),
                         "top": dict(r=(lean, 0, 0))})
        an.pose(f(0.58), {"root": dict(t=(0, 0, height)), "body": dict(s=sq(-0.03)), "top": dict(r=(lean * 0.5, 0, 0))})
        an.pose(f(0.8), {"body": dict(s=sq(0.18)), "top": dict(r=(-lean * 0.4, 0, 0))})
        an.pose(f(1.0))
        return an.end(f(1.0), cyclic=True)

    acts.append(hop("Walk", 24, 0.14, 6))
    acts.append(hop("Run", 16, 0.26, 14))

    def turn(name, deg, length):
        an.begin(name)
        an.pose(1)
        an.pose(4, {"body": dict(s=sq(0.14))})
        an.pose(int(length * 0.5), {"root": dict(r=(0, 0, deg * 0.55), t=(0, 0, 0.13)), "body": dict(s=sq(-0.08)),
                                    "top": dict(r=(0, 0, deg * 0.12))})
        an.pose(int(length * 0.8), {"root": dict(r=(0, 0, deg)), "body": dict(s=sq(0.15))})
        an.pose(length, {"root": dict(r=(0, 0, deg))})
        return an.end(length)

    acts += [turn("Turn_L90", 90, 16), turn("Turn_R90", -90, 16), turn("Turn_180", 180, 20)]

    # 점프 공격: 웅크림(예고, windup) → 앞으로 덮침 → 납작 착지 → 복귀
    an.begin("Attack")
    an.pose(1)
    an.pose(12, {"root": dict(t=(0, 0.05, 0)), "body": dict(s=sq(0.28)), "top": dict(r=(-12, 0, 0))})
    an.pose(17, {"root": dict(t=(0, -0.12, 0.34)), "body": dict(s=sq(-0.2)), "top": dict(r=(22, 0, 0))})
    an.pose(22, {"root": dict(t=(0, -0.18, 0)), "body": dict(s=sq(0.32)), "top": dict(r=(10, 0, 0))})
    an.pose(28, {"root": dict(t=(0, -0.1, 0)), "body": dict(s=sq(-0.06))})
    an.pose(36)
    acts.append(an.end(36))

    an.begin("Jump")
    an.pose(1)
    an.pose(7, {"body": dict(s=sq(0.25))})
    an.pose(12, {"root": dict(t=(0, 0, 0.4)), "body": dict(s=sq(-0.2))})
    an.pose(17, {"root": dict(t=(0, 0, 0.6)), "body": dict(s=sq(-0.04))})
    an.pose(23, {"root": dict(t=(0, 0, 0.12)), "body": dict(s=sq(-0.12))})
    an.pose(26, {"body": dict(s=sq(0.3))})
    an.pose(32)
    acts.append(an.end(32))
    for a in acts:
        a["clip"] = a.name
        a.name = f"{prefix}_{a.name}"
    return acts


# ================================================================ 버섯돌이
MUSH_BONES = [
    ("root", (0, 0, 0), (0, 0, 0.1), None),
    ("body", (0, 0, 0.1), (0, 0, 0.48), "root"),
    ("cap", (0, 0, 0.48), (0, 0, 0.8), "body"),
    ("leg.L", (0.08, 0, 0.12), (0.08, 0, 0.02), "root"),
    ("leg.R", (-0.08, 0, 0.12), (-0.08, 0, 0.02), "root"),
    ("arm.L", (0.13, 0, 0.29), (0.21, 0, 0.21), "body"),
    ("arm.R", (-0.13, 0, 0.29), (-0.21, 0, 0.21), "body"),
]


def build_mushroom_mesh(coll):
    b = MeshBuilder("mushroom_mesh")
    b.cyl("Mush_Stem", (0, 0, 0.28), 0.17, 0.12, depth=0.44, scale=(1, 0.92, 1), seg=12, bone="body")
    b.sphere("Mush_Stem", (0, 0, 0.07), (0.17, 0.156, 0.06), seg=12, rings=6, bone="body")
    c, r = (0, 0, 0.5), (0.34, 0.34, 0.28)
    b.sphere("Mush_Red", c, r, seg=16, rings=10, bone="cap", keep=lambda co: co.z > 0.485)
    b.cyl("Mush_Gill", (0, 0, 0.495), 0.34, 0.11, depth=0.04, seg=16, bone="cap")
    for i, (az, el, sz) in enumerate(((0, 38, 0.065), (72, 36, 0.06), (144, 38, 0.07), (216, 36, 0.06),
                                      (288, 38, 0.065), (36, 66, 0.055), (180, 68, 0.05), (300, 72, 0.045),
                                      (110, 62, 0.05))):
        a, e = math.radians(az), math.radians(el)
        n = (math.sin(a) * math.cos(e), -math.cos(a) * math.cos(e), math.sin(e))
        p = (c[0] + r[0] * n[0], c[1] + r[1] * n[1], c[2] + r[2] * n[2])
        rot_x = 90 - el
        b.cyl("Mush_Spot", p, sz, depth=0.02, rot=(rot_x, 0, az), seg=8, bone="cap")
    # 얼굴 (기둥 앞면)
    fy = lambda x, z: -(0.17 - (z - 0.06) / 0.44 * 0.05) * 0.92 * math.sqrt(max(1 - (x / 0.155) ** 2, 0))  # noqa: E731
    for sx in (1, -1):
        x, z = 0.058 * sx, 0.32
        b.sphere("Eye_Dark", (x, fy(x, z) - 0.002, z), (0.026, 0.012, 0.04), seg=8, rings=5, bone="body")
        b.sphere("Eye_White", (x + 0.009, fy(x, z) - 0.011, z + 0.014), (0.008, 0.005, 0.01), seg=6, rings=4,
                 bone="body")
        b.sphere("Blush", (0.105 * sx, fy(0.105, 0.26), 0.26), (0.028, 0.01, 0.014), seg=6, rings=4, bone="body")
        b.sphere("Mush_Stem", (0.08 * sx, -0.03, 0.045), (0.062, 0.085, 0.045), seg=8, rings=5,
                 bone=f"leg.{'L' if sx > 0 else 'R'}")
        b.sphere("Mush_Stem", (0.19 * sx, -0.01, 0.24), (0.04, 0.035, 0.05), seg=6, rings=4,
                 bone=f"arm.{'L' if sx > 0 else 'R'}")
    b.sphere("Mouth", (0, fy(0, 0.255) - 0.002, 0.255), (0.018, 0.008, 0.012), seg=6, rings=4, bone="body")
    return b.build(coll)


def mushroom_actions(rig):
    an = Animator(rig)
    acts = [base_pose(an)]
    an.begin("Idle")
    an.pose(1)
    an.pose(25, {"body": dict(r=(0, 3, 0)), "cap": dict(r=(0, -3, 0)), "arm.L": dict(r=(0, -8, 0)),
                 "arm.R": dict(r=(0, 8, 0))})
    an.pose(49)
    acts.append(an.end(49, cyclic=True))

    def waddle(name, length, swing, bob, lean):
        an.begin(name)
        h = length // 2
        k = {"root": dict(t=(0, 0, 0)), "body": dict(r=(lean, swing * 0.25, 0)), "cap": dict(r=(0, -swing * 0.15, 0)),
             "leg.L": dict(r=(-swing, 0, 0)), "leg.R": dict(r=(swing, 0, 0)),
             "arm.L": dict(r=(swing * 1.2, 0, 0)), "arm.R": dict(r=(-swing * 1.2, 0, 0))}
        up = {"root": dict(t=(0, 0, bob)), "body": dict(r=(lean, 0, 0)), "leg.L": dict(r=(0, 0, 0)),
              "leg.R": dict(r=(0, 0, 0))}
        an.pose(1, k)
        an.pose(1 + h // 2, up)
        an.pose(1 + h, mirror(k))
        an.pose(1 + h + h // 2, up)
        an.pose(1 + length, k)
        return an.end(1 + length, cyclic=True)

    acts.append(waddle("Walk", 24, 28, 0.03, 4))
    acts.append(waddle("Run", 14, 42, 0.06, 14))

    def turn(name, deg, length):
        an.begin(name)
        an.pose(1)
        an.pose(5, {"root": dict(r=(0, 0, deg * 0.35), t=(0, 0, 0.03)), "leg.L": dict(r=(-25, 0, 0))})
        an.pose(10, {"root": dict(r=(0, 0, deg * 0.8), t=(0, 0, 0.03)), "leg.R": dict(r=(-25, 0, 0))})
        an.pose(length, {"root": dict(r=(0, 0, deg))})
        return an.end(length)

    acts += [turn("Turn_L90", 90, 15), turn("Turn_R90", -90, 15), turn("Turn_180", 180, 20)]

    # 박치기: 뒤로 젖혀 예고 → 머리(갓)로 들이받기
    an.begin("Attack")
    an.pose(1)
    an.pose(13, {"root": dict(t=(0, 0.05, 0)), "body": dict(r=(-24, 0, 0)), "cap": dict(r=(-12, 0, 0)),
                 "leg.L": dict(r=(-15, 0, 0)), "leg.R": dict(r=(10, 0, 0)),
                 "arm.L": dict(r=(40, 0, 0)), "arm.R": dict(r=(40, 0, 0))})
    an.pose(17, {"root": dict(t=(0, -0.16, 0.02)), "body": dict(r=(38, 0, 0)), "cap": dict(r=(15, 0, 0)),
                 "leg.L": dict(r=(25, 0, 0)), "leg.R": dict(r=(-30, 0, 0)),
                 "arm.L": dict(r=(-60, 0, 0)), "arm.R": dict(r=(-60, 0, 0))})
    an.pose(22, {"root": dict(t=(0, -0.14, 0)), "body": dict(r=(30, 0, 0)), "cap": dict(r=(8, 0, 0))})
    an.pose(32)
    acts.append(an.end(32))

    an.begin("Jump")
    an.pose(1)
    an.pose(6, {"root": dict(t=(0, 0, -0.03)), "body": dict(s=(1.1, 1.1, 0.85)), "arm.L": dict(r=(30, 0, 0)),
                "arm.R": dict(r=(30, 0, 0))})
    an.pose(12, {"root": dict(t=(0, 0, 0.35)), "body": dict(s=(0.95, 0.95, 1.1)), "arm.L": dict(r=(0, -70, 0)),
                 "arm.R": dict(r=(0, 70, 0)), "leg.L": dict(r=(-20, 0, 0)), "leg.R": dict(r=(-20, 0, 0))})
    an.pose(17, {"root": dict(t=(0, 0, 0.42)), "arm.L": dict(r=(0, -80, 0)), "arm.R": dict(r=(0, 80, 0))})
    an.pose(23, {"root": dict(t=(0, 0, 0)), "body": dict(s=(1.12, 1.12, 0.84)), "cap": dict(r=(6, 0, 0))})
    an.pose(30)
    acts.append(an.end(30))
    for a in acts:
        a["clip"] = a.name
        a.name = f"mushroom_{a.name}"
    return acts


# ================================================================ 성난 멧돼지
BOAR_BONES = [
    ("root", (0, 0, 0), (0, 0, 0.1), None),
    ("hips", (0, 0.22, 0.44), (0, 0.0, 0.45), "root"),
    ("chest", (0, 0.0, 0.45), (0, -0.2, 0.46), "hips"),
    ("neck", (0, -0.2, 0.46), (0, -0.3, 0.47), "chest"),
    ("head", (0, -0.3, 0.47), (0, -0.56, 0.4), "neck"),
    ("tail", (0, 0.36, 0.48), (0, 0.46, 0.4), "hips"),
]
for _s, _x in (("L", 1), ("R", -1)):
    BOAR_BONES += [
        (f"front_upper.{_s}", (0.12 * _x, -0.18, 0.36), (0.12 * _x, -0.18, 0.19), "chest"),
        (f"front_lower.{_s}", (0.12 * _x, -0.18, 0.19), (0.12 * _x, -0.18, 0.02), f"front_upper.{_s}"),
        (f"back_upper.{_s}", (0.12 * _x, 0.2, 0.37), (0.12 * _x, 0.22, 0.19), "hips"),
        (f"back_lower.{_s}", (0.12 * _x, 0.22, 0.19), (0.12 * _x, 0.2, 0.02), f"back_upper.{_s}"),
    ]


def build_boar_mesh(coll):
    b = MeshBuilder("boar_mesh")

    def body_w(co):
        t = smooth(-0.12, 0.12, co.y)
        return {"chest": 1 - t, "hips": t}

    b.sphere("Boar_Fur", (0, 0.02, 0.45), (0.22, 0.37, 0.21), seg=12, rings=8, bone=body_w)
    b.sphere("Boar_Fur", (0, -0.2, 0.47), (0.2, 0.18, 0.2), seg=10, rings=7, bone="chest")
    # 갈기
    for i in range(7):
        y = -0.28 + i * 0.085
        z = 0.64 - abs(y + 0.05) * 0.25
        b.cyl("Boar_FurDark", (0, y, z), 0.05, 0.0, depth=0.13 - abs(i - 2) * 0.012, rot=(-30, 0, 0), seg=5,
              bone=body_w if i > 1 else "chest")
    # 머리
    hc = (0, -0.4, 0.45)
    b.sphere("Boar_Fur", hc, (0.15, 0.17, 0.14), seg=10, rings=7, bone="head")
    b.limb("Boar_Fur", (0, -0.5, 0.42), (0, -0.62, 0.39), 0.085, 0.075, seg=8, bone="head")
    b.cyl("Boar_Snout", (0, -0.625, 0.39), 0.077, depth=0.03, rot=(90, 0, 0), scale=(1, 0.8, 1), seg=10, bone="head")
    for sx in (1, -1):
        b.sphere("Hoof", (0.025 * sx, -0.642, 0.39), (0.012, 0.006, 0.018), seg=6, rings=4, bone="head")
        b.limb("Tusk", (0.06 * sx, -0.58, 0.36), (0.085 * sx, -0.64, 0.45), 0.018, 0.0, seg=5, bone="head")
        b.cyl("Boar_FurDark", (0.1 * sx, -0.34, 0.58), 0.05, 0.0, depth=0.11, rot=(-15, 25 * sx, 0), seg=4,
              bone="head")
        b.sphere("Eye_Dark", (0.1 * sx, -0.5, 0.49), (0.018, 0.015, 0.022), seg=6, rings=4, bone="head")
        b.cube("Boar_FurDark", (0.09 * sx, -0.51, 0.52), (0.06, 0.02, 0.016), rot=(0, -25 * sx, 0), bone="head")
        # 다리
        for pre, y in (("front", -0.18), ("back", 0.21)):
            x = 0.12 * sx
            s = "L" if sx > 0 else "R"
            b.limb("Boar_Fur", (x, y, 0.4), (x, y, 0.19), 0.07, 0.05, seg=7, bone=f"{pre}_upper.{s}")
            b.limb("Boar_FurDark", (x, y, 0.2), (x, y, 0.05), 0.045, 0.04, seg=7, bone=f"{pre}_lower.{s}")
            b.cyl("Hoof", (x, y - 0.005, 0.03), 0.045, 0.05, depth=0.06, seg=7, bone=f"{pre}_lower.{s}")
    b.limb("Boar_FurDark", (0, 0.37, 0.5), (0, 0.45, 0.42), 0.02, 0.012, seg=5, bone="tail")
    b.sphere("Boar_FurDark", (0, 0.46, 0.4), 0.03, seg=6, rings=4, bone="tail")
    return b.build(coll)


def boar_actions(rig):
    an = Animator(rig)
    acts = [base_pose(an)]

    an.begin("Idle")
    an.pose(1)
    an.pose(16, {"tail": dict(r=(0, 0, 25)), "chest": dict(s=(1.02, 1.0, 1.02))})
    an.pose(31, {"tail": dict(r=(0, 0, -25)), "head": dict(r=(6, 0, 0))})
    an.pose(46, {"tail": dict(r=(0, 0, 20))})
    an.pose(61)
    acts.append(an.end(61, cyclic=True))

    def leg(pre, s, swing, bend):
        return {f"{pre}_upper.{s}": dict(r=(swing, 0, 0)), f"{pre}_lower.{s}": dict(r=(bend, 0, 0))}

    # 걷기: 대각선 다리(앞왼+뒤오른)가 같이 움직이는 트롯
    a = merge(leg("front", "L", -24, 10), leg("back", "R", -22, 18), leg("front", "R", 20, 0),
              leg("back", "L", 20, -5), {"root": dict(t=(0, 0, -0.012)), "head": dict(r=(-3, 0, 0)),
                                         "tail": dict(r=(0, 0, 12))})
    pa = merge(leg("front", "L", 0, 0), leg("back", "R", 0, 0), leg("front", "R", -8, 40), leg("back", "L", -8, 35),
               {"root": dict(t=(0, 0, 0.015)), "head": dict(r=(3, 0, 0))})
    an.begin("Walk")
    an.pose(1, a)
    an.pose(9, pa)
    an.pose(17, mirror(a))
    an.pose(25, mirror(pa))
    an.pose(33, a)
    acts.append(an.end(33, cyclic=True))

    # 달리기: 갤럽 (앞다리 둘, 뒷다리 둘이 함께)
    reach = merge(leg("front", "L", -45, 15), leg("front", "R", -38, 10), leg("back", "L", 40, -10),
                  leg("back", "R", 34, -8), {"hips": dict(r=(-6, 0, 0)), "root": dict(t=(0, 0, 0.05)),
                                             "head": dict(r=(8, 0, 0)), "tail": dict(r=(-30, 0, 0))})
    gather = merge(leg("front", "L", 35, 30), leg("front", "R", 28, 25), leg("back", "L", -40, 45),
                   leg("back", "R", -34, 40), {"hips": dict(r=(10, 0, 0)), "root": dict(t=(0, 0, -0.03)),
                                               "head": dict(r=(-6, 0, 0)), "tail": dict(r=(-20, 0, 0))})
    an.begin("Run")
    an.pose(1, reach)
    an.pose(9, gather)
    an.pose(17, reach)
    acts.append(an.end(17, cyclic=True))

    def turn(name, deg, length):
        an.begin(name)
        an.pose(1)
        an.pose(6, merge({"root": dict(r=(0, 0, deg * 0.4))}, leg("front", "L", -20, 30), leg("back", "R", -20, 30),
                         {"head": dict(r=(0, 0, deg * 0.15))}))
        an.pose(12, merge({"root": dict(r=(0, 0, deg * 0.85))}, leg("front", "R", -20, 30), leg("back", "L", -20, 30)))
        an.pose(length, {"root": dict(r=(0, 0, deg))})
        return an.end(length)

    acts += [turn("Turn_L90", 90, 18), turn("Turn_R90", -90, 18), turn("Turn_180", 180, 24)]

    # 돌격: 앞발 긁기(예고) → 머리 숙여 돌진 → 엄니 올려치기 → 복귀
    low = {"head": dict(r=(22, 0, 0)), "neck": dict(r=(8, 0, 0)), "hips": dict(r=(-5, 0, 0)),
           "root": dict(t=(0, 0.04, -0.02))}
    an.begin("Attack")
    an.pose(1)
    an.pose(6, merge(low, leg("front", "R", -30, 40)))
    an.pose(11, merge(low, leg("front", "R", 28, 0)))
    an.pose(16, merge(low, leg("front", "R", -30, 40)))
    an.pose(21, merge(low, leg("front", "R", 25, 0)))
    an.pose(25, merge(reach, {"head": dict(r=(28, 0, 0)), "root": dict(t=(0, -0.1, 0.04))}))
    an.pose(29, merge(gather, {"head": dict(r=(24, 0, 0)), "root": dict(t=(0, -0.18, -0.02))}))
    an.pose(33, merge(reach, {"head": dict(r=(-30, 0, 0)), "neck": dict(r=(-10, 0, 0)),
                              "root": dict(t=(0, -0.22, 0.05))}))
    an.pose(46)
    acts.append(an.end(46))

    an.begin("Jump")
    an.pose(1)
    an.pose(7, merge(leg("front", "L", 20, 40), leg("front", "R", 20, 40), leg("back", "L", -30, 50),
                     leg("back", "R", -30, 50), {"root": dict(t=(0, 0, -0.06)), "head": dict(r=(10, 0, 0))}))
    an.pose(13, merge(leg("front", "L", -50, 60), leg("front", "R", -50, 60), leg("back", "L", 45, -10),
                      leg("back", "R", 45, -10), {"root": dict(t=(0, 0, 0.35)), "hips": dict(r=(-8, 0, 0)),
                                                  "head": dict(r=(-10, 0, 0))}))
    an.pose(19, merge(leg("front", "L", -30, 40), leg("front", "R", -30, 40), leg("back", "L", 10, 20),
                      leg("back", "R", 10, 20), {"root": dict(t=(0, 0, 0.42))}))
    an.pose(25, merge(leg("front", "L", -10, 0), leg("front", "R", -10, 0), leg("back", "L", -20, 30),
                      leg("back", "R", -20, 30), {"root": dict(t=(0, 0, 0.05)), "hips": dict(r=(6, 0, 0))}))
    an.pose(28, {"root": dict(t=(0, 0, -0.05)), "head": dict(r=(8, 0, 0))})
    an.pose(36)
    acts.append(an.end(36))
    for a_ in acts:
        a_["clip"] = a_.name
        a_.name = f"boar_{a_.name}"
    return acts


# ================================================================ 조립
def main():
    reset_scene()
    out = []
    specs = [
        ("slime", SLIME_BONES, lambda c: build_slime_mesh("slime_mesh", c, "Slime_Green", "Slime_GreenDark"),
         lambda r: slime_actions(r, "slime"), 1.0),
        ("king", SLIME_BONES, lambda c: build_slime_mesh("king_mesh", c, "Slime_Blue", "Slime_BlueDark", king=True),
         lambda r: slime_actions(r, "king"), 1.8),
        ("mushroom", MUSH_BONES, build_mushroom_mesh, mushroom_actions, 1.0),
        ("boar", BOAR_BONES, build_boar_mesh, boar_actions, 1.0),
    ]
    for i, (name, bones, mesh_fn, act_fn, scale) in enumerate(specs):
        c = collection(f"Monster_{name}")
        rig = make_armature(f"{name}_rig", bones, c)
        mesh = mesh_fn(c)
        bind(mesh, rig)
        rig.scale = (scale,) * 3
        acts = act_fn(rig)
        push_nla(rig, acts)
        rig["monster_id"] = name  # rpg.txt [monster id] / sprite 와 같은 이름
        export_glb(descendants(rig), f"monster_{name}")
        out.append(rig)

    for rig, x in zip(out, (0.0, 1.5, 3.3, 4.8)):
        rig.location = (x, 0, 0)
    render_preview("monsters", target=(2.6, 0, 0.3), dist=10, ortho=5.6, res=(1400, 800))

    # 동작 시트: 대표 프레임
    for act, frame in (("Walk", 10), ("Attack", 12), ("Attack", 17), ("Jump", 17), ("Run", 1)):
        for rig in out:
            for t in rig.animation_data.nla_tracks:
                t.mute = t.name != act
        render_preview(f"monsters_{act}_{frame}", target=(2.6, 0, 0.3), dist=10, ortho=5.6, res=(1000, 560),
                       frame=frame)
    for rig in out:
        for t in rig.animation_data.nla_tracks:
            t.mute = False
    remove_preview_rig()
    bpy.context.scene.frame_set(1)
    bpy.ops.wm.save_as_mainfile(filepath=os.path.join(ROOT, "monsters.blend"))


main()
