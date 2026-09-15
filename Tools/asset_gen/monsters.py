"""Monster sprite frames and item icons for the hunting field (level 1).

Monsters face left in their base drawing; the game mirrors them for right.
Every task returns (image, (anchor_x, anchor_y), (0, 0)); the anchor is the ground contact point.
"""
import numpy as np
from PIL import Image

from art import Art, darker, lighter, mix, path

OUTLINE = (44, 30, 48)
EYE = (34, 24, 36)


def ln(c):
    return darker(c, 0.55, (30, 14, 36))


def sh(c, t=0.24):
    return darker(c, t)


def inbetween(poses, cyclic=True):
    """Double a pose list by inserting linearly interpolated in-between poses.
    Poses are tuples or dicts of numbers / number tuples; discrete fields ('face') keep the earlier value."""
    def lerp(p, q):
        if isinstance(p, dict):
            return {k: (p[k] if k == 'face' else lerp(p[k], q[k])) for k in p}
        if isinstance(p, (tuple, list)):
            return tuple(lerp(x, y) if i < 2 or not isinstance(p, tuple) or len(p) != 3 else x
                         for i, (x, y) in enumerate(zip(p, q)))
        return (p + q) / 2
    out = []
    n = len(poses)
    for i in range(n if cyclic else n - 1):
        out.append(poses[i])
        out.append(lerp(poses[i], poses[(i + 1) % n]))
    if not cyclic:
        out.append(poses[-1])
    return out


# ---------------------------------------------------------------------------
# slime
# ---------------------------------------------------------------------------
SLIME_POSES = {
    'idle': [(1.0, 1.0, 0), (1.04, 0.96, 0), (1.0, 1.0, 0), (0.97, 1.03, 0)],
    'move': [(1.14, 0.86, 0), (0.86, 1.18, 0), (0.94, 1.08, 0), (1.2, 0.82, 0)],
    'attack': [(1.28, 0.72, 1), (0.84, 1.22, 1)],
    'hurt': [(1.1, 0.9, 2)],
}
SLIME_POSES['idle'] = inbetween(SLIME_POSES['idle'])
SLIME_POSES['move'] = inbetween(SLIME_POSES['move'])


