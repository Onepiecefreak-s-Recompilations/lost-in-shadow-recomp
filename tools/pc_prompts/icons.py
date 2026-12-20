# Keyboard / mouse prompt icons for Lost in Shadow's PC controls, drawn in the game's own button-icon style.
#
# The game's prompt icons (lyt_tutori.bin timg/bu_*.tpl, 32x32) are flat light-grey embossed shapes: a face of
# about 205, a light rim of 213-230 along the top, a dark rim of 51-110 along the bottom and sides, a darker side
# band under key-like buttons (bu_b: 139 / 106 / 90) and thin dark-grey (65-100) engraved labels. The iconography
# (a key cap with its label, a mouse seen from above with the bound button marked) follows One Piece Unlimited
# Cruise's PC button art (one_piece_unlimited_cruise_1/programs/apps/play/web/play/ui/keyglyph.js), redrawn in
# that monochrome style: the bound mouse button is a darker grey instead of OPUC's gold.
#
# Every icon is drawn at 4x and reduced to 32x32 RGBA. Nothing here is taken from the game's pictures.
from PIL import Image, ImageDraw, ImageFont, ImageFilter
import os

S = 4                    # supersampling
N = 32                   # icon size
FACE, FACE_HI, RIM_HI = 204, 214, 232
EDGE, SIDE_TOP, SIDE, SIDE_LOW = 78, 140, 108, 88
INK = 70
MARK = 72                # the bound mouse button
FONT_DIR = os.environ.get('WINDIR', 'C:/Windows') + '/Fonts'


def font(px, bold=False):
    name = 'bahnschrift.ttf'
    f = ImageFont.truetype(os.path.join(FONT_DIR, name), int(px * S))
    try:
        f.set_variation_by_name('SemiBold' if bold else 'Regular')
    except Exception:
        pass
    return f


def g(v, a=255):
    return (v, v, v, a)


def canvas():
    return Image.new('RGBA', (N * S, N * S), (0, 0, 0, 0))


def finish(im):
    small = im.resize((N, N), Image.LANCZOS)
    px = small.load()
    for y in range(N):
        for x in range(N):
            r, gg, b, a = px[x, y]
            if a < 24:
                px[x, y] = (0, 0, 0, 0)
    return small


def keycap(d, x0, y0, x1, y1, pressed=False, r=3.0):
    """A key cap from (x0, y0) to (x1, y1) in icon pixels: a side band below the face; pressed lowers the face."""
    s = S
    band = 1.2 if pressed else 3.0
    drop = 1.8 if pressed else 0.0
    fy0, fy1 = y0 + drop, y1 - band
    # side band (the key's height), then its dark outline
    d.rounded_rectangle([x0 * s, (fy0 + 2) * s, x1 * s, y1 * s], radius=r * s, fill=g(SIDE), outline=g(EDGE), width=int(1.1 * s))
    d.rectangle([(x0 + 1.2) * s, (fy1 - 0.5) * s, (x1 - 1.2) * s, (fy1 + band * 0.45) * s], fill=g(SIDE_TOP))
    # face with a light top rim and a dark outline
    d.rounded_rectangle([x0 * s, fy0 * s, x1 * s, fy1 * s], radius=r * s, fill=g(FACE), outline=g(EDGE), width=int(1.1 * s))
    for k in range(6):   # darken toward the lower edge of the face
        t = (k + 1) / 6
        d.rounded_rectangle([(x0 + 1.0) * s, (fy1 - 4.0 + 3.0 * t) * s, (x1 - 1.0) * s, (fy1 - 1.0) * s],
                            radius=r * 0.7 * s, fill=g(int(FACE - 30 * t)))
    d.rounded_rectangle([x0 * s, fy0 * s, x1 * s, fy1 * s], radius=r * s, outline=g(EDGE), width=int(1.1 * s))
    d.rounded_rectangle([(x0 + 1.4) * s, (fy0 + 1.1) * s, (x1 - 1.4) * s, (fy0 + 2.4) * s], radius=1 * s, fill=g(RIM_HI))
    return (x0 + x1) / 2, (fy0 + fy1) / 2 - 0.3


def label(d, cx, cy, text, px):
    f = font(px)
    bb = d.textbbox((0, 0), text, font=f, anchor='lt')
    w, h = bb[2] - bb[0], bb[3] - bb[1]
    d.text((cx * S - w / 2 - bb[0], cy * S - h / 2 - bb[1]), text, font=f, fill=g(INK))


def key_icon(text, px, pressed=False, wide=False):
    im = canvas(); d = ImageDraw.Draw(im)
    if wide:
        cx, cy = keycap(d, 0.8, 6.5, 31.2, 26.5, pressed, r=3.5)
    else:
        cx, cy = keycap(d, 2.5, 2.0, 29.5, 30.0, pressed, r=3.5)
    if text == '-':
        d.rectangle([(cx - 5.5) * S, (cy - 1.1) * S, (cx + 5.5) * S, (cy + 1.1) * S], fill=g(INK))
    else:
        label(d, cx, cy, text, px)
    return finish(im)


def triangle(d, cx, cy, dirn, size):
    s = S; h = size
    pts = {'up': [(cx, cy - h / 2), (cx - h / 2, cy + h / 3), (cx + h / 2, cy + h / 3)],
           'down': [(cx, cy + h / 2), (cx - h / 2, cy - h / 3), (cx + h / 2, cy - h / 3)],
           'left': [(cx - h / 2, cy), (cx + h / 3, cy - h / 2), (cx + h / 3, cy + h / 2)],
           'right': [(cx + h / 2, cy), (cx - h / 3, cy - h / 2), (cx - h / 3, cy + h / 2)]}[dirn]
    d.polygon([(x * s, y * s) for x, y in pts], fill=g(INK))


