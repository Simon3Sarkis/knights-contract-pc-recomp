Knights Contract - PC port
==========================

A native PC port of the Xbox 360 Knights Contract (European disc, version 0.0.0.3), made by static
recompilation (ReXGlue SDK). It plays like the Xbox 360 version, at 60 FPS by default (30 as on the
console in PC SETTINGS > Performance). The PC options are in PC SETTINGS in the game's main and pause
menus.

You need your own copy of the game. No game files are included.

With RecompLauncher
-------------------
Add the game and pick your disc image (.iso) or game folder when asked. Setting up compiles the game's
shaders for your graphics card (seconds on a gaming PC, about three minutes on a Steam Deck), so
play never stops to build one; then Play. The launcher keeps the saves and the shader cache in its own
data folder for this game, and its Settings page has the same options as PC SETTINGS.

On its own
----------
Unpack this folder anywhere and start knightscontract.exe. The first time, a small setup window opens:
pick the disc image (.iso) or a folder with the game's files (Default.xex). Any dump of the European
version 0.0.0.3 works; another game or version is refused before anything is copied. Install copies the
program, extracts the game, prepares every shader and makes the shortcuts. Later starts go straight into
the game. Your disc image is only read, never changed. Saves, settings and logs stay in the install
folder. To remove the game, delete that folder and its shortcuts.

Settings
--------
knightscontract.toml holds the shipped settings; your own choices go to knightscontract.user.toml,
which a new version never replaces.

Licences are in the licenses folder (the port: GPL-3.0). Knights Contract belongs to its rights
holders; this project is not affiliated with them.
