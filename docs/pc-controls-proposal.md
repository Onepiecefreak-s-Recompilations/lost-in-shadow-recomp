# PC controls (approved 2026-12-20)

Approved by the user on 2026-12-20, with these changes to the proposal: no key for HOME anywhere, Tab dropped
as a pause key, and right click also closes the pause menu. Since 2026-12-23 it is the default layout: everything can be bound
anew on F10 > Controls (`runtime/src/hle/lis/controls.cpp`; the scenes in `wiimote_lis.cpp` `ReadContext`). Game facts: vault `entities/main-dol-layout.md`, "Wii Remote input" / "Inputs by scene".

A key's meaning is decided when it goes down and kept until it is released, so a key held across a scene change
does not change button. The mouse is always the pointer and W/A/S/D always the Nunchuk stick (the menus see the
stick as D-pad directions). Gamepads have a layout of their own (README, Controls). In a message window Esc goes on (Z) like a right click. F10 (settings bar) and Backslash (mute) belong to
the runtime.

## Scenes

The scene is read from guest memory every sample (`ReadContext`):

| Scene | How it is recognised |
|-------|----------------------|
| boot | overlay `0x8061A4F4` is 32 (strap screen) or 21 (movies) |
| title | overlay 17 |
| menu | any other overlay (save data 18, 15, the gaps), or the game-over window in game |
| in game | overlay 2 and none of the below |
| in game, message | `g_MsgWinActive` `0x8061A8A4` set, or the item window (`ItemGetWin::Proc` `800F71F0`) running |
| pause | a `PauseMenu::Proc` `800CC8C0` / `AltProc` `800CD040` process with no child |
| pause sub-page | the same process with a child (items, memories, picture viewer, options, quit Yes / No) |

## Every scene

| Original | PC |
|----------|----|
| HOME | not mapped |
| pointer | mouse position over the picture |

## Boot (strap screen) and movies

| Original | PC |
|----------|----|
| any button but HOME: skip | Enter, Space, Esc, left click, right click; any button of a gamepad (nothing else skips) |

## Title

| Original | PC |
|----------|----|
| any button but HOME: start | Enter, Space, left click |

## Save / load (save data, New Game, Load Record, Difficulty)

| Original | PC |
|----------|----|
| pointer hover: select | mouse |
| D-pad / stick: move between items, page the record list | WASD, arrows, mouse wheel (Up / Down) |
| A: confirm | left click, Enter, Space |
| B: back | right click, Esc, Backspace |
| hold C + A on New Game: bonus weapon 4 | hold Left Shift + confirm |
| hold Z + A on New Game: bonus weapon 5 | hold Left Ctrl + confirm |

## Main game

| Original | PC |
|----------|----|
| Nunchuk stick: walk | WASD |
| A: jump (hold for the full jump) | Space (Enter also sends A) |
| B: use / grab, sword attack | left click, F |
| hold B: fairy search at the pointer | hold left click |
| hold B on a handle + move the pointer: drag | left-drag |
| Z: second grab | right click, Left Ctrl |
| A or Z in a message window: advance | Space, Enter, right click, and left click (A) while a message is open |
| hold D-pad Left / Right: rotation device | Q / E, arrows |
| +: open the pause menu | Esc |
| C, 1, 2, − (no gameplay use found) | Left Shift, 1, 2, − |
| motion | none needed |

## Pause menu

| Original | PC |
|----------|----|
| +: close (main page) | Esc, right click |
| pointer hover: select | mouse |
| stick / D-pad: move the selection, flip memory pages | WASD, arrows, mouse wheel |
| A: choose | left click, Enter, Space |
| B: close a sub-page | right click, Esc, Backspace (Backspace also sends B on the main page) |
| quit Yes / No (A only) | left click, Enter, Space |

## Script tokens for tests

`LIS_INPUT_SCRIPT` also takes `KEY_<SDL scancode name>` (aliases `LSHIFT`, `RSHIFT`, `LCTRL`, `RCTRL`),
`MOUSE_LEFT`, `MOUSE_RIGHT`, `MOUSE_MIDDLE`, `WHEEL_UP` and `WHEEL_DOWN`, which go through the scheme above.
`LIS_TRACE_INPUT=1` logs each scene change and hold word with the time.

## Button prompts

The game's Wii button prompts show the input that is bound now, on the device used last (`runtime/src/hle/lis/pc_prompts.cpp`;
nothing changes while real Wii Remotes are switched on, with "Wii (original pictures)" on the Controls page, or with
`LIS_PC_PROMPTS=0`). The pictures come from the icon sheet (`tools/button-icons/gen.cs`), the title line and the sentences from
`tools/pc_prompts` (`py -3 tools/pc_prompts/gen.py` rewrites `runtime/src/hle/lis/pc_prompts.inc`):

| Game prompt | Shown |
|-------------|-------|
| A / B / Z / C / + / − / 1 / 2 (tutorial / gimmick picture) | the input bound to Jump / Grab / Second grab / C / Pause / − / 1 / 2 |
| D-pad (with the left / right arrows) | the inputs of Turn left and Turn right |
| Nunchuk stick | the four movement keys, or the stick |
| stick up / down / crawl animations | the input of Move up / Move down, pressing |
| memories page A | Confirm |
| title "Press any button" | "Press Enter" for the keyboard while Enter confirms (FR "Appuyer sur Entrée", DE "Bitte Enter drücken", IT "Premi Invio", ES "Pulsa Intro"); the game's own line for a gamepad, where any button goes on |
| sign / tutorial / hint texts naming Wii controls | the PC wording above for the first keyboard bindings, else the game's sentence with the names of the bound inputs, in EN / FR / IT / DE / ES / JP |

Letter keys follow the player's keyboard layout (AZERTY shows Z/Q/S/D and A/E). Test switches: `LIS_PROMPTS_DUMP=<dir>` writes each
patched archive and, for every device that comes into use, its pictures and all sentences; `LIS_PROMPTS_KEYS=ZQSDAE` stands in for
the key names.
