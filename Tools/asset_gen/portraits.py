"""Bust portraits for the dialogue UI (visual-novel style standing CG, cropped at the chest).

Each speaking NPC gets 3 expressions: normal / happy / worried.
"""
import numpy as np
from PIL import Image

from art import Art, darker, lighter, mix, path

PW, PH = 360, 420
PSS = 3
LASH = (44, 26, 38)
OUT = (58, 38, 60)


def ln(c):
    return darker(c, 0.5, (40, 18, 44))


def sh(c, t=0.2):
    return darker(c, t)


def mirror(pts, cx=180.0):
    return [(2 * cx - x, y) for x, y in pts]


def strands(a, anchors, tips, depth=10.0):
    """Zig-zag bang edge built from smooth pointed strands: anchors are the valleys, tips the points."""
    pts = [anchors[0]]
    for i, tip in enumerate(tips):
        v0, v1 = anchors[i], anchors[i + 1]
        pts += path(v0, ((v0[0] + (tip[0] - v0[0]) * 0.35, v0[1] + depth * 0.4), (tip[0] - (tip[0] - v0[0]) * 0.15, tip[1] - depth * 0.3), tip))[1:]
        pts += path(tip, ((tip[0] + (v1[0] - tip[0]) * 0.15, tip[1] - depth * 0.3), (v1[0] - (v1[0] - tip[0]) * 0.35, v1[1] + depth * 0.4), v1))[1:]
    return pts


def head_mask(a, d):
    w = 4 if d.get('wide_face') else 0
    return a.poly(path((104 - w, 160), ((103 - w, 98), (138, 50), (180, 50)), ((222, 50), (257 + w, 98), (256 + w, 160)),
                       ((256 + w, 196), (250 + w, 222), (238 + w * 0.6, 242)), ((222, 262), (200, 276), (180, 278)),
                       ((160, 276), (138, 262), (122 - w * 0.6, 242)), ((110 - w, 222), (104 - w, 196), (104 - w, 160))))


