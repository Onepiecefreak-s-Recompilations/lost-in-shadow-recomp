// Links every REL module of the game at a pinned base inside the recompilation's REL region, ahead of time.
//
// The game loads one module at a time into a heap buffer whose address depends on heap state, but translated code
// holds absolute addresses. So each module gets a fixed base in a guest region the game never sees (it lies above
// the 24 MiB of MEM1 the game is told about), the translator translates the module there, and the runtime's OSLink
// HLE copies a module the game loaded to its pinned base before the game's own OSLink relocates it (hle/lis/rel.cpp).
//
// Inputs: the dll directory of the extracted disc and main.dol (module 0, for import relocations).
// Outputs (out dir, default generated/rel):
//   rel_image.bin    the linked region, from the region base to the end of the last bss
//   rel_layout.json  { regionBase, regionSize, image, sections[], modules[] } read by build-function-map.mjs and
//                    the translator (inputs.rel_layout in recomp.yml)
//   rel_modules.inc  C++ initializer rows for the runtime's module table (hle/lis/rel.cpp)
//
// REL v3 format and relocation semantics follow the RVL SDK's OSLink / __OSRelocate (OSModuleHeader 0x4C bytes,
// OSSectionInfo { offset|exec, size }, OSImportInfo { id, offset }, OSRel { u16 offset, u8 type, u8 section,
// u32 addend }).
//
// usage: node rel-link.mjs <dll dir> <main.dol> <regionBase hex> <regionSize hex> [out dir]
import fs from 'node:fs';
import path from 'node:path';

const [dllDir, dolPath, baseArg, sizeArg, outArg] = process.argv.slice(2);
if (!dllDir || !dolPath || !baseArg || !sizeArg) {
  console.error('usage: node rel-link.mjs <dll dir> <main.dol> <regionBase hex> <regionSize hex> [out dir]');
  process.exit(2);
}
const regionBase = parseInt(baseArg, 16) >>> 0, regionSize = parseInt(sizeArg, 16) >>> 0;
const outDir = outArg ?? 'generated/rel';
const hex = v => (v >>> 0).toString(16).toUpperCase().padStart(8, '0');
const align = (v, a) => (a > 1 ? Math.ceil(v / a) * a : v) >>> 0;

const HEADER_SIZE = 0x4C; // REL v3 OSModuleHeader
const R = { NONE: 0, ADDR32: 1, ADDR24: 2, ADDR16: 3, ADDR16_LO: 4, ADDR16_HI: 5, ADDR16_HA: 6, ADDR14: 7,
  ADDR14_BRTAKEN: 8, ADDR14_BRNTAKEN: 9, REL24: 10, REL14: 11, REL14_BRTAKEN: 12, REL14_BRNTAKEN: 13,
  DOLPHIN_NOP: 201, DOLPHIN_SECTION: 202, DOLPHIN_END: 203 };

function parseRel(file) {
  const b = fs.readFileSync(file);
  const u32 = o => b.readUInt32BE(o);
  const h = {
    id: u32(0x00), numSections: u32(0x0C), sectionInfoOffset: u32(0x10), version: u32(0x1C), bssSize: u32(0x20),
    relOffset: u32(0x24), impOffset: u32(0x28), impSize: u32(0x2C), prologSection: b[0x30], epilogSection: b[0x31],
    unresolvedSection: b[0x32], bssSection: b[0x33], prolog: u32(0x34), epilog: u32(0x38), unresolved: u32(0x3C),
    align: u32(0x40), bssAlign: u32(0x44), fixSize: u32(0x48),
  };
  if (h.version !== 3) throw new Error(`${file}: REL version ${h.version}, expected 3`);
  const sections = [];
  for (let i = 0; i < h.numSections; i++) {
    const raw = u32(h.sectionInfoOffset + 8 * i), size = u32(h.sectionInfoOffset + 8 * i + 4);
    sections.push({ index: i, offset: raw & ~1 >>> 0, exec: (raw & 1) === 1, size });
  }
  const imports = [];
  for (let o = h.impOffset; o < h.impOffset + h.impSize; o += 8) imports.push({ id: u32(o), offset: u32(o + 4) });
  return { file, name: path.basename(file, '.rel'), bytes: b, header: h, sections, imports };
}

