"""Generates every game asset into SimpleGame/Assets, with a per-sprite cache.

    python Tools/asset_gen/build.py [--force]

Each sprite is a task (name, module, function, args). A task's cache key hashes the source
of its module + art.py + its arguments, so after the first run only sprites whose drawing
code changed are regenerated; everything else is loaded from Tools/asset_gen/.cache.
Uncached tasks run in parallel worker processes.

Outputs
  atlas.png / atlas.txt          world sprites (characters, monsters, items, buildings, props)
  portraits.png / portraits.txt  dialogue bust portraits
  tex_*.png                      tileable ground textures
  manifest.txt                   source hash the game compares to decide if a rebuild is needed
Each .txt line: name x y w h anchorX anchorY footprintW footprintD

Progress is printed as "PROGRESS <done> <total> <name>" so the game can show a loading bar.
"""
import concurrent.futures as futures
import hashlib
import importlib
import os
import sys

from PIL import Image

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)

OUT = os.path.normpath(os.path.join(HERE, '..', '..', 'SimpleGame', 'Assets'))
CACHE = os.path.join(HERE, '.cache')
PAD = 4
GROUPS = {
    # 'blender' last: sprites rendered from the 3D assets replace procedural ones of the same name
    'atlas': ('characters', 'monsters', 'props', 'blender'),
    'portraits': ('portraits', 'blender'),
    'tex': ('ground',),
}


def normalized_source(path):
    with open(path, 'rb') as f:
        return f.read().replace(b'\r', b'')


def source_hash():
    """FNV-1a 64 over every generator script. SimpleGame/AssetCache.cpp computes the same value."""
    h = 0xcbf29ce484222325
    for name in sorted(n for n in os.listdir(HERE) if n.endswith('.py')):
        for chunk in (name.encode('utf-8'), b'\0', normalized_source(os.path.join(HERE, name)), b'\0'):
            for byte in chunk:
                h ^= byte
                h = (h * 0x100000001b3) & 0xFFFFFFFFFFFFFFFF
    return '%016x' % h


def collect_tasks():
    """-> list of dict(group, name, module, fn, args, kwargs)."""
    tasks = []
    for group, modules in GROUPS.items():
        for mod_name in modules:
            mod = importlib.import_module(mod_name)
            table = {'props': 'PROP_TASKS', 'ground': 'TEX_TASKS'}.get(mod_name, 'TASKS')
            if group == 'portraits' and mod_name == 'blender':
                table = 'PORTRAIT_TASKS'
            for entry in getattr(mod, table):
                name, fn, args = entry[0], entry[1], entry[2]
                kwargs = entry[3] if len(entry) > 3 else {}
                tasks.append(dict(group=group, name=name, module=mod_name, fn=fn, args=args, kwargs=kwargs))
    # Blender-rendered sets win over the procedural drawings (whole animation sets, not frame by frame)
    blender = importlib.import_module('blender')
    tasks = [t for t in tasks if t['group'] != 'atlas' or t['module'] == 'blender' or not blender.overrides(t['name'])]
    # same for dialogue portraits: a 3D bust replaces the 2D portrait with the same key
    tasks = [t for t in tasks if t['group'] != 'portraits' or t['module'] == 'blender'
             or t['name'] not in blender.PORTRAIT_NAMES]
    return tasks


# modules whose drawing code is reused by another generator module
DEPENDS = {'portraits': ('characters',), 'blender': ('blender_index',)}


def task_key(task, module_sources):
    h = hashlib.sha1()
    h.update(module_sources[task['module']])
    for dep in DEPENDS.get(task['module'], ()):
        h.update(module_sources[dep])
    h.update(module_sources['art'])
    h.update(repr((task['name'], task['fn'], task['args'], sorted(task['kwargs'].items()))).encode('utf-8'))
    return h.hexdigest()


def cache_paths(key):
    return os.path.join(CACHE, key + '.png'), os.path.join(CACHE, key + '.txt')