def cluster(labels):
    """An inverted T of four small keys: labels = (up, left, down, right); a label is a letter or an arrow name."""
    im = canvas(); d = ImageDraw.Draw(im)
    kw, kh = 10.3, 11.5
    spots = [((N - kw) / 2, 1.0), (0.4, 1.5 + kh), ((N - kw) / 2, 1.5 + kh), (N - kw - 0.4, 1.5 + kh)]
    for (x, y), lab in zip(spots, labels):
        cx, cy = keycap(d, x, y, x + kw, y + kh + 2, r=2.0)
        if lab in ('up', 'down', 'left', 'right'):
            triangle(d, cx, cy, lab, 5.0)
        else:
            label(d, cx, cy, lab, 7.6)
    return finish(im)


def mouse(button):
    """A mouse seen from above (left, right or none marked)."""
    im = canvas(); d = ImageDraw.Draw(im); s = S
    x0, y0, x1, y1 = 5.5, 1.0, 26.5, 30.0
    split = 13.0
    body = [x0 * s, y0 * s, x1 * s, y1 * s]
    # under-shadow, body, rims
    d.rounded_rectangle([x0 * s, (y0 + 1) * s, x1 * s, (y1 + 0.5) * s], radius=9 * s, fill=g(SIDE_LOW))
    d.rounded_rectangle(body, radius=9 * s, fill=g(FACE), outline=g(EDGE), width=int(1.1 * s))
    mask = Image.new('L', im.size, 0); ImageDraw.Draw(mask).rounded_rectangle(body, radius=9 * s, fill=255)
    over = Image.new('RGBA', im.size, (0, 0, 0, 0)); od = ImageDraw.Draw(over)
    if button in ('L', 'R'):
        bx0 = x0 if button == 'L' else (x0 + x1) / 2
        od.rectangle([bx0 * s, y0 * s, (bx0 + (x1 - x0) / 2) * s, split * s], fill=g(MARK))
        od.rectangle([(bx0 + 1.6) * s, (y0 + 1.6) * s, (bx0 + (x1 - x0) / 2 - 1.6) * s, (y0 + 2.6) * s], fill=g(150))
    od.ellipse([(x0 + 2) * s, (split + 2.5) * s, (x0 + 5) * s, (y1 - 3) * s], fill=g(RIM_HI, 150))
    od.rectangle([x0 * s, (y1 - 3.2) * s, x1 * s, y1 * s], fill=g(SIDE, 110))
    im.paste(over, (0, 0), Image.composite(over, Image.new('RGBA', im.size, (0, 0, 0, 0)), mask))
    d = ImageDraw.Draw(im)
    d.rounded_rectangle(body, radius=9 * s, outline=g(EDGE), width=int(1.1 * s))
    d.line([(x0 + 0.6) * s, split * s, (x1 - 0.6) * s, split * s], fill=g(EDGE), width=int(1.0 * s))
    d.line([(x0 + x1) / 2 * s, (y0 + 0.5) * s, (x0 + x1) / 2 * s, split * s], fill=g(EDGE), width=int(1.0 * s))
    # wheel
    wx = (x0 + x1) / 2
    d.rounded_rectangle([(wx - 1.3) * s, (y0 + 4) * s, (wx + 1.3) * s, (y0 + 9) * s], radius=1.2 * s, fill=g(150), outline=g(EDGE), width=int(0.8 * s))
    return finish(im)


def blank():
    return Image.new('RGBA', (N, N), (0, 0, 0, 0))


# What each game picture becomes (pack, picture) -> icon. The bindings are the approved PC scheme
# (programs/Recomp/docs/pc-controls-proposal.md): in game A = Space, B = left click, Z = right click, C = Left Shift,
# + = Esc, - / 1 / 2 = their keys, the D-pad = the arrow keys (Q / E too), the Nunchuk stick = W/A/S/D;
# in the pause menu's memory pages A = left click.
def build(keys=None):
    """keys: the letters on the keys at the W / A / S / D positions (QWERTY by default; AZERTY gives Z / Q / S / D)."""
    w, a, s_, d_ = keys or ('W', 'A', 'S', 'D')
    tut = {
        'bu_a': key_icon('Space', 9.0, wide=True),
        'bu_b': mouse('L'),
        'bu_c': key_icon('Shift', 8.6),
        'bu_z': mouse('R'),
        'bu_plus': key_icon('Esc', 10.5),
        'bu_minus': key_icon('-', 14),
        'bu_one': key_icon('1', 15),
        'bu_two': key_icon('2', 15),
        'bu_jyuji': cluster(('up', 'left', 'down', 'right')),
        'bu_stic': cluster((w, a, s_, d_)),
        # stick prompts (the layout is edited so these are no longer flipped or turned):
        # climb up: the layout has no slot for bu_stics_3_1 (not in tutori.brlyt's txl1), so both frames show this
        # W and the layout edit moves one of them down for a key-press bob; the stick-base panes are hidden
        'bu_stic_b': key_icon(w, 15),
        'bu_stics_3_2': key_icon(s_, 15),                  # climb down / crawl, resting
        'bu_stics_3_3': key_icon(s_, 15, pressed=True),    # climb down / crawl, pressed
    }
    memor = {'bu_a': mouse('L')}
    return {'lyt_tutori': tut, 'lyt_p_memor': memor}


if __name__ == '__main__':
    import sys
    out = sys.argv[1] if len(sys.argv) > 1 else '.'
    for pack, icons in build().items():
        for name, im in icons.items():
            im.save(os.path.join(out, f'{pack}__{name}.png'))
