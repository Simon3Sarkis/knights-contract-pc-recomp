<p align="center"><img src="docs/banner.jpg" alt="Knights Contract on PC" width="100%"></p>

<p align="center">
<a href="#where-it-stands"><img src="docs/buttons/where-it-stands.svg" alt="Where it stands" height="40"></a>
<a href="#what-it-aims-for"><img src="docs/buttons/what-it-aims-for.svg" alt="What it aims for" height="40"></a>
<a href="#bring-your-own-game"><img src="docs/buttons/bring-your-own-game.svg" alt="Bring your own game" height="40"></a>
<a href="docs/STATUS.md"><img src="docs/buttons/status.svg" alt="Status" height="40"></a>
<a href="https://github.com/Simon3Sarkis/knights-contract-pc-recomp/issues"><img src="docs/buttons/report-a-problem.svg" alt="Report a problem" height="40"></a>
</p>

<p align="center"><a href="https://recomplauncher.com"><picture><source media="(prefers-color-scheme: dark)" srcset="https://recomplauncher.com/assets/press/launcher/badge-light.svg"><img alt="RecompLauncher" src="https://recomplauncher.com/assets/press/launcher/badge-dark.svg" height="48"></picture></a><br><sub>This port is not listed there yet: it has no release so far.</sub></p>

<p align="center"><a href="docs/STATUS.md"><img src="docs/progress/panel.svg" alt="83% overall: Core game 81%, Platforms and input 79%, Performance 79%, Graphics options 96%, Player features 89%" width="100%"></a><br><sub>Our own estimates, not measurements. What each number stands for: <a href="docs/STATUS.md">Status</a></sub></p>

**Knights Contract: PC port** is a static recompilation of the Xbox 360 version of Knights Contract (Game Republic / Namco Bandai, 2011; European disc, version 0.0.0.3) into a native Windows program, built with a fork of the [ReXGlue SDK](https://github.com/Simon3Sarkis/fifa-street-3-rexglue-sdk). It is made the same way as the [FIFA Street 3](https://github.com/Simon3Sarkis/fifa-street-3-pc-recomp) and [Forza Motorsport 3](https://github.com/Simon3Sarkis/forza-motorsport-3-pc-recomp) ports.

> [!IMPORTANT]
> **Bring your own game.** No game files are in this repository, and nothing generated from them. You need your own copy of the disc.

> [!WARNING]
> **Work in progress.** There are no releases or downloads yet.

<img src="docs/divider.svg" alt="" width="100%">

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
- **60 FPS:** the console game runs at 30; the port runs play at 60 by default, at the game's own speed.
- **Wide screens** (21:9, 32:9); later the Steam Deck.

<img src="docs/divider.svg" alt="" width="100%">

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

<img src="docs/divider.svg" alt="" width="100%">

## RecompLauncher

The port is ready for [RecompLauncher](https://recomplauncher.com): every release zip
(`knightscontract-vX-windows-x64.zip`, made by `tools/make_release.ps1`) carries
[`packaging/recomplauncher.json`](packaging/recomplauncher.json) at its top. The launcher checks your disc
(title ID 4E4D0821), compiles the game's shaders for your graphics card as its setup step (`prepare`), starts
the game with it and shows PC SETTINGS' options on its Settings page. Started by
the launcher, the game keeps saves and shaders in the launcher's data folder (`RECOMPLAUNCHER_DATA`), never
copies itself or makes shortcuts, starts full screen in Big Picture and shows your controller's prompts
first. Without the launcher nothing changes. A native Linux build (no Proton) is
made by `tools/make_release_linux.sh` in WSL (a tarball now, the AppImage next). Not in the launcher's catalog yet, and no release yet.

<img src="docs/divider.svg" alt="" width="100%">

## Bring your own game

**No game files are in this repository**, and nothing generated from them. You need your own copy of the
disc. The build reads the game from it on your machine. Clone with `git clone --recurse-submodules`. The
SDK is on branch `knightscontract`.

License: GPL-3.0 (see [LICENSE](LICENSE)). Built on ReXGlue and on what the Xenia project learned about
the Xbox 360. Knights Contract belongs to its rights holders. This project is not affiliated with them.
