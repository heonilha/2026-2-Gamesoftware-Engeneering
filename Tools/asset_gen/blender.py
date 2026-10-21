"""Atlas sprites cut from the sheets rendered out of the Blender assets.

SimpleGame/Assets/Blender/scripts/render_sprites.py renders the 3D characters, monsters and
houses with the game's isometric camera, pack_sprites.py packs them into sheets and writes
blender_index.py. This module turns every packed frame into an atlas task, so the regular
build (and the game's first-run asset cache) never needs Blender itself.

A sprite listed here replaces the procedural sprite of the same name. Animated sets replace
the whole set: every procedural frame that starts with one of OVERRIDE_PREFIXES is dropped
so a 3D character never mixes with leftover 2D frames.
"""
import os
import re

from PIL import Image, ImageChops, ImageFilter

from blender_index import SHEETS, SPRITES

HERE = os.path.dirname(os.path.abspath(__file__))
SHEET_DIR = os.path.normpath(os.path.join(HERE, '..', '..', 'SimpleGame', 'Assets', 'Blender', 'sprites'))
OUTLINE = (44, 32, 44)          # soft dark plum, same family as the 2D art's line colour
_cache = {}

_ANIM = re.compile(r'^(?P<id>[a-z0-9_]+?)_(?:(?:down|up|side)_(?:idle|walk)|attack_(?:down|up|side)|idle|move|attack|hurt)_\d+$')


def _sheet(name):
    img = _cache.get(name)
    if img is None:
        img = Image.open(os.path.join(SHEET_DIR, name + '.png')).convert('RGBA')
        img.load()
        _cache[name] = img
    return img


def _outline(img, alpha):
    """Thin outline around the silhouette so the rendered models read like the drawn sprites."""
    pad = 2
    big = Image.new('RGBA', (img.size[0] + pad * 2, img.size[1] + pad * 2), (0, 0, 0, 0))
    big.alpha_composite(img, (pad, pad))
    a = big.getchannel('A')
    grown = a.filter(ImageFilter.MaxFilter(3))
    ring = ImageChops.subtract(grown, a).point(lambda v: int(v * alpha))
    line = Image.new('RGBA', big.size, OUTLINE + (0,))
    line.putalpha(ring)
    out = Image.alpha_composite(line, big)
    return out, pad


def frame(sheet, digest, x, y, w, h, ax, ay, fw, fd):
    """digest is only part of the cache key: a re-rendered sheet re-cuts its sprites."""
    img = _sheet(sheet).crop((x, y, x + w, y + h))
    img, pad = _outline(img, 0.55 if sheet == 'houses' else 0.8)
    return img, (ax + pad, ay + pad), (fw, fd)


TASKS = [(name, 'frame', (sheet, SHEETS[sheet], x, y, w, h, ax, ay, fw, fd))
         for name, sheet, x, y, w, h, ax, ay, fw, fd in SPRITES]

OVERRIDE_PREFIXES = sorted({m.group('id') + '_' for m in (_ANIM.match(t[0]) for t in TASKS) if m})
OVERRIDE_NAMES = {t[0] for t in TASKS}


def overrides(name):
    return name in OVERRIDE_NAMES or any(name.startswith(p) for p in OVERRIDE_PREFIXES)
