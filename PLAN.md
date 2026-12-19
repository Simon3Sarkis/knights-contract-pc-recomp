# Knights Contract (Xbox 360, Europe) PC port: plan

Static recompilation with the owner's ReXGlue SDK fork (branch `knightscontract`, started from
`fifastreet3`). Same shape as the FIFA Street 3 port. Stages are never mixed: A first, then B, then C.

## 1. Where we start (checked on this PC, 2026-12-17)

- Disc: `F:\Xbox 360 Recomps\Knights Contract (Europe).iso`, PAL only, version 0.0.0.3. The game has no title update (owner, 2026-12-17): the base disc is the 1:1 target.
  Facts in `docs/ANALYSIS.md` and `config/supported-discs.json`.
- Project: `F:\Xbox 360 Recomps\Knights Contract`, git local only (nothing pushed, no remote).
- Reference: Xenia Canary copy in `work/xenia` (Vulkan, accuracy settings), and console footage when needed.
- GPU: every run, shader build, tour and measurement uses the RTX 4090, never the integrated Radeon 780M
  (owner's rule, 2026-12-19). The run tools check the log and stop a run on any other GPU (NOTES 30).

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

The owner's order (2026-12-18), with status:

1. **Every shader prepared before play.** Proof on a cold driver cache and a fresh install: pipeline builds
   during play (target 0) and frames over 2x 33.3 ms (target 0), in NOTES. In progress: the game's shaders
   rebuilt from its files and the recorded pipelines added before the first frame (`kc_shader_prep.cpp`,
   NOTES 18); the 13 shaders the game compiles itself are kept from the first start (create hooks in
   `kc_hooks.cpp`). Cold baseline without it: 76 pipelines built, 6 hitches on the 16-minute tour. Next:
   the cold run with it, then tours of more stages, bosses, cutscenes and every resolution.
2. **Setup window -> installer (owner, 2026-12-18 evening).** The settings window before the game is gone.
   A small native installer (Forza 3's SDK `native_setup`, `kc_install.cpp`) asks for the disc image
   (European Default.xex checked; others refused), the install folder, extracts, compiles the shaders,
   makes the icon from the game's dashboard tile and the shortcuts, then Play; later starts go straight in;
   a new graphics card or driver recompiles the shaders in a small window before play (NOTES 28).
3. **PC SETTINGS and EXIT GAME** in the game's own main and pause menus, from its UI files, with its own
   Yes/No popup. Done, switch `kc_pc_menu` (on by default since the installer: the only place for the
   settings): main menu (LEADERBOARDS -> PC SETTINGS,
   hidden sixth row -> EXIT GAME) and the pause menu's System tab (second page) (NOTES 24).
4. **Settings pages.** Display (window mode, output resolution, refresh; 16:9 only), Graphics (internal
   resolution: console 1280x720, 1080p, 1440p, 4K, no artifacts), Frame rate (30 default; 60/120/144/
   display/unlimited with no change of game speed, proven by stopwatch and lip sync). Pages done (PC
   SETTINGS and the setup window). Resolutions 1x-4x clean (NOTES 23); 1080p mode hidden (draws 720p).
   Frame rate: the game holds ~30 in play at any refresh (NOTES 26): engine work, not started; row hidden.
   Round 3 B done (NOTES 31): changes pending until Apply (X / the X key) with the game's Yes/No, the
   same question on leaving with a change (No puts them back), Restore defaults with the game's own
   question, every row on the pages live (internal resolution through the GPU state rebuild, ~1 s, 7-26 s the
   first time at a new scale). SDK: Forza 3's `settings-model` commits, cherry-picked clean.
   Installer round 3 (game art, folder input, plain refusals, display-sized resolution): done (NOTES 29).
5. **Keyboard, mouse and prompts (owner's round 3 C, NOTES 29).** Done: PC action-game layout (config), mouse
   in the game's menus (`kc_menu_mouse`), keyboard prompts in the game's own texts (`kc_prompts`). GRAW 2's
   shared input layer cherry-picked (2026-12-19, NOTES 34): Shift lock-on, controller families; `kc_prompts`
   auto follows `rex::input::PromptFamily()` (keys, PlayStation, Nintendo, Xbox pictures).
6. **Performance overlay (owner, 2026-12-19; the SDK's `perf-overlay`, KC is its example).** Done (NOTES 33,
   36): cherry-picked, KC's theme / font / HUD areas, menus from the game's menu input, PC SETTINGS row;
   proven at 16:9, 16:10, 21:9 and 960x540 on the 4090. Xbox LIVE start box answered without showing
   (NOTES 34).
7. **60 FPS (overnight item 5). Built behind switches, not offered yet.** (NOTES 35) Game time follows the real
   clock; the game asks for every 2nd vblank in play (swap flags interval 2; 1 in some menus).
   `kc_frame_rate=60` halves it: **play runs 60.0 FPS at 60 Hz**. In-engine cutscenes stay ~30 (paced by their
   video, their own speed). The earlier "play held at 31-34 by task hand-offs" was cutscene windows (tried and
   wrong). Proven so far (ps30/ps60, cam30/cam60): walking speed, the camera by hand, a camera left alone,
   script timers (counted down by the frame-time ratio), tutorial hints at the same times. Open: the
   auto-follow while walking sideways leads a little mid-turn at 60 and lands in the same place; control runs
   (cam30b/c, cam60b/c) will say whether that is noise. Then attacks / a boss. PC SETTINGS > Performance >
   Frame rate (30 / 60, live) is built (SDK Config::game_rows, behind `kc_offer_frame_rate`, off). Once
   proven, the switch goes on; the default stays 30 (the console's) unless the owner says otherwise.
8. **Wide pictures (overnight item 6, NOTES 37). Done except the HUD at the edges.** `aspect_ratio` 16:9
   (default) / auto / 21:9 / 32:9: Hor+ 3D (the in-engine opening too), 2D layer in the 16:9 middle. Checked
   at 21:9 and 32:9 on the 4090 (title, menus, PC SETTINGS, cutscenes, popup, play). Fill-to-sides and
   HUD-to-sides off: KC draws text a glyph at a time and its footers are one wide field, so per-draw placement
   split and stretched them. HUD at the edges needs per-movie placement (owner question in MORNING).
   16:10 and 4:3 keep bars.
8b. **Later stages by script (overnight item 7). The jump works** (NOTES 38): `kc_start_mission=<n>` turns
   NEW GAME's first mission (103) into mission n (`sub_8221EC20`); every episode's start mission is listed in
   NOTES 38. A tour of 8 episodes (2004 ... 6009, 1005) loaded each one without errors. The first tour script
   opened the Witchcraft / map menus (BACK); it is being run again with a fixed script (ep*b).
8c. **Offline-shader switches to try (SDK offline-shaders up to 449baf3c, after 60 FPS):** merge it, then a cold
   run with all three on: `vulkan_offline_ps_inputs_from_vs`, `vulkan_offline_param_gen_variants`,
   `vulkan_offline_vertex_fetch_baked`. On its KC test copy the SDK session measured (4090, 3x, SDK NOTES
   7ac84ea6): main pass equal to stock or 1-2% under in title / menu, +2.5% in movie and cutscene (without the
   switches the offline path was 3-7% over stock); pictures the same; 10,763 libraries at start instead of
   5,223 (3.2 s on 24 threads); 14 made in play either way (at most 2.7 ms). Decide for KC from our own run.
9. **Owner play checks** when a person's eyes are needed.

## 5. Stage C: Steam Deck, locked 60

After B. Measured on the Deck, with the perf lock rules in `_shared\locks`.

## 6. Risks

- The frame-rate question above decides Stage A's pacing target.
- In-engine cutscenes and bosses may use effects not seen in the first stage (GPU paths to check one by one).
- Movies are played by the game's own XMV library (in guest code), so their speed depends on correct
  timing, not on a host decoder.
