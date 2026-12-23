using System.Buffers.Binary;
using System.Text;

namespace LisRecomp.Setup.Common;

/// <summary>
/// The Wii system languages (SYSCONF <c>IPL.LNG</c>) the game has text for. The PAL game takes English, French, German,
/// Italian and Spanish from IPL.LNG; a Japanese Wii reports IPL.LNG 0.
/// </summary>
public enum SysconfLanguage : byte
{
    Japanese = 0,
    English = 1,
    German = 2,
    French = 3,
    Spanish = 4,
    Italian = 5
}

public static class SysconfLanguages
{
    public sealed record Choice(SysconfLanguage Language, string Code, string Name);

    /// <summary>
    /// The languages a user can choose, in menu order; the menu number is the IPL.LNG value. Japanese is not one of
    /// them: the PAL game starts a Japanese console in English, and the NTSC-J game gets Japanese on its own
    /// (<see cref="DefaultFor"/>), so a Japanese choice would never change what either game shows.
    /// </summary>
    public static readonly IReadOnlyList<Choice> Selectable =
    [
        new(SysconfLanguage.English, "en", "English"),
        new(SysconfLanguage.German, "de", "German"),
        new(SysconfLanguage.French, "fr", "French"),
        new(SysconfLanguage.Spanish, "es", "Spanish"),
        new(SysconfLanguage.Italian, "it", "Italian")
    ];

    /// <summary>Every language setup can write: <see cref="Selectable"/> and the NTSC-J default, Japanese.</summary>
    public static readonly IReadOnlyList<Choice> All = [.. Selectable, new(SysconfLanguage.Japanese, "ja", "Japanese")];

    public const string OptionValues = "en, de, fr, es or it";

    /// <summary>The language a new SYSCONF defaults to for a release: Japanese for NTSC-J, else English.</summary>
    public static SysconfLanguage DefaultFor(string? gameId) =>
        ProductNames.IsJapaneseRelease(gameId) ? SysconfLanguage.Japanese : SysconfLanguage.English;

    public static string NameOf(SysconfLanguage language) =>
        All.First(choice => choice.Language == language).Name;

    /// <summary>Accepts a code (fr), a name (French) or a menu number (3) of a <see cref="Selectable"/> language, in any case.</summary>
    public static bool TryParse(string? text, out SysconfLanguage language)
    {
        language = SysconfLanguage.English;
        var value = text?.Trim();
        if (string.IsNullOrEmpty(value)) return false;
        foreach (var choice in Selectable)
        {
            if (value.Equals(choice.Code, StringComparison.OrdinalIgnoreCase) ||
                value.Equals(choice.Name, StringComparison.OrdinalIgnoreCase) ||
                value == ((byte)choice.Language).ToString(System.Globalization.CultureInfo.InvariantCulture))
            {
                language = choice.Language;
                return true;
            }
        }
        return false;
    }

    public static SysconfLanguage Parse(string text, string option) =>
        TryParse(text, out var language)
            ? language
            : throw new ArgumentException($"{option} must be one of {OptionValues} (got '{text}').");

    /// <summary>The numbered menu the guided setups print, one line per language.</summary>
    public static IEnumerable<string> MenuLines() =>
        Selectable.Select(choice => $"  {(byte)choice.Language}  {choice.Name} ({choice.Code})");
}

/// <summary>
/// Builds and reads the SYSCONF block: "SCv0", u16 item count, count + 1 u16 offsets (the last one marks the end of
/// the items), the items, zero padding and "SCed" at 0x3FFC. An item is one byte (type &lt;&lt; 5 | name length - 1),
/// the ASCII name and its data; array types carry their length - 1 first (u16 for type 1, u8 for type 2).
/// </summary>
public static class SysconfFile
{
    private const byte BigArray = 1, SmallArray = 2, Byte = 3, Long = 5, Bool = 7;

    private static readonly byte[] Magic = "SCv0"u8.ToArray();
    private static readonly byte[] Trailer = "SCed"u8.ToArray();
    private const int TrailerOffset = SysconfSeed.SysconfLength - 4;

