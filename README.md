# Knights Contract PC recomp

**Work in progress.** A static recompilation of Knights Contract (Xbox 360, European disc, v0.0.0.3) to
native Windows code, built on a fork of the ReXGlue SDK. No promises about when, or whether, it will be
playable from start to end.

This repository holds only the port's own code, configuration, tools, test scripts and notes. It
contains **no game files** and nothing generated from them. To build or run it you need your own copy of
the disc; the build reads the game from it on your machine.

## Where it stands

Stage A (a 1:1 copy of the console game on Windows) is in progress. The boot, the menus, saving and
loading, the opening movie, the in-engine cutscenes and the first stage work. Later stages, bosses and
most movies have not been reached yet. See [PLAN.md](PLAN.md), [NOTES.md](NOTES.md) and
[docs/PARITY.md](docs/PARITY.md) for what is measured and what is open.

No builds or releases are published.

## Layout

- `src/`: the port's own code (app, debug hooks).
- `config/`: codegen function overrides, runtime settings, the supported disc's hashes.
- `tools/`: extraction, analysis and test tools (Python, PowerShell).
- `tests/input/`: input scripts that drive the game for tests.
- `third_party/rexglue-sdk`: the SDK fork (submodule, branch `knightscontract`).
- `docs/`: analysis of the game and the area-by-area parity table.

Clone with `git clone --recurse-submodules`.

## Thanks

Built on ReXGlue and on what the Xenia project learned about the Xbox 360.
Knights Contract belongs to its rights holders; this project is not affiliated with them.
