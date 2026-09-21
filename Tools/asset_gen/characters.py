"""Chibi character sprite sheets: 3 views (down/up/side) x (4 idle breathing + 8 walk) frames,
plus 5 sword-attack frames for the player.

Frame is FW x FH, feet touch y=116. 'side' faces left; the game mirrors it for right.
The dialogue portraits (portraits.py) are rendered from this same drawing code at a higher
resolution, so a character's face always matches their sprite.
"""
import numpy as np
from PIL import Image

from art import SS, Art, darker, lighter, mix, path

FW, FH = 96, 120
OUTLINE = (54, 36, 58)
LASH = (46, 28, 40)

IDLE_FRAMES = 4
WALK_FRAMES = 8
ATTACK_FRAMES = 5


def idle_pose(k):
    """Gentle breathing: the upper body sinks and rises by under a pixel."""
    t = 2 * np.pi * k / IDLE_FRAMES
    return dict(bob=0.35 * (1 - np.cos(t)), lift_l=0, lift_r=0, swing=0.0, stride=0.0, lift_near=0, lift_far=0)


def walk_pose(k):
    """Continuous walk cycle sampled at WALK_FRAMES points (k=0 is the right-leg-forward extreme)."""
    t = np.pi / 2 + 2 * np.pi * k / WALK_FRAMES
    s, c = np.sin(t), np.cos(t)
    return dict(bob=0.5 - 1.5 * abs(c), lift_l=3 * max(0.0, -s), lift_r=3 * max(0.0, s), swing=s, stride=s,
                lift_near=3 * max(0.0, c), lift_far=3 * max(0.0, -c))


POSES = [idle_pose(0)] + [walk_pose(k) for k in range(0, WALK_FRAMES, 2)]


def ln(c):
    return darker(c, 0.5, (40, 18, 44))


def sh(c):
    return darker(c, 0.22)


def hi(c):
    return lighter(c, 0.22)


# ---------------------------------------------------------------------------
# shared shapes
# ---------------------------------------------------------------------------
def head_path(b, cx=48.0):
    return path((cx - 23, 47 + b),
                ((cx - 23, 32 + b), (cx - 12, 24 + b), (cx, 24 + b)),
                ((cx + 12, 24 + b), (cx + 23, 32 + b), (cx + 23, 47 + b)),
                ((cx + 23, 58 + b), (cx + 12, 68.5 + b), (cx, 69 + b)),
                ((cx - 12, 68.5 + b), (cx - 23, 58 + b), (cx - 23, 47 + b)))


def offset_pts(pts, dx=0.0, dy=0.0):
    return [(x + dx, y + dy) for x, y in pts]


def mirror_pts(pts, cx=48.0):
    return [(2 * cx - x, y) for x, y in pts]


def pattern_dots(a, m, color, spacing=6.0, r=0.9, seed=1, flower=True):
    rng = np.random.default_rng(seed)
    ys, xs = np.nonzero(m > 0.5)
    if len(xs) == 0:
        return
    x0, x1 = xs.min() / a.ss, xs.max() / a.ss
    y0, y1 = ys.min() / a.ss, ys.max() / a.ss
    dots = a.empty()
    y = y0
    row = 0
    while y <= y1:
        x = x0 + (spacing / 2 if row % 2 else 0) + rng.uniform(-1, 1)
        while x <= x1:
            if flower:
                for k in range(5):
                    ang = k * 2 * np.pi / 5
                    dots = np.maximum(dots, a.ellipse(x + np.cos(ang) * r * 1.1, y + np.sin(ang) * r * 1.1, r * 0.75, r * 0.75))
            else:
                dots = np.maximum(dots, a.ellipse(x, y, r, r))
            x += spacing
        y += spacing * 0.8
        row += 1
    a.paint(dots * m, color, 0.9)


# ---------------------------------------------------------------------------
# hair styles -- each returns dict(back=mask, front=mask) in the given view
# ---------------------------------------------------------------------------
def hair_front_view(a, d, b):
    st = d['hair_style']
    head = a.poly(head_path(b))
    if st in ('short', 'cap', 'straw'):
        mass = a.union(a.ellipse(48, 43 + b, 26.5, 24.5),
                       a.poly(path((31, 26 + b), ((30, 21 + b), (33, 18.5 + b), (37.5, 19.5 + b)), (38, 23 + b))),
                       a.poly(path((45, 20 + b), ((47, 16 + b), (51, 15.5 + b), (54.5, 17.5 + b)), (54, 21.5 + b))),
                       a.poly(path((59, 21.5 + b), ((63, 20 + b), (66.5, 21 + b), (67.5, 24.5 + b)), (63.5, 27 + b))),
                       a.poly(offset_pts([(22, 49), (20, 56.5), (27, 53)], 0, b)),
                       a.poly(offset_pts([(74, 49), (76, 56.5), (69, 53)], 0, b)))
        bangs = [(20, 50), (25, 46.5), (28.5, 51), (31.5, 42), (35, 46.5), (39, 38.5), (43, 45.5), (47, 37.5),
                 (51, 45), (55, 38.5), (59, 46), (63, 41), (67, 48.5), (71, 44), (76, 50)]
        locks = a.union(a.poly(offset_pts([(22.5, 43), (28.5, 45), (29.2, 56), (26.8, 61.5), (23, 57)], 0, b)),
                        a.poly(offset_pts(mirror_pts([(22.5, 43), (28.5, 45), (29.2, 56), (26.8, 61.5), (23, 57)]), 0, b)))
        front = a.union(a.inter(mass, a.above(offset_pts(bangs, 0, b))), locks)
        return dict(back=mass, front=front)
    if st == 'long':
        top = a.ellipse(48, 43 + b, 27, 25)
        back = a.union(top, a.poly(path((21.5, 46 + b), ((17, 66 + b), (17.5, 86 + b), (21, 99 + b)),
                                         (30, 96 + b), (38, 100 + b), (48, 97 + b), (58, 100 + b), (66, 96 + b),
                                         (75, 99 + b), ((78.5, 86 + b), (79, 66 + b), (74.5, 46 + b)))))
        bangs = [(20, 53), (24, 47), (28.5, 51), (32, 41), (37.5, 47), (41, 38.5), (46.5, 46), (50, 37.5),
                 (56.5, 45.5), (60, 39), (65.5, 47.5), (70, 43), (76, 53)]
        lockL = path((22.5, 43 + b), (29.5, 45 + b), ((31.5, 58 + b), (31.5, 72 + b), (28.5, 86 + b)),
                     ((26, 84 + b), (23, 78 + b), (21.5, 70 + b)), ((20.5, 60 + b), (21.5, 50 + b), (22.5, 43 + b)))
        front = a.union(a.inter(top, a.above(offset_pts(bangs, 0, b))), a.poly(lockL), a.poly(mirror_pts(lockL)))
        return dict(back=back, front=front)
    if st == 'grey_short':
        mass = a.union(a.ellipse(48, 45 + b, 25.5, 22.5),
                       a.poly(offset_pts([(22, 48), (20, 56), (27, 53)], 0, b)),
                       a.poly(offset_pts([(74, 48), (76, 56), (69, 53)], 0, b)))
        line = [(20, 53), (23.5, 44), (29, 39.5), (35, 36.5), (41, 35.3), (47, 36.5), (53, 35.2), (59, 36.4),
                (65, 39.5), (72, 44), (76, 53)]
        locks = a.union(a.poly(offset_pts([(22, 43), (27.5, 44), (28, 55), (25, 58.5), (22, 54)], 0, b)),
                        a.poly(offset_pts(mirror_pts([(22, 43), (27.5, 44), (28, 55), (25, 58.5), (22, 54)]), 0, b)))
        front = a.union(a.inter(mass, a.above(offset_pts(line, 0, b))), locks)
        return dict(back=mass, front=front)
    if st == 'perm':
        ring = [a.ellipse(48, 38 + b, 24, 17)]
        for k in range(13):
            ang = np.pi * (1.08 - k * 1.16 / 12)
            ring.append(a.ellipse(48 + np.cos(ang) * 24.5, 41 + b - np.sin(ang) * 20.5, 7.2, 7.2))
        mass = a.union(*ring)
        scallop = []
        xs = np.linspace(22, 74, 10)
        for i, x in enumerate(xs):
            scallop.append((x, (45 if i in (0, 9) else 40.5) + b))
            if i < len(xs) - 1:
                scallop.append((x + (xs[1] - xs[0]) / 2, (41 if i in (0, 8) else 36.8) + b))
        curls = a.union(*[a.ellipse(x, 38.3 + b, 3.4, 3.2) for x in np.linspace(31, 65, 6)])
        front = a.union(a.inter(mass, a.above(scallop)), curls)
        return dict(back=mass, front=front)
    if st == 'bob':
        mass = a.union(a.ellipse(48, 44 + b, 27, 25),
                       a.rrect(20.5, 44 + b, 75.5, 66 + b, 8))
        bangs = [(20, 48), (24, 44), (30, 43.5), (36, 44.5), (42, 44), (48, 45), (54, 44), (60, 44.5),
                 (66, 43.5), (72, 44), (76, 48)]
        locks = a.union(a.rrect(21, 42 + b, 29.5, 66 + b, 4), a.rrect(66.5, 42 + b, 75, 66 + b, 4))
        front = a.union(a.inter(mass, a.above(offset_pts(bangs, 0, b))), locks)
        return dict(back=mass, front=front)
    raise ValueError(st)