def slime(kind, frame, scale=1.0):
    base, crown = ((104, 196, 96), False) if kind == 'slime' else ((110, 150, 236), True)
    sx, sy, face = SLIME_POSES[frame[0]][frame[1]]
    s = scale
    W, H = int(84 * s), int((84 if crown else 70) * s)
    a = Art(W, H)
    cx, by = W / 2, H - 6 * s
    rx = 27 * s * sx
    h = 33 * s * sy
    body = a.poly(path((cx - rx, by - 3 * s),
                       ((cx - rx * 1.05, by - h * 0.55), (cx - rx * 0.62, by - h), (cx, by - h)),
                       ((cx + rx * 0.62, by - h), (cx + rx * 1.05, by - h * 0.55), (cx + rx, by - 3 * s)),
                       ((cx + rx * 0.7, by + 2 * s), (cx - rx * 0.7, by + 2 * s), (cx - rx, by - 3 * s))))
    dark = darker(base, 0.34, (20, 40, 60))
    a.paint_grad(body, lighter(base, 0.28), dark, a.vgrad(by - h, by + 2 * s), alpha=0.96)
    core = a.inter(a.ellipse(cx + rx * 0.15, by - h * 0.25, rx * 0.72, h * 0.34), body)
    a.paint(a.blur(core, 3 * s), darker(base, 0.2), 0.45)
    rim = a.sub(body, a.shift(body, -3.2 * s, 0))
    a.paint(a.blur(rim, 1.2 * s), lighter(base, 0.5), 0.5)
    shade = a.sub(body, a.shift(body, 3 * s, -3 * s))
    a.paint(a.blur(shade, 1.5 * s), dark, 0.5)
    rng = np.random.default_rng(3 if kind == 'slime' else 5)
    for _ in range(3):
        bx_, by_ = cx + rng.uniform(0.1, 0.55) * rx, by - rng.uniform(0.12, 0.35) * h
        r = rng.uniform(1.2, 2.2) * s
        a.paint(a.inter(a.ellipse(bx_, by_, r, r), body), lighter(base, 0.5), 0.35)
    hl = a.inter(a.ellipse(cx - rx * 0.42, by - h * 0.74, rx * 0.26, h * 0.13), body)
    a.paint(a.blur(hl, 0.6 * s), (255, 255, 255), 0.85)
    a.paint(a.inter(a.ellipse(cx - rx * 0.12, by - h * 0.86, rx * 0.07, h * 0.05), body), (255, 255, 255), 0.9)

    ey = by - h * 0.44
    ex = rx * 0.34
    if face == 2:
        for o in (-1, 1):
            x0 = cx + o * ex
            a.stroke([(x0 - 3.2 * s * o, ey - 3 * s), (x0 + 2.2 * s * o, ey), (x0 - 3.2 * s * o, ey + 3 * s)], 1.8 * s, EYE)
        mouth = a.ellipse(cx, ey + 7 * s, 3.6 * s, 3 * s)
        a.paint(mouth, (90, 30, 40))
    else:
        for o in (-1, 1):
            x0 = cx + o * ex
            e = a.ellipse(x0, ey, 3.3 * s, 4.6 * s)
            a.paint(e, EYE)
            a.paint(a.ellipse(x0 - 1.1 * s, ey - 1.7 * s, 1.3 * s, 1.5 * s), (255, 255, 255))
            a.paint(a.ellipse(x0 + 1.0 * s, ey + 1.8 * s, 0.6 * s, 0.6 * s), (255, 255, 255), 0.8)
            if face == 1:
                a.stroke([(x0 - o * 5 * s, ey - 7.5 * s), (x0 + o * 2.5 * s, ey - 5 * s)], 1.6 * s, EYE)
        for o in (-1, 1):
            a.paint(a.blur(a.ellipse(cx + o * ex * 1.75, ey + 5 * s, 3.8 * s, 1.9 * s), 0.8 * s), (255, 120, 140), 0.45)
        if face == 1:
            a.stroke([(cx - 3.5 * s, ey + 6.5 * s), (cx + 3.5 * s, ey + 6.5 * s)], 1.5 * s, EYE)
        else:
            a.stroke(path((cx - 3.2 * s, ey + 5.2 * s), ((cx - 1.4 * s, ey + 7.4 * s), (cx + 1.4 * s, ey + 7.4 * s), (cx + 3.2 * s, ey + 5.2 * s))), 1.4 * s, EYE)
    a.paint(a.sub(body, a.erode(body, 0.9 * s)), ln(base))
    if crown:
        gold = (246, 200, 84)
        top = by - h + 2 * s
        pts = [(cx - 14 * s, top), (cx - 16 * s, top - 14 * s), (cx - 8 * s, top - 7 * s), (cx, top - 18 * s),
               (cx + 8 * s, top - 7 * s), (cx + 16 * s, top - 14 * s), (cx + 14 * s, top)]
        cm = a.poly(pts)
        a.part(cm, gold, shade=sh(gold), shade_off=2 * s, hi=lighter(gold, 0.45), hi_off=1.2 * s, line=ln(gold), lw=0.9 * s)
        a.part(a.rrect(cx - 14.5 * s, top - 3.5 * s, cx + 14.5 * s, top + 1.5 * s, 1.5 * s), darker(gold, 0.1), line=ln(gold), lw=0.8 * s)
        for gx, col in ((-8, (230, 70, 90)), (0, (80, 170, 240)), (8, (230, 70, 90))):
            a.part(a.ellipse(cx + gx * s, top - 1 * s, 1.9 * s, 1.9 * s), col, hi=(255, 255, 255), hi_off=0.6 * s)
        for k, (px, py) in enumerate([(cx - 16 * s, top - 14 * s), (cx, top - 18 * s), (cx + 16 * s, top - 14 * s)]):
            a.part(a.ellipse(px, py, 2.0 * s, 2.0 * s), gold, hi=(255, 250, 220), hi_off=0.7 * s, line=ln(gold), lw=0.6 * s)
    a.outline(1.0 * s, OUTLINE)
    return a.image(), (cx, by), (0, 0)