const files = fs.readdirSync(dllDir).filter(f => f.toLowerCase().endsWith('.rel')).sort((a, b) => a.localeCompare(b));
const modules = files.map(f => parseRel(path.join(dllDir, f)));

// Layout: modules back to back from the region base, each image aligned to its `align`, its bss after it aligned to
// its `bssAlign` (32 bytes for every module of this game but GameMainDll's bss, which has none).
let cursor = regionBase;
for (const m of modules) {
  const h = m.header;
  m.base = align(cursor, Math.max(32, h.align));
  m.imageSize = m.bytes.length;
  m.bssBase = align(m.base + m.imageSize, Math.max(32, h.bssAlign));
  cursor = m.bssBase + h.bssSize;
  m.sectionBase = m.sections.map(s => (s.offset ? m.base + s.offset : (s.size && s.index === h.bssSection) ? m.bssBase : 0) >>> 0);
  // The bss section is the one with offset 0 and a size; header.bssSection is 0 in the file (OSLink fills it in).
  if (!m.sections.some((s, i) => m.sectionBase[i] === m.bssBase && s.size)) {
    const bssIdx = m.sections.findIndex(s => s.offset === 0 && s.size > 0);
    if (bssIdx >= 0) m.sectionBase[bssIdx] = m.bssBase;
    m.bssSectionIndex = bssIdx;
  }
}
const used = cursor - regionBase;
if (used > regionSize) throw new Error(`REL region too small: need 0x${used.toString(16)}, have 0x${regionSize.toString(16)}`);

// Linked image of the whole region.
const image = Buffer.alloc(used);
for (const m of modules) m.bytes.copy(image, m.base - regionBase);
const at = a => a - regionBase;

function relocate(m) {
  for (const imp of m.imports) {
    let p = 0; // address being patched
    const target = imp.id === 0 ? null : imp.id === m.header.id ? m : null;
    if (imp.id !== 0 && !target) throw new Error(`${m.name}: imports module ${imp.id}, only 0 and itself are supported`);
    for (let o = imp.offset; ; o += 8) {
      const off = m.bytes.readUInt16BE(o), type = m.bytes[o + 2], sec = m.bytes[o + 3], addend = m.bytes.readUInt32BE(o + 4);
      p = (p + off) >>> 0;
      if (type === R.DOLPHIN_END) break;
      if (type === R.DOLPHIN_SECTION) { p = m.sectionBase[sec]; continue; }
      if (type === R.DOLPHIN_NOP || type === R.NONE) continue;
      const S = (target ? target.sectionBase[sec] : 0) >>> 0;
      const v = (S + addend) >>> 0;
      const i = at(p);
      switch (type) {
        case R.ADDR32: image.writeUInt32BE(v, i); break;
        case R.ADDR24: image.writeUInt32BE(((image.readUInt32BE(i) & ~0x03FFFFFC) | (v & 0x03FFFFFC)) >>> 0, i); break;
        case R.ADDR16: case R.ADDR16_LO: image.writeUInt16BE(v & 0xFFFF, i); break;
        case R.ADDR16_HI: image.writeUInt16BE(v >>> 16, i); break;
        case R.ADDR16_HA: image.writeUInt16BE(((v >>> 16) + ((v & 0x8000) ? 1 : 0)) & 0xFFFF, i); break;
        case R.ADDR14: case R.ADDR14_BRTAKEN: case R.ADDR14_BRNTAKEN:
          image.writeUInt32BE(((image.readUInt32BE(i) & ~0xFFFC) | (v & 0xFFFC)) >>> 0, i); break;
        case R.REL24: image.writeUInt32BE(((image.readUInt32BE(i) & ~0x03FFFFFC) | ((v - p) & 0x03FFFFFC)) >>> 0, i); break;
        case R.REL14: case R.REL14_BRTAKEN: case R.REL14_BRNTAKEN:
          image.writeUInt32BE(((image.readUInt32BE(i) & ~0xFFFC) | ((v - p) & 0xFFFC)) >>> 0, i); break;
        default: throw new Error(`${m.name}: relocation type ${type} at 0x${hex(p)} not supported`);
      }
    }
  }
}
modules.forEach(relocate);

// main.dol must not be needed beyond its addresses (module 0 relocations carry absolute addends); check it exists so
// a wrong path fails here rather than later.
if (!fs.existsSync(dolPath)) throw new Error(`missing ${dolPath}`);

