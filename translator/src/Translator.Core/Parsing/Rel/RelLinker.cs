using System;
using System.Buffers.Binary;
using System.Collections.Generic;
using System.Globalization;
using System.IO;
using System.Linq;
using System.Text;
using System.Text.Json;

namespace Translator.Core.Parsing.Rel;

// Links every REL module of a game at a pinned base inside the recompilation's REL region, ahead of time.
//
// The game loads one module at a time into a heap buffer whose address depends on heap state, but translated code
// holds absolute addresses. So each module gets a fixed base in a guest region the game never sees, the translator
// translates the module there (RelLayout), and the runtime's OSLink HLE copies a module the game loaded to its pinned
// base before the game's own OSLink relocates it.
//
// Outputs (Translator.Cli rel-link writes them):
//   rel_image.bin    the linked region, from the region base to the end of the last bss
//   rel_layout.json  { regionBase, regionSize, used, image, sections[], modules[] } read by RelLayout and the
//                    function-map builder
//   rel_modules.inc  C++ initializer rows for the runtime's module table
//   rel_region.inc   the region and module count the runtime checks against its own REL region
//
// REL v3 format and relocation semantics follow the RVL SDK's OSLink / __OSRelocate (OSModuleHeader 0x4C bytes,
// OSSectionInfo { offset|exec, size }, OSImportInfo { id, offset }, OSRel { u16 offset, u8 type, u8 section,
// u32 addend }). Only imports of module 0 (the DOL, absolute addends) and of the module itself are supported.
public static class RelLinker
{
    public const int HeaderSize = 0x4C;
    public const string ImageFileName = "rel_image.bin";
    public const string LayoutFileName = "rel_layout.json";
    public const string ModulesIncludeFileName = "rel_modules.inc";
    public const string RegionIncludeFileName = "rel_region.inc";

    private const byte RNone = 0, RAddr32 = 1, RAddr24 = 2, RAddr16 = 3, RAddr16Lo = 4, RAddr16Hi = 5, RAddr16Ha = 6,
        RAddr14 = 7, RAddr14BrTaken = 8, RAddr14BrNTaken = 9, RRel24 = 10, RRel14 = 11, RRel14BrTaken = 12,
        RRel14BrNTaken = 13, RDolphinNop = 201, RDolphinSection = 202, RDolphinEnd = 203;

    public sealed record Input(string FileName, byte[] Bytes);

    public sealed record Result(
        byte[] Image, string LayoutJson, string ModulesInclude, string RegionInclude, int ModuleCount,
        int SectionCount, uint Used);

    private sealed record Section(int Index, uint Offset, bool Exec, uint Size);

    private sealed class Module
    {
        public required string FileName;
        public required string Name;
        public required byte[] Bytes;
        public uint Id, BssSize, Align, BssAlign, FixSize, Prolog, Epilog, Unresolved;
        public byte PrologSection, EpilogSection, UnresolvedSection, BssSection;
        public required Section[] Sections;
        public required (uint Id, uint Offset)[] Imports;
        public uint Base, BssBase;
        public uint[] SectionBase = [];
    }

    /// <summary>The .rel files of a directory in link order: case-insensitive, then ordinal.</summary>
    /// <remarks>
    /// Module bases follow this order, so it must never depend on the machine's culture. For names of ASCII letters
    /// and digits (every module of Lost in Shadow) it equals the ICU order of the former Node linker (tools/rel-link.mjs), whose output this matches byte for byte.
    /// </remarks>
    public static IReadOnlyList<string> ModuleFiles(string dllDirectory) =>
        Directory.EnumerateFiles(dllDirectory)
            .Where(static f => f.EndsWith(".rel", StringComparison.OrdinalIgnoreCase))
            .OrderBy(static f => Path.GetFileName(f), StringComparer.OrdinalIgnoreCase)
            .ThenBy(static f => Path.GetFileName(f), StringComparer.Ordinal)
            .ToList();