# ---------------------------------------------------------------------------
# walking mushroom
# ---------------------------------------------------------------------------
MUSH_POSES = {
    'idle': [dict(bob=0, fl=0, fr=0, tilt=0, face=0), dict(bob=1, fl=0, fr=0, tilt=0, face=0)],
    'move': [dict(bob=-1, fl=3, fr=-2, tilt=-3, face=0), dict(bob=0, fl=0, fr=0, tilt=0, face=0),
             dict(bob=-1, fl=-2, fr=3, tilt=3, face=0), dict(bob=0, fl=0, fr=0, tilt=0, face=0)],
    'attack': [dict(bob=1, fl=-2, fr=2, tilt=-14, face=1), dict(bob=-2, fl=3, fr=-3, tilt=18, face=1)],
    'hurt': [dict(bob=1, fl=0, fr=0, tilt=-8, face=2)],
}
MUSH_POSES['idle'] = inbetween(MUSH_POSES['idle'])
MUSH_POSES['move'] = inbetween(MUSH_POSES['move'])


def mushroom(frame):
    p = MUSH_POSES[frame[0]][frame[1]]
    W, H = 84, 96
    a = Art(W, H)
    cx, by = 42, 90
    b = p['bob']
    stem = (244, 230, 204)
    cap = (216, 72, 62)
    for fx, off, far in ((cx + 7, p['fr'], True), (cx - 7, p['fl'], False)):
        foot = a.ellipse(fx - off, by - 2, 6.5, 3.8)
        c = (150, 104, 72) if not far else (122, 84, 60)
        a.part(foot, c, shade=sh(c), shade_off=1.2, line=ln(c), lw=0.8)
    body = a.rrect(cx - 15, by - 34 + b, cx + 15, by - 3, 11)
    a.part(body, stem, shade=sh(stem, 0.2), shade_off=4, hi=lighter(stem, 0.4), hi_off=1.5, line=ln(stem), lw=0.9)
    for o, ang in ((-1, 0.4), (1, -0.4)):
        arm = a.line([(cx + o * 13, by - 22 + b), (cx + o * 19, by - 15 + b + o * 2)], 4.4)
        a.part(arm, stem, shade=sh(stem), shade_off=1, line=ln(stem), lw=0.7)
    ey = by - 21 + b
    if p['face'] == 2:
        for x0 in (cx - 9, cx + 1):
            a.stroke([(x0 - 2.5, ey - 2.5), (x0 + 2.5, ey + 2.5)], 1.6, EYE)
            a.stroke([(x0 - 2.5, ey + 2.5), (x0 + 2.5, ey - 2.5)], 1.6, EYE)
        a.paint(a.ellipse(cx - 4, ey + 7, 3, 2.4), (100, 36, 40))
    else:
        for x0 in (cx - 9, cx + 1):
            a.paint(a.ellipse(x0, ey, 2.6, 3.6), EYE)
            a.paint(a.ellipse(x0 - 0.8, ey - 1.3, 1.0, 1.1), (255, 255, 255))
            if p['face'] == 1:
                a.stroke([(x0 - 3.5, ey - 5.5), (x0 + 3, ey - 3.5)], 1.4, EYE)
        a.paint(a.blur(a.ellipse(cx - 13, ey + 5, 3, 1.6), 0.6), (255, 130, 130), 0.5)
        a.paint(a.blur(a.ellipse(cx + 6, ey + 5, 3, 1.6), 0.6), (255, 130, 130), 0.5)
        if p['face'] == 1:
            a.stroke([(cx - 7, ey + 6), (cx - 1, ey + 6)], 1.4, EYE)
        else:
            a.stroke(path((cx - 7, ey + 5), ((cx - 5.5, ey + 7), (cx - 2.5, ey + 7), (cx - 1, ey + 5))), 1.2, EYE)
    capm = a.poly(path((cx - 32, by - 38 + b),
                       ((cx - 34, by - 62 + b), (cx - 16, by - 76 + b), (cx + 2, by - 76 + b)),
                       ((cx + 20, by - 76 + b), (cx + 36, by - 62 + b), (cx + 33, by - 38 + b)),
                       ((cx + 18, by - 32 + b), (cx - 16, by - 32 + b), (cx - 32, by - 38 + b))))
    gills = a.inter(a.ellipse(cx, by - 35 + b, 30, 5.5), a.sub(a.rect(0, by - 36 + b, W, H), a.rect(0, 0, 0, 0)))
    a.part(gills, (214, 186, 160), line=(150, 110, 90), lw=0.6)
    a.paint_grad(capm, lighter(cap, 0.2), darker(cap, 0.25), a.vgrad(by - 76 + b, by - 34 + b))
    a.paint(a.blur(a.sub(capm, a.shift(capm, -5, -5)), 1.5), darker(cap, 0.3), 0.6)
    a.paint(a.inter(a.ellipse(cx - 14, by - 64 + b, 9, 5), capm), lighter(cap, 0.5), 0.55)
    for (dx, dy, r) in ((-18, -52, 5.5), (-2, -66, 5), (15, -56, 6), (24, -44, 3.6), (-26, -42, 3.4), (4, -46, 3.2)):
        spot = a.inter(a.ellipse(cx + dx, by + dy + b, r, r * 0.8), capm)
        a.part(spot, (254, 248, 236), shade=(220, 206, 196), shade_off=1.0)
    a.paint(a.sub(capm, a.erode(capm, 0.9)), ln(cap))
    a.outline(1.0, OUTLINE)
    img = a.image()
    if p['tilt']:
        img = img.rotate(p['tilt'], center=(cx, by), resample=Image.BICUBIC)
    return img, (cx, by), (0, 0)


