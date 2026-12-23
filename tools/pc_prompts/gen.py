# Generates runtime/src/hle/lis/pc_prompts.inc: which pictures show a button, the "Press Enter" title pictures, layout edits and
# the sentences that name a control, for hle/lis/pc_prompts.cpp.
#
#   py -3 tools/pc_prompts/gen.py [--extract <data/extract/DATA/files>] [--preview <dir>]
#
# The buttons themselves are drawn at run time from the icon sheet (tools/button-icons/gen.cs, style "shadow"). The title
# pictures are drawn by title.py (nothing is taken from the game), encoded here into the texture format of the game's own and
# run-length packed. The extracted disc is only read to check each target's size and format; the runtime checks them again
# on the player's data and leaves any picture that differs alone.
import os, struct, sys, zlib
sys.path.insert(0, os.path.dirname(__file__))
import title, generic

ROOT = os.path.abspath(os.path.join(os.path.dirname(__file__), '..', '..'))
OUT = os.path.join(ROOT, 'runtime', 'src', 'hle', 'lis', 'pc_prompts.inc')

# (pack file, picture) -> (width, height, GX texture format) as on the PAL disc (SDWP18)
FMT_I4, FMT_RGB565, FMT_RGB5A3, FMT_CMPR = 0, 4, 5, 14


# ---------------------------------------------------------------------------------------------------------- encoders
def rgb5a3(px):
    r, g, b, a = px
    if a >= 0xF0:
        return 0x8000 | (r >> 3) << 10 | (g >> 3) << 5 | (b >> 3)
    return (a >> 5) << 12 | (r >> 4) << 8 | (g >> 4) << 4 | (b >> 4)


def rgb565(px):
    r, g, b = px[:3]
    return (r >> 3) << 11 | (g >> 2) << 5 | (b >> 3)


def tiles(w, h, bw, bh):
    for by in range(0, h, bh):
        for bx in range(0, w, bw):
            yield bx, by


def enc_16bit(im, fn):
    w, h = im.size; p = im.load(); out = bytearray()
    for bx, by in tiles(w, h, 4, 4):
        for y in range(4):
            for x in range(4):
                out += struct.pack('>H', fn(p[bx + x, by + y]))
    return bytes(out)