    public static Result LinkDirectory(string dllDirectory, uint regionBase, uint regionSize) =>
        Link(ModuleFiles(dllDirectory).Select(static f => new Input(Path.GetFileName(f), File.ReadAllBytes(f))).ToList(),
            regionBase, regionSize);

    public static Result Link(IReadOnlyList<Input> inputs, uint regionBase, uint regionSize)
    {
        if (inputs.Count == 0) throw new InvalidDataException("No .rel modules to link.");
        var modules = inputs.Select(Parse).ToList();

        // Layout: modules back to back from the region base, each image aligned to its `align` (at least 32), its bss
        // after it aligned to its `bssAlign` (at least 32).
        ulong cursor = regionBase;
        foreach (var m in modules)
        {
            m.Base = AlignUp(cursor, Math.Max(32u, m.Align));
            m.BssBase = AlignUp((ulong)m.Base + (uint)m.Bytes.Length, Math.Max(32u, m.BssAlign));
            cursor = (ulong)m.BssBase + m.BssSize;
            m.SectionBase = m.Sections
                .Select(s => s.Offset != 0 ? m.Base + s.Offset
                    : s.Size != 0 && s.Index == m.BssSection ? m.BssBase : 0u)
                .ToArray();
            // The bss section is the one with offset 0 and a size; header.bssSection is 0 in the file (OSLink fills it).
            if (!m.Sections.Where((s, i) => m.SectionBase[i] == m.BssBase && s.Size != 0).Any())
            {
                var bss = Array.FindIndex(m.Sections, static s => s.Offset == 0 && s.Size > 0);
                if (bss >= 0) m.SectionBase[bss] = m.BssBase;
            }
        }
        var used = cursor - regionBase;
        if (used > regionSize)
            throw new InvalidDataException($"REL region too small: need 0x{used:x}, have 0x{regionSize:x}");

        var image = new byte[used];
        foreach (var m in modules) m.Bytes.CopyTo(image, (int)(m.Base - regionBase));
        foreach (var m in modules) Relocate(m, image, regionBase);

        // FNV-1a over the module's linked text sections, in section order: the runtime recomputes it after the game's
        // own OSLink relocated the pinned copy, so a difference between this linker and __OSRelocate shows at once.
        var sectionCount = 0;
        var layout = new MemoryStream();
        var rows = new List<string>();
        using (var json = new Utf8JsonWriter(layout, new JsonWriterOptions { Indented = true, NewLine = "\n" }))
        {
            json.WriteStartObject();
            json.WriteString("regionBase", Hex(regionBase));
            json.WriteString("regionSize", Hex(regionSize));
            json.WriteString("used", Hex((uint)used));
            json.WriteString("image", ImageFileName);
            json.WriteStartArray("sections");
            foreach (var m in modules)
            {
                for (var i = 0; i < m.Sections.Length; i++)
                {
                    var s = m.Sections[i];
                    if (s.Size == 0) continue;
                    var isBss = m.SectionBase[i] == m.BssBase && s.Offset == 0;
                    if (!isBss && m.SectionBase[i] == 0)
                        throw new InvalidDataException($"{m.FileName}: section {i} has a size but no offset and is not the bss");
                    json.WriteStartObject();
                    json.WriteString("name", $"{m.Name}.{i}");
                    json.WriteString("kind", isBss ? "bss" : s.Exec ? "text" : "data");
                    json.WriteString("address", Hex(m.SectionBase[i]));
                    json.WriteNumber("size", s.Size);
                    if (isBss) json.WriteNull("imageOffset");
                    else json.WriteNumber("imageOffset", m.SectionBase[i] - regionBase);
                    json.WriteEndObject();
                    sectionCount++;
                }
            }
            json.WriteEndArray();
            json.WriteStartArray("modules");
            foreach (var m in modules)
            {
                var textHash = 0x811C9DC5u;
                var textRanges = new List<(uint Address, uint Size)>();
                for (var i = 0; i < m.Sections.Length; i++)
                {
                    var s = m.Sections[i];
                    if (!s.Exec || s.Size == 0 || s.Offset == 0) continue;
                    textHash = Fnv1a(textHash, image.AsSpan((int)(m.SectionBase[i] - regionBase), (int)s.Size));
                    textRanges.Add((m.SectionBase[i], s.Size));
                }
                var header = m.Bytes.AsSpan(0, HeaderSize);
                var prolog = Entry(m, m.PrologSection, m.Prolog);
                var epilog = Entry(m, m.EpilogSection, m.Epilog);
                json.WriteStartObject();
                json.WriteString("name", m.Name);
                json.WriteString("file", m.FileName);
                json.WriteString("base", Hex(m.Base));
                json.WriteNumber("imageSize", m.Bytes.Length);
                json.WriteString("bssBase", Hex(m.BssBase));
                json.WriteNumber("bssSize", m.BssSize);
                json.WriteNumber("fixSize", m.FixSize);
                json.WriteString("prolog", Hex(prolog));
                json.WriteString("epilog", Hex(epilog));
                json.WriteString("unresolved", Hex(Entry(m, m.UnresolvedSection, m.Unresolved)));
                json.WriteString("header", Convert.ToHexStringLower(header));
                json.WriteString("textHash", Hex(textHash));
                json.WriteStartArray("textRanges");
                foreach (var (address, size) in textRanges)
                {
                    json.WriteStartArray();
                    json.WriteStringValue(Hex(address));
                    json.WriteNumberValue(size);
                    json.WriteEndArray();
                }
                json.WriteEndArray();
                json.WriteEndObject();

                var (textStart, textSize) = textRanges.Count > 0 ? textRanges[0] : (0u, 0u);
                var headerBytes = string.Join(", ", header.ToArray().Select(static b => $"0x{b:x2}"));
                rows.Add($"{{ \"{m.Name}\", 0x{Hex(m.Base)}u, 0x{m.Bytes.Length:X}u, 0x{Hex(m.BssBase)}u, 0x{m.BssSize:X}u, " +
                         $"0x{Hex(prolog)}u, 0x{Hex(epilog)}u, 0x{Hex(textHash)}u, 0x{Hex(textStart)}u, 0x{textSize:X}u, " +
                         $"{{ {headerBytes} }} }},");
            }
            json.WriteEndArray();
            json.WriteEndObject();
        }
        var layoutJson = Encoding.UTF8.GetString(layout.ToArray()) + "\n";

        var modulesInclude = new StringBuilder()
            .Append("// Generated by Translator.Cli rel-link; do not edit. One row per REL module of the game, pinned in the REL region.\n")
            .Append("// { name, base, imageSize, bssBase, bssSize, prolog, epilog, textHash, textStart, textSize, header[0x4C] }\n");
        foreach (var row in rows) modulesInclude.Append(row).Append('\n');
        var regionInclude =
            "// Generated by Translator.Cli rel-link; do not edit. Must match runtime/include/guest_abi/rel_region.h.\n" +
            $"inline constexpr uint32_t kRelLayoutRegionBase = 0x{Hex(regionBase)}u;\n" +
            $"inline constexpr uint32_t kRelLayoutRegionSize = 0x{Hex(regionSize)}u;\n" +
            $"inline constexpr uint32_t kRelLayoutModuleCount = {modules.Count}u;\n";

        return new Result(image, layoutJson, modulesInclude.ToString(), regionInclude, modules.Count, sectionCount, (uint)used);
    }

