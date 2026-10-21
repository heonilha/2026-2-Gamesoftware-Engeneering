# 집 조립 키트: 1m 그리드 모듈(기초/벽/창/문/박공/지붕) + 집 소품(외부/실내) + 예시 집
# 실행: blender --background --factory-startup --python build_house_kit.py
#
# 규칙
#   - 1 BU = 1 타일. 벽 높이 2.0, 기초 높이 0.2 → 벽은 z=0.2 에, 지붕/박공은 z=2.2 에 놓는다.
#   - 벽 조각은 X 방향 1m, 바깥면이 -Y. 원점은 벽 중심선의 바닥 가운데.
#   - 지붕(roof_wN)은 용마루가 X 방향, 폭(스팬) N m 를 덮는 1m 조각. roof_end_wN 은 양 끝 0.2m 처마.
#   - 색 변형은 메시 복사 + 재질 교체(Siding_White→Siding_Red 등)로 만든다.
import math
import os
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import bpy  # noqa: E402

from common import (ROOT, MeshBuilder, collection, descendants, export_glb, mat,  # noqa: E402
                    remove_preview_rig, render_preview, reset_scene)

WALL_H = 2.0
BASE_H = 0.2
T = 0.1          # 벽 두께(심재)
PITCH = math.radians(35)
SPANS = (3, 4, 5, 6)


def box(b, m, x0, x1, y0, y1, z0, z1, rot=(0, 0, 0)):
    b.cube(m, ((x0 + x1) / 2, (y0 + y1) / 2, (z0 + z1) / 2), (x1 - x0, y1 - y0, z1 - z0), rot=rot)


# ---------------------------------------------------------------- 구조 조각
def siding(b, x0, x1, z0, z1, holes=(), m="Siding_White"):
    """겹친 판자 외벽: 심재 + 바깥쪽 가로 판자. holes=[(x0,x1,z0,z1)] 은 비워 둔다."""
    def segments(za, zb):
        xs = [(x0, x1)]
        for hx0, hx1, hz0, hz1 in holes:
            if za < hz1 and zb > hz0:
                nxt = []
                for a, c in xs:
                    if hx0 > a:
                        nxt.append((a, min(c, hx0)))
                    if hx1 < c:
                        nxt.append((max(a, hx1), c))
                xs = nxt
        return [(a, c) for a, c in xs if c - a > 1e-3]

    # 심재: 구멍 기준으로 가로 띠를 나눠 상자 여러 개로
    cuts = sorted({z0, z1, *[h[2] for h in holes], *[h[3] for h in holes]})
    for za, zb in zip(cuts, cuts[1:]):
        for a, c in segments(za + 1e-4, zb - 1e-4):
            box(b, m, a, c, -T / 2, T / 2, za, zb)
    n = 7
    step = (z1 - z0) / n
    for k in range(n):
        za, zb = z0 + k * step, z0 + (k + 1) * step
        for a, c in segments(za + 1e-3, zb - 1e-3):
            b.cube(m, ((a + c) / 2, -T / 2 - 0.012, (za + zb) / 2), (c - a, 0.022, step * 0.98), rot=(-4, 0, 0))


def window_frame(b, x0, x1, z0, z1):
    tw = 0.06
    box(b, "Trim_White", x0 - tw, x0, -0.085, 0.06, z0, z1)
    box(b, "Trim_White", x1, x1 + tw, -0.085, 0.06, z0, z1)
    box(b, "Trim_White", x0 - tw, x1 + tw, -0.085, 0.06, z1, z1 + tw)
    box(b, "Trim_White", x0 - tw - 0.03, x1 + tw + 0.03, -0.12, 0.06, z0 - 0.05, z0)  # 창턱
    box(b, "Glass_Warm", x0, x1, -0.01, 0.01, z0, z1)
    box(b, "Trim_White", (x0 + x1) / 2 - 0.018, (x0 + x1) / 2 + 0.018, -0.03, 0.02, z0, z1)
    box(b, "Trim_White", x0, x1, -0.03, 0.02, (z0 + z1) / 2 - 0.018, (z0 + z1) / 2 + 0.018)


def k_foundation(b):
    box(b, "Stone", -0.5, 0.5, -0.5, 0.5, 0, BASE_H - 0.03)
    box(b, "Stone_Dark", -0.5, 0.5, -0.5, 0.5, BASE_H - 0.03, BASE_H)


def k_floor_wood(b):
    for i in range(4):
        x = -0.5 + i * 0.25
        box(b, "Wood_Light" if i % 2 else "Wood", x + 0.005, x + 0.245, -0.5, 0.5, 0, 0.03)


