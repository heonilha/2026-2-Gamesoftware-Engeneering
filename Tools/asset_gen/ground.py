"""Seamless (tileable) ground detail textures, sampled in world space by the ground shader."""
import numpy as np
from PIL import Image, ImageDraw, ImageFilter

from art import mix, darker, lighter

N = 256


def value_noise(period, seed, size=N):
    rng = np.random.default_rng(seed)
    g = rng.random((period, period)).astype(np.float32)
    xs = np.arange(size, dtype=np.float32) * period / size
    x0 = np.floor(xs).astype(int)
    t = xs - x0
    t = t * t * (3 - 2 * t)
    x1 = (x0 + 1) % period
    x0 %= period
    rows0 = g[x0][:, x0] * (1 - t)[None, :] + g[x0][:, x1] * t[None, :]
    rows1 = g[x1][:, x0] * (1 - t)[None, :] + g[x1][:, x1] * t[None, :]
    return rows0 * (1 - t)[:, None] + rows1 * t[:, None]


def fbm(seed, octaves=5, base=4, size=N):
    out = np.zeros((size, size), np.float32)
    amp, tot = 1.0, 0.0
    for o in range(octaves):
        out += value_noise(base * (2 ** o), seed + o * 17, size) * amp
        tot += amp
        amp *= 0.5
    return out / tot


def colorize(t, c0, c1):
    c0 = np.array(c0, np.float32)
    c1 = np.array(c1, np.float32)
    return c0[None, None, :] * (1 - t[..., None]) + c1[None, None, :] * t[..., None]


def wrap_draw(d, fn):
    for ox in (-N, 0, N):
        for oy in (-N, 0, N):
            fn(d, ox, oy)


def to_img(arr):
    return Image.fromarray(np.clip(arr, 0, 255).astype(np.uint8), 'RGB')


def grass():
    t = fbm(1, 5, 4)
    base = colorize(np.clip((t - 0.3) * 2.2, 0, 1), (70, 128, 62), (118, 168, 78))
    warm = fbm(9, 3, 2)
    base = base * (1 - warm[..., None] * 0.25) + np.array((150, 170, 80), np.float32) * warm[..., None] * 0.25
    img = to_img(base).convert('RGBA')
    layer = Image.new('RGBA', (N, N), (0, 0, 0, 0))
    d = ImageDraw.Draw(layer)
    rng = np.random.default_rng(2)
    for _ in range(2600):
        x, y = rng.uniform(0, N), rng.uniform(0, N)
        L = rng.uniform(3, 7)
        lean = rng.uniform(-2, 2)
        dark = rng.uniform() < 0.5
        col = mix((46, 96, 50), (70, 120, 56), rng.uniform()) if dark else mix((130, 180, 86), (176, 206, 110), rng.uniform())
        a = int(rng.uniform(90, 180))
        wrap_draw(d, lambda dd, ox, oy: dd.line([(x + ox, y + oy), (x + lean + ox, y - L + oy)], fill=col + (a,), width=1))
    for _ in range(26):
        x, y = rng.uniform(0, N), rng.uniform(0, N)
        col = [(250, 250, 240), (252, 220, 110), (240, 170, 200)][rng.integers(0, 3)]
        wrap_draw(d, lambda dd, ox, oy: dd.ellipse([x - 1.2 + ox, y - 1.2 + oy, x + 1.2 + ox, y + 1.2 + oy], fill=col + (230,)))
    img.alpha_composite(layer)
    return img.convert('RGB')


