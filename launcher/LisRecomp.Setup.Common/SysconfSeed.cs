namespace LisRecomp.Setup.Common;

/// <summary>
/// The game runs the Wii SC library translated, and SCInit reads <c>/shared2/sys/SYSCONF</c> from the NAND at boot.
/// The runtime drains the NAND callbacks inside SCCheckStatus (runtime/src/hle/sc.cpp), so the game's own
/// SCCheckStatus parses the file and uses its settings, the system language among them. (Whether Lost in Shadow also
/// boots without the file is not checked yet.) When the user has one (a Wii or Dolphin system settings file), setup
/// copies it into the NAND the runtime will use so the game reads real settings.
/// When there is none, setup can write a default one in the language the user picks (<see cref="SysconfFile"/>).
/// Every setup run installs the SYSCONF again and replaces the one in the NAND (<see cref="EnsureSeeded"/>).
/// </summary>
public static class SysconfSeed
{
    public static readonly string NandRelativePath = Path.Combine("shared2", "sys", "SYSCONF");

    /// <summary>A Wii SYSCONF is one 16 KiB block starting with "SCv0".</summary>
    public const int SysconfLength = 0x4000;

    public const string NotFoundNote =
        "No Wii SYSCONF was found in a Dolphin user folder; the game starts without one, in English. To give it your " +
        "console settings, run setup again with --sysconf <file> (your Wii NAND /shared2/sys/SYSCONF, or Dolphin " +
        "Emulator/Wii/shared2/sys/SYSCONF), or with --language <" + SysconfLanguages.OptionValues + "> to create one " +
        "in that language.";

    public static string InvalidMessage(string path) =>
        $"{path} is not a Wii SYSCONF (expected a {SysconfLength:N0}-byte file starting with SCv0).";

    /// <summary>The per-user data directory the runtime uses (portable <c>UserData</c> or the app-data directory).</summary>
    public static string UserDataDirectory(string? installDirectory) =>
        RuntimeConfiguration.ConfigDirectory(RuntimeConfiguration.ResolveConfigPath(installDirectory));

    /// <summary>
    /// The NAND root the runtime will open: Config.toml <c>[paths] nand_root</c> when set, otherwise the managed NAND
    /// (runtime/include/nand_path.h <c>ManagedNandRootPath</c>): the <c>NAND</c> directory in a portable root's
    /// UserData, or the per-user one (<see cref="RuntimeConfiguration.ManagedNandRoot"/>).
    /// </summary>
    public static string ResolveNandRoot(string? installDirectory)
    {
        var configPath = RuntimeConfiguration.ResolveConfigPath(installDirectory);
        return RuntimeConfiguration.GetResolvedPath(configPath, "nand_root") ?? ManagedNandRoot(installDirectory);
    }

    private static bool IsPortable(string? installDirectory) =>
        !string.IsNullOrWhiteSpace(installDirectory) && PortableRoot.TryFind(installDirectory) is not null;

    private static string ManagedNandRoot(string? installDirectory) =>
        IsPortable(installDirectory)
            ? Path.Combine(UserDataDirectory(installDirectory), "NAND")
            : RuntimeConfiguration.ManagedNandRoot;

    /// <summary>Replaces the Dolphin folder search; for the self-tests only, so they never read the real folders.</summary>
    public static IReadOnlyList<string>? DolphinUserDirectoriesOverride { get; set; }

    /// <summary>Dolphin user folders that may hold a SYSCONF, most likely first.</summary>
    public static IEnumerable<string> DolphinUserDirectories()
    {
        if (DolphinUserDirectoriesOverride is { } overridden)
        {
            foreach (var directory in overridden) yield return directory;
            yield break;
        }
        var home = Environment.GetFolderPath(Environment.SpecialFolder.UserProfile);
        if (OperatingSystem.IsWindows())
        {
            yield return Path.Combine(Environment.GetFolderPath(Environment.SpecialFolder.ApplicationData),
                "Dolphin Emulator");
            yield return Path.Combine(Environment.GetFolderPath(Environment.SpecialFolder.MyDocuments),
                "Dolphin Emulator");
        }
        else if (OperatingSystem.IsMacOS())
        {
            yield return Path.Combine(home, "Library", "Application Support", "Dolphin");
        }
        else
        {
            var xdgData = Environment.GetEnvironmentVariable("XDG_DATA_HOME");
            if (!string.IsNullOrWhiteSpace(xdgData)) yield return Path.Combine(xdgData, "dolphin-emu");
            yield return Path.Combine(home, ".local", "share", "dolphin-emu");
            yield return Path.Combine(home, ".dolphin-emu");
            yield return Path.Combine(home, ".var", "app", "org.DolphinEmu.dolphin-emu", "data", "dolphin-emu");
        }
    }

