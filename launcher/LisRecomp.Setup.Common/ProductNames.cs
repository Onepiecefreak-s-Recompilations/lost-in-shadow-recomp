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

    /// <summary>The only supported disc: Lost in Shadow, PAL ("A Shadow's Tale").</summary>
    public const string GameId = "SDWP18";
    public const string GameTitle = "Lost in Shadow";

    public static string GameExecutableFileName =>
        OperatingSystem.IsWindows() ? GameExecutableBaseName + ".exe" : GameExecutableBaseName;
}