def k_wall_plain(b):
    siding(b, -0.5, 0.5, 0, WALL_H)


def k_wall_window(b):
    hole = (-0.28, 0.28, 0.75, 1.5)
    siding(b, -0.5, 0.5, 0, WALL_H, holes=[hole])
    window_frame(b, *hole)


def k_wall_window_wide(b):
    """2m 폭 큰 창 (가게 진열창, 마을회관)."""
    hole = (-0.75, 0.75, 0.6, 1.55)
    siding(b, -1.0, 1.0, 0, WALL_H, holes=[hole])
    window_frame(b, *hole)
    box(b, "Trim_White", -0.27, -0.23, -0.03, 0.02, 0.6, 1.55)
    box(b, "Trim_White", 0.23, 0.27, -0.03, 0.02, 0.6, 1.55)


def k_wall_door(b):
    hole = (-0.31, 0.31, 0.0, 1.45)
    siding(b, -0.5, 0.5, 0, WALL_H, holes=[hole])
    tw = 0.06
    box(b, "Trim_White", hole[0] - tw, hole[0], -0.085, 0.06, 0, hole[3])
    box(b, "Trim_White", hole[1], hole[1] + tw, -0.085, 0.06, 0, hole[3])
    box(b, "Trim_White", hole[0] - tw, hole[1] + tw, -0.085, 0.06, hole[3], hole[3] + 0.08)


def k_wall_corner(b):
    box(b, "Trim_White", -0.075, 0.075, -0.075, 0.075, 0, WALL_H + 0.02)


def k_door_wood(b):
    """문짝 — 원점은 문틀 바닥 가운데. 경첩 쪽이 -X."""
    box(b, "Wood_Dark", -0.3, 0.3, -0.035, 0.005, 0, 1.44)
    for z0, z1 in ((0.12, 0.62), (0.75, 1.3)):
        box(b, "Wood", -0.22, 0.22, -0.045, -0.035, z0, z1)
    b.sphere("Gold", (0.22, -0.06, 0.75), 0.03, seg=6, rings=4)


def k_door_glass(b):
    box(b, "Shutter_Green", -0.3, 0.3, -0.035, 0.005, 0, 1.44)
    box(b, "Glass_Blue", -0.2, 0.2, -0.045, -0.035, 0.6, 1.3)
    box(b, "Shutter_Green", -0.2, 0.2, -0.05, -0.035, 0.93, 0.97)
    box(b, "Metal", 0.17, 0.2, -0.08, -0.04, 0.55, 0.85)


def k_gable(n):
    def f(b):
        h = n / 2 * math.tan(PITCH)
        b.prism("Siding_White", [(-n / 2, 0), (n / 2, 0), (0, h)], T)
        rows = 4
        for k in range(rows):
            za = k * h / rows
            zb = za + h / rows
            wb = n * (1 - zb / h)
            b.cube("Siding_White", (0, -T / 2 - 0.012, (za + zb) / 2), (max(wb, 0.05), 0.022, h / rows * 0.98),
                   rot=(-4, 0, 0))
        if n >= 4:  # 다락 환기창
            z = h * 0.4
            box(b, "Trim_White", -0.2, 0.2, -0.09, 0.0, z - 0.17, z + 0.17)
            box(b, "Glass_Warm", -0.14, 0.14, -0.1, -0.09, z - 0.11, z + 0.11)
    return f


def k_roof(n, length=1.0, barge=False):
    def f(b):
        run = n / 2 + 0.32
        h = n / 2 * math.tan(PITCH)
        zr = h + 0.07
        L = run / math.cos(PITCH)
        x0, x1 = (-length / 2, length / 2)
        for side in (-1, 1):
            a = math.degrees(PITCH) * -side
            up = (0, -side * math.cos(PITCH), math.sin(PITCH))   # 처마→용마루 방향
            nrm = (0, side * math.sin(PITCH), math.cos(PITCH))
            eave = (0, side * run, zr - run * math.tan(PITCH))
            # 지붕판
            cx = (0, eave[1] + up[1] * L / 2 + nrm[1] * 0.04, eave[2] + up[2] * L / 2 + nrm[2] * 0.04)
            b.cube("Roof_Blue", ((x0 + x1) / 2, cx[1], cx[2]), (length, L, 0.08), rot=(a, 0, 0))
            # 기와 줄 (계단식으로 살짝 겹침)
            rows = max(4, int(L / 0.32))
            for k in range(rows):
                s = (k + 0.5) * L / rows
                p = (eave[1] + up[1] * s + nrm[1] * 0.095, eave[2] + up[2] * s + nrm[2] * 0.095)
                b.cube("Roof_Blue", ((x0 + x1) / 2, p[0], p[1]), (length, L / rows * 1.05, 0.03),
                       rot=(a - side * 4, 0, 0))
            # 처마 끝 흰 띠
            fp = (eave[1] + nrm[1] * 0.0, eave[2] - 0.02)
            b.cube("Trim_White", ((x0 + x1) / 2, fp[0], fp[1]), (length, 0.05, 0.12), rot=(a, 0, 0))
            if barge:  # 박공 쪽 끝막이 판
                bx = x0 + 0.025
                b.cube("Trim_White", (bx, cx[1] - nrm[1] * 0.02, cx[2] - nrm[2] * 0.02), (0.05, L, 0.16),
                       rot=(a, 0, 0))
        b.cube("Roof_Blue", ((x0 + x1) / 2, 0, zr + 0.1), (length, 0.2, 0.08))
    return f