# ---------------------------------------------------------------------------
# boar
# ---------------------------------------------------------------------------
BOAR_POSES = {
    'idle': [dict(legs=(0, 0, 0, 0), bob=0, tilt=0, face=0), dict(legs=(0, 0, 0, 0), bob=1, tilt=0, face=0)],
    'move': [dict(legs=(5, -4, -4, 5), bob=-1, tilt=0, face=0), dict(legs=(1, 0, 0, 1), bob=0, tilt=0, face=0),
             dict(legs=(-4, 5, 5, -4), bob=-1, tilt=0, face=0), dict(legs=(0, 1, 1, 0), bob=0, tilt=0, face=0)],
    'attack': [dict(legs=(-3, 2, 4, 0), bob=2, tilt=-9, face=1), dict(legs=(8, -6, -7, 8), bob=-2, tilt=6, face=1)],
    'hurt': [dict(legs=(2, -2, 2, -2), bob=0, tilt=8, face=2)],
}
BOAR_POSES['idle'] = inbetween(BOAR_POSES['idle'])
BOAR_POSES['move'] = inbetween(BOAR_POSES['move'])


def boar(frame):
    p = BOAR_POSES[frame[0]][frame[1]]
    W, H = 116, 92
    a = Art(W, H)
    cx, by = 58, 86
    b = p['bob']
    fur = (132, 90, 64)
    furd = darker(fur, 0.3)
    hoof = (60, 44, 40)
    legs_x = [(cx - 20, True), (cx + 16, True), (cx - 26, False), (cx + 10, False)]
    order = [0, 1, 2, 3]
    for i in order:
        lx, far = legs_x[i]
        sw = p['legs'][i]
        col = darker(fur, 0.32) if far else darker(fur, 0.12)
        yoff = -2 if far else 0
        leg = a.line([(lx + (2 if far else 0), by - 22 + b + yoff), (lx + sw, by - 4 + yoff)], 7.2)
        a.part(leg, col, shade=sh(col), shade_off=1.2, line=ln(col), lw=0.8)
        a.part(a.ellipse(lx + sw, by - 3 + yoff, 4.4, 2.8), hoof, line=ln(hoof), lw=0.6)
    body = a.union(a.ellipse(cx + 4, by - 34 + b, 36, 20), a.ellipse(cx - 18, by - 36 + b, 20, 18))
    a.paint_grad(body, lighter(fur, 0.12), darker(fur, 0.2), a.vgrad(by - 56 + b, by - 14 + b))
    belly = a.inter(a.ellipse(cx, by - 20 + b, 30, 10), body)
    a.paint(a.blur(belly, 2), (196, 150, 112), 0.55)
    a.paint(a.blur(a.sub(body, a.shift(body, -5, -5)), 2), furd, 0.55)
    rng = np.random.default_rng(9)
    img, d = a._canvas()
    s = a.ss
    for _ in range(70):
        x = rng.uniform(cx - 34, cx + 36)
        y = rng.uniform(by - 52 + b, by - 20 + b)
        L = rng.uniform(3, 6)
        d.line([(x * s, y * s), ((x + L * 0.7) * s, (y - L * 0.5) * s)], fill=255, width=3)
    strokes = a._to_mask(img)
    a.paint(a.inter(strokes, a.erode(body, 1.5)), furd, 0.35)
    mane_pts = [(cx - 30, by - 50 + b)]
    for k in range(12):
        x = cx - 26 + k * 5.4
        y = by - 54 + b + abs(k - 4) * 0.9
        mane_pts.append((x, y - (7 if k % 2 == 0 else 1)))
    mane_pts += [(cx + 36, by - 40 + b), (cx + 30, by - 46 + b), (cx - 26, by - 44 + b)]
    mane = a.poly(mane_pts)
    a.part(mane, (70, 48, 40), shade=(50, 34, 32), shade_off=2, line=(36, 24, 26), lw=0.8)
    tail = a.line(path((cx + 38, by - 40 + b), ((cx + 46, by - 46 + b), (cx + 46, by - 34 + b), (cx + 41, by - 36 + b))), 2.0)
    a.paint(tail, (70, 48, 40))
    head = a.poly(path((cx - 22, by - 52 + b), ((cx - 34, by - 52 + b), (cx - 46, by - 42 + b), (cx - 48, by - 30 + b)),
                       ((cx - 49, by - 22 + b), (cx - 40, by - 16 + b), (cx - 26, by - 18 + b)), (cx - 12, by - 26 + b)))
    a.part(head, fur, shade=furd, shade_off=3, hi=lighter(fur, 0.2), hi_off=1.5, line=ln(fur), lw=0.9)
    snout = a.ellipse(cx - 49, by - 25 + b, 6.5, 7.5)
    a.part(snout, (210, 150, 132), shade=(170, 110, 100), shade_off=1.5, line=(110, 66, 60), lw=0.8)
    for oy in (-2.5, 2.5):
        a.paint(a.ellipse(cx - 51, by - 25 + b + oy, 1.2, 1.6), (90, 44, 44))
    tusk = a.poly(path((cx - 43, by - 20 + b), ((cx - 47, by - 24 + b), (cx - 52, by - 30 + b), (cx - 51, by - 35 + b)),
                       ((cx - 48, by - 30 + b), (cx - 43, by - 25 + b), (cx - 40, by - 22 + b))))
    a.part(tusk, (250, 244, 226), shade=(210, 200, 180), shade_off=1, line=(120, 100, 80), lw=0.7)
    ear = a.poly([(cx - 22, by - 50 + b), (cx - 14, by - 62 + b), (cx - 12, by - 46 + b)])
    a.part(ear, darker(fur, 0.1), shade=furd, shade_off=1.5, line=ln(fur), lw=0.8)
    a.paint(a.inter(a.poly([(cx - 20, by - 50 + b), (cx - 15, by - 58 + b), (cx - 14, by - 48 + b)]), ear), (200, 140, 120), 0.7)
    ex, ey = cx - 33, by - 39 + b
    if p['face'] == 2:
        a.stroke([(ex - 2.5, ey - 2.5), (ex + 2.5, ey + 2.5)], 1.5, EYE)
        a.stroke([(ex - 2.5, ey + 2.5), (ex + 2.5, ey - 2.5)], 1.5, EYE)
    else:
        a.paint(a.ellipse(ex, ey, 2.4, 2.8), EYE)
        a.paint(a.ellipse(ex - 0.7, ey - 1.0, 0.9, 0.9), (255, 255, 255))
        brow_y = ey - (5.5 if p['face'] == 1 else 5)
        a.stroke([(ex - 4, brow_y - (2 if p['face'] == 1 else 0)), (ex + 4, brow_y + (1.5 if p['face'] == 1 else -0.5))], 1.6, EYE)
    a.paint(a.blur(a.ellipse(ex - 3, ey + 6, 3, 1.5), 0.6), (240, 120, 110), 0.35)
    a.outline(1.05, OUTLINE)
    img = a.image()
    if p['tilt']:
        img = img.rotate(p['tilt'], center=(cx, by), resample=Image.BICUBIC)
    return img, (cx, by), (0, 0)


