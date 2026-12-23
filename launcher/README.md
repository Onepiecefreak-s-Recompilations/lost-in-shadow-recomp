# launcher: setup and launcher

The setup program for **A Shadow's Recompilation**. A player runs one file; it checks their own Lost in Shadow disc
image (PAL `SDWP18` "A Shadow's Tale", American `SDWE18` disc revision 1, or Japanese `SDWJ18`), extracts it, translates
and compiles the game on their machine with a bundled toolchain, installs it, and from then on launches it.

The setup carries no game code and no game data. The release payload is the toolchain and the source tree only;
`Test-PayloadBoundary.ps1` fails the release build if a DOL, REL, disc file, translated output or game asset gets
into it.

It comes from the WiiCompiled setup (see [Credits](#credits)), installs one product, and has a guided mode of its own.

## What a player does

**Windows.** Run `lis-recomp-setup.exe`. It asks for the disc image (file dialog; ISO, WBFS, RVZ, WIA, GCZ, CISO,
GCM, also NKit `.nkit.iso` / `.nkit.gcz`), copies the Wii `SYSCONF` from the Dolphin user folder if there is one
(otherwise it lets you pick one or choose the game's language), confirms the install folder
(`%LOCALAPPDATA%\Programs\A Shadows Recompilation`), installs, and offers to start the game. It adds a desktop and Start
menu shortcut and an Apps & features entry. Running the shortcut, or the installed `lis-recomp-setup.exe`, starts the
game (its console window stays open while the game runs; closing it ends the game); if the installation needs a rebuild
it says why and rebuilds first. Running a newer setup updates the installation (the disc image is asked for again).

**Linux.** `lis-recomp-setup-x86_64.AppImage` / `-aarch64.AppImage`, same flow in the terminal.
**macOS.** `lis-recomp-setup.pkg` installs a setup app that runs the same flow in Terminal.

**Supported discs.** PAL `SDWP18`, American `SDWE18` (disc revision 1) and Japanese `SDWJ18`, each one checked by its
pinned `main.dol` SHA-256 (one `projects/*/recomp.yml` per release; the release is picked by game ID and disc revision).
Every setup reads the image itself (`LisRecomp.Setup.Common/Disc/`): ISO/GCM (also split `.iso.1` / `.part1.iso`),
RVZ (uncompressed, Zstandard, bzip2, LZMA, LZMA2), WIA (uncompressed, bzip2, LZMA, LZMA2), GCZ (any block size), CISO,
WBFS (single-disc, also split `.wbf1`) and legacy NKit `.nkit.iso` / `.nkit.gcz`, which extract to the same files as the
clean disc. The Linux/macOS host also has `disc-info --game IMAGE` and `extract-disc --game IMAGE --out DIR`.

The disc check needs `sys/main.dol` (SHA-256 pinned in the release's `projects/*/recomp.yml`), `sys/boot.bin` (the release's game id)
and `sys/fst.bin`. The build links the disc's REL modules (`files/dll/*.rel`) at their pinned bases in the REL region
before translating (`Translator.Cli rel-link`, build step `link-rel`): Windows copies them to `BuildWorkspace\Assets\dll`
beside `main.dol`, Linux and macOS read them from the extracted `Assets/DATA/files/dll`. The REL module table holds
bytes of those files, so it is compiled per installation (`runtime/game/rel_modules.cpp`), never into the precompiled
runtime; `Test-PayloadBoundary.ps1` fails a release whose runtime archive defines it.

The Wii system settings (`SYSCONF`, NAND `/shared2/sys/SYSCONF`) carry the console language (IPL.LNG), which the SDK
reads at boot. Every setup run (install, update, repair) installs the SYSCONF into the NAND the runtime uses and
replaces the one there: from `--sysconf`, else one found in a Dolphin user folder. When neither exists, the guided
setups ask for the language instead: English, German, French, Spanish or Italian (Enter keeps English). Setup then
writes a SYSCONF with the defaults of a fresh Dolphin NAND and that language (`SysconfFile.CreateDefault`); it leaves
out the items that belong to one console (paired remotes, nickname, country, parental control, network). Unattended
installs pass `--language <en|de|fr|es|it>` for the same; it is ignored when a SYSCONF file is given or found. The
managed NAND is the `NAND` folder beside Config.toml in the per-user folder (`%LOCALAPPDATA%\Lost in Shadow
Recomp\NAND`; `~/.local/share/...` on Linux, `~/Library/Application Support/...` on macOS), or in `UserData\` of a
portable installation.
The Japanese release is different there: when the NAND has no SYSCONF, setup writes a Japanese one (IPL.LNG 0) instead
of leaving it out, and it never replaces an existing one on its own.

## Command line (Windows)

```
lis-recomp-setup.exe                         guided install, update or launch
  --silent --game <image> [--install-dir <dir>] [--sysconf <file>] [--language <code>] [--portable]
           [--keep-build-files | --remove-build-files] [--progress-json]
  --verify-inputs --game <image> [--progress-json]
  --check-products [--install-dir <dir>] [--progress-json]     exit 2 = rebuild needed
  --repair-products --install-dir <dir> [--sysconf <file>] [--language <code>] [--progress-json]
  --launch [--install-dir <dir>]
  --uninstall --install-dir <dir>  |  --silent-uninstall --install-dir <dir>
  --self-test | --version | --help
```

`--progress-json` writes one JSON object per line to stdout (`progress` lines, then exactly one `result` line);
diagnostics go to stderr. `--check-products` prints a `products` line with `game.status` one of `absent`, `current`,
`toolkit-changed`, `blocked`, `broken`. `--portable` makes the parent of `--install-dir` a portable root
(`portable.txt` + `UserData\`), so Config.toml, NAND, cache and logs stay beside the installation.

## Installed layout

```
<install>\lis-recomp-setup.exe     the launcher (shortcut target) and uninstaller
<install>\game\lis-recomp.exe      the compiled game, its DLLs, dsp_coef.bin, build-fingerprint.json
<install>\game\assets\DATA\          the extracted disc (the runtime's dvd_root)
<install>\Toolkit\                   translator, LLVM-MinGW, CMake, Ninja                   (only if kept)
<install>\BuildWorkspace\            runtime and aurora sources, pinned dependencies, caches (only if kept)
<install>\install-state.json, toolkit-state.json, payload-manifest.json, licenses\
```

`Toolkit\` and `BuildWorkspace\` are needed only while setup compiles the game. The guided setup asks whether to keep
them (default: no; `--keep-build-files` on the command line); otherwise they are removed once the game is current, and
`install-state.json` records `BuildFilesRemoved`. Such an installation launches and passes `--check-products` against
the toolkit identity recorded in `toolkit-state.json`, but cannot rebuild in place: a damaged game or a new release
needs the downloaded setup and the disc image again. Without `[paths] dvd_root` in Config.toml the runtime falls back
to `assets\DATA` beside its executable.

Every product records what it was built from (`build-fingerprint.json`: toolkit identity, main.dol SHA-256,
executable SHA-256). A launch checks that chain; a newer setup or a damaged file leads to a rebuild instead of a
silently stale game.

## Building the installers

Windows (needs the .NET 11 SDK and Visual Studio with the "Desktop development with C++" workload, which Native AOT
links with and which also provides the VC++ runtime DLLs unless `-VcRuntimeDirectory` is given):

```powershell
powershell -ExecutionPolicy Bypass -File launcher/Build-Installer.ps1
```

The first run downloads the pinned portable toolchain (`Prepare-PortableTools.ps1`) and dependency sources
(`Prepare-Dependencies.ps1`) into `launcher/artifacts/`, builds the precompiled aurora/third-party/runtime package
(`Prepare-NativePrebuilt.ps1`), publishes the setup host and the translator, stages the payload, runs the boundary
and dependency audits and writes `launcher/dist/lis-recomp-setup.exe`. The setup host and the translator are Native AOT
executables; the payload leaves out the parts of the toolchain the build never uses (`PayloadPruning.ps1`) and carries
no second copy of the host. Dependencies ship as headers and license files only: every installation links the
precompiled package, so it never compiles a dependency (a damaged package stops the build and asks for a reinstall
instead of trying a from-source build). The MinGW headers and libraries are cut down to what a game build reads:
`Test-PayloadBuild.ps1` builds the product from the staged payload with a synthetic DOL for both CPU profiles,
recording every toolkit file the configure checks, compiles and links read, and after the cut builds again as the
release gate. It is packed by the host itself (`--pack-payload`) as xz-compressed tar parts with repeated
files stored once, which needs `xz.exe` on the build machine (Git for Windows ships one; or pass `-XzPath`). The setup
decodes xz on its own (`XzDecoderStream.cs`), so players need nothing installed, and the build ends by unpacking the
finished exe and comparing it with the staged payload byte for byte (`--verify-payload`). Linux: `bash launcher/build-appimage.sh` (also needs `clang` and `zlib1g-dev` for Native AOT).
The AppImage holds only the setup binary and `payload.tar.xz` (toolchain, precompiled package, translator,
workspace sources as one xz stream); AppRun unpacks it once per version with `lis-recomp-setup unpack-payload`
into `~/.local/share/A Shadows Recompilation/workspace`.
macOS: `launcher/macos/build-setup-pkg.command` (see the script header for the inputs). The setup is packed once as
an xz tar: the `.run` is `setup-run-header.sh` followed by it, and the `.pkg`'s app carries it as
`Resources/bundle.tar.xz`, which `app-launch.command` unpacks on first start into the same
`~/Library/Application Support/.../Setup/<version>` folder the `.run` uses.

### The slim LLVM (Linux)

The setups compile the game with clang on the player's machine, and the compiler is most of their size. The
AppImages bundle this project's own LLVM 22.1.8 (`llvmorg-22.1.8`, the commit llvm-mingw 20260616 is built from):
`build-slim-llvm.sh` builds it with only the host architecture's back end, clang, lld and llvm-ar/ranlib as one
multicall binary (`bin/llvm`, the tool names are symlinks), ThinLTO and PGO (`train-slim-llvm-profile.sh` trains
an instrumented x86_64 build on `Prepare-NativePrebuilt.sh`, no game code; aarch64 reuses that profile, because
training an instrumented aarch64 compiler hung in an SDL3 compiler check). The official release it replaced carried
every back end and linked clang, lld and llvm-ar statically each on its own.
`.github/workflows/toolchain.yml` builds both archives and publishes them as a `toolchain-*` prerelease of this
repository when such a tag is pushed; `prepare-portable-tools.sh` pins each by SHA-256 and downloads it from
`toolchain-llvm-22.1.8-r1` of this repository (also from forks and local runs; `LIS_SLIM_LLVM_REPOSITORY=<owner/name>`
names another), and `LIS_SLIM_LLVM_ARCHIVE=<file>` uses a local build instead. That release carries opga-recomp's
`toolchain-llvm-22.1.8-r1` archives unchanged (same SHA-256, built by the same `build-slim-llvm.sh`); a new
`toolchain-*` tag here means new pins from its `SHA256SUMS`.

Windows keeps llvm-mingw's own compiler. An x86-only build of the same commit in llvm-mingw's layout, ThinLTO plus a
PGO profile trained on `Test-Recompilation.ps1`, compiled the translated game byte-identically and as fast, but
its `libLLVM-22.dll` + `libclang-cpp.dll` were 30.0 MiB compressed against llvm-mingw's 28.5 MiB (without PGO:
29.0 MiB and a fifth slower), so it would have made the setup larger (measured 2026-11-29).

`lis-recomp-setup.exe --self-test` runs the host's self-tests (no game data needed).
`Test-PinnedFacts.ps1` checks the facts the scripts and the C# host both carry (game id, entry point, dependency
list, build step ids).

## Source layout

| Path | What |
|---|---|
| `LisRecomp.Setup.Common/` | shared by all hosts: runtime Config.toml editing, portable root, progress protocol, disc image reading (`Disc/`), product icon from the save banner, SYSCONF seeding, names |
| `LisRecomp.Setup.Common/Disc/` | the setup's own disc reader, ported from [nod](https://github.com/encounter/nod) v2.0.0-alpha.10 (MIT): ISO/GCM (also split), CISO, GCZ (any block size), WBFS, WIA and RVZ (none, bzip2, LZMA, LZMA2, Zstandard), Wii partition decryption, and the `nodtool extract` layout; plus legacy Wii NKit images (`.nkit.iso`, `.nkit.gcz`), whose compacted layout is restored as [NKit](https://github.com/Nanook/NKit) (MIT) decodes it, so they extract to the clean disc's files |
| `LisRecomp.Setup.Windows/` | Windows host: guided setup, install/repair/uninstall transactions, launch, self-tests |
| `LisRecomp.Setup.Linux/` | Linux and macOS host |
| `LocalBuild.ps1`, `NativeBuildFlags.ps1` | the translate-and-compile run inside an installation (Windows) |
| `local-build.sh`, `local-build-macos.command` | the same for Linux and macOS |
| `Build-Installer.ps1`, `PayloadPruning.ps1`, `build-appimage.sh`, `macos/` | release packaging (`PayloadPruning.ps1`: what the Windows payload leaves out) |
| `Prepare-*.ps1`, `Prepare-NativePrebuilt.sh`, `prepare-portable-tools.sh` | pinned toolchain, dependencies, precompiled package |
| `build-slim-llvm.sh`, `train-slim-llvm-profile.sh`, `fetch-llvm-source.sh` | the single-architecture LLVM the AppImages bundle (`toolchain.yml`) |
| `Test-*.ps1`, `Test-*.sh` | release audits |

## Credits

Based on the `Launcher/` setup of [WiiCompiled](https://github.com/patchzyy/wiicompiled) (GPL-3.0) at the commit the
rest of this repository is based on (`a170c80`, identical to release 0.9.5 apart from the version number).
