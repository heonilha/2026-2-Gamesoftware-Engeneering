"""Atlas sprites cut from the sheets rendered out of the Blender assets.

SimpleGame/Assets/Blender/scripts/render_sprites.py renders the 3D characters, monsters and
houses with the game's isometric camera, pack_sprites.py packs them into sheets and writes
blender_index.py. This module turns every packed frame into an atlas task, so the regular
build (and the game's first-run asset cache) never needs Blender itself.

A sprite listed here replaces the procedural sprite of the same name. Animated sets replace
the whole set: every procedural animation frame of an id rendered here is dropped (frame counts
differ), so a 3D character never mixes with leftover 2D frames. Other sprites that merely share
the prefix (e.g. the "mushroom_patch" decoration) are kept.

Frames on the 'portraits' sheet are dialogue busts (<id>_<face>); they go to portraits.png via
PORTRAIT_TASKS and replace the 2D portrait of the same key (portraits.py).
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


def portrait_frame(sheet, digest, x, y, w, h, ax, ay, fw, fd):
    """Dialogue bust: outlined like the world sprites, but the cut at the waist gets no line."""
    img = _sheet(sheet).crop((x, y, x + w, y + h))
    img, pad = _outline(img, 0.8)
    img = img.crop((0, 0, img.size[0], img.size[1] - pad))
    return img, (ax + pad, ay + pad), (fw, fd)


PORTRAIT_SHEET = 'portraits'
TASKS = [(name, 'frame', (sheet, SHEETS[sheet], x, y, w, h, ax, ay, fw, fd))
         for name, sheet, x, y, w, h, ax, ay, fw, fd in SPRITES if sheet != PORTRAIT_SHEET]
# rendered by render_sprites.py (portraits) — build.py packs these into portraits.png, not the atlas
PORTRAIT_TASKS = [(name, 'portrait_frame', (sheet, SHEETS[sheet], x, y, w, h, ax, ay, fw, fd))
                  for name, sheet, x, y, w, h, ax, ay, fw, fd in SPRITES if sheet == PORTRAIT_SHEET]
PORTRAIT_NAMES = {t[0] for t in PORTRAIT_TASKS}

OVERRIDE_IDS = {m.group('id') for m in (_ANIM.match(t[0]) for t in TASKS) if m}
OVERRIDE_NAMES = {t[0] for t in TASKS}


def overrides(name):
    if name in OVERRIDE_NAMES:
        return True
    m = _ANIM.match(name)
    return bool(m) and m.group('id') in OVERRIDE_IDS