# ---------------------------------------------------------------------------
# items (48x48 icons, also used on the ground at a smaller scale)
# ---------------------------------------------------------------------------
def _icon():
    return Art(48, 48)


def item_coin():
    a = _icon()
    g = (250, 204, 80)
    edge = a.ellipse(24, 26, 16, 16)
    a.part(edge, darker(g, 0.25), line=ln(g), lw=1.0)
    face = a.ellipse(24, 24, 15, 15)
    a.paint_grad(face, lighter(g, 0.35), darker(g, 0.12), a.vgrad(9, 39))
    ring = a.sub(a.ellipse(24, 24, 11.5, 11.5), a.ellipse(24, 24, 10, 10))
    a.paint(ring, darker(g, 0.3), 0.7)
    star = a.poly([(24, 15), (26.4, 21.5), (33, 21.8), (27.8, 25.8), (29.7, 32.3), (24, 28.5), (18.3, 32.3), (20.2, 25.8), (15, 21.8), (21.6, 21.5)])
    a.part(star, lighter(g, 0.2), shade=darker(g, 0.3), shade_off=1.2)
    a.paint(a.inter(a.ellipse(18, 16, 5, 3), face), (255, 255, 240), 0.8)
    a.paint(a.sub(face, a.erode(face, 0.9)), ln(g))
    a.outline(1.0, OUTLINE)
    return a.image(), (24, 42), (0, 0)


