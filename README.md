<img width="1651" height="430" alt="A Shadow's Recompilation" src="docs/banner.png" />

# A Shadow's Recompilation

<p align="center">
  <img alt="Windows 10 / 11, x64" src="https://img.shields.io/badge/Windows-10%20%2F%2011%20%C2%B7%20x64-0078D4">
  <img alt="Linux, x86_64 / aarch64" src="https://img.shields.io/badge/Linux-x86__64%20%2F%20aarch64-FCC624">
  <img alt="macOS 12+, arm64 / x86_64" src="https://img.shields.io/badge/macOS-12%2B%20%C2%B7%20arm64%20%2F%20x86__64-555555">
  <img alt="PowerPC static recompilation" src="https://img.shields.io/badge/PowerPC-static%20recompilation-FF9F0A">
  <img alt="Status: complete" src="https://img.shields.io/badge/status-complete-2EA44F">
  <a href="LICENSE"><img alt="License: GPLv3" src="https://img.shields.io/badge/license-GPLv3-2EA44F?logo=gnu&amp;logoColor=white"></a>
</p>

A native PC build of **Lost in Shadow** (Wii; PAL "A Shadow's Tale" `SDWP18`, American `SDWE18` revision 1 and
Japanese "Kage no Tou" `SDWJ18`), made with static recompilation: the game's PowerPC code is translated to C++ ahead of time and compiled into a normal executable.
There is no emulator in the loop, no interpreter, no JIT and no PowerPC code at run time.

> [!NOTE]
> **The game runs as intended throughout.** Boot, menus, graphics, input, saves, audio, movies and the stages are all
> done. [STATUS.md](STATUS.md) has the milestone table.

> [!IMPORTANT]
> There is no game code, no assets and no game data anywhere in this repository.
> You need your own dump of the disc. The translation runs on your machine against your dump, and nothing in this
> project uploads anything.

---

## What it is

