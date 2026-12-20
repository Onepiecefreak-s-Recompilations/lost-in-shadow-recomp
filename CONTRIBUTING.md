# Contributing to A Shadow's Recompilation

Thanks for wanting to help. The project is early: the current milestone and blocker are in [STATUS.md](STATUS.md),
and [LOOP.md](LOOP.md) describes how work is picked, proven and recorded.

## The short version

- Code is judged on quality, not on where it came from.
- You must understand and be able to explain every line you submit.
- PR descriptions and replies are written by you, not generated.
- Accuracy is the bar for anything that touches game behaviour.

## Project rules

- Never edit `generated/`. Change the function map, the rebind overrides, the runtime or the translator instead.
- Every game address in runtime code comes from `projects/lis/MAP.txt` or `projects/lis/rebind_overrides.tsv`, or
  carries a note saying where in the game's code it was read. A value that is not measured yet is marked `LIS_TODO`,
  never filled in from another game.
- Game-specific HLE lives in `runtime/src/hle/lis/`; the generic RVL SDK / IOS HLE stays game-neutral.
- Read the game's code (Ghidra) before guessing at runtime behaviour, and compare against Dolphin when the two disagree.
- Run `node tools/check-bindings.mjs` after touching HLE bindings, and the translator tests
  (`dotnet test translator/Translator.sln -c Release`) after touching the translator.

## If you use AI tools

That's fine, with two rules:

1. **You must be able to explain your changes.** If a reviewer asks why a line exists and you can't answer, the PR is
   closed. "The AI wrote it" is not an explanation.
2. **Write your own PR description**: what you changed and why, in your words.

## Pull requests

- Keep PRs focused, ideally one change per PR.
- Explain **what** and **why**, and reference the issue or milestone if there is one.
- For anything that affects game behaviour, identical behaviour to the original game is the goal. Show that your change
  does not diverge from it (Dolphin comparison, logs, screenshots, whatever fits).

## Bug reports

Use the issue forms and attach the run log. See the FAQ in the [README](README.md).

## Legal

- Never include game code, assets, translated output (`generated/`), disc files (including the REL modules) or save
  data in a PR, an issue or anywhere else in this project. No exceptions.
- By contributing you agree that your contributions are licensed under [GPL v3.0](LICENSE), like the rest of the project.