def dirt():
    t = fbm(3, 5, 4)
    base = colorize(t, (150, 112, 76), (196, 158, 112))
    img = to_img(base).convert('RGBA')
    layer = Image.new('RGBA', (N, N), (0, 0, 0, 0))
    d = ImageDraw.Draw(layer)
    rng = np.random.default_rng(4)
    for _ in range(260):
        x, y = rng.uniform(0, N), rng.uniform(0, N)
        r = rng.uniform(1.2, 3.4)
        c = mix((150, 136, 124), (206, 196, 184), rng.uniform())

        def peb(dd, ox, oy, x=x, y=y, r=r, c=c):
            dd.ellipse([x - r + ox + 0.6, y - r * 0.7 + oy + 0.8, x + r + ox + 0.6, y + r * 0.7 + oy + 0.8], fill=(90, 66, 48, 150))
            dd.ellipse([x - r + ox, y - r * 0.7 + oy, x + r + ox, y + r * 0.7 + oy], fill=c + (255,))
            dd.ellipse([x - r * 0.5 + ox - 0.5, y - r * 0.5 + oy - 0.4, x + ox, y + oy - 0.1], fill=(240, 232, 220, 160))
        wrap_draw(d, peb)
    for _ in range(40):
        x, y = rng.uniform(0, N), rng.uniform(0, N)
        pts = [(x, y)]
        for k in range(4):
            pts.append((pts[-1][0] + rng.uniform(-6, 6), pts[-1][1] + rng.uniform(-6, 6)))
        wrap_draw(d, lambda dd, ox, oy, pts=pts: dd.line([(p[0] + ox, p[1] + oy) for p in pts], fill=(110, 80, 56, 110), width=1))
    img.alpha_composite(layer)
    return img.convert('RGB')


def cobble():
    rng = np.random.default_rng(5)
    img = Image.new('RGBA', (N, N), (104, 98, 92, 255))
    t = fbm(6, 4, 8)
    mortar = to_img(colorize(t, (96, 90, 82), (126, 118, 104))).convert('RGBA')
    img.alpha_composite(mortar)
    d = ImageDraw.Draw(img)
    rows = 8
    rh = N / rows
    for r in range(rows):
        cols = 6
        cw = N / cols
        off = (cw / 2) if r % 2 else 0
        for c in range(cols):
            x0 = c * cw + off + rng.uniform(-1.5, 1.5)
            y0 = r * rh + rng.uniform(-1, 1)
            w, h = cw - 3.5, rh - 3.5
            base = mix((170, 162, 150), (206, 198, 184), rng.uniform())
            base = mix(base, (180, 170, 140), rng.uniform() * 0.4)

            def stone(dd, ox, oy, x0=x0, y0=y0, w=w, h=h, base=base):
                dd.rounded_rectangle([x0 + ox + 1.2, y0 + oy + 1.4, x0 + w + ox + 1.2, y0 + h + oy + 1.4], radius=7, fill=(70, 64, 60, 255))
                dd.rounded_rectangle([x0 + ox, y0 + oy, x0 + w + ox, y0 + h + oy], radius=7, fill=base + (255,))
                dd.rounded_rectangle([x0 + ox + 2, y0 + oy + 1.5, x0 + w + ox - 5, y0 + h * 0.45 + oy], radius=6, fill=lighter(base, 0.25) + (120,))
            wrap_draw(d, stone)
    noise = fbm(7, 4, 16)
    arr = np.asarray(img.convert('RGB'), np.float32) * (0.9 + noise[..., None] * 0.2)
    moss = fbm(8, 3, 4)
    arr = arr * (1 - (np.clip(moss - 0.62, 0, 1) * 2.0)[..., None] * 0.5) + np.array((96, 130, 70), np.float32) * (np.clip(moss - 0.62, 0, 1) * 2.0)[..., None] * 0.5
    return to_img(arr)


def farm():
    t = fbm(10, 4, 8)
    ys = np.arange(N, dtype=np.float32)
    rows = 0.5 + 0.5 * np.sin(ys / N * 2 * np.pi * 8)[:, None]
    rows = np.repeat(rows, N, axis=1)
    shade = np.clip(rows * 0.75 + t * 0.4 - 0.1, 0, 1)
    base = colorize(shade, (92, 62, 44), (156, 112, 76))
    img = to_img(base).convert('RGBA')
    layer = Image.new('RGBA', (N, N), (0, 0, 0, 0))
    d = ImageDraw.Draw(layer)
    rng = np.random.default_rng(11)
    for _ in range(500):
        x = rng.uniform(0, N)
        row = rng.integers(0, 8)
        y = (row + 0.25) * N / 8 + rng.uniform(-3, 3)
        r = rng.uniform(1, 2.6)
        c = mix((170, 128, 90), (196, 154, 110), rng.uniform())
        wrap_draw(d, lambda dd, ox, oy, x=x, y=y, r=r, c=c: dd.ellipse([x - r + ox, y - r * 0.6 + oy, x + r + ox, y + r * 0.6 + oy], fill=c + (220,)))
    img.alpha_composite(layer)
    return img.convert('RGB')