def k_chimney(b):
    box(b, "Brick", -0.16, 0.16, -0.16, 0.16, 0, 1.0)
    box(b, "Stone_Dark", -0.2, 0.2, -0.2, 0.2, 1.0, 1.08)
    box(b, "Stone_Dark", -0.1, 0.1, -0.1, 0.1, 1.08, 1.12)


def k_steps(b):
    box(b, "Stone", -0.45, 0.45, -0.35, 0.0, 0, 0.1)
    box(b, "Stone_Dark", -0.4, 0.4, -0.18, 0.0, 0.1, 0.2)


# ---------------------------------------------------------------- 외부 소품
def k_shutters(b):
    for sx in (-1, 1):
        x = sx * 0.4
        box(b, "Shutter_Green", x - 0.1, x + 0.1, -0.11, -0.08, 0.75, 1.5)
        for k in range(6):
            z = 0.82 + k * 0.11
            box(b, "Shutter_Green", x - 0.085, x + 0.085, -0.125, -0.11, z, z + 0.04)


def k_window_box(b):
    box(b, "Wood", -0.32, 0.32, -0.26, -0.1, 0.6, 0.72)
    box(b, "Soil", -0.3, 0.3, -0.24, -0.12, 0.72, 0.73)
    cols = ("Flower_Pink", "Flower_Yellow", "Flower_Red", "Flower_Pink", "Flower_Yellow")
    for i, c in enumerate(cols):
        x = -0.24 + i * 0.12
        b.sphere("Leaf", (x, -0.18, 0.76), (0.07, 0.06, 0.05), seg=6, rings=4)
        b.sphere(c, (x + 0.02, -0.2, 0.81), 0.035, seg=6, rings=4)


def k_awning(b):
    """줄무늬 차양 1m — 벽(z 기준 바닥)에 붙일 때 원점 그대로."""
    n = 4
    for i in range(n):
        x = -0.5 + (i + 0.5) / n
        m = "Awning_Red" if i % 2 == 0 else "Cloth_White"
        b.cube(m, (x, -0.28, 1.72), (1.0 / n, 0.6, 0.03), rot=(-28, 0, 0))
        b.cube(m, (x, -0.55, 1.53), (1.0 / n, 0.03, 0.12))


def k_sign_board(b):
    box(b, "Wood_Dark", -0.45, 0.45, -0.12, -0.06, 1.62, 1.92)
    box(b, "Wood_Light", -0.4, 0.4, -0.13, -0.12, 1.66, 1.88)


def k_porch_lamp(b):
    box(b, "Metal_Dark", -0.04, 0.04, -0.1, -0.06, 1.3, 1.45)
    box(b, "Metal_Dark", -0.015, 0.015, -0.2, -0.1, 1.43, 1.46)
    b.cyl("Glass_Warm", (0, -0.2, 1.36), 0.05, 0.045, depth=0.12, seg=6)
    b.cyl("Metal_Dark", (0, -0.2, 1.44), 0.0, 0.07, depth=0.05, seg=6)


def k_mailbox(b):
    box(b, "Wood_Dark", -0.03, 0.03, -0.03, 0.03, 0, 0.8)
    box(b, "Cloth_Red", -0.12, 0.12, -0.18, 0.12, 0.8, 0.98)
    b.cyl("Cloth_Red", (0, -0.03, 0.98), 0.12, depth=0.3, rot=(90, 0, 0), seg=8,
          )
    box(b, "Metal", 0.12, 0.14, 0.0, 0.03, 0.9, 1.1)