def hair_back_view(a, d, b):
    st = d['hair_style']
    head = a.poly(head_path(b))
    if st == 'long':
        # Narrower than the front-view mass so shoulders and arms still read from behind.
        return a.union(a.ellipse(48, 43 + b, 27, 25),
                       a.poly(path((22.5, 48 + b), ((21, 66 + b), (23, 84 + b), (26, 97 + b)), (32, 93.5 + b),
                                   (37, 99 + b), (43, 95 + b), (48, 99.5 + b), (53, 95 + b), (59, 99 + b), (64, 93.5 + b),
                                   (70, 97 + b), ((73, 84 + b), (75, 66 + b), (73.5, 48 + b)))))
    fv = hair_front_view(a, d, b)
    whole = a.union(fv['back'], a.dilate(head, 1.2) if st != 'grey_short' else head)
    if st == 'grey_short':
        nape = [(18, 58), (30, 60), (40, 62), (48, 61.5), (56, 62), (66, 60), (78, 58)]
    elif st == 'bob':
        nape = [(18, 66), (78, 66)]
    elif st == 'perm':
        nape = [(18, 57), (32, 58), (48, 59), (64, 58), (78, 57)]
    else:
        nape = [(18, 60), (30, 62), (36, 66), (42, 63), (48, 67), (54, 63), (60, 66), (66, 62), (78, 60)]
    return a.inter(whole, a.above(offset_pts(nape, 0, b)))


def hair_side_view(a, d, b):
    st = d['hair_style']
    head = a.poly(head_path(b, 48))
    if st == 'long':
        mass = a.union(a.ellipse(50, 43 + b, 26, 25),
                       a.poly(path((52, 50 + b), ((74, 52 + b), (76, 80 + b), (73, 99 + b)), (64, 96 + b),
                                   (58, 99 + b), ((56, 86 + b), (54, 70 + b), (50, 60 + b)))))
    elif st == 'perm':
        parts = [a.ellipse(50, 38 + b, 24, 17)]
        for k in range(11):
            ang = np.pi * (1.0 - k * 1.3 / 10) + 0.05
            parts.append(a.ellipse(50 + np.cos(ang) * 24, 41 + b - np.sin(ang) * 20, 7.2, 7.2))
        parts.append(a.ellipse(66, 56 + b, 7.5, 7.5))
        mass = a.union(*parts)
    elif st == 'bob':
        mass = a.union(a.ellipse(50, 44 + b, 26.5, 25), a.rrect(38, 44 + b, 75, 66 + b, 9))
    elif st == 'grey_short':
        mass = a.union(a.ellipse(51, 45 + b, 24.5, 22.5), a.ellipse(62, 56 + b, 11, 7))
    else:
        mass = a.union(a.ellipse(50, 43 + b, 26.5, 24.5),
                       a.poly(path((38, 23 + b), ((39, 18.5 + b), (43, 16.5 + b), (47.5, 18 + b)), (46, 22 + b))),
                       a.poly(path((58, 20.5 + b), ((62.5, 18.5 + b), (67, 20 + b), (68, 24.5 + b)), (63.5, 27 + b))),
                       a.poly(offset_pts([(72, 33), (78.5, 36.5), (73.5, 41)], 0, b)),
                       a.poly(offset_pts([(66, 56), (73.5, 62), (63, 62)], 0, b)))
    if st == 'grey_short':
        window = [(20, 38), (27, 37.5), (34, 36.5), (41, 37), (46, 40), (50, 46), (51, 56), (49, 64), (44, 72), (18, 72)]
    elif st == 'perm':
        window = [(20, 44), (26, 41), (30, 37), (36, 39.5), (40, 37), (45, 40), (49, 46), (50, 56), (48, 64), (44, 72), (18, 72)]
    elif st == 'bob':
        window = [(20, 46), (26, 44.5), (33, 44), (40, 44.5), (45, 46), (47, 56), (46, 64), (43, 72), (18, 72)]
    else:
        window = [(19, 48), (24, 50), (27, 42), (32, 47), (36, 39), (41, 46), (45, 41), (49, 47), (51, 56), (49, 64), (44, 72), (18, 72)]
    face_window = a.inter(head, a.poly(offset_pts(window, 0, b)))
    hair = a.sub(a.union(mass, head), face_window)
    if st == 'grey_short':
        # Receding grey hair: only the back/side of the skull is covered, crown stays skin.
        back_half = a.poly(offset_pts([(47, 14), (84, 14), (84, 70), (60, 66), (53, 60), (50, 50), (49, 38), (53, 30)], 0, b))
        hair = a.inter(hair, back_half)
    if st == 'long':
        lock = a.poly(path((46, 44 + b), (52, 46 + b), ((54, 60 + b), (54, 74 + b), (50, 86 + b)),
                           ((47, 80 + b), (45, 66 + b), (46, 44 + b))))
        hair = a.union(hair, lock)
    return hair


