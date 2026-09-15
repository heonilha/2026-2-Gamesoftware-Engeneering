"""Supersampled vector-style drawing helpers used by every asset generator.

Everything is drawn at SS x resolution into a premultiplied float RGBA buffer,
then box-downsampled -- that is what gives the clean anti-aliased 2D-art look.
Coordinates passed to the helpers are always in final (1x) pixel units.
"""
import numpy as np
from PIL import Image, ImageDraw, ImageFilter

SS = 4


def rgb(c, a=1.0):
    if len(c) == 4:
        return (c[0] / 255.0, c[1] / 255.0, c[2] / 255.0, c[3] / 255.0 * a)
    return (c[0] / 255.0, c[1] / 255.0, c[2] / 255.0, a)


def mix(c1, c2, t):
    return tuple(int(round(c1[i] + (c2[i] - c1[i]) * t)) for i in range(3))


def darker(c, t=0.25, tint=(60, 30, 70)):
    """Shadow tone: shift toward a cool purple instead of plain black (cel-shading look)."""
    return mix(c, tint, t)


def lighter(c, t=0.3):
    return mix(c, (255, 250, 235), t)


def bezier(p0, p1, p2, p3, n=24):
    pts = []
    for i in range(n + 1):
        t = i / n
        u = 1 - t
        x = u * u * u * p0[0] + 3 * u * u * t * p1[0] + 3 * u * t * t * p2[0] + t * t * t * p3[0]
        y = u * u * u * p0[1] + 3 * u * u * t * p1[1] + 3 * u * t * t * p2[1] + t * t * t * p3[1]
        pts.append((x, y))
    return pts


def path(start, *segs):
    """start=(x,y); each seg is either (x,y) for a straight line or ((c1),(c2),(end)) for a cubic."""
    pts = [start]
    cur = start
    for s in segs:
        if isinstance(s[0], (tuple, list)):
            c1, c2, end = s
            pts.extend(bezier(cur, c1, c2, end)[1:])
            cur = end
        else:
            pts.append(s)
            cur = s
    return pts