- **A translator** (`translator/`, C# / .NET) that reads the game's `main.dol`, splits it into functions and writes one
  C++ function per guest function.
- **A runtime** (`runtime/`, C++) that replaces the Wii's operating system and hardware with high-level emulation (HLE)
  of the RVL SDK and IOS: threads on host fibers, DVD reads from the extracted disc, the NAND as a folder on disk, an
  AX audio mixer instead of the DSP, Bluetooth Wii Remote pass-through, and an in-game settings bar (F10).
- **aurora** (`third_party/aurora/`), the GX/VI rendering backend on WebGPU (Dawn), with SDL3 for the window, input
  and audio output.
- **A setup** (`launcher/`) that checks the user's disc, translates and compiles the game on the user's machine with a
  bundled toolchain, installs it and launches it.

Lost in Shadow loads part of its code at run time from 34 REL modules (`files/dll/*.rel`). They are linked and
translated ahead of time together with `main.dol`, and the game's own loading is served by an `OSLink` HLE.

The menus run at 60 FPS and the stages at 30 FPS, as on a console set to 60 Hz.

**Controls: keyboard, mouse and gamepad.** A virtual Wii Remote + Nunchuk is driven by the keyboard, the mouse and every
connected gamepad together. The layout at first:

| Action | Keyboard and mouse | Gamepad (Xbox names) |
|---|---|---|
| Walk (Nunchuk stick) | W A S D | Left stick |
| Pointer | Mouse | Right stick |
| Jump (A; hold for the full jump) | Space, Enter | A |
| Use / grab, sword attack (B) | Left mouse button, F | X, RT |
| Fairy search at the pointer (hold B) | Hold the left mouse button | Hold RT, aim with the right stick |
| Drag a handle (hold B and move the pointer) | Drag with the left mouse button | Hold RT, move the right stick |
| Second grab (Z) | Right mouse button, Left Ctrl | LT |
| Rotation device (D-pad left / right) | Q / E, arrow keys | LB / RB, D-pad |
| Advance a message | Space, Enter, left or right mouse button | A, B |
| Pause menu (+) | Esc | Menu |
| C / 1 / 2 / − | Left Shift / 1 / 2 / − | Y / none / none / View |

In menus: the mouse, W A S D, the arrow keys or the mouse wheel select, left mouse button, Enter or Space confirms, right mouse
button, Esc or Backspace goes back; on a gamepad the left stick or D-pad selects, A confirms, B goes back (on Nintendo pads
the buttons with these letters). The gamepad's pointer shows while its stick is used and hides after a few seconds. A single
Joy-Con has no stick for the pointer: use the mouse for it.

Everything can be changed under **F10 > Controls**: click an input and press the new one. Every action takes up to two
inputs, and an input may do one thing on the field and another in menus. Each kind of gamepad keeps its own layout. The
game's own button pictures follow: prompts, signs and hints in all languages show the input that is really bound, for the device
used last (keyboard and mouse, Xbox, PlayStation, Nintendo Switch, GameCube or Steam). The same page fixes one kind of
picture or brings the Wii's back.

Real Wii Remotes paired over Bluetooth can be switched on in the settings bar (F10); after a restart they drive
the game instead.

**Offline only.** The runtime has no network stack: no sockets, TLS or WiiConnect24 service.

## Requirements

- Windows 10 (1903 or newer) or 11 x64; Linux x86_64 / aarch64; or macOS 12+ (arm64 / x86_64). Development and
  testing happen on Windows.
- A clean, unmodified disc image of Lost in Shadow, dumped by you, as ISO, WBFS, CISO, GCZ, RVZ, WIA or NKit
  (`.nkit.iso`, `.nkit.gcz`). One of these releases; its `sys/main.dol` must have the SHA-256 shown, which
  `projects/<project>/recomp.yml` pins:

  | Release | Disc | Project | `main.dol` SHA-256 |
  |---|---|---|---|
  | PAL, "A Shadow's Tale" | `SDWP18` | `lis` | `7ec2cc886b5501c1c909c4414060ad0e38aa8058230809bdab497252cd42848c` |
  | NTSC-U, "Lost in Shadow" | `SDWE18`, disc revision 1 | `lis-us-rev1` | `88cc37f175a38b24a295b37648b41945d18cbc2b0026412d3b8211b0bfed6ef7` |
  | NTSC-J, "Kage no Tou" | `SDWJ18` | `lis-jp` | `e5b73562713a6fbe3aa9e28951cd2d6d6cfb5e9be29b6d48e9572db5a748a6e0` |

  Any other release or a modified executable is rejected.
  Check yours with `certutil -hashfile main.dol SHA256` (Windows) or `sha256sum main.dol` (Linux / macOS).

> [!NOTE]
> Nobody here will tell you where to get the game. Dumping your own disc is on you, and links to game files won't be
> provided or tolerated.

## Installing with the setup

The setup in [`launcher/`](launcher/README.md) is the player-facing way in: one file per platform
(`lis-recomp-setup.exe`, an AppImage, a macOS .pkg) that carries the translator and a portable compiler toolchain but no
game code. Run it and pick your disc image in any of the formats above. It checks the image, extracts it, translates and
compiles the game on your machine (a one-time wait), installs it with shortcuts and starts it. If you have a Wii
`SYSCONF` (system settings) in a Dolphin user folder, setup copies it into the game's NAND; otherwise it asks for the
language the game starts in. Started again (or from the shortcut) it launches the game, and a newer setup updates the
installation in place.

Build the Windows setup with `powershell -ExecutionPolicy Bypass -File launcher/Build-Installer.ps1`; see
[`launcher/README.md`](launcher/README.md) for the command line and the other platforms.

## Building from source

Owning the game is still required even if you compile everything yourself.

On Windows you'll need: .NET 11 SDK, Node.js 20+, CMake 3.25+, Ninja and LLVM-MinGW clang
(`winget install MartinStorsjo.LLVM-MinGW.UCRT`, or point `LIS_LLVM_MINGW` at its `bin` folder). On Linux and macOS,
`launcher/local-build.sh` and `launcher/local-build-macos.command` run the same translate → configure → compile chain
with the host's clang; see [`launcher/README.md`](launcher/README.md).

1. Extract your disc into `data/extract/DATA` at the repository root (for example with
   `wit extract <your image> data/extract`); the American disc goes to `data/extract_us_rev1/DATA` and the Japanese one
   to `data/extract_jp/DATA`, and every command below then takes `-Project lis-us-rev1` or `-Project lis-jp`. `data/` is ignored by git; it can be a folder or a directory link.
2. Optional: point `LIS_SYSCONF` at a Wii `SYSCONF` from a Dolphin user folder (`Wii/shared2/sys/SYSCONF`), or place it
   at `data/dolphin-user/Wii/shared2/sys/SYSCONF`. The game takes its language from it.
3. Link the disc's REL modules and build the function map (needs Dolphin's `Sys/totaldb.dsy` at `data/totaldb.dsy` or
   `LIS_DOLPHIN_DSY`):

   ```powershell
   powershell -ExecutionPolicy Bypass -File tools/build.ps1 -Stage map
   ```