    private static Module Parse(Input input)
    {
        var b = input.Bytes;
        if (b.Length < HeaderSize) throw new InvalidDataException($"{input.FileName}: shorter than a REL header");
        uint U32(uint o) => BinaryPrimitives.ReadUInt32BigEndian(b.AsSpan(checked((int)o), 4));
        var version = U32(0x1C);
        if (version != 3) throw new InvalidDataException($"{input.FileName}: REL version {version}, expected 3");
        var numSections = U32(0x0C);
        var sectionInfo = U32(0x10);
        var sections = new Section[numSections];
        for (var i = 0u; i < numSections; i++)
        {
            var raw = U32(sectionInfo + 8 * i);
            sections[i] = new Section((int)i, raw & ~1u, (raw & 1) == 1, U32(sectionInfo + 8 * i + 4));
        }
        var impOffset = U32(0x28);
        var impSize = U32(0x2C);
        var imports = new List<(uint, uint)>();
        for (var o = impOffset; o < impOffset + impSize; o += 8) imports.Add((U32(o), U32(o + 4)));
        return new Module
        {
            FileName = input.FileName,
            Name = Path.GetFileNameWithoutExtension(input.FileName),
            Bytes = b,
            Id = U32(0x00),
            BssSize = U32(0x20),
            PrologSection = b[0x30],
            EpilogSection = b[0x31],
            UnresolvedSection = b[0x32],
            BssSection = b[0x33],
            Prolog = U32(0x34),
            Epilog = U32(0x38),
            Unresolved = U32(0x3C),
            Align = U32(0x40),
            BssAlign = U32(0x44),
            FixSize = U32(0x48),
            Sections = sections,
            Imports = imports.ToArray(),
        };
    }