    /// <summary>
    /// A SYSCONF for a console that was never set up: the item set and values of a fresh Dolphin NAND, with
    /// <paramref name="language"/> as the system language. It leaves out the items that belong to one console
    /// (paired remotes BT.DINF / BT.CDIF, nickname IPL.NIK, country IPL.SADR, parental control IPL.PC, network
    /// NET.WCFG); the game's SC library treats a missing item as unset.
    /// </summary>
    public static byte[] CreateDefault(SysconfLanguage language)
    {
        (string Name, byte Type, byte[] Data)[] items =
        [
            ("BT.SENS", Long, [0, 0, 0, 3]),
            ("BT.BAR", Byte, [1]),
            ("BT.SPKV", Byte, [0x58]),
            ("BT.MOT", Byte, [1]),
            ("IPL.LNG", Byte, [(byte)language]),
            ("IPL.CB", Long, [0, 0, 0, 0]),
            ("IPL.AR", Byte, [1]),
            ("IPL.SSV", Byte, [1]),
            ("IPL.CD", Bool, [0]),
            ("IPL.CD2", Bool, [0]),
            ("IPL.EULA", Bool, [1]),
            ("IPL.UPT", Byte, [2]),
            ("IPL.PGS", Byte, [0]),
            ("IPL.E60", Byte, [1]),
            ("IPL.DH", Byte, [0]),
            ("IPL.INC", Long, [0, 0, 0, 8]),
            ("IPL.FRC", Long, [0, 0, 0, 0x28]),
            ("IPL.IDL", SmallArray, [0, 1]),
            ("NET.CTPC", Long, [0, 0, 0, 0]),
            ("WWW.RST", Byte, [0]),
            ("MPLS.MOVIE", Bool, [1]),
            ("IPL.SND", Byte, [1])
        ];

        var buffer = new byte[SysconfSeed.SysconfLength];
        Magic.CopyTo(buffer, 0);
        BinaryPrimitives.WriteUInt16BigEndian(buffer.AsSpan(4), (ushort)items.Length);
        var position = 6 + 2 * (items.Length + 1);
        for (var i = 0; i < items.Length; i++)
        {
            var (name, type, data) = items[i];
            BinaryPrimitives.WriteUInt16BigEndian(buffer.AsSpan(6 + 2 * i), (ushort)position);
            buffer[position++] = (byte)((type << 5) | (name.Length - 1));
            position += Encoding.ASCII.GetBytes(name, buffer.AsSpan(position));
            if (type == BigArray)
            {
                BinaryPrimitives.WriteUInt16BigEndian(buffer.AsSpan(position), (ushort)(data.Length - 1));
                position += 2;
            }
            else if (type == SmallArray)
            {
                buffer[position++] = (byte)(data.Length - 1);
            }
            data.CopyTo(buffer, position);
            position += data.Length;
        }
        BinaryPrimitives.WriteUInt16BigEndian(buffer.AsSpan(6 + 2 * items.Length), (ushort)position);
        Trailer.CopyTo(buffer, TrailerOffset);
        return buffer;
    }

    /// <summary>Reads a one-byte item (type Byte or Bool), such as IPL.LNG; false when the block has no such item.</summary>
    public static bool TryReadByteItem(ReadOnlySpan<byte> sysconf, string name, out byte value)
    {
        value = 0;
        if (sysconf.Length != SysconfSeed.SysconfLength || !sysconf[..4].SequenceEqual(Magic)) return false;
        var count = BinaryPrimitives.ReadUInt16BigEndian(sysconf[4..]);
        for (var i = 0; i < count; i++)
        {
            var offsetPosition = 6 + 2 * i;
            if (offsetPosition + 2 > TrailerOffset) return false;
            int offset = BinaryPrimitives.ReadUInt16BigEndian(sysconf[offsetPosition..]);
            if (offset >= TrailerOffset) return false;
            var header = sysconf[offset];
            var nameLength = (header & 0x1F) + 1;
            var type = header >> 5;
            if (offset + 1 + nameLength >= TrailerOffset) return false;
            if (!Encoding.ASCII.GetString(sysconf.Slice(offset + 1, nameLength)).Equals(name, StringComparison.Ordinal))
                continue;
            if (type != Byte && type != Bool) return false;
            value = sysconf[offset + 1 + nameLength];
            return true;
        }
        return false;
    }
}