4. Translate, configure and compile:

   ```powershell
   powershell -ExecutionPolicy Bypass -File tools/build.ps1 -Stage translate
   powershell -ExecutionPolicy Bypass -File tools/build.ps1 -Stage configure
   powershell -ExecutionPolicy Bypass -File tools/build.ps1 -Stage compile
   ```

5. Run it (portable layout: config, NAND and logs go to `build/native/UserData`):

   ```powershell
   powershell -ExecutionPolicy Bypass -File tools/run.ps1 -Seconds 60
   ```

`tools/build.ps1` with no `-Stage` runs the whole chain. Its `rebind` stage re-points the runtime's SDK addresses and is
only needed after changing `projects/lis/rebind_overrides.tsv` or the function map; the result is committed.
Logs go to `build/logs/<stage>.log`; `node tools/status.mjs` summarises them.

Environment variables: `LIS_LLVM_MINGW` (LLVM-MinGW `bin` folder), `LIS_DOLPHIN_DSY` (Dolphin signature database),
`LIS_SYSCONF` (Wii system settings for `tools/run.ps1`), `LIS_PROJECT` (project folder under `projects/` for the
node tools, default `lis`; `tools/build.ps1` takes `-Project`).

The translator builds and tests on its own, with no game data:

```powershell
dotnet build translator/Translator.sln -c Release
dotnet test translator/Translator.sln -c Release
```

The player setup (`lis-recomp-setup.exe`, an AppImage, a macOS .pkg) is built from `launcher/`; see
[`launcher/README.md`](launcher/README.md).

### Layout

| Path | What |
|---|---|
| `translator/` | C# translator: DOL → IR/SSA → one C++ function per guest function |
| `runtime/` | C++ runtime: HLE of the RVL SDK and IOS; game-specific HLE is in `runtime/src/hle/lis/` |
| `third_party/aurora/` | aurora (GX/VI rendering and the window on WebGPU through Dawn, input and audio output through SDL3) |
| `projects/lis/recomp.yml` | translator manifest: DOL hash, memory, SDA bases, entry, function map |
| `projects/lis/` | function map inputs and outputs: `ghidra_functions.txt`, `dsy_matches.txt`, `map_config.json`, `MAP.txt`, `rebind_overrides.tsv`, `rebind_report.md` |
| `projects/mkwii-reference/MAP.txt` | reference SDK symbol map, used only to rebind the runtime's SDK addresses |
| `tools/` | build, run, map, rebind, binding check and status scripts (developer checkout) |
| `launcher/` | the player setup and launcher: disc check, local build with a bundled toolchain, install, launch |
| `docs/` | design notes ([reference-study.md](docs/reference-study.md)), the PC controls ([pc-controls-proposal.md](docs/pc-controls-proposal.md)) and the README banner |
| `data/` | your extracted disc and Dolphin's signature database; never committed |
| `generated/`, `build/` | outputs, never committed: they contain translated game code |

