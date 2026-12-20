// Builds the product icon of A Shadow's Recompilation from the user's own disc dump.
//   node tools/make-icon.mjs [--dvd <DATA root>] [--out <dir>] [--frame 0-4]
// Source: files/data/saveicon.bin, the pack the game builds its Wii save banner from (game vault entities/disc-layout,
// "Save data"). Pack: u32 count, u32 offsets[count]; each entry {u32 rawSize, u32 codec (7 = zlib), u32 rawSize,
// u32 compressedSize, zlib stream}. Entry 0 and 6-11 are 192x64 banners, entries 1-5 the five 48x48 icon frames that
// banner.bin carries, all behind a 0x80-byte texture header (marker 0x1002 at +0x58, width/height u16 at +0x5C/+0x5E,
// size u32 at +0x60, data offset u32 at +0x64) with RGB5A3 texels. --frame picks the icon frame (entry frame + 1).
// Output (default build/icon/): lis_recomp.ico (16-256 px, PNG entries), lis_recomp.png (256 px),
// lis_recomp_48.png (the frame as stored) and lis_recomp.rc for the resource compiler.
// The icon is game art, so it is generated into build/ like the translated code and never committed.
import fs from 'node:fs';
import path from 'node:path';
import zlib from 'node:zlib';
import { fileURLToPath } from 'node:url';

const here = path.dirname(fileURLToPath(import.meta.url));
const root = path.resolve(here, '..');
const args = process.argv.slice(2);
const opt = (name, def) => { const i = args.indexOf(name); return i >= 0 ? args[i + 1] : def; };
const dvd = path.resolve(opt('--dvd', path.join(root, 'data/extract/DATA')));
const out = path.resolve(opt('--out', path.join(root, 'build/icon')));
const frame = Number(opt('--frame', '0'));
const packRel = 'data/saveicon.bin';
const iconFrames = 5;

// ---- saveicon.bin pack entry -> {w, h, rgba}
function readSaveIcon(buf, entry) {
    const count = buf.readUInt32BE(0);
    if (count !== 12) throw new Error(`saveicon.bin has ${count} entries, expected 12`);
    const off = buf.readUInt32BE(4 + entry * 4);
    const raw = buf.readUInt32BE(off), codec = buf.readUInt32BE(off + 4);
    if (codec !== 7) throw new Error(`saveicon.bin entry ${entry} has codec ${codec}, expected 7 (zlib)`);
    const tex = zlib.inflateSync(buf.subarray(off + 16));
    if (tex.length !== raw) throw new Error(`saveicon.bin entry ${entry} inflates to ${tex.length} bytes, expected ${raw}`);
    if (tex.readUInt16BE(0x58) !== 0x1002) throw new Error(`saveicon.bin entry ${entry} has no 0x1002 image record`);
    const w = tex.readUInt16BE(0x5c), h = tex.readUInt16BE(0x5e), size = tex.readUInt32BE(0x60), data = tex.readUInt32BE(0x64);
    if (size !== w * h * 2 || data + size > tex.length) throw new Error(`saveicon.bin entry ${entry}: ${w}x${h} image does not fit`);
    return { w, h, rgba: decodeRgb5a3(tex, data, w, h) };
}

// RGB5A3: 4x4 texel tiles, 16-bit BE texels. Top bit set: RGB555 opaque; clear: A3 RGB444.
function decodeRgb5a3(buf, off, w, h) {
    const px = new Uint8Array(w * h * 4);
    const e = (v, bits) => (v << (8 - bits)) | (v >> (2 * bits - 8));
    for (let ty = 0; ty < h; ty += 4)
        for (let tx = 0; tx < w; tx += 4)
            for (let y = 0; y < 4; y++)
                for (let x = 0; x < 4; x++, off += 2) {
                    const X = tx + x, Y = ty + y;
                    if (X >= w || Y >= h) continue;
                    const v = buf.readUInt16BE(off), o = (Y * w + X) * 4;
                    if (v & 0x8000) {
                        px[o] = e((v >> 10) & 31, 5); px[o + 1] = e((v >> 5) & 31, 5); px[o + 2] = e(v & 31, 5); px[o + 3] = 255;
                    } else {
                        const n4 = n => (n << 4) | n;
                        px[o + 3] = Math.round(((v >> 12) & 7) * 255 / 7);
                        px[o] = n4((v >> 8) & 15); px[o + 1] = n4((v >> 4) & 15); px[o + 2] = n4(v & 15);
                    }
                }
    return px;
}