def k_fence(b):
    for x in (-0.45, 0.45):
        box(b, "Wood", x - 0.04, x + 0.04, -0.04, 0.04, 0, 0.62)
        b.cyl("Wood", (x, 0, 0.64), 0.057, 0.0, depth=0.06, seg=4, rot=(0, 0, 45))
    for z in (0.2, 0.45):
        box(b, "Wood_Light", -0.5, 0.5, -0.02, 0.02, z, z + 0.08)


def k_gate(b):
    for i in range(5):
        x = -0.4 + i * 0.2
        box(b, "Wood_Light", x - 0.07, x + 0.07, -0.02, 0.02, 0.05, 0.62)
    box(b, "Wood", -0.47, 0.47, -0.04, -0.02, 0.2, 0.27)
    box(b, "Wood", -0.47, 0.47, -0.04, -0.02, 0.45, 0.52)
    box(b, "Wood", -0.42, 0.42, -0.04, -0.02, 0.22, 0.5, rot=(0, -32, 0))


def k_bench(b):
    for x in (-0.5, 0.5):
        box(b, "Wood_Dark", x - 0.04, x + 0.04, -0.18, 0.18, 0, 0.36)
    box(b, "Wood", -0.65, 0.65, -0.2, 0.2, 0.36, 0.42)
    box(b, "Wood", -0.65, 0.65, 0.16, 0.22, 0.42, 0.72, rot=(8, 0, 0))


def k_barrel(b):
    b.cyl("Wood", (0, 0, 0.32), 0.22, 0.22, depth=0.64, seg=10)
    b.cyl("Wood", (0, 0, 0.32), 0.25, 0.25, depth=0.3, seg=10)
    for z in (0.1, 0.32, 0.54):
        b.cyl("Metal_Dark", (0, 0, z), 0.255 if z == 0.32 else 0.235, depth=0.04, seg=10)


def k_crate(b):
    box(b, "Wood_Light", -0.25, 0.25, -0.25, 0.25, 0, 0.5)
    for s in (-1, 1):
        box(b, "Wood", -0.26, 0.26, s * 0.25 - 0.01, s * 0.25 + 0.01, 0.0, 0.06)
        box(b, "Wood", -0.26, 0.26, s * 0.25 - 0.01, s * 0.25 + 0.01, 0.44, 0.5)
        box(b, "Wood", -0.26, 0.26, s * 0.255 - 0.01, s * 0.255 + 0.01, 0.22, 0.28, rot=(0, 45, 0))


def k_flower_pot(b):
    b.cyl("Brick", (0, 0, 0.13), 0.14, 0.18, depth=0.26, seg=8)
    b.cyl("Soil", (0, 0, 0.255), 0.165, depth=0.01, seg=8)
    for i, c in enumerate(("Flower_Red", "Flower_Pink", "Flower_Yellow")):
        a = i * 2.1
        b.sphere("Leaf", (0.07 * math.cos(a), 0.07 * math.sin(a), 0.32), (0.09, 0.09, 0.07), seg=6, rings=4)
        b.sphere(c, (0.08 * math.cos(a), 0.08 * math.sin(a), 0.39), 0.045, seg=6, rings=4)


def k_onggi(b):
    """장독 (옹기 항아리) — 시골집 장독대."""
    b.sphere("Onggi", (0, 0, 0.3), (0.26, 0.26, 0.3), seg=12, rings=8, keep=lambda co: 0.03 < co.z < 0.56)
    b.cyl("Onggi", (0, 0, 0.6), 0.18, 0.2, depth=0.08, seg=12)
    b.sphere("Onggi", (0, 0, 0.64), (0.21, 0.21, 0.06), seg=12, rings=6)
    b.sphere("Onggi", (0, 0, 0.7), 0.04, seg=6, rings=4)
    b.cyl("Onggi", (0, 0, 0.03), 0.16, 0.14, depth=0.06, seg=12)


def k_woodpile(b):
    for row in range(3):
        for i in range(4 - row):
            x = -0.27 + i * 0.18 + row * 0.09
            b.cyl("Wood_Light", (x, 0, 0.08 + row * 0.15), 0.08, depth=0.6, rot=(90, 0, 0), seg=7)


def k_potted_plant(b):
    b.cyl("Cloth_White", (0, 0, 0.14), 0.13, 0.16, depth=0.28, seg=8)
    b.limb("Wood_Dark", (0, 0, 0.26), (0, 0, 0.55), 0.02)
    for i in range(6):
        a = i * 1.05
        b.sphere("Leaf", (0.12 * math.cos(a), 0.12 * math.sin(a), 0.58 + (i % 2) * 0.08), (0.12, 0.08, 0.05),
                 rot=(0, 20, math.degrees(a)), seg=6, rings=4)