def run_task(task, key):
    """Worker entry point: draw one sprite and store it in the cache."""
    mod = importlib.import_module(task['module'])
    result = getattr(mod, task['fn'])(*task['args'], **task['kwargs'])
    png, meta = cache_paths(key)
    if isinstance(result, Image.Image):
        img, anchor, footprint = result, (0, 0), (0, 0)
    else:
        img, anchor, footprint = result
    img.save(png)
    with open(meta, 'w') as f:
        f.write('%f %f %g %g\n' % (anchor[0], anchor[1], footprint[0], footprint[1]))
    return task['name']


def load_cached(key):
    png, meta = cache_paths(key)
    img = Image.open(png)
    img.load()
    with open(meta) as f:
        ax, ay, fw, fd = (float(v) for v in f.read().split())
    return img, (ax, ay), (fw, fd)


def trim(img, anchor):
    """Crop transparent borders; the anchor moves with the crop."""
    bbox = img.getbbox()
    if not bbox:
        return img.crop((0, 0, 1, 1)), anchor
    return img.crop(bbox), (anchor[0] - bbox[0], anchor[1] - bbox[1])


def pack(items, width):
    """Shelf packer. items: {name: (img, anchor, footprint)} -> (atlas image, table lines)."""
    order = sorted(items.items(), key=lambda kv: (-kv[1][0].size[1], kv[0]))
    placements = []
    x = y = shelf = 0
    for name, (img, anchor, fp) in order:
        w, h = img.size
        if x + w + PAD * 2 > width:
            x, y, shelf = 0, y + shelf, 0
        placements.append((name, img, anchor, fp, x + PAD, y + PAD))
        x += w + PAD * 2
        shelf = max(shelf, h + PAD * 2)
    height = y + shelf
    height = (height + 63) // 64 * 64
    atlas = Image.new('RGBA', (width, height), (0, 0, 0, 0))
    lines = []
    for name, img, (ax, ay), (fw, fd), px, py in placements:
        atlas.alpha_composite(img.convert('RGBA'), (px, py))
        lines.append(f'{name} {px} {py} {img.size[0]} {img.size[1]} {ax:.1f} {ay:.1f} {fw:g} {fd:g}')
    return atlas, lines


def progress(done, total, name):
    print(f'PROGRESS {done} {total} {name}', flush=True)


def main():
    force = '--force' in sys.argv
    os.makedirs(OUT, exist_ok=True)
    os.makedirs(CACHE, exist_ok=True)

    module_sources = {n[:-3]: normalized_source(os.path.join(HERE, n)) for n in os.listdir(HERE) if n.endswith('.py')}
    tasks = collect_tasks()
    keys = [task_key(t, module_sources) for t in tasks]
    todo = [i for i, k in enumerate(keys) if force or not all(os.path.exists(p) for p in cache_paths(k))]
    total = len(tasks)
    done = total - len(todo)
    print(f'STAGE {len(todo)} of {total} sprites need drawing ({done} cached)', flush=True)
    progress(done, total, 'cache')

    if todo:
        workers = max(1, min(os.cpu_count() or 4, 12))
        with futures.ProcessPoolExecutor(max_workers=workers) as pool:
            jobs = [pool.submit(run_task, tasks[i], keys[i]) for i in todo]
            for job in futures.as_completed(jobs):
                done += 1
                progress(done, total, job.result())

    print('STAGE packing atlases', flush=True)
    atlas_items, portrait_items = {}, {}
    for t, k in zip(tasks, keys):
        img, anchor, fp = load_cached(k)
        if t['group'] == 'atlas':
            img, anchor = trim(img, anchor)
            atlas_items[t['name']] = (img, anchor, fp)
        elif t['group'] == 'portraits':
            img, anchor = trim(img, anchor)
            portrait_items[t['name']] = (img, anchor, fp)
        else:
            img.save(os.path.join(OUT, t['name'] + '.png'), optimize=True)

    for stem, items in (('atlas', atlas_items), ('portraits', portrait_items)):
        atlas, lines = pack(items, 2048)
        atlas.save(os.path.join(OUT, stem + '.png'), optimize=True)
        with open(os.path.join(OUT, stem + '.txt'), 'w', encoding='utf-8') as f:
            f.write('\n'.join(lines) + '\n')

    with open(os.path.join(OUT, 'manifest.txt'), 'w', encoding='utf-8') as f:
        f.write('source_hash=' + source_hash() + '\n')
    print('DONE ' + OUT, flush=True)


if __name__ == '__main__':
    main()