## FAQ

**Is this an emulator?**
No. Everything is compiled to native code before you press play. At run time nothing emulates a Wii CPU or GPU.

**Can I play it?**
Yes. The game runs as intended throughout, with saving and loading.

**The game crashed or stopped with an error.**
Errors are loud on purpose. Open an issue with the log from the user data folder (or `build/logs/run.log`) attached.

**Do you provide the game or a prebuilt executable?**
No. The translated code is derived from the game, so it is never committed or released. You build it from your own dump.

**Which game version works?**
PAL `SDWP18` ("A Shadow's Tale"), American `SDWE18` disc revision 1 and Japanese `SDWJ18`. American revision 0 has not
been seen yet and is refused. Each release is translated from its own `main.dol` and REL modules; the runtime maps its
addresses per release (`projects/<project>/address_map.tsv`).

**Will you fix original bugs?**
No. Behaviour identical to the original game on real hardware is the goal. Report only things where this build differs
from the game.

## Other recompilations of this game

**[Lost in Shadow native recompilation](https://github.com/darkuni/lost-in-shadow-recomp)** by
[darkuni](https://github.com/darkuni): a separate recompilation to C++ of the American release (`SDWE18` revision 1), for
Windows and Linux. It is offered as a ready-built program that only needs your disc image, while this project compiles the
game on your machine. According to its documentation (version 0.1), it has these things that this project doesn't have yet:

- **Edge smoothing** (multisample anti-aliasing, up to 8x).
- **Texture filtering options**: anisotropic filtering, and mipmaps generated for textures that have none.
- **Fast-forward**: a game speed of up to 8x, or a burst while a key is held.
- **Wii Remote motions without a Wii Remote**: twists, tilts, swings and thrusts with the mouse or keyboard.
- **A real Wii Remote together with other devices**: it does the buttons, motion and pointer while a gamepad or the keyboard
  does the Nunchuk stick.

## AI usage

AI coding tools are used during development of this project. Game behaviour is checked against the original game
running in Dolphin.

## Credits

- **[WiiCompiled](https://github.com/patchzyy/wiicompiled)** - the basis of the translator, runtime, aurora fork and
  setup (`launcher/`). GPL-3.0.
- **[aurora](https://github.com/encounter/aurora)** - the GX rendering / windowing backend. MIT.
- **[Dawn](https://dawn.googlesource.com/dawn)** - Google's WebGPU implementation behind aurora's Direct3D, Vulkan,
  Metal and OpenGL backends.
- **[Dolphin Emulator](https://github.com/dolphin-emu/dolphin)** - the reference for Wii hardware behaviour, the RVL SDK
  signature database used to name SDK functions, and the source of the free DSP coefficient ROM bundled with the
  runtime.
- The project setup (repository layout, runtime, tools and setup) was taken from *One Piece: Unlimited Recompilation Episode 2* (https://github.com/One-Piece-Unlimited-Cruise/opuc2-recomp).

Bundled third-party components and their licenses are listed in [`THIRD-PARTY-NOTICES.md`](THIRD-PARTY-NOTICES.md).

## License

A Shadow's Recompilation is free software: you can redistribute it and/or modify it under the terms of the
[GNU General Public License, version 3](LICENSE) as published by the Free Software Foundation.

It is distributed in the hope that it will be useful, but WITHOUT ANY WARRANTY; without even the implied warranty of
MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE. See the GNU General Public License for more details.

Not affiliated with, endorsed by, or associated with Nintendo, Hudson Soft or Konami. Lost in Shadow is a trademark of
its respective owners. No game code, assets or other intellectual property of those companies is contained in,
distributed with, or obtainable through this project.
