using System;
using System.Collections.Generic;
using System.Globalization;
using System.IO;
using System.Text.Json;
using Translator.Core.Parsing.Dol;

namespace Translator.Core.Parsing.Rel;

// Sections of the REL modules linked ahead of time by tools/rel-link.mjs (rel_layout.json + rel_image.bin): every
// module sits at a pinned base inside the recompilation's REL region with its relocations applied, so its sections
// are translated like DOL sections. The runtime's OSLink HLE moves a module the game loads to the same base.
public static class RelLayout
{
    public static IReadOnlyList<DolSection> LoadSections(string layoutPath, int firstIndex)
    {
        using var doc = JsonDocument.Parse(File.ReadAllText(layoutPath));
        var root = doc.RootElement;
        var imagePath = Path.Combine(Path.GetDirectoryName(Path.GetFullPath(layoutPath))!, root.GetProperty("image").GetString()!);
        var image = File.ReadAllBytes(imagePath);
        var sections = new List<DolSection>();
        var index = firstIndex;
        foreach (var sec in root.GetProperty("sections").EnumerateArray())
        {
            var name = sec.GetProperty("name").GetString()!;
            var kind = sec.GetProperty("kind").GetString() switch
            {
                "text" => SectionKind.Text,
                "data" => SectionKind.Data,
                "bss" => SectionKind.Bss,
                var other => throw new InvalidDataException($"{layoutPath}: section {name} has kind '{other}'"),
            };
            var address = uint.Parse(sec.GetProperty("address").GetString()!, NumberStyles.HexNumber, CultureInfo.InvariantCulture);
            var size = sec.GetProperty("size").GetUInt32();
            ReadOnlyMemory<byte> data = ReadOnlyMemory<byte>.Empty;
            uint fileOffset = 0;
            if (kind != SectionKind.Bss)
            {
                fileOffset = sec.GetProperty("imageOffset").GetUInt32();
                if ((ulong)fileOffset + size > (ulong)image.Length)
                {
                    throw new InvalidDataException($"{layoutPath}: section {name} runs past {imagePath}");
                }
                data = new ReadOnlyMemory<byte>(image, (int)fileOffset, (int)size);
            }
            sections.Add(new DolSection(index++, name, kind, fileOffset, address, size, data));
        }
        return sections;
    }
}
