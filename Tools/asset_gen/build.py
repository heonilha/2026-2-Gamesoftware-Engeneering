"""Generates every game asset into SimpleGame/Assets.

    python Tools/asset_gen/build.py

Outputs
  atlas.png / atlas.txt          all world sprites (characters, buildings, props, markers)
  portraits.png / portraits.txt  dialogue bust portraits
  tex_*.png                      tileable ground textures
Each .txt line: name x y w h anchorX anchorY footprintW footprintD
"""
import os
import sys

from PIL import Image

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)

import characters  # noqa: E402
import ground  # noqa: E402
import portraits  # noqa: E402
import props  # noqa: E402

OUT = os.path.normpath(os.path.join(HERE, '..', '..', 'SimpleGame', 'Assets'))
PAD = 2


def pack(items, size):
    """Shelf packer. items: {name: (img, (ax, ay), (fw, fd))} -> (atlas image, lines)."""
    order = sorted(items.items(), key=lambda kv: (-kv[1][0].size[1], kv[0]))
    atlas = Image.new('RGBA', size, (0, 0, 0, 0))
    x = y = shelf = 0
    lines = []
    for name, (img, (ax, ay), (fw, fd)) in order:
        w, h = img.size
        if x + w + PAD > size[0]:
            x, y, shelf = 0, y + shelf + PAD, 0
        if y + h + PAD > size[1]:
            raise RuntimeError('atlas overflow at ' + name)
        atlas.alpha_composite(img, (x + PAD, y + PAD))
        lines.append(f'{name} {x + PAD} {y + PAD} {w} {h} {ax:.1f} {ay:.1f} {fw:g} {fd:g}')
        x += w + PAD
        shelf = max(shelf, h)
    return atlas, lines


def main():
    os.makedirs(OUT, exist_ok=True)
    sprites = {}
    for name, design in characters.CAST.items():
        print('character', name, flush=True)
        for (view, i), img in characters.build_sheet(design).items():
            sprites[f'{name}_{view}_{i}'] = (img, (characters.FW / 2, 116), (0, 0))
    print('props', flush=True)
    sprites.update(props.all_props())
    atlas, lines = pack(sprites, (2048, 2048))
    atlas.save(os.path.join(OUT, 'atlas.png'), optimize=True)
    with open(os.path.join(OUT, 'atlas.txt'), 'w', encoding='utf-8') as f:
        f.write('\n'.join(lines) + '\n')

    faces = {}
    for name, design in portraits.PORTRAIT_CAST.items():
        for expr in portraits.EXPRESSIONS:
            print('portrait', name, expr, flush=True)
            faces[f'{name}_{expr}'] = (portraits.draw_portrait(design, expr), (portraits.PW / 2, portraits.PH), (0, 0))
    patlas, plines = pack(faces, (2048, 2048))
    bbox = patlas.getbbox()
    patlas = patlas.crop((0, 0, 2048, min(2048, ((bbox[3] + 63) // 64) * 64)))
    patlas.save(os.path.join(OUT, 'portraits.png'), optimize=True)
    with open(os.path.join(OUT, 'portraits.txt'), 'w', encoding='utf-8') as f:
        f.write('\n'.join(plines) + '\n')

    print('ground', flush=True)
    for name, img in ground.all_ground().items():
        img.save(os.path.join(OUT, name + '.png'), optimize=True)
    print('done ->', OUT)


if __name__ == '__main__':
    main()
