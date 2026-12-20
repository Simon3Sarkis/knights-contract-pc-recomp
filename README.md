# Knights Contract: PC port

A static recompilation of the Xbox 360 version of Knights Contract (Game Republic / Namco Bandai, 2011;
European disc, version 0.0.0.3) into a native Windows program, built with a fork of the
[ReXGlue SDK](https://github.com/Simon3Sarkis/fifa-street-3-rexglue-sdk). It is made the same way as the
[FIFA Street 3](https://github.com/Simon3Sarkis/fifa-street-3-pc-recomp) and
[Forza Motorsport 3](https://github.com/Simon3Sarkis/forza-motorsport-3-pc-recomp) ports.

**Work in progress.** There are no releases or downloads yet.

## What it aims for

- **The Xbox 360 game, 1:1:** it plays and looks like it does on the console before anything is added.
- **A native PC install:** a small setup window checks your disc, installs the game, prepares the shaders
  and makes shortcuts. After that it starts like any PC game, under the game's own name and icon.
- **No shader stutter:** every shader is prepared at install, and again after a graphics driver update.
- **High resolutions:** the display's own resolution, up to 4K and beyond, with no edge lines.
- **PC settings in the game's menus:** PC SETTINGS and EXIT GAME, applied without restarting.
- **Mouse, keyboard and controllers:** an action-game layout (WASD, mouse camera, attacks on the mouse
  buttons) and the mouse in every menu. Xbox, PlayStation, Switch and Steam controllers, with prompts
  that match the device in use.
- **60 FPS:** the console game runs at 30, which stays the default until 60 is shown to work right.
- Later: ultra-wide screens and the Steam Deck.

## Where it stands

- The menus, saving and loading, the cutscenes and the first stage work. A start in each later episode
  (2004 to 6009, 1005) loads and plays.
- The installer works.
- Shaders are ready ahead of time.
- Higher resolutions render without the edge lines.
- **60 FPS by default.** The game keeps its speed: walking, timers and the camera were checked against 30.
  Cutscenes keep their own 30. PC SETTINGS > Performance > Frame rate switches between 60 and 30 (30 is the
  console).
- Wide screens: at 21:9 and 32:9 the world is wider, menus stay in the middle, and the play HUD's corner
  pieces sit at the screen's corners.
- PC SETTINGS and EXIT GAME are in the title and pause menus.
- Keyboard and mouse, the mouse in menus, and keyboard prompts are in.

Details are in [PLAN.md](PLAN.md), [NOTES.md](NOTES.md) and [docs/PARITY.md](docs/PARITY.md).

## Bring your own game

**No game files are in this repository**, and nothing generated from them. You need your own copy of the
disc. The build reads the game from it on your machine. Clone with `git clone --recurse-submodules`. The
SDK is on branch `knightscontract`.

License: GPL-3.0 (see [LICENSE](LICENSE)). Built on ReXGlue and on what the Xenia project learned about
the Xbox 360. Knights Contract belongs to its rights holders. This project is not affiliated with them.