def sand():
    t = fbm(12, 5, 6)
    base = colorize(t, (206, 186, 142), (236, 222, 184))
    rng = np.random.default_rng(13)
    img = to_img(base)
    d = ImageDraw.Draw(img)
    for _ in range(900):
        x, y = rng.uniform(0, N), rng.uniform(0, N)
        c = mix((170, 150, 110), (250, 244, 226), rng.uniform())
        d.point((x, y), fill=c)
    return img


def noise_tex():
    r = fbm(20, 5, 4)
    g = fbm(40, 4, 8)
    b = fbm(60, 3, 2)
    arr = np.stack([r, g, b], -1) * 255
    return to_img(arr)


def forest():
    """Shaded forest floor: dark moss with fallen leaves and twigs."""
    t = fbm(70, 5, 4)
    base = colorize(np.clip((t - 0.25) * 1.8, 0, 1), (46, 84, 52), (84, 116, 62))
    img = to_img(base).convert('RGBA')
    layer = Image.new('RGBA', (N, N), (0, 0, 0, 0))
    d = ImageDraw.Draw(layer)
    rng = np.random.default_rng(71)
    for _ in range(1400):
        x, y = rng.uniform(0, N), rng.uniform(0, N)
        L = rng.uniform(2, 5)
        col = mix((36, 70, 44), (98, 140, 74), rng.uniform())
        wrap_draw(d, lambda dd, ox, oy, x=x, y=y, L=L, col=col: dd.line([(x + ox, y + oy), (x + ox + rng.uniform(-1, 1), y + oy - L)], fill=col + (150,), width=1))
    leaf_cols = [(176, 112, 56), (196, 146, 70), (150, 84, 48), (120, 120, 60), (210, 168, 90)]
    for _ in range(320):
        x, y = rng.uniform(0, N), rng.uniform(0, N)
        r = rng.uniform(1.6, 3.2)
        ang = rng.uniform(0, np.pi)
        col = leaf_cols[rng.integers(len(leaf_cols))]
        dx, dy = np.cos(ang) * r, np.sin(ang) * r * 0.5

        def leaf(dd, ox, oy, x=x, y=y, dx=dx, dy=dy, r=r, col=col):
            pts = [(x - dx + ox, y - dy + oy), (x + dy * 0.8 + ox, y - dx * 0.4 + oy), (x + dx + ox, y + dy + oy), (x - dy * 0.8 + ox, y + dx * 0.4 + oy)]
            dd.polygon([(p[0] + 0.6, p[1] + 0.8) for p in pts], fill=(30, 40, 30, 110))
            dd.polygon(pts, fill=col + (235,))
        wrap_draw(d, leaf)
    for _ in range(40):
        x, y = rng.uniform(0, N), rng.uniform(0, N)
        ang = rng.uniform(0, np.pi)
        L = rng.uniform(5, 12)
        wrap_draw(d, lambda dd, ox, oy, x=x, y=y, ang=ang, L=L: dd.line([(x + ox, y + oy), (x + np.cos(ang) * L + ox, y + np.sin(ang) * L * 0.5 + oy)], fill=(96, 70, 50, 200), width=1))
    img.alpha_composite(layer)
    return img.convert('RGB')


TEX_TASKS = [
    ('tex_grass', 'grass', ()),
    ('tex_dirt', 'dirt', ()),
    ('tex_stone', 'cobble', ()),
    ('tex_farm', 'farm', ()),
    ('tex_sand', 'sand', ()),
    ('tex_forest', 'forest', ()),
    ('tex_noise', 'noise_tex', ()),
]


if __name__ == '__main__':
    items = {n: globals()[fn]() for n, fn, _ in TEX_TASKS}
    sheet = Image.new('RGB', (N * 3 * 2, N * 2 * 2))
    for i, (n, im) in enumerate(items.items()):
        tile = Image.new('RGB', (N * 2, N * 2))
        for ox in (0, N):
            for oy in (0, N):
                tile.paste(im, (ox, oy))
        sheet.paste(tile, ((i % 3) * N * 2, (i // 3) * N * 2))
    sheet.save('preview_ground.png')
    print('ok')