# ---------------------------------------------------------------------------
# faces
# ---------------------------------------------------------------------------
def eye(a, ex, ey, d, side, narrow=False, expr='normal'):
    style = d.get('eyes', 'big')
    ec = d['eye']
    if style == 'smile' and expr == 'worried':
        style = 'soft'
    if expr == 'happy' and style != 'smile':
        w = 4.6 if style == 'big' else 4.0
        a.stroke(path((ex - w, ey + 1.6), ((ex - w * 0.6, ey - 3.0), (ex + w * 0.6, ey - 3.0), (ex + w, ey + 1.6))), 1.6, LASH)
        return
    if style == 'smile':
        a.stroke(path((ex - 4.2, ey + 1.2), ((ex - 2.6, ey - 2.6), (ex + 2.6, ey - 2.6), (ex + 4.2, ey + 1.2))), 1.5, LASH)
        return
    if style == 'big':
        rx, ry = 4.4, 5.6
    else:
        rx, ry = 3.7, 4.3
    if narrow:
        rx *= 0.72
    white = a.ellipse(ex, ey, rx, ry)
    a.paint(white, (255, 252, 247))
    iris = a.inter(a.ellipse(ex - side * 0.2, ey + 0.7, rx * 0.84, ry * 0.88), white)
    a.paint_grad(iris, darker(ec, 0.55, (20, 10, 34)), lighter(ec, 0.28), a.vgrad(ey - ry * 0.7, ey + ry))
    if a.ss >= 12:
        # portrait resolution: iris ring and a soft lower glow, invisible at sprite size
        ring = a.sub(a.ellipse(ex - side * 0.2, ey + 0.7, rx * 0.84, ry * 0.88), a.ellipse(ex - side * 0.2, ey + 0.7, rx * 0.74, ry * 0.8))
        a.paint(a.inter(ring, white), darker(ec, 0.6, (16, 8, 30)), 0.7)
        glow = a.inter(a.sub(a.ellipse(ex - side * 0.2, ey + 2.4, rx * 0.6, ry * 0.4), a.ellipse(ex - side * 0.2, ey + 1.6, rx * 0.62, ry * 0.4)), iris)
        a.paint(a.blur(glow, 0.3), lighter(ec, 0.55), 0.6)
    pupil = a.inter(a.ellipse(ex - side * 0.2, ey + 0.9, rx * 0.36, ry * 0.46), white)
    a.paint(pupil, darker(ec, 0.72, (10, 4, 20)))
    a.paint(a.ellipse(ex - rx * 0.32, ey - ry * 0.36, rx * 0.34, ry * 0.3), (255, 255, 255))
    a.paint(a.ellipse(ex + rx * 0.35, ey + ry * 0.42, rx * 0.18, ry * 0.15), (255, 255, 255), 0.9)
    lid = ry + (1.3 if style == 'big' else 0.6)
    lash_w = 1.55 if style == 'big' else 1.25
    a.stroke(path((ex - rx - 0.7, ey - 0.3), ((ex - rx + 0.4, ey - lid), (ex + rx - 0.4, ey - lid), (ex + rx + 0.7, ey - 0.9))),
             lash_w, LASH)
    if style == 'big':
        fx = ex + side * (rx + 0.5)
        a.stroke([(fx, ey - 1.0), (fx + side * 1.5, ey - 2.4)], 1.0, LASH)
    else:
        a.stroke(path((ex - rx, ey - ry - 1.4), ((ex - rx * 0.4, ey - ry - 2.1), (ex + rx * 0.4, ey - ry - 2.1), (ex + rx, ey - ry - 1.4))),
                 0.6, (150, 100, 100), 0.7)
    a.stroke(path((ex - rx * 0.55, ey + ry + 0.2), ((ex - rx * 0.2, ey + ry + 0.8), (ex + rx * 0.2, ey + ry + 0.8), (ex + rx * 0.55, ey + ry + 0.2))),
             0.55, (160, 100, 100), 0.55)


def brows_visible(d):
    # Brows peeking through gaps between bang tips read as stray dots; only show them
    # where the forehead is actually exposed.
    return d.get('brows', d['hair_style'] in ('grey_short', 'perm'))


def face_front(a, d, b, expr='normal'):
    skin = d['skin']
    if brows_visible(d) and expr != 'worried':
        bc = darker(d['hair'], 0.35, (40, 20, 30))
        bw = 1.5 if d.get('thick_brows') else 1.0
        for ex in (38.5, 57.5):
            a.stroke(path((ex - 3.6, 42.3 + b), ((ex - 1.5, 40.6 + b), (ex + 1.5, 40.6 + b), (ex + 3.6, 41.7 + b))), bw, bc)
    eye(a, 38.5, 50.5 + b, d, -1, expr=expr)
    eye(a, 57.5, 50.5 + b, d, 1, expr=expr)
    a.stroke([(48.3, 56.2 + b), (47.7, 57.6 + b)], 0.8, darker(skin, 0.35), 0.7)
    if expr == 'happy':
        m = a.poly(path((45.0, 60.2 + b), ((46.5, 61.0 + b), (49.5, 61.0 + b), (51.0, 60.2 + b)),
                        ((50.6, 64.0 + b), (45.4, 64.0 + b), (45.0, 60.2 + b))))
        a.paint(m, (150, 58, 70))
        a.paint(a.inter(a.ellipse(48, 63.6 + b, 2.3, 1.3), m), (236, 120, 130))
        a.paint(a.sub(m, a.erode(m, 0.35)), (110, 40, 52))
    elif expr == 'worried':
        a.stroke(path((45.8, 61.8 + b), ((47.0, 60.6 + b), (49.0, 62.4 + b), (50.2, 61.0 + b))), 0.95, (132, 64, 66))
    else:
        a.stroke(path((45.6, 61.0 + b), ((46.9, 62.4 + b), (49.1, 62.4 + b), (50.4, 61.0 + b))), 0.95, (132, 64, 66))
    for bx in ((35.5, 60.5) if d.get('blush') else ()):
        a.paint(a.ellipse(bx, 57.2 + b, 4.0, 2.1), (255, 128, 128), 0.5 if expr == 'happy' else 0.32)
        if expr == 'happy':
            for k in (-1.5, 0.0, 1.5):
                a.stroke([(bx + k - 0.5, 58.0 + b), (bx + k + 0.5, 56.4 + b)], 0.45, (220, 100, 110), 0.8)
    if 'glasses' in d.get('extras', []):
        for ex in (38.5, 57.5):
            ring = a.sub(a.ellipse(ex, 50.6 + b, 6.4, 5.8), a.ellipse(ex, 50.6 + b, 5.6, 5.0))
            a.paint(a.ellipse(ex, 50.6 + b, 5.6, 5.0), (220, 235, 255), 0.18)
            a.paint(ring, (150, 112, 60))
        a.stroke([(44.8, 50 + b), (51.2, 50 + b)], 0.9, (150, 112, 60))
    if 'mustache' in d.get('extras', []):
        mc = d['hair']
        m = a.union(a.poly(path((48, 58.2 + b), ((45, 57.5 + b), (41.5, 58.5 + b), (41, 61 + b)), ((44, 60 + b), (46.5, 60.4 + b), (48, 59.8 + b)))),
                    a.poly(path((48, 58.2 + b), ((51, 57.5 + b), (54.5, 58.5 + b), (55, 61 + b)), ((52, 60 + b), (49.5, 60.4 + b), (48, 59.8 + b)))))
        a.part(m, mc, shade=sh(mc), shade_off=0.8, line=ln(mc), lw=0.6)
    if 'wrinkles' in d.get('extras', []):
        for sx in (-1, 1):
            a.stroke(path((48 + sx * 7.5, 58.5 + b), ((48 + sx * 8.5, 60 + b), (48 + sx * 8.3, 61.5 + b), (48 + sx * 7.3, 62.5 + b))), 0.6, darker(skin, 0.3), 0.7)


def face_overlay(a, d, b, expr):
    """Expression details drawn on top of the hair (brows over the bangs, sweat drop)."""
    if expr != 'worried':
        return
    bc = darker(d['hair'], 0.35, (40, 20, 30))
    for ex, o in ((38.5, -1), (57.5, 1)):
        a.stroke([(ex + o * 3.8, 42.8 + b), (ex - o * 3.0, 39.6 + b)], 1.4 if d.get('thick_brows') else 1.1, bc, 0.95)
    drop = a.poly(path((70.0, 35.0 + b), ((71.8, 38.0 + b), (73.2, 40.6 + b), (72.4, 42.2 + b)),
                       ((71.4, 44.0 + b), (68.4, 43.6 + b), (68.4, 41.6 + b)), ((68.4, 39.6 + b), (69.2, 37.6 + b), (70.0, 35.0 + b))))
    a.part(drop, (176, 224, 250), line=(80, 140, 200), lw=0.4)
    a.paint(a.ellipse(69.6, 41.2 + b, 0.6, 1.0), (255, 255, 255), 0.9)


def face_side(a, d, b):
    skin = d['skin']
    ex, ey = 34.0, 50.5 + b
    if brows_visible(d):
        bc = darker(d['hair'], 0.35, (40, 20, 30))
        a.stroke(path((ex - 2.6, 42.0 + b), ((ex - 1.0, 40.6 + b), (ex + 1.6, 40.6 + b), (ex + 3.2, 41.6 + b))),
                 1.5 if d.get('thick_brows') else 1.0, bc)
    eye(a, ex, ey, d, -1, narrow=True)
    a.stroke(path((29.6, 61.0 + b), ((30.6, 61.9 + b), (32.2, 62.0 + b), (33.2, 61.2 + b))), 0.9, (132, 64, 66))
    if d.get('blush'):
        a.paint(a.ellipse(36.5, 57.4 + b, 3.4, 1.9), (255, 128, 128), 0.3)
    ear = a.ellipse(52.5, 52.5 + b, 3.2, 4.4)
    a.part(ear, skin, shade=sh(skin), shade_off=1.0, line=ln(skin), lw=0.6)
    if 'glasses' in d.get('extras', []):
        ring = a.sub(a.ellipse(ex, 50.6 + b, 4.6, 5.8), a.ellipse(ex, 50.6 + b, 3.8, 5.0))
        a.paint(ring, (150, 112, 60))
        a.stroke([(ex + 4.3, 50 + b), (52, 50.8 + b)], 0.9, (150, 112, 60))
    if 'mustache' in d.get('extras', []):
        m = a.poly(path((27.5, 58.5 + b), ((30, 57.4 + b), (34, 58 + b), (35, 60.6 + b)), ((32, 60 + b), (29.5, 60.2 + b), (27.5, 58.5 + b))))
        a.part(m, d['hair'], shade=sh(d['hair']), shade_off=0.8, line=ln(d['hair']), lw=0.6)