class Art:
    def __init__(self, w, h, ss=SS):
        self.w, self.h, self.ss = w, h, ss
        self.W, self.H = int(w * ss), int(h * ss)
        self.buf = np.zeros((self.H, self.W, 4), np.float32)  # premultiplied

    # ---------- mask construction ----------
    def _canvas(self):
        img = Image.new('L', (self.W, self.H), 0)
        return img, ImageDraw.Draw(img)

    def _to_mask(self, img):
        return np.asarray(img, np.float32) / 255.0

    def ellipse(self, cx, cy, rx, ry):
        img, d = self._canvas()
        s = self.ss
        d.ellipse([(cx - rx) * s, (cy - ry) * s, (cx + rx) * s, (cy + ry) * s], fill=255)
        return self._to_mask(img)

    def poly(self, pts):
        img, d = self._canvas()
        s = self.ss
        d.polygon([(x * s, y * s) for x, y in pts], fill=255)
        return self._to_mask(img)

    def rrect(self, x0, y0, x1, y1, r):
        img, d = self._canvas()
        s = self.ss
        d.rounded_rectangle([x0 * s, y0 * s, x1 * s, y1 * s], radius=r * s, fill=255)
        return self._to_mask(img)

    def rect(self, x0, y0, x1, y1):
        img, d = self._canvas()
        s = self.ss
        d.rectangle([x0 * s, y0 * s, x1 * s, y1 * s], fill=255)
        return self._to_mask(img)

    def line(self, pts, width, round_caps=True):
        img, d = self._canvas()
        s = self.ss
        sp = [(x * s, y * s) for x, y in pts]
        d.line(sp, fill=255, width=max(1, int(round(width * s))), joint='curve')
        if round_caps:
            r = width * s / 2
            for (x, y) in (sp[0], sp[-1]):
                d.ellipse([x - r, y - r, x + r, y + r], fill=255)
        return self._to_mask(img)

    def empty(self):
        return np.zeros((self.H, self.W), np.float32)

    # ---------- mask algebra ----------
    def shift(self, m, dx, dy):
        ix, iy = int(round(dx * self.ss)), int(round(dy * self.ss))
        out = np.zeros_like(m)
        H, W = m.shape
        xs0, xs1 = max(0, -ix), min(W, W - ix)
        ys0, ys1 = max(0, -iy), min(H, H - iy)
        out[ys0 + iy:ys1 + iy, xs0 + ix:xs1 + ix] = m[ys0:ys1, xs0:xs1]
        return out

    def _filter(self, m, flt):
        img = Image.fromarray((np.clip(m, 0, 1) * 255).astype(np.uint8), 'L')
        return self._to_mask(img.filter(flt))

    def erode(self, m, r):
        n = max(1, int(round(r * self.ss)))
        return self._filter(m, ImageFilter.MinFilter(2 * n + 1))

    def dilate(self, m, r):
        n = max(1, int(round(r * self.ss)))
        return self._filter(m, ImageFilter.MaxFilter(2 * n + 1))

    def blur(self, m, r):
        return self._filter(m, ImageFilter.GaussianBlur(r * self.ss))

    @staticmethod
    def union(*ms):
        out = ms[0]
        for m in ms[1:]:
            out = np.maximum(out, m)
        return out

    @staticmethod
    def sub(a, b):
        return np.clip(a - b, 0, 1)

    @staticmethod
    def inter(a, b):
        return a * b

    def above(self, pts):
        """Mask of everything above a left-to-right polyline."""
        full = [(-50, -50)] + [(-50, pts[0][1])] + list(pts) + [(self.w + 50, pts[-1][1]), (self.w + 50, -50)]
        return self.poly(full)

    def vgrad(self, y0, y1):
        ys = (np.arange(self.H, dtype=np.float32) + 0.5) / self.ss
        t = np.clip((ys - y0) / max(1e-6, (y1 - y0)), 0, 1)
        return np.repeat(t[:, None], self.W, axis=1)

    def hgrad(self, x0, x1):
        xs = (np.arange(self.W, dtype=np.float32) + 0.5) / self.ss
        t = np.clip((xs - x0) / max(1e-6, (x1 - x0)), 0, 1)
        return np.repeat(t[None, :], self.H, axis=0)

    # ---------- painting ----------
    def paint(self, m, color, alpha=1.0):
        r, g, b, a = rgb(color, alpha)
        sa = m * a
        inv = 1.0 - sa
        self.buf[..., 0] = r * sa + self.buf[..., 0] * inv
        self.buf[..., 1] = g * sa + self.buf[..., 1] * inv
        self.buf[..., 2] = b * sa + self.buf[..., 2] * inv
        self.buf[..., 3] = sa + self.buf[..., 3] * inv

    def paint_grad(self, m, c0, c1, t, alpha=1.0):
        """Paint mask with a per-pixel blend between c0 and c1 by t (same shape as m)."""
        a0, a1 = np.array(rgb(c0, alpha)), np.array(rgb(c1, alpha))
        col = a0[None, None, :] * (1 - t[..., None]) + a1[None, None, :] * t[..., None]
        sa = m * col[..., 3]
        inv = 1.0 - sa
        for i in range(3):
            self.buf[..., i] = col[..., i] * sa + self.buf[..., i] * inv
        self.buf[..., 3] = sa + self.buf[..., 3] * inv

    def paint_under(self, m, color, alpha=1.0):
        r, g, b, a = rgb(color, alpha)
        sa = m * a * (1.0 - self.buf[..., 3])
        self.buf[..., 0] += r * sa
        self.buf[..., 1] += g * sa
        self.buf[..., 2] += b * sa
        self.buf[..., 3] += sa

    def part(self, m, base, shade=None, shade_off=1.6, hi=None, hi_off=1.2, line=None, lw=0.9,
             clip=None, shade_alpha=1.0, hi_alpha=0.8):
        """Cel-shaded part: base fill, bottom-right shadow crescent, top-left highlight, inner line."""
        if clip is not None:
            m = m * clip
        self.paint(m, base)
        if shade is not None:
            s = self.sub(m, self.shift(m, -shade_off, -shade_off))
            self.paint(s, shade, shade_alpha)
        if hi is not None:
            h = self.sub(m, self.shift(m, hi_off, hi_off))
            self.paint(h, hi, hi_alpha)
        if line is not None:
            ring = self.sub(m, self.erode(m, lw))
            self.paint(ring, line)
        return m

    def stroke(self, pts, width, color, alpha=1.0, clip=None):
        m = self.line(pts, width)
        if clip is not None:
            m = m * clip
        self.paint(m, color, alpha)
        return m

    def outline(self, width, color=(46, 32, 52)):
        """Thicker outer silhouette line drawn under everything painted so far."""
        a = self.buf[..., 3]
        solid = (a > 0.35).astype(np.float32)
        ring = self.dilate(solid, width)
        self.paint_under(ring, color)

    def drop_shadow_under(self, m, color, alpha):
        self.paint_under(m, color, alpha)

    # ---------- fast many-shape layers (foliage, speckles) ----------
    def new_layer(self):
        img = Image.new('RGBA', (self.W, self.H), (0, 0, 0, 0))
        return img, ImageDraw.Draw(img)

    def dot(self, d, cx, cy, rx, ry, color, alpha=1.0):
        s = self.ss
        c = tuple(int(v) for v in color[:3]) + (int(255 * alpha),)
        d.ellipse([(cx - rx) * s, (cy - ry) * s, (cx + rx) * s, (cy + ry) * s], fill=c)

    def composite_layer(self, img, clip=None, alpha=1.0):
        arr = np.asarray(img, np.float32) / 255.0
        a = arr[..., 3] * alpha
        if clip is not None:
            a = a * clip
        inv = 1.0 - a
        for i in range(3):
            self.buf[..., i] = arr[..., i] * a + self.buf[..., i] * inv
        self.buf[..., 3] = a + self.buf[..., 3] * inv

    def paste_affine(self, img, origin, ex, ey):
        """Map a flat RGBA image onto the parallelogram origin + u*ex + v*ey (1x units)."""
        s = self.ss
        iw, ih = img.size
        ox, oy = origin[0] * s, origin[1] * s
        exx, exy = ex[0] * s, ex[1] * s
        eyx, eyy = ey[0] * s, ey[1] * s
        det = exx * eyy - exy * eyx
        # inverse of [[exx, eyx], [exy, eyy]] scaled to image pixels
        ia, ib = eyy / det * iw, -eyx / det * iw
        ic, id_ = -exy / det * ih, exx / det * ih
        data = (ia, ib, -(ia * ox + ib * oy), ic, id_, -(ic * ox + id_ * oy))
        warped = img.transform((self.W, self.H), Image.AFFINE, data, resample=Image.BICUBIC)
        self.composite_layer(warped)

    # ---------- output ----------
    def image(self, scale=1):
        """Downsample the supersampled buffer. scale > 1 keeps more of the resolution, so the same
        drawing code can render a sprite and a large portrait of it."""
        s = int(round(self.ss / scale))
        H, W = self.H // s, self.W // s
        b = self.buf[:H * s, :W * s].reshape(H, s, W, s, 4).mean(axis=(1, 3))
        a = b[..., 3:4]
        rgbv = np.where(a > 1e-5, b[..., :3] / np.maximum(a, 1e-5), 0)
        out = np.concatenate([np.clip(rgbv, 0, 1), np.clip(a, 0, 1)], axis=-1)
        return Image.fromarray((out * 255 + 0.5).astype(np.uint8), 'RGBA')


def checker_bg(img, c1=(120, 170, 110), c2=(110, 160, 100), size=8):
    bg = Image.new('RGBA', img.size, c1 + (255,))
    d = ImageDraw.Draw(bg)
    for y in range(0, img.size[1], size):
        for x in range(0, img.size[0], size):
            if (x // size + y // size) % 2:
                d.rectangle([x, y, x + size - 1, y + size - 1], fill=c2 + (255,))
    bg.alpha_composite(img)
    return bg