// FNV-1a over the module's linked text sections, in section order: the runtime recomputes it after the game's own
// OSLink relocated the pinned copy, so a difference between this linker and the SDK's __OSRelocate shows at once.
const fnv1a = (h, buf) => { for (const x of buf) { h ^= x; h = Math.imul(h, 0x01000193) >>> 0; } return h; };
const sections = [];
const layoutModules = [];
for (const m of modules) {
  const h = m.header;
  const entry = (secIdx, off) => (secIdx ? (m.sectionBase[secIdx] + off) >>> 0 : 0);
  m.sections.forEach((s, i) => {
    if (!s.size) return;
    const isBss = m.sectionBase[i] === m.bssBase && s.offset === 0;
    sections.push({ name: `${m.name}.${i}`, kind: isBss ? 'bss' : s.exec ? 'text' : 'data', address: hex(m.sectionBase[i]),
      size: s.size, imageOffset: isBss ? null : at(m.sectionBase[i]) });
  });
  let textHash = 0x811C9DC5;
  m.sections.forEach((s, i) => { if (s.exec && s.size && s.offset) textHash = fnv1a(textHash, image.subarray(at(m.sectionBase[i]), at(m.sectionBase[i]) + s.size)); });
  const textRanges = m.sections.map((s, i) => (s.exec && s.size && s.offset) ? [m.sectionBase[i], s.size] : null).filter(Boolean);
  layoutModules.push({
    name: m.name, file: path.basename(m.file), base: hex(m.base), imageSize: m.imageSize, bssBase: hex(m.bssBase),
    bssSize: h.bssSize, fixSize: h.fixSize, prolog: hex(entry(h.prologSection, h.prolog)),
    epilog: hex(entry(h.epilogSection, h.epilog)), unresolved: hex(entry(h.unresolvedSection, h.unresolved)),
    header: m.bytes.subarray(0, HEADER_SIZE).toString('hex'), textHash: hex(textHash),
    textRanges: textRanges.map(([a, n]) => [hex(a), n]),
  });
}

fs.mkdirSync(outDir, { recursive: true });
fs.writeFileSync(path.join(outDir, 'rel_image.bin'), image);
const layout = { regionBase: hex(regionBase), regionSize: hex(regionSize), used: hex(used), image: 'rel_image.bin', sections, modules: layoutModules };
fs.writeFileSync(path.join(outDir, 'rel_layout.json'), JSON.stringify(layout, null, 2) + '\n');
const inc = [
  '// Generated by tools/rel-link.mjs; do not edit. One row per REL module of the game, pinned in the REL region.',
  '// { name, base, imageSize, bssBase, bssSize, prolog, epilog, textHash, textStart, textSize, header[0x4C] }',
  ...layoutModules.map(m => `{ "${m.name}", 0x${m.base}u, 0x${m.imageSize.toString(16).toUpperCase()}u, 0x${m.bssBase}u, 0x${m.bssSize.toString(16).toUpperCase()}u, 0x${m.prolog}u, 0x${m.epilog}u, 0x${m.textHash}u, 0x${m.textRanges[0]?.[0] ?? '00000000'}u, 0x${(m.textRanges[0]?.[1] ?? 0).toString(16).toUpperCase()}u, { ${[...Buffer.from(m.header, 'hex')].map(x => '0x' + x.toString(16).padStart(2, '0')).join(', ')} } },`),
];
fs.writeFileSync(path.join(outDir, 'rel_modules.inc'), inc.join('\n') + '\n');
fs.writeFileSync(path.join(outDir, 'rel_region.inc'), [
  '// Generated by tools/rel-link.mjs; do not edit. Must match runtime/include/guest_abi/rel_region.h.',
  `inline constexpr uint32_t kRelLayoutRegionBase = 0x${hex(regionBase)}u;`,
  `inline constexpr uint32_t kRelLayoutRegionSize = 0x${hex(regionSize)}u;`,
  `inline constexpr uint32_t kRelLayoutModuleCount = ${modules.length}u;`,
].join('\n') + '\n');
console.log(JSON.stringify({ modules: modules.length, regionBase: hex(regionBase), used: hex(used), sections: sections.length }));