# ---------------------------------------------------------------------------
# hats
# ---------------------------------------------------------------------------
def hat(a, d, b, view):
    kind = d.get('hat')
    if not kind:
        return
    cx = 48 if view != 'side' else 50
    if kind == 'straw':
        c = (238, 206, 132)
        brim = a.ellipse(cx, 32.5 + b, 34.5, 11)
        a.part(brim, c, shade=sh(c), shade_off=1.6, hi=hi(c), line=ln(c), lw=0.8)
        for r in (29, 23):
            ring = a.sub(a.ellipse(cx, 32.5 + b, r, r * 0.3), a.ellipse(cx, 32.5 + b, r - 0.6, r * 0.3 - 0.6))
            a.paint(a.inter(ring, brim), darker(c, 0.3), 0.55)
        crown = a.union(a.inter(a.ellipse(cx, 27 + b, 17.5, 13), a.above([(0, 31 + b), (96, 31 + b)])),
                        a.ellipse(cx, 30.5 + b, 17.5, 5))
        a.part(crown, c, shade=sh(c), shade_off=2.4, hi=hi(c), line=ln(c), lw=0.8)
        band = a.inter(crown, a.sub(a.above([(0, 32 + b), (96, 32 + b)]), a.above([(0, 27.5 + b), (96, 27.5 + b)])))
        a.part(band, (188, 64, 54), shade=sh((188, 64, 54)), shade_off=1.4)
    elif kind == 'cap':
        c = (212, 64, 60)
        if view == 'down':
            dome = a.inter(a.ellipse(cx, 36 + b, 25, 17), a.above([(0, 38 + b), (96, 38 + b)]))
            a.part(dome, c, shade=sh(c), shade_off=2.0, hi=hi(c), line=ln(c), lw=0.8)
            bill = a.ellipse(cx, 38.5 + b, 20, 5.2)
            a.part(bill, darker(c, 0.1), shade=sh(c), shade_off=1.0, line=ln(c), lw=0.8)
        elif view == 'up':
            dome = a.ellipse(cx, 36 + b, 25.5, 17)
            a.part(dome, c, shade=sh(c), shade_off=2.0, hi=hi(c), line=ln(c), lw=0.8)
            a.part(a.rrect(cx - 5, 44 + b, cx + 5, 48 + b, 1.5), (240, 235, 225), line=ln(c), lw=0.5)
        else:
            dome = a.inter(a.ellipse(cx + 2, 36 + b, 24, 17), a.above([(0, 39 + b), (96, 39 + b)]))
            a.part(dome, c, shade=sh(c), shade_off=2.0, hi=hi(c), line=ln(c), lw=0.8)
            bill = a.ellipse(cx - 20, 38.8 + b, 12, 3.6)
            a.part(bill, darker(c, 0.1), shade=sh(c), shade_off=1.0, line=ln(c), lw=0.8)


# ---------------------------------------------------------------------------
# body
# ---------------------------------------------------------------------------
def torso_shape_front(a, b, wide=False):
    w = 2.0 if wide else 0.0
    return a.poly(path((34.5 - w, 77 + b), ((35, 73.5 + b), (38.5, 72.2 + b), (42, 72.2 + b)), (54, 72.2 + b),
                       ((57.5, 72.2 + b), (61, 73.5 + b), (61.5 + w, 77 + b)), (62.5 + w, 96 + b), (33.5 - w, 96 + b)))


def legs_front(a, d, p):
    b = p['bob']
    style = d.get('bottom_style', 'pants')
    pc, shoe = d['bottom'], d['shoes']
    ll, lr = p['lift_l'], p['lift_r']
    if style == 'skirt':
        for x, lift in ((43.2, ll), (52.8, lr)):
            leg = a.rrect(x - 3.4, 96 + b, x + 3.4, 111 - lift, 2.5)
            a.part(leg, d.get('legs', d['skin']), shade=sh(d['skin']), shade_off=1.0, line=ln(d['skin']), lw=0.6)
    else:
        baggy = 1.6 if style == 'momppae' else 0.0
        short = style == 'shorts'
        for x, lift in ((43.0, ll), (53.0, lr)):
            if short:
                skin_leg = a.rrect(x - 3.6, 100 + b, x + 3.6, 111 - lift, 2.5)
                a.part(skin_leg, d['skin'], shade=sh(d['skin']), shade_off=1.0, line=ln(d['skin']), lw=0.6)
                leg = a.rrect(x - 5.2, 93 + b, x + 5.2, 102 + b, 2.5)
            else:
                leg = a.rrect(x - 4.8 - baggy, 93 + b, x + 4.8 + baggy, 111.5 - lift, 3.0 + baggy)
            a.part(leg, pc, shade=sh(pc), shade_off=1.8, hi=hi(pc), hi_off=0.9, line=ln(pc), lw=0.8)
            if style == 'momppae':
                pattern_dots(a, leg, lighter(pc, 0.45), spacing=5.2, r=0.8, seed=int(x))
                cuff = a.rrect(x - 4.8, 108.5 - lift, x + 4.8, 111.5 - lift, 1.5)
                a.part(cuff, darker(pc, 0.15), line=ln(pc), lw=0.6)
        hip = a.rrect(37.5 - baggy, 91 + b, 58.5 + baggy, 100 + b, 3)
        if not short:
            a.part(hip, pc, shade=sh(pc), shade_off=1.4, line=None)
        else:
            a.part(hip, pc, shade=sh(pc), shade_off=1.4)
    for x, lift in ((42.8, ll), (53.2, lr)):
        boots = d.get('boots', False)
        if boots:
            bm = a.union(a.rrect(x - 5, 103 - lift, x + 5, 112.5 - lift, 2.5), a.ellipse(x, 112.3 - lift, 6.2, 3.6))
        else:
            bm = a.ellipse(x, 112.0 - lift, 6.0, 3.9)
        a.part(bm, shoe, shade=sh(shoe), shade_off=1.4, hi=hi(shoe), hi_off=0.8, line=ln(shoe), lw=0.8)
        sole = a.inter(bm, a.sub(a.ellipse(x, 113.2 - lift, 7, 3.3), a.ellipse(x, 112.4 - lift, 7, 3.3)))
        a.paint(sole, darker(shoe, 0.4), 0.8)


def skirt_front(a, d, b):
    c = d['bottom']
    m = a.poly(path((36, 91 + b), (60, 91 + b), ((62, 98 + b), (64, 104 + b), (65, 108 + b)),
                    ((56, 110 + b), (40, 110 + b), (31, 108 + b)), ((32, 104 + b), (34, 98 + b), (36, 91 + b))))
    a.part(m, c, shade=sh(c), shade_off=2.2, hi=hi(c), line=ln(c), lw=0.8)
    for x in (42, 48, 54):
        a.stroke([(x, 94 + b), (x + (x - 48) * 0.35, 108 + b)], 0.6, darker(c, 0.3), 0.6)