# ---------------------------------------------------------------- 실내 소품
def k_table(b):
    box(b, "Wood", -0.5, 0.5, -0.35, 0.35, 0.68, 0.74)
    for sx in (-1, 1):
        for sy in (-1, 1):
            box(b, "Wood_Dark", sx * 0.43 - 0.03, sx * 0.43 + 0.03, sy * 0.28 - 0.03, sy * 0.28 + 0.03, 0, 0.68)


def k_chair(b):
    box(b, "Wood", -0.2, 0.2, -0.2, 0.2, 0.4, 0.45)
    for sx in (-1, 1):
        for sy in (-1, 1):
            box(b, "Wood_Dark", sx * 0.17 - 0.025, sx * 0.17 + 0.025, sy * 0.17 - 0.025, sy * 0.17 + 0.025, 0,
                0.4 if sy < 0 else 0.9)
    box(b, "Wood", -0.2, 0.2, 0.15, 0.2, 0.6, 0.85)


def k_bed(b):
    box(b, "Wood_Dark", -0.5, 0.5, -1.0, 1.0, 0, 0.3)
    box(b, "Wood_Dark", -0.5, 0.5, 0.95, 1.05, 0, 0.8)
    box(b, "Fabric_Cream", -0.47, 0.47, -0.97, 0.95, 0.3, 0.42)
    box(b, "Fabric_Blue", -0.49, 0.49, -0.99, 0.35, 0.42, 0.47)
    b.sphere("Cloth_White", (0, 0.68, 0.48), (0.3, 0.16, 0.07), seg=8, rings=5)


def k_wardrobe(b):
    box(b, "Wood", -0.45, 0.45, -0.28, 0.28, 0, 1.75)
    box(b, "Wood_Dark", -0.48, 0.48, -0.3, 0.3, 1.75, 1.82)
    box(b, "Wood_Light", -0.42, -0.01, -0.3, -0.28, 0.1, 1.68)
    box(b, "Wood_Light", 0.01, 0.42, -0.3, -0.28, 0.1, 1.68)
    for x in (-0.06, 0.06):
        box(b, "Gold", x - 0.015, x + 0.015, -0.33, -0.3, 0.8, 0.98)


def k_bookshelf(b):
    box(b, "Wood", -0.45, 0.45, -0.18, 0.18, 0, 0.04)
    for x in (-0.45, 0.43):
        box(b, "Wood", x, x + 0.02 if x > 0 else x + 0.04, -0.18, 0.18, 0, 1.5)
    box(b, "Wood", -0.45, 0.45, 0.15, 0.18, 0, 1.5)
    cols = ("Cloth_Red", "Cloth_Blue", "Cloth_Green", "Cloth_Yellow", "Cloth_Brown", "Cloth_Lilac")
    for r, z in enumerate((0.04, 0.39, 0.74, 1.09)):
        box(b, "Wood", -0.43, 0.43, -0.18, 0.15, z + 0.3, z + 0.33)
        x = -0.4
        for k in range(7 - r):
            w = 0.07 + ((k * 3 + r) % 3) * 0.02
            box(b, cols[(k + r) % len(cols)], x, x + w, -0.12, 0.12, z, z + 0.22 + ((k + r) % 2) * 0.05)
            x += w + 0.015


def k_rug(b):
    box(b, "Fabric_Pink", -0.8, 0.8, -0.55, 0.55, 0, 0.015)
    box(b, "Fabric_Cream", -0.65, 0.65, -0.4, 0.4, 0.015, 0.02)


def k_low_table(b):
    """밥상(좌식 상)."""
    box(b, "Wood", -0.4, 0.4, -0.3, 0.3, 0.26, 0.31)
    for sx in (-1, 1):
        for sy in (-1, 1):
            box(b, "Wood_Dark", sx * 0.34 - 0.03, sx * 0.34 + 0.03, sy * 0.24 - 0.03, sy * 0.24 + 0.03, 0, 0.26)
    b.cyl("Cloth_White", (-0.15, 0, 0.35), 0.07, 0.05, depth=0.07, seg=8)
    b.cyl("Cloth_White", (0.15, 0.05, 0.34), 0.09, 0.07, depth=0.05, seg=8)


