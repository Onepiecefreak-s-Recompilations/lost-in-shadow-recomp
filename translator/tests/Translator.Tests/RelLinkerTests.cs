using System.Buffers.Binary;
using System.Text.Json;
using Translator.Core.Parsing.Rel;
using Xunit;

namespace Translator.Tests;

public sealed class RelLinkerTests
{
    private const uint RegionBase = 0x81800000;

    [Fact]
    public void LinksSelfAndDolRelocationsAtThePinnedBase()
    {
        var result = RelLinker.Link([new RelLinker.Input("testDll.rel", BuildRel(moduleId: 1))], RegionBase, 0x00400000);

        // Image 0xF8 bytes at the region base; bss aligned to 32 after it.
        Assert.Equal(0x110u, result.Used);
        Assert.Equal(0x110, result.Image.Length);
        Assert.Equal(1, result.ModuleCount);
        Assert.Equal(3, result.SectionCount);

        uint Word(uint address) => BinaryPrimitives.ReadUInt32BigEndian(result.Image.AsSpan((int)(address - RegionBase)));
        ushort Half(uint address) => BinaryPrimitives.ReadUInt16BigEndian(result.Image.AsSpan((int)(address - RegionBase)));
        Assert.Equal(0x4800000Du, Word(0x81800080));          // bl +0xC, LK kept (R_PPC_REL24, self)
        Assert.Equal((ushort)0x8013, Half(0x81800086));       // lis r3, 0x80128000@ha (R_PPC_ADDR16_HA, module 0)
        Assert.Equal((ushort)0x8000, Half(0x8180008A));       // addi r3, r3, 0x80128000@l (R_PPC_ADDR16_LO)
        Assert.Equal(0x81800104u, Word(0x81800090));          // .data -> bss + 4 (R_PPC_ADDR32, self)

        using var layout = JsonDocument.Parse(result.LayoutJson);
        var sections = layout.RootElement.GetProperty("sections").EnumerateArray().ToArray();
        Assert.Equal(["text", "data", "bss"], sections.Select(s => s.GetProperty("kind").GetString()!).ToArray());
        Assert.Equal("81800100", sections[2].GetProperty("address").GetString());
        Assert.Equal(JsonValueKind.Null, sections[2].GetProperty("imageOffset").ValueKind);
        var module = layout.RootElement.GetProperty("modules")[0];
        Assert.Equal("81800080", module.GetProperty("prolog").GetString());
        Assert.Equal("81800100", module.GetProperty("bssBase").GetString());
        Assert.DoesNotContain('\r', result.LayoutJson);
        Assert.EndsWith("}\n", result.LayoutJson);

        Assert.Contains("kRelLayoutModuleCount = 1u;", result.RegionInclude);
        Assert.Contains("{ \"testDll\", 0x81800000u, 0xF8u, 0x81800100u, 0x10u, 0x81800080u, 0x00000000u, ", result.ModulesInclude);
    }

    [Fact]
    public void RejectsImportsOfAnotherModule()
    {
        var rel = BuildRel(moduleId: 1);
        BinaryPrimitives.WriteUInt32BigEndian(rel.AsSpan(0xA8), 7); // second import: module 7 instead of 0
        var error = Assert.Throws<InvalidDataException>(() =>
            RelLinker.Link([new RelLinker.Input("testDll.rel", rel)], RegionBase, 0x00400000));
        Assert.Contains("imports module 7", error.Message);
    }

    [Fact]
    public void RejectsARegionTooSmall()
    {
        Assert.Throws<InvalidDataException>(() =>
            RelLinker.Link([new RelLinker.Input("testDll.rel", BuildRel(moduleId: 1))], RegionBase, 0x100));
    }

    [Fact]
    public void OrdersModuleFilesIgnoringCaseAndCulture()
    {
        var temp = Directory.CreateTempSubdirectory("rel-link-order-").FullName;
        try
        {
            foreach (var name in new[] { "bootdll.rel", "GameMainDll.rel", "actmanDLL.rel", "EditDll.rel", "EditDll.str" })
                File.WriteAllBytes(Path.Combine(temp, name), []);
            Assert.Equal(["actmanDLL.rel", "bootdll.rel", "EditDll.rel", "GameMainDll.rel"],
                RelLinker.ModuleFiles(temp).Select(Path.GetFileName).ToArray());
        }
        finally
        {
            Directory.Delete(temp, recursive: true);
        }
    }

    /// <summary>
    /// A minimal REL v3 module: sections null / text 0x10 at 0x80 / data 4 at 0x90 / bss 0x10, a self import
    /// (REL24 + ADDR32) and a module-0 import (ADDR16_HA + ADDR16_LO).
    /// </summary>
    internal static byte[] BuildRel(uint moduleId)
    {
        var b = new byte[0xF8];
        void W32(int o, uint v) => BinaryPrimitives.WriteUInt32BigEndian(b.AsSpan(o), v);
        void Rel(int o, ushort offset, byte type, byte section, uint addend)
        {
            BinaryPrimitives.WriteUInt16BigEndian(b.AsSpan(o), offset);
            b[o + 2] = type;
            b[o + 3] = section;
            W32(o + 4, addend);
        }

        W32(0x00, moduleId);
        W32(0x0C, 4);        // numSections
        W32(0x10, 0x4C);     // sectionInfoOffset
        W32(0x1C, 3);        // version
        W32(0x20, 0x10);     // bssSize
        W32(0x24, 0xB0);     // relOffset
        W32(0x28, 0xA0);     // impOffset
        W32(0x2C, 0x10);     // impSize
        b[0x30] = 1;         // prologSection
        W32(0x40, 32);       // align
        W32(0x44, 32);       // bssAlign
        W32(0x48, 0xA0);     // fixSize
        // Section table.
        W32(0x54, 0x80 | 1); W32(0x58, 0x10);   // 1: text
        W32(0x5C, 0x90); W32(0x60, 4);          // 2: data
        W32(0x64, 0); W32(0x68, 0x10);          // 3: bss
        // Text: bl 0; lis r3,0; addi r3,r3,0; blr.
        W32(0x80, 0x48000001); W32(0x84, 0x3C600000); W32(0x88, 0x38630000); W32(0x8C, 0x4E800020);
        // Imports: self, then module 0.
        W32(0xA0, moduleId); W32(0xA4, 0xB0);
        W32(0xA8, 0); W32(0xAC, 0xD8);
        Rel(0xB0, 0, 202, 1, 0);       // R_DOLPHIN_SECTION text
        Rel(0xB8, 0, 10, 1, 0xC);      // R_PPC_REL24 -> text + 0xC
        Rel(0xC0, 0, 202, 2, 0);       // R_DOLPHIN_SECTION data
        Rel(0xC8, 0, 1, 3, 4);         // R_PPC_ADDR32 -> bss + 4
        Rel(0xD0, 0, 203, 0, 0);       // R_DOLPHIN_END
        Rel(0xD8, 0, 202, 1, 0);       // R_DOLPHIN_SECTION text
        Rel(0xE0, 6, 6, 0, 0x80128000);  // R_PPC_ADDR16_HA at text + 6
        Rel(0xE8, 4, 4, 0, 0x80128000);  // R_PPC_ADDR16_LO at text + 0xA
        Rel(0xF0, 0, 203, 0, 0);       // R_DOLPHIN_END
        return b;
    }
}