def arm_front(a, d, b, x_sh, x_hand, y_hand, sleeve, sleeve_len=1.0, behind=False):
    skin = d['skin']
    sy = 77.5 + b
    hy = y_hand + b
    mid = (x_sh + (x_hand - x_sh) * sleeve_len, sy + (hy - sy) * sleeve_len)
    sl = a.line([(x_sh, sy), mid], 8.6)
    col = darker(sleeve, 0.15) if behind else sleeve
    if sleeve_len < 1.0:
        fore = a.line([mid, (x_hand, hy - 1.5)], 6.2)
        a.part(fore, skin, shade=sh(skin), shade_off=1.0, line=ln(skin), lw=0.6)
    a.part(sl, col, shade=sh(col), shade_off=1.6, hi=hi(col), hi_off=0.9, line=ln(col), lw=0.8)
    hand = a.ellipse(x_hand, hy, 4.1, 4.3)
    a.part(hand, skin, shade=sh(skin), shade_off=1.2, line=ln(skin), lw=0.7)


def torso_front(a, d, b, view):
    top = d['top']
    style = d.get('top_style', 'tee')
    wide = d.get('wide', False)
    tm = torso_shape_front(a, b, wide)
    if style == 'overalls':
        shirt = d['inner']
        a.part(tm, shirt, shade=sh(shirt), shade_off=2.0, hi=hi(shirt), line=ln(shirt), lw=0.8)
        if view == 'down':
            bib = a.rrect(40, 80 + b, 56, 97 + b, 2.5)
            a.part(bib, top, shade=sh(top), shade_off=1.6, hi=hi(top), line=ln(top), lw=0.8)
            a.part(a.rrect(44.5, 83.5 + b, 51.5, 89 + b, 1), darker(top, 0.12), line=ln(top), lw=0.5)
            for x0, x1 in ((40.5, 38.5), (55.5, 57.5)):
                a.stroke([(x0, 82 + b), (x1, 73 + b)], 2.6, top)
                a.paint(a.ellipse(x0 + (0.4 if x0 < 48 else -0.4), 81.5 + b, 1.3, 1.3), (230, 200, 120))
        else:
            back = a.rrect(40, 84 + b, 56, 97 + b, 2.5)
            a.part(back, top, shade=sh(top), shade_off=1.6, line=ln(top), lw=0.8)
            a.stroke([(41, 85 + b), (54, 73 + b)], 2.6, top)
            a.stroke([(55, 85 + b), (42, 73 + b)], 2.6, top)
        a.part(a.rrect(37, 92 + b, 59, 98 + b, 2), top, shade=sh(top), shade_off=1.2, line=ln(top), lw=0.7)
        return
    a.part(tm, top, shade=sh(top), shade_off=2.2, hi=hi(top), hi_off=1.0, line=ln(top), lw=0.8)
    if style == 'blouse':
        pattern_dots(a, tm, lighter(top, 0.5), spacing=6.0, r=0.95, seed=3)
    if view == 'up':
        a.stroke([(48, 75 + b), (48, 95 + b)], 0.6, darker(top, 0.3), 0.6)
        return
    if style == 'jacket':
        inner = a.poly(offset_pts([(43.3, 72), (52.7, 72), (51, 88), (48, 96), (45, 88)], 0, b))
        a.part(inner, d['inner'], shade=sh(d['inner']), shade_off=1.2, line=ln(d['inner']), lw=0.6)
        for sx in (-1, 1):
            lapel = a.poly(offset_pts([(48 + sx * 4.7, 72), (48 + sx * 8.5, 74), (48 + sx * 5.0, 83), (48 + sx * 3.1, 88)], 0, b))
            a.part(lapel, darker(top, 0.08), shade=sh(top), shade_off=0.8, line=ln(top), lw=0.6)
        a.stroke([(40, 88 + b), (40, 92 + b)], 0.6, darker(top, 0.35), 0.6)
        a.stroke([(56, 88 + b), (56, 92 + b)], 0.6, darker(top, 0.35), 0.6)
    elif style == 'vest':
        inner = a.poly(offset_pts([(42.5, 72), (53.5, 72), (51.5, 84), (48, 90), (44.5, 84)], 0, b))
        a.part(inner, d['inner'], shade=sh(d['inner']), shade_off=1.0, line=ln(d['inner']), lw=0.6)
        tie = a.poly(offset_pts([(47, 74), (49, 74), (49.8, 84), (48, 87), (46.2, 84)], 0, b))
        a.part(tie, (150, 60, 60), shade=sh((150, 60, 60)), shade_off=0.8)
        for y in (86, 90):
            a.paint(a.ellipse(48, y + b, 0.9, 0.9), darker(top, 0.4))
        a.stroke([(48, 86 + b), (48, 95 + b)], 0.6, darker(top, 0.35), 0.6)
    elif style == 'apron':
        ap = a.poly(path((39.5, 80 + b), (56.5, 80 + b), (58.5, 104 + b), ((52, 106 + b), (44, 106 + b), (37.5, 104 + b))))
        apc = d['apron']
        a.part(ap, apc, shade=sh(apc), shade_off=1.6, hi=hi(apc), line=ln(apc), lw=0.8)
        a.part(a.rrect(43.5, 90 + b, 52.5, 96 + b, 1.2), darker(apc, 0.12), line=ln(apc), lw=0.5)
        for x0, x1 in ((40.5, 42), (55.5, 54)):
            a.stroke([(x0, 81 + b), (x1, 72.5 + b)], 1.6, apc)
        collar = a.poly(offset_pts([(43, 72), (53, 72), (48, 77)], 0, b))
        a.part(collar, lighter(top, 0.2), line=ln(top), lw=0.5)
    elif style in ('tee', 'blouse'):
        neck = a.sub(a.ellipse(48, 72.3 + b, 5.2, 3.2), a.above([(0, 72.3 + b), (96, 72.3 + b)]))
        a.paint(neck, sh(d['skin']))
        a.stroke(path((42.8, 72.5 + b), ((44.5, 76.3 + b), (51.5, 76.3 + b), (53.2, 72.5 + b))), 0.7, ln(top), 0.8)
    if 'towel' in d.get('extras', []):
        t = (246, 244, 236)
        band = a.poly(path((37.5, 74 + b), ((42, 70.5 + b), (54, 70.5 + b), (58.5, 74 + b)), (57, 78 + b),
                           ((52, 76 + b), (44, 76 + b), (39, 78 + b))))
        a.part(band, t, shade=sh(t), shade_off=1.2, line=ln(t), lw=0.6)
        for x in (44.5, 51.5):
            a.part(a.rrect(x - 2.2, 75 + b, x + 2.2, 86 + b, 1.2), t, shade=sh(t), shade_off=1.0, line=ln(t), lw=0.6)
    if 'strap' in d.get('extras', []):
        a.stroke([(38, 74 + b), (57, 94 + b)], 2.2, (110, 76, 56))


def backpack_back(a, d, b):
    c = d.get('pack', (184, 96, 72))
    m = a.rrect(37, 75 + b, 59, 97 + b, 5)
    a.part(m, c, shade=sh(c), shade_off=2.0, hi=hi(c), line=ln(c), lw=0.8)
    pocket = a.rrect(40.5, 85 + b, 55.5, 95 + b, 3)
    a.part(pocket, darker(c, 0.1), shade=sh(c), shade_off=1.0, line=ln(c), lw=0.6)
    a.stroke([(41, 80 + b), (55, 80 + b)], 0.6, darker(c, 0.35), 0.7)