# ---------------------------------------------------------------------------
# eyes / brows / mouth
# ---------------------------------------------------------------------------
def p_eye(a, cx, cy, o, d, expr):
    ec = d['eye']
    style = d.get('eyes', 'big')
    if style == 'smile' and expr != 'worried':
        a.stroke(path((cx - 22, cy + 6), ((cx - 12, cy - 12), (cx + 12, cy - 12), (cx + 22, cy + 6))), 4.2, LASH)
        a.stroke([(cx + o * 21, cy + 4), (cx + o * 27, cy + 1)], 2.2, LASH)
        for k in (-1, 1):
            a.stroke(path((cx + o * 24, cy + 12 + k * 4), ((cx + o * 28, cy + 13 + k * 4), (cx + o * 31, cy + 12 + k * 5), (cx + o * 33, cy + 10 + k * 6))), 1.2, darker(d['skin'], 0.3), 0.6)
        return
    big = style == 'big'
    w = 25 if big else 20
    ry = 21 if big else 15
    if style == 'smile':
        ry = 11
    outer = (cx + o * w, cy - 1)
    inner = (cx - o * w * 0.86, cy + 3)
    upper = path(outer, ((cx + o * w * 0.95, cy - ry - 3), (cx - o * w * 0.25, cy - ry - 7), inner))
    if expr == 'happy':
        lower = path(inner, ((cx - o * w * 0.4, cy + ry * 0.2), (cx + o * w * 0.5, cy + ry * 0.2), outer))
    else:
        lower = path(inner, ((cx - o * w * 0.45, cy + ry * 1.02), (cx + o * w * 0.6, cy + ry * 0.92), outer))
    white = a.poly(upper + lower[1:])
    a.paint(white, (255, 252, 248))
    irx, iry = (15.5, 20.5) if big else (12.0, 14.5)
    icx, icy = cx + o * 1.0, cy + (3 if big else 2)
    iris = a.inter(a.ellipse(icx, icy, irx, iry), white)
    a.paint_grad(iris, darker(ec, 0.6, (16, 8, 30)), lighter(ec, 0.35), a.vgrad(icy - iry * 0.8, icy + iry))
    ring = a.sub(a.ellipse(icx, icy, irx, iry), a.ellipse(icx, icy, irx - 2.2, iry - 2.2))
    a.paint(a.inter(ring, white), darker(ec, 0.55, (16, 8, 30)), 0.8)
    crescent = a.inter(a.sub(a.ellipse(icx, icy + iry * 0.35, irx * 0.75, iry * 0.45), a.ellipse(icx, icy + iry * 0.1, irx * 0.8, iry * 0.45)), white)
    a.paint(a.blur(crescent, 1.0), lighter(ec, 0.6), 0.7)
    pupil = a.inter(a.ellipse(icx, icy + 2, irx * 0.4, iry * 0.46), white)
    a.paint(pupil, darker(ec, 0.78, (8, 4, 16)))
    lid_shadow = a.inter(a.sub(white, a.shift(a.above(upper), 0, 5.5)), white)
    lid_shadow = a.inter(white, a.sub(a.shift(a.poly(upper + [(outer[0], cy - 80), (inner[0], cy - 80)]), 0, 6), a.poly(upper + [(outer[0], cy - 80), (inner[0], cy - 80)])))
    a.paint(a.blur(lid_shadow, 1.2), darker(ec, 0.5, (30, 20, 50)), 0.45)
    a.paint(a.inter(a.ellipse(icx - irx * 0.35, icy - iry * 0.38, irx * 0.36, iry * 0.3), white), (255, 255, 255))
    a.paint(a.inter(a.ellipse(icx + irx * 0.4, icy + iry * 0.42, irx * 0.16, iry * 0.12), white), (255, 255, 255), 0.95)
    lw = 4.6 if big else 3.6
    a.stroke(upper, lw, LASH)
    thick = path(outer, ((cx + o * w * 0.95, cy - ry - 3), (cx + o * w * 0.35, cy - ry - 6.5), (cx + o * w * 0.0, cy - ry - 6.2)))
    a.stroke(thick, lw + 1.8, LASH)
    wing = a.poly([(outer[0] - o * 2, outer[1] - 3), (outer[0] + o * 8, outer[1] - 8), (outer[0] + o * 2, outer[1] + 2)])
    a.paint(wing, LASH)
    crease = path((cx + o * w * 0.9, cy - ry - 8), ((cx + o * w * 0.6, cy - ry - 12), (cx - o * w * 0.1, cy - ry - 14), (cx - o * w * 0.5, cy - ry - 10)))
    a.stroke(crease, 1.3, darker(d['skin'], 0.35), 0.55)
    low_part = lower[len(lower) // 3:]
    a.stroke(low_part, 1.4, (150, 96, 96), 0.75)
    if not big:
        a.stroke(path((cx - 12, cy + ry + 7), ((cx - 4, cy + ry + 10), (cx + 4, cy + ry + 10), (cx + 12, cy + ry + 7))), 1.1, darker(d['skin'], 0.3), 0.5)


def p_brows(a, d, expr, alpha=0.92):
    bc = d.get('brow_col', darker(d['hair'], 0.35, (40, 20, 30)))
    thick = 5.0 if d.get('thick_brows') else 3.2
    for o, cx in ((-1, 143), (1, 217)):
        oy = d.get('brow_y', 146)
        outer = (cx + o * 26, oy + 6)
        inner = (cx - o * 20, oy - 1)
        if expr == 'worried':
            inner = (inner[0], inner[1] - 9)
            outer = (outer[0], outer[1] + 3)
        elif expr == 'happy':
            inner = (inner[0], inner[1] - 3)
            outer = (outer[0], outer[1] - 3)
        mid = ((outer[0] + inner[0]) / 2, min(outer[1], inner[1]) - (4 if expr != 'worried' else 1))
        pts = path(outer, (mid, mid, inner))
        a.stroke(pts, thick, bc, alpha)
        a.stroke(pts[len(pts) // 2:], thick + 1.5, bc, alpha)


def p_mouth(a, d, expr):
    cx, cy = 180, 247
    lipc = (150, 66, 72)
    if expr == 'happy':
        m = a.poly(path((cx - 17, cy - 3), ((cx - 6, cy + 1), (cx + 6, cy + 1), (cx + 17, cy - 3)), ((cx + 13, cy + 13), (cx - 13, cy + 13), (cx - 17, cy - 3))))
        a.paint(m, (156, 60, 72))
        a.paint(a.inter(a.ellipse(cx, cy + 12, 10, 6), m), (234, 124, 128))
        a.paint(a.inter(a.rect(cx - 14, cy - 5, cx + 14, cy + 1.5), m), (255, 250, 246), 0.95)
        a.paint(a.sub(m, a.erode(m, 1.1)), (110, 40, 52))
    elif expr == 'worried':
        a.stroke(path((cx - 11, cy + 3), ((cx - 5, cy - 2), (cx + 3, cy + 4), (cx + 11, cy + 0))), 2.4, lipc)
    else:
        a.stroke(path((cx - 11, cy), ((cx - 5, cy + 4.5), (cx + 5, cy + 4.5), (cx + 11, cy))), 2.4, lipc)
    a.stroke(path((cx - 5, cy + 12), ((cx - 2, cy + 13), (cx + 2, cy + 13), (cx + 5, cy + 12))), 1.2, darker(d['skin'], 0.25), 0.4)


def p_face(a, d, expr, head):
    skin = d['skin']
    p_eye(a, 143, 190, -1, d, expr)
    p_eye(a, 217, 190, 1, d, expr)
    a.stroke([(185, 212), (187, 226)], 2.2, darker(skin, 0.32), 0.55)
    a.paint(a.ellipse(183, 227, 3, 1.6), darker(skin, 0.3), 0.4)
    p_mouth(a, d, expr)
    bl = 0.34 if expr == 'happy' else 0.22
    for bx in (124, 236):
        a.paint(a.blur(a.ellipse(bx, 226, 21, 9), 3.0), (255, 120, 120), bl)
        if expr == 'happy':
            for k in range(3):
                x = bx - 8 + k * 7
                a.stroke([(x, 230), (x + 4, 222)], 1.3, (230, 110, 110), 0.6)
    if 'wrinkles' in d.get('extras', []):
        wc = darker(skin, 0.3)
        for o in (-1, 1):
            a.stroke(path((180 + o * 32, 232), ((180 + o * 38, 240), (180 + o * 37, 252), (180 + o * 30, 262))), 1.6, wc, 0.55)
            for k in range(2):
                a.stroke([(180 + o * 49, 188 + k * 7), (180 + o * 57, 186 + k * 9)], 1.2, wc, 0.5)
        if d.get('hair_style') == 'grey_short':
            for y in (96, 106):
                a.stroke(path((150, y + 3), ((165, y - 1), (195, y - 1), (210, y + 3))), 1.3, wc, 0.35)
    if expr == 'worried':
        drop = a.poly(path((268, 138), ((276, 150), (282, 160), (278, 168)), ((274, 176), (262, 174), (262, 164)), ((262, 156), (265, 148), (268, 138))))
        a.paint(drop, (170, 220, 250))
        a.paint(a.sub(drop, a.erode(drop, 1.2)), (80, 140, 200))
        a.paint(a.ellipse(267, 164, 2.4, 4), (255, 255, 255))


def glasses(a):
    gc = (140, 100, 54)
    for cx in (143, 217):
        lens = a.rrect(cx - 30, 168, cx + 30, 214, 16)
        a.paint(lens, (220, 236, 255), 0.16)
        a.paint(a.sub(lens, a.erode(lens, 2.4)), gc)
        a.paint(a.inter(a.poly([(cx - 20, 170), (cx - 8, 170), (cx - 22, 212), (cx - 30, 212)]), lens), (255, 255, 255), 0.18)
    a.stroke(path((173, 186), ((177, 181), (183, 181), (187, 186))), 2.4, gc)
    a.stroke([(113, 184), (104, 182)], 2.4, gc)
    a.stroke([(247, 184), (256, 182)], 2.4, gc)


# ---------------------------------------------------------------------------
# hair
# ---------------------------------------------------------------------------
def hair_shapes(a, d):
    st = d['hair_style']
    if st == 'long':
        cap = a.poly(path((90, 215), ((80, 120), (118, 40), (182, 38)), ((248, 40), (284, 118), (272, 215))))
        back = a.poly(path((96, 130), ((74, 200), (70, 300), (60, 420)), (300, 420), ((290, 300), (286, 200), (264, 130))))
        anchors = [(96, 152), (116, 112), (150, 94), (186, 90), (222, 100), (250, 124), (266, 152)]
        tips = [(104, 198), (136, 160), (170, 156), (204, 158), (236, 166), (262, 202)]
        bang = strands(a, anchors, tips, 18)
        fringe = a.inter(cap, a.above([(40, 150)] + bang + [(320, 150)]))
        lockL = a.poly(path((100, 150), ((92, 220), (96, 300), (80, 400)), ((96, 380), (112, 330), (118, 290)),
                            ((124, 250), (120, 196), (118, 160))))
        lockR = a.poly(mirror(path((100, 150), ((92, 220), (96, 300), (80, 400)), ((96, 380), (112, 330), (118, 290)),
                                   ((124, 250), (120, 196), (118, 160)))))
        return dict(back=a.union(back, cap), front=a.union(fringe, lockL, lockR))
    if st == 'grey_short':
        # Short neat grey hair: covers the crown down to a wavy hairline, plus trimmed sides above the ears.
        head = head_mask(a, d)
        top = a.inter(a.dilate(head, 7), a.above([(70, 126), (104, 112), (132, 100), (158, 95), (180, 99),
                                                   (202, 95), (228, 100), (256, 112), (290, 126)]))
        side = [(90, 112), (116, 108), (114, 150), (110, 190), (100, 196), (92, 160)]
        front = a.union(top, a.poly(side), a.poly(mirror(side)))
        return dict(back=a.dilate(front, 1.0), front=front)
    if st == 'perm':
        parts = [a.ellipse(180, 100, 88, 58)]
        for k in range(15):
            ang = np.pi * (1.12 - k * 1.24 / 14)
            parts.append(a.ellipse(180 + np.cos(ang) * 90, 124 - np.sin(ang) * 72, 26, 26))
        parts.append(a.ellipse(100, 168, 18, 20))
        parts.append(a.ellipse(260, 168, 18, 20))
        mass = a.union(*parts)
        curls = a.union(*[a.ellipse(x, 118 + (6 if i in (0, 5) else 0), 15, 14) for i, x in enumerate(np.linspace(122, 238, 6))])
        front = a.union(a.inter(mass, a.above([(60, 150), (110, 118), (180, 106), (250, 118), (300, 150)])), curls)
        return dict(back=mass, front=front)
    if st == 'straw':
        cap = a.poly(path((100, 200), ((92, 130), (126, 70), (180, 70)), ((234, 70), (268, 130), (260, 200))))
        anchors = [(104, 150), (132, 128), (160, 124), (190, 124), (222, 128), (254, 150)]
        tips = [(112, 172), (146, 150), (176, 146), (206, 150), (246, 172)]
        front = a.union(a.inter(cap, a.above([(60, 150)] + strands(a, anchors, tips, 8) + [(300, 150)])),
                        a.poly([(100, 150), (114, 150), (116, 214), (104, 206)]), a.poly(mirror([(100, 150), (114, 150), (116, 214), (104, 206)])))
        return dict(back=cap, front=front)
    raise ValueError(st)


def paint_hair(a, d, m, back=False):
    hc = d['hair']
    col = darker(hc, 0.12) if back else hc
    a.part(m, col, shade=darker(hc, 0.3), shade_off=7, line=ln(hc), lw=2.2)
    if back:
        return
    # soft inner shading near the face edge and the jagged anime shine band
    inner = a.sub(m, a.shift(m, 0, -10))
    a.paint(a.blur(inner, 3), darker(hc, 0.25), 0.35)
    # Smooth "angel ring" crescent across the crown with a few notches cut up from its lower edge.
    band = a.sub(a.ellipse(176, 116, 80, 56), a.ellipse(178, 130, 76, 54))
    band = a.inter(band, a.poly([(104, 40), (250, 40), (250, 120), (104, 120)]))
    notches = a.union(*[a.poly([(x - 5, 124), (x + 5, 124), (x + 1, 72 + (k % 2) * 6)]) for k, x in enumerate(range(122, 246, 18))])
    band = a.sub(band, notches)
    a.paint(a.inter(a.blur(band, 1.0), a.erode(m, 3)), lighter(hc, 0.42), 0.55)
    if d['hair_style'] == 'perm':
        rng = np.random.default_rng(11)
        curls = a.empty()
        for _ in range(70):
            x, y = rng.uniform(96, 264), rng.uniform(46, 210)
            curls = np.maximum(curls, a.sub(a.ellipse(x, y, 10, 9), a.ellipse(x + 2.5, y - 2, 8, 7)))
        a.paint(a.inter(curls, a.erode(m, 2)), darker(hc, 0.28), 0.65)
        hl = a.empty()
        for _ in range(40):
            x, y = rng.uniform(100, 250), rng.uniform(50, 150)
            hl = np.maximum(hl, a.sub(a.ellipse(x, y, 7, 6), a.ellipse(x - 2, y + 2, 6, 5)))
        a.paint(a.inter(hl, a.erode(m, 2)), lighter(hc, 0.4), 0.6)
    else:
        for x0, x1, y0 in ((150, 132, 120), (182, 176, 110), (212, 224, 118)):
            a.stroke(path((x0, y0), ((x0 - 2, y0 + 20), (x1, y0 + 34), (x1 - 2, y0 + 48))), 1.4, darker(hc, 0.3), 0.45, clip=m)


# ---------------------------------------------------------------------------
# clothes
# ---------------------------------------------------------------------------
def body(a, d):
    skin = d['skin']
    shoulders = a.poly(path((30, 420), ((34, 372), (52, 336), (100, 318)), ((130, 308), (150, 300), (160, 290)),
                            (200, 290), ((210, 300), (230, 308), (260, 318)), ((308, 336), (326, 372), (330, 420))))
    neck = a.poly([(156, 246), (204, 246), (208, 318), (152, 318)])
    a.part(neck, sh(skin, 0.12), line=ln(skin), lw=1.6)
    st = d['outfit']
    top = d['top']
    if st == 'vest':
        shirt = d['inner']
        a.part(shoulders, shirt, shade=sh(shirt), shade_off=10, hi=lighter(shirt, 0.3), hi_off=5, line=ln(shirt), lw=2)
        vest = a.sub(shoulders, a.poly([(150, 290), (210, 290), (180, 400)]))
        vest = a.inter(vest, a.sub(a.rect(0, 0, 360, 420), a.union(a.poly([(0, 330), (70, 330), (60, 420), (0, 420)]),
                                                                     a.poly(mirror([(0, 330), (70, 330), (60, 420), (0, 420)])))))
        a.part(vest, top, shade=sh(top), shade_off=9, hi=lighter(top, 0.2), hi_off=4, line=ln(top), lw=2)
        for y in range(330, 420, 9):
            a.stroke([(80, y), (150, y + 6)], 1.2, darker(top, 0.15), 0.35, clip=vest)
            a.stroke([(210, y + 6), (280, y)], 1.2, darker(top, 0.15), 0.35, clip=vest)
        collar = a.union(a.poly([(156, 290), (180, 316), (170, 330), (146, 300)]), a.poly(mirror([(156, 290), (180, 316), (170, 330), (146, 300)])))
        a.part(collar, lighter(shirt, 0.2), shade=sh(shirt), shade_off=3, line=ln(shirt), lw=1.6)
        tie = a.poly([(172, 318), (188, 318), (194, 400), (180, 420), (166, 400)])
        a.part(tie, (150, 58, 60), shade=sh((150, 58, 60)), shade_off=4, line=ln((150, 58, 60)), lw=1.6)
        for y in (360, 392):
            a.paint(a.ellipse(206, y, 3, 3), (200, 170, 110))
    elif st == 'apron':
        shirt = top
        a.part(shoulders, shirt, shade=sh(shirt), shade_off=10, hi=lighter(shirt, 0.3), hi_off=5, line=ln(shirt), lw=2)
        collar = a.union(a.poly(path((150, 292), ((150, 312), (164, 324), (180, 324)), (180, 306))),
                         a.poly(mirror(path((150, 292), ((150, 312), (164, 324), (180, 324)), (180, 306)))))
        a.part(collar, (255, 252, 246), shade=sh(shirt), shade_off=3, line=ln(shirt), lw=1.6)
        apc = d['apron']
        bib = a.poly([(120, 352), (240, 352), (246, 420), (114, 420)])
        a.part(bib, apc, shade=sh(apc), shade_off=8, hi=lighter(apc, 0.2), hi_off=4, line=ln(apc), lw=2)
        for x0, x1 in ((126, 150), (234, 210)):
            a.stroke([(x0, 354), (x1, 296)], 9, apc)
            a.stroke([(x0, 354), (x1, 296)], 1.5, ln(apc), 0.7)
        a.part(a.rrect(150, 380, 210, 420, 6), darker(apc, 0.1), line=ln(apc), lw=1.6)
        tag = a.rrect(206, 360, 232, 374, 3)
        a.part(tag, (250, 244, 226), line=ln(apc), lw=1.2)
    elif st == 'overalls':
        shirt = d['inner']
        a.part(shoulders, shirt, shade=sh(shirt), shade_off=10, hi=lighter(shirt, 0.3), hi_off=5, line=ln(shirt), lw=2)
        for x in (110, 250):
            a.stroke([(x - 30, 330), (x + 30, 318)], 1.2, darker(shirt, 0.25), 0.4)
        oc = top
        bib = a.poly([(126, 372), (234, 372), (238, 420), (122, 420)])
        a.part(bib, oc, shade=sh(oc), shade_off=8, hi=lighter(oc, 0.2), hi_off=4, line=ln(oc), lw=2)
        for x0, x1 in ((134, 118), (226, 242)):
            a.stroke([(x0, 376), (x1, 310)], 13, oc)
            a.stroke([(x0, 376), (x1, 310)], 1.5, ln(oc), 0.6)
            a.paint(a.ellipse(x0, 376, 6, 6), (224, 196, 120))
        a.stroke([(140, 400), (220, 400)], 1.2, darker(oc, 0.3), 0.6, clip=bib)
    elif st == 'blouse':
        a.part(shoulders, top, shade=sh(top), shade_off=10, hi=lighter(top, 0.3), hi_off=5, line=ln(top), lw=2)
        rng = np.random.default_rng(4)
        flowers = a.empty()
        for y in range(318, 430, 22):
            for x in range(40, 340, 24):
                xx, yy = x + rng.uniform(-6, 6) + (12 if (y // 22) % 2 else 0), y + rng.uniform(-4, 4)
                for k in range(5):
                    ang = k * 2 * np.pi / 5
                    flowers = np.maximum(flowers, a.ellipse(xx + np.cos(ang) * 3.4, yy + np.sin(ang) * 3.4, 2.6, 2.6))
        a.paint(a.inter(flowers, shoulders), lighter(top, 0.55), 0.85)
        collar = a.union(a.poly(path((148, 292), ((140, 310), (150, 330), (180, 330)), (180, 308))),
                         a.poly(mirror(path((148, 292), ((140, 310), (150, 330), (180, 330)), (180, 308)))))
        a.part(collar, (252, 246, 240), shade=sh((252, 246, 240)), shade_off=3, line=ln(top), lw=1.6)
        for y in (345, 372, 399):
            a.paint(a.ellipse(180, y, 3.2, 3.2), (250, 248, 244))
    if 'towel' in d.get('extras', []):
        t = (246, 244, 236)
        band = a.poly(path((118, 312), ((140, 282), (220, 282), (242, 312)), (236, 334), ((212, 310), (148, 310), (124, 334))))
        a.part(band, t, shade=sh(t), shade_off=5, line=ln(t), lw=1.6)
        for x in (150, 208):
            end = a.rrect(x - 13, 318, x + 13, 400, 6)
            a.part(end, t, shade=sh(t), shade_off=4, line=ln(t), lw=1.6)
            a.stroke([(x - 11, 388), (x + 11, 388)], 1.5, (120, 160, 200), 0.8)
    if 'pearls' in d.get('extras', []):
        for k in range(15):
            t = k / 14
            x = 146 + t * 68
            y = 300 + np.sin(t * np.pi) * 26
            a.part(a.ellipse(x, y, 3.6, 3.6), (250, 246, 238), shade=(210, 200, 200), shade_off=1.5, line=(170, 160, 160), lw=0.8)


def straw_hat(a):
    c = (238, 206, 132)
    brim = a.ellipse(180, 104, 156, 44)
    a.part(brim, c, shade=sh(c), shade_off=8, hi=lighter(c, 0.25), hi_off=4, line=ln(c), lw=2.2)
    for r in (140, 118, 96):
        ring = a.sub(a.ellipse(180, 104, r, r * 0.28), a.ellipse(180, 104, r - 1.6, r * 0.28 - 1.6))
        a.paint(a.inter(ring, brim), darker(c, 0.3), 0.5)
    crown = a.union(a.inter(a.ellipse(180, 76, 78, 58), a.above([(0, 96), (360, 96)])), a.ellipse(180, 94, 78, 20))
    a.part(crown, c, shade=sh(c), shade_off=9, hi=lighter(c, 0.3), hi_off=4, line=ln(c), lw=2.2)
    band = a.inter(crown, a.sub(a.above([(0, 104), (360, 104)]), a.above([(0, 80), (360, 80)])))
    a.part(band, (190, 62, 52), shade=sh((190, 62, 52)), shade_off=4)
    for x in range(112, 250, 10):
        a.stroke([(x, 44), (x + 3, 94)], 0.9, darker(c, 0.2), 0.3, clip=crown)


def draw_portrait(d, expr):
    a = Art(PW, PH, PSS)
    skin = d['skin']
    hs = hair_shapes(a, d)
    if d['hair_style'] != 'straw':
        paint_hair(a, d, hs['back'], back=True)
    body(a, d)
    for ex in (104, 256):
        ear = a.ellipse(ex, 198, 11, 18)
        a.part(ear, skin, shade=sh(skin), shade_off=4, line=ln(skin), lw=1.6)
        a.stroke(path((ex, 188), ((ex - 3, 196), (ex + 2, 204), (ex, 208))), 1.3, darker(skin, 0.3), 0.6)
    if 'pearls' in d.get('extras', []):
        for ex in (104, 256):
            a.part(a.ellipse(ex, 216, 5, 5), (250, 246, 238), shade=(210, 200, 200), shade_off=1.5, line=(170, 160, 160), lw=0.8)
    head = head_mask(a, d)
    a.part(head, skin, shade=sh(skin, 0.16), shade_off=9, hi=lighter(skin, 0.3), hi_off=5, line=ln(skin), lw=2.0)
    chin_shadow = a.inter(a.sub(a.shift(head, 0, 10), head), a.poly([(150, 240), (210, 240), (210, 320), (150, 320)]))
    a.paint(a.blur(chin_shadow, 2), darker(skin, 0.3), 0.55)
    if 'stubble' in d.get('extras', []):
        rng = np.random.default_rng(2)
        dots = a.empty()
        for _ in range(90):
            x, y = rng.uniform(132, 228), rng.uniform(236, 272)
            dots = np.maximum(dots, a.ellipse(x, y, 0.9, 0.9))
        a.paint(a.inter(dots, a.erode(head, 3)), darker(skin, 0.4), 0.45)
    p_face(a, d, expr, head)
    front = hs['front']
    hair_shadow = a.inter(a.sub(a.shift(front, 2, 9), front), head)
    a.paint(a.blur(hair_shadow, 1.5), darker(skin, 0.3), 0.6)
    paint_hair(a, d, front)
    if d['hair_style'] in ('grey_short', 'perm') or d.get('brows_over'):
        p_brows(a, d, expr)
    else:
        # Brows show faintly through the bangs, the usual anime convention.
        p_brows(a, d, expr, alpha=0.42)
    if 'mustache' in d.get('extras', []):
        mc = d['hair']
        m = a.union(a.poly(path((180, 234), ((168, 228), (150, 230), (144, 244)), ((158, 240), (170, 242), (180, 238)))),
                    a.poly(mirror(path((180, 234), ((168, 228), (150, 230), (144, 244)), ((158, 240), (170, 242), (180, 238))))))
        a.part(m, mc, shade=sh(mc, 0.3), shade_off=3, line=ln(mc), lw=1.6)
    if 'glasses' in d.get('extras', []):
        glasses(a)
    if d['hair_style'] == 'long':
        cm = a.rrect(226, 118, 252, 130, 4)
        a.part(cm, (226, 186, 80), shade=sh((226, 186, 80)), shade_off=2, hi=(255, 240, 180), hi_off=1.5, line=ln((226, 186, 80)), lw=1.4)
    if d.get('hat') == 'straw':
        hat_shadow = a.inter(head, a.sub(a.above([(0, 150), (180, 162), (360, 150)]), a.above([(0, 80), (360, 80)])))
        a.paint(a.blur(hat_shadow, 6), darker(skin, 0.35), 0.45)
        straw_hat(a)
    a.outline(2.6, OUT)
    return a.image()


PORTRAIT_CAST = {
    'elder': dict(skin=(246, 214, 190), hair=(200, 198, 204), hair_style='grey_short', eye=(96, 72, 58), eyes='soft',
                  outfit='vest', top=(146, 104, 72), inner=(222, 232, 242), thick_brows=True, brow_col=(170, 168, 176),
                  brow_y=140, extras=['glasses', 'mustache', 'wrinkles'], wide_face=True),
    'sohee': dict(skin=(253, 230, 214), hair=(132, 78, 58), hair_style='long', eye=(128, 80, 56), eyes='big',
                  outfit='apron', top=(248, 240, 226), apron=(98, 152, 116)),
    'deokbae': dict(skin=(228, 184, 146), hair=(48, 42, 46), hair_style='straw', hat='straw', eye=(76, 58, 50), eyes='soft',
                    outfit='overalls', top=(74, 104, 146), inner=(206, 196, 172), thick_brows=True, brow_y=144,
                    extras=['towel', 'stubble'], wide_face=True),
    'sunja': dict(skin=(244, 212, 188), hair=(192, 186, 200), hair_style='perm', eye=(90, 70, 60), eyes='smile',
                  outfit='blouse', top=(234, 150, 172), brow_col=(160, 150, 160), brow_y=150, extras=['wrinkles', 'pearls']),
}
EXPRESSIONS = ('normal', 'happy', 'worried')


def portrait_sprite(name, expr):
    return draw_portrait(PORTRAIT_CAST[name], expr), (PW / 2, PH), (0, 0)


TASKS = [(f'{n}_{e}', 'portrait_sprite', (n, e)) for n in PORTRAIT_CAST for e in EXPRESSIONS]


if __name__ == '__main__':
    import sys
    from art import checker_bg
    names = sys.argv[1:] or list(PORTRAIT_CAST)
    sheet = Image.new('RGBA', (PW * 3, PH * len(names)), (0, 0, 0, 0))
    for r, n in enumerate(names):
        for c, e in enumerate(EXPRESSIONS):
            sheet.alpha_composite(draw_portrait(PORTRAIT_CAST[n], e), (c * PW, r * PH))
    checker_bg(sheet, (60, 64, 84), (54, 58, 76), 16).save('preview_portraits.png')
    print('ok')