def item_potion():
    a = _icon()
    red = (226, 60, 80)
    glass = a.union(a.ellipse(24, 30, 14, 13.5), a.rrect(19, 8, 29, 22, 3))
    a.paint(glass, (220, 236, 246), 0.55)
    liquid = a.inter(a.ellipse(24, 30, 12.5, 12), a.sub(a.rect(0, 22, 48, 48), a.rect(0, 0, 0, 0)))
    a.paint_grad(liquid, lighter(red, 0.2), darker(red, 0.3), a.vgrad(22, 42))
    a.paint(a.inter(a.ellipse(24, 22.5, 12.2, 2.6), liquid), lighter(red, 0.45), 0.9)
    for (x, y, r) in ((20, 34, 1.6), (27, 30, 1.1), (24, 38, 1.2)):
        a.paint(a.ellipse(x, y, r, r), (255, 190, 200), 0.8)
    a.paint(a.inter(a.rrect(14, 22, 20, 36, 3), glass), (255, 255, 255), 0.55)
    a.paint(a.sub(glass, a.erode(glass, 1.0)), (90, 110, 130))
    cork = a.rrect(18.5, 4, 29.5, 11, 2)
    a.part(cork, (178, 128, 84), shade=(140, 96, 64), shade_off=1, line=(90, 60, 40), lw=0.8)
    a.outline(1.0, OUTLINE)
    return a.image(), (24, 44), (0, 0)