def k_cushion(b):
    """방석."""
    b.sphere("Fabric_Blue", (0, 0, 0.05), (0.26, 0.26, 0.06), seg=8, rings=5, keep=lambda co: co.z > 0.0)
    b.sphere("Fabric_Cream", (0, 0, 0.1), 0.03, seg=6, rings=4)


def k_kitchen_counter(b):
    box(b, "Cloth_Cream", -0.5, 0.5, -0.3, 0.3, 0, 0.82)
    box(b, "Stone", -0.52, 0.52, -0.32, 0.32, 0.82, 0.86)
    box(b, "Metal", -0.4, -0.05, -0.22, 0.2, 0.8, 0.861)
    box(b, "Metal_Dark", 0.1, 0.4, -0.2, 0.2, 0.86, 0.88)
    for x in (0.18, 0.32):
        b.cyl("Rubber", (x, 0, 0.885), 0.05, depth=0.01, seg=8)
    for x in (-0.25, 0.25):
        box(b, "Cloth_White", x - 0.22, x + 0.22, -0.32, -0.3, 0.08, 0.72)
        box(b, "Metal", x - 0.05, x + 0.05, -0.35, -0.32, 0.6, 0.63)


def k_fridge(b):
    box(b, "Appliance", -0.32, 0.32, -0.3, 0.3, 0, 1.6)
    box(b, "Metal_Dark", -0.32, 0.32, -0.31, -0.3, 1.0, 1.02)
    for z0, z1 in ((0.6, 0.9), (1.15, 1.4)):
        box(b, "Metal", 0.22, 0.25, -0.35, -0.31, z0, z1)


def k_floor_lamp(b):
    b.cyl("Metal_Dark", (0, 0, 0.02), 0.15, depth=0.04, seg=8)
    b.limb("Metal_Dark", (0, 0, 0.04), (0, 0, 1.3), 0.02)
    b.cyl("Fabric_Cream", (0, 0, 1.38), 0.2, 0.12, depth=0.25, seg=8)


def k_tv_old(b):
    """브라운관 TV + 낮은 장."""
    box(b, "Wood_Dark", -0.5, 0.5, -0.25, 0.25, 0, 0.45)
    box(b, "Metal_Dark", -0.3, 0.3, -0.22, 0.25, 0.45, 0.9)
    box(b, "Rubber", -0.24, 0.16, -0.23, -0.22, 0.52, 0.84)
    for z in (0.75, 0.62):
        b.cyl("Metal", (0.23, -0.23, z), 0.025, depth=0.02, rot=(90, 0, 0), seg=6)
    b.limb("Metal", (0, 0, 0.9), (-0.15, 0.05, 1.15), 0.006)
    b.limb("Metal", (0, 0, 0.9), (0.15, 0.05, 1.15), 0.006)


STRUCTURE = {
    "foundation_1x1": k_foundation, "floor_wood_1x1": k_floor_wood,
    "wall_plain": k_wall_plain, "wall_window": k_wall_window, "wall_window_wide2": k_wall_window_wide,
    "wall_door": k_wall_door, "wall_corner": k_wall_corner, "door_wood": k_door_wood, "door_glass": k_door_glass,
    "chimney": k_chimney, "steps_stone": k_steps,
    **{f"gable_w{n}": k_gable(n) for n in SPANS},
    **{f"roof_w{n}": k_roof(n) for n in SPANS},
    **{f"roof_end_w{n}": k_roof(n, 0.2, barge=True) for n in SPANS},
}
EXTERIOR = {
    "shutters": k_shutters, "window_box": k_window_box, "awning_1m": k_awning, "sign_board": k_sign_board,
    "porch_lamp": k_porch_lamp, "mailbox": k_mailbox, "fence_1m": k_fence, "gate_1m": k_gate, "bench": k_bench,
    "barrel": k_barrel, "crate": k_crate, "flower_pot": k_flower_pot, "onggi_jar": k_onggi,
    "woodpile": k_woodpile, "potted_plant": k_potted_plant,
}
INTERIOR = {
    "table": k_table, "chair": k_chair, "bed": k_bed, "wardrobe": k_wardrobe, "bookshelf": k_bookshelf,
    "rug": k_rug, "low_table": k_low_table, "cushion": k_cushion, "kitchen_counter": k_kitchen_counter,
    "fridge": k_fridge, "floor_lamp": k_floor_lamp, "tv_old": k_tv_old,
}