    private static void Relocate(Module m, byte[] image, uint regionBase)
    {
        foreach (var (importId, importOffset) in m.Imports)
        {
            var self = importId == m.Id;
            if (importId != 0 && !self)
                throw new InvalidDataException($"{m.Name}: imports module {importId}, only 0 and itself are supported");
            var p = 0u; // address being patched
            for (var o = (int)importOffset; ; o += 8)
            {
                var off = BinaryPrimitives.ReadUInt16BigEndian(m.Bytes.AsSpan(o, 2));
                var type = m.Bytes[o + 2];
                var sec = m.Bytes[o + 3];
                var addend = BinaryPrimitives.ReadUInt32BigEndian(m.Bytes.AsSpan(o + 4, 4));
                p += off;
                if (type == RDolphinEnd) break;
                if (type == RDolphinSection) { p = m.SectionBase[sec]; continue; }
                if (type is RDolphinNop or RNone) continue;
                var v = (self ? m.SectionBase[sec] : 0u) + addend;
                var at = image.AsSpan(checked((int)(p - regionBase)));
                switch (type)
                {
                    case RAddr32: BinaryPrimitives.WriteUInt32BigEndian(at, v); break;
                    case RAddr24: Patch32(at, 0x03FFFFFC, v); break;
                    case RAddr16 or RAddr16Lo: BinaryPrimitives.WriteUInt16BigEndian(at, (ushort)v); break;
                    case RAddr16Hi: BinaryPrimitives.WriteUInt16BigEndian(at, (ushort)(v >> 16)); break;
                    case RAddr16Ha: BinaryPrimitives.WriteUInt16BigEndian(at, (ushort)((v >> 16) + ((v & 0x8000) != 0 ? 1 : 0))); break;
                    case RAddr14 or RAddr14BrTaken or RAddr14BrNTaken: Patch32(at, 0xFFFC, v); break;
                    case RRel24: Patch32(at, 0x03FFFFFC, v - p); break;
                    case RRel14 or RRel14BrTaken or RRel14BrNTaken: Patch32(at, 0xFFFC, v - p); break;
                    default: throw new InvalidDataException($"{m.Name}: relocation type {type} at 0x{Hex(p)} not supported");
                }
            }
        }
    }

    private static void Patch32(Span<byte> at, uint mask, uint value) =>
        BinaryPrimitives.WriteUInt32BigEndian(at, (BinaryPrimitives.ReadUInt32BigEndian(at) & ~mask) | (value & mask));

    private static uint Entry(Module m, byte section, uint offset) => section != 0 ? m.SectionBase[section] + offset : 0u;

    private static uint AlignUp(ulong value, uint alignment) => checked((uint)((value + alignment - 1) / alignment * alignment));

    private static uint Fnv1a(uint hash, ReadOnlySpan<byte> data)
    {
        foreach (var x in data)
        {
            hash ^= x;
            hash *= 0x01000193u;
        }
        return hash;
    }

    private static string Hex(uint value) => value.ToString("X8", CultureInfo.InvariantCulture);
}