def item_jelly():
    a = _icon()
    g = (116, 206, 104)
    m = a.poly(path((10, 38), ((8, 26), (16, 12), (24, 8)), ((32, 12), (40, 26), (38, 38)), ((30, 44), (18, 44), (10, 38))))
    a.paint_grad(m, lighter(g, 0.35), darker(g, 0.3, (20, 50, 60)), a.vgrad(8, 44), alpha=0.95)
    a.paint(a.blur(a.sub(m, a.shift(m, 3, -3)), 1), darker(g, 0.3), 0.5)
    a.paint(a.inter(a.ellipse(18, 20, 4, 6), m), (255, 255, 255), 0.8)
    a.paint(a.ellipse(28, 32, 2.5, 2.5), lighter(g, 0.6), 0.7)
    a.paint(a.sub(m, a.erode(m, 0.9)), ln(g))
    a.outline(1.0, OUTLINE)
    return a.image(), (24, 43), (0, 0)


def item_spore():
    a = _icon()
    cap = (216, 72, 62)
    stem = a.rrect(19, 24, 29, 42, 4)
    a.part(stem, (244, 230, 204), shade=(210, 190, 160), shade_off=2, line=(140, 110, 90), lw=0.8)
    c = a.poly(path((6, 28), ((6, 14), (16, 6), (24, 6)), ((32, 6), (42, 14), (42, 28)), ((32, 31), (16, 31), (6, 28))))
    a.paint_grad(c, lighter(cap, 0.25), darker(cap, 0.25), a.vgrad(6, 30))
    for (x, y, r) in ((15, 18, 3.4), (26, 11, 3), (34, 20, 3.6)):
        a.part(a.inter(a.ellipse(x, y, r, r * 0.8), c), (254, 248, 236))
    a.paint(a.sub(c, a.erode(c, 0.9)), ln(cap))
    a.outline(1.0, OUTLINE)
    return a.image(), (24, 43), (0, 0)


def item_tusk():
    a = _icon()
    ivory = (246, 238, 216)
    m = a.poly(path((10, 40), ((12, 26), (24, 12), (40, 6)), ((34, 14), (26, 28), (20, 42)), ((16, 44), (12, 43), (10, 40))))
    a.part(m, ivory, shade=(206, 192, 164), shade_off=3, hi=(255, 255, 250), hi_off=1.2, line=(130, 110, 80), lw=0.9)
    for t in (0.35, 0.55, 0.75):
        y = 40 - t * 30
        a.stroke([(12 + t * 20, y + 3), (18 + t * 16, y + 6)], 0.8, (190, 170, 140), 0.7, clip=m)
    a.outline(1.0, OUTLINE)
    return a.image(), (24, 43), (0, 0)


def item_leather():
    a = _icon()
    c = (170, 116, 76)
    m = a.poly(path((8, 16), ((16, 10), (24, 14), (30, 9)), ((36, 12), (42, 16), (40, 24)), ((44, 32), (38, 40), (30, 38)),
                    ((22, 44), (14, 40), (10, 34)), ((5, 28), (10, 22), (8, 16))))
    a.part(m, c, shade=sh(c, 0.3), shade_off=3, hi=lighter(c, 0.25), hi_off=1.5, line=ln(c), lw=0.9)
    a.stroke(path((12, 20), ((20, 24), (30, 20), (38, 26))), 0.9, darker(c, 0.35), 0.6, clip=m)
    for (x, y) in ((16, 30), (26, 32), (33, 18)):
        a.paint(a.ellipse(x, y, 2.2, 1.4), darker(c, 0.2), 0.6)
    a.outline(1.0, OUTLINE)
    return a.image(), (24, 43), (0, 0)


def item_herb():
    a = _icon()
    g = (90, 170, 90)
    a.stroke(path((24, 44), ((24, 34), (23, 24), (24, 14))), 1.8, (70, 120, 60))
    for (x, y, ang, s) in ((18, 30, -0.6, 1.0), (30, 26, 0.6, 1.0), (19, 19, -0.5, 0.8), (29, 15, 0.5, 0.8), (24, 9, 0, 0.7)):
        pts = path((24, y + 4), ((24 + np.sin(ang) * 6, y - 2), (x - 4 * np.sign(ang or 1), y - 8 * s), (x + np.sin(ang) * 6, y - 6 * s)),
                   ((x + 6 * np.sign(ang or 1), y - 2 * s), (26, y + 2), (24, y + 4)))
        leaf = a.poly(pts)
        a.part(leaf, g, shade=darker(g, 0.3), shade_off=1.5, hi=lighter(g, 0.3), hi_off=1, line=ln(g), lw=0.7)
    a.outline(1.0, OUTLINE)
    return a.image(), (24, 44), (0, 0)


