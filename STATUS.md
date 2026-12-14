# Lost in Shadow Recomp: status

The hand-off between sessions. Read this first; update it last. One iteration of the loop is described in
[LOOP.md](LOOP.md). Measured numbers live in the metrics block below (rewritten by `node programs/Recomp/tools/status.mjs`).

**Baseline (2026-12-14, version 0.1.0).** The recompilation targets Lost in Shadow (PAL `SDWP18`, "A Shadow's
Tale", project `projects/lis/`). The repository was set up from a finished WiiCompiled-based recompilation of another
Wii game (README.md, Credits): translator, RVL SDK / IOS HLE runtime, aurora fork, setup (`LisRecomp.Setup.*`), CMake
target `lis_recomp` → `lis-recomp.exe`. Everything specific to the other game was removed. The runtime's HLE
registrations were reset to their upstream MKWii addresses (every site is `LIS_UNBOUND` / `LIS_TODO` until the M0
rebind), and values not measured on SDWP18 yet are marked `LIS_TODO`. Nothing has been translated or run yet.

<!-- metrics:begin (tools/status.mjs) -->
```json
{
  "measured": null,
  "executables": []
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

## Milestones

Status is `done`, `partial` or `open`. *Date* is the day the status was last confirmed.

| # | Milestone | Status | Date | Done | Open | Code / evidence |
|---|---|---|---|---|---|---|
| M0 | Project inputs: Ghidra project `lost_in_shadow` (program `main.dol`), function map, Dolphin signature matches, rebind of the runtime's SDK addresses | open | 2026-12-14 | `projects/lis/recomp.yml` (hash, entry, sections, SDA bases) | `ghidra_functions.txt`, `dsy_matches.txt`, `map_config.json` (sdkRange, fixed boot symbols), `MAP.txt`, `sdk_names.tsv`, `rebind_overrides.tsv`, `rebind_report.md`; `check-bindings.mjs` exit 0 | `tools/build.ps1 -Stage map`, `-Stage rebind`, `tools/check-bindings.mjs` |
| M1 | Whole `main.dol` translates to C++ with unsupported instructions disallowed | open | 2026-12-14 | none | "Translation completed" in `build/logs/translate.log` | `tools/build.ps1 -Stage translate` |
| M2 | Native build links `build/native/lis-recomp.exe` | open | 2026-12-14 | none | 0 compile errors, link succeeds | `tools/build.ps1 -Stage configure`, `-Stage compile` |
| M3 | Boots to the first screen: OSInit, IOS, SYSCONF, DVD; reaches `main` | open | 2026-12-14 | none | `LIS_TODO` boot facts (MEM1 arena lo, IOS56 revision, `.ctors`, `NAND_currentDir`); `[lis] milestone` markers in a game HLE file | `runtime/src/system_bridge.cpp`, `runtime/include/guest_abi/guest_region.h` |
| M4 | REL loading: the 34 modules in `files/dll` | open | 2026-12-14 | none | translate the RELs ahead of time (relocated to fixed addresses or position-independent), runtime `OSLink` / `OSUnlink` HLE that binds a loaded module to its translated code, module ids and import tables | translator, `runtime/src/hle/os/` |
| M5 | Graphics: GX/VI through aurora, frames match Dolphin | open | 2026-12-14 | none | first presented frame, health and safety / logo screens, title | `runtime/src/hle/gx/`, `runtime/src/hle/vi.cpp`, `programs/DolphinHarness` |
| M6 | Input: the game's controls (Wii Remote, KPAD/WPAD) from keyboard, mouse and gamepad | open | 2026-12-14 | real Wii Remote pass-through (inherited) | measure the game's input path; write a virtual Wii Remote; define the controls | `runtime/src/hle/lis/` (to be written) |
| M7 | Saves: NAND as a host folder, save create / load | open | 2026-12-14 | NAND-as-folder HLE (inherited, unbound) | save files of SDWP18, banner, create / load round trip | `runtime/src/hle/storage/` |
| M8 | Audio: AX mixing, nw4r snd, `kage_Snd.brsar` and streams | open | 2026-12-14 | AX mixer (inherited, unbound) | sound archive and stream playback | `runtime/src/hle/audio/` |
| M9 | Movies: THP playback (`files/movie/*.thp`) | open | 2026-12-14 | none | THP decode and A/V sync | runtime HLE / translated THP library |
| M10 | Full playthrough parity with Dolphin | open | 2026-12-14 | none | every stage, menus, saves | `programs/DolphinHarness` |

## Current blocker

**M0: no function map.** `projects/lis/` has only `recomp.yml`. Next:

1. Import `main.dol` into the Ghidra project `lost_in_shadow` (DOL loader, auto-analysis) and export its function
   list as `projects/lis/ghidra_functions.txt` (format read by `tools/dsy-match.mjs` / `build-function-map.mjs`).
2. Run Dolphin's signature database (`data/totaldb.dsy`, or `LIS_DOLPHIN_DSY`) over it
   (`tools/build.ps1 -Stage map` runs `dsy-match.mjs`, then `build-function-map.mjs`).
3. Write `projects/lis/map_config.json`: `title`, `sdkRange` (first and last RVL SDK function of SDWP18, measured in
   Ghidra), `fixed` boot symbols (`80004050` `__start`, `__init_registers`, `__init_data`, `memcpy`, `__fill_mem`,
   each confirmed in Ghidra). `build-function-map.mjs` refuses to run without it.
4. `tools/build.ps1 -Stage rebind`, then resolve the open rows of `rebind_report.md` library by library
   (`rebind_overrides.tsv`, each row citing the game's instruction) until `check-bindings.mjs` exits 0.

## Known gaps from the setup

- **Runtime HLE is unbound.** All 354 upstream HLE registrations are `LIS_UNBOUND` and 117 distinct address uses are
  `LIS_TODO` (`node tools/rebind-runtime.mjs . --project lis --dry-run` with a map). M0 rebinds them.
- **Boot facts not measured** (`LIS_TODO` in the code): MEM1 arena lo (`guest_region.h` kFacts, 0 now), the IOS56
  revision word (`system_bridge.cpp`), whether `__init_cpp` walks `.ctors` (data2 0x802FE280), the SDK's
  `NAND_currentDir` address (`nand_internal.h`, 0 now), the SC status pump target (`sc.cpp`).
- **No game HLE yet.** The previous game's engine hooks (virtual Wii Remote, engine coroutines on host fibers, boot
  milestone markers, NAND / VI / GX / sound hooks) were removed with it; `runtime/src/hle/lis/` does not exist yet.
  `tools/status.mjs` already looks for `[lis] milestone <name>` lines (main, disc-read, rel-link, first-draw, frame).
- **No product icon source.** `tools/make-icon.mjs` and the setup's `ProductIcon` build without an icon until an
  SDWP18 icon source is chosen (`opening.bnr` holds the channel icon in U8 archives).
- **REL support** does not exist in the translator or the runtime (M4). Measured in Dolphin (vault
  `entities/rel-modules`): every module has id 1, the game links one at a time and unlinks it (epilog) before the next,
  and the load address varies by module (boot: `strapdll.rel` at `0x806EFA80`; title: `lytTitledll.rel` at
  `0x806EFA40`), so one address-to-function table for all RELs would collide. Upstream WiiCompiled supports a single
  REL pre-relocated at a fixed address (`translator/src/Translator.Core/Parsing/Rel/RelFile.cs`, `inputs.rel` in
  `recomp.yml`) with the game's own loader still running; port its parser and relocator, then add per-module tables
  at pinned bases that the runtime activates on link and drops on unlink, with the game's prologs/epilogs translated.
- **Release toolchain.** The Linux portable toolchain (`launcher/prepare-portable-tools.sh`) downloads a slim LLVM
  from a release of this repository (`LIS_SLIM_LLVM_REPOSITORY` / `$GITHUB_REPOSITORY`); none is published yet: push a
  `toolchain-*` tag (`.github/workflows/toolchain.yml`) and refresh the SHA-256 pins, or set `LIS_SLIM_LLVM_ARCHIVE`.

## Temporary debug edits

None.
