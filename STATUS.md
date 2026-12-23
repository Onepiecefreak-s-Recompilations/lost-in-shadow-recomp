# A Shadow's Recompilation: status

The hand-off between sessions. Read this first; update it last. One iteration of the loop is described in
[LOOP.md](LOOP.md). Measured numbers live in the metrics block below (rewritten by `node programs/Recomp/tools/status.mjs`).

**Baseline (2026-12-14, version 0.1.0).** The recompilation targets Lost in Shadow (PAL `SDWP18`, "A Shadow's
Tale", project `projects/lis/`). The repository was set up from a finished WiiCompiled-based recompilation of another
Wii game (README.md, Credits): translator, RVL SDK / IOS HLE runtime, aurora fork, setup (`LisRecomp.Setup.*`), CMake
target `lis_recomp` → `lis-recomp.exe`. Everything specific to the other game was removed. The runtime's HLE
registrations were reset to their upstream MKWii addresses (every site is `LIS_UNBOUND` / `LIS_TODO` until the M0
rebind), and values not measured on SDWP18 yet are marked `LIS_TODO`. Nothing has been translated or run yet.

**Fixes and tools shared between the recompilations (2026-12-23).** The `GXSetDrawDone` HLE yields once per frame to ready threads of
the same priority (`LIS_HLE_FRAME_YIELD=0` turns it off). The DVD poll wrappers restore r3 / lr after a delivered callback, so
`DVDGetCommandBlockStatus` asks about the caller's block again. A joined texture copy reads back as the game's own copy (aurora
readback test green). New: `LIS_TRACE_NATIVE=1` (hottest native call sites per second), `LIS_TRACE_TEX=1` lines for texture
copies, `tools/dol-match.mjs`; `tools/build-function-map.mjs` also finds runs of `li; b` thunks (none in SDWP18) and is now the
same file in all Wii recompilations. `AIStopDMA` was not ported: SDWP18 does not contain it.

<!-- metrics:begin (tools/status.mjs) -->
```json
{
  "measured": "2026-12-18T19:49:38.282Z",
  "mapStarts": 8421,
  "mapNamed": 1316,
  "mapSdkNamed": 723,
  "rebindMappedDistinct": 422,
  "rebindUnbound": 41,
  "rebindTodoDistinct": 0,
  "translatedFunctions": 9058,
  "translateOk": true,
  "compileErrors": 0,
  "compileLastLine": "ninja: no work to do.",
  "executables": [
    "lis-recomp.exe"
  ],
  "runMilestones": [
    "M3 guest code ran OSInit",
    "M4 first REL module linked"
  ],
  "runFatal": null
}
```
<!-- metrics:end -->

## Facts measured from the disc

| Fact | Value | Source |
|---|---|---|
| Game id / name | `SDWP18`, "A Shadow's Tale" | `sys/boot.bin` 0x00 / 0x20 |
| Title id, IOS | 00010000-53445750, IOS56 (system version 0x0000000100000038) | `tmd.bin` 0x18C / 0x184 |
| `main.dol` | 4,090,272 bytes, SHA-256 `7ec2cc886b5501c1c909c4414060ad0e38aa8058230809bdab497252cd42848c`, entry `0x80004050` | DOL header |
| Sections | text0 0x80004000+0x2720, text1 0x80006940+0x2F7940, data0-7 (see `projects/lis/recomp.yml`), bss 0x803E3C00+0x23B360 (to 0x8061EF60) | DOL header |
| Registers | r1 0x8062EF60, r2 0x80623560, r13 0x8061EEE0 | `__init_registers` 80004284 / 8000428C / 80004294 |
| RVL SDK | "Dec 11 2009 (0x4302_145)" for OS, DVD, VI, AI, DSP, GX, EXI, SI, THP, AX, ENC, WPAD, KPAD, SC, NAND; HBM Dec 10 2009; NW4R linked | version banners in `main.dol` |
| REL modules | 34 in `files/dll/*.rel` (REL v3, e.g. `bootdll.rel` module id 1), names in `.str` files (`c:\kage\program\prog\DLLS\bootdll\bootdll.elf`) | `files/dll/` |
| Files | `files/data/` (408 stage packs, `A01S01P00.bin`...), `mess/messdata_{eng,fra,ger,ita,spa,jpn}.bin`, `movie/*.thp`, `sound/kage_Snd.brsar` + streams, `snddemo/`, `hbm/HomeButton2|3`, `opening.bnr` | `files/` |
| UPDATE partition | game id RELSAB, 320-byte stub `main.dol`; not used | disc |

## Releases

One runtime serves three discs. The runtime names PAL addresses; the other releases map them (`address_map.tsv`, written
by `tools/release-port.mjs`, applied by the translator and `GuestRegion`). Build and run one with `-Project <name>`; the
releases share `generated/` and `build/native`, so the last one built is the one that runs.

| Project | Disc | Bindings | Checked (2026-12-23, scripted runs) |
|---|---|---|---|
| `lis` | PAL `SDWP18` | 331 / 331 | title, load, first stage at 30 FPS |
| `lis-us-rev1` | NTSC-U `SDWE18` disc revision 1 | 331 / 331 | title, new game to the opening movie, load, first stage, pause menu |
| `lis-jp` | NTSC-J `SDWJ18` | 331 / 331 | the same in Japanese (console language Japanese): title, load, first stage |

- A new release has no Ghidra program: `tools/find-functions.mjs --project <name> --canonical lis` derives its function list
  from the DOL. The runtime names no address inside a REL module, so the RELs need no address map; each release links its own.
- The runtime's PC prompts cover the US title pack (`lyt_title_us`), the Japanese one (`lyt_title`) and the Japanese texts.
- A native SDWP18 address in a shared runtime file is written `MKW_GADDR(ADDR /*lis*/)`; `rebind-runtime.mjs` leaves it alone.
- Not played past the first stage on any release. US revision 0 has no dump here.

## Milestones

Status is `done`, `partial` or `open`. *Date* is the day the status was last confirmed.

| # | Milestone | Status | Date | Done | Open | Code / evidence |
|---|---|---|---|---|---|---|
| M0 | Project inputs: Ghidra project `lost_in_shadow` (program `main.dol`), function map, Dolphin signature matches, rebind of the runtime's SDK addresses | done | 2026-12-16 | `ghidra_functions.txt` (6,777); `map_config.json` (SDK ranges `8011E520`–`801B4E30`, `802E60F0`–`802FCC18`; 19 fixed boot symbols); `MAP.txt` (8,217 starts after the 2026-12-16 map fixes, 1,239 named; `map_config.json` `exclude` drops the .init string at `80004744`); `sdk_names.tsv` (425 rows) and `rebind_overrides.tsv` (402 rows), each citing the SDWP18 instruction; rebind: 421 distinct addresses mapped, 0 `LIS_TODO`, 42 registrations unbound (functions not linked in SDWP18, MKWii jump-table pieces); `check-bindings.mjs` 313/313 | none for M0 (follow-ups under Current blocker) | Done when `rebind_report.md` has 0 TODO rows (`build/logs/rebind.log` `todoDistinct` 0) and `tools/check-bindings.mjs` exits 0; `tools/build.ps1 -Stage map`, `-Stage rebind` |
| M1 | Whole `main.dol` translates to C++ with unsupported instructions disallowed | done | 2026-12-16 | `tools/build.ps1 -Stage translate` exit 0: 8,390 functions (3,368 reached by the call-graph walk, 5,022 from the map), "Translation completed" in `build/logs/translate.log`, no skipped entry; `generated/data_sections_init.cpp`, 72 build shards (7,673 active base functions) | none | `tools/build.ps1 -Stage translate`; `allow_unsupported_instructions: false` in `projects/lis/recomp.yml` |
| M2 | Native build links `build/native/lis-recomp.exe` | done | 2026-12-16 | `tools/build.ps1 -Stage configure` exit 0 (CMake + Ninja, LLVM-MinGW; no product icon yet), `-Stage compile` exit 0: `build/native/lis-recomp.exe` (43 MB), 0 errors and 0 warnings in `build/logs/compile.log` | none | `tools/build.ps1 -Stage configure`, `-Stage compile` |
| M3 | Boots to the first screen: OSInit, IOS, SYSCONF, DVD; reaches `main` | done | 2026-12-16 | `tools/run.ps1 -Seconds 55 -Shot`: OSInit (MEM1 arena `0x8062ef60` as retail), DVD, VI, GX, AX, NW4R, SYSCONF, Bluetooth stack up (`GKI_delay` bound), `PadInit`, HuPrc processes (`hle/lis/huprc.cpp`), the wrist-strap screen, then the title screen "Press any button" at 50 FPS; no fatal stop | IOS56 revision word still unmeasured (OSInit accepts the current value) | `runtime/src/hle/lis/huprc.cpp`, `build/logs/run.log`, `build/logs/run.png` |
| M4 | REL loading: the 34 modules in `files/dll` | done | 2026-12-16 | `Translator.Cli rel-link` (`RelLinker.cs`, a byte-identical port of the former `tools/rel-link.mjs`, 2026-12-19) links all 34 REL v3 modules at pinned bases in the REL region `0x81800000`+4 MiB (`runtime/include/guest_abi/rel_region.h`); `build-function-map.mjs` seeds their entries; the translator reads `inputs.rel_layout` (9,058 functions); `hle/lis/rel.cpp` wraps OSLink `80126150` / OSUnlink `801263A0`. At run time strapDll links at `806efa80`/`80942160` and lytTitledll at `806efa40`/`806e80e0` (the retail addresses), both report "relocation matches rel-link", their prologs and strapDll's epilog run and OSUnlink releases it. The installed setup links the user's own `files/dll` in `LocalBuild.ps1` / `local-build.sh` (step `link-rel`); the module table is compiled per installation (`runtime/game/rel_modules.cpp`), never into the precompiled runtime | the other 32 modules are translated but not exercised yet | `translator/src/Translator.Core/Parsing/Rel/RelLinker.cs`, `RelLayout.cs`, `runtime/src/hle/lis/rel.cpp`, `runtime/game/rel_modules.cpp` |
| M5 | Graphics: GX/VI through aurora, frames match Dolphin | done | 2026-12-18 | menus 50 FPS; first stage 25 FPS (retail: 2 retraces per frame) with bloom and projected shadows matching Dolphin (stage frame mean RGB 191,220,121 vs retail 185,213,113) | compare more scenes with Dolphin; PAL60 choice | `runtime/src/hle/gx/`, `runtime/src/hle/vi.cpp`, `programs/DolphinHarness` |
| M6 | Input: the game's controls (Wii Remote, KPAD/WPAD) from keyboard, mouse and gamepad | done | 2026-12-18 | virtual Wii Remote + Nunchuk at the KPAD layer, modeled on One Piece Unlimited Cruise's (`hle/lis/wiimote_lis.cpp`: KPADRead `801745C0`, WPADProbe `8015D370`, WPADGetInfo `8015D690`, WPADGetInfoAsync `8015D760`; keyboard, mouse pointer, SDL gamepad, `LIS_INPUT_SCRIPT`); real Wii Remote pass-through when switched on in the settings. On the first stage the stick walks, A jumps and B shows the status HUD, as in retail Dolphin (2026-12-16); the fairy follows the pointer (script `PX=`/`PY=` or the mouse, 2026-12-17); the mouse maps onto the game's pointer-to-screen transform (16:9 x ×80/99, `Cursor::UpdatePointer` `800765E0`) inside the picture rect, so the cursor sits under the mouse up to the edges (script `MX=`/`MY=`, 2026-12-20) ; the PC keyboard + mouse scheme approved 2026-12-20 (`docs/pc-controls-proposal.md`) maps keys per scene (boot, title, menus, in game, message windows, pause main page / sub-pages), read from the current overlay, the HuPrc process list and `g_MsgWinActive`; the game's button prompts (tutorial / gimmick pictures, stick prompts, the title's "Press any button", control sentences in the message banks) are swapped for keyboard / mouse ones as the packs are decoded (`hle/lis/pc_prompts.cpp`, art from `tools/pc_prompts`, 2026-12-20) | later-stage actions (sword, Z) not yet played through; the game reads no accelerometer gesture | `runtime/src/hle/lis/wiimote_lis.cpp` |
| M7 | Saves: NAND as a host folder, save create / load | done | 2026-12-16 | a new game writes `banner.bin` + `usr0.dat` to `UserData/nand/title/00010000/53445750/data`; the next run lists and loads it (DLL 18 -> 2); retail Dolphin loads the recomp save and the recomp loads the retail save; a save made under one console language is rebannered under another: `NANDMove` now replaces an existing `banner.bin` (French / German / Italian / Spanish consoles stalled at the save check before, 2026-12-20) | saving later in the game (checkpoints) not exercised yet | `runtime/src/hle/storage/` |
| M8 | Audio: AX mixing, nw4r snd, `kage_Snd.brsar` and streams | done | 2026-12-17 | title BGM + wind ambience sample-identical to the Dolphin DSP dump; `SE_TTL_START` 0.998; first stage 0.994–0.996 over 30 s (`LIS_AUDIO_DUMP`; verifier: 0.9936–0.9950) | stage residual at −42 dBFS (probably the game-side reverb, unconfirmed); later stages and the Wii Remote speaker not checked | `runtime/src/hle/audio/`, `runtime/src/audio_backend.cpp` |
| M9 | Movies: THP playback (`files/movie/*.thp`) | done | 2026-12-18 | the opening movie (`movieDll`, DLL 21, after the 30 s title timeout) plays at 50 FPS through the translated THP library with audio sample-identical to the Dolphin harness DSP dump (1.0000 in 1.5 s windows over 60 s, constant lag); `+` skips it | frame-exact A/V offset (P27, needs the THP player's frame counters); the other movies (`ed1`, `ed2`, `tanjo`, `chojosen`) not reached yet | runtime HLE / translated THP library |
| M10 | Full playthrough parity with Dolphin | done | 2026-12-18 | first stage from the well to the crane matches retail Dolphin with the same scripted walk (route, prompts, HUD, shadows; P28), and so does the crane's search + move tutorial (P30) | the search tutorial and the rest of the first stage; every later stage | `programs/DolphinHarness` |

## Current blocker

**M6/M5 follow-ups.** With scripted input (`tools/run.ps1`, `-FreshSave` for a new game, plus `LIS_INPUT_SCRIPT`)
the game boots, creates or loads a save and plays the first stage ("Well Yard"); its image (bloom, projected shadows),
the basic controls and the save files match retail Dolphin. Next:

1. M10: continue past the crane (P31, blocked: scripted drags do not solve the puzzle; a retail `usr0.dat` from later
   in the game would let the recomp load later stages directly, since saves are compatible both ways). The search + move tutorial matches retail (P30); the
   Dolphin harness now drives the IR pointer (`hc.mjs pointer x= y=`), so pointer puzzles can be compared.
2. M6: play later-stage actions (sword, Z) with the PC scheme; no accelerometer gesture is read by the game. The fairy follows the pointer (P22).
3. M5: compare more scenes with Dolphin (`programs/DolphinHarness`; `hc.mjs dshot`).
4. M8 follow-up: the stage audio's steady −42 dBFS residual against Dolphin (stage reverb?); the Wii Remote speaker. M10: the rest of the game.
5. The IOS56 revision word in `system_bridge.cpp` is still unmeasured.

M8 checked (2026-12-17, P23): audio. `LIS_AUDIO_DUMP=<path>` (ported from OPUA) writes the mixed output as raw
32 kHz stereo S16LE. Against the Dolphin harness DSP dump the title BGM and wind ambience are sample-identical, the
start sound correlates 0.998, and the first stage 0.994–0.996 with a steady −42 dBFS residual. The harness's MINUS
keep-alive (every 60 s) presses "any button" on the title screen; clear it for audio captures.

M7 checked (2026-12-16, P21): saves round-trip. A run without `-FreshSave` lists the record ("Well Yard", 5.00g,
00:01:54) and "Load Record" goes from `lytUserDatadll` straight to `GameMainDll`. The recomp's `usr0.dat` and a retail
Dolphin save of the same moment differ only in 15 time/run bytes (`banner.bin` identical), and each game loads the
other's file. No code change was needed: the inherited NAND-as-folder HLE handles the game's saves.

Fixed (2026-12-16, P20): **projected shadows were missing** (the boy's shadow, wall / truss / fence shadows). The game
renders a 640×640 RGB565 shadow map as two 640×320 EFB copies into adjacent memory (`Hu3D::ShadowPass` `80020370`:
`texBuf + N*N`, then `texBuf`) and samples it as one 640×640 texture at `texBuf` through extra TEV stages in every G3D
receiver material (`NW3D::MatShadowSet` `8010CC00`). Aurora resolves an EFB-copy texture by its base address, so only
the top-half copy was bound. Aurora now stitches adjacent copies: when a copy lies directly above or below another copy
of the same width and format made in the same frame, `copy_tex` (`lib/dolphin/gx/GXFrameBuffer.cpp`) also resolves a
combined copy texture at the upper address and the encoder copies both parts into it after the resolve
(`gfx::StitchCopy`, `RenderPass::stitchCopies`, `lib/gfx/encoding.cpp`). M6: the stick, A and B behave as in retail.
Open (low risk): `FUN_8002a440` copies two 640×480 RGB565 buffers from separate HuMem allocations; they would be
stitched wrongly only if the heap placed them back to back.

Fixed (2026-12-16, P18): **the stage bloom was about 2x too strong.** `Hu3DFx::BloomExec` (`8002DF50`) masks its glow
with EFB alpha, which the stage's G3D materials write as constant dst alpha 126 / 63 behind a BP mask that keeps the
previous alpha-update bit. Before them, the shadow-pass draw `0x80063DC0` saves the bit with `GXGetAlphaUpdate`
(`80145FD0`, inlined; it reads the SDK's `__GXData+0x220` shadow), turns alpha writes off and restores the saved value.
The native GX pixel HLEs never updated that guest shadow, so the save read 0 and alpha writes stayed off: the EFB kept
255 / 0 where retail holds 125 / 60. `hle/gx/gx_pixel.cpp` now mirrors cmode0 (blend, dither, colour / alpha update)
and cmode1 (dst alpha) into `__GXData` on the game thread, and `GX__Init` seeds the SDK defaults. The 25 FPS on the stage
is retail behaviour (`GameMainDll` sets `HuSys_RetraceWait` 2; retail Dolphin swaps XFBs 30 times a second at 60 Hz).
Open: other GX HLE setters (TEV, Z mode, cull, ...) do not mirror their `__GXData` fields either; any other inlined
getter would read stale values.

Fixed (2026-12-16, P17): **DVD completions are deferred.** The runtime's async read HLEs (DVDReadAsyncPrio `8012FEB0`,
DVDReadAbsAsyncPrio `80134140`) ran the read callback inside the call. The game's async pack loader
(`HuData::DirReadAsync` `8000A340`) stores its buffer pointer only after the call returns and issues each next
0x20000-byte chunk from the callback (`8000A0B0`), so chunks 2+ of `data/player.bin` went to a stale pointer (guest
0x00020000 / 0x00040000) and the player models decoded with Z_BUF_ERROR ("NW3DModelCreateName Error.Not a Model.").
`storage/dvd.cpp` now queues completions (block BUSY until delivered) and delivers them from DVDGetDriveStatus
(`801343E0`), DVDGetCommandBlockStatus (`80134310`) and once per VI retrace; DVDCancel / DVDCancelAsync cancel a
queued read with -3 (`hle/lis/dvd_lis.cpp`). Open: drained callbacks run on the persistent register file, not on the
isolated context a deferred retrace passes (`guest_interrupt_context.h`), as the immediate callbacks did before.

Fixed on the way to the title screen (2026-12-16):
- **HuPrc processes:** `objman::Main`, which starts every overlay, and all module processes are Hudson HuPrc coroutines
  switched with `gcsetjmp` / `gclongjmp` onto their own guest stacks. `hle/lis/huprc.cpp` ports `HuPrc::Call`
  natively and runs each process on a host fiber
  (`Fiber::GuestFiberManager::SwitchToEngineCoroutine`), with HLE for VSleep / Sleep / ChildWatch and the scheduler
  side of `gclongjmp` (vault `entities/main-dol-layout`, "HuPrc processes").
- **Bluetooth start-up:** the pad init spins in `GKI_delay(2000)` until the alarm-driven Bluetooth stack is up.
  `GKI_delay` (`8017A810`, a lone `blr`) is now bound to the runtime's HLE, which services the alarms.
- **Translator:** `JumpTableDetector` now follows a register copy of the table base (`mr r4,r3`, SDWP18
  `8011B190`), with a translator test (744 tests pass).
- **REL support (M4)** as in the milestone row.

Fixed on the way (2026-12-16):
- `VIGetScanMode` (`8013AB30`), which `main` calls after VIInit, read VI registers that the runtime does not map. It now
  has an HLE (`hle/vi.cpp`, registered in `hle/lis/vi_lis.cpp`) that answers from the configured VI mode.
- `tools/build-function-map.mjs` never recognised a `stwu r1` prologue: `(cur & 0xFFFF0000) === 0x94210000` is
  always false in JavaScript (signed result). It also treated vtables whose neighbours are function starts as switch
  tables, and ignored zero padding as an entry sign. It now also finds the switch tables code dispatches through
  (`lwzx`/`mtctr`/`bctr`; base resolved by walking back inside the Ghidra function that holds the `bctr`, size
  from the `cmplwi` on the index register; 3,639 table words) and never seeds their case labels, which the old
  `prev === bctr` rule did for case 0 (e.g. `80013EC0`). The code-constant pass now iterates to a fixpoint (callback
  `8018E994`). The map has 8,217 starts (was 7,793) and the translator emits 8,390 functions. The vtable at `803CC494` (target `80222620`, an indirect call from the HBM code)
  was the first `missing_target`.
- `programs/Recomp/data/dolphin-user` links the workspace Dolphin profile, so `run.ps1` seeds the NAND SYSCONF.
- Known map defect, harmless: `801D0EB0` is a false start inside `801D0DC0`, seeded from a stray data word at `803B493C`.
  The isolated-word path of the data-pointer pass accepts any `b` before the target; it should require that `b` to
  leave the owning function, as the run path does.
- LiS-native registrations go in `runtime/src/hle/lis/`. `tools/rebind-runtime.mjs` rewrites any other registration
  without a `/*mkw:*/` marker as if it held an MKWii address.

Follow-ups found during the M0 rebind (not blocking M1):

- **GXSetDrawDone `80141D20` / GXWaitDrawDone `80141DD0`** (M5): done 2026-12-17 (P24). `hle/lis/gx_lis.cpp`
  `GXSetDrawDone_LiS` drains GX, sets FinishFlag (`8061AE20`) through the finish-handler HLE and calls the draw-done
  callback (`8061AE24`), as OPUC/OPUA do, so the translated GXWaitDrawDone returns. Not called on the title, menus or
  first stage (probe: 0 calls), so the HLE is so far untested in play.
- **AX DSP task callbacks** `80151090`/`80151100`/`80151110` are map starts now (`sdk_names.tsv`). The runtime
  calls only the resume callback (`+0x2C`). Check `__DSPHandler` if translated code calls the others.
- **OSResetSystem `80127DD0`** is an "obsoleted" panic stub in SDWP18 that the runtime HLE now replaces (reset instead
  of panic). `__check_pad3` (`80004000`) branches to it.
- **VI frame buffer:** `8013A900` returns CurrBufAddr (`8061ACE8`), i.e. VIGetCurrentFrameBuffer; the runtime's
  MKWii slot was bound to it by position. If the HLE needs the pending buffer, use NextBufAddr `8061ACEC`.
- **PAL60:** SDWP18 does not link SCGetEuRgb60Mode; how the game picks 50/60 Hz is not known yet (M5).
- **ISFS_OpenLib order** differs from the HLE: SDWP18 opens "/dev/fs" first, then calls IPCSetBufferLo, then
  iosCreateHeap. This is harmless as long as the HLE leaves the same globals behind.
- **Unbound for lack of an SDWP18 counterpart:** nw4r::snd::SoundPlayer::SetVolume (not found yet), OS::IsTitleInstalled /
  CheckInstall, GKI_delay (BT stack). The other `LIS_UNBOUND` registrations (41 in all, 2026-12-17) are listed in `rebind_report.md`.

## Known gaps from the setup

- **Runtime HLE is bound** (2026-12-16; 422 distinct by 2026-12-17): 421 distinct addresses mapped (by name or through `rebind_overrides.tsv`),
  0 `LIS_TODO` address uses, 42 registrations `LIS_UNBOUND` (functions not linked in SDWP18). HLE bodies corrected to
  SDWP18 behaviour: OSCreateThread FP fill, IPCCltInit heap size, DVDInitialized width, NAND safe-open/close flags.
- **Boot facts not measured** (`LIS_TODO` in the code): MEM1 arena lo (`guest_region.h` Facts, 0 for all releases), the IOS56
  revision word (`system_bridge.cpp`), the SC status pump target (`sc.cpp`). (`__init_cpp` walking `_ctors` and
  the NAND current directory `803BC280` are confirmed, 2026-12-16.)
- **Game HLE has started.** `runtime/src/hle/lis/` holds the LiS-native registrations (`vi_lis.cpp`). The previous
  game's engine hooks (virtual Wii Remote, engine coroutines on host fibers, boot milestone markers) were removed
  with it and have no LiS counterpart yet.
  `tools/status.mjs` already looks for `[lis] milestone <name>` lines (main, disc-read, rel-link, first-draw, frame).
- **Product icon (2026-12-19).** `tools/make-icon.mjs` and the setup's `ProductIcon` build the exe icon from
  `files/data/saveicon.bin` entry 1 (save icon frame 0, 48x48 RGB5A3), the frame the game writes into the save's
  `banner.bin` (vault `entities/disc-layout`, "Save data"), as opuc1 does from its save banner TPL.
- **REL support** does not exist in the translator or the runtime (M4). Measured in Dolphin (vault
  `entities/rel-modules`): every module has id 1, the game links one at a time and unlinks it (epilog) before the next,
  and the load address varies by module (boot: `strapdll.rel` at `0x806EFA80`; title: `lytTitledll.rel` at
  `0x806EFA40`), so one address-to-function table for all RELs would collide. Upstream WiiCompiled supports a single
  REL pre-relocated at a fixed address (`translator/src/Translator.Core/Parsing/Rel/RelFile.cs`, `inputs.rel` in
  `recomp.yml`) with the game's own loader still running; port its parser and relocator, then add per-module tables
  at pinned bases that the runtime activates on link and drops on unlink, with the game's prologs/epilogs translated.

## Temporary debug edits

None.