def enc_cmpr(im):
    """DXT1-style CMPR with 1-bit alpha: per 4x4 block the darkest and lightest opaque pixels as endpoints."""
    w, h = im.size; p = im.load(); out = bytearray()

    def c565(c):
        return (c[0] >> 3) << 11 | (c[1] >> 2) << 5 | (c[2] >> 3)

    def back(v):
        return ((v >> 11) * 255 // 31, (v >> 5 & 63) * 255 // 63, (v & 31) * 255 // 31)

    for bx, by in tiles(w, h, 8, 8):
        for sy in (0, 4):
            for sx in (0, 4):
                blk = [p[bx + sx + x, by + sy + y] for y in range(4) for x in range(4)]
                opaque = [c for c in blk if c[3] >= 128]
                has_t = len(opaque) < 16
                if not opaque:
                    out += struct.pack('>HHI', 0, 0, 0xFFFFFFFF); continue
                # try every pair of the block's opaque colours as endpoints; keep the pair with the least error
                cands = sorted(set(c565(c) for c in opaque))
                best = None
                for ia in range(len(cands)):
                    for ib in range(ia, len(cands)):
                        a, b = cands[ib], cands[ia]
                        if has_t:   # 3-colour mode: c0 <= c1, index 3 = transparent
                            if a > b: a, b = b, a
                            pal = [back(a), back(b), tuple((x + y) // 2 for x, y in zip(back(a), back(b)))]
                        else:       # 4-colour mode: c0 > c1
                            if a == b:
                                if a < 0xFFFF: a += 1
                                else: b -= 1
                            if a < b: a, b = b, a
                            ca, cb = back(a), back(b)
                            pal = [ca, cb, tuple((2 * x + y) // 3 for x, y in zip(ca, cb)), tuple((x + 2 * y) // 3 for x, y in zip(ca, cb))]
                        err = 0; idx = 0
                        for c in blk:
                            if has_t and c[3] < 128:
                                k = 3
                            else:
                                errs = [sum((pal[i][j] - c[j]) ** 2 for j in range(3)) for i in range(len(pal))]
                                k = min(range(len(pal)), key=errs.__getitem__); err += errs[k]
                            idx = idx << 2 | k
                        if best is None or err < best[0]: best = (err, a, b, idx)
                _, a, b, idx = best
                out += struct.pack('>HHI', a, b, idx)
    return bytes(out)


def encode(im, fmt):
    if fmt == FMT_RGB5A3: return enc_16bit(im.convert('RGBA'), rgb5a3)
    if fmt == FMT_RGB565: return enc_16bit(im.convert('RGBA'), rgb565)
    if fmt == FMT_CMPR: return enc_cmpr(im.convert('RGBA'))
    raise ValueError(fmt)


def rle(data):
    """Runs of 16-bit words: (count 1..255, high byte, low byte) triples (every texture format here is word-sized)."""
    assert len(data) % 2 == 0
    words = [data[i:i + 2] for i in range(0, len(data), 2)]
    out = bytearray(); i = 0
    while i < len(words):
        j = i
        while j < len(words) and j - i < 255 and words[j] == words[i]: j += 1
        out += bytes((j - i,)) + words[i]; i = j
    return bytes(out)


# ------------------------------------------------------------------------------------------------ disc check (dev)
def disc_formats(extract):
    """(pack, picture) -> (w, h, fmt, data size) from the extracted disc, for the checks below."""
    sys.path.insert(0, os.path.dirname(__file__))
    from disc import pack_arc_files, tpl_header
    found = {}
    for pack in ('lyt_tutori', 'lyt_p_memor', 'lyt_title_en_eu', 'lyt_title_fr', 'lyt_title_ge', 'lyt_title_it', 'lyt_title_sp',
                 'lyt_title_us', 'lyt_title'):
        for name, data in pack_arc_files(os.path.join(extract, 'data', pack + '.bin')):
            if name.endswith('.tpl'):
                found[(pack, os.path.basename(name)[:-4])] = tpl_header(data)
    return found


# ---------------------------------------------------------------------------------------------------------- output
def c_bytes(b, indent='    '):
    lines = []
    for i in range(0, len(b), 24):
        lines.append(indent + ''.join('0x%02X,' % x for x in b[i:i + 24]))
    return '\n'.join(lines)


def c_u16(s):
    return 'u"' + ''.join(c if (32 <= ord(c) < 127 and c not in '"\\') else '\\u%04X' % ord(c) for c in s) + '"'


# The pictures that show a button: (pack, picture, what is bound (controls.cpp Prompt), pixels lower).
BUTTONS = [
    ('lyt_tutori', 'bu_a', 'jump', 0), ('lyt_tutori', 'bu_b', 'grab', 0), ('lyt_tutori', 'bu_c', 'c', 0), ('lyt_tutori', 'bu_z', 'grab2', 0),
    ('lyt_tutori', 'bu_plus', 'pause', 0), ('lyt_tutori', 'bu_minus', 'minus', 0), ('lyt_tutori', 'bu_one', '1', 0), ('lyt_tutori', 'bu_two', '2', 0),
    ('lyt_tutori', 'bu_jyuji', 'turn', 0), ('lyt_tutori', 'bu_stic', 'move', 0),
    # the stick prompts, with the layout edits below: climb up; climb down / crawl at rest and pressed
    ('lyt_tutori', 'bu_stic_b', 'up', 0), ('lyt_tutori', 'bu_stics_3_2', 'down', 0), ('lyt_tutori', 'bu_stics_3_3', 'down', 1.5),
    ('lyt_p_memor', 'bu_a', 'confirm', 0),
]
# (pack, picture suffix, language of the text). The PAL game opens one pack per language, the NTSC-U game lyt_title_us
# (three pictures), the NTSC-J game lyt_title, whose own line is English ("Press any button") too. All three discs carry
# all of these packs.
TITLES = [('lyt_title_en_eu', 'en', 'en'), ('lyt_title_fr', 'fr', 'fr'), ('lyt_title_ge', 'ge', 'ge'), ('lyt_title_it', 'it', 'it'),
          ('lyt_title_sp', 'sp', 'sp'), ('lyt_title_us', 'us', 'en'), ('lyt_title_us', 'fr', 'fr'), ('lyt_title_us', 'sp', 'sp'),
          ('lyt_title', 'jp', 'en')]

# Stick prompts in lyt_tutori (tutori.brlyt, N_stick_*): the game flips and turns two stick pictures to show
# up / down / crawl; pictures with a letter must not be flipped or turned, so the panes are straightened and pointed at
# their own pictures (one for up, one for down and crawl), and the stick-base panes are hidden.
LAYOUT_EDITS = [
    # (pack, brlyt, op, pane or material, values)
    ('lyt_tutori', 'blyt/tutori.brlyt', 'visible', 'base1', (0,)),
    ('lyt_tutori', 'blyt/tutori.brlyt', 'visible', 'base2', (0,)),
    ('lyt_tutori', 'blyt/tutori.brlyt', 'visible', 'base3', (0,)),
    # climb up (N_stick_agaru): the W picture in both frames, the first one 1.5 px lower (pressed); the layout's
    # texture list (txl1) has no bu_stics_3_1, so the freed stick-base picture bu_stic_b carries the W
    ('lyt_tutori', 'blyt/tutori.brlyt', 'scale', 'stick3_1', (1.0, 1.0)),
    ('lyt_tutori', 'blyt/tutori.brlyt', 'scale', 'stick3_2', (1.0, 1.0)),
    ('lyt_tutori', 'blyt/tutori.brlyt', 'trans', 'stick3_1', (0.0, -1.5)),
    ('lyt_tutori', 'blyt/tutori.brlyt', 'mattex', 'stick3_1', ('bu_stic_b.tpl',)),
    ('lyt_tutori', 'blyt/tutori.brlyt', 'mattex', 'stick3_2', ('bu_stic_b.tpl',)),
    # crawl (N_stick_hau): S held, jiggling left and right
    ('lyt_tutori', 'blyt/tutori.brlyt', 'scale', 'stick2_1', (1.0, 1.0)),
    ('lyt_tutori', 'blyt/tutori.brlyt', 'rot', 'stick2_3', (0.0,)),
    ('lyt_tutori', 'blyt/tutori.brlyt', 'rot', 'stick2_4', (0.0,)),
]


def main():
    args = sys.argv[1:]
    extract = os.path.join(ROOT, '..', '..', 'data', 'extract', 'DATA', 'files')
    preview = None
    if '--extract' in args: extract = args[args.index('--extract') + 1]
    if '--preview' in args: preview = args[args.index('--preview') + 1]
    disc = disc_formats(extract)

    pictures = []   # (pack, name, w, h, fmt, size, rle)

    def add(pack, name, im):
        w, h, fmt, size = disc[(pack, name)]
        assert im.size == (w, h), (pack, name, im.size, (w, h))
        data = encode(im, fmt)
        assert len(data) == size, (pack, name, len(data), size)
        pictures.append((pack, name, w, h, fmt, size, rle(data)))
        if preview: im.save(os.path.join(preview, f'{pack}__{name}.png'))

    lines = title.build()
    for pack, suffix, lang in TITLES:
        add(pack, f'press_{suffix}', lines[lang][0])
        add(pack, f'press_k_{suffix}', lines[lang][1])

    o = []
    o.append('// Generated by tools/pc_prompts/gen.py; do not edit. Button prompts for Lost in Shadow.')
    o.append('// kButtonPictures: pictures that show a button, and what is bound to it. kPictures: the title line with the Enter key,')
    o.append('// drawn by title.py, encoded in the format of the game picture it replaces and run-length packed as (count, word)')
    o.append('// triples: count 1..255, then the big-endian 16-bit word.')
    o.append('')
    o.append('constexpr ButtonPicture kButtonPictures[] = {')
    for pack, name, what, down in BUTTONS:
        w, h, fmt, size = disc[(pack, name)]
        o.append(f'    {{"data/{pack}.bin", "timg/{name}.tpl", "{what}", {w}, {h}, {fmt}, {size}, {float(down)}f}},')
    o.append('};')
    o.append('')
    first = {}   # the same texels are stored once
    for i, p in enumerate(pictures):
        if first.setdefault(p[6], i) == i: o.append(f'constexpr uint8_t kPicRle{i}[] = {{\n{c_bytes(p[6])}\n}};')
    o.append('constexpr PcPicture kPictures[] = {')
    for i, (pack, name, w, h, fmt, size, r) in enumerate(pictures):
        o.append(f'    {{"data/{pack}.bin", "timg/{name}.tpl", {w}, {h}, {fmt}, {size}, kPicRle{first[r]}, sizeof(kPicRle{first[r]})}},')
    o.append('};')
    o.append('')
    o.append('constexpr PcLayoutEdit kLayoutEdits[] = {')
    for pack, brlyt, op, name, vals in LAYOUT_EDITS:
        if op == 'mattex':
            o.append(f'    {{"data/{pack}.bin", "{brlyt}", PcLayoutOp::MatTex, "{name}", {{0, 0}}, "{vals[0]}"}},')
        else:
            v = list(vals) + [0.0] * (2 - len(vals))
            opn = {'visible': 'Visible', 'scale': 'Scale', 'trans': 'Trans', 'rot': 'Rot'}[op]
            o.append(f'    {{"data/{pack}.bin", "{brlyt}", PcLayoutOp::{opn}, "{name}", {{{v[0]:.1f}f, {v[1]:.1f}f}}, nullptr}},')
    o.append('};')
    o.append('')
    o.append('constexpr PcTextRule kTextRules[] = {')
    langs = {None: 'Any', 'title': 'Title', 'en': 'En', 'fr': 'Fr', 'it': 'It', 'ge': 'Ge', 'sp': 'Sp', 'jp': 'Jp'}
    rules, seen = [], set()
    for bank, old, new, text, lang in generic.table():
        assert not (lang and generic.WII.search(text) and lang != 'title'), text
        if old in seen: continue   # the same sentence in two banks
        seen.add(old)
        rules.append((old, new, text, lang))
    for old, new, text, lang in rules:
        o.append(f'    {{PcLanguage::{langs[lang]}, {c_u16(old)}, {c_u16(new)}, {c_u16(text)}}},')
    o.append('};')
    open(OUT, 'w', encoding='ascii', newline='\n').write('\n'.join(o) + '\n')
    total = sum(len(r) for r in first)
    print(f'{OUT}: {len(pictures)} pictures ({total} packed bytes), {len(LAYOUT_EDITS)} layout edits, '
          f'{len(rules)} text rules')


if __name__ == '__main__':
    main()