# ---------------------------------------------------------------- 조립
class Kit:
    def __init__(self):
        self.base = {}
        self.cache = {}

    def build_all(self, coll):
        cats = (("Kit_Structure", STRUCTURE), ("Kit_Exterior", EXTERIOR), ("Kit_Interior", INTERIOR))
        y = 0.0
        for cname, fns in cats:
            c = collection(cname, coll)
            x, row_d = 0.0, 0.0
            for name, fn in fns.items():
                b = MeshBuilder(name)
                fn(b)
                ob = b.build(c)
                ob["kit_category"] = cname
                bpy.context.view_layer.update()
                dx, dy = ob.dimensions.x, ob.dimensions.y
                if x + dx > 26:  # 진열용 배치: 줄바꿈
                    x, y = 0.0, y - row_d - 1.0
                    row_d = 0.0
                ob.location = (x + dx / 2, y - dy / 2, 0)
                x += dx + 0.8
                row_d = max(row_d, dy)
                self.base[name] = ob
            y -= row_d + 2.5

    def mesh(self, name, remap):
        key = (name, tuple(sorted(remap.items())))
        if key not in self.cache:
            src = self.base[name].data
            used = {m.name for m in src.materials}
            rm = {k: v for k, v in remap.items() if k in used}
            if not rm:
                self.cache[key] = src
            else:
                me = src.copy()
                me.name = name + "__" + "_".join(v for v in rm.values())
                for i, m in enumerate(me.materials):
                    if m and m.name in rm:
                        me.materials[i] = mat(rm[m.name])
                self.cache[key] = me
        return self.cache[key]

    def place(self, parent, coll, name, loc, rz=0, remap=None):
        ob = bpy.data.objects.new(f"{parent.name}.{name}", self.mesh(name, remap or {}))
        coll.objects.link(ob)
        ob.parent = parent
        ob.location = loc
        ob.rotation_euler = (0, 0, math.radians(rz))
        return ob


def build_house(kit, name, w, d, loc, remap, front=None, back=None, left=None, right=None, extras=()):
    """front/back/left/right: 벽 칸마다 'plain' | 'window' | 'door' | 'wide' | None(=wide 의 둘째 칸)
    앞(-Y)·뒤 벽은 X 방향, 좌우 벽은 Y 방향. 지붕 용마루는 X 방향이라 박공은 좌우에 온다."""
    coll = collection(f"House_{name}", collection("Example_Houses"))
    root = bpy.data.objects.new(f"house_{name}", None)
    root.empty_display_type = "PLAIN_AXES"
    coll.objects.link(root)
    root.location = loc
    P = lambda n, p, rz=0: kit.place(root, coll, n, p, rz, remap)  # noqa: E731
    z = BASE_H
    for i in range(w):
        for j in range(d):
            P("foundation_1x1", (-w / 2 + 0.5 + i, -d / 2 + 0.5 + j, 0))
    piece = {"plain": "wall_plain", "window": "wall_window", "door": "wall_door", "wide": "wall_window_wide2"}

    def run(spec, n, origin, axis, rz):
        spec = spec or ["window" if k % 2 else "plain" for k in range(n)]
        for k, kind in enumerate(spec):
            if kind is None:
                continue
            off = k + (1.0 if kind == "wide" else 0.5)
            p = (origin[0] + axis[0] * off, origin[1] + axis[1] * off, z)
            P(piece[kind], p, rz)
            yield kind, p

    walls = []
    walls += [(k, p, 0) for k, p in run(front, w, (-w / 2, -d / 2), (1, 0), 0)]
    walls += [(k, p, 180) for k, p in run(back, w, (w / 2, d / 2), (-1, 0), 180)]
    walls += [(k, p, -90) for k, p in run(left, d, (-w / 2, d / 2), (0, -1), -90)]
    walls += [(k, p, 90) for k, p in run(right, d, (w / 2, -d / 2), (0, 1), 90)]
    for kind, p, rz in walls:
        r = math.radians(rz)
        if kind == "door":
            P("door_glass" if remap.get("_door") == "glass" else "door_wood", p, rz)
            P("steps_stone", (p[0] + 0.15 * math.sin(r), p[1] - 0.15 * math.cos(r), 0), rz)
            P("porch_lamp", (p[0] + 0.5 * math.cos(r), p[1] + 0.5 * math.sin(r), z), rz)
        if kind == "window" and rz in (0, 180):
            P("shutters", p, rz)
            P("window_box", p, rz)
    for sx in (-1, 1):
        for sy in (-1, 1):
            P("wall_corner", (sx * w / 2, sy * d / 2, z))
    top = z + WALL_H
    P(f"gable_w{d}", (-w / 2, 0, top), -90)
    P(f"gable_w{d}", (w / 2, 0, top), 90)
    for i in range(w):
        P(f"roof_w{d}", (-w / 2 + 0.5 + i, 0, top))
    P(f"roof_end_w{d}", (-w / 2 - 0.1, 0, top))
    P(f"roof_end_w{d}", (w / 2 + 0.1, 0, top), 180)
    for e in extras:
        n, p, *rz = e
        P(n, p, rz[0] if rz else 0)
    return root


