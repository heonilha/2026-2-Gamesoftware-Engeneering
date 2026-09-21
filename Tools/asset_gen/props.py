"""Isometric (2:1 dimetric, 64x32 tile) buildings and upright village props.

Every function returns (image, (anchor_x, anchor_y), (footprint_w, footprint_d)).
The anchor is the sprite pixel that sits on the object's world-space ground center.
"""
import numpy as np
from PIL import Image, ImageDraw, ImageFont

from art import Art, darker, lighter, mix, path

HW, HH = 32.0, 16.0
FONT_B = 'C:/Windows/Fonts/malgunbd.ttf'
OUTL = (50, 36, 50)
SHADOW = (28, 30, 52)


def ln(c):
    return darker(c, 0.5, (40, 18, 44))


def sh(c, t=0.22):
    return darker(c, t)


def lerp3(p, q, t):
    return tuple(p[i] + (q[i] - p[i]) * t for i in range(3))


class Iso:
    def __init__(self, fw, fd, top, pad=20, extra=26, ss=4):
        self.fw, self.fd = fw, fd
        self.w = int((fw + fd) * HW + 2 * pad + 2 * extra)
        self.h = int((fw + fd) * HH + top + 2 * pad)
        self.ox = fd * HW + pad + extra
        self.oy = top + pad
        self.a = Art(self.w, self.h, ss)

    def p(self, x, y, z=0.0):
        return (self.ox + (x - y) * HW, self.oy + (x + y) * HH - z)

    def poly(self, pts):
        return self.a.poly([self.p(*q) for q in pts])

    def stroke(self, pts, width, color, alpha=1.0, clip=None):
        return self.a.stroke([self.p(*q) for q in pts], width, color, alpha, clip)

    def lines(self, segs, width):
        img, d = self.a._canvas()
        s = self.a.ss
        for seg in segs:
            d.line([(self.p(*q)[0] * s, self.p(*q)[1] * s) for q in seg], fill=255, width=max(1, int(round(width * s))))
        return self.a._to_mask(img)

    def ys(self, pts):
        v = [self.p(*q)[1] for q in pts]
        return min(v), max(v)

    def finish(self, anchor_world, footprint, outline=1.1):
        if outline:
            self.a.outline(outline, OUTL)
        img = self.a.image()
        bbox = img.getbbox()
        ax, ay = self.p(*anchor_world)
        return img.crop(bbox), (ax - bbox[0], ay - bbox[1]), footprint


class Wall:
    """side 'L' = plane y=pos (faces screen down-left, lit); 'R' = plane x=pos (faces down-right, shaded)."""

    def __init__(self, iso, side, pos):
        self.I, self.side, self.pos = iso, side, pos

    def P(self, u, z):
        return (u, self.pos, z) if self.side == 'L' else (self.pos, u, z)

    def S(self, u, z):
        return self.I.p(*self.P(u, z))

    def rect(self, u0, u1, z0, z1):
        return self.I.poly([self.P(u0, z0), self.P(u1, z0), self.P(u1, z1), self.P(u0, z1)])

    def line(self, u0, z0, u1, z1, w, color, alpha=1.0, clip=None):
        return self.I.a.stroke([self.S(u0, z0), self.S(u1, z1)], w, color, alpha, clip)

    def out(self, d):
        """World offset pointing away from the wall, toward the camera."""
        return (0, d) if self.side == 'L' else (d, 0)


# ---------------------------------------------------------------------------
# building parts
# ---------------------------------------------------------------------------
def window(W, c, w, z0, h, frame=(250, 246, 238), shutter=None, box=False, glow=True, seed=0):
    a = W.I.a
    u0, u1 = c - w / 2, c + w / 2
    fr = W.rect(u0 - 0.07, u1 + 0.07, z0 - 3, z0 + h + 3)
    a.part(fr, frame, shade=sh(frame), shade_off=0.8, line=ln(frame), lw=0.8)
    g = W.rect(u0, u1, z0, z0 + h)
    ytop, ybot = W.S(c, z0 + h)[1], W.S(c, z0)[1]
    a.paint_grad(g, (128, 170, 206), (255, 206, 132) if glow else (92, 120, 152), a.vgrad(ytop, ybot))
    a.paint(a.inter(a.sub(g, a.shift(g, 0, 3)), g), (50, 40, 70), 0.4)
    streak = a.inter(W.I.poly([W.P(u0 + w * 0.2, z0 + h), W.P(u0 + w * 0.42, z0 + h), W.P(u0 + w * 0.12, z0), W.P(u0 - w * 0.1, z0)]), g)
    a.paint(streak, (255, 255, 255), 0.28)
    W.line(c, z0, c, z0 + h, 1.6, frame)
    W.line(u0, z0 + h * 0.52, u1, z0 + h * 0.52, 1.6, frame)
    sill = W.rect(u0 - 0.12, u1 + 0.12, z0 - 7, z0 - 2)
    a.part(sill, frame, shade=sh(frame), shade_off=0.8, line=ln(frame), lw=0.7)
    if shutter:
        for su0, su1 in ((u0 - 0.1 - w * 0.4, u0 - 0.11), (u1 + 0.11, u1 + 0.1 + w * 0.4)):
            s = W.rect(su0, su1, z0 - 2, z0 + h + 2)
            a.part(s, shutter, shade=sh(shutter), shade_off=0.8, hi=lighter(shutter, 0.2), hi_off=0.6, line=ln(shutter), lw=0.7)
            segs = []
            for k in range(1, 7):
                zz = z0 - 2 + (h + 4) * k / 7
                segs.append([W.P(su0 + 0.02, zz), W.P(su1 - 0.02, zz)])
            a.paint(a.inter(W.I.lines(segs, 0.7), s), darker(shutter, 0.3), 0.7)
    if box:
        bx = W.rect(u0 - 0.06, u1 + 0.06, z0 - 16, z0 - 7)
        a.part(bx, (150, 100, 66), shade=sh((150, 100, 66)), shade_off=0.8, line=ln((150, 100, 66)), lw=0.7)
        layer, d = a.new_layer()
        rng = np.random.default_rng(seed)
        for _ in range(22):
            x, y = W.S(u0 + (u1 - u0) * rng.uniform(0, 1), z0 - 7 + rng.uniform(-1, 5))
            a.dot(d, x, y, 2.6, 2.2, mix((60, 124, 70), (110, 170, 90), rng.uniform()))
        for _ in range(12):
            x, y = W.S(u0 + (u1 - u0) * rng.uniform(0.05, 0.95), z0 - 5 + rng.uniform(0, 6))
            col = [(236, 88, 100), (250, 170, 190), (252, 214, 90), (250, 250, 244)][rng.integers(0, 4)]
            a.dot(d, x, y, 1.9, 1.7, col)
        a.composite_layer(layer)


def door(W, c, w, h, color, frame=(240, 232, 216), glass=True, double=False):
    a = W.I.a
    u0, u1 = c - w / 2, c + w / 2
    fr = W.rect(u0 - 0.08, u1 + 0.08, 0, h + 5)
    a.part(fr, frame, shade=sh(frame), shade_off=0.8, line=ln(frame), lw=0.8)
    dm = W.rect(u0, u1, 0, h)
    a.part(dm, color, shade=sh(color), shade_off=1.4, hi=lighter(color, 0.2), hi_off=0.8, line=ln(color), lw=0.8)
    leaves = [(u0, u1)] if not double else [(u0, c), (c, u1)]
    for (l0, l1) in leaves:
        lw_ = l1 - l0
        for (pz0, pz1) in ((8, h * 0.45), (h * 0.52, h - 8)):
            p = W.rect(l0 + lw_ * 0.16, l1 - lw_ * 0.16, pz0, pz1)
            if glass and pz0 > 10:
                a.paint_grad(p, (140, 180, 214), (255, 212, 146), a.vgrad(W.S((l0 + l1) / 2, pz1)[1], W.S((l0 + l1) / 2, pz0)[1]))
            a.paint(a.sub(p, a.erode(p, 0.8)), darker(color, 0.32), 0.8)
        if double:
            W.line(c, 0, c, h, 1.2, darker(color, 0.35))
    kx, ky = W.S(u1 - w * (0.14 if not double else 0.56), h * 0.46)
    a.part(a.ellipse(kx, ky, 1.9, 1.9), (234, 200, 110), line=(120, 90, 40), lw=0.5)
    ox, oy = W.out(0.0)
    I = W.I
    d0, d1 = W.out(0.42)
    base = [W.P(u0 - 0.2, 0), W.P(u1 + 0.2, 0)]
    top = [(q[0], q[1], 5) for q in base]
    front = [(q[0] + d0, q[1] + d1, 5) for q in base]
    slab_top = I.poly([top[0], top[1], front[1], front[0]])
    slab_side = I.poly([front[0], front[1], (front[1][0], front[1][1], 0), (front[0][0], front[0][1], 0)])
    stone = (178, 172, 168)
    a.part(slab_side, darker(stone, 0.25), line=ln(stone), lw=0.7)
    a.part(slab_top, stone, hi=lighter(stone, 0.2), hi_off=0.6, line=ln(stone), lw=0.7)


