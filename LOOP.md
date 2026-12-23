# A Shadow's Recompilation: one loop iteration

The recompilation is driven by repeated iterations of this protocol, by the main session (`/loop` with this
file as the prompt, or a Ralph loop) and by `lis-recomp` worker agents for scoped sub-tasks. Each iteration
fixes one problem or finishes one planned change. It never ends without updating STATUS.md. Every milestone is done and the
game runs as intended throughout, so the loop now serves bug reports and new work.

The game is Lost in Shadow (Wii PAL `SDWP18`, "A Shadow's Tale"); its inputs are in `projects/lis/` (the US and
Japanese releases are `projects/lis-us-rev1` and `projects/lis-jp`, STATUS.md "Releases") and every tool
defaults to that project (`build.ps1 -Project`, `--project` on the node tools, `LIS_PROJECT`). The workspace root is
`E:\reverse_engineering\games\lost_in_shadow`, the knowledge vault is its `wiki/` folder. The game's code is read in the
Ghidra project `lost_in_shadow` (program `main.dol`; the 34 REL modules of `files/dll/` are added there one by one when an iteration needs one,
rebased to the load address that run showed).
The runtime came from a recompilation of another game: comments marked "previous target" and every value marked
`LIS_TODO` are leads at most, never evidence for SDWP18 until confirmed in Ghidra or Dolphin.

## Starting the loop

In a Claude Code session in the workspace. Ghidra does not have to be running: when `list_instances` has no
`lost_in_shadow`, the session (or the worker that needs Ghidra) starts it on the project as
`.claude/ghidra-mcp/project.md` "Starting Ghidra" says, and imports a REL module only once an iteration needs its code.

```text
/loop Run one iteration of programs/Recomp/LOOP.md for A Shadow's Recompilation.
```

`/loop` without an interval lets each iteration pace the next one. A Ralph loop (`/ralph-loop`) with the same
prompt works too. Cloud routines cannot reach Ghidra, Dolphin or the disc dump, so the loop runs locally.

## Tools

| Command | What it proves |
|---|---|
| `node programs/Recomp/tools/status.mjs` | metrics block in STATUS.md (map, rebind, translate, compile, last run) |
| `powershell -File programs/Recomp/tools/build.ps1 [-Stage map\|rebind\|translate\|configure\|compile]` | pipeline; logs in `build/logs/` |
| `powershell -File programs/Recomp/tools/run.ps1 -Seconds 20 [-Headless]` | bounded run; `build/logs/run.log` |
| `node programs/Recomp/tools/check-bindings.mjs [--list]` | every HLE binding sits on a function start whose SDWP18 name matches the MKWii symbol, or on a cited override; no address bound twice |
| `node programs/Recomp/tools/dsy-match.mjs` / `build-function-map.mjs` | Dolphin signature matches and the function map (run through `build.ps1 -Stage map`) |

The runtime's SDK knowledge comes from the MKWii reference: `projects/mkwii-reference/MAP.txt` is the upstream
symbol map, and `tools/rebind-runtime.mjs` maps each upstream MKWii address to the SDWP18 address of the same SDK
symbol. A crash naming a guest address `0xF0xxxxxx` is a `LIS_TODO` poison: the runtime used an MKWii address
`0x80xxxxxx` that has no SDWP18 counterpart yet (`projects/lis/rebind_report.md`). A registration written as
`LIS_UNBOUND(...)` compiles to nothing, so the game's translated SDK code runs in its place.

The Dolphin harness in `programs/DolphinHarness` runs the same moment of the original game for comparison (RAM, GX
state, screenshots).

## Iteration

1. **Orient.** `node programs/Recomp/tools/status.mjs` and read `programs/Recomp/STATUS.md`
   (current blocker, next steps, temporary debug edits).
2. **Pick one target**: the current blocker, else the first open next step. Register it in the open-points ledger
   (`node .claude/hooks/lis-loop.mjs add "<target>" --test "<check that fails today>"`).
3. **Reproduce.** Run the cheapest check that shows the failure today: a build stage
   (`powershell -File programs/Recomp/tools/build.ps1 -Stage <stage>`), a run (`tools/run.ps1`), or a translator
   test. Keep the failing output in `build/logs/`.
4. **Read before guessing.** For runtime behaviour, read the game's code in Ghidra (project `lost_in_shadow`,
   through the `ghidra-mcp:ghidra-agent-mcp` agent) and the upstream (MKWii) HLE it replaces. When the recomp and the
   game disagree, run the same moment in Dolphin (`programs/DolphinHarness`) and compare RAM.
5. **Fix the cause in the right layer**, never in `generated/`:
   - wrong/missing function start → `projects/lis/MAP.txt` inputs (Ghidra export `ghidra_functions.txt`,
     `sdk_names.tsv`, `map_config.json`)
   - MKWii address with no SDWP18 match → `projects/lis/rebind_overrides.tsv` + `build.ps1 -Stage rebind`
   - game-specific SDK/engine behaviour → game HLE in `runtime/src/hle/lis/`
   - REL loading or linking → the translator's REL path and the `OSLink` HLE (milestone M4)
   - wrong lifted instruction → translator + a translator test
6. **Prove it.** Rerun the failing check; it passes now. After any rebind change, `check-bindings.mjs` must exit 0.
   Mark the ledger point done with the command and result, then spawn `lis-verifier` with the id.
7. **Record.**
   - `node programs/Recomp/tools/status.mjs` (metrics block), then edit STATUS.md: milestone state, new current
     blocker, next steps, temporary debug edits.
   - New game facts (SDK globals, addresses, struct offsets, REL module ids) go into the vault page that owns the
     subsystem (for example `entities/main-dol-layout`) and are synced as the workspace CLAUDE.md requires.

## Parallel work for workers

Hand `lis-recomp` agents work that does not touch the same files:

- **rebind batch**: resolve up to 20 TODO addresses from one library section of `projects/lis/rebind_report.md`
  ("Open rows per library": OS, VI, DVD, GX, AX/DSP/AI, NAND/ISFS/IOS, SC, EXI/SI/PAD, WPAD/KPAD/BT) by reading
  the game's SDK functions in Ghidra (project `lost_in_shadow`); output rows for `projects/lis/rebind_overrides.tsv`.
- **SDK naming batch**: name ambiguous Dolphin matches (`projects/lis/dsy_matches.txt`) in one SDK library
  range; output rows for `projects/lis/sdk_names.tsv`.
- **REL survey**: for a group of `files/dll/*.rel` modules, record module id, sections, imports and relocation
  types in the vault (input for M4).
- **HLE module**: write or port one game HLE module (virtual Wii Remote, NAND paths, OSLink) behind a switch.

Only the main session edits STATUS.md, runs the full build and merges worker output.
