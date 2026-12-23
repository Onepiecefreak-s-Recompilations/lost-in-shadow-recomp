# The title screen's "Press any button" line for the PC controls (lyt_title{,_us,_en_eu,_fr,_ge,_it,_sp}.bin timg/press_*.tpl
# and press_k_*.tpl, 512x64), drawn again with the key that starts the game (Enter; Space and a left click work too).
#
# The game's pictures are a serif line in two forms: press_<lang> (RGB5A3) is a half-transparent white fill
# (alpha ~145) with a dark ~50 outline and a faint white halo; press_k_<lang> (RGB565, no alpha) is the same line in
# white with a soft glow on black. Both are rebuilt here from text, in a system serif, with that treatment.
from PIL import Image, ImageDraw, ImageFont, ImageFilter
import os

W, H = 512, 64
FONT_DIR = os.environ.get('WINDIR', 'C:/Windows') + '/Fonts'
FONT = os.environ.get('LIS_TITLE_FONT', 'constan.ttf')   # Constantia: the closest system serif
SIZE = 35

TEXT = {
    'en': 'Press Enter',
    'fr': 'Appuyer sur Entrée',
    'ge': 'Bitte Enter drücken',
    'it': 'Premi Invio',
    'sp': 'Pulsa Intro',
}


def text_mask(text, size=None, font=None, bold=False):
    size = size or SIZE; font = font or FONT
    f = ImageFont.truetype(os.path.join(FONT_DIR, font), size)
    m = Image.new('L', (W, H), 0)
    d = ImageDraw.Draw(m)
    bb = d.textbbox((0, 0), text, font=f, anchor='ls')
    x = (W - (bb[2] - bb[0])) / 2 - bb[0]
    d.text((x, 44), text, font=f, fill=255, anchor='ls', stroke_width=1 if bold else 0, stroke_fill=255)
    return m


def outlined(text):
    """press_<lang>: white fill at alpha 145, dark outline, faint halo."""
    m = text_mask(text)
    grow1 = m.filter(ImageFilter.MaxFilter(3))
    grow2 = grow1.filter(ImageFilter.MaxFilter(3))
    im = Image.new('RGBA', (W, H), (255, 255, 255, 0))
    px, a, b, c = im.load(), m.load(), grow1.load(), grow2.load()
    for y in range(H):
        for x in range(W):
            if a[x, y] > 128:
                px[x, y] = (255, 255, 255, 145)
            elif b[x, y] > 64:
                v = 50
                px[x, y] = (v, v + 8, v + 8, 255)
            elif c[x, y] > 64:
                px[x, y] = (255, 255, 255, 72)
    return im


def glow(text):
    """press_k_<lang>: white line with a soft glow on black (no alpha)."""
    m = text_mask(text, bold=True)
    blur = m.filter(ImageFilter.GaussianBlur(4))
    out = Image.new('RGB', (W, H), (0, 0, 0))
    o, mm, bl = out.load(), m.load(), blur.load()
    for y in range(H):
        for x in range(W):
            v = max(mm[x, y], min(255, int(bl[x, y] * 1.6)))
            o[x, y] = (v, v, v)
    return out


def build():
    return {lang: (outlined(t), glow(t)) for lang, t in TEXT.items()}


if __name__ == '__main__':
    import sys
    out = sys.argv[1] if len(sys.argv) > 1 else '.'
    for lang, (a, b) in build().items():
        a.save(os.path.join(out, f'press_{lang}.png'))
        b.save(os.path.join(out, f'press_k_{lang}.png'))