def icon_sword():
    a = _icon()
    blade = a.poly([(10, 38), (34, 10), (39, 9), (38, 14), (14, 42)])
    a.paint_grad(blade, (250, 252, 255), (160, 176, 196), a.hgrad(10, 40))
    a.paint(a.sub(blade, a.erode(blade, 0.9)), (70, 80, 100))
    guard = a.line([(8, 30), (18, 40)], 4)
    a.part(guard, (220, 180, 90), line=(110, 80, 40), lw=0.7)
    grip = a.line([(12, 36), (6, 42)], 4)
    a.part(grip, (120, 76, 50), line=(60, 40, 30), lw=0.7)
    a.part(a.ellipse(5, 43, 2.6, 2.6), (220, 180, 90), line=(110, 80, 40), lw=0.6)
    a.outline(1.0, OUTLINE)
    return a.image(), (24, 24), (0, 0)


def exp_gem():
    a = Art(24, 28)
    g = (150, 240, 130)
    m = a.poly([(12, 2), (21, 11), (12, 26), (3, 11)])
    a.paint_grad(m, lighter(g, 0.4), darker(g, 0.35, (20, 60, 60)), a.vgrad(2, 26))
    a.paint(a.poly([(12, 2), (12, 26), (3, 11)]), lighter(g, 0.5), 0.35)
    a.paint(a.poly([(12, 2), (21, 11), (12, 11)]), (255, 255, 255), 0.4)
    a.paint(a.sub(m, a.erode(m, 0.8)), darker(g, 0.5, (20, 60, 40)))
    a.outline(0.8, OUTLINE)
    return a.image(), (12, 14), (0, 0)


# ---------------------------------------------------------------------------
TASKS = []
for _pose, _frames in SLIME_POSES.items():
    for _i in range(len(_frames)):
        TASKS.append((f'slime_{_pose}_{_i}', 'slime', ('slime', (_pose, _i))))
        TASKS.append((f'king_{_pose}_{_i}', 'slime', ('king', (_pose, _i), 1.75)))
for _pose, _frames in MUSH_POSES.items():
    for _i in range(len(_frames)):
        TASKS.append((f'mushroom_{_pose}_{_i}', 'mushroom', ((_pose, _i),)))
for _pose, _frames in BOAR_POSES.items():
    for _i in range(len(_frames)):
        TASKS.append((f'boar_{_pose}_{_i}', 'boar', ((_pose, _i),)))
for _name in ('coin', 'potion', 'jelly', 'spore', 'tusk', 'leather', 'herb'):
    TASKS.append((f'item_{_name}', f'item_{_name}', ()))
TASKS.append(('icon_sword', 'icon_sword', ()))
TASKS.append(('exp_gem', 'exp_gem', ()))


if __name__ == '__main__':
    from art import checker_bg
    import sys
    only = sys.argv[1:]
    imgs = []
    for name, fn, args in TASKS:
        if only and not any(name.startswith(o) for o in only):
            continue
        img, anc, _ = globals()[fn](*args)
        imgs.append(img)
    W = 1200
    x = y = rowh = 0
    placed = []
    for img in imgs:
        if x + img.size[0] > W:
            x, y, rowh = 0, y + rowh + 6, 0
        placed.append((img, x, y))
        x += img.size[0] + 6
        rowh = max(rowh, img.size[1])
    sheet = Image.new('RGBA', (W, y + rowh), (0, 0, 0, 0))
    for img, px, py in placed:
        sheet.alpha_composite(img, (px, py))
    checker_bg(sheet, (124, 170, 104), (116, 162, 98), 16).save('preview_monsters.png')
    print('ok', sheet.size)
