# Reads Lost in Shadow data packs from the extracted disc (data/extract/DATA/files/data/*.bin) for gen.py's checks.
# Pack format (vault entities/main-dol-layout, "Data packs (HuData)"): u32 count, u32 offsets[count]; each entry
# {u32 rawSize, u32 codec, ...}: codec 7 = {rawSize, compressedSize} + zlib, codec 1 = LZSS (1 KB ring from 0x3BE),
# codec 0 = raw. Layout packs hold one U8 archive (blyt/, anim/, timg/*.tpl).
import struct, zlib


def lzss(src, raw):
    ring = bytearray(1024); r = 0x3BE; out = bytearray(); i = 0; flags = 0; bits = 0
    while len(out) < raw and i < len(src):
        if bits == 0:
            flags = src[i]; i += 1; bits = 8
        if flags & 1:
            b = src[i]; i += 1; out.append(b); ring[r] = b; r = (r + 1) & 0x3FF
        else:
            lo, hi = src[i], src[i + 1]; i += 2
            off = lo | ((hi & 0xC0) << 2); n = (hi & 0x3F) + 3
            for k in range(n):
                b = ring[(off + k) & 0x3FF]; out.append(b); ring[r] = b; r = (r + 1) & 0x3FF
        flags >>= 1; bits -= 1
    return bytes(out[:raw])


def pack_entries(path):
    d = open(path, 'rb').read()
    n = struct.unpack('>I', d[:4])[0]
    for o in struct.unpack('>%dI' % n, d[4:4 + 4 * n]):
        raw, codec = struct.unpack('>II', d[o:o + 8])
        if codec == 7:
            csz = struct.unpack('>I', d[o + 12:o + 16])[0]
            yield zlib.decompress(d[o + 16:o + 16 + csz])
        elif codec == 1:
            yield lzss(d[o + 8:], raw)
        elif codec == 0:
            yield d[o + 8:o + 8 + raw]


def u8_files(d):
    if d[:4] != b'\x55\xaa\x38\x2d':
        return []
    root = struct.unpack('>I', d[4:8])[0]
    total = struct.unpack('>I', d[root + 8:root + 12])[0]
    strtab = root + total * 12
    out, ends, cur = [], [], ''
    for i in range(1, total):
        while ends and i >= ends[-1][0]:
            ends.pop(); cur = ends[-1][1] if ends else ''
        o = root + i * 12
        kind = d[o]; no = int.from_bytes(d[o + 1:o + 4], 'big'); a, b = struct.unpack('>II', d[o + 4:o + 12])
        e = d.index(b'\0', strtab + no); name = d[strtab + no:e].decode('latin1')
        path = (cur + '/' + name) if cur else name
        if kind == 1:
            ends.append((b, path)); cur = path
        else:
            out.append((path.lstrip('./'), d[a:a + b]))
    return out


def pack_arc_files(path):
    for entry in pack_entries(path):
        for f in u8_files(entry):
            yield f


BITS = {0: 4, 1: 8, 2: 8, 3: 16, 4: 16, 5: 16, 6: 32, 8: 4, 9: 8, 14: 4}
BLOCK = {0: (8, 8), 1: (8, 4), 2: (8, 4), 3: (4, 4), 4: (4, 4), 5: (4, 4), 6: (4, 4), 8: (8, 8), 9: (8, 4), 14: (8, 8)}


def tpl_header(d):
    """(width, height, format, texel bytes) of a TPL's first image."""
    tbl = struct.unpack('>I', d[8:12])[0]
    ih = struct.unpack('>I', d[tbl:tbl + 4])[0]
    h, w, fmt = struct.unpack('>HHI', d[ih:ih + 8])
    bw, bh = BLOCK[fmt]
    size = ((w + bw - 1) // bw * bw) * ((h + bh - 1) // bh * bh) * BITS[fmt] // 8
    return w, h, fmt, size