HOUSES = [
    # 이름, 폭, 깊이, 재질 교체, 벽 구성, 추가 소품
    ("blue", 4, 3, {"Siding_White": "Siding_Cream", "Roof_Blue": "Roof_Blue", "Shutter_Green": "Shutter_Red"},
     dict(front=["window", "door", "window", "plain"]),
     [("chimney", (1.0, 0.6, 2.6)), ("mailbox", (-2.6, -2.0, 0)), ("onggi_jar", (2.6, 1.0, 0))]),
    ("orange", 4, 3, {"Roof_Blue": "Roof_Orange", "Shutter_Green": "Shutter_Blue"},
     dict(front=["plain", "door", "window", "window"]),
     [("chimney", (-1.0, 0.6, 2.6)), ("flower_pot", (-1.5, -2.0, 0)), ("woodpile", (2.5, 0.5, 0), 90)]),
    ("red", 4, 3, {"Siding_White": "Siding_Cream", "Roof_Blue": "Roof_Red"},
     dict(front=["window", "door", "plain", "window"]),
     [("chimney", (1.0, 0.6, 2.6)), ("bench", (1.0, -2.1, 0))]),
    ("green", 3, 3, {"Siding_White": "Siding_Beige", "Roof_Blue": "Roof_Green", "Shutter_Green": "Shutter_Red"},
     dict(front=["door", "window", "plain"]),
     [("chimney", (-0.6, 0.6, 2.4)), ("flower_pot", (1.9, -1.9, 0))]),
    ("shop", 5, 4, {"Siding_White": "Siding_Beige", "Roof_Blue": "Roof_Green", "_door": "glass"},
     dict(front=["plain", "wide", None, "door", "plain"]),
     [("awning_1m", (-1.0, -2.0, -0.15)), ("awning_1m", (0.0, -2.0, -0.15)), ("sign_board", (2.0, -2.0, -0.22)),
      ("crate", (-2.2, -2.5, 0)), ("barrel", (2.3, -2.5, 0))]),
    ("village_hall", 6, 4, {"Shutter_Green": "Shutter_Blue"},
     dict(front=["window", "window", "door", "plain", "window", "window"]),
     [("sign_board", (0.5, -2.0, -0.22)), ("flower_pot", (-1.0, -2.5, 0)), ("flower_pot", (1.0, -2.5, 0)),
      ("bench", (2.2, -2.8, 0))]),
    ("barn", 5, 4, {"Siding_White": "Siding_Red", "Roof_Blue": "Roof_Charcoal"},
     dict(front=["plain", "door", "plain", "door", "plain"], left=["plain", "window", "window", "plain"]),
     [("crate", (2.9, -1.5, 0)), ("barrel", (2.9, -0.6, 0)), ("woodpile", (-3.0, 0.5, 0), 90)]),
]


def main():
    reset_scene()
    kit = Kit()
    kit_c = collection("HouseKit")
    kit.build_all(kit_c)
    export_glb(list(kit.base.values()), "house_kit", animated=False)

    roots = {}
    x = 0.0
    for name, w, d, remap, walls, extras in HOUSES:
        r = build_house(kit, name, w, d, (0, 0, 0), remap, extras=extras, **walls)
        export_glb(descendants(r), f"house_{name}", animated=False)
        r.location = (x + w / 2, 40, 0)
        x += w + 3.5
        roots[name] = r

    # 미리보기
    kit_c.hide_render = True
    for n, r in roots.items():
        for c in bpy.data.collections:
            if c.name.startswith("House_"):
                c.hide_render = c.name != f"House_{n}"
        render_preview(f"house_{n}", target=(r.location.x, 40, 1.4), dist=16, ortho=8.5, res=(800, 700))
    for c in bpy.data.collections:
        if c.name.startswith("House_"):
            c.hide_render = True
    kit_c.hide_render = False
    render_preview("house_kit_pieces", target=(12, -7, 0.5), dist=60, ortho=30, res=(1600, 1300))
    for c in bpy.data.collections:
        c.hide_render = False
    remove_preview_rig()
    bpy.ops.wm.save_as_mainfile(filepath=os.path.join(ROOT, "house_kit.blend"))


main()