// Resample with a premultiplied-alpha bilinear (upscale) or box filter (downscale).
function resize(src, sw, sh, dw, dh) {
    const pre = new Float32Array(sw * sh * 4);
    for (let i = 0; i < sw * sh; i++) {
        const a = src[i * 4 + 3] / 255;
        pre[i * 4] = src[i * 4] * a; pre[i * 4 + 1] = src[i * 4 + 1] * a; pre[i * 4 + 2] = src[i * 4 + 2] * a; pre[i * 4 + 3] = a;
    }
    const dst = new Uint8Array(dw * dh * 4);
    const sx = sw / dw, sy = sh / dh;
    for (let y = 0; y < dh; y++)
        for (let x = 0; x < dw; x++) {
            const acc = [0, 0, 0, 0];
            if (dw >= sw) {   // bilinear
                const fx = Math.min(sw - 1, Math.max(0, (x + 0.5) * sx - 0.5)), fy = Math.min(sh - 1, Math.max(0, (y + 0.5) * sy - 0.5));
                const x0 = Math.floor(fx), y0 = Math.floor(fy), x1 = Math.min(sw - 1, x0 + 1), y1 = Math.min(sh - 1, y0 + 1);
                const ax = fx - x0, ay = fy - y0;
                for (const [xx, yy, wt] of [[x0, y0, (1 - ax) * (1 - ay)], [x1, y0, ax * (1 - ay)], [x0, y1, (1 - ax) * ay], [x1, y1, ax * ay]])
                    for (let c = 0; c < 4; c++) acc[c] += pre[(yy * sw + xx) * 4 + c] * wt;
            } else {          // box
                let n = 0;
                for (let yy = Math.floor(y * sy); yy < Math.ceil((y + 1) * sy); yy++)
                    for (let xx = Math.floor(x * sx); xx < Math.ceil((x + 1) * sx); xx++, n++)
                        for (let c = 0; c < 4; c++) acc[c] += pre[(yy * sw + xx) * 4 + c];
                for (let c = 0; c < 4; c++) acc[c] /= n;
            }
            const o = (y * dw + x) * 4, a = acc[3];
            dst[o + 3] = Math.round(a * 255);
            for (let c = 0; c < 3; c++) dst[o + c] = a > 0 ? Math.min(255, Math.round(acc[c] / a)) : 0;
        }
    return dst;
}

// ---- PNG / ICO writers
const crcTable = Array.from({ length: 256 }, (_, n) => { let c = n; for (let k = 0; k < 8; k++) c = c & 1 ? 0xedb88320 ^ (c >>> 1) : c >>> 1; return c >>> 0; });
const crc32 = b => { let c = 0xffffffff; for (const x of b) c = crcTable[(c ^ x) & 255] ^ (c >>> 8); return (c ^ 0xffffffff) >>> 0; };
function png(rgba, w, h) {
    const chunk = (type, data) => {
        const len = Buffer.alloc(4); len.writeUInt32BE(data.length);
        const td = Buffer.concat([Buffer.from(type, 'ascii'), data]);
        const crc = Buffer.alloc(4); crc.writeUInt32BE(crc32(td));
        return Buffer.concat([len, td, crc]);
    };
    const ihdr = Buffer.alloc(13); ihdr.writeUInt32BE(w, 0); ihdr.writeUInt32BE(h, 4); ihdr[8] = 8; ihdr[9] = 6;
    const raw = Buffer.alloc((w * 4 + 1) * h);
    for (let y = 0; y < h; y++) { raw[y * (w * 4 + 1)] = 0; Buffer.from(rgba.buffer, rgba.byteOffset + y * w * 4, w * 4).copy(raw, y * (w * 4 + 1) + 1); }
    return Buffer.concat([Buffer.from([137, 80, 78, 71, 13, 10, 26, 10]), chunk('IHDR', ihdr), chunk('IDAT', zlib.deflateSync(raw, { level: 9 })), chunk('IEND', Buffer.alloc(0))]);
}
function ico(images) {   // images: [{size, png}]
    const head = Buffer.alloc(6 + 16 * images.length);
    head.writeUInt16LE(0, 0); head.writeUInt16LE(1, 2); head.writeUInt16LE(images.length, 4);
    let off = head.length;
    images.forEach((im, i) => {
        const e = 6 + i * 16;
        head[e] = im.size >= 256 ? 0 : im.size; head[e + 1] = im.size >= 256 ? 0 : im.size;
        head.writeUInt16LE(1, e + 4); head.writeUInt16LE(32, e + 6);
        head.writeUInt32LE(im.png.length, e + 8); head.writeUInt32LE(off, e + 12);
        off += im.png.length;
    });
    return Buffer.concat([head, ...images.map(im => im.png)]);
}

if (!Number.isInteger(frame) || frame < 0 || frame >= iconFrames) {
    console.error(`[make-icon] --frame must be 0-${iconFrames - 1}`);
    process.exit(2);
}
const packPath = path.join(dvd, 'files', packRel);
if (!fs.existsSync(packPath)) {
    console.error(`[make-icon] ${packPath} not found; pass --dvd <extracted DATA root>`);
    process.exit(2);
}
const icon = readSaveIcon(fs.readFileSync(packPath), frame + 1);
if (icon.w !== 48 || icon.h !== 48) throw new Error(`icon frame ${frame} is ${icon.w}x${icon.h}, expected 48x48`);
fs.mkdirSync(out, { recursive: true });
const sizes = [16, 24, 32, 48, 64, 128, 256];
const entries = sizes.map(s => ({ size: s, png: png(s === icon.w ? icon.rgba : resize(icon.rgba, icon.w, icon.h, s, s), s, s) }));
fs.writeFileSync(path.join(out, 'lis_recomp.ico'), ico(entries));
fs.writeFileSync(path.join(out, 'lis_recomp.png'), entries.at(-1).png);
fs.writeFileSync(path.join(out, 'lis_recomp_48.png'), png(icon.rgba, icon.w, icon.h));
fs.writeFileSync(path.join(out, 'lis_recomp.rc'), '1 ICON "lis_recomp.ico"\n');
console.log(`[make-icon] ${packRel} icon frame ${frame} (${icon.w}x${icon.h} RGB5A3) -> ${path.join(out, 'lis_recomp.ico')} (${sizes.join('/')} px)`);
