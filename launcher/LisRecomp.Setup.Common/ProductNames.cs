namespace LisRecomp.Setup.Common;

/// <summary>
/// The names every setup host, script, and the runtime agree on. The file-system name is the runtime's
/// <c>kApplicationDirectoryName</c> (runtime/include/runtime_config.h): it names the per-user data directory,
/// so the two must never drift apart.
/// </summary>
public static class ProductNames
{
    public const string DisplayName = "A Shadow's Recompilation";
    public const string FileSystemName = "A Shadows Recompilation";

    public const string TechnicalId = "lis-recomp";

    /// <summary>The translated game executable without extension (CMake target <c>lis_recomp</c>).</summary>
    public const string GameExecutableBaseName = "lis-recomp";

    public const string SetupBaseName = "lis-recomp-setup";

    /// <summary>
    /// The supported discs of Lost in Shadow, one per projects/*/recomp.yml (Test-PinnedFacts.ps1): PAL "A Shadow's Tale"
    /// (the canonical release the runtime names its guest addresses by), NTSC-U "Lost in Shadow" and NTSC-J "Kage no Tou".
    /// </summary>
    public static readonly IReadOnlyList<string> SupportedGameIds = ["SDWP18", "SDWE18", "SDWJ18"];

    /// <summary>The supported discs for messages. Of the NTSC-U disc only revision 1 is known.</summary>
    public const string SupportedReleasesText = "PAL SDWP18, NTSC-U SDWE18 revision 1 or NTSC-J SDWJ18";

    /// <summary>
    /// A release as messages name it: the region and game id, plus the disc revision when it is not 0
    /// ("NTSC-U (SDWE18 revision 1)"). <paramref name="region"/> is the region name of the game id.
    /// </summary>
    public static string DescribeRelease(string region, string gameId, int discRevision) =>
        discRevision == 0 ? $"{region} ({gameId})" : $"{region} ({gameId} revision {discRevision})";

    /// <summary>The disc of an installation whose state predates the recorded game id (only PAL existed then).</summary>
    public const string LegacyGameId = "SDWP18";

    public static bool IsSupportedGameId(string gameId) => SupportedGameIds.Contains(gameId, StringComparer.Ordinal);

    /// <summary>The NTSC-J release (game id region letter J): Japanese text only.</summary>
    public static bool IsJapaneseRelease(string? gameId) => gameId is { Length: >= 4 } && gameId[3] == 'J';

    public const string GameTitle = "Lost in Shadow";

    public static string GameExecutableFileName =>
        OperatingSystem.IsWindows() ? GameExecutableBaseName + ".exe" : GameExecutableBaseName;
}
