"""Dialogue portraits rendered from the character sprite code itself.

The portrait is the character's front view drawn at PORTRAIT_SCALE times the sprite resolution and
cropped to the upper body, so face, hair, eyes and clothes are guaranteed to match the sprite the
player sees in the world. Expressions (normal / happy / worried) come from characters.face_front.
"""
import characters as ch

PORTRAIT_SCALE = 4.5
CROP = (6, 10, 90, 99)          # sprite-space box: hat brim to hips
CORE_CAST = ('elder', 'sohee', 'deokbae', 'sunja')
EXPRESSIONS = ('normal', 'happy', 'worried')


def portrait_sprite(name, expr):
    pose = dict(ch.idle_pose(0))
    pose['expr'] = expr
    img = ch.draw_front(ch.CAST[name], pose, 'down', scale=PORTRAIT_SCALE)
    k = PORTRAIT_SCALE
    img = img.crop(tuple(int(round(v * k)) for v in CROP))
    return img, (img.size[0] / 2, img.size[1]), (0, 0)


TASKS = [(f'{n}_{e}', 'portrait_sprite', (n, e)) for n in CORE_CAST for e in EXPRESSIONS]


if __name__ == '__main__':
    from PIL import Image
    from art import checker_bg
    imgs = [portrait_sprite(n, e)[0] for n in CORE_CAST for e in EXPRESSIONS]
    w, h = imgs[0].size
    sheet = Image.new('RGBA', (w * 3, h * len(CORE_CAST)), (0, 0, 0, 0))
    for i, im in enumerate(imgs):
        sheet.alpha_composite(im, ((i % 3) * w, (i // 3) * h))
    checker_bg(sheet, (60, 64, 84), (54, 58, 76), 16).save('preview_portraits.png')
    print('ok')