def sign_image(text, bg, fg, w_px, h_px, border=(90, 60, 40), ss=4):
    img = Image.new('RGBA', (int(w_px * ss), int(h_px * ss)), (0, 0, 0, 0))
    d = ImageDraw.Draw(img)
    r = int(4 * ss)
    d.rounded_rectangle([0, 0, img.size[0] - 1, img.size[1] - 1], radius=r, fill=border + (255,))
    b = int(2.2 * ss)
    d.rounded_rectangle([b, b, img.size[0] - 1 - b, img.size[1] - 1 - b], radius=r - b // 2, fill=bg + (255,))
    size = int(h_px * 0.58 * ss)
    font = ImageFont.truetype(FONT_B, size)
    while True:
        bb = d.textbbox((0, 0), text, font=font)
        if bb[2] - bb[0] < img.size[0] * 0.86 or size < 8:
            break
        size -= 2
        font = ImageFont.truetype(FONT_B, size)
    tw, th = bb[2] - bb[0], bb[3] - bb[1]
    d.text(((img.size[0] - tw) / 2 - bb[0], (img.size[1] - th) / 2 - bb[1]), text, font=font, fill=fg + (255,))
    return img


def wall_sign(W, c, z0, w_tiles, h, text, bg, fg, border=(96, 64, 44)):
    a = W.I.a
    w_px = w_tiles * HW * 1.25
    img = sign_image(text, bg, fg, w_px, h, border, a.ss)
    u0 = c - w_tiles / 2
    o = W.S(u0, z0 + h)
    e1 = W.S(u0 + w_tiles, z0 + h)
    ex = (e1[0] - o[0], e1[1] - o[1])
    a.paste_affine(img, o, ex, (0, h))


def eave_shadow(W, u0, u1, z_top, depth=16):
    a = W.I.a
    m = W.rect(u0, u1, z_top - depth, z_top)
    t = a.vgrad(W.S((u0 + u1) / 2, z_top)[1], W.S((u0 + u1) / 2, z_top - depth)[1])
    a.paint(m * (1 - t), SHADOW, 0.35)


def wall_texture(W, u0, u1, z0, z1, kind, color, clip):
    a = W.I.a
    segs = []
    if kind == 'plank':
        z = z0 + 9
        while z < z1:
            segs.append([W.P(u0, z), W.P(u1, z)])
            z += 9
        a.paint(a.inter(W.I.lines(segs, 0.8), clip), darker(color, 0.28), 0.55)
        hl = [[W.P(u0, zz - 1.4), W.P(u1, zz - 1.4)] for zz in np.arange(z0 + 9, z1, 9)]
        a.paint(a.inter(W.I.lines(hl, 0.7), clip), lighter(color, 0.25), 0.35)
    elif kind == 'vplank':
        u = u0 + 0.22
        while u < u1:
            segs.append([W.P(u, z0), W.P(u, z1)])
            u += 0.22
        a.paint(a.inter(W.I.lines(segs, 0.8), clip), darker(color, 0.3), 0.5)
    elif kind == 'plaster':
        rng = np.random.default_rng(int(u1 * 100 + z1))
        layer, d = a.new_layer()
        for _ in range(int((u1 - u0) * 60)):
            x, y = W.S(rng.uniform(u0, u1), rng.uniform(z0, z1))
            a.dot(d, x, y, rng.uniform(1.5, 4), rng.uniform(1, 2.5), darker(color, 0.12), 0.25)
        a.composite_layer(layer, clip)


def foundation(W, u0, u1, h=12, stone=(150, 146, 146)):
    a = W.I.a
    m = W.rect(u0, u1, 0, h)
    a.part(m, stone, shade=sh(stone), shade_off=0.8, line=ln(stone), lw=0.7)
    segs = [[W.P(u0, h / 2), W.P(u1, h / 2)]]
    k = 0
    u = u0
    while u < u1:
        off = 0.14 if k % 2 else 0
        segs.append([W.P(u + off, 0), W.P(u + off, h / 2)])
        segs.append([W.P(u + 0.07 + off, h / 2), W.P(u + 0.07 + off, h)])
        u += 0.28
        k += 1
    a.paint(a.inter(W.I.lines(segs, 0.7), m), darker(stone, 0.35), 0.7)


def gable_roof(I, fw, fd, wh, rh, oh, color, trim):
    a = I.a
    drop = rh * oh / (fd / 2)
    R0, R1 = (-oh, fd / 2, wh + rh), (fw + oh, fd / 2, wh + rh)
    E0, E1 = (-oh, fd + oh, wh - drop), (fw + oh, fd + oh, wh - drop)
    Bk = (fw + oh, -oh, wh - drop)
    # back slope edge visible only as the bargeboard on the gable side
    front = I.poly([R0, R1, E1, E0])
    y0, y1 = I.ys([R0, R1, E0, E1])
    a.paint_grad(front, lighter(color, 0.14), darker(color, 0.14), a.vgrad(y0, y1))
    n = int(round((fd / 2 + oh) * 6))
    rows, seps = [], []
    m = int(round((fw + 2 * oh) * 5))
    for k in range(1, n + 1):
        t0, t1 = (k - 1) / n, k / n
        if k < n:
            rows.append([lerp3(R0, E0, t1), lerp3(R1, E1, t1)])
        for j in range(m):
            xx = -oh + (fw + 2 * oh) * (j + (0.5 if k % 2 else 0.0)) / m
            p0 = lerp3((xx, R0[1], R0[2]), (xx, E0[1], E0[2]), t0)
            p1 = lerp3((xx, R0[1], R0[2]), (xx, E0[1], E0[2]), t1)
            seps.append([p0, p1])
    rm = I.lines(rows, 1.3)
    a.paint(a.inter(rm, front), darker(color, 0.4), 0.6)
    a.paint(a.inter(a.shift(rm, 0, -1.5), front), lighter(color, 0.25), 0.3)
    a.paint(a.inter(I.lines(seps, 0.8), front), darker(color, 0.35), 0.4)
    fascia = I.poly([E0, E1, (E1[0], E1[1], E1[2] - 6), (E0[0], E0[1], E0[2] - 6)])
    a.part(fascia, trim, shade=sh(trim), shade_off=0.8, line=ln(trim), lw=0.7)
    I.stroke([R0, R1], 5.0, darker(color, 0.3))
    I.stroke([R0, R1], 1.6, lighter(color, 0.3), 0.8)
    I.stroke([R1, E1], 5.5, trim)
    I.stroke([R1, Bk], 5.5, trim)
    I.stroke([R1, E1], 1.2, ln(trim), 0.6)
    I.stroke([R0, E0], 3.0, darker(color, 0.35))
    return front, drop


def chimney(I, cx, cy, z_base, z_top, color=(160, 96, 82)):
    a = I.a
    s = 0.28
    pts = lambda z: [(cx, cy, z), (cx + s, cy, z), (cx + s, cy + s, z), (cx, cy + s, z)]
    left = I.poly([(cx, cy + s, z_base), (cx + s, cy + s, z_base), (cx + s, cy + s, z_top), (cx, cy + s, z_top)])
    right = I.poly([(cx + s, cy, z_base), (cx + s, cy + s, z_base), (cx + s, cy + s, z_top), (cx + s, cy, z_top)])
    top = I.poly(pts(z_top))
    a.part(right, darker(color, 0.25), line=ln(color), lw=0.7)
    a.part(left, color, line=ln(color), lw=0.7)
    for z in range(int(z_base) + 6, int(z_top), 6):
        I.stroke([(cx, cy + s, z), (cx + s, cy + s, z)], 0.6, darker(color, 0.35), 0.6)
    a.part(top, (70, 60, 64), line=ln(color), lw=0.7)
    cap = I.poly([(cx - 0.04, cy - 0.04, z_top + 3), (cx + s + 0.04, cy - 0.04, z_top + 3), (cx + s + 0.04, cy + s + 0.04, z_top + 3), (cx - 0.04, cy + s + 0.04, z_top + 3)])
    a.part(cap, lighter(color, 0.1), line=ln(color), lw=0.7)
    a.paint(a.blur(a.ellipse(I.p(cx + s / 2, cy + s / 2, z_top + 3)[0], I.p(cx + s / 2, cy + s / 2, z_top + 3)[1] - 3, 3, 2), 1), (70, 60, 64), 0.9)


def building_shadow(I, fw, fd, length=1.5):
    m = I.poly([(0, 0, 0), (fw + length, -0.2, 0), (fw + length, fd + 0.1, 0), (0, fd + 0.1, 0)])
    I.a.paint(I.a.blur(m, 3.5), SHADOW, 0.30)


def ao_base(W, u0, u1):
    a = W.I.a
    m = W.rect(u0, u1, 0, 18)
    t = a.vgrad(W.S((u0 + u1) / 2, 18)[1], W.S((u0 + u1) / 2, 0)[1])
    a.paint(m * t, SHADOW, 0.25)


def house(fw, fd, wall, roof, trim=(246, 240, 228), door_col=(126, 84, 62), shutter=None, siding='plank',
          wh=106, rh=66, oh=0.28, windows_l=None, windows_r=None, door_u=None, chim=True, seed=0, sign=None,
          extra=None):
    top = wh + rh + 50
    I = Iso(fw, fd, top)
    a = I.a
    building_shadow(I, fw, fd)
    L, R = Wall(I, 'L', fd), Wall(I, 'R', fw)
    rw = I.poly([(fw, 0, 0), (fw, fd, 0), (fw, fd, wh), (fw, 0, wh)])
    gable = I.poly([(fw, 0, wh), (fw, fd, wh), (fw, fd / 2, wh + rh)])
    right_col = darker(wall, 0.2)
    a.part(a.union(rw, gable), right_col, line=ln(wall), lw=0.8)
    wall_texture(R, 0, fd, 0, wh + rh, siding, right_col, a.union(rw, gable))
    lw_ = I.poly([(0, fd, 0), (fw, fd, 0), (fw, fd, wh), (0, fd, wh)])
    a.part(lw_, wall, hi=lighter(wall, 0.15), hi_off=1.0, line=ln(wall), lw=0.8)
    wall_texture(L, 0, fw, 0, wh, siding, wall, lw_)
    for W_, span in ((L, fw), (R, fd)):
        foundation(W_, 0, span)
        ao_base(W_, 0, span)
    I.stroke([(fw, fd, 0), (fw, fd, wh)], 4.0, trim)
    I.stroke([(fw, fd, 0), (fw, fd, wh)], 1.0, ln(trim), 0.5)
    rng = np.random.default_rng(seed)
    du = door_u if door_u is not None else fw * 0.32
    door(L, du, 0.78, 88, door_col)
    for c in (windows_l if windows_l is not None else [fw * 0.72]):
        window(L, c, 0.62, 46, 38, shutter=shutter, box=True, seed=int(rng.integers(1000)))
    for c in (windows_r if windows_r is not None else [fd / 2]):
        window(R, c, 0.6, 46, 38, shutter=shutter, glow=True)
    gx, gy = I.p(fw, fd / 2, wh + rh * 0.38)
    gw = a.ellipse(gx, gy, 6.5, 8.5)
    a.part(gw, (246, 240, 228), line=ln(wall), lw=0.8)
    a.paint_grad(a.erode(gw, 1.6), (130, 170, 206), (255, 206, 132), a.vgrad(gy - 7, gy + 7))
    if sign:
        wall_sign(L, *sign)
    if extra:
        extra(I, L, R)
    eave_shadow(L, 0, fw, wh, 18)
    front, drop = gable_roof(I, fw, fd, wh, rh, oh, roof, trim)
    if chim:
        cy = fd * 0.62
        zb = wh + rh * (1 - (cy - fd / 2) / (fd / 2 + oh)) - 4
        chimney(I, fw * 0.24, cy, zb, wh + rh + 18)
    return I.finish((fw / 2, fd / 2, 0), (fw, fd))


def shop_awning(I, L, R):
    a = I.a
    fw = I.fw
    u0, u1, zt, zb, depth = 0.4, fw - 0.4, 92, 70, 0.85
    stripes = 10
    for k in range(stripes):
        s0 = u0 + (u1 - u0) * k / stripes
        s1 = u0 + (u1 - u0) * (k + 1) / stripes
        col = (214, 72, 66) if k % 2 == 0 else (250, 244, 232)
        q = I.poly([L.P(s0, zt), L.P(s1, zt), (s1, L.pos + depth, zb), (s0, L.pos + depth, zb)])
        a.part(q, col, shade=sh(col), shade_off=0.6)
    for k in range(stripes * 2):
        s0 = u0 + (u1 - u0) * k / (stripes * 2)
        s1 = u0 + (u1 - u0) * (k + 1) / (stripes * 2)
        col = (214, 72, 66) if (k // 2) % 2 == 0 else (250, 244, 232)
        p0, p1 = I.p(s0, L.pos + depth, zb), I.p(s1, L.pos + depth, zb)
        pm = ((p0[0] + p1[0]) / 2, (p0[1] + p1[1]) / 2 + 5)
        scal = a.poly(path(p0, (p1[0], p1[1]), ((p1[0], p1[1] + 2), (pm[0] + 2, pm[1]), pm), ((pm[0] - 2, pm[1]), (p0[0], p0[1] + 2), p0)))
        a.part(scal, darker(col, 0.1), line=ln(col), lw=0.5)
    I.stroke([L.P(u0, zt), L.P(u1, zt)], 2.2, (120, 80, 60))
    edge = [(u0, L.pos + depth, zb), (u1, L.pos + depth, zb)]
    I.stroke(edge, 1.0, (120, 40, 40), 0.7)
    I.stroke([(u0, L.pos, zt), edge[0]], 1.2, (120, 80, 60))
    I.stroke([(u1, L.pos, zt), edge[1]], 1.2, (120, 80, 60))


def village_hall():
    def extra(I, L, R):
        pass
    # Wall is taller than a plain house so the sign above the door clears the roof eave.
    return house(6, 4, (236, 232, 222), (74, 110, 152), trim=(250, 248, 240), door_col=(96, 110, 128), siding='plaster',
                 wh=134, rh=70, windows_l=[1.1, 4.6, 5.5], windows_r=[1.2, 2.8], door_u=2.85,
                 sign=(2.85, 98, 2.4, 24, '마을회관', (250, 250, 246), (40, 60, 110), (60, 80, 120)), seed=4, chim=False)


def shop():
    return house(5, 4, (226, 196, 150), (86, 130, 94), trim=(250, 244, 230), door_col=(110, 150, 120), siding='plank',
                 wh=136, rh=68, windows_l=[3.6], windows_r=[2.0], door_u=1.5,
                 sign=(2.5, 98, 3.0, 24, '햇살상회', (252, 236, 190), (150, 60, 40), (120, 80, 50)), extra=shop_awning, seed=5)


def barn():
    top = 120 + 72 + 50
    return house(5, 4, (178, 72, 60), (78, 74, 82), trim=(246, 240, 232), door_col=(150, 60, 52), siding='vplank',
                 wh=112, rh=76, windows_l=[4.1], windows_r=[2.0], door_u=2.0, chim=False, seed=6)


# ---------------------------------------------------------------------------
# small iso props
# ---------------------------------------------------------------------------
def pavilion():
    fw = fd = 3.0
    I = Iso(fw, fd, 170)
    a = I.a
    building_shadow(I, fw, fd, 1.3)
    wood = (166, 112, 74)
    dz = 16
    d0, d1 = 0.15, 2.85
    top = I.poly([(d0, d0, dz), (d1, d0, dz), (d1, d1, dz), (d0, d1, dz)])
    lf = I.poly([(d0, d1, 0), (d1, d1, 0), (d1, d1, dz), (d0, d1, dz)])
    rf = I.poly([(d1, d0, 0), (d1, d1, 0), (d1, d1, dz), (d1, d0, dz)])
    a.part(rf, darker(wood, 0.3), line=ln(wood), lw=0.7)
    a.part(lf, darker(wood, 0.12), line=ln(wood), lw=0.7)
    a.part(top, lighter(wood, 0.12), line=ln(wood), lw=0.7)
    segs = [[(d0, y, dz), (d1, y, dz)] for y in np.arange(d0 + 0.22, d1, 0.22)]
    a.paint(a.inter(I.lines(segs, 0.7), top), darker(wood, 0.25), 0.55)
    st = (176, 170, 164)
    step = I.poly([(1.0, d1, 7), (2.0, d1, 7), (2.0, d1 + 0.4, 7), (1.0, d1 + 0.4, 7)])
    a.part(I.poly([(1.0, d1 + 0.4, 0), (2.0, d1 + 0.4, 0), (2.0, d1 + 0.4, 7), (1.0, d1 + 0.4, 7)]), darker(st, 0.2), line=ln(st), lw=0.6)
    a.part(step, st, line=ln(st), lw=0.6)
    ph = 66
    pillar_col = (140, 64, 52)
    posts = [(0.35, 0.35), (2.65, 0.35), (0.35, 2.65), (2.65, 2.65)]
    for (px, py) in sorted(posts, key=lambda q: q[0] + q[1]):
        s = 0.1
        l = I.poly([(px - s, py + s, dz), (px + s, py + s, dz), (px + s, py + s, dz + ph), (px - s, py + s, dz + ph)])
        r = I.poly([(px + s, py - s, dz), (px + s, py + s, dz), (px + s, py + s, dz + ph), (px + s, py - s, dz + ph)])
        a.part(r, darker(pillar_col, 0.25), line=ln(pillar_col), lw=0.6)
        a.part(l, pillar_col, line=ln(pillar_col), lw=0.6)
    zb = dz + ph
    beam_col = (70, 142, 122)
    for q0, q1 in (((0.25, 2.65), (2.75, 2.65)), ((2.65, 0.25), (2.65, 2.75))):
        I.stroke([(q0[0], q0[1], zb - 6), (q1[0], q1[1], zb - 6)], 7.0, beam_col)
        I.stroke([(q0[0], q0[1], zb - 3), (q1[0], q1[1], zb - 3)], 1.6, (206, 70, 60))
        I.stroke([(q0[0], q0[1], zb - 9.5), (q1[0], q1[1], zb - 9.5)], 1.2, (240, 210, 110), 0.8)
    oh = 0.5
    zr = zb + 4
    rh = 46
    roof = (82, 88, 102)
    E00, E10, E11, E01 = (-oh, -oh, zr), (fw + oh, -oh, zr), (fw + oh, fd + oh, zr), (-oh, fd + oh, zr)
    R0, R1 = (fw * 0.36, fd / 2, zr + rh), (fw * 0.64, fd / 2, zr + rh)
    rface = I.poly([E10, E11, R1])
    lface = I.poly([E01, E11, R1, R0])
    y0, y1 = I.ys([R0, E11])
    a.paint_grad(rface, darker(roof, 0.05), darker(roof, 0.3), a.vgrad(y0, y1))
    a.paint_grad(lface, lighter(roof, 0.18), darker(roof, 0.05), a.vgrad(y0, y1))
    segs_l, segs_r = [], []
    for k in range(1, 16):
        t = k / 16
        e = lerp3(E01, E11, t)
        r = lerp3(R0, R1, min(1, max(0, (t - 0.18) / 0.64)))
        segs_l.append([e, r])
    for k in range(1, 12):
        t = k / 12
        e = lerp3(E10, E11, t)
        segs_r.append([e, R1])
    a.paint(a.inter(I.lines(segs_l, 1.5), lface), darker(roof, 0.4), 0.65)
    a.paint(a.inter(a.shift(I.lines(segs_l, 1.0), -1.2, 0), lface), lighter(roof, 0.3), 0.35)
    a.paint(a.inter(I.lines(segs_r, 1.5), rface), darker(roof, 0.45), 0.6)
    I.stroke([E01, E11], 3.5, darker(roof, 0.4))
    I.stroke([E10, E11], 3.5, darker(roof, 0.45))
    layer, d = a.new_layer()
    for k in range(17):
        x, y = I.p(*lerp3(E01, E11, k / 16))
        a.dot(d, x, y + 1, 2.4, 2.2, (216, 214, 206))
    a.composite_layer(layer)
    I.stroke([R0, R1], 6.0, (60, 64, 74))
    I.stroke([R0, R1], 2.0, (236, 234, 226), 0.9)
    I.stroke([E11, R1], 5.0, (60, 64, 74))
    I.stroke([E11, R1], 1.6, (236, 234, 226), 0.8)
    I.stroke([E01, R0], 4.0, (60, 64, 74))
    for q in (E01, E11, E10):
        x, y = I.p(*q)
        dx = -1 if q is E01 else (1 if q is E10 else 0.3)
        tip = a.poly(path((x - 6, y + 1), ((x - 2, y + 2), (x + dx * 4, y - 2), (x + dx * 9, y - 10)), ((x + dx * 6, y - 4), (x + 3, y - 4), (x - 6, y + 1))))
        a.part(tip, (60, 64, 74), line=None)
    for q in (R0, R1):
        x, y = I.p(*q)
        ridge_tip = a.poly(path((x - 5, y + 2), ((x - 3, y - 6), (x + 2, y - 9), (x + 6, y - 12)), (x + 3, y + 1)))
        a.part(ridge_tip, (60, 64, 74), line=None)
    return I.finish((fw / 2, fd / 2, 0), (fw, fd))


def well():
    fw = fd = 1.4
    I = Iso(fw, fd, 130, extra=20)
    a = I.a
    cx, cy = fw / 2, fd / 2
    sx, sy = I.p(cx, cy, 0)
    a.paint(a.blur(a.ellipse(sx + 14, sy + 5, 38, 16), 3), SHADOW, 0.3)
    stone = (170, 164, 160)
    rx, ry, hgt = 30, 15, 32
    body = a.union(a.ellipse(sx, sy, rx, ry), a.rect(sx - rx, sy - hgt, sx + rx, sy), a.ellipse(sx, sy - hgt, rx, ry))
    a.paint_grad(body, lighter(stone, 0.18), darker(stone, 0.28), a.hgrad(sx - rx, sx + rx))
    layer, d = a.new_layer()
    for row in range(4):
        yy = sy - hgt + 4 + row * 8
        for k in range(8):
            ang = np.pi * (k + (0.5 if row % 2 else 0)) / 8
            x = sx - np.cos(ang) * rx
            d.line([(x * a.ss, (yy + np.sin(ang) * ry * 0.95) * a.ss), (x * a.ss, (yy + 8 + np.sin(ang) * ry * 0.95) * a.ss)], fill=(90, 84, 90, 170), width=3)
        pts = [((sx + np.cos(t) * rx) * a.ss, (yy + 8 + np.sin(t) * ry) * a.ss) for t in np.linspace(0, np.pi, 30)]
        d.line(pts, fill=(90, 84, 90, 170), width=3)
    a.composite_layer(layer, a.sub(body, a.ellipse(sx, sy - hgt, rx, ry)))
    rim = a.ellipse(sx, sy - hgt, rx, ry)
    a.part(rim, lighter(stone, 0.2), line=ln(stone), lw=0.8)
    a.paint(a.ellipse(sx, sy - hgt + 1.5, rx - 6, ry - 3.5), (40, 64, 84))
    a.paint(a.ellipse(sx - 5, sy - hgt + 0, 8, 2.5), (120, 170, 200), 0.6)
    a.paint(a.sub(body, a.erode(body, 0.8)), ln(stone))
    wood = (140, 96, 64)
    for px in (sx - rx + 3, sx + rx - 3):
        post = a.rrect(px - 3, sy - hgt - 62, px + 3, sy - hgt + 4, 1.5)
        a.part(post, wood, shade=sh(wood), shade_off=1.2, line=ln(wood), lw=0.7)
    a.stroke([(sx - rx + 3, sy - hgt - 48), (sx + rx - 3, sy - hgt - 48)], 3.0, darker(wood, 0.1))
    a.stroke([(sx + 2, sy - hgt - 48), (sx + 2, sy - hgt - 18)], 0.9, (210, 190, 150))
    bucket = a.poly([(sx - 4, sy - hgt - 20), (sx + 8, sy - hgt - 20), (sx + 6.5, sy - hgt - 8), (sx - 2.5, sy - hgt - 8)])
    a.part(bucket, (150, 110, 70), shade=sh((150, 110, 70)), shade_off=1, line=ln(wood), lw=0.6)
    roofc = (170, 80, 64)
    rl = a.poly([(sx - rx - 10, sy - hgt - 54), (sx, sy - hgt - 80), (sx + 4, sy - hgt - 76), (sx - rx - 4, sy - hgt - 48)])
    rr = a.poly([(sx, sy - hgt - 80), (sx + rx + 10, sy - hgt - 54), (sx + rx + 4, sy - hgt - 48), (sx + 4, sy - hgt - 76)])
    a.part(rr, darker(roofc, 0.2), line=ln(roofc), lw=0.8)
    a.part(rl, roofc, hi=lighter(roofc, 0.2), hi_off=1, line=ln(roofc), lw=0.8)
    return I.finish((cx, cy, 0), (fw, fd))


def fence(axis):
    I = Iso(1.0 if axis == 'x' else 0.1, 1.0 if axis == 'y' else 0.1, 50, pad=8, extra=6)
    a = I.a
    wood = (176, 132, 92)
    p0 = (0.0, 0.05, 0) if axis == 'x' else (0.05, 0.0, 0)
    p1 = (1.0, 0.05, 0) if axis == 'x' else (0.05, 1.0, 0)
    for z in (12, 24):
        I.stroke([(p0[0], p0[1], z), (p1[0], p1[1], z)], 4.0, wood)
        I.stroke([(p0[0], p0[1], z + 1.2), (p1[0], p1[1], z + 1.2)], 1.0, lighter(wood, 0.3), 0.7)
    for q in (p0, p1):
        x, y = I.p(*q)
        post = a.rrect(x - 3, y - 32, x + 3, y + 1, 1.2)
        a.part(post, wood, shade=sh(wood), shade_off=1.2, hi=lighter(wood, 0.2), hi_off=0.8, line=ln(wood), lw=0.7)
        a.part(a.poly([(x - 3, y - 32), (x, y - 36), (x + 3, y - 32)]), lighter(wood, 0.1), line=ln(wood), lw=0.6)
    return I.finish((0.5 if axis == 'x' else 0.05, 0.05 if axis == 'x' else 0.5, 0), (0, 0), outline=0.9)


def bench():
    I = Iso(1.4, 0.5, 50, pad=8, extra=6)
    a = I.a
    wood = (170, 118, 78)
    metal = (70, 70, 80)
    for x in (0.12, 1.28):
        I.stroke([(x, 0.45, 0), (x, 0.45, 13)], 2.6, metal)
        I.stroke([(x, 0.05, 0), (x, 0.05, 30)], 2.6, metal)
    seat = I.poly([(0, 0.05, 13), (1.4, 0.05, 13), (1.4, 0.5, 13), (0, 0.5, 13)])
    a.part(seat, wood, hi=lighter(wood, 0.2), hi_off=0.8, line=ln(wood), lw=0.7)
    a.paint(a.inter(I.lines([[(0, y, 13), (1.4, y, 13)] for y in (0.2, 0.35)], 0.7), seat), darker(wood, 0.3), 0.7)
    back = I.poly([(0, 0.05, 18), (1.4, 0.05, 18), (1.4, 0.05, 30), (0, 0.05, 30)])
    a.part(back, darker(wood, 0.08), line=ln(wood), lw=0.7)
    I.stroke([(0, 0.05, 24), (1.4, 0.05, 24)], 0.7, darker(wood, 0.35), 0.7)
    front = I.poly([(0, 0.5, 13), (1.4, 0.5, 13), (1.4, 0.5, 10), (0, 0.5, 10)])
    a.part(front, darker(wood, 0.25), line=ln(wood), lw=0.6)
    return I.finish((0.7, 0.3, 0), (1.4, 0.5), outline=0.9)


def crate(stack=False, produce=None, seed=0):
    I = Iso(1.0, 1.0, 70, pad=8, extra=8)
    a = I.a
    wood = (192, 150, 100)

    def box(x0, y0, z0, s, h):
        top = I.poly([(x0, y0, z0 + h), (x0 + s, y0, z0 + h), (x0 + s, y0 + s, z0 + h), (x0, y0 + s, z0 + h)])
        lf = I.poly([(x0, y0 + s, z0), (x0 + s, y0 + s, z0), (x0 + s, y0 + s, z0 + h), (x0, y0 + s, z0 + h)])
        rf = I.poly([(x0 + s, y0, z0), (x0 + s, y0 + s, z0), (x0 + s, y0 + s, z0 + h), (x0 + s, y0, z0 + h)])
        a.part(rf, darker(wood, 0.25), line=ln(wood), lw=0.7)
        a.part(lf, wood, line=ln(wood), lw=0.7)
        segs = [[(x0, y0 + s, z0 + h * t), (x0 + s, y0 + s, z0 + h * t)] for t in (0.33, 0.66)]
        segs += [[(x0 + s, y0, z0 + h * t), (x0 + s, y0 + s, z0 + h * t)] for t in (0.33, 0.66)]
        a.paint(I.lines(segs, 0.8) * a.union(lf, rf), darker(wood, 0.35), 0.7)
        if produce:
            a.part(top, darker(wood, 0.45), line=ln(wood), lw=0.7)
            layer, d = a.new_layer()
            rng = np.random.default_rng(seed + int(z0))
            for _ in range(16):
                px, py = I.p(x0 + rng.uniform(0.12, s - 0.12), y0 + rng.uniform(0.12, s - 0.12), z0 + h + 2)
                c = produce if rng.uniform() > 0.2 else lighter(produce, 0.2)
                a.dot(d, px, py, 4.2, 3.8, darker(c, 0.35))
                a.dot(d, px - 0.4, py - 0.5, 3.6, 3.2, c)
                a.dot(d, px - 1.2, py - 1.4, 1.2, 1.0, lighter(c, 0.5))
            a.composite_layer(layer)
        else:
            a.part(top, lighter(wood, 0.1), line=ln(wood), lw=0.7)
    box(0.2, 0.2, 0, 0.6, 20)
    if stack:
        box(0.28, 0.28, 20, 0.5, 17)
    return I.finish((0.5, 0.5, 0), (0.8, 0.8), outline=0.9)


def barrel():
    a = Art(40, 56)
    cx, by = 20, 50
    wood = (160, 108, 68)
    a.paint(a.blur(a.ellipse(cx + 5, by, 16, 6), 1.5), SHADOW, 0.3)
    body = a.union(a.ellipse(cx, by - 2, 14, 6), a.poly(path((cx - 14, by - 2), ((cx - 17, by - 18), (cx - 17, by - 26), (cx - 14, by - 40)), (cx + 14, by - 40), ((cx + 17, by - 26), (cx + 17, by - 18), (cx + 14, by - 2)))))
    a.paint_grad(body, lighter(wood, 0.2), darker(wood, 0.3), a.hgrad(cx - 16, cx + 16))
    for x in (-8, -3, 2, 7, 12):
        a.stroke(path((cx + x * 0.9, by - 40), ((cx + x * 1.15, by - 26), (cx + x * 1.15, by - 16), (cx + x * 0.95, by - 2))), 0.7, darker(wood, 0.35), 0.6, clip=body)
    for y in (by - 34, by - 9):
        a.stroke(path((cx - 16, y), ((cx - 8, y + 5), (cx + 8, y + 5), (cx + 16, y))), 2.2, (84, 80, 88), clip=body)
    top = a.ellipse(cx, by - 40, 14, 6)
    a.part(top, darker(wood, 0.15), line=ln(wood), lw=0.8)
    a.paint(a.ellipse(cx, by - 40, 11, 4.2), darker(wood, 0.3), 0.8)
    a.paint(a.sub(body, a.erode(body, 0.8)), ln(wood))
    a.outline(0.9, OUTL)
    return a.image(), (cx, by - 2), (0.5, 0.5)


def haystack():
    a = Art(90, 70)
    cx, by = 45, 62
    c = (228, 192, 104)
    a.paint(a.blur(a.ellipse(cx + 10, by, 40, 10), 2), SHADOW, 0.3)
    m = a.poly(path((cx - 38, by), ((cx - 40, by - 30), (cx - 20, by - 52), (cx, by - 54)), ((cx + 20, by - 52), (cx + 40, by - 30), (cx + 38, by)), ((cx + 10, by + 6), (cx - 10, by + 6), (cx - 38, by))))
    a.part(m, c, shade=sh(c, 0.3), shade_off=6, hi=lighter(c, 0.3), hi_off=3, line=ln(c), lw=0.9)
    rng = np.random.default_rng(3)
    img, d = a._canvas()
    s = a.ss
    for _ in range(90):
        x, y = rng.uniform(cx - 36, cx + 36), rng.uniform(by - 50, by)
        ang = rng.uniform(-0.6, 0.6) + np.pi / 2
        L = rng.uniform(5, 11)
        d.line([(x * s, y * s), ((x + np.cos(ang) * L) * s, (y + np.sin(ang) * L) * s)], fill=255, width=3)
    strands = a._to_mask(img)
    a.paint(a.inter(strands, a.erode(m, 1)), darker(c, 0.25), 0.5)
    a.paint(a.inter(a.shift(strands, -0.6, -0.6), a.erode(m, 1)), lighter(c, 0.35), 0.35)
    a.outline(0.9, OUTL)
    return a.image(), (cx, by - 2), (1.2, 1.2)


def scarecrow():
    a = Art(70, 120)
    cx, by = 35, 114
    wood = (150, 108, 70)
    a.paint(a.blur(a.ellipse(cx + 8, by, 22, 6), 1.5), SHADOW, 0.3)
    a.part(a.rrect(cx - 2.2, by - 86, cx + 2.2, by, 1), wood, shade=sh(wood), shade_off=1, line=ln(wood), lw=0.6)
    a.part(a.rrect(cx - 30, by - 70, cx + 30, by - 65, 1.5), wood, shade=sh(wood), shade_off=1, line=ln(wood), lw=0.6)
    shirt = (98, 132, 180)
    sm = a.poly([(cx - 26, by - 72), (cx + 26, by - 72), (cx + 20, by - 62), (cx + 14, by - 64), (cx + 16, by - 38), (cx - 16, by - 38), (cx - 14, by - 64), (cx - 20, by - 62)])
    a.part(sm, shirt, shade=sh(shirt), shade_off=2, hi=lighter(shirt, 0.2), hi_off=1, line=ln(shirt), lw=0.8)
    segs = []
    for k in range(-24, 26, 6):
        segs.append([(cx + k, by - 72), (cx + k * 0.6, by - 38)])
    img, d = a._canvas()
    for sgm in segs:
        d.line([(x * a.ss, y * a.ss) for x, y in sgm], fill=255, width=4)
    for k in range(-72, -38, 7):
        d.line([((cx - 26) * a.ss, (by + k) * a.ss), ((cx + 26) * a.ss, (by + k) * a.ss)], fill=255, width=4)
    a.paint(a.inter(a._to_mask(img), sm), darker(shirt, 0.3), 0.5)
    straw = (232, 200, 116)
    for sx_ in (-1, 1):
        tuft = a.poly([(cx + sx_ * 26, by - 72), (cx + sx_ * 33, by - 66), (cx + sx_ * 26, by - 64)])
        a.part(tuft, straw, line=ln(straw), lw=0.6)
    head = a.ellipse(cx, by - 82, 11, 11)
    sack = (224, 206, 170)
    a.part(head, sack, shade=sh(sack), shade_off=2, line=ln(sack), lw=0.8)
    for ex in (cx - 4, cx + 4):
        a.stroke([(ex - 1.5, by - 84 - 1.5), (ex + 1.5, by - 84 + 1.5)], 1.0, (60, 40, 40))
        a.stroke([(ex - 1.5, by - 84 + 1.5), (ex + 1.5, by - 84 - 1.5)], 1.0, (60, 40, 40))
    a.stroke(path((cx - 4, by - 77), ((cx - 1, by - 75), (cx + 1, by - 75), (cx + 4, by - 77))), 0.9, (60, 40, 40))
    brim = a.ellipse(cx, by - 90, 18, 5)
    a.part(brim, straw, shade=sh(straw), shade_off=1, line=ln(straw), lw=0.7)
    crown = a.union(a.inter(a.ellipse(cx, by - 94, 9, 8), a.above([(0, by - 91), (70, by - 91)])), a.ellipse(cx, by - 91, 9, 2.5))
    a.part(crown, straw, shade=sh(straw), shade_off=1.5, hi=lighter(straw, 0.3), hi_off=1, line=ln(straw), lw=0.7)
    a.paint(a.inter(crown, a.sub(a.above([(0, by - 91), (70, by - 91)]), a.above([(0, by - 94), (70, by - 94)]))), (190, 64, 54))
    a.outline(0.9, OUTL)
    return a.image(), (cx, by - 1), (0.4, 0.4)


def lamp():
    a = Art(48, 130)
    cx, by = 24, 124
    iron = (60, 62, 74)
    a.paint(a.blur(a.ellipse(cx + 6, by, 12, 4), 1.2), SHADOW, 0.3)
    halo = a.blur(a.ellipse(cx, by - 96, 20, 20), 6)
    a.paint(halo, (255, 214, 140), 0.35)
    a.part(a.rrect(cx - 5, by - 8, cx + 5, by, 1.5), iron, shade=sh(iron), shade_off=1, line=ln(iron), lw=0.6)
    a.part(a.rrect(cx - 2, by - 88, cx + 2, by - 6, 1), iron, shade=sh(iron), shade_off=1, hi=lighter(iron, 0.3), hi_off=0.6, line=ln(iron), lw=0.6)
    lantern = a.poly([(cx - 8, by - 104), (cx + 8, by - 104), (cx + 6, by - 88), (cx - 6, by - 88)])
    a.paint_grad(lantern, (255, 244, 196), (255, 190, 100), a.vgrad(by - 104, by - 88))
    a.paint(a.sub(lantern, a.erode(lantern, 1.2)), iron)
    a.stroke([(cx, by - 104), (cx, by - 88)], 1.0, iron)
    capm = a.poly([(cx - 11, by - 104), (cx, by - 113), (cx + 11, by - 104)])
    a.part(capm, iron, hi=lighter(iron, 0.3), hi_off=0.8, line=ln(iron), lw=0.6)
    a.part(a.ellipse(cx, by - 114, 2, 2), iron)
    a.outline(0.8, OUTL)
    return a.image(), (cx, by - 1), (0.3, 0.3)


def signpost(text, arrow=True, color=(186, 138, 92), left=False):
    a = Art(110, 100)
    cx, by = 55, 94
    a.paint(a.blur(a.ellipse(cx + 6, by, 12, 4), 1.2), SHADOW, 0.3)
    a.part(a.rrect(cx - 3, by - 62, cx + 3, by, 1.2), color, shade=sh(color), shade_off=1, line=ln(color), lw=0.6)
    s = -1 if left else 1  # which way the arrow tip points
    board = a.poly([(cx - 46 * s, by - 78), (cx + 36 * s, by - 78), (cx + 48 * s, by - 66), (cx + 36 * s, by - 54), (cx - 46 * s, by - 54)] if arrow else
                   [(cx - 46, by - 78), (cx + 46, by - 78), (cx + 46, by - 54), (cx - 46, by - 54)])
    a.part(board, lighter(color, 0.15), shade=sh(color), shade_off=1.5, hi=lighter(color, 0.35), hi_off=0.8, line=ln(color), lw=0.8)
    img = Image.new('RGBA', (a.W, a.H), (0, 0, 0, 0))
    d = ImageDraw.Draw(img)
    font = ImageFont.truetype(FONT_B, int(15 * a.ss))
    bb = d.textbbox((0, 0), text, font=font)
    tw = bb[2] - bb[0]
    d.text(((cx - (4 * s if arrow else 0)) * a.ss - tw / 2 - bb[0], (by - 66) * a.ss - (bb[3] - bb[1]) / 2 - bb[1]), text, font=font, fill=(80, 50, 34, 255))
    a.composite_layer(img)
    a.outline(0.9, OUTL)
    return a.image(), (cx, by - 1), (0.3, 0.3)


def bus_sign():
    a = Art(60, 130)
    cx, by = 30, 124
    a.paint(a.blur(a.ellipse(cx + 5, by, 10, 3.5), 1.2), SHADOW, 0.3)
    pole = (190, 194, 200)
    a.part(a.rrect(cx - 2.2, by - 96, cx + 2.2, by, 1), pole, shade=sh(pole), shade_off=1, hi=(255, 255, 255), hi_off=0.6, line=ln(pole), lw=0.6)
    disc = a.ellipse(cx, by - 104, 17, 17)
    a.part(disc, (60, 110, 190), shade=sh((60, 110, 190)), shade_off=2, hi=lighter((60, 110, 190), 0.3), hi_off=1, line=ln((60, 110, 190)), lw=0.8)
    a.paint(a.sub(a.ellipse(cx, by - 104, 14.5, 14.5), a.ellipse(cx, by - 104, 13, 13)), (255, 255, 255), 0.9)
    img = Image.new('RGBA', (a.W, a.H), (0, 0, 0, 0))
    d = ImageDraw.Draw(img)
    font = ImageFont.truetype(FONT_B, int(11 * a.ss))
    bb = d.textbbox((0, 0), '버스', font=font)
    d.text((cx * a.ss - (bb[2] - bb[0]) / 2 - bb[0], (by - 104) * a.ss - (bb[3] - bb[1]) / 2 - bb[1]), '버스', font=font, fill=(255, 255, 255, 255))
    a.composite_layer(img)
    board = a.rrect(cx - 12, by - 80, cx + 12, by - 54, 2)
    a.part(board, (248, 248, 240), line=ln(pole), lw=0.7)
    for k in range(5):
        a.stroke([(cx - 8, by - 75 + k * 4.5), (cx + 8, by - 75 + k * 4.5)], 1.0, (120, 130, 150), 0.7)
    a.outline(0.8, OUTL)
    return a.image(), (cx, by - 1), (0.3, 0.3)


# ---------------------------------------------------------------------------
# vegetation
# ---------------------------------------------------------------------------
def foliage(a, mask, dark, mid, light, rng, count, rmin, rmax, center, radius):
    """Leaf clumps shaded by position: lit from top-left, darker toward bottom-right and underside."""
    layer, d = a.new_layer()
    ys, xs = np.nonzero(mask > 0.5)
    if len(xs) == 0:
        return
    idx = rng.choice(len(xs), size=min(count, len(xs)), replace=False)
    pts = sorted([(xs[i] / a.ss, ys[i] / a.ss) for i in idx], key=lambda p: p[1])
    for (x, y) in pts:
        t = ((x - center[0]) * 0.6 + (y - center[1]) * 1.0) / radius
        t = np.clip(0.5 + t * 0.5 + rng.uniform(-0.18, 0.18), 0, 1)
        col = mix(light, mid, t * 2) if t < 0.5 else mix(mid, dark, (t - 0.5) * 2)
        r = rng.uniform(rmin, rmax)
        a.dot(d, x + 0.8, y + 0.9, r, r * 0.85, darker(col, 0.25))
        a.dot(d, x, y, r, r * 0.85, col)
        if t < 0.45:
            a.dot(d, x - r * 0.35, y - r * 0.35, r * 0.4, r * 0.3, lighter(col, 0.3))
    a.composite_layer(layer, mask)


def tree_round(seed=1, palette='green'):
    pals = {
        'green': ((38, 92, 64), (72, 142, 78), (164, 206, 110)),
        'yellow': ((64, 104, 56), (118, 162, 70), (214, 224, 120)),
        'blossom': ((196, 104, 140), (238, 160, 186), (255, 226, 236)),
    }
    dark, mid, light = pals[palette]
    a = Art(150, 196)
    rng = np.random.default_rng(seed)
    bx, by = 75, 188
    a.paint(a.blur(a.ellipse(bx + 16, by - 3, 50, 16), 4), SHADOW, 0.32)
    bark = (120, 84, 62)
    trunk = a.poly(path((bx - 10, by), ((bx - 6, by - 14), (bx - 7, by - 44), (bx - 5, by - 86)), (bx + 5, by - 86),
                        ((bx + 7, by - 44), (bx + 6, by - 14), (bx + 11, by)), ((bx + 3, by + 2), (bx - 4, by + 2), (bx - 10, by))))
    a.part(trunk, bark, shade=sh(bark, 0.3), shade_off=3.5, hi=lighter(bark, 0.25), hi_off=1.5, line=ln(bark), lw=0.9)
    for k in range(4):
        x = bx - 3 + k * 2.2
        a.stroke(path((x, by - 8), ((x - 1, by - 24), (x + 1, by - 40), (x, by - 60))), 0.8, darker(bark, 0.35), 0.5, clip=trunk)
    a.stroke([(bx + 2, by - 58), (bx + 18, by - 80)], 4.0, bark)
    a.stroke([(bx - 2, by - 62), (bx - 16, by - 84)], 3.5, bark)
    blobs = [(bx, by - 118, 46), (bx - 32, by - 100, 32), (bx + 32, by - 102, 34), (bx - 18, by - 140, 32),
             (bx + 20, by - 138, 33), (bx - 2, by - 90, 34), (bx + 4, by - 150, 26)]
    parts = [a.ellipse(x + rng.uniform(-2, 2), y + rng.uniform(-2, 2), r, r * 0.92) for x, y, r in blobs]
    canopy = a.union(*parts)
    ys, xs = np.nonzero(a.sub(canopy, a.erode(canopy, 3)) > 0.5)
    edge = []
    idx = rng.choice(len(xs), size=60, replace=False)
    for i in idx:
        edge.append(a.ellipse(xs[i] / a.ss, ys[i] / a.ss, rng.uniform(6, 10), rng.uniform(5, 9)))
    canopy = a.union(canopy, *edge)
    a.paint(canopy, mid)
    cshadow = a.sub(canopy, a.shift(canopy, -14, -16))
    a.paint(a.blur(cshadow, 2), dark, 0.8)
    under = a.inter(canopy, a.vgrad(by - 150, by - 80))
    a.paint(under, dark, 0.35)
    foliage(a, canopy, dark, mid, light, rng, 240, 4.5, 8.5, (bx - 10, by - 130), 60)
    a.paint(a.sub(canopy, a.erode(canopy, 0.9)), darker(dark, 0.3))
    if palette == 'blossom':
        layer, d = a.new_layer()
        for _ in range(40):
            x, y = rng.uniform(bx - 50, bx + 50), rng.uniform(by - 20, by + 4)
            a.dot(d, x, y, 1.6, 1.0, (250, 200, 214))
        a.composite_layer(layer)
    a.outline(1.0, OUTL)
    return a.image(), (bx, by - 1), (0.6, 0.6)


def tree_pine(seed=2):
    a = Art(110, 190)
    rng = np.random.default_rng(seed)
    bx, by = 55, 184
    dark, mid, light = (26, 70, 58), (48, 110, 78), (120, 170, 110)
    a.paint(a.blur(a.ellipse(bx + 14, by - 2, 34, 11), 3), SHADOW, 0.32)
    bark = (110, 76, 58)
    a.part(a.rrect(bx - 5, by - 44, bx + 5, by, 2), bark, shade=sh(bark), shade_off=2, line=ln(bark), lw=0.8)
    tiers = [(by - 30, 48, 58), (by - 72, 40, 54), (by - 110, 31, 48), (by - 142, 20, 40)]
    for (base, hw_, ht) in tiers:
        pts = [(bx - hw_, base)]
        n = 9
        for k in range(1, n):
            x = bx - hw_ + 2 * hw_ * k / n
            pts.append((x, base + (4 if k % 2 else -1) + rng.uniform(-1, 1)))
        pts.append((bx + hw_, base))
        pts.append((bx + 3, base - ht))
        pts.append((bx - 3, base - ht))
        m = a.poly(pts)
        a.part(m, mid, shade=dark, shade_off=8, hi=None, line=darker(dark, 0.3), lw=0.9)
        foliage(a, a.erode(m, 1.2), dark, mid, light, rng, 50, 2.5, 5, (bx - 12, base - ht * 0.8), hw_)
    a.outline(1.0, OUTL)
    return a.image(), (bx, by - 1), (0.5, 0.5)


def bush(seed=3, flowers=None):
    a = Art(70, 52)
    rng = np.random.default_rng(seed)
    cx, by = 35, 46
    dark, mid, light = (40, 96, 60), (78, 146, 80), (170, 210, 116)
    a.paint(a.blur(a.ellipse(cx + 6, by, 28, 7), 2), SHADOW, 0.3)
    m = a.union(a.ellipse(cx, by - 14, 26, 15), a.ellipse(cx - 14, by - 10, 14, 11), a.ellipse(cx + 15, by - 11, 14, 11), a.ellipse(cx + 2, by - 24, 16, 12))
    a.paint(m, mid)
    a.paint(a.blur(a.sub(m, a.shift(m, -6, -6)), 1), dark, 0.8)
    foliage(a, m, dark, mid, light, rng, 90, 3, 5.5, (cx - 6, by - 22), 26)
    if flowers:
        layer, d = a.new_layer()
        for _ in range(14):
            ys, xs = np.nonzero(a.erode(m, 2) > 0.5)
            i = rng.integers(len(xs))
            x, y = xs[i] / a.ss, ys[i] / a.ss
            a.dot(d, x, y, 2.2, 2.0, flowers)
            a.dot(d, x, y, 0.8, 0.8, (255, 236, 150))
        a.composite_layer(layer)
    a.paint(a.sub(m, a.erode(m, 0.9)), darker(dark, 0.3))
    a.outline(0.9, OUTL)
    return a.image(), (cx, by - 2), (0.7, 0.5)


def flowers(colors, seed=5):
    a = Art(40, 30)
    rng = np.random.default_rng(seed)
    layer, d = a.new_layer()
    for _ in range(7):
        x, y = rng.uniform(8, 32), rng.uniform(14, 26)
        s = a.ss
        d.line([(x * s, y * s), (x * s, (y - rng.uniform(5, 9)) * s)], fill=(70, 130, 70, 255), width=3)
    a.composite_layer(layer)
    layer, d = a.new_layer()
    for _ in range(7):
        x, y = rng.uniform(7, 33), rng.uniform(8, 20)
        c = colors[rng.integers(len(colors))]
        for k in range(5):
            ang = k * 2 * np.pi / 5
            a.dot(d, x + np.cos(ang) * 1.8, y + np.sin(ang) * 1.5, 1.6, 1.4, c)
        a.dot(d, x, y, 1.0, 0.9, (255, 220, 110))
    a.composite_layer(layer)
    a.outline(0.6, (60, 70, 50))
    return a.image(), (20, 24), (0, 0)


def grass_tuft(seed=6):
    a = Art(34, 26)
    rng = np.random.default_rng(seed)
    for k in range(9):
        x = 6 + k * 2.6 + rng.uniform(-1, 1)
        h = rng.uniform(9, 18)
        lean = rng.uniform(-4, 4)
        col = mix((60, 120, 60), (140, 190, 90), rng.uniform())
        m = a.poly([(x - 1.6, 23), (x + 1.6, 23), (x + lean, 23 - h)])
        a.part(m, col, line=darker(col, 0.4), lw=0.4)
    return a.image(), (17, 22), (0, 0)


def reeds(seed=7):
    a = Art(40, 64)
    rng = np.random.default_rng(seed)
    for k in range(7):
        x = 8 + k * 4 + rng.uniform(-1, 1)
        h = rng.uniform(30, 54)
        lean = rng.uniform(-5, 5)
        col = mix((70, 120, 70), (150, 180, 100), rng.uniform())
        a.stroke([(x, 60), (x + lean, 60 - h)], 1.6, col)
        if k % 2 == 0:
            a.part(a.rrect(x + lean - 2.2, 60 - h - 2, x + lean + 2.2, 60 - h + 10, 2), (120, 80, 50), shade=(90, 60, 40), shade_off=0.8)
    a.outline(0.6, (50, 60, 44))
    return a.image(), (20, 59), (0, 0)


def rock(seed=8, size=1.0):
    a = Art(int(56 * size), int(40 * size))
    rng = np.random.default_rng(seed)
    cx, by = 28 * size, 34 * size
    c = (150, 146, 150)
    a.paint(a.blur(a.ellipse(cx + 5 * size, by, 24 * size, 6 * size), 1.5), SHADOW, 0.3)
    pts = []
    for k in range(10):
        ang = np.pi + k * np.pi / 9
        r = rng.uniform(0.8, 1.05)
        pts.append((cx + np.cos(ang) * 22 * size * r, by - 4 * size + np.sin(ang) * 24 * size * r))
    pts += [(cx + 22 * size, by - 2 * size), (cx - 22 * size, by - 2 * size)]
    m = a.poly(pts)
    a.part(m, c, shade=sh(c, 0.35), shade_off=6 * size, hi=lighter(c, 0.3), hi_off=3 * size, line=ln(c), lw=0.8)
    moss = a.inter(m, a.sub(a.ellipse(cx - 6 * size, by - 22 * size, 14 * size, 8 * size), a.shift(m, 0, 4)))
    a.paint(moss, (110, 150, 80), 0.6)
    a.outline(0.9, OUTL)
    return a.image(), (cx, by - 2 * size), (0.6 * size, 0.5 * size)


def cabbage(seed=9):
    a = Art(34, 28)
    rng = np.random.default_rng(seed)
    cx, by = 17, 24
    a.paint(a.blur(a.ellipse(cx + 3, by, 12, 3.5), 1), SHADOW, 0.3)
    for k in range(7):
        ang = np.pi * (1.05 + k * 0.9 / 6)
        x = cx + np.cos(ang) * 10
        y = by - 6 + np.sin(ang) * 5
        leaf = a.ellipse(x, y, 7, 5)
        a.part(leaf, (96, 160, 90), shade=(60, 120, 70), shade_off=1.5, line=(40, 90, 50), lw=0.5)
    head = a.ellipse(cx, by - 10, 8.5, 7.5)
    a.part(head, (180, 220, 140), shade=(120, 180, 100), shade_off=2, hi=(230, 246, 190), hi_off=1, line=(60, 110, 60), lw=0.6)
    a.stroke(path((cx - 3, by - 15), ((cx, by - 10), (cx + 1, by - 8), (cx + 3, by - 4))), 0.7, (110, 160, 90), 0.8)
    a.outline(0.6, (44, 60, 44))
    return a.image(), (cx, by - 1), (0, 0)


def lily_pad(seed=10, flower=False):
    a = Art(36, 22)
    cx, cy = 18, 12
    m = a.sub(a.ellipse(cx, cy, 14, 7), a.poly([(cx, cy), (cx + 16, cy - 2), (cx + 16, cy + 3)]))
    a.part(m, (84, 150, 84), shade=(56, 118, 70), shade_off=1.5, hi=(150, 200, 120), hi_off=1, line=(40, 90, 50), lw=0.6)
    if flower:
        for k in range(6):
            ang = k * np.pi / 3
            a.part(a.ellipse(cx - 3 + np.cos(ang) * 2.5, cy - 4 + np.sin(ang) * 1.6, 2.4, 1.6), (252, 196, 214), line=(200, 120, 150), lw=0.4)
        a.paint(a.ellipse(cx - 3, cy - 4.5, 1.2, 1), (255, 220, 120))
    return a.image(), (cx, cy), (0, 0)


# ---------------------------------------------------------------------------
# world-space UI sprites
# ---------------------------------------------------------------------------
def marker(symbol, c0=(255, 214, 90), c1=(236, 150, 40)):
    a = Art(34, 42)
    cx, cy = 17, 16
    bub = a.union(a.ellipse(cx, cy, 13, 13), a.poly([(cx - 5, cy + 10), (cx + 5, cy + 10), (cx, cy + 20)]))
    a.paint_grad(bub, c0, c1, a.vgrad(cy - 13, cy + 16))
    a.paint(a.sub(bub, a.shift(bub, 1.5, 1.5)), (255, 250, 220), 0.7)
    a.paint(a.sub(bub, a.erode(bub, 1.1)), darker(c1, 0.4))
    img = Image.new('RGBA', (a.W, a.H), (0, 0, 0, 0))
    d = ImageDraw.Draw(img)
    font = ImageFont.truetype(FONT_B, int(19 * a.ss))
    bb = d.textbbox((0, 0), symbol, font=font)
    x = cx * a.ss - (bb[2] - bb[0]) / 2 - bb[0]
    y = cy * a.ss - (bb[3] - bb[1]) / 2 - bb[1]
    for ox, oy in ((-4, 0), (4, 0), (0, -4), (0, 4)):
        d.text((x + ox, y + oy), symbol, font=font, fill=darker(c1, 0.45) + (255,))
    d.text((x, y), symbol, font=font, fill=(255, 255, 255, 255))
    a.composite_layer(img)
    a.outline(0.9, OUTL)
    return a.image(), (cx, 40), (0, 0)


def shadow_blob():
    a = Art(64, 26)
    m = a.blur(a.ellipse(32, 13, 24, 8.5), 2.2)
    a.paint(m, SHADOW, 0.42)
    return a.image(), (32, 13), (0, 0)


def heart(filled=True):
    a = Art(22, 20)
    m = a.poly(path((11, 18), ((4, 13), (0.5, 9), (1.5, 5)), ((2.5, 1), (8.5, 0.5), (11, 5)), ((13.5, 0.5), (19.5, 1), (20.5, 5)), ((21.5, 9), (18, 13), (11, 18))))
    if filled:
        a.paint_grad(m, (255, 130, 150), (220, 60, 90), a.vgrad(1, 18))
        a.paint(a.ellipse(7, 6, 2.6, 2), (255, 255, 255), 0.7)
    else:
        a.paint(m, (70, 60, 80), 0.55)
    a.paint(a.sub(m, a.erode(m, 1.1)), (120, 40, 60) if filled else (40, 36, 50))
    return a.image(), (11, 10), (0, 0)


# ---------------------------------------------------------------------------
# hunting field (level 1) props
# ---------------------------------------------------------------------------
def bridge(axis):
    I = Iso(1.0, 1.0, 16, pad=6, extra=4)
    a = I.a
    wood = (176, 128, 84)
    z = 5
    under = I.poly([(0, 0, -3), (1, 0, -3), (1, 1, -3), (0, 1, -3)])
    a.paint(a.blur(a.shift(under, 3, 5), 2), SHADOW, 0.35)
    lf = I.poly([(0, 1, 0), (1, 1, 0), (1, 1, z), (0, 1, z)])
    rf = I.poly([(1, 0, 0), (1, 1, 0), (1, 1, z), (1, 0, z)])
    a.part(rf, darker(wood, 0.38), line=ln(wood), lw=0.6)
    a.part(lf, darker(wood, 0.2), line=ln(wood), lw=0.6)
    rng = np.random.default_rng(3 if axis == 'x' else 4)
    n = 5
    for k in range(n):
        t0, t1 = k / n + 0.012, (k + 1) / n - 0.012
        if axis == 'x':
            q = [(t0, 0, z), (t1, 0, z), (t1, 1, z), (t0, 1, z)]
        else:
            q = [(0, t0, z), (1, t0, z), (1, t1, z), (0, t1, z)]
        col = mix(darker(wood, 0.08), lighter(wood, 0.12), rng.uniform())
        pm = I.poly(q)
        a.part(pm, col, hi=lighter(col, 0.2), hi_off=0.6, line=darker(col, 0.4), lw=0.55)
        for e in (0.12, 0.88):
            c = (t0 + t1) / 2
            nx, ny = (c, e) if axis == 'x' else (e, c)
            x, y = I.p(nx, ny, z)
            a.paint(a.ellipse(x, y, 0.9, 0.6), (70, 60, 60), 0.8)
    return I.finish((0.5, 0.5, 0), (1, 1), outline=0)


def tent():
    fw, fd, h = 2.4, 2.0, 74
    I = Iso(fw, fd, h + 40)
    a = I.a
    building_shadow(I, fw, fd, 1.0)
    canvas = (234, 216, 176)
    stripe = (196, 96, 70)
    gable = I.poly([(fw, 0, 0), (fw, fd, 0), (fw, fd / 2, h)])
    a.part(gable, darker(canvas, 0.22), line=ln(canvas), lw=0.8)
    door = I.poly([(fw, fd / 2 - 0.42, 0), (fw, fd / 2 + 0.42, 0), (fw, fd / 2, h * 0.7)])
    a.paint(door, (58, 44, 44))
    flap = I.poly([(fw, fd / 2 + 0.05, 0), (fw, fd / 2 + 0.42, 0), (fw + 0.25, fd / 2 + 0.6, 6), (fw, fd / 2 + 0.02, h * 0.66)])
    a.part(flap, darker(canvas, 0.1), line=ln(canvas), lw=0.7)
    front = I.poly([(0, fd / 2, h), (fw, fd / 2, h), (fw, fd, 0), (0, fd, 0)])
    y0, y1 = I.ys([(0, fd / 2, h), (fw, fd, 0)])
    a.paint_grad(front, lighter(canvas, 0.12), darker(canvas, 0.1), a.vgrad(y0, y1))
    band = I.poly([(0, fd * 0.86, h * 0.28), (fw, fd * 0.86, h * 0.28), (fw, fd * 0.93, h * 0.14), (0, fd * 0.93, h * 0.14)])
    a.paint(a.inter(band, front), stripe)
    segs = [[(x, fd / 2, h), (x, fd, 0)] for x in np.linspace(0.3, fw - 0.3, 5)]
    a.paint(a.inter(I.lines(segs, 0.8), front), darker(canvas, 0.25), 0.5)
    a.paint(a.sub(front, a.erode(front, 0.9)), ln(canvas))
    I.stroke([(-0.08, fd / 2, h), (fw + 0.08, fd / 2, h)], 3.0, (120, 84, 60))
    for (x0, y0_) in ((-0.1, fd / 2), (fw + 0.1, fd / 2)):
        I.stroke([(x0, y0_, h + 6), (x0, y0_, h - 2)], 2.4, (120, 84, 60))
    for (px, py, gx, gy) in ((fw + 0.08, fd / 2, fw + 0.7, fd / 2 + 0.2), (fw, fd, fw + 0.4, fd + 0.4)):
        I.stroke([(px, py, h if py == fd / 2 else 0), (gx, gy, 0)], 0.8, (90, 80, 70), 0.8)
        x, y = I.p(gx, gy, 0)
        a.paint(a.rrect(x - 1.2, y - 4, x + 1.2, y + 1, 0.5), (110, 80, 60))
    return I.finish((fw / 2, fd / 2, 0), (fw, fd))


def campfire():
    a = Art(78, 52)
    cx, cy = 39, 30
    a.paint(a.blur(a.ellipse(cx, cy + 2, 30, 13), 3), (60, 40, 30), 0.35)
    a.paint(a.ellipse(cx, cy, 17, 8), (70, 60, 58))
    a.paint(a.blur(a.ellipse(cx, cy - 1, 12, 5), 1.5), (240, 140, 60), 0.6)
    for (ang, L) in ((0.35, 17), (2.6, 16), (4.4, 15)):
        dx, dy = np.cos(ang), np.sin(ang) * 0.5
        lg = a.line([(cx - dx * L * 0.1, cy - dy * L * 0.1 - 2), (cx + dx * L, cy + dy * L + 1)], 5.5)
        a.part(lg, (126, 86, 58), shade=(90, 60, 44), shade_off=1.4, line=(60, 40, 30), lw=0.7)
        ex, ey = cx + dx * L, cy + dy * L + 1
        a.part(a.ellipse(ex, ey, 2.8, 2.8), (196, 150, 104), line=(60, 40, 30), lw=0.6)
    rng = np.random.default_rng(12)
    for k in range(11):
        ang = k / 11 * 2 * np.pi
        x, y = cx + np.cos(ang) * 22, cy + np.sin(ang) * 10
        r = rng.uniform(3.4, 4.6)
        st = mix((130, 126, 128), (176, 172, 170), rng.uniform())
        a.part(a.ellipse(x, y, r, r * 0.8), st, shade=sh(st, 0.3), shade_off=1.2, hi=lighter(st, 0.3), hi_off=0.8, line=ln(st), lw=0.7)
    a.outline(0.8, OUTL)
    return a.image(), (cx, cy + 2), (0.6, 0.6)


def stump(seed=21):
    a = Art(56, 50)
    cx, by = 28, 42
    bark = (116, 80, 58)
    a.paint(a.blur(a.ellipse(cx + 5, by + 1, 20, 6), 1.5), SHADOW, 0.3)
    for (dx, ang) in ((-15, 0.4), (15, -0.4), (-5, 0.1)):
        root = a.line([(cx + dx * 0.4, by - 6), (cx + dx, by + 1)], 5)
        a.part(root, bark, shade=sh(bark), shade_off=1, line=ln(bark), lw=0.6)
    body = a.union(a.rect(cx - 13, by - 22, cx + 13, by - 2), a.ellipse(cx, by - 2, 13, 5))
    a.paint_grad(body, lighter(bark, 0.15), darker(bark, 0.3), a.hgrad(cx - 13, cx + 13))
    for x in (-8, -3, 3, 8):
        a.stroke([(cx + x, by - 20), (cx + x * 1.05, by - 3)], 0.8, darker(bark, 0.35), 0.6, clip=body)
    a.paint(a.sub(body, a.erode(body, 0.8)), ln(bark))
    top = a.ellipse(cx, by - 22, 13, 5.5)
    a.part(top, (214, 176, 126), line=ln(bark), lw=0.8)
    for r in (9, 5.5, 2.5):
        a.paint(a.sub(a.ellipse(cx, by - 22, r, r * 0.42), a.ellipse(cx, by - 22, r - 0.7, r * 0.42 - 0.5)), (170, 130, 90), 0.8)
    a.paint(a.inter(a.ellipse(cx - 8, by - 12, 5, 3), body), (110, 150, 80), 0.6)
    a.outline(0.9, OUTL)
    return a.image(), (cx, by - 1), (0.5, 0.5)


def fallen_log():
    a = Art(92, 58)
    bark = (120, 84, 60)
    p0, p1 = (18, 22), (70, 44)
    a.paint(a.blur(a.line([(p0[0] + 4, p0[1] + 8), (p1[0] + 4, p1[1] + 6)], 16), 2), SHADOW, 0.3)
    body = a.line([p0, p1], 17, round_caps=False)
    a.paint(body, bark)
    a.paint(a.inter(a.shift(body, -3, -5), body), lighter(bark, 0.15), 0.7)
    a.paint(a.sub(body, a.shift(body, 2, -4)), darker(bark, 0.3), 0.7)
    for t in np.linspace(0.1, 0.9, 7):
        x, y = p0[0] + (p1[0] - p0[0]) * t, p0[1] + (p1[1] - p0[1]) * t
        a.stroke([(x - 3, y - 6), (x + 3, y + 6)], 0.8, darker(bark, 0.35), 0.5, clip=body)
    a.paint(a.inter(a.ellipse(34, 26, 10, 5), body), (110, 150, 80), 0.6)
    a.paint(a.sub(body, a.erode(body, 0.8)), ln(bark))
    end = a.ellipse(p1[0], p1[1], 6.2, 8.6)
    a.part(end, (212, 172, 122), line=ln(bark), lw=0.8)
    for r in (4.2, 2.2):
        a.paint(a.sub(a.ellipse(p1[0], p1[1], r * 0.72, r), a.ellipse(p1[0], p1[1], r * 0.72 - 0.6, r - 0.6)), (160, 120, 84), 0.8)
    a.outline(0.9, OUTL)
    return a.image(), (44, 36), (1.0, 0.5)


def mushroom_patch(seed=22):
    a = Art(48, 40)
    rng = np.random.default_rng(seed)
    items = sorted([(rng.uniform(10, 38), rng.uniform(22, 34), rng.uniform(0.7, 1.15)) for _ in range(4)], key=lambda q: q[1])
    for (x, y, s) in items:
        red = rng.uniform() < 0.5
        capc = (206, 76, 64) if red else (176, 124, 82)
        stem = a.rrect(x - 2.2 * s, y - 9 * s, x + 2.2 * s, y, 1.5 * s)
        a.part(stem, (244, 232, 210), shade=(210, 190, 160), shade_off=1, line=(130, 100, 80), lw=0.5)
        cap = a.poly(path((x - 7 * s, y - 8 * s), ((x - 7 * s, y - 15 * s), (x + 7 * s, y - 15 * s), (x + 7 * s, y - 8 * s)), (x - 7 * s, y - 8 * s)))
        a.part(cap, capc, shade=sh(capc, 0.3), shade_off=1.4, hi=lighter(capc, 0.3), hi_off=0.8, line=ln(capc), lw=0.6)
        if red:
            for dx in (-3, 2):
                a.paint(a.ellipse(x + dx * s, y - 11.5 * s, 1.1 * s, 0.9 * s), (254, 246, 236))
    a.outline(0.7, OUTL)
    return a.image(), (24, 32), (0, 0)


def tall_grass(seed=23):
    a = Art(46, 60)
    rng = np.random.default_rng(seed)
    for k in range(13):
        x = 8 + k * 2.4 + rng.uniform(-1.5, 1.5)
        hgt = rng.uniform(26, 50)
        lean = rng.uniform(-8, 8)
        col = mix((54, 112, 58), (150, 196, 96), rng.uniform())
        blade = a.poly(path((x - 2, 56), ((x - 1, 56 - hgt * 0.5), (x + lean * 0.6, 56 - hgt * 0.8), (x + lean, 56 - hgt)),
                            ((x + lean * 0.5, 56 - hgt * 0.7), (x + 1.4, 56 - hgt * 0.4), (x + 2, 56))))
        a.part(blade, col, hi=lighter(col, 0.3), hi_off=0.6, line=darker(col, 0.45), lw=0.45)
    a.outline(0.6, (40, 60, 40))
    return a.image(), (23, 55), (0, 0)


def fern(seed=24):
    a = Art(64, 46)
    rng = np.random.default_rng(seed)
    cx, by = 32, 40
    for ang in np.linspace(-2.7, -0.45, 6):
        L = rng.uniform(20, 27)
        ex, ey = cx + np.cos(ang) * L * 1.1, by + np.sin(ang) * L * 0.75
        col = mix((52, 118, 70), (110, 170, 90), rng.uniform())
        a.stroke(path((cx, by), ((cx + (ex - cx) * 0.4, by - 10), (ex - (ex - cx) * 0.2, ey - 4), (ex, ey))), 1.2, darker(col, 0.3))
        for t in np.linspace(0.15, 0.95, 8):
            px_ = cx + (ex - cx) * t
            py_ = by + (ey - by) * t - np.sin(t * np.pi) * 6
            r = 3.6 * (1 - t * 0.6)
            a.part(a.ellipse(px_, py_, r, r * 0.55), col, line=darker(col, 0.4), lw=0.4)
    a.outline(0.6, (40, 60, 40))
    return a.image(), (cx, by - 2), (0, 0)


def chest(opened=False):
    I = Iso(0.9, 0.62, 60, pad=8, extra=6)
    a = I.a
    fw, fd = 0.9, 0.62
    wood = (166, 104, 58)
    gold = (236, 190, 80)
    sx, sy = I.p(fw / 2, fd / 2, 0)
    a.paint(a.blur(a.ellipse(sx + 8, sy + 3, 34, 12), 2), SHADOW, 0.35)
    hb = 20
    lf = I.poly([(0, fd, 0), (fw, fd, 0), (fw, fd, hb), (0, fd, hb)])
    rf = I.poly([(fw, 0, 0), (fw, fd, 0), (fw, fd, hb), (fw, 0, hb)])
    a.part(rf, darker(wood, 0.3), line=ln(wood), lw=0.8)
    a.part(lf, wood, hi=lighter(wood, 0.2), hi_off=0.8, line=ln(wood), lw=0.8)
    for z in (7, 14):
        I.stroke([(0, fd, z), (fw, fd, z)], 0.7, darker(wood, 0.35), 0.6)
    for u in (0.1, fw - 0.1):
        I.stroke([(u, fd, 0), (u, fd, hb)], 3.2, gold)
    I.stroke([(fw, 0.08, 0), (fw, 0.08, hb)], 3.0, darker(gold, 0.25))
    if not opened:
        lt = 12
        top = I.poly([(0, 0, hb + lt), (fw, 0, hb + lt), (fw, fd, hb + lt), (0, fd, hb + lt)])
        llf = I.poly([(0, fd, hb), (fw, fd, hb), (fw, fd, hb + lt), (0, fd, hb + lt)])
        lrf = I.poly([(fw, 0, hb), (fw, fd, hb), (fw, fd, hb + lt), (fw, 0, hb + lt)])
        a.part(lrf, darker(wood, 0.25), line=ln(wood), lw=0.8)
        a.part(llf, lighter(wood, 0.05), hi=lighter(wood, 0.25), hi_off=0.8, line=ln(wood), lw=0.8)
        a.part(top, lighter(wood, 0.18), line=ln(wood), lw=0.8)
        for u in (0.1, fw - 0.1):
            I.stroke([(u, fd, hb), (u, fd, hb + lt), (u, 0, hb + lt)], 3.2, gold)
        lx, ly = I.p(fw / 2, fd, hb + 1)
        lock = a.rrect(lx - 4, ly - 6, lx + 4, ly + 4, 1.5)
        a.part(lock, gold, shade=darker(gold, 0.3), shade_off=1, hi=(255, 240, 180), hi_off=0.6, line=ln(gold), lw=0.7)
        a.paint(a.ellipse(lx, ly - 1, 1.1, 1.4), (70, 50, 30))
    else:
        inside = I.poly([(0.05, 0.05, hb - 1), (fw - 0.05, 0.05, hb - 1), (fw - 0.05, fd - 0.05, hb - 1), (0.05, fd - 0.05, hb - 1)])
        a.paint(inside, (60, 40, 30))
        glow = a.blur(inside, 3)
        a.paint(a.inter(glow, inside), (255, 214, 110), 0.55)
        lid = I.poly([(0, 0, hb), (fw, 0, hb), (fw, -0.1, hb + 26), (0, -0.1, hb + 26)])
        a.part(lid, darker(wood, 0.12), line=ln(wood), lw=0.8)
        a.paint(a.inter(I.poly([(0.08, 0, hb + 2), (fw - 0.08, 0, hb + 2), (fw - 0.08, -0.08, hb + 22), (0.08, -0.08, hb + 22)]), lid), (90, 56, 36), 0.8)
        for u in (0.1, fw - 0.1):
            I.stroke([(u, 0, hb), (u, -0.1, hb + 26)], 3.0, gold)
    return I.finish((fw / 2, fd / 2, 0), (fw, fd), outline=1.0)


def gate(text):
    a = Art(170, 170)
    wood = (150, 106, 70)
    dark = darker(wood, 0.3)
    by = 160
    for x in (28, 142):
        a.paint(a.blur(a.ellipse(x + 10, by + 2, 16, 5), 1.5), SHADOW, 0.3)
    for x in (28, 142):
        post = a.rrect(x - 6, 30, x + 6, by, 3)
        a.paint_grad(post, lighter(wood, 0.15), darker(wood, 0.3), a.hgrad(x - 6, x + 6))
        for yy in range(40, by, 14):
            a.stroke([(x - 5, yy), (x + 5, yy + 3)], 0.7, darker(wood, 0.35), 0.5, clip=post)
        a.paint(a.sub(post, a.erode(post, 0.9)), ln(wood))
        a.part(a.ellipse(x, 30, 6, 2.6), (206, 164, 116), line=ln(wood), lw=0.7)
    beam = a.poly(path((8, 34), ((60, 26), (110, 26), (162, 34)), (162, 46), ((110, 38), (60, 38), (8, 46))))
    a.part(beam, wood, shade=dark, shade_off=3, hi=lighter(wood, 0.25), hi_off=1.2, line=ln(wood), lw=0.9)
    beam2 = a.rrect(22, 58, 148, 66, 2)
    a.part(beam2, darker(wood, 0.08), shade=dark, shade_off=2, line=ln(wood), lw=0.8)
    for x in (58, 112):
        a.stroke([(x, 64), (x, 74)], 1.2, (90, 76, 60))
    board = a.rrect(40, 72, 130, 102, 4)
    a.part(board, (224, 190, 136), shade=(190, 150, 100), shade_off=2, hi=(246, 222, 180), hi_off=1, line=(96, 64, 40), lw=1.0)
    img = Image.new('RGBA', (a.W, a.H), (0, 0, 0, 0))
    d = ImageDraw.Draw(img)
    size = 17
    font = ImageFont.truetype(FONT_B, int(size * a.ss))
    bb = d.textbbox((0, 0), text, font=font)
    while bb[2] - bb[0] > 80 * a.ss and size > 9:
        size -= 1
        font = ImageFont.truetype(FONT_B, int(size * a.ss))
        bb = d.textbbox((0, 0), text, font=font)
    d.text((85 * a.ss - (bb[2] - bb[0]) / 2 - bb[0], 87 * a.ss - (bb[3] - bb[1]) / 2 - bb[1]), text, font=font, fill=(84, 50, 30, 255))
    a.composite_layer(img)
    for x, y in ((28, 40), (142, 40), (28, 62), (142, 62)):
        a.stroke([(x - 7, y - 3), (x + 7, y + 3)], 1.4, (200, 180, 140), 0.9)
    a.outline(1.0, OUTL)
    return a.image(), (85, by - 1), (0, 0)


# ---------------------------------------------------------------------------
PROP_TASKS = [
    ('house_red', 'house', (4, 3, (240, 226, 196), (184, 82, 66)), dict(shutter=(84, 120, 104), seed=1, windows_l=[2.9], windows_r=[1.5])),
    ('house_blue', 'house', (4, 3, (214, 200, 176), (70, 100, 146)), dict(siding='plaster', shutter=(170, 90, 70), seed=2, windows_l=[2.9], windows_r=[1.5])),
    ('house_green', 'house', (3, 3, (236, 222, 200), (92, 132, 84)), dict(shutter=(160, 120, 70), seed=3, windows_l=[2.25], windows_r=[1.5], wh=100, rh=62)),
    ('house_orange', 'house', (4, 3, (244, 236, 220), (206, 122, 72)), dict(siding='plaster', shutter=(90, 110, 150), seed=7, windows_l=[2.9], windows_r=[1.5])),
    ('village_hall', 'village_hall', ()),
    ('shop', 'shop', ()),
    ('barn', 'barn', ()),
    ('pavilion', 'pavilion', ()),
    ('well', 'well', ()),
    ('fence_x', 'fence', ('x',)),
    ('fence_y', 'fence', ('y',)),
    ('bench', 'bench', ()),
    ('crate', 'crate', ()),
    ('crate_stack', 'crate', (), dict(stack=True)),
    ('crate_apple', 'crate', (), dict(produce=(214, 60, 56), seed=1)),
    ('crate_cabbage', 'crate', (), dict(produce=(150, 200, 110), seed=2)),
    ('barrel', 'barrel', ()),
    ('haystack', 'haystack', ()),
    ('scarecrow', 'scarecrow', ()),
    ('lamp', 'lamp', ()),
    ('sign_village', 'signpost', ('햇살마을',)),
    ('sign_farm', 'signpost', ('논밭', True)),
    ('sign_pond', 'signpost', ('연못', True), {'left': True}),
    ('sign_field', 'signpost', ('사냥터', True)),
    ('bus_sign', 'bus_sign', ()),
    ('tree_a', 'tree_round', (1, 'green')),
    ('tree_b', 'tree_round', (4, 'yellow')),
    ('tree_c', 'tree_round', (9, 'green')),
    ('tree_blossom', 'tree_round', (12, 'blossom')),
    ('tree_pine', 'tree_pine', (2,)),
    ('tree_pine2', 'tree_pine', (5,)),
    ('bush', 'bush', (3,)),
    ('bush_flower', 'bush', (4, (246, 120, 150))),
    ('bush_flower2', 'bush', (6, (250, 250, 240))),
    ('flowers_a', 'flowers', ([(250, 250, 244), (252, 214, 90)], 5)),
    ('flowers_b', 'flowers', ([(246, 140, 170), (200, 150, 230)], 6)),
    ('flowers_c', 'flowers', ([(252, 214, 90), (246, 150, 70)], 7)),
    ('grass_tuft', 'grass_tuft', (6,)),
    ('grass_tuft2', 'grass_tuft', (11,)),
    ('reeds', 'reeds', (7,)),
    ('rock_a', 'rock', (8, 1.0)),
    ('rock_b', 'rock', (13, 0.7)),
    ('cabbage', 'cabbage', (9,)),
    ('lily', 'lily_pad', (10,)),
    ('lily_flower', 'lily_pad', (11, True)),
    ('marker_quest', 'marker', ('!',)),
    ('marker_return', 'marker', ('?', (140, 220, 255), (60, 140, 220))),
    ('shadow', 'shadow_blob', ()),
    ('heart', 'heart', (True,)),
    ('heart_empty', 'heart', (False,)),
    ('bridge_x', 'bridge', ('x',)),
    ('bridge_y', 'bridge', ('y',)),
    ('tent', 'tent', ()),
    ('campfire', 'campfire', ()),
    ('stump', 'stump', ()),
    ('log', 'fallen_log', ()),
    ('mushroom_patch', 'mushroom_patch', (22,)),
    ('mushroom_patch2', 'mushroom_patch', (31,)),
    ('tall_grass', 'tall_grass', (23,)),
    ('tall_grass2', 'tall_grass', (37,)),
    ('fern', 'fern', (24,)),
    ('chest_closed', 'chest', (False,)),
    ('chest_open', 'chest', (True,)),
    ('gate_mountain', 'gate', ('뒷산',)),
    ('gate_village', 'gate', ('햇살마을',)),
]


def run_task(fn, args=(), kwargs=None):
    return globals()[fn](*args, **(kwargs or {}))


if __name__ == '__main__':
    import sys
    from art import checker_bg
    names = sys.argv[1:]
    items = {t[0]: run_task(t[1], t[2], t[3] if len(t) > 3 else None) for t in PROP_TASKS if not names or t[0] in names}
    x = y = rowh = 0
    W = 1400
    placed = []
    for n, (img, anc, fp) in items.items():
        if x + img.size[0] > W:
            x, y, rowh = 0, y + rowh + 6, 0
        placed.append((img, x, y))
        x += img.size[0] + 6
        rowh = max(rowh, img.size[1])
    sheet = Image.new('RGBA', (W, y + rowh), (0, 0, 0, 0))
    for img, x, y in placed:
        sheet.alpha_composite(img, (x, y))
    checker_bg(sheet, (124, 170, 104), (116, 162, 98), 16).save('preview_props.png')
    print('ok', sheet.size)