# ---------------------------------------------------------------------------
# views
# ---------------------------------------------------------------------------
def draw_front(d, p, view, scale=1):
    a = Art(FW, FH, SS * scale)
    expr = p.get('expr', 'normal')
    b = p['bob']
    skin = d['skin']
    hc = d['hair']
    hv = hair_front_view(a, d, b) if view == 'down' else None
    if view == 'down' and d['hair_style'] == 'long':
        a.part(hv['back'], sh(hc), shade=darker(hc, 0.35), shade_off=2.0, line=ln(hc), lw=0.8)
    if view == 'up' and d['hair_style'] == 'long':
        pass
    sw = p['swing'] if view == 'down' else -p['swing']
    atk = p.get('attack')
    if atk and atk['layer'] == 'under':
        attack_arm(a, d, b, (60.4, 77.5), atk)
    if d.get('bottom_style') == 'skirt':
        legs_front(a, d, p)
        skirt_front(a, d, b)
    else:
        legs_front(a, d, p)
    torso_front(a, d, b, view)
    sleeve = d.get('sleeve', d['top'] if d.get('top_style') not in ('overalls', 'vest', 'apron') else d['inner'])
    sleeve_len = d.get('sleeve_len', 1.0)
    arm_front(a, d, b, 35.6, 32.6 + sw * 0.8, 93.5 - 2.2 * max(sw, 0) + 0.8 * max(-sw, 0), sleeve, sleeve_len)
    if not atk:
        arm_front(a, d, b, 60.4, 63.4 - sw * 0.8, 93.5 - 2.2 * max(-sw, 0) + 0.8 * max(sw, 0), sleeve, sleeve_len)
    if view == 'up' and 'backpack' in d.get('extras', []):
        backpack_back(a, d, b)
    if atk and atk['layer'] == 'back':
        attack_arm(a, d, b, (60.4, 77.5), atk)
    neck = a.rrect(43.5, 63 + b, 52.5, 74 + b, 3)
    a.part(neck, sh(skin), line=ln(skin), lw=0.6)
    head = a.poly(head_path(b))
    if view == 'down':
        if d['hair_style'] != 'long':
            a.part(hv['back'], sh(hc), shade=darker(hc, 0.3), shade_off=2.0, line=ln(hc), lw=0.8)
        a.part(head, skin, shade=sh(skin), shade_off=2.2, hi=lighter(skin, 0.35), hi_off=1.4, line=ln(skin), lw=0.8)
        face_front(a, d, b, expr)
        front = hv['front']
        hair_shadow = a.inter(a.sub(a.shift(front, 0.6, 2.0), front), head)
        a.paint(hair_shadow, darker(skin, 0.28), 0.8)
        draw_hair(a, d, front, b)
        face_overlay(a, d, b, expr)
    else:
        for ex in (24.8, 71.2):
            ear = a.ellipse(ex, 52.5 + b, 3.3, 4.5)
            a.part(ear, skin, shade=sh(skin), shade_off=1.0, line=ln(skin), lw=0.6)
        a.part(head, skin, shade=sh(skin), shade_off=2.0, line=ln(skin), lw=0.8)
        hb = hair_back_view(a, d, b)
        draw_hair(a, d, hb, b, back=True)
        if d['hair_style'] == 'long':
            arm_front(a, d, b, 35.6, 32.6 + sw * 0.8, 93.5 - 2.2 * max(sw, 0) + 0.8 * max(-sw, 0), sleeve, sleeve_len)
            if not atk:
                arm_front(a, d, b, 60.4, 63.4 - sw * 0.8, 93.5 - 2.2 * max(-sw, 0) + 0.8 * max(sw, 0), sleeve, sleeve_len)
    if view == 'down' and 'backpack' in d.get('extras', []):
        for x0, x1 in ((38.5, 40.5), (57.5, 55.5)):
            a.stroke([(x0, 74 + b), (x1, 90 + b)], 2.4, d.get('pack', (184, 96, 72)))
    hat(a, d, b, view)
    if atk and atk['layer'] == 'front':
        attack_arm(a, d, b, (60.4, 77.5), atk)
    a.outline(1.05, OUTLINE)
    return a.image(scale)


def draw_hair(a, d, m, b, back=False, cx=48.0):
    hc = d['hair']
    a.part(m, hc, shade=darker(hc, 0.28), shade_off=2.4, hi=None, line=ln(hc), lw=0.85)
    # Dashed "angel ring" shine: short tangential strokes along the crown, strongest top-left.
    shine = a.empty()
    for k, ang in enumerate(np.linspace(np.radians(200), np.radians(318), 9)):
        r = 17.5 + (0.8 if k % 2 else -0.4)
        half = np.radians(4.2)
        p0 = (cx - 1 + np.cos(ang - half) * r * 1.08, 41 + b + np.sin(ang - half) * r * 0.78)
        p1 = (cx - 1 + np.cos(ang + half) * r * 1.08, 41 + b + np.sin(ang + half) * r * 0.78)
        shine = np.maximum(shine, a.line([p0, p1], 1.9 if k < 5 else 1.4))
    a.paint(a.inter(shine, a.erode(m, 1.0)), lighter(hc, 0.45), 0.55)
    if a.ss >= 12 and not back:
        # portrait resolution: a few hair strands so large hair masses are not flat
        for x0, y0, x1, y1 in ((36, 27, 31, 44), (43, 25, 41, 42), (54, 25, 56, 42), (61, 27, 66, 44), (28, 34, 25, 52), (68, 34, 71, 52)):
            a.stroke(path((x0, y0 + b), ((x0 + (x1 - x0) * 0.2, y0 + 6 + b), (x1 - (x1 - x0) * 0.2, y1 - 6 + b), (x1, y1 + b))),
                     0.28, darker(hc, 0.3), 0.45, clip=a.erode(m, 0.4))
    if d['hair_style'] == 'perm':
        rng = np.random.default_rng(7)
        curls = a.empty()
        for _ in range(26):
            x, y = rng.uniform(26, 70), rng.uniform(22, 56) + b
            arc = a.sub(a.ellipse(x, y, 2.6, 2.3), a.ellipse(x + 0.6, y - 0.5, 2.0, 1.8))
            curls = np.maximum(curls, arc)
        a.paint(a.inter(curls, a.erode(m, 0.6)), darker(hc, 0.3), 0.7)
    if back:
        for x0, x1 in ((40, 36), (48, 48), (56, 60)):
            a.stroke(path((x0, 30 + b), ((x0 - 1, 42 + b), (x1, 50 + b), (x1, 58 + b))), 0.6, darker(hc, 0.35), 0.55, clip=m)
    if d['hair_style'] == 'long' and not back:
        clip = (216, 176, 72)
        cm = a.rrect(60, 34.5 + b, 67, 38.5 + b, 1.5)
        a.part(cm, clip, shade=sh(clip), shade_off=0.8, line=ln(clip), lw=0.5)


