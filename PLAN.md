# Knights Contract (Xbox 360, Europe) PC port: plan

Static recompilation with the owner's ReXGlue SDK fork (branch `knightscontract`, started from
`fifastreet3`). Same shape as the FIFA Street 3 port. Stages are never mixed: A first, then B, then C.

## 1. Where we start (checked on this PC, 2026-12-17)

- Disc: `F:\Xbox 360 Recomps\Knights Contract (Europe).iso`, PAL only, version 0.0.0.3. The game has no title update (owner, 2026-12-17): the base disc is the 1:1 target.
  Facts in `docs/ANALYSIS.md` and `config/supported-discs.json`.
- Project: `F:\Xbox 360 Recomps\Knights Contract`, git local only (nothing pushed, no remote).
- Reference: Xenia Canary copy in `work/xenia` (Vulkan, accuracy settings), and console footage when needed.

## 2. What I need from the owner

- Any install, push, public repo or release: asked for each time.
- Console footage or a console save, if available, for the 1:1 checks.

## 3. Stage A: the 1:1 port

Rules: stock game code, no hooks that change behaviour, native 1280x720 render, the console's frame rate
and pacing, `vsync = true`, controller input only, no added UI. Only fixes that make the PC result match
the console, each written down with its evidence. Every change from stock behaviour has a switch.

| Phase | Content | Status |
|---|---|---|
| 0. Setup | project, SDK branch, tools | Done |
| 1. Know the game | ANALYSIS.md, supported-discs.json | Done (30 FPS, no 50 Hz mode: NOTES 10) |
| 2. Clean codegen | 0 unresolved, exe links | Done (28,926 functions, 0 errors) |
| 3. Boot | logos, title, intro movie | Done (NOTES 1-5) |
| 4. Everything works | menus, saves, first stage, every stage, every boss and cutscene, audio, movies, options, controller, rumble | In progress: all main-menu items, saves, first stage, audio stream work (NOTES 6-16); later stages, bosses, most movies not reached yet |
| 5. Prove 1:1 | `docs/PARITY.md` area by area against Xenia / footage | Started: title picture, frame rate, title music match Xenia (NOTES 12, 14); Xenia can only be run without input here |
| 6. Package | portable folder, no game files, setup script that extracts the player's own ISO | Not started |

### Game-specific checks for Stage A

- **Frame rate and 50 Hz.** The disc is PAL only. Find from the code (XGetVideoMode callers,
  `_fixFrameRateFlag`, `mSceneFPS`, `PRESENTINTERVAL`) whether a 50 Hz mode exists and what the console's
  1:1 rate is on a 60 Hz TV; then measure the present interval in the menus, a cutscene and play.
- **Cutscenes.** 62 WMV movies plus in-engine cutscenes (the `rtd` packages). Each one is played once and
  ticked in PARITY.md. The mission jump table (`FS/data/param/missionjumptable.csh`) may give direct
  access to stages for testing.
- **Saves.** Fresh profile, create, autosave, load, the "damaged" path only for real damage.

## 4. Stage B: a native-feeling PC port

Same recipe as FIFA Street 3: every option is a cvar whose default is the console behaviour, a row in the
game's own menus (PC SETTINGS built from the game's own UI files), the same row in the RecompLauncher
manifest, an A/B 1:1 test, a release-notes line.

Planned: 4K / 8K render, proper ultra-wide (HUD kept 16:9), every shader prepared before play (the
ShaderPack permutations plus a collection tour through every stage, cutscene and boss), PC SETTINGS and EXIT
GAME in the game's menus, the program icon made from the player's own files at setup.

## 5. Stage C: Steam Deck, locked 60

After B. Measured on the Deck, with the perf lock rules in `_shared\locks`.

## 6. Risks

- The frame-rate question above decides Stage A's pacing target.
- In-engine cutscenes and bosses may use effects not seen in the first stage (GPU paths to check one by one).
- Movies are played by the game's own XMV library (in guest code), so their speed depends on correct
  timing, not on a host decoder.
