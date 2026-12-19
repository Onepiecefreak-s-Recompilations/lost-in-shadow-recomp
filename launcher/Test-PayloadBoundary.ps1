[CmdletBinding()]
param(
    [Parameter(Mandatory)] [string]$PayloadRoot,
    # llvm-nm for the precompiled-archive check; defaults to the payload's own compiler.
    [string]$NmPath
)

# Fails the release build when the installer payload carries anything derived from the game: a
# translated executable, the user's disc or its files, translator output, or the product icon made
# from the save banner. The payload ships tools and sources only; the user's machine produces the rest.

$ErrorActionPreference = 'Stop'
$PayloadRoot = [IO.Path]::GetFullPath($PayloadRoot)
if (-not (Test-Path -LiteralPath $PayloadRoot -PathType Container)) { throw "Payload does not exist: $PayloadRoot" }

$forbiddenNames = @(
    'lis-recomp.exe', 'main.dol', 'boot.bin', 'bi2.bin', 'fst.bin', 'apploader.img',
    'base_translation_output.json', 'base_translation_sources.bin',
    'data_sections_init.cpp', 'data_sections_init_blobs.S', 'RuntimeConfig.h',
    'generated_func_aliases.cpp', 'translated_function_decls.h', 'shards.cmake',
    'lis_recomp.ico', 'lis_recomp.png', 'lis_recomp_48.png', 'lis_recomp.rc',
    'SYSCONF'
)
# Disc images and game executables, forbidden everywhere (programs/Recomp/.gitignore keeps the
# same list out of git).
$forbiddenExtensions = @('.iso', '.gcm', '.gcz', '.ciso', '.wbfs', '.wia', '.rvz', '.nkit', '.wad', '.dol', '.rel')
# Game asset formats. Third-party tool and dependency trees may use the same extensions for
# unrelated files (a .tpl template, for instance), so these apply to everything else.
$forbiddenGameAssetExtensions = @('.thp', '.tpl', '.brsar', '.brstm', '.dsy')
# Matched anywhere in the payload-relative path.
$forbiddenSegments = @(
    '\BuildWorkspace\generated\', '\BuildWorkspace\native-build\', '\BuildWorkspace\runtime\build\',
    '\BuildWorkspace\build\', '\BuildWorkspace\Assets\', '\GameAssets\'
)
# Matched only at the payload root: the installed product directory.
$forbiddenRootDirectories = @('\Game\')
$violations = [Collections.Generic.List[string]]::new()
foreach ($file in Get-ChildItem -LiteralPath $PayloadRoot -Recurse -File -Force) {
    $rootPrefix = $PayloadRoot.TrimEnd('\') + '\'
    if (-not $file.FullName.StartsWith($rootPrefix, [StringComparison]::OrdinalIgnoreCase)) {
        throw "Payload enumeration escaped its root: $($file.FullName)"
    }
    $relative = '\' + $file.FullName.Substring($rootPrefix.Length).Replace('/', '\')
    $underCompiler = $relative.StartsWith('\Toolkit\llvm-mingw\', [StringComparison]::OrdinalIgnoreCase)
    $underPinnedDependency = $relative.StartsWith('\BuildWorkspace\Dependencies\', [StringComparison]::OrdinalIgnoreCase)
    $extension = $file.Extension.ToLowerInvariant()
    if ($forbiddenNames -contains $file.Name -or $forbiddenExtensions -contains $extension) {
        $violations.Add($relative)
        continue
    }
    if (-not $underCompiler -and -not $relative.StartsWith('\Toolkit\', [StringComparison]::OrdinalIgnoreCase) -and
        -not $underPinnedDependency -and $forbiddenGameAssetExtensions -contains $extension) {
        $violations.Add("$relative (game asset format)")
        continue
    }
    if ($forbiddenRootDirectories | Where-Object { $relative.StartsWith($_, [StringComparison]::OrdinalIgnoreCase) }) {
        $violations.Add($relative)
        continue
    }
    if ($forbiddenSegments | Where-Object { $relative.IndexOf($_, [StringComparison]::OrdinalIgnoreCase) -ge 0 }) {
        $violations.Add($relative)
        continue
    }
    if (-not $underCompiler -and -not $underPinnedDependency -and $file.Extension -in @('.obj','.o','.lib','.a')) {
        $violations.Add("$relative (precompiled object/library outside the licensed compiler payload)")
    }
}

# The precompiled runtime is compiled on the release machine, where a developer's generated/ tree (made from
# their own disc) may sit beside the sources. Nothing under runtime/src may read generated/: per-game tables
# (the REL module table of hle/lis/rel_modules.h) are compiled per installation from runtime/game.
$runtimeSources = Join-Path $PayloadRoot 'BuildWorkspace\runtime\src'
if (Test-Path -LiteralPath $runtimeSources) {
    foreach ($source in Get-ChildItem -LiteralPath $runtimeSources -Recurse -File -Include '*.cpp', '*.h', '*.hpp', '*.inc') {
        if ([IO.File]::ReadAllText($source.FullName) -match '(?m)^\s*#\s*include\s*["<][^">]*generated/') {
            $violations.Add("$($source.FullName.Substring($PayloadRoot.Length)) (runtime/src includes generated/, which would compile game data into the precompiled runtime)")
        }
    }
}
# And the archives themselves: the REL module table holds header bytes of the user's REL files, so the
# runtime archive may only reference it (U), never define it as data, not even as a local symbol. (Code
# that merely names the type, such as rel.cpp's map of LisRel::ModuleInfo pointers, is fine, and so are
# MinGW's .refptr.<symbol> auto-import pointers, which only hold the address of the external table.)
if (-not $NmPath) { $NmPath = Join-Path $PayloadRoot 'Toolkit\llvm-mingw\bin\llvm-nm.exe' }
$prebuiltLibraries = Join-Path $PayloadRoot 'BuildWorkspace\Dependencies\native_prebuilt\lib'
if (Test-Path -LiteralPath $prebuiltLibraries) {
    if (-not (Test-Path -LiteralPath $NmPath -PathType Leaf)) { throw "llvm-nm for the precompiled-archive audit is missing: $NmPath" }
    foreach ($archive in Get-ChildItem -LiteralPath $prebuiltLibraries -Filter '*.a' -File) {
        $symbols = & $NmPath --no-sort $archive.FullName 2>$null
        if ($LASTEXITCODE -ne 0) { throw "llvm-nm could not read $($archive.FullName)" }
        foreach ($line in $symbols) {
            if ($line -match '^\S*\s+([BbDdGgRrSsVv])\s+(\S*(?:LisRel|kRelModules)\S*)$' -and
                -not $Matches[2].StartsWith('.refptr.', [StringComparison]::Ordinal)) {
                $violations.Add("$($archive.Name): defines $($Matches[2]) ($($Matches[1])), game REL data in a precompiled archive")
            }
        }
    }
}

if ($violations.Count -gt 0) {
    throw "Release payload contains forbidden game-derived or precompiled artifacts:`n$($violations -join "`n")"
}
Write-Host 'Payload boundary audit passed: no translated game executable, game file, generated shard, or generated data was packaged.'