def draw_side(d, p):
    a = Art(FW, FH)
    b = p['bob']
    skin = d['skin']
    hc = d['hair']
    s = p['stride']
    style = d.get('bottom_style', 'pants')
    pc, shoe = d['bottom'], d['shoes']
    if d['hair_style'] == 'long':
        pass
    sleeve = d.get('sleeve', d['top'] if d.get('top_style') not in ('overalls', 'vest', 'apron') else d['inner'])

    def leg(foot_x, lift, far):
        hipx, hipy = 48.0, 95 + b
        fy = 111.5 - lift
        col = darker(pc, 0.18) if far else pc
        if style == 'skirt':
            lm = a.line([(hipx + (foot_x - 48) * 0.3, 104 + b), (foot_x, fy - 1.5)], 6.0)
            a.part(lm, darker(skin, 0.1) if far else skin, shade=sh(skin), shade_off=1.0, line=ln(skin), lw=0.6)
        elif style == 'shorts':
            lm = a.line([(hipx + (foot_x - 48) * 0.35, 100 + b), (foot_x, fy - 1.5)], 6.4)
            a.part(lm, darker(skin, 0.1) if far else skin, shade=sh(skin), shade_off=1.0, line=ln(skin), lw=0.6)
            top = a.line([(hipx, hipy), (hipx + (foot_x - 48) * 0.4, 101 + b)], 10)
            a.part(top, col, shade=sh(col), shade_off=1.4, line=ln(col), lw=0.8)
        else:
            wdt = 11.0 if style == 'momppae' else 9.6
            lm = a.line([(hipx, hipy), (foot_x, fy - 2.0)], wdt)
            a.part(lm, col, shade=sh(col), shade_off=1.6, hi=None if far else hi(col), hi_off=0.9, line=ln(col), lw=0.8)
            if style == 'momppae':
                pattern_dots(a, lm, lighter(col, 0.45), spacing=5.2, r=0.8, seed=int(foot_x * 3))
        sc = darker(shoe, 0.15) if far else shoe
        if d.get('boots'):
            fm = a.union(a.rrect(foot_x - 4.8, fy - 8, foot_x + 4.2, fy + 0.5, 2.2), a.ellipse(foot_x - 2.0, fy, 7.0, 3.5))
        else:
            fm = a.ellipse(foot_x - 2.2, fy, 6.8, 3.7)
        a.part(fm, sc, shade=sh(sc), shade_off=1.3, hi=hi(sc), hi_off=0.8, line=ln(sc), lw=0.8)

    near_x = 48 - 6.5 * s
    far_x = 48 + 6.5 * s
    arm_sw = s

    # far arm (behind body)
    fa_hand = (48 + 7 * arm_sw, 91.5 + b)
    far_arm = a.line([(49, 77.5 + b), fa_hand], 8.2)
    a.part(far_arm, darker(sleeve, 0.2), line=ln(sleeve), lw=0.8)
    a.part(a.ellipse(fa_hand[0], fa_hand[1] + 1.5, 3.8, 4.0), darker(skin, 0.12), line=ln(skin), lw=0.6)

    leg(far_x, p['lift_far'], True)
    leg(near_x, p['lift_near'], False)
    if style == 'skirt':
        sk = a.poly(path((39, 91 + b), (57, 91 + b), ((59, 98 + b), (61, 104 + b), (61.5, 108 + b)),
                         ((52, 110 + b), (40, 110 + b), (33.5, 108 + b)), ((35, 101 + b), (37, 96 + b), (39, 91 + b))))
        a.part(sk, pc, shade=sh(pc), shade_off=2.2, hi=hi(pc), line=ln(pc), lw=0.8)

    top = d['top']
    torso = a.poly(path((38.5, 78 + b), ((39, 73.5 + b), (44, 72.2 + b), (48, 72.2 + b)), ((53, 72.2 + b), (58, 74 + b), (58.5, 79 + b)),
                        (59.5, 96 + b), (37.5, 96 + b)))
    st = d.get('top_style', 'tee')
    body_col = d['inner'] if st == 'overalls' else top
    a.part(torso, body_col, shade=sh(body_col), shade_off=2.2, hi=hi(body_col), hi_off=1.0, line=ln(body_col), lw=0.8)
    if st == 'blouse':
        pattern_dots(a, torso, lighter(top, 0.5), spacing=6.0, r=0.95, seed=5)
    if st == 'jacket':
        inner = a.poly(offset_pts([(38.2, 76), (42, 73), (41, 90), (37.6, 94)], 0, b))
        a.part(inner, d['inner'], shade=sh(d['inner']), shade_off=0.8, line=ln(d['inner']), lw=0.5)
    elif st == 'vest':
        v = a.poly(offset_pts([(40.5, 74), (58.5, 74), (59.5, 96), (38, 96)], 0, b))
        a.part(v, top, shade=sh(top), shade_off=2.0, hi=hi(top), line=ln(top), lw=0.8)
    elif st == 'apron':
        ap = a.poly(path((37.6, 80 + b), (42.5, 80 + b), (42.2, 95 + b), ((41.5, 100 + b), (40.5, 104 + b), (39.5, 106.5 + b)),
                         (34.8, 105.5 + b), ((35.6, 101 + b), (36.8, 97 + b), (37.2, 94 + b))))
        a.part(ap, d['apron'], shade=sh(d['apron']), shade_off=1.0, line=ln(d['apron']), lw=0.7)
        a.stroke([(40, 88 + b), (58.5, 88 + b)], 1.6, d['apron'])
    elif st == 'overalls':
        bib = a.poly(offset_pts([(37.8, 81), (45, 81), (46, 97), (37.6, 97)], 0, b))
        a.part(bib, top, shade=sh(top), shade_off=1.2, line=ln(top), lw=0.7)
        a.stroke([(43, 81 + b), (52, 73 + b)], 2.6, top)
        a.part(a.rrect(37.5, 91 + b, 59.5, 98 + b, 2), top, shade=sh(top), shade_off=1.2, line=ln(top), lw=0.7)
    if 'towel' in d.get('extras', []):
        t = (246, 244, 236)
        band = a.poly(path((39, 75 + b), ((44, 71 + b), (54, 71 + b), (57.5, 74 + b)), (56, 78 + b), ((50, 76 + b), (44, 76.5 + b), (40, 79 + b))))
        a.part(band, t, shade=sh(t), shade_off=1.0, line=ln(t), lw=0.6)
        a.part(a.rrect(38, 76 + b, 42.5, 86 + b, 1.2), t, shade=sh(t), shade_off=0.8, line=ln(t), lw=0.6)
    if 'backpack' in d.get('extras', []):
        c = d.get('pack', (184, 96, 72))
        pm = a.rrect(55, 75 + b, 66, 96 + b, 4)
        a.part(pm, c, shade=sh(c), shade_off=1.8, hi=hi(c), line=ln(c), lw=0.8)
        a.stroke([(50, 73 + b), (52, 92 + b)], 2.4, c)

    atk = p.get('attack')
    if atk and atk['layer'] in ('under', 'back'):
        attack_arm(a, d, b, (48, 77.5), atk)
    neck = a.rrect(44, 63 + b, 52, 74 + b, 3)
    a.part(neck, sh(skin), line=ln(skin), lw=0.6)
    head = a.poly(head_path(b))
    a.part(head, skin, shade=sh(skin), shade_off=2.2, hi=lighter(skin, 0.35), hi_off=1.4, line=ln(skin), lw=0.8)
    face_side(a, d, b)
    hm = hair_side_view(a, d, b)
    hair_shadow = a.inter(a.sub(a.shift(hm, -0.4, 2.0), hm), head)
    a.paint(hair_shadow, darker(skin, 0.28), 0.75)
    draw_hair(a, d, hm, b, cx=50)
    hat(a, d, b, 'side')

    if atk:
        if atk['layer'] == 'front':
            attack_arm(a, d, b, (48, 77.5), atk)
        a.outline(1.05, OUTLINE)
        return a.image()

    # near arm (in front)
    hand = (48 - 7 * arm_sw, 92 + b)
    sleeve_len = d.get('sleeve_len', 1.0)
    mid = (48 + (hand[0] - 48) * sleeve_len, 77.5 + b + (hand[1] - 77.5 - b) * sleeve_len)
    if sleeve_len < 1.0:
        fore = a.line([mid, (hand[0], hand[1] - 1.0)], 6.0)
        a.part(fore, skin, shade=sh(skin), shade_off=1.0, line=ln(skin), lw=0.6)
    near_arm = a.line([(48, 77.5 + b), mid], 8.4)
    a.part(near_arm, sleeve, shade=sh(sleeve), shade_off=1.6, hi=hi(sleeve), hi_off=0.9, line=ln(sleeve), lw=0.8)
    a.part(a.ellipse(hand[0], hand[1] + 1.5, 4.0, 4.2), skin, shade=sh(skin), shade_off=1.0, line=ln(skin), lw=0.7)
    a.outline(1.05, OUTLINE)
    return a.image()


def sword(a, hx, hy, ang):
    rad = np.radians(ang)
    dx, dy = np.cos(rad), np.sin(rad)
    px, py = -dy, dx
    L, w = 31.0, 2.7
    b0 = (hx + dx * 4, hy + dy * 4)
    t0 = (hx + dx * (4 + L), hy + dy * (4 + L))
    sh0 = (t0[0] - dx * 6, t0[1] - dy * 6)
    blade = a.poly([(b0[0] + px * w, b0[1] + py * w), (sh0[0] + px * w, sh0[1] + py * w), t0,
                    (sh0[0] - px * w, sh0[1] - py * w), (b0[0] - px * w, b0[1] - py * w)])
    a.paint(blade, (196, 206, 222))
    half = a.poly([(b0[0], b0[1]), (sh0[0], sh0[1]), t0, (sh0[0] + px * w, sh0[1] + py * w), (b0[0] + px * w, b0[1] + py * w)])
    a.paint(half, (246, 250, 255), 0.9)
    a.stroke([(b0[0] + dx * 2, b0[1] + dy * 2), (sh0[0] - dx * 4, sh0[1] - dy * 4)], 0.7, (140, 152, 176), 0.8)
    a.paint(a.sub(blade, a.erode(blade, 0.8)), (60, 66, 88))
    g0 = (hx + dx * 3.2, hy + dy * 3.2)
    guard = a.line([(g0[0] - px * 6, g0[1] - py * 6), (g0[0] + px * 6, g0[1] + py * 6)], 2.8)
    a.part(guard, (226, 186, 92), line=(110, 80, 40), lw=0.6)
    grip = a.line([(hx - dx * 1, hy - dy * 1), (hx - dx * 6, hy - dy * 6)], 3.0)
    a.part(grip, (116, 74, 50), line=(60, 40, 30), lw=0.6)
    a.part(a.ellipse(hx - dx * 7.4, hy - dy * 7.4, 2.4, 2.4), (226, 186, 92), line=(110, 80, 40), lw=0.6)