    public static string? FindDolphinSysconf() =>
        DolphinUserDirectories()
            .Select(directory => Path.Combine(directory, "Wii", NandRelativePath))
            .FirstOrDefault(IsValidSysconf);

    public static bool IsValidSysconf(string path)
    {
        try
        {
            var info = new FileInfo(path);
            if (!info.Exists || info.Length != SysconfLength) return false;
            using var stream = info.OpenRead();
            Span<byte> magic = stackalloc byte[4];
            return stream.Read(magic) == 4 && magic.SequenceEqual("SCv0"u8);
        }
        catch (Exception ex) when (ex is IOException or UnauthorizedAccessException)
        {
            return false;
        }
    }

    /// <summary>
    /// Installs the SYSCONF on every setup run, replacing the one the NAND has: the explicit file, else one found in a
    /// Dolphin user folder,
    /// else a default one in <paramref name="language"/> (<see cref="SysconfFile.CreateDefault"/>). With none of
    /// these there is nothing to install, and the NAND keeps the SYSCONF it has, or stays without one; only when it has
    /// none and <paramref name="missingDefault"/> is set (the NTSC-J release: Japanese) is a default one created, so a
    /// Japanese install never replaces the language the other releases sharing the NAND use.
    /// </summary>
    /// <returns>The SYSCONF path inside the NAND, or null when there is none and no source was found.</returns>
    public static string? EnsureSeeded(string? installDirectory, string? explicitSource, Action<string> log,
        SysconfLanguage? language = null, SysconfLanguage? missingDefault = null)
    {
        var nandRoot = ResolveNandRoot(installDirectory);
        var target = Path.Combine(nandRoot, NandRelativePath);
        var hadSysconf = IsValidSysconf(target);

        string? source;
        if (explicitSource is not null)
        {
            source = Path.GetFullPath(explicitSource);
            if (!IsValidSysconf(source)) throw new InvalidDataException(InvalidMessage(source));
        }
        else
        {
            source = FindDolphinSysconf();
        }

        if (source is null)
        {
            if (language is { } chosen) return WriteDefault(target, chosen, hadSysconf, log);
            if (!hadSysconf && missingDefault is { } fallback) return WriteDefault(target, fallback, false, log);
            if (hadSysconf)
            {
                log($"No Wii SYSCONF was given or found; the NAND keeps its SYSCONF ({target}).");
                return target;
            }
            log(NotFoundNote);
            return null;
        }

        Directory.CreateDirectory(Path.GetDirectoryName(target)!);
        var temporary = target + ".tmp";
        File.Copy(source, temporary, overwrite: true);
        File.Move(temporary, target, overwrite: true);
        log(hadSysconf
            ? $"Replaced the NAND SYSCONF with {source}."
            : $"Seeded the NAND SYSCONF from {source}.");
        return target;
    }

    /// <summary>
    /// Whether setup has no SYSCONF to install and so needs a language: none in a Dolphin user folder. An explicit
    /// <c>--sysconf</c> is the caller's to check.
    /// </summary>
    public static bool NeedsLanguageChoice(string? installDirectory)
    {
        _ = installDirectory;
        return FindDolphinSysconf() is null;
    }

    private static string WriteDefault(string target, SysconfLanguage language, bool replacing, Action<string> log)
    {
        Directory.CreateDirectory(Path.GetDirectoryName(target)!);
        var temporary = target + ".tmp";
        File.WriteAllBytes(temporary, SysconfFile.CreateDefault(language));
        File.Move(temporary, target, overwrite: true);
        log($"No Wii SYSCONF was found to copy; {(replacing ? "replaced the NAND SYSCONF with" : "created")} one with " +
            $"the system language {SysconfLanguages.NameOf(language)} ({target}).");
        return target;
    }
}