def attack_arm(a, d, b, shoulder, atk):
    skin = d['skin']
    sleeve = d.get('sleeve', d['top'] if d.get('top_style') not in ('overalls', 'vest', 'apron') else d['inner'])
    hx, hy = atk['hand'][0], atk['hand'][1] + b
    arm = a.line([(shoulder[0], shoulder[1] + b), (hx, hy)], 8.4)
    a.part(arm, sleeve, shade=sh(sleeve), shade_off=1.6, hi=hi(sleeve), hi_off=0.9, line=ln(sleeve), lw=0.8)
    sword(a, hx, hy, atk['ang'])
    a.part(a.ellipse(hx, hy, 4.1, 4.3), skin, shade=sh(skin), shade_off=1.0, line=ln(skin), lw=0.7)


# windup -> raise -> swing through -> strike -> follow-through
ATTACK_POSES = {
    'down': [dict(hand=(69, 69), ang=-64, layer='back'), dict(hand=(71, 64), ang=-82, layer='back'),
             dict(hand=(63, 80), ang=24, layer='front'), dict(hand=(50, 92), ang=148, layer='front'),
             dict(hand=(37, 96), ang=170, layer='front')],
    'up': [dict(hand=(69, 67), ang=-78, layer='back'), dict(hand=(70, 62), ang=-94, layer='back'),
           dict(hand=(60, 68), ang=-116, layer='back'), dict(hand=(50, 77), ang=-140, layer='under'),
           dict(hand=(40, 84), ang=-158, layer='under')],
    'side': [dict(hand=(59, 73), ang=-48, layer='front'), dict(hand=(61, 67), ang=-72, layer='front'),
             dict(hand=(46, 63), ang=-112, layer='front'), dict(hand=(29, 80), ang=192, layer='front'),
             dict(hand=(31, 95), ang=150, layer='front')],
}


def attack_sprite(view, i):
    d = CAST['player']
    p = dict(idle_pose(0))
    p['attack'] = ATTACK_POSES[view][i]
    p['bob'] = (0.0, -0.3, 0.6, 0.9, 0.5)[i]
    img = draw_side(d, p) if view == 'side' else draw_front(d, p, view)
    return img, (FW / 2, 116), (0, 0)


def frame_sprite(name, view, kind, k):
    pose = idle_pose(k) if kind == 'idle' else walk_pose(k)
    return draw_frame(CAST[name], view, pose), (FW / 2, 116), (0, 0)


def draw_frame(d, view, pose):
    img = draw_front(d, pose, view) if view in ('down', 'up') else draw_side(d, pose)
    sc = d.get('scale', 1.0)
    if sc != 1.0:
        w, h = int(round(FW * sc)), int(round(FH * sc))
        small = img.resize((w, h), Image.LANCZOS)
        out = Image.new('RGBA', (FW, FH), (0, 0, 0, 0))
        out.alpha_composite(small, ((FW - w) // 2, FH - h - int(round(4 * (1 - sc)))))
        img = out
    return img


VIEWS = ('down', 'up', 'side')


def build_sheet(d):
    """Returns {(view, frame): Image}."""
    frames = {}
    for v in VIEWS:
        for i, p in enumerate(POSES):
            frames[(v, i)] = draw_frame(d, v, p)
    return frames


# ---------------------------------------------------------------------------
# cast
# ---------------------------------------------------------------------------
CAST = {
    'player': dict(skin=(252, 226, 206), hair=(86, 58, 50), hair_style='short', eye=(60, 84, 128),
                   top=(64, 92, 150), top_style='jacket', inner=(246, 244, 238),
                   bottom=(176, 156, 124), bottom_style='pants', shoes=(236, 232, 226),
                   extras=['backpack'], pack=(196, 104, 74)),
    'elder': dict(skin=(246, 214, 190), hair=(196, 194, 198), hair_style='grey_short', eye=(90, 70, 60), eyes='soft',
                  top=(146, 104, 72), top_style='vest', inner=(222, 232, 242), bottom=(84, 82, 94), shoes=(104, 72, 52),
                  extras=['glasses', 'mustache', 'wrinkles'], thick_brows=True, wide=True),
    'sohee': dict(skin=(253, 230, 214), hair=(132, 78, 58), hair_style='long', eye=(120, 78, 58),
                  top=(246, 238, 222), top_style='apron', inner=(246, 238, 222), apron=(98, 152, 116),
                  bottom=(92, 112, 158), shoes=(186, 116, 92), blush=True),
    'deokbae': dict(skin=(228, 184, 146), hair=(48, 42, 46), hair_style='straw', hat='straw', eye=(70, 56, 50), eyes='soft',
                    top=(74, 104, 146), top_style='overalls', inner=(204, 194, 170), sleeve=(204, 194, 170),
                    bottom=(74, 104, 146), shoes=(76, 100, 78), boots=True, extras=['towel'], thick_brows=True, wide=True),
    'sunja': dict(skin=(244, 212, 188), hair=(190, 184, 196), hair_style='perm', eye=(90, 70, 60), eyes='smile',
                  top=(234, 150, 172), top_style='blouse', bottom=(128, 96, 158), bottom_style='momppae',
                  shoes=(232, 230, 224), extras=['wrinkles'], sleeve_len=0.75, blush=True),
    'kid': dict(skin=(252, 224, 200), hair=(66, 50, 44), hair_style='cap', hat='cap', eye=(70, 60, 50),
                top=(244, 202, 84), top_style='tee', bottom=(76, 110, 170), bottom_style='shorts', shoes=(226, 84, 70),
                sleeve_len=0.6, scale=0.8),
    'woman': dict(skin=(250, 222, 204), hair=(54, 44, 52), hair_style='bob', eye=(80, 60, 60),
                  top=(214, 188, 156), top_style='jacket', inner=(250, 248, 244), bottom=(64, 74, 108),
                  bottom_style='skirt', shoes=(96, 64, 56), blush=True),
    'man': dict(skin=(240, 206, 178), hair=(40, 38, 44), hair_style='short', eye=(60, 56, 60), eyes='soft',
                top=(112, 146, 112), top_style='tee', bottom=(70, 70, 80), shoes=(80, 66, 60),
                extras=['glasses', 'strap'], sleeve_len=0.62),
}


TASKS = []
for _v in ('down', 'up', 'side'):
    for _n in ('player', 'elder', 'sohee', 'deokbae', 'sunja', 'kid', 'woman', 'man'):
        for _k in range(IDLE_FRAMES):
            TASKS.append((f'{_n}_{_v}_idle_{_k}', 'frame_sprite', (_n, _v, 'idle', _k)))
        for _k in range(WALK_FRAMES):
            TASKS.append((f'{_n}_{_v}_walk_{_k}', 'frame_sprite', (_n, _v, 'walk', _k)))
    for _i in range(ATTACK_FRAMES):
        TASKS.append((f'player_attack_{_v}_{_i}', 'attack_sprite', (_v, _i)))


if __name__ == '__main__':
    import sys
    names = sys.argv[1:] or list(CAST)
    out = sys.argv[0]
    rows = []
    from art import checker_bg
    sheet = Image.new('RGBA', (FW * 5, FH * 3 * len(names)), (0, 0, 0, 0))
    for ci, n in enumerate(names):
        fr = build_sheet(CAST[n])
        for (v, i), im in fr.items():
            sheet.alpha_composite(im, (i * FW, (ci * 3 + VIEWS.index(v)) * FH))
    checker_bg(sheet).save('preview_chars.png')
    print('ok')
