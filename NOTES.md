# Knights Contract PC port (ReXGlue recompilation): notes

Disc facts: `docs/ANALYSIS.md`. Plan: `PLAN.md`. 1:1 checklist: `docs/PARITY.md`.

## SDK changes (local branch `knightscontract` in third_party/rexglue-sdk, on top of b529aec1 from fifastreet3; commits 01d769ec, 42fe5320, 2097484c)

| Change | Files | Why |
|---|---|---|
| Cherry-pick of forza3 a3221785: texture exp_adjust from fetch constant word 3, not word 4 (commit 01d769ec) | Vulkan texture code | White logo screens on Vulkan (NOTES 3) |
| System message box answerable by controller: focus starts on the game's default button, d-pad / left stick move it, A picks, B cancels (`xam_message_box_gamepad`, default on) | xam_ui.cpp | The Xbox LIVE warning could not be answered (NOTES 4) |
| While a system UI is open, the title reads an empty pad (`xam_ui_hides_input_from_title`, default on), as on the console | xam_input.cpp | The A that closes a box must not also reach the game |
| Overlapped XEnumerate that fails completes with ERROR_FUNCTION_FAILED (as Xenia, xam_enum.cc) | xam_enum.cpp | Fresh profile got "save file appears to be damaged" (NOTES 6) |
| Debug logs: XamContentCreate arguments and result; message box title, text, buttons, focus | xam_content.cpp, xam_ui.cpp | Debugging the save path |
| `audio_dump_wav` (testing, default off): writes everything handed to the audio device to a WAV file | sdl_audio_driver.cpp/.h | Audio checks through the game, not the Windows mix (NOTES 14) |

## Port code

- `src/kc_hooks.cpp`: one debug-only hook. `kc_log_save_manager` (default off) logs the save manager's
  fields (sub_82239070, +0x6C ... +0x90) whenever they change. The original always runs.

## Boot log

Build: RelWithDebInfo, Vulkan, 1280x720 game resolution, presented 2560x1440 on this PC.

1. **First codegen** (2026-12-17): unresolved call to 822D6E38, a leaf without .pdata reached by the tail
   branch at 822D2478. Fixed with `0x822D6E38 = { end = 0x822D6FD4 }`.
2. **Second codegen**: the scanned entry 824EE378 split a function: it is a jump-table base (lis/addi feeding
   add + mtctr + bctr). `tools/pick_missed.py` now rejects that pattern; 7 bases dropped. Codegen clean:
   28,926 functions, 0 errors. The exe boots: run 1 alive, title at about 20 s, the attract WMV plays at
   80-90 s with a clean picture.
3. **Logo screens white on Vulkan.** Xenia shows BANDAI NAMCO Games (about 5 s), BANDAI (about 11 s), HEXA
   DRIVE (about 18 s), then "Press START button" and the copyright line. Ours on Vulkan showed blank or
   nearly white screens; D3D12 was right. Fixed by the forza3 exp_adjust cherry-pick (01d769ec); run
   `logos_vk_fix1` matches Xenia.
4. **Xbox LIVE warning.** START at the title opens `XamShowMessageBoxUI` "Warning: If you start the game
   without connecting to Xbox LIVE, Leaderboards and other functions will be limited. Start game? Yes/No",
   focus on "No" (active_button 1). This is console behaviour (no Live). The SDK's box could not be answered
   by pad: SDK change above. Run `menu2` (LEFT, A) takes Yes. Run `menu1` (A on No) repeats the box, as
   expected.
5. **The SDK's ImGui box is not in `snap` pictures** (they are the game's frame); use
   `--present_capture_interval_ms` to see it.
6. **"The save file appears to be damaged and cannot be loaded..." on a fresh profile** (msg 736, the
   game's own text). On a fresh console the game should ask "No save data present... Create save data?".
   - Log (`savedbg2`, `savemgr1`): device selector gives device 1, XamContentCreateEnumerator holds 0 items,
     the overlapped XamEnumerate completes with 0x12 (NO_MORE_FILES). XamContentCreateEx is not called.
   - Game code: command 12 (sub_822394A8) maps the XGetOverlappedResult result: 0 -> name compare ->
     +0x8C 5 (ours) or 6; 0x65B -> 6/5; 0x570 -> 4/4; 0x12 or any other -> 4. The task
     LoadCheckSystemSaveData (8223E4C0) turns 5 into "load", 6 into "ask to create" and 4 into the device
     error.
   - Xenia's XamEnumerate turns any failure on the overlapped path into ERROR_FUNCTION_FAILED (0x65B),
     keeping the real error only in the extended error. The SDK did not. Ported (SDK change above).
   - After: `savemgr2` gets +0x8C = 6, then the console's box (`create1`): "No save data present for Knights
     Contract. 1824KB of free space required to save data. Create save data? (Data will be saved
     automatically.)", focus on No. No -> "Do you want to start the game without creating save data? (Game
     progress will not be saved.)", focus on No; No -> back to the first box.
7. **Main menu reached** (`menu3`, `to_menu2.txt`): LIVE Yes, create Yes -> "This game has an auto-save
   feature..." OK -> "Saving content. Please don't turn off your console." -> main menu: NEW GAME, LOAD
   GAME, OPTIONS, LEADERBOARDS; NEW GAME -> difficulty PAGE / SQUIRE / KNIGHT (SQUIRE focused). The save is
   written to `work/userdata/menu3/.../4E4D0821/00000001/FSSaveData` (save00-40.dat, 40,960 bytes each, and
   __thumbnail.png). Copy kept as `work/saves/after_create`.
8. **New game** (`newgame2`, `new_game.txt`, from `after_create`): the start loads the save with no box;
   the auto-save note needs an OK first. NEW GAME -> SQUIRE -> "NOW LOADING..." -> opening movie (picture
   book, crowd, knight, subtitles) -> in-engine cutscene (clock tower, the knight, "The Black Death, hmm?
   Just what I need..."). One frame at about 120 s after the start of the movie was flat grey (n12): to
   check whether that is a fade in the original.

9. **The opening runs on its own into the first stage** (`long1`, `new_game_long.txt`): movie (about 85 s),
   a black frame between the movie and the in-engine cutscene (in `newgame2` it was grey: a fade, not
   checked against Xenia yet), in-engine cutscenes (town, the knight Heinrich, "Hey you... What do you think
   you're doing?"), then play starts about 4.5 min after picking the difficulty, with the game's tutorial
   popup "Immortality ... Close". The popup closes with START (its icon is the START button; A and B do
   nothing, `fps1`).
10. **Frame rate** (`fps1`, `fps_phases.txt`, `--log_frame_stats=true`, under `_shared\locks\perf.lock`;
    Forza 3 and GRAW 2 were running at the same time): 30.0 FPS in every phase - logos (7 windows of 2 s),
    title (13), menu 29.9 (16), opening movie (44), in-engine cutscene (86), tutorial popup (11), play standing
    still (19). (Correction 2026-12-19, SDK session: A and B don't close the tutorial popup, START does, so
    those 19 "play" windows were the popup screen too. Play past the popup at 29-30 FPS: fr60, NOTES 26, with
    START; fps_phases.txt now presses START.) The command processor waits about 30 ms of each 33.3 ms frame in wait_reg_mem (the vblank
    wait): the game presents every second 60 Hz vblank. Worst frames: 98 ms once in the menu and once in play
    (first sight of shaders, to check). No 50 Hz branch in the code: none of the 4 XGetVideoMode callers reads
    RefreshRate (+0x14) or VideoStandard (+0x18); they read width, height and widescreen only.
11. **First stage plays** (`stage1`, `first_stage.txt`): START closes the popup, the left stick walks, X
    (weak) and Y (strong) attack, the game shows its control hints (Weak / Strong attacks, Grab enemies),
    enemies fight back, the companion calls "Ahh! H-help me!". Log: no errors; one "Skipping Vulkan frame
    presentation due to async placeholder draw usage" (a frame drawn while a shader was still compiling).

12. **Xenia reference without input** (owner, 2026-12-17: the game has no title update, so the base disc is
    the target). Xenia's keyboard input needs real key presses with its window focused
    (GetAsyncKeyState plus a HasFocus check in its winkey driver), which would take over the desktop
    while other sessions' games run, so Xenia is used only where no input is needed: boot, title, attract
    movie, title music.
    - Frame rate: Xenia's window title shows 29.93-30.05 FPS from the title to the attract movie
      (`xenia_snap.ps1 -At 20,...,100`): the same 30 FPS as ours (NOTES 10).
    - Title picture: whole-frame mean RGB 23.5/10.5/8.7 (Xenia, `xenia/xen1_25s`) vs 23.0/10.6/8.8 (ours,
      `attract1/att_40s`). The Xenia captures of 2026-12-17 21:0x are dimmed (max 141 everywhere): a Windows
      Firewall prompt for another session's graw2.exe was open on the desktop. Not used.
13. **Main menu items** (`menus.txt`, `options.txt`, `options2.txt`): this game closes screens with START
    (its "Close" icon is the START button; B is "Back" inside OPTIONS pages only).
    - LOAD GAME: save slots 01-... "No Data"; START asks "Cancel loading and return to the main menu?"
      (Yes focused).
    - OPTIONS: Sound (Music, SFX sliders, Restore defaults), System (Brightness, Camera horizontal /
      vertical, Subtitles, Tutorial, Restore defaults), Controller Setting (TYPE A layout picture,
      Vibration, Auto-Combo).
    - Brightness test card: 11 bars measured 0, 12, 35, 62, 88, 114, 142, 170, 198, 226, 255 (even steps,
      no crushed blacks or clipped whites).
    - LEADERBOARDS: "You need to be signed into Xbox LIVE to access the leaderboards. OK" (right for a
      console without LIVE). B on the main menu goes back to the title.
14. **Audio, measured from the game's own output** (new SDK cvar `audio_dump_wav`: everything handed to the
    device, after the fold and volume, inserted silence included; `tools/audio_check.py` from FIFA Street 3).
    `audio1` (first_stage.txt, 393 s: title, menus, movie, cutscenes, play): after the first 5 s no
    inserted silence (`audio_stats` silence_chunks 0 in 77 windows), guest_zero_frames 0, no clipping
    (peak -1.0 dBFS), 5 click candidates in 6.5 min, audio at real time (187.5 frames/s).
    - **Title / menu music stops after about 28 s.** The track `sound\BGM\e9426dfd.gtd` is about 112 s
      long (GHS header: 5.36 M samples, 7.27 MB), but plays about 28.6 s and then the title and main
      menu are silent until the next screen. The game stops reading the file at the same moment (128 KB
      reads every 1.85 s, 2.1 MB read in all, `titletrace1`), so the player stops, the data is not
      missing. **Xenia does the same**: its own audio (new `tools/proc_audio_capture.cpp`, Windows process
      loopback: Xenia's sound only) has the title music for 27.5 s, then silence (`xenia_titleidle.wav`).
      So this matches the reference. With `xma_use_old_decoder=false` the music plays 42 s instead: the
      default (old) decoder is the one that matches Xenia.
    - **Level: Xenia is 4.2 dB (L) / 4.7 dB (R) louder**, the same in every band from 20 Hz to 16 kHz. The
      SDK's 5.1-to-stereo fold divides by 1.707 (-4.64 dB) so the fold can't clip (our peak -1.0 dBFS; it
      would be about +3.6 dBFS without it). This headset is a stereo endpoint, so the fold is used. Not
      changed: what the console's own stereo downmix does is not known here.
15. **The 98 ms frames** (`fps1`): the one in the menu phase is 3 s after the difficulty is picked, when
    loading starts (`XGIUserSetContextEx`, "NOW LOADING"). The one in "play" happened with the tutorial
    popup open and nothing else in the log. Both once per run so far.

16. **The grey frame between the opening movie and the cutscene is the game's own fade** (`moviechange1`,
    `movie_change.txt`, snaps every 0.5 s, whole-frame mean RGB): the movie (`movie\RTM0001.wmv`) fades
    to full white (255/254/255 for 1 s), then 199 -> 112 -> 21 -> 0 over about 1.5 s, black for 3 s, then
    the cutscene fades in. The flat 112/111/113 frame in `newgame2` is the middle of that fade.

17. **Soak, 26 min** (`soak1`, `soak_play.txt`: random walks, attacks, A/B/RB, seeded; one other game was
    running, no perf lock, so the timings are not a clean measurement). No crash, no error lines; quit
    cleanly at the end. About 10 min of real play (two in-engine cutscenes, the village past the first
    gate, two "Lost Pages" pickups); from about minute 10 the random presses landed in the pause menu and
    stayed there (Options, Sound, Controller Setting, Episode Select with ALL RESULTS / OPTIONS / EXTRA /
    SAVE / QUIT, the save slot list): all of it works.
    - Frame rate: median 30.0 FPS over 775 two-second windows; 32 windows had a frame over 60 ms (worst
      421 ms). 23 of those 32 had graphics pipelines being built in them: 155 pipelines were built the
      first time an effect was seen, all between minutes 6 and 16. That is the PC-only shader build the
      Stage B "every shader prepared before play" item removes. The other 9 (62-274 ms) are not explained
      yet; the SDK also warned once that the GPU was held up by another program (13.5 ms a frame).
    - Memory (private bytes, every 30 s): 2.2 GB at the title, 3.2 GB by minute 20, then flat for the last
      6 min (in menus). Growth while new areas load; no sign of a leak in menus. A longer play-only run
      is needed to say more.

18. **Where the game's shaders are** (2026-12-18, owner's item 1: every shader prepared ahead of time).
    - The SDK's shader cache (`<cache>/shaders/shareable/4E4D0821.xsh` shaders, `.fbo.vk.xpso` pipeline
      descriptions) held 179 shaders and 274 pipelines after all test runs so far.
    - The shaders are Xbox 360 shader containers (0x102A1100 pixel, 0x102A1101 vertex) inside D3D effect
      files ("0bxf"): `FS/ShaderPack.pak` holds 1,261 of them as zlib streams (engine shader variants,
      `gx/system/GxShader/dynamic/<feature mask>`, one vertex + one pixel shader each); more are in the
      character/stage `.pak` packages, `system/HexaEngineXbox.knl`, the loose `.fxb` files and the program
      image. 1,320 distinct shaders in all (`tools/make_shader_prep.py`). The `effect/*.vpc/.vtg` files
      hold particle data and textures, no shaders.
    - 166 of the 179 used shaders are found: pixel shaders byte for byte, vertex shaders with a few
      words the game rewrites from each model's vertex layout (vertex fetch), as in FIFA Street 3 and
      Forza 3. The other 13 are **compiled by the game itself**: the program carries the Xbox SDK's HLSL
      compiler and HLSL text for the movie player (YUV to RGB), a solid colour / transform pair and
      Scaleform's UI shaders (`cxmul`/`cxadd`), at 0x82105540-0x821092F0.
    - Every shader is created through one of two functions: `sub_824FE5A8` (container in r4; D3D vertex /
      pixel shader creation, callers 824C586C / 824C6CD4) and `sub_8249BC88` (container in r3; Scaleform's
      renderer, caller 82593158). On the tour, 1,120 distinct shaders are created, nearly all in the first
      17 s after boot (logos), one more when NEW GAME starts.
    - **Shader preparation** (`kc_prepare_shaders`, default on; `src/kc_shader_prep.cpp`, the same design as
      Forza 3): before the first frame, each listed shader is rebuilt from the player's own files (zlib
      inflate, the vertex fetch words applied, XXH3 checked) and added to the cache with every recorded
      pipeline whose shaders it has; the SDK then builds them at start. `src/kc_shader_prep.inc` holds only
      hashes, locations, the rewritten words and render states, no game data. The shaders the game
      compiles itself are caught at creation by hooks on the two functions above and saved in the
      player's cache (`4E4D0821.kc_made.xsh`) for the next start (`--kc_dump_created_shaders` gives the
      tool their creation-time hashes).
    - Cold baseline (`coldoff2`, tests/input/tour_play.txt: boot, menus, opening movie and cutscenes, 10 min
      of the first stage; empty cache, NVIDIA driver cache off, preparation off; GRAW 2 running): 28,851
      frames, **76 pipelines built during play, 76 frames held back for a pipeline, 6 frames over 66.7 ms**
      (menu 150, opening 145, play 89/118/82/124 ms).
    - The SDK's own count ("pipelines built" in hitch_report) only lists builds over 5 ms; the exact number
      built during a run is the growth of the `.fbo.vk.xpso` beyond what was prepared.
    - Prepared runs, same tour, empty cache, driver cache off, 2x render scale (pipelines built during the
      run = cache growth; held = frames held back for a pipeline; hitches = frames over 66.7 ms):

      | run | build | other games at start | prepared | built in run | held | hitches |
      |---|---|---|---|---|---|---|
      | coldoff2 | prep off | GRAW 2 | 0 | 236 | 76 | 6 |
      | coldon1 | 7 game-made shaders matched, only at the next start | Forza 3 (GRAW 2 from 03:21) | 231 | 48 | 26 | 20 |
      | coldearlyb1 | 11 matched, sent to the GPU when made (own SDK change) | Forza 3, GRAW, GRAW 2, Top Spin 3 | 272 | 17 | 4 | 22 |
      | coldts1 | same, with SDK d32373e7 (Top Spin 3's `PrepareGuestShader`) | Forza 3, GRAW 2 x2, Top Spin 3 | 272 | 15 | 3 | 25 |
      | coldts2 | second start on coldts1's cache | Forza 3, GRAW 2, Top Spin 3 | 287 | **0** | **0** | 32 |

      - coldts1: the game made its 11 shaders at 03:57:30.26-.30; 29 of the 30 waiting pipelines were queued
        by then, 1 more at 03:58:42 (its shader comes later). One frame was held at 03:57:30.145, before
        the shaders existed; two in play (04:03:40, 04:10:14).
      - The 15 built in coldts1 and 17 in coldearlyb1 were nearly all for 2 vertex shaders found nowhere in
        the files the tool searched: they are D3D's built-in shaders, raw microcode in the program image at
        0x82000770 and 0x82000CD0 (not in a container). `make_shader_prep.py` now searches the image for any
        shader left over: **182 of 182 used shaders found** (171 from files, 11 made by the game), all 289
        recorded pipelines prepared.
    - `coldfull1` (that build, first start, empty cache, driver cache off; **1x render scale**, the new
      default, NOTES 21; Forza 3, GRAW 2, Top Spin 3 running): 28,727 frames, **1 pipeline built during
      the run, 1 frame held** (04:45:41, a known shader pair, vs DFBC55CA937FEB5F / ps 636887F775D5DF85,
      in a blend state no earlier run had: 71.5 ms in the background), 36 frames over 66.7 ms, none with
      shader work. Every pipeline seen in any run is now in the list (291).
    - What is left: render states the tour never reaches (later stages, bosses, magic). A recorded list can
      only hold what was seen; the SDK session "build every shader from the game files" works on pipelines
      that depend only on the shader pair, which would close this for good.
      - The hitches in the prepared runs are not shader builds (none built in coldts2). With 3-4 other
        games running they point at CPU load; e.g. coldts1 04:07:07, 1,747 ms, no pipeline or shader work
        around it. To be judged in the final run with no other game.

19. **Setup window** (owner's item 2; `src/kc_launcher.cpp`, `src/kc_icon.cpp`, builds 8adbb1b, 8956122).
    - Disc check (`--kc_check_setup=true` logs it and exits, 0 = playable): the European disc image read in
      place -> "Ready", exit 0; the extracted `game` folder -> "Ready", exit 0; `README.md` -> "This file
      isn't an Xbox 360 disc image.", exit 2. Another Knights Contract version or another game is refused
      (the program is built from one Default.xex: 13,250,560 bytes, FNV-1a 64 632A416A85146218).
    - Icon: the game's dashboard tile (XDBF in the program image at 0x82DE8280, image 0x8000, 64x64 PNG of
      Gretchen) read from guest memory after the program loads; window icon plus `knightscontract.ico`
      beside the exe. The `FS/ui/logo` textures are only publisher logos.
    - The SDK launcher shows at the first start (no shader cache), while no playable game is set up, or with
      `launcher = true`; "Build now" runs the shader preparation and builds every pipeline with a progress
      bar (`build_shaders` calls OnPreLaunchModule). Not yet seen on screen.
20. **The game's menus, for PC SETTINGS and EXIT GAME** (owner's item 3; `tools/gfx_dump.py`,
    `tools/xref.py`). Findings so far, nothing changed yet:
    - The menus are Scaleform movies (`FS/ui/menu/*.gfx`, "CFX" = zlib SWF v9, ActionScript 2) with their
      textures in `*_dds.pak` (zlib DDS, DXT5).
    - `menu_titlemenu.gfx`: the main menu's script keeps `menuCursor` 0-5 = NEW GAME, CONTINUE (skipped and
      hidden while `select_continue_enable` is 0), LOAD GAME, OPTIONS, LEADERBOARDS (`SELECT_RANKING`),
      INSTALL (only when `select_install_enable`; `menuCursorMax` 4 or 5). A choice calls
      `SendCommand('MOVE', 'SELECT_...')`; descriptions come from the game (`REQUEST_TEXT`, `m_title_000xx`).
      The movie also holds unused text fields (Extra, Record) and frames (`game_extra`, `record`).
    - The game side: each screen is a `TaskFlash*` class (Title, Option, Dialog, SaveLoad, Menu, ...;
      shared base methods 0x823646E0/0x82364690/0x823647A8) whose vtable slot 4 receives the movie's
      commands. The title's is `sub_8218C9B0` (vtable 0x820E32DC): it compares the two strings and sets
      the task's next state (+308). New commands can be caught there by a hook.
    - `menu_dialog_360.gfx` (the Yes/No box): the game sets `_caption_text`, `_yes_text`, `_no_text`,
      `_enable_yes_no` and reads `ret_value` back (`SendEOFReturnParam`); its cursor moves in the movie's
      own script (`_cursor01._y` from `select_y_base`). EXIT GAME can use it with its own caption.
    - `menu_option_360.gfx` (OPTIONS): pages Sound / System / Controller, each row a `SendCommand('MOVE',
      ...)` command (`SOUND_BGM`, `SYSTEM_BRIGHT`, `PAD_VIB`, ...): the model for PC SETTINGS pages.
    - Debug hooks for a logged run: `--kc_log_menus=true` (`src/kc_hooks.cpp`; command handlers of eight
      TaskFlash screens and the game's three name-based movie calls), script `tests/input/menu_log.txt`.
    - Not found yet: what moves the flame highlight to the chosen item (not the movie's script; the game
      does not read `menuCursor` by name). Next: a run that logs every command and Scaleform call while
      moving through the menus.
21. **Edge lines at 2x render scale** (owner's report 2026-12-18: "2 lines on the right side" and a coloured
    line at the bottom). Every run so far used the SDK's default `draw_resolution_scale` 2 (2560x1440).
    - At 2x, every 3D scene and the title screen (stage1 p01/p04/p10, coldearlyb1 p03/s02-s08, boot1 t15)
      show a bright vertical line at columns 2476-2478 (x 1238.5 on the console's 1280), red and coloured
      garbage in columns 2554-2559 and rows 1435-1439. The menus (menus1 m01) are clean.
    - At 1x (`stage1x1`, same script and save): no line, clean last columns and rows in p01, p04, p10.
    - Fix for Stage A: `draw_resolution_scale_x/y = 1` in `config/knightscontract.runtime.toml`, the console's
      own resolution and the 1:1 target anyway. Higher internal resolutions (owner's item 4) need these
      edges solved first: probably a full-screen pass (post effect) that reads past its scaled source.
    - Not explained yet: a few green pixels on character outlines, at 1x and 2x (stage1x1 p04). To compare
      with console footage.

22. **Paused 2026-12-18 ~06:01** (owner: one game at a time, `_shared/ORDER.md`; Knights Contract is 2nd).
    The game runs were closed and the turn stopped mid-work. Where it stood:
    - 2x edge lines (NOTES 21): `--draw_resolution_scaled_half_pixel_offset=false` removes them at 2x
      (`st_nohpo` vs `st_base`, p04/p10: no line at column 2477, clean last rows/columns, clean corners).
      Not in the config yet. The 3x (`st_3x_nohpo`) and the game's 1080p mode (`st_1080`) runs were cut off
      (exit 255): rerun them, then the owner's 4K check (1x vs 2x/3x/4x at the same spots: first_stage
      p01-p03 are the same spot every run).
    - Menus: the title movie's hidden 6th slot (cursor 5, frame `game_extra`, shown when
      `select_install_enable` is 1; the game handles `SELECT_INSTALL` in sub_8218C9B0 -> state 22) can carry
      PC SETTINGS with no movie change; EXIT GAME needs a 7th slot (a movie patch at load). The game's code
      never sees cursor moves (all in the movie's onKeyDown). Nothing built yet.
    - SDK session's offline-shaders branch (fork, 244ffd64): 0 pipelines in a cold tour with
      `--vulkan_offline_pipelines --kc_prepare_all_shaders --kc_prepare_created_shaders`. Not merged here yet.
      Its finding: `__GL_SHADER_DISK_CACHE=0` doesn't stop NVIDIA's Vulkan disk cache (driver 610.88), so the
      "cold" runs in NOTES 18 were cold in the game's cache only; their pipeline counts hold, their hitch
      times may be lower than a fresh install's.

23. **Higher resolutions without the edge lines (2026-12-18, build of 12:20, first_stage start, save
    after_create, each run on its own copy of one cold cache; nothing else running).** The lines the
    owner saw at 2x (a bright column at x 1238.5 of 1280, garbage in the last 2 columns and 2-3 rows)
    come from the SDK's `draw_resolution_scaled_half_pixel_offset` (default on). Off, in the config:
    - Measure (`tools/resdiff.py <1x run> <run>`): the scaled picture box-filtered to 1280x720, mean
      difference from the 1x run overall / last 8 columns / last 8 rows / interior, and the strongest
      single column and row against their neighbours as a multiple of the median (the line was a
      column at 50-59x and rows at 35-55x with the offset on, st_base).
    - p01 is a static tutorial popup, the same frame in every run: 2x 3.59 (right edge 3.84, bottom
      4.59, interior 3.59), 3x 3.60 (4.85 / 4.31 / 3.59), 4x 3.52 (4.15 / 3.58 / 3.51); strongest
      column 8.4x, 8.9x, 8.3x where the 1x run's own is 9.3x (the popup's frame edge). The edges
      differ no more than the middle: nothing is drawn there that 1x doesn't draw.
    - The moving snaps (p02-p12) differ 8-37 from 1x by timing alone (enemies elsewhere); their
      strongest columns 1.9-3.5x and rows 1.6-4.0x, as 1x's own 1.8-3.4x.
    - Looked at: 3x p04 whole and its lower-right 1280x720 at full size; 1x/2x/3x lower-right
      quarters side by side; p01 differences 3x-1x and 2x-1x (only edges of geometry, sharper at
      3x, and animated characters). No line, no coloured band, no edge garbage. 4x (5120x2880) ran
      the whole script, no errors in the log.
    - One thing seen at 3x and 2x as at 1x: faint vertical streaks in a ground shadow (p04, lower
      right). Same at every scale, so not from the scaling; the game's own shadow filtering, not
      chased.
    - The game's 1080p video mode (`resolution = '1080p'`, run res_1080) draws 1280x720 too (every
      snap 1280x720; p01 1.43 from the 720p run): the console scaled it. So the setup window hides
      "1920 x 1080" (`game_has_1080p_mode = false`, Top Spin 3's launcher switch, SDK e729c574
      cherry-picked from topspin3) and sharper pictures come from the render scale.
    - Default stays 1x (the console's 1280x720); 2x/3x/4x are the Graphics page's choices.
24. **PC SETTINGS and EXIT GAME in the game's own menus (2026-12-18, `kc_pc_menu`, default off =
    console; `src/kc_menu.cpp`).** Everything is the game's own movies, screens and popup; no file of
    the game is changed and no art ships.
    - Main menu (title movie `menu_titlemenu.gfx`): six rows exist in the movie. LEADERBOARDS
      (`record`, command `SELECT_RANKING`; on a PC it can only say Xbox LIVE is missing) becomes
      **PC SETTINGS**, and the hidden sixth row (`game_extra`, INSTALL, shown when
      `_root.select_install_enable == 1`, which this game never sets) becomes **EXIT GAME**. Texts:
      the title's text setter `sub_8236AF38` gets ours for `game_record.text` / `game_extra.text`;
      help lines through the message lookup `sub_82164098` (`m_title_00021/22`, asked only by the
      title movie). A seventh row would need the movie's key handler and highlight frames patched
      (bytecode); not done, as six rows cover both (owner's choice in `_shared/MORNING.md`).
    - EXIT GAME asks with the game's own Yes/No popup, as the title asks its own questions
      (`sub_8218B2E0` at 0x8218C33C): `sub_821ACB00(out, *0x82C32480, caption id, "s_360_00014" yes,
      "s_360_00015" no)`, `keyLock` = 1, then the title's update polls `sub_821AD8C0` (0x1C while
      asking) and `sub_821ADA10(mgr, mgr+0x3C8)` (2 yes, 3 no). Yes closes the window as its close
      button does; No unlocks the title (`keyLock`, `_isDecideTmp` = 0). The caption is our message id
      `kc_pc_00001`, given its text by the message hook.
    - PC SETTINGS opens the game's options screen (`TaskFlashMenuOption`, named task UI_OPTION_MENU,
      `menu_option_360.gfx`) by OPTIONS' own path (the command is passed on as `SELECT_OPTION`), in a PC
      mode: the top rows Sound / System / Controller Setting read **Display / Graphics / Performance**,
      each opens the SYSTEM page's layout (BRIGHTNESS row with its value in the label, four rows with
      arrows, DEFAULT), filled from the SDK's settings model (the launcher's rows, `SettingsModel`).
      Left/Right (or A) changes a row and saves to `knightscontract.user.toml` (scripted runs: not
      saved); DEFAULT keeps the game's own Yes/No and restores the PC defaults. Map of the screen:
      update `sub_8217C2B8` (state +0x1D4; SYSTEM rows 0xC, 0xE, 0x10, 0x12, 0x14, 0x16), labels
      `sub_8217AA10`, values `sub_8217B5F8`, game defaults `sub_8217BEE0`, close `sub_8218A7B8`, frame
      labels `sub_823631B0`, input `sub_821B2BB8` (pressed) / `sub_821B2C28` (repeat) on the UI
      manager, A 0x4000, B 0x2000, START 0x8, Left 0x80|0x80000, Right 0x20|0x20000.
    - Runs (build of 14:05, after_create save, `--kc_pc_menu=true`): `pcm2` (tests/input/pc_menu.txt):
      the title shows NEW GAME, LOAD GAME, OPTIONS, PC SETTINGS, EXIT GAME with our help lines; EXIT
      GAME opens the game's popup "Quit Knights Contract? Progress since your last save will be lost."
      with Yes/No (cursor on Yes, as the game's own questions); B = No (answer 3) gives the menu back;
      Yes (answer 2) logs "Window closing, shutting down" and the process ends. `pcs2`
      (tests/input/pc_settings.txt): top page Display / Graphics / Performance; Display page Screen
      mode, Display, Refresh rate, Vsync, FPS counter; Graphics Resolution, Anti-aliasing, Texture
      filtering, Upscaling, Sharpening; Performance Frame rate, Display type, New shaders; Right on
      Display changes it (logged); B back to the top, START closes; the game's own OPTIONS afterwards
      reads Sound / System / Controller Setting and its SYSTEM page Brightness / Camera / Subtitles /
      Tutorial / Restore default settings, as before.
    - Two things found on the way: the title's help lines come by the movie's REQUEST_TEXT, not the
      title's command handler, and the game expands tokens in them (`m_title_00021` is
      "View the [Hard_14]."), so ours are given at the message lookup itself (any caller: only the
      title movie asks for these two ids). The first row's text field is sized for "Brightness";
      PC mode widens it (`text_brightness_._width` = 520) so "Screen mode:  Borderless" fits. The
      options movie is loaded again for each opening, so the game's own screen keeps its width.
    - In-game pause menu (BACK in play; START is the combo list): `TaskFlashMenuSystem`,
      `menu_subsystem_inside_360.gfx`, tabs MAP / RECORD / System. Its System tab has two rows (Quit to
      Episode Select, Quit to Title Screen), no free row and only their frames, driven by `sub_82189F70`
      (+0x1E0: 0 `episele`, 1 `epi_yes`, 2 `epi_no`, 3 `menu_sele`, 4 `menu_sele_yes`, 5 `menu_sele_no`);
      its texts are set once by `sub_821886B0` while +0x1DC is 0. PC mode: moving past either end of the
      two rows turns them into a second page, **PC SETTINGS** and **EXIT GAME** (texts swapped through the
      text setter, +0x1DC cleared so the game sets them again, the game's own frames and help lines; down
      and up wrap through all four rows). EXIT GAME's A opens Quit to Title's own confirm (vertical
      Yes/No, cursor on No) with "Quit Knights Contract." / "Progress since your last save will be lost.";
      Yes closes the game. PC SETTINGS opens the options screen in PC mode as the hub does
      (`sub_82237018(0x82C4B018)`, `sub_821A9D88(mgr, 0x25, 0, 0, 0x25)`); the paused menu's update waits
      while it is open (`sub_82363138(handle)`).
    - Two things that stage needed: (1) the options movie's texture pack is in the title's and hub's UI
      lists (`FS/ui/uif/title`, `episode`) but not the stage's (`mission`); opened without it the movie
      asks for a loose `menu_option_360_I2D.dds`, the dirty-disc error follows and the game stops (run
      `pcp4`). So `UI_OPTION_MENU_DDS` is loaded first into the scene's UI group as those lists do
      (`sub_8226F6E0(*0x82C9DC00, hash, *(mgr+0x1D4), 0)`, hash `sub_829FD200`, FNV-1), freed with the
      stage's UI at the next scene. (2) Screens draw by depth, which `sub_821A9D88` sets per UI id (options
      500, pause tabs 600, pause page 800; `sub_8236A8D0`), so the options screen was open but under the
      pause menu (`pcp6`); it is moved to 900.
    - Run `pcp7` (tests/input/pc_pause.txt, after_create, first stage, `--kc_pc_menu=true`, offline shaders
      off for the script's timing): System tab rows, down to page 2 (PC SETTINGS / EXIT GAME), wrap to page
      1 and back; PC SETTINGS shows Options (Display / Graphics / Performance) over the paused game, the
      Display page, START back to the pause menu's page 2; EXIT GAME's confirm, B back, Yes: "Window
      closing, shutting down", the process ends.
    - Scripted runs with the offline shader mode on start about 2 s later relative to the script: use
      `--input_script_clock_from_first_poll=true` or the old timing breaks (run `pcp2`: the knight was down
      when the script paused).

25. **Shaders: the SDK's offline mode, on by default (2026-12-18).** The fork's `offline-shaders` branch
    (0e12f8d6) merged into `knightscontract` as 60e30737: the only conflicts were the earlier cherry-pick of
    the same pipeline-cache change (d32373e7), so the offline side was kept as it is. Nothing else changed.
    - Cold tour `coldoffl1` (build of 12:20 + menus, tests/input/tour_play.txt from after_create, empty game
      cache, `__GL_SHADER_DISK_CACHE=0`, nothing else running, `--vulkan_offline_pipelines
      --kc_prepare_all_shaders --kc_prepare_created_shaders --input_script_clock_from_first_poll`): at start
      5,223 pipeline libraries for 1,324 stored shaders on 24 threads in 1,883 ms; the game's 11 own shaders
      got theirs in the background (4-6 ms each). Then **0 pipelines built and 0 frames held in 28,875 frames**
      (boot, menu, opening, popup, play); 10 frames over 66 ms, worst 76 ms (play). The only work while
      playing: 7 fragment-output libraries at 0.00-0.01 ms (no shader).
    - Same tour, stock pipeline cache with the recorded preparation (`coldfull1`, NOTES 22): 1 pipeline
      built and held, 36 frames over 66 ms, worst 233 ms.
    - Pictures: the same scenes render the same (s08 popup, s02 cutscene/stage, p03 fight looked at side by
      side; the moments differ a little because the script clock starts at the first input poll).
    - Caveat from the SDK session: NVIDIA's Vulkan driver keeps its own disk cache even with
      `__GL_SHADER_DISK_CACHE=0`, so the 1.9 s is with that cache warm; on a truly cold driver the same
      libraries took 53 s at start (once). Clearing the driver's cache needs the owner (system folder).
    - Config: `vulkan_offline_pipelines`, `kc_prepare_all_shaders`, `kc_prepare_created_shaders` = true. All
      three false = the stock pipeline cache. Needs Vulkan 1.3 with graphics pipeline libraries; without
      them the SDK falls back to stock.
26. **Frame rate above 30: measured, not changed (2026-12-18, build of 14:05, tests/input/fr_speed.txt from
    after_create: NEW GAME -> SQUIRE -> opening -> first stage, `--log_frame_stats=true`, nothing else
    running).** `fr60` at the console's 60 Hz video mode, `fr120` with `--video_mode_refresh_rate=120`.
    - fr60: 181 two-second windows, every one 29-30 FPS (menus, opening movie, cutscenes, play).
    - fr120: menus and the opening part 60 FPS (windows 1-35); in-engine cutscenes and play **31-34 FPS,
      median 32.8** (windows 36-170); the tutorial popup (game paused) 60 FPS again. So in play the game
      holds itself near 30 at any refresh; only its menus follow the refresh (every second vblank).
    - Game speed: the tutorial popup (end of the opening cutscenes) came 248.4 s after snap c020 in fr60
      (the CP's vblank wait changes from 30.3 to 28.4 ms per frame there) and 246.6 s in fr120 (FPS jumps
      to 60): 1.8 s (0.7%) sooner over about 250 s, though fr120 drew ~7% more frames in the cutscenes.
      Same-time snaps (c160, c220, c260) look a little ahead at 120 Hz; not measured more finely.
    - So: a higher refresh gives no smoother play in this game, only faster-drawn menus. More than 30 in
      play means finding what holds the game at 30 (a time-based limiter, by the numbers) and then proving
      every system's speed (animation, physics, timers, audio sync) at 60 and above: engine work, not
      started. The console's 60 Hz stays, and the Frame rate row is hidden in the setup window and PC
      SETTINGS (`game_frame_rate_choice = false`, SDK switch added for this).
27. **Setup window seen on screen (2026-12-18, frames from the game's own presenter,
    `--present_capture_interval_ms=2500`, `--launcher=true`, own user-data and cache folders).** `launcher1`:
    the window (2560x1440 capture) shows KNIGHTS CONTRACT, the game row "Ready: Knights Contract (Europe),
    the version this port was made and tested with.", tabs Display / Graphics / Performance / Audio /
    Controls, Restore defaults / Quit / Play; Play (`--launcher_autoplay_ms=12000`) boots to the logos
    (HEXA DRIVE at 26.8 s). `launcher3` (`--options_menu_tab=2`): Performance shows Display type, New
    shaders, Build shaders, no Frame rate row; its hint and the footer no longer mention things this game
    doesn't have by default (SDK: the frame-rate hint follows `game_frame_rate_choice`; the footer's
    "In the game: PC SETTINGS..." is `Options::game_menus_note`, cleared by the app while `kc_pc_menu` is
    off). The settings file the first run wrote next to the test exe was removed afterwards.

28. **Installer and native feel (owner's round 2, 2026-12-18 evening; main 99e752d, SDK 93795978).** The
    launcher (settings tabs before the game) is gone; Forza 3's native setup window (SDK `native_setup`,
    `git cherry-pick 31ea1399 5d4a28e7`: no conflicts) installs the game, `kc_install.cpp` gives it the
    game's values. PC SETTINGS (`kc_pc_menu`) is now on by default: it is the only place for the settings.
    Window title `GetWindowTitle()` = "Knights Contract". First start: the SDK defaults already are
    borderless fullscreen at the desktop's mode (`fullscreen_refresh_rate = 0`); frame rate stays the
    console's 30 (NOTES 26).
    - **Refusals** (`--kc_setup_force --setup_test_choices="<iso>|work\install_refused"`, pages saved with
      `setup_test_snap_dir`, `work/snaps/refuse_*`): Top Spin 3's ISO "This isn't Knights Contract (title
      545407FF)."; a disc image holding our Default.xex with version 0x103 (`tools/make_fake_version_iso.py`,
      under work/) "This is another version of Knights Contract (version 00000103)..."; a text file named
      .iso "This file isn't an Xbox 360 disc image." Install greyed out each time; the install folder was
      never created.
    - **Install** (`install1`: the owner's ISO -> `work\install1\Knights Contract`, shortcuts to
      `work\install1\shortcuts` via `setup_shortcut_folder`, run lock held): 15 s in all on this PC (F:,
      NVMe). Disc extracted: 2,943 files, 6.4 GB. Shader step (installed exe, `--build_shaders`): 1,417
      shaders and 291 recorded pipelines prepared from the game's files, 5,223 pipeline libraries in 2.2 s
      (NVIDIA's own disk cache warm, NOTES 25). gpu.txt: "vendor 10de device 2684 driver 98960000 cache
      234d00ca... NVIDIA GeForce RTX 4090". Icon from the dashboard tile (Gretchen), sizes 16-256.
      Shortcuts (desktop, Start menu) "Knights Contract.lnk": target the installed exe, its folder, the
      icon. Saves, settings, shaders and logs in the install folder (portable.txt -> userdata\).
    - **Later start** (`installed_start1`, started as the shortcut does, no arguments): no window first;
      logos at 3 s, title at 18 s. Window "Knights Contract", WS_POPUP 0,0-2560,1440 = the monitor, desktop
      at 144 Hz (no mode change).
    - **New driver** (`drv1`: gpu.txt edited to driver 98900000, then the installed copy with
      tests/input/tour_short.txt, the first 11 minutes of the tour, after_create save, nothing else
      running): "Updating shaders for your new graphics driver" (Compiling shaders, one bar) came up first,
      rebuilt 5,317 pipeline libraries for 1,348 shaders in 764 ms, rewrote gpu.txt with the real driver and
      went on into the game. Then **0 pipelines built, 0 frames held in 19,796 frames** (boot 1,392, menu
      1,043, opening 8,333, popup 90, play 8,938). Frames over 66.6 ms: boot 2 (170 ms worst), menu 4,
      opening 3 (worst 180), play 1 (86): loading moments, no shader work in them.
    - The SDK log isn't open yet when the setup window runs (OnConfigurePaths): the page PNGs are its record.
    - Not done: the owner's own look at the window and a real driver update; the real desktop / Start menu
      shortcuts (tests only use the test folder).

29. **Round 3: installer additions, keyboard / mouse, prompts (owner's ~19:30 list, 2026-12-18 evening;
    SDK fb81f561, main 8d8848f and after).**
    - **Installer** (SDK fb81f561, `kc_install.cpp`): the window shows the game's art (the dashboard tile from
      the disc's NxeArt package, Gretchen, as soon as a good disc or folder is picked) and uses it as its icon;
      a **Folder...** button takes an extracted game folder as well as an .iso. The right game program in any
      other form than the recommended ISO is accepted with an amber note ("...the right game program, but not
      the recommended dump (an extracted folder), so not tested. It should work the same."); another game,
      version or region is refused: "This isn't Knights Contract version 0.0.0.3 (Europe), the version this
      port was made from. It can't be installed: this is version 0.0.1.3." / "...it's another game (title
      545407FF)." (refuse_ver2, refuse_ts3dir, nodir: Install greyed out, no folder made).
      Folder install with Play (`install2`, build of 20:2x, `--setup_test_play`): 10 s, 2,943 files, 6.86 GB
      (as the ISO install), shaders compiled, gpu.txt and both shortcut folders written, then the game
      opened by itself (title "Knights Contract", stopped by its pid). Pages `work/snaps/install2/`. The done
      page now says "The disc image or game folder isn't needed any more".
    - **Display-sized resolution** (`kc_match_display_resolution`, on): until the player picks a resolution
      in PC SETTINGS (none in knightscontract.user.toml, none on the command line), the internal resolution is
      the smallest 1280x720 multiple covering the display's 16:9 picture: 1440p 2x (exact), 4K 3x (exact),
      1080p 2x (next above), 800p (Deck) 1x. Scripted runs keep the shipped 1x. First try set the scale in
      OnConfigurePaths and did nothing: the scale settings live in the GPU module, not registered yet, and the
      shipped toml's 1 applied when they were ("Setup: display 2560x1440: internal resolution 2560x1440 (2x);
      draw_resolution_scale 1x1", installed start 21:06). Now chosen there and applied in OnFinalizePaths:
      installed start 21:18 (build of 21:1x): "display 2560x1440: internal resolution 2560x1440 (2x)
      (applied); draw_resolution_scale 2x2", and the GPU's "draw resolution scaling is experimental" line
      (written only above 1x; absent at 21:06).
    - **Keyboard and mouse layout** (config, `mnk_mode = true` for players; scripted runs keep the pad only
      unless the command line sets mnk_mode): WASD move, mouse camera, LMB weak attack (X), RMB strong
      attack (Y), Space evade / action (A), F grab (B), Shift lock on (LB, needs GRAW 2's
      `mnk_modifiers_exact = false`; L meanwhile), Q ready special move (LT), E ready witchcraft (RT), R call /
      hold (RB), 1-4 D-pad, Tab combo list (START), Esc pause menu (BACK); the game's own TYPE A layout
      (Controller Setting page: LB lock on, LT special, RB call / hold, RT witchcraft, Y strong, X weak, B grab,
      A evade / action), with the usual PC action-game hands (attacks on the mouse buttons, evade on Space,
      lock-on under the little finger).
    - **Mouse in the game's menus** (`kc_mouse.cpp`, `kc_menu_mouse`, on): while a menu is open the cursor
      is shown (the SDK's mouse look off), LMB confirms (A), RMB and Esc go back (B), the wheel moves up /
      down (D-pad), and LMB / RMB / Esc don't also give X / Y / BACK. Presses go into the pad state the game
      reads (its XInputGetState wrapper `sub_827D4188`), so every menu takes them as its own buttons. None of
      the game's 109 Flash movies has mouse code (no onRollOver / onPress / _xmouse), so pointing at a row
      would need a hand-made row map per screen: not done. "Menu open" = the UI input object was asked for a
      button in the last 200 ms (`sub_821B2BB8` / `sub_821B2C28`) or the title updated (`sub_8218B2E0`).
      Measured (paths1, `kc_log_menu_input` calls/s): the options screens call the UI input 30 times a
      second, the title menu 0 times (its rows move inside its movie), the always-on pad readers
      (`sub_829EF5C8`) 120 a second everywhere: so the title needed its own signal (mouse1 had only the UI
      calls: every click in the title was taken as play). mouse2 (events through `kc_test_mouse`, the same
      listener the window feeds): title wheel down x2 NEW GAME -> OPTIONS, LMB opened it, wheel to System,
      LMB opened the System page, RMB back to Options; Esc on the top Options page does nothing, as B there
      on the console (its footer has no Back). Pause menu (pmouse1, first stage): "menu" from the BACK that
      opened it; wheel and RMB went in as D-pad down / B. Its MAP tab closes with BACK ("Close"), not B, so
      RMB stays (as B on the console) and Esc now gives B and BACK together in menus (backs out of B menus,
      closes BACK ones, as its prompt "[Esc] Close" / "[Esc] Back" says). pesc1 (build of 21:2x): Esc closed
      the pause menu from its MAP tab and from its System tab, back to play ("play" logged 0.5 s after each).
      The first stage's tutorial box then read "Weak Attacks [Left Click] / Strong Attacks [Right Click]" in
      the game's amber (the colour tag shows in that box).
    - **Prompts follow the device** (pmouse1, `kc_prompts = auto`): pause menu footer in pad pictures after the
      script's pad BACK, "[WASD] Move  [Q] Zoom Out  [E] Zoom In  [Esc] Close" after the mouse events, pad
      pictures again after the script moved the stick.
    - **Keyboard prompts** (`kc_prompts.cpp`, `kc_prompts` = auto / keyboard / pad): the game writes
      buttons as tokens ([B0] X ... [B14], 311 uses in fs_text_us.msg: combo list, controls, tutorials,
      menu footers) and its replacer `sub_821A86E8` asks the message table for "replace_text_after_NNNN"
      (dump: `kc_dump_replace_texts`: [B0] -> [[img src="common_button_[Hard_12]_sb_X" ...]], [B12] the
      cursor picture, [C] / [0]-[5] colour tags); [BD] Confirm / [BC] Back use two fixed strings in the
      program (0x820E73E0 / 0x820E7438). With keyboard prompts those become the bound key as text in the
      game's own font, from the keybind_* settings: "[WASD] Select  [Space] Confirm  [Esc] Back  [Tab]
      Close" (prompts_kb1 vs prompts_pad1, Options / Sound / Controller Setting footers). No picture and no
      art shipped; the footer field draws all text white, so the amber colour tag doesn't show there.
      `auto` follows the last device: a key / click / wheel, or a real pad's change with no key held and no
      keyboard / mouse event in the last 300 ms. A text keeps its set until the game builds it again. The
      Controller Setting page's pad diagram is one picture of the pad and stays.
30. **RTX 4090 only (owner's rule, 2026-12-19).** "Moving forward we won't test on the integrated GPU 780M":
    every game run, shader build, tour and measurement uses the RTX 4090. Checked what was done so far:
    all 152 game logs in `work/runs` and the install folders name `Vulkan device 'NVIDIA GeForce RTX
    4090'` (vendor 0x10DE, device 0x2684); the one D3D12 run (logos_d3d12) logs "DXGI adapter: NVIDIA
    GeForce RTX 4090"; Xenia's `work/xenia/xenia.log` names the 4090 too. No script or config sets
    `vulkan_device` / `d3d12_adapter`: both stay -1 (auto), and auto picks the discrete GPU here (Vulkan
    lists 0 = RTX 4090, 1 = AMD Radeon(TM) Graphics; DXGI asks for high performance first). Nothing is
    pinned by index, because indices can change with drivers. Instead `tools/gpu_guard.ps1` reads the
    log a run writes and stops that run, by its process id, as soon as the log names another GPU.
    `run_script.ps1` (so `cold_run.ps1` and `shader_proof.ps1`), `iterate.ps1` (now with its own
    `logs/iterate.log`) and `xenia_snap.ps1` call it and print "gpu: <name>". Checked against fake logs:
    a 4090 line (Vulkan and DXGI form) passes; an "AMD Radeon(TM) Graphics" line stopped the test process.
31. **PC SETTINGS: pending changes, Apply, live settings (owner's round 3 B, 2026-12-19; SDK `knightscontract`
    c49f2f7b / 89169abe / a674ba0a = Forza 3's `settings-model` 645f8180 / 9f207ebd / 53a5ff90, cherry-picked
    clean).** Switch: `kc_pc_menu` (as before). All on the game's own options screen and popup.
    - A page opening (Display / Graphics / Performance) calls `HoldChanges(true)`; Left / Right / A change a
      row with `Choose` only (nothing applied or saved). Back on the top rows: `HoldChanges(false)`.
    - **Apply:** X on the pad, the X key on the keyboard (kc_mouse: in menus the X key gives X; X's play bind
      stays LMB / J). X is read from the pad state the game was given (`kc::PadButtons`, the XInputGetState
      hook), not from the UI input's bits. With a change pending it asks with the game's own Yes/No popup
      (`sub_821ACB00`, the EXIT GAME question's way), caption "Apply these settings?" (message id
      `kc_pc_00002`): Yes `ApplyChanges()`, No keeps the change pending. While it asks, the options screen's
      update is skipped (as the pause menu waits under PC SETTINGS), and the answering press doesn't reach it.
    - **Leaving with a change:** B (also RMB / Esc) and START are kept from the screen while a change is
      pending (`KeepPcKeys`); the same question; Yes applies, No `RevertChanges()`; then the kept press is
      given back to the screen, which goes back / closes as it would have.
    - **Restore defaults:** the page's DEFAULT row keeps the game's own question; Yes = `RestoreDefaults()`
      with the internal resolution at the display's size (`kc::DisplayScale`, what a fresh install picks: 2x
      on this 1440p display), then `ApplyChanges()`.
    - **Footer:** the options footer "[B12] Select  [BD] Confirm  [BC] Back  [B9] Close" gets "[B0] Apply"
      before Close at the message lookup (only while PC SETTINGS is open, so the top rows' own footer, which
      has no Back, stays as it is). Pad: the game's X picture. Keyboard prompts: "[X] Apply", and the gaps go
      from four to two ideographic spaces, else "Close" wraps to a second line (applykb1 vs applykb2).
    - **Live:** `reset_gpu_context` = the GPU's `RequestContextReset` (kc_app.h), so a new internal
      resolution applies at once. The list then holds only the running mode's sizes (1280x720 x1-x4; the
      game has no other mode here). Every KC row applies now: screen mode / display / refresh (the window),
      vsync (presenter reconnect), FPS counter, anti-aliasing, texture filtering (read into each new
      sampler's key), upscaling, sharpening, display type, new shaders. Nothing on these pages needs a
      restart. Not on the pages: frame rate (KC stays 30, NOTES 26), aspect ratio (16:9 only).
    - **Cost of a resolution change:** the rebuild prepares the offline shader libraries again for the new
      scale. Measured (apply1 / apply2, build of 04:22, Graphics page, title menu): first time at 2x on this
      shader cache 7,431 ms (library preparation 6,788 ms: the driver's pipeline cache had nothing for 2x yet,
      381 MB written after); then 1,021 ms (2x), 993 ms (back to 1x), 1,042 ms (2x again), 974 ms (apply3,
      2x); the first time at 3x 26,373 ms (preparation 25,498 ms, 528 MB written after). Start-up
      preparation 690-736 ms for comparison. So: about 1 s once a scale has been drawn on that PC, 7-26 s the
      first time (more for bigger scales). The game holds during it and input in it is lost (apply1's Default
      step), so the test waits 12 s after a scale change; apply3's last two steps ran only after the 26 s.
      An SDK matter (offline shader libraries are made per scale), noted in SDK-FIXES.md; not changed here.
    - Runs (RTX 4090, after_create save, `--input_script_clock_from_first_poll=true`): `apply2`
      (tests/input/pc_apply.txt): footer with Apply; FPS counter Right = pending; X -> "Apply these
      settings?" Yes/No -> Yes "Options: changes applied"; Right, B -> the question, No "changes put back",
      back on the top rows; Display again shows the applied value; Graphics Resolution 2560 x 1440, X, Yes
      "render scale 2 applied now", snaps 2560x1440 after; Default, the game's question, Yes; Resolution
      Right, START -> the question, Yes: applied, the screen closes to the title. `applykb2`
      (pc_apply_kb.txt, `--mnk_mode=true --kc_prompts=keyboard`): footer "[WASD] Select [Space] Confirm
      [Esc] Back [X] Apply [Tab] Close" on one line; the X key asks; Esc on the question = No (still
      pending); X, Yes applied. `applyp1` (pc_pause_apply.txt, first stage, pause menu's PC SETTINGS): the
      popup draws over the options screen (depth 900), X / Yes applied, START with a change / No put back
      and closed to the pause menu, play resumed. `apply3` (build of 04:3x): Restore defaults from 2x gives
      "settings restored to their defaults" with the resolution row at 2560 x 1440 (the display's 2x) and no
      rebuild; Right then makes 3840 x 2160, START, Yes: "render scale 3 applied now".

32. **SDK offline-shaders merged again (2026-12-19 ~04:45, `knightscontract` ae302d19 = merge of `offline-shaders`
    8876a455: 4048f909 pixel shaders branch around the pixel parameters and missing inputs, c5e722c1
    `vulkan_offline_lto_background`, 432b1fac 64 fetch slots, 6306a9e6 29 address bits, c98b69de / 354d0e23
    from GRAW 2; merged clean).** The SDK session measured KC on the 4090 at 3x: title +18% -> +9% over stock,
    menu +19% -> +10%, cold preparation 49 s -> 25.6 s (SDK-FIXES.md, "all ports with offline-shaders").
    - Config: `vulkan_offline_lto_background = true`. It acts only where `vulkan_offline_lto = -1` asks for an
      optimised link, AMD's Windows driver (depth-only draws whose pixel shader can discard; 128-226 ms at the
      draw on the 780M, measured by the SDK session before the 4090-only rule): fast link at once, the
      optimised one in the background. Until the swap such a draw may miss its discard. The log here says "AMD
      depth-only LTO false (background true)": no effect on the 4090. Not checked on AMD (4090 only; the
      owner's AMD / Deck checks are in MORNING.md's SDK part).
    - Checks on the 4090 (runs `applyp2`, `apply4`, same scripts as NOTES 31): first start on the new shader
      code prepared 5,321 libraries in 21,681 ms (the cache's libraries were for the old code), the next start
      760 ms. First stage, pause menu, PC SETTINGS Apply / put back: as in applyp1 (pictures alike, play
      resumed). Title menu PC SETTINGS: Apply / put back as before; the first 2x on the new code rebuilt in
      23,053 ms (libraries 21,604 ms), so the script's Default step fell in it. Session line: 7 libraries made
      while playing (fragment output, 0.0 ms), 28 fast links, 0 optimised links, 0 shaders translated while
      playing, 0 waits for background libraries. Not a performance measurement (other games ran).

33. **HUD map, theme and font for the performance overlay (2026-12-19, for the SDK's `perf-overlay` example;
    brief "Owner's additions (2026-12-19): a performance overlay").** Measured from the game's own movies
    with `tools/gfx_bounds.py` (each movie's placements over every frame of its root timeline, in the
    1280x720 stage), then checked against the game's pictures (build of 04:40, RTX 4090, runs `soak1`,
    `applyp1`, `apply2`, `fr60`). Fractions are of the game picture (16:9), x then y, left-top to right-bottom.
    - **Play** (`FS/ui/indicator/...`):
      | Element | Movie (names) | Picture fraction |
      |---|---|---|
      | Gretchen HP, magic, EXP, frames | indicator_trap_gh (girlHP_*, girlMP_*, hp_*, exp) | 0.000,0.053 - 0.400,0.233 (with the EXP text 0.077,0.174 - 0.374,0.353) |
      | Key / witchcraft icons, lock ring | indicator_trap_gh (key_icon, WC_lock) | 0.767,0.641 - 0.962,0.976 (key_icon's path sweeps 0.271,0.185 - 0.933,0.993 while it moves) |
      | Combo rank and score | indicator_combo (rank, score) | 0.000,0.000 - 0.451,0.753 (rank 0.000,0.000 - 0.238,0.753) |
      | Boss HP | indicator_boss01 (gage) | 0.061,0.706 - 0.599,0.927 |
      | Count-down (fire icons, hand) | indicator_count_down | 0.404,0.045 - 0.545,0.207 |
      | Lock-on / enemy life | utility_lockon_test (lifeGage, todome_l) | follows the target (300x300 movie, placed at the enemy) |
      | Tutorial hint box | menu_message_360 (tutorial_text_body) | text 0.597,0.088 - 0.887,0.296; box seen 0.588,0.073 - 0.896,0.309 (soak1/s00) |
      | Messages and subtitles | menu_message_360 (message_window, caption, body) | 0.100,0.780 - 0.931,0.910; seen: cutscene line 0.143,0.83 - 0.81,0.92, speaker + line 0.117,0.78 - 0.27,0.84 |
      | Button help (info) | icon_infobutton_360 (info_text) | 0.537,0.139 - 0.978,0.855 |
      | Saving / loading icon | utility_autosave_icon | 0.748,0.683 - 0.977,0.997 |
      | Yes / No popup | menu_dialog_360 | 0.310,0.254 - 0.690,0.616 (centre) |
      The first stage's opening shows only the tutorial box, the messages and the popups: the gauges were
      not on screen in any picture up to there (soak1, applyp1 p06, fr60 c299, stage1 p12), so their rows
      come from the movie only.
    - **Menus** (title, options, pause): full-screen movies. Corrected 2026-12-19 (coordinator: the first
      list, only the options screen's page title and footer, missed the title menu's rows, its description
      line and NOW LOADING...). Measured with `tools/text_boxes.py` (bright and warm text joined per line) on
      the game's frames: title menu rows 0.278,0.171 - 0.563,0.699 and description 0.112,0.805 - 0.475,0.847
      (hud219 h01, pcm2 m02); options / PC SETTINGS page titles 0.058,0.082 - 0.476,0.189 and rows 0.230,0.256 -
      0.730,0.682 (menus3 m07, apply2 a01); pause menu tabs and rows 0.177,0.083 - 0.726,0.724 (pcp6 q01/q02);
      tutorial popup 0.234,0.035 - 0.702,0.868 (pcp6 q00); footers 0.212,0.868 - 0.818,0.921; NOW LOADING...
      with the save icon 0.748,0.683 - 0.977,0.997. The top right (x > 0.82, y < 0.25) is empty in every one.
      From the overlay runs (NOTES 36): PC SETTINGS Display's values and arrows reach x 0.925, its footer's Close
      0.94, and NEW GAME's difficulty list (PAGE / SQUIRE / KNIGHT) is at 0.80,0.23 - 0.93,0.42.
      Title screen (ovl169 present_020050, measured by eye: the logo is red, not caught by text_boxes): logo
      with glow 0.130,0.365 - 0.855,0.635, "Press START button" 0.380,0.730 - 0.620,0.792, copyright
      0.265,0.865 - 0.735,0.910 (inside the footers' area).
    - **Cutscenes**: in-engine, subtitles in the message window (above). The movies (.wmv) are full screen.
    - **Free corner, the default: top-right.** In play, top-left holds the gauges and the combo rank, the top
      centre the count-down, the bottom the messages, boss HP, icons and the save icon. Top-right is empty
      above y 0.073 (the tutorial box starts there) and right of x 0.90 down to 0.64. In menus it's free too.
      So: anchor top-right, margins 0.012 of the picture height, one line high (about 0.035 of the height),
      growing left. The full overlay (several lines) covers the tutorial box while it shows. That's acceptable
      in an opt-in overlay, but a two-line limit keeps it above y 0.12.
    - **Other window shapes** (the game draws 16:9 only; the presenter fits it with bars,
      `present_letterbox = true`, safe area 100; no widescreen change in KC): 16:10 (1680x1050, 2560x1600)
      picture at y 0.050-0.950, bars 52 / 80 px top and bottom; 21:9 (2560x1080) picture at x 0.125-0.875,
      bars 320 px left and right (3440x1440: 0.128-0.872, 440 px); 32:9 x 0.250-0.750; 4:3 (1024x768) y
      0.125-0.875, bars 96 px. Output fraction = bar + picture fraction x picture size. With bars, the
      overlay belongs in the bar (top-right of the output): it then covers nothing. Pictures through the game
      at 21:9, 16:10 and 4:3 windows: tests/input/hud_aspect.txt (runs hud219b, hud1610b, hud43b).
      Caveat (found 2026-12-19, runs hud219 / hud1610 / hud43 stretched): a `--window_width` / `--window_height`
      sets the guest video mode to the window's size whenever `video_mode_width` is at its default 1280 (SDK
      xboxkrnl_video.cpp compares with the default), so the game is given a 21:9 mode and the picture is
      stretched to the window. Players don't get this (config `resolution = '720p'`, no window size: the mode
      stays 16:9 with bars). Test windows pass a 16:9 mode that isn't the default: `--video_mode_width=1920
      --video_mode_height=1080`.
    - **Theme** (from the movies and the pictures): the game's hint box is a rounded rectangle, black at about
      60% (inside / outside brightness 0.35-0.43 per channel, soak1/s00), corner radius about 8 px at 720p
      (1.1% of the height), no border line, text padding about 12 px at 720p. Text: white #ffffff for
      messages and menus, #cccccc for the hint box, warm #ffe6bf / #ffe9d2 for "NOW SAVING..." /
      "NOW LOADING...". The game's own colour tokens (`[0]`-`[5]` in the message text, log "kc prompts:
      replace_text_before"): blue #5acbfe, pink #f82298, green #1fc86d, **amber #f9b94f** (`[3]`), yellow
      #FFFF00. Text sizes, 720p units: hint 17 px, messages and footer 20 px, menu rows 22-25 px, HUD number
      20 px (letter spacing 1.5), save text 22 px. At the picture's height H: 17 px = 0.024 H, 20 px =
      0.028 H. Suggested overlay: box #000000 at 60%, radius 0.011 H, no border; labels #cccccc, values
      #ffffff, warnings amber #f9b94f, text 0.024 H (17 px at 720p, 34 px at 1440p).
    - **Font**: FOT-Rodin Pro DB, the game's one font (`$test_font01`, exported by
      `FS/ui/gfxfontlib_jp/gfxfontlib.gfx`, 1,622,211 bytes in the player's extracted files; every movie
      imports it). Stored as a Scaleform compacted font (tag 1005): 7,648 glyphs (ASCII, Latin-1, kana,
      kanji), 256 units to the em, ascent 265, descent 52, leading 62, quadratic outlines. `tools/kc_font.py`
      reads and draws it (the format is in its header; checked by drawing "60 FPS 16.7 ms CPU 12% ...",
      work/snaps/kc_font_test.png, clean outlines). To load it at run time, read the file from the game folder
      (`game/finalizedXbox360/FS/ui/gfxfontlib_jp/gfxfontlib.gfx`; in the recomp it is the same path under
      the extracted game). It has the 8-byte GFX header, then a plain tag (no zlib, `GFX` not `CFX`).
      Find tag 1005, decode the glyphs for the characters the overlay needs into an atlas or meshes, and
      fall back to the built-in font if the file is missing. Nothing is shipped. `system/texture/Font10-16.tex`
      and `halfFont.tex` are bitmap fonts of the engine's debug text (not used by the HUD).


34. **Xbox LIVE screens hidden; input layer (overnight items 2 and 3, 2026-12-19).** Owner (ORDER.md "Night
    2026-12-19"): hide what only opens Xbox LIVE screens.
    - The title's LEADERBOARDS row already became PC SETTINGS with `kc_pc_menu` (NOTES 29). All movies scanned
      for their links: menu_ranking.gfx (the leaderboards) opens only from that row, so nothing else leads there.
    - START at the title showed a system box (XamShowMessageBoxUI, the game's one caller at 0x826911CC): "If you
      start the game without connecting to Xbox LIVE, Leaderboards and other functions will be limited. Start
      game?" Yes = button 0, focus on No. A PC has no Xbox LIVE: the SDK's new `xam_message_box_auto_answer`
      ("text=button;..." with whitespace squashed, matched as a substring; SDK `knightscontract` ac0574de)
      answers it Yes without showing; KC's config sets it for this box only. Console: the box shows every start
      (setting '' for that). Run live1 (07:41, 4090): "XamShowMessageBoxUI: answered 'Yes' without showing";
      START goes to loading and the game's own auto-save note (l02/l03); the old scripts' LEFT and A 4-5 s after
      START fall in the loading and change nothing; the note's A, then the main menu's five rows move and
      describe themselves (l04-l09). Not seen yet in runs: the ranking upload ("Try upload again?") and
      connection-lost messages; item 7's later stages are checked for them.
    - Input layer (graw2 08eec254, dc48749d, 70b45b74, cherry-picked as 23a38348, fa13a26a, 935810b2): Shift
      lock-on with `mnk_modifiers_exact = false` (config, since round 3), pad families. KC's prompts
      (kc_prompts.cpp) now follow the SDK's `rex::input::PromptFamily()`: keys with the keyboard (mnk_mode),
      PlayStation names (Cross, Circle, L1...), Nintendo names by position or by label
      (`hid_nintendo_button_labels`), the game's own Xbox pictures otherwise; `kc_prompts` pins one.
35. **Frame rate study (overnight item 5, 2026-12-19; results to follow).** Engine timing, read from the code:
    hx::System::Main `*(0x82C324F4)` keeps `_deltaTimeFactor` +0x150F0, `_deltaTime` +0x150F4,
    `_deltaTimeRatio` +0x150F8, `_systemTimer` +0x150FC, `_systemCounter` +0x15100, `_frameRate` +0x15104
    (reflection names; offsets 0x10000 | the entry's low half). The engine's constructor (sub_829ECB78) sets
    frameRate 60, dt 1/60; the game's init (sub_82197C90) sets frameRate **30.0** and `_fixFrameRateFlag` 0.
    The engine's frame update (sub_829ECDF0) and sub_8226D448 step a **fixed** dt = factor / frameRate with
    ratio = factor; sub_8231CDF8 measures it (QPC, x factor, capped 0.1 s; ratio = dt x frameRate).
    sub_822A5D08 clamps dt to [1/frameRate, 1/(frameRate - 6)] for a virtual step; sub_82474420 /
    sub_82470CA8 turn seconds into frame counts (x frameRate). So 60 FPS can't be "just draw faster": with
    the fixed step the game would run twice as fast. `kc_probe_frame` (src/kc_probe.cpp) logs every 2 s the
    waits (SleepEx, WaitForSingleObjectEx, the graphics library's wait, QPC, present) with callers, the three
    updates' call counts and the main object's dt / ratio / frameRate.
    - Run probe120 (120 Hz, 08:32, 4090; tests/input/fr_speed.txt): the fixed-step updates (sub_829ECDF0,
      sub_8226D448) are **never called**; the measured one (sub_8231CDF8, called from 8226E314) runs once per
      present. So game time follows the real clock (as NOTES 26 measured), and a faster frame rate doesn't
      speed the game up. Menus: 120 presents per 2 s at 120 Hz = 60 FPS, the GPU waiting ~14 ms a frame on a
      register (vblank): the game swaps every 2nd vblank. Play: 63-68 presents per 2 s (31-34 FPS), the GPU
      idle ~30 ms a frame ("no commands"): the game's CPU side holds play, not the vblank.
    - Frames: the render thread (sub_82257A60) waits for the game thread's next frame (an event, no time-out),
      waits for the previous swap (sub_82257DE0: asks the graphics library, sub_82484F60, with Sleep(1)
      between; ~10 calls a frame in menus, 1 in play), then presents (sub_824853C0).
    - Run probe60m (60 Hz, 10:56): the game thread (the one that measures dt) waits only 20-64 ms per 2 s
      (WaitForSingleObjectEx, 7,440 short waits) and never sleeps; dt 0.033 s, ratio ~1.0, frameRate 30.0. So
      it is **busy on the CPU ~32 ms a frame**: no timer or wait holds it at 30. Next: where that time goes (a
      sampler in kc_probe pauses the game thread every ~1 ms and names its host function from the build's
      symbols: "kc probe cpu", run probecpu).
    - Run probecpu (60 Hz, 11:14; sampler; the SDK session built for ~20 s at ~11:16, so those seconds may be
      disturbed; the same split shows in the clean later runs probefence60 and probetask120): 90-95% of the game thread's samples are in sub_82474638 /
      sub_8247F968 (+ register save / restore, sub_82691978 = the tick count): the graphics library's **wait
      for a GPU fence** (spins until the fence at *(device + 10896) passes r4, 5 s time-out).
    - Runs probefence60 / probefence120 (11:43-11:51; Forza 3 built ~11:50, so the last ~minute of the 120 Hz
      run is disturbed: not used). The fence waits come from the kick (sub_82480AB8 -> sub_8247F968 at
      0x8247FA84, "until the GPU is within 2 fences"). At 60 Hz they take 850-1980 ms per 2 s: the game thread
      is held by the GPU, which swaps every 2nd vblank (the vblank handler sub_82484BE8 releases queued swaps
      at their target vblank) = the console's 30. At 120 Hz in the in-engine scenes they take only 33 ms per 2 s,
      and the game thread instead waits 1,640 ms per 2 s in WaitForSingleObjectEx (6,500 calls from 0x82A13ECC:
      job waits), still 65 presents per 2 s.
    - So above 30 the limit is the job hand-off: two idle worker loops (sub_829EC770, sub_829F6C00) sleep
      `*(float*)(*(0x82C324C8) + 180) / 2` ms when their queue is empty (16 ms at 30 FPS: that float looks like
      the frame time in ms), and the game thread waits for them. Test switch `kc_worker_idle_sleep_ms`
      (default -1 = the game's): run worker120 caps it at 1 ms at 120 Hz. It didn't help (Tried and wrong).
    - Run probetask120 (12:40, 120 Hz, both slots, nothing else building): in play (32 FPS) the task threads run
      ~8,600 tasks per 2 s (sub_829EA190) in only 110-135 ms all told (~14 us each); the game thread runs
      another ~2,200 itself (42-54 ms). So the tasks are not the work. The game thread's waits for their done
      events (0x82A13ECC, ~6,400 per 2 s = ~100 a frame, serial) take 590-1,140 ms per 2 s, ~0.1-0.17 ms each:
      **hand-off latency** (signal, then wake the waiting thread), not work.
    - The rest of the 31 ms frame isn't explained yet: the sampler puts 91-94% of the game thread in
      NtWaitForSingleObject, more than the hooked waits add up to, so it also waits through something not
      hooked (critical sections, or another kernel wait such as KeWaitForSingleObject).
    - **Next:** (1) hook the remaining waits (critical sections, KeWait*, NtWaitForMultipleObjects) to find the
      other half; (2) to remove the hand-off latency, a test switch that runs these small tasks on the game
      thread itself instead of handing them over (the engine already runs some itself, at 0x829EA504), or
      lets the task threads spin briefly before sleeping. Then the stopwatch proof. 60 stays not offered.
    - The parallel-for (sub_829EA458; owner's day list, 13:05): with more than one pool thread it wakes each
      worker, takes a share, then waits for each worker's done event; it has the game's own one-thread path
      (one-thread pool, or r5 = 0). Test switch `kc_jobs_inline` forces that path. The swap queue
      (sub_82484D08) reads the interval from bits 8-11 of its flags (0x264 in play, 0x164 in some menus:
      interval 2 / 1); test switch `kc_present_interval` replaces it.
    - Runs j120 / j60 (13:41-13:54, both slots; tests/input/fr_speed.txt): j120 = 120 Hz + kc_jobs_inline +
      the stack-walking sampler (`kc_probe_stacks`); j60 = 60 Hz + kc_jobs_inline + kc_present_interval=1.
      - j60: menus and the in-engine opening **60 FPS at 60 Hz** (console: 30). In-engine cutscenes and play
        still 31-34 in both runs, so the job hand-off was not the limit either (Tried and wrong).
      - Stopwatch: j60's snaps match j120's at every one of the 16 times through the popup (290 s), and
        yesterday fr120's 60 FPS opening matched fr60's 30 FPS one (same moments): the opening and menus
        keep the game's speed at 60. (fr60 / fr120 can't be put beside j60 directly: their script clock
        started at load, j60's at the first input poll.)
      - j120's stacks, in the cutscenes: 58% of the game thread waits in sub_8235FF68 (< sub_822C8D28 <
        sub_8219EDC8): it takes an object's lock (vtable slot 1), asks its status (sub_826B8B60 -> vtable
        +112), unlocks; the object's state at +212 (7 / 8 = done). 31% more in the event wait helper
        sub_82A13EA8 from callers other than the parallel-for. So the game thread waits ~18 ms a frame for a
        lock another thread holds. Next: the stack probe on every thread (`kc_probe_all_threads`) to see who
        holds it and why so long.
    - **Correction (runs allthr120b 15:57, j60 / j120 again):** the 31-34 FPS stretches are the in-engine
      **cutscenes**, not play. fr_speed.txt and probe_short.txt are nearly all cutscenes (play only the last
      6 s), and "play 31-34" in NOTES 26 and above came from those windows. In the cutscenes the game thread
      waits for the render thread (sub_82A13EA8 < sub_82257D28), and the render thread (sub_82257A60 <
      sub_8225D120 < sub_82361110 < sub_823609A0) spends ~92% sleeping in the **video decoder** sub_826C8718:
      sub_823609A0 is a video player (handle at +356, three Y/U/V textures, state at +212, 7 / 8 = done; the
      "lock object" of the j120 stacks) and its decoder waits for each ~30 fps video frame. That is the
      cutscenes' own pace (the console's too); not something to remove.
    - **Play at 60 Hz with kc_present_interval=1 runs 60 FPS** (j60's walk after the popup, 3 windows at 60.0,
      and j120's at 120 Hz). So what holds play at 30 on a 60 Hz screen is only the game's swap interval 2
      (flags 0x264). Next: the play stopwatch (tests/input/play_speed.txt: the same walk, turn and attacks from
      the paused tutorial popup, snaps at fixed times; runs ps30 stock and ps60 with kc_present_interval=1).
    - **Play stopwatch, runs ps30 / ps60** (16:17 / 16:29, 60 Hz, both slots each): play 30.0 FPS stock, **60.0
      FPS** with every-vblank swaps (worst frame 27.9 ms). From the paused popup the same inputs:
      - straight walks keep their speed: p001-p005 (walk 2 s / 4 s) show Heinrich at the same place, and
        after the rest both runs end at the same door with the same pose (p015 walk back 3 s, p018 idle).
      - **the camera's auto-follow turns about twice as fast at 60**: walking right 1.5 s (p007), the 60 FPS
        camera swung much further (the big tree centred; at 30 the house still at the left). So the follow
        steps a fixed amount per frame. The attacks after it can't be compared (the camera faced other
        enemies; ps60 scored a combo).
      - enemies move differently in every run (their AI), so only the player and the camera are compared.
      - Next: tests/input/camera_speed.txt (camera by hand, left alone, auto-follow), runs cam30 / cam60
        with `kc_frame_rate=60`; then the follow's per-frame step found and scaled by the frame time.
      - The game camera (TaskCameraGame: type registered in sub_82B3E9C0, 3,056 bytes, created by
        sub_82399398, constructor sub_82394210, vtable 0x8210B940; update = slot 11, sub_823946A8, which ends
        in the camera build sub_829E1800) takes **no frame time**: no dt argument, no read of the engine's
        dt fields (main + 0x150F0-0x150F8) in it or in the helpers that read its parameters (sub_82392BC0,
        sub_82390F80, sub_82395F38, sub_82395618, sub_823934C8). Its tuning is data
        (resCameraGame2::GameCameraParam: `_nSideRotSpeed` +124, `_nUpDownRotSpeed` +128, `_fRotSpeedScale`
        +168, field table sub_82B3B8E8; LockOnCameraParam `_posSpring` +76, `_lookAtSpring` +80, sub_82B3C4F8),
        so the 60 FPS fix can be the same tables with per-frame steps halved and blend factors k turned into
        1 - sqrt(1 - k), once camera_speed.txt says which ones step per frame.
      - **Correction, camera test cam30 / cam60** (16:46, both slots, tests/input/camera_speed.txt from the
        paused popup): the camera turned by hand (right stick 1 s, q002) turns the same at 30 and 60; left
        alone (q003) the same; the straight walk (q009, q011) the same. The auto-follow while walking
        sideways (q004-q005) is a little ahead at 60 at 1.0 s and 1.5 s and lands in the same place by 2 s
        (q005_ls2000, q007). So not 2x: ps60's p007 swing came from the fight (enemies, lock-on). The camera
        task does have a frame time, at task + 12: the state blend (sub_8238E8C8 -> sub_8238E7E0, lerp of
        position / look-at / +72 by t) steps t += *(task + 12) / *(task + 1860), and five camera functions read
        +12 (sub_823920F0 x6, sub_823946A8 x3, sub_82390F80 x3, sub_82393FC8, sub_82395618). The small
        mid-turn lead may be one per-frame smoothing or just run-to-run difference (enemies differ every run):
        control runs next (two stock runs side by side, cam30b / cam60b).
      - **Script timers keep their time at 60:** the frame-count helpers (sub_821BF220: +36 = seconds x
        _frameRate; sub_82268218: +44, the same as float bits) are counted down by sub_821BF0E0 / sub_822680E0,
        which subtract _deltaTimeRatio (main + 0x150F8, frame time / (1/30): 0.5 at 60 FPS) or a per-object
        time scale (sub_821BFC88 -> +16) each frame, not 1. And the tutorial hint ("Weak Attacks") appeared
        3-5 s after the popup closed in all four 30 / 60 runs (ps30, ps60, cam30, cam60).
      - **Control runs and the fix (18:31-19:22):** cam30b/c and cam60b/c (two more of each) put all three 30s
        together and all three 60s together: the difference is real, not run-to-run. The dense runs
        (tests/input/timing_dense.txt, snaps every 250 ms; dense30 / dense60) show it: after the right stick is let
        go the camera at 30 keeps turning for a while (into the tree's branches), at 60 it stops at once (close
        behind Heinrich). The camera task's frame step is right at 60 (kc_probe_camera, camprobe60: task + 12 =
        0.0165 s in play, 0.033 at 30), so its blend is fine; the turn speed is not: sub_8239AF90 does
        speed += (stick x rate - speed) x k per frame, k = task + 1888 (copied from the camera parameters by
        sub_823934C8), so the speed rises and dies away twice as fast in time. **kc_camera_time_fix** (on; only
        with kc_frame_rate 60): k' = 1 - (1 - k)^r for the frame's time ratio r (_deltaTimeRatio, main + 0x150F8).
        dense60fix: the camera ends on the 30 run's door view (dense60 faced the wall close up); at 30 it still
        turns a little further (into the branches), so a smaller per-frame step may remain.
      - Subtitle and tutorial hint: Minukelsus' line ends and the "Weak Attacks" hint comes 0.25-0.5 s sooner at
        60 (dense30 a13 / a14 against dense60 a13); not found yet.
      - The Frame rate row works (run pcfr): PC SETTINGS > Performance > Frame rate 30 FPS / 60 FPS, X, "Apply
        these settings?" Yes: "Options: kc_frame_rate = 60 applied now".
    - 60 FPS risk list: sub_821BF220 / sub_82268218 turn script seconds into frame counts (x frameRate);
      sub_822A5D08 clamps a step to [1/frameRate, 1/(frameRate - 6)]; per-task steps use dt and dt x frameRate
      (sub_829C05D8, sub_829F91B0), right at any rate while frameRate stays 30.
36. **Performance overlay (overnight item 4, 2026-12-19).** SDK `perf-overlay` (5848bb4e achievement pop-ups
    off by default, a9128003 the overlay; cherry-picked as 0d3dcc3d, f6ca09c3) and the SDK session's KC
    example (`_shared/perf-overlay/kc_perf_overlay.cpp`, now src/kc_perf_overlay.cpp): the theme and HUD
    areas of NOTES 33, the game's FOT-Rodin outlines read from gfxfontlib.gfx at run time (nothing shipped).
    KC's addition: the screen kind is "menus" while the game polls its menu input (kc_mouse
    `MenuInputRecent`, 300 ms: title, options, pause, popups), else play (in-engine cutscenes keep the play
    areas, which hold the subtitles). The menu areas were corrected from real frames (NOTES 33). PC SETTINGS
    Display has the SDK's "Performance overlay" row (Off / Basic / Advanced, `show_fps_counter` /
    `show_fps_counter_detail`); F2 still toggles it. Proof runs: tests/input/overlay_kc.txt at 1920x1080,
    1680x1050, 2560x1080 and 960x540 windows (16:9 video mode), `--perf_overlay_show_hud_areas=true`
    (08:13-09:17, 4090; pictures work/snaps/ovl*/present_*.png, the window's output with the overlay; `snap`
    pictures are the game's frame without it). 16:9: menus top right clear of every area, cutscenes one line
    at the bottom edge below the subtitles; 16:10: in the top bar (play: the bottom bar); 21:9: in the right
    bar, covering nothing; 960x540 Basic: "30 FPS" top right. Three menu areas were too narrow (Display
    page values, footer Close, the difficulty list) and are widened (NOTES 33). ovlplay219: in play at 21:9.

37. **Wide pictures (overnight item 6, 2026-12-19).** As in Forza 3's port, with the SDK's wide-picture layer
    (origin/forza3 c8dea8d9, 6e7b3cf2, a2f4daf1, ac6c7b2f, re-applied by the SDK session as `knightscontract-wide`,
    cherry-picked; one conflict in launcher_overlay.h, both sides kept). src/kc_wide.cpp, setting `aspect_ratio`
    (16:9 default = the console's picture, nothing changes; auto, 21:9, 32:9, any W:H wider; PC SETTINGS
    Display "Picture shape"). Narrower shapes (16:10, 4:3) keep 16:9 with bars (NOTES 33).
    - 3D: hx::task::Camera +608 auto aspect, +612 aspect, +616 vertical field of view (45 degrees in play).
      sub_829DFBB0 sets +612 from the render size (1280/720); after it, 16:9 becomes the wide aspect. Cameras
      with a fixed 16:9 aspect get the wide one only while sub_829E1800 builds their projection and frustum.
      Vertical field of view, so Hor+. Runs wide219 / wide329: "kc camera ... auto true aspect 2.3704 fov 45",
      the world fills the width in play (w06/w07), no stretch.
    - 2D: the draw log (`--debug_log_draws_ps=*` with `set debug_log_draws_remaining` from the script; runs
      drawlog2d, drawlogplay) gives the Scaleform shaders: 2D12E1F6FA78C277 and D19182BE0951A742 (shapes and
      text), 103B6AAEE41C86E1 (popups and the brightness screen), D3207A360ED87E80 (masks, stencil, no pixel
      shader). All are triangle lists with depth state 00700270 / 00708771 and a row matrix in c0-c3 in twips
      (c0.x = 2 / (1280 x 20)): `:t`. The 3D world draws triangle strips with other shaders; the rect-list
      copies and post passes (71F25153, 0DAA10CA, 22E2D800, 1E6883FC, B6C9863F) stay across the frame. In play
      every 2D draw used a listed shader.
    - Squeezed to the 16:9 middle (ui_squeeze_x = 16/9 / wide), full-width pieces reach the sides
      (ui_wide_fill), frame drawn wider (draw_resolution_scale_x_factor; 21:9 at 720p = 2560 x 720) and shown at
      the wide shape (present_display_aspect). Menus and the title screen sit in the middle (wide219 w01, wide329
      w01).
    - **HUD to the sides (`ui_wide_hud`): off.** The SDK places each draw by its own centre, and KC's
      Scaleform draws text a glyph at a time: at 32:9 the Display page footer read "Confi n", "Ba k" and a
      popup's text left its box (wide329 w02, w05); at 21:9 the difficulty list (PAGE / SQUIRE / KNIGHT)
      vanished. `wide_hud` (default false, testing) turns it on in play only, never while the game polls its
      menu input. Doing it right needs placement per HUD movie (the indicator movies' root offset), not per draw.
    - **Fill to the sides (`ui_wide_fill`): off.** Run wide219c (21:9, 10:40): with HUD-to-sides off in menus
      the popup is whole (w05), but the Display page footer was still stretched and split: its labels are one
      text field nearly as wide as the frame, which the fill treats as a background. Off: menu backgrounds stay
      in the 16:9 middle with black sides; the world still fills the width in play. Run wide219d (11:31): the
      footer is right, and the title menu, Display page, in-engine cutscene, popup and play are right at 21:9.
      The opening (w03) looked stretched but isn't: the draw log 30 s into it (run drawlogmovie, 12:20) is an
      ordinary 3D frame (triangle strips with the world's shaders, the post chain, Scaleform only for text):
      RTM0001 is a real-time movie (in-engine, with its own subtitle files RTM0001*.cshm), so it gets the wide
      view like the world. Item 6 left: HUD pieces at the screen's edges (per movie, not per draw).
    - HUD at the edges, groundwork (day list item 3, 2026-12-19): the first stage has almost no HUD to move
      (soak1, hud_play_check: the tutorial hint box top right and subtitles; no gauges). KC's HUD movies
      (FS/ui/indicator/*: boss gauge, combo, count-down, trap; icon_infobutton_360: the hint box;
      common_witchcraft, utility_lockon_test) are named in data, not in the exe; 127 functions use the
      Flash manager (*0x82C4A8B4). Placing a whole movie needs the SDK to know which movie a 2D draw
      belongs to, but the draws reach it through the GPU command stream after the guest calls that made
      them: so a per-movie marker in that stream (or one shift per movie set from the guest's movie
      display loop, in order with the draws). Next: see which later episodes show gauges (stage tour),
      then find the display loop at run time.

38. **Later stages by script (overnight item 7, 2026-12-19): researched only, not built.** Missions are listed in
    `FS/develop/tool/missionselect.csh` (4 columns x 30 rows, offsets from 0x80): Freiburg 103-105,
    Schwarzwald 1003-1006, Trendelburg 4101 / 4102 / 4201 / 4202 / 4301 / 4302, Brocken 6001 / 6002, others
    9020, promo 9513-9515. The episode start reads `ModFsEpisode::EpisodeData::_startMissionNumber` (a field near
    offset 84). Next: a test switch that sets that number before NEW GAME starts its episode, then one script per
    stage (snap, draw log, error lines).
    - Field table (sub_82AAA2F0 / sub_82AAA5C0): ModFsEpisode +8 `_episodeDataArray[21]` of 128 bytes, +2696
      `_mEpisodeNumber`, +2700 `_mUsedEpisode`; EpisodeData +44 `_episodeName[36]`, +80 `_episodeNumber`, +84
      `_startMissionNumber`, +88 `_nextMissionNumber[10]`.
    - `src/kc_stage.cpp`: `kc_log_episodes` finds the table in guest memory by its shape and logs it;
      `kc_start_mission` replaces episode 1's start mission. Run jump1003b (14:42): one copy, at guest
      0xBEC6129C (physical memory, likely the loaded file), found 7 s after boot: episodes 0-20 start at 0,
      103, 105, 1003, 1004, 1005, 2004, 2006, 3002, 4001, 4004, 4006, 5002, 5007, 5012, 5018, 5001, 6001, 6002,
      6007, 6009. Patching that copy to 1003 changed nothing (NEW GAME still the first stage): the live table
      is another copy, or NEW GAME doesn't read it. Next try (jump1003c): rescan every 5 s and patch every copy.
    - `tests/input/stage_jump.txt`: START skips the opening and its cutscenes; the first stage's fight is
      reached within a minute.
    - **The jump works** (run jump1003c, 16:02, build of 15:01): `sub_8221EC20` (r3 = the game state, r4 = the
      mission; 2 callers, 0x82238420 and 0x822284E8) sets the current mission; kc_start_mission turns NEW
      GAME's 103 into the target there (it is called twice, both changed). Mission 1003 = episode 3: its own
      storybook intro ("... began their journey to the witch's mountain, the Brocken"), the snowy road with
      Gretchen, the Witchcraft tutorials (Unlocking / Equipping Witchcraft), the Witchcraft page in the pause
      menu; no error lines. (The memory patch of the table copy is not needed; kept for the log.) Next: a
      sample of later episodes (tests/input/stage_tour.txt, work/runs_stages.ps1: 2004, 3002, 4001, 5002,
      5012, 6001, 6009, 1005).

    - **Stage tour** (tests/input/stage_tour.txt, one slot, `--kc_start_mission=<n>`, NEW GAME on SQUIRE, ~3.5 min
      each): the first try (ep<n>, 16:58-17:41) opened the Witchcraft page and the map (BACK) and sat there; the
      script now uses START + B pairs only. Runs ep<n>b (17:47-18:22, 4090), no error lines in any:
      - 2004 the burning town (fire enemies; player gauges top left, witchcraft icons bottom right), 3002 a
        night bridge, 4001 a forest of giant roots, 5002 / 5012 ruins in the sand (Minukelsus' tutorial, the
        combo list), 6009 a boss in a fire sky (boss gauge along the bottom), 1005 the snowy road: all in play,
        pictures right, walk / attacks / camera answered.
      - 6001: NEW GAME went back to the main menu and then the title (the first tour's 6001 had reached play):
        not followed yet.
      - The HUD to place at the edges at last has its pieces (2004, 6009): the player's gauges in the top-left
        corner and the witchcraft icons in the bottom-right are one movie (indicator_trap_gh), the boss gauge
        another. No movie reads the stage size (no Stage / safeRect / visibleRect in any .gfx), so none lays
        itself out wider. The test: SDK `ui_wide_hud_by_origin` (each Scaleform element goes to its side by the
        origin of its matrix, c3.x for :t, so a text field's glyphs move together), on with KC's `wide_hud`;
        tests/input/hud_edges.txt at 21:9 off / on (hud219_false / _true).
      - Results: hud219_true moved nothing (KC set ui_wide_hud only in the camera projection build, which runs
        when a camera changes, so in play it stayed off; now once a frame, kc::WideHudTick). Then hud219_on /
        hud329_on: by origin the gauge came apart (its bar's origin is at the left and went to the side, its
        thorn frame's origins are near the middle and stayed) and the bottom-right icons didn't move. Then by
        region (SDK ui_wide_hud_regions, KC: L 0,0-0.42,0.37 and 0,0-0.25,0.76, R 0.74,0.62-1,1; hudr219 /
        hudr329): the same, so the frame's and icons' draws reach outside those boxes. Next: their real boxes
        (debug_log_ui_extents, live now; the input script's set didn't take before: no .lifecycle), run hudlog2.
      - hudlog2 (32:9) logged only 4 draws' boxes; the gauges' and icons' shaders (D19182BE, D3207A36) were "not
        read": their positions are 16-bit integers (Scaleform's shapes and masks), SDK now reads k_16_16 too
        (hudlog3). Their boxes in pixels were right, but the frame fractions were all near the middle: the clip
        x row of KC's Scaleform shaders is c0 (x = dot(c0, pos), c0.x = 2 / (1280 x 20) twips, c0.w = offset),
        c3 is 0. So KC's 2D shaders are `:s`, not `:t` (the `:t` read of c3.x / c(12) gave 0 for every piece: why
        by origin and by region moved nothing or split the gauge). Region L top widened to 0.5 (the gauge's
        tail reaches 0.45).
      - With `:s` and the regions, hudr2_219 / hudr2_329 and hudd_329 (defaults): the whole gauge (frame, bar,
        counter) sits at the top-left corner and the witchcraft icons at the bottom-right; the hint popup, the
        pause menu and the Witchcraft page stay in the 16:9 middle; nothing split. `wide_hud` on by default.
      - Episode 6001 back to the title (run ep6001b): the trace ep6001t (same build, same save) reached its
        cutscene and play, both mission sets made (82238420, then 822284E8). The tour pressed A 3.2 s after
        SQUIRE; the trace 5 s. The early A sent the menu back, so this was the script, not the game; stage_tour
        now waits 5 s.

39. **Hitches, cold and warm (owner's day list item 2, 2026-12-19, build of 15:01, 4090, both slots, nothing else
    running).** `coldday1` = tests/input/tour_play.txt (boot, menus, opening, cutscenes, first stage, 10 min seeded
    play) on an empty game cache (`tools/cold_run.ps1`, `__GL_SHADER_DISK_CACHE=0`; NVIDIA's own Vulkan cache
    stays warm, NOTES 22); `coldday2` = the second start on that cache.
    | run | frames | pipelines built | held | hitches (> 66.7 ms) | worst |
    |---|---|---|---|---|---|
    | coldday1 | 26,932 | 0 | 0 | 17 (boot 3, menu 3, opening 7, play 4) | 106 ms (boot) |
    | coldday2 | 26,966 | 0 | 0 | 9 (boot 3, menu 1, opening 1, play 4) | 101 ms (play) |
    - Preparation at start: 1,417 shaders and 291 pipelines from the game files in 41 ms (cold); nothing built
      while playing in either run.
    - Every play hitch is the same: the command processor waits 66-97 ms for the vblank (`wait_reg_mem_us`)
      with no fence, submit or shader work. The game thread finished a frame a little after its 2-vblank slot
      (33.3 ms), so the swap waits for the next slot (66.7, once 100 ms). About 4 per 10 minutes of play. So
      these are game-thread frame-time misses at the game's swap interval 2, not shader or GPU hitches.
      What made those frames late is not known yet (to look at with the 60 FPS work, NOTES 35).
    - `coldos1` (build of 19:40, `kc_frame_rate=30` to compare with coldday1): the three SDK offline switches on
      (`vulkan_offline_ps_inputs_from_vs`, `_param_gen_variants`, `_vertex_fetch_baked`). 26,061 frames, 40
      hitches (boot 4, menu 3, opening 8, play 25), worst 1,513 ms (opening), 822 ms (play). 90 fragment shader
      libraries made while playing (6.5 s in all, 24-199 ms each, all with the `00064000`/`00060000` key
      variants) against 7 (0.04 ms) in coldday1. So for KC the switches add stalls: they stay off (KC's
      defaults), told to the SDK session. Which switch makes the unprepared variants is not split out.
    - `coldfinal` (build of 19:40, everything at its defaults: 60 FPS, `wide_hud` on, 16:9, offline switches off;
      cold cache): 43,980 frames, 9 hitches (boot 2, menu 1, opening 1, play 5), worst 146 ms (boot), 96 ms
      (play); 0 pipelines built, 7 libraries made while playing (as coldday1), no errors. Play 60.0 FPS (avg
      16.66 ms, worst 18 ms in most 40-frame blocks), cutscenes ~31. Pictures: dialogue, walking, the item popup
      as before. The final check of the finish list.

40. **Glitch sweep at defaults (owner's focus 20:40, item 1; build of 20:42, 4090).** 16:9 and 21:9, same saves.
    - `sw_wide_169` / `_219` (tests/input/wide_check.txt): the title menu, the storybook opening, the first
      stage with the Immortality popup. The script's later steps ran past its 300 s limit (written for an
      older menu flow), so its last three pictures are missing; what it reached matches between the shapes.
    - `sw_ep6009_169` / `_219` (stage_tour.txt, episode 6009, the boss fight): cutscene with subtitles, play
      with the gauges, the witchcraft icons, the boss gauge, a tutorial hint, the DEFEATED box, the Witchcraft
      page. 16:9 as before. 21:9: gauges and icons at the corners whole, hint and boss gauge in the 16:9
      middle, the cutscene Hor+; no flicker, wrong colours, split or stretched pieces in the 24 pictures. The
      21:9 run spent its second half on the Witchcraft page (its START + B pairs fell out of step with the
      hints: the script, not the game).
    - Seen, not a glitch: at 21:9 the Witchcraft and pause pages keep the 16:9 shape and the live world shows
      at the sides (ui_wide_fill off, NOTES 37: the fill split the Display page's footer).
    - Shader stutter (item 2): coldfinal (NOTES 39) at defaults built nothing while playing.

41. **Cold stage tour, every later episode on an empty cache (coordinator 21:20: zero builds in play on a
    first cold boot; build of 22:26, 4090).** `work/runs_coldtour.ps1` / `_coldtour2.ps1`: stage_tour.txt per
    episode with `--kc_start_mission`, each from an empty cache with the driver's cache off (cold_run.ps1).
    - First pass (`ct<m>`, 6 of 8 episodes before I stopped it for the fix): 0 pipelines built, 0 held, but two
      episodes made **vertex libraries while playing**: 4001 (15, 2.6 s in all, up to 753 ms each) and 2004
      (24, 93 ms). All 25 costly ones had one user clip plane in their key (bit 25 of the low word:
      `000000C00200007F`, water and mirror draws); start-up prediction (GetOfflinePredictedModifications) only
      makes the no-plane variant. The other 7 per run are fragment-output parts of 0.0 ms.
    - Fix: SDK `vulkan_offline_clip_plane_variants` (0 = stock; KC sets 1, the only count the game uses):
      every vertex shader also gets its 1...N plane libraries at start, triangle lists only. +504 libraries
      (5,223 -> 5,727), start-up preparation 1.9 -> 2.2 s (cu2004; cu4001 took 16 s, the first start after the
      build with Top Spin 3 recording pipelines beside it).
    - Second pass (`cu<m>`, all 8 episodes, each on an empty cache): **0 pipelines built, 0 held, nothing made
      in play.** The only parts made after start are 7 fragment-output libraries per run, all in the first second
      of boot before the title (0.01 ms each: a link of the render-target formats, nothing compiled). Hitches in
      play: 1 in all 8 (cu2004, 271 ms, the GPU thread waiting for the game's commands, not a shader); worst
      frame otherwise 35-48 ms. cu1005 ran beside my WSL build (CPU load), still 0 hitches.
      | episode | 4001 | 2004 | 3002 | 5002 | 5012 | 6001 | 6009 | 1005 |
      |---|---|---|---|---|---|---|---|---|
      | play hitches (ct -> cu) | 21 -> 0 | 20 -> 1 | 20 -> 0 | 20 -> 0 | 20 -> 0 | 22 -> 0 | - -> 0 | - -> 0 |
      Pictures (cu*): no glitch seen; the script's presses fall out of step in several (menu pages, a GAME
      OVER in 3002), and 6001 ends on the level's own wide shot of the lava cliff.
    - **A test tool cost the episodes' hitches:** in every `ct` run, play had a ~200 ms hitch every 4-5 s
      (600 ms on the Deck, run dk2004nm). `kc_start_mission` scanned all guest memory for the episode tables
      every 5 s for the whole run. It now stops after both mission jumps (kc_stage.cpp). Players never had it
      (the scan only runs with kc_start_mission or kc_log_episodes). Play hitches: 4001 21 -> 0, 2004 20 -> 1
      (271 ms, the GPU thread waiting for commands: the game, not a shader).

42. **First start on the Steam Deck: 2.5 minutes before the first frame, now a setup step (RecompLauncher).**
    - Every cold Deck run (deckcold1, deckcold2, dkinput_a1: no shader cache, Mesa's cache off or not yet
      holding these shaders) prepared the 5,223 start-up libraries in 153-155 s on 6 threads before the first
      frame, with nothing on screen. Warm: 3.4 s. PC: 2 s. KC's own setup window already compiles them in its
      "Compiling shaders" step (a progress bar), but a RecompLauncher copy skipped all of it (the manifest
      passed `--kc_setup=false`).
    - Now: the manifest's `prepare` step runs `knightscontract.exe --kc_prepare=true
      --game_data_root={input:game}` in Easy Setup. It checks exactly that copy (a wrong one prints
      `wrong-input game <reason>`), runs the setup's shader step without a window, and prints `progress <0-1>
      <text>` lines at most twice a second. gpu.txt goes next to the launcher's shader cache
      ({data}\cache), so its "Shader cache" clear action also redoes the step. `start` has no arguments now: a
      launcher copy whose graphics card or driver changed, or whose cache was cleared, gets the "Compiling
      the game's shaders" window before play (RunSetup, as for an installed copy).
    - Measured: Deck, cold, Mesa's cache off (dkprep1, tools/deck/prepare.sh): exit 0 after 189 s, 5,727
      libraries, gpu.txt names RADV VANGOGH. PC: about 3 s. Output: Windows, all lines; the Deck under Proton's
      `wine` directly, 73 lines, exit 0; under `proton run` none (its steam.exe wrapper drops the program's
      stdout: only our test tool starts it that way).
    - RecompLauncher imitation on the release zip (rltest, 4090, tools/test_recomplauncher.ps1 now runs the
      prepare step first): 4 s, 7 progress lines ending "progress 1 Shaders compiled for your graphics card",
      gpu.txt in {data}\cache; the scripted save run and the plain start (no arguments): saves, cache, logs
      and the settings file all in {data} (NOTES 43), the game found from the settings file, no shader window
      on the start after it, nothing written outside {install}.
    - My mistake while testing: a first `--kc_prepare` test with a missing path fell back to the `game` folder
      next to the dev build (FindGame) and compiled into `Documents\knightscontract\cache` (the 4090, ~3 s, no run
      slot). I removed the gpu.txt it wrote; the pipeline file there was rewritten with the same shaders. The
      step now uses only the path it's given.

43. **Native Linux build (owner, 2026-12-19: every port ships one for Linux and the Steam Deck, not Proton).**
    Top Spin 3's / FIFA Street 3's route: `tools/wsl_sync.sh` -> /root/kc in WSL Ubuntu 24.04 (sources, config,
    generated code, Default.xex only), `cmake --preset linux-amd64-relwithdebinfo -DCMAKE_C_FLAGS=-march=x86-64-v3
    -DCMAKE_CXX_FLAGS=-march=x86-64-v3` (Clang 20; the Deck's Zen 2 has AVX2). Port changes: kc_stage's scan reads
    /proc/self/maps; kc_probe's stack sampler is Windows only; the SDK's `SDLAudioDriver::frame_frequency_` is
    `static constexpr` (a `static const` used by reference had no definition: the one Linux link error).
    Binary: RUNPATH `$ORIGIN`, glibc symbols up to 2.38 (the manifest says the build machine's 2.39).
    - Release: `tools/make_release_linux.sh` -> dist/knightscontract-v0.1.0-linux-x86_64.tar.gz (26 MB): AppRun,
      knightscontract + its two libraries, knightscontract.toml, recomplauncher.json, README, VERSION,
      portable.txt, knightscontract.desktop + .png (our own plain icon, no game art), licences. With
      `RUNTIME=<AppImage type-2 runtime>` it also packs the same folder as the AppImage (mksquashfs is there; the
      runtime isn't on this PC). The manifest: `start` / `prepare` programs `knightscontract.exe`,
      `knightscontract-x86_64.AppImage`, `knightscontract`; `system.linux` glibc 2.39, Vulkan 1.1.
    - Writes (RecompLauncher's rules for an AppImage): with RECOMPLAUNCHER_DATA, saves, shaders, the settings
      file (`{data}/knightscontract.user.toml`, the manifest's `config`) and logs (`{data}/logs`, SDK
      `PathConfig::log_root`) all go to the data folder, on Windows too. An AppImage run on its own (mounted
      read-only) gets KNIGHTSCONTRACT_DATA = ~/.local/share/knightscontract from its AppRun.
    - Checked in WSL (no GPU needed): the tarball unpacked to /tmp, `AppRun --kc_check_setup=true` started from
      `/`: exit 0, "Ready: Knights Contract (Europe), version 0.0.0.3". With the launcher's variables: the log
      in {data}/logs, nothing new beside the program.
    - Deck package: `tools/make_deck_package_linux.sh` -> dist/knightscontract-deck-linux (218 MB),
      `tools/deck/run_native.sh` (links the Proton package's game/). Measured: NOTES 46.

44. **Wide key prompts at 16:9 and 21:9 (coordinator 23:00, after Forza 3's [Enter] keycap overlapped its
    words).** KC has no keycap pictures: keyboard prompts are the key's name in the game's own amber text tags
    (NOTES 29), so the game's text layout places them like any word. Runs keys_hint_169 / _219 (hud_edges.txt,
    --kc_prompts=keyboard): the Immortality popup ("Rapidly press [Space]", "[Tab] Close"), the grab hint
    ("[Space] [F] [Left Click] [Right Click] while"), the combo list's right-aligned key rows and "[WASD] Scroll
    [Tab] Close" footer: one space between keys and words, on the text's own line, the same at both shapes. Esc
    shows in menu footers with the mouse menu ("[Esc] Back", prompts_kb1); Enter and Shift are second binds or
    unused by default, same font. Nothing to fix. (keys_menu_169 / _219: prompts_kb.txt fell out of step with the
    newer menu flow and went into NEW GAME.)

45. **Native Linux: heap corruption at the menu, from guest threads exiting (fixed in the SDK).**
    First Deck runs of the native build: `Entrypoint XEX not found: .../game/default.xex` (the SDK's check
    before loading compared the name exactly; the disc has `Default.xex` and Linux names have case: the
    check now matches each part without case, as the game's own file device already did). Then dkncold2 /
    dknseh1 aborted ~45 s in at the menu, `malloc(): unaligned tcache chunk detected` / `unsorted double
    linked list corrupted`, after a burst of 40 to 80 `SEH exception caught in sub_8269EE38 / sub_82698250`
    (never on Windows or Proton). A print of the fault in the signal handler (seh_posix, first 16) showed no
    signal at all: those were not faults. sub_8269EE38 is the game's thread start (calls the thread's
    function, then sub_82698250 -> ExTerminateThread); the menu starts and ends a thread every 4-13 ms. On
    Linux XThread::Exit ends in `pthread_exit`, which unwinds the stack running destructors: `self` in
    XThread::Exit drops the last reference and deletes the XThread, its ThreadState and so the guest's
    PPCContext; the unwind then passes the generated SEH wrappers, whose Linux `SEH_CATCH_ALL` was
    `catch (...)` and so caught the unwind too, and their catch blocks wrote r12 and restored r29-r31 into
    the freed context. Windows' ExitThread doesn't unwind, and its `__except` filter takes only hardware
    exceptions. Fix (SDK): `SEH_CATCH_ALL` on Linux catches only `SehException` (what the signal handler
    throws), the same set as the Windows filter. dknfix1: the whole deck_play script, exit 0, no warnings.
    Top Spin 3 and FIFA Street 3 have the same SDK code and generate the same wrappers (note in the
    shared notes folder, kc-linux-seh-thread-exit.md; SDK e7417549).

46. **Native Linux on the Steam Deck (after NOTES 45's fix; Deck 1280x800, its own TDP and settings).**
    - Interleaved A/B, deck_play.txt, both warm (dkab_nat, A = Proton, B = native, 2 pairs, A B A B): play
      A 58.7 / 56.7 FPS (60 held 78% / 40%), B 58.9 / 60.0 FPS (93% / 100%); paired B - A +1.75 +-2.19 FPS
      (two pairs: not significant on the mean; frames held at 60 higher on native in both pairs). APU power
      in play: Proton 14.0-14.1 W, native 14.2 W (the monitor's mean over the run). Exit 0 on all four, no
      SEH warnings.
    - Cold first boot (dkncold3: empty cache, Mesa's cache off): start-up preparation 5,727 libraries in
      184 s (Proton 153-155 s; the same RADV compiles), then the whole script, exit 0, no errors. Zero
      pipelines built in play (`pipelines=0` on every frame; the 7 fragment-output libraries at boot as on
      the PC). Play 53.3 FPS / 72% held; two hitches in play, 434 ms and 152 ms, both in present (swap_us
      429 / 141 ms, nothing built): one cold run, not seen in the four warm ones; not chased yet.
    - The RecompLauncher prepare step covers the 184 s on a player's first start (NOTES 42).

47. **What the game's own threads do in play on the Deck: both spin on the GPU fence (2026-12-20 05:52-06:05,
    DeepSeek session).**
    - The ptrace switch (`src/kc_ptrace.cpp`, commit 90e72f3) was not in the Deck package yet (built 23:59): the
      first sample attempt (kstk2, and kstk1 which had no stacksample.sh on the Deck) was all
      "Operation not permitted". Rebuilt and pushed the native package with `tools/deck/push_native.sh`; kstk3
      took 40 samples of all threads with eu-stack (run: native, deck_2004.txt without --kc_start_mission, so
      episode 1's play).
    - **[HX] Main Thread (the game's frame thread):** 24 of 40 samples in the graphics library's GPU-fence wait
      `sub_82474638 <- sub_8247F968 <- sub_8247F968 <- sub_8247FA38 <- sub_82257D28 <- sub_8224D5F8 <-
      sub_8226E610` (the spin of NOTES 35: 32 db16cyc + fence/tick checks each call); the other 16 spread over
      the engine's update, render and task code (sub_826A52xx, sub_82881C10, sub_8232FE78, sub_82900908, ...).
    - **Render thread (XThread7B7FF6C0):** 22 of 40 samples in the same fence wait through the present path
      `sub_82474638 <- sub_8247F968 <- sub_8247F968 <- sub_824853C0 <- sub_824853C0 <- sub_82257A60`; the rest in
      scene building / drawing (sub_822E6xxx, sub_822F4xxx, sub_8286xxxx, ...). One sample each in
      KeDelayExecutionThread.
    - **All other guest threads are idle:** XThread1FFD/2FFE/3FFF6C0 (sub_82694658 -> sub_82309518) sleep in
      KeDelayExecutionThread (1 ms ticks); GPU VSync sleeps in rex::thread::Sleep; Kernel Dispatch, WSI threads,
      SDL audio, XMA decoder, Vulkan pipeline threads, libusb: cond wait / poll / futex. (The thread named
      "GPU Commands" in this sample was the presenter thread blocked in drmSyncobjTimelineWait.)
    - So the late frames' "no commands" are the game's main/render threads, and most of their time is the
      fence spin, not game work: exactly the Forza 3 pattern. Built the test switch `kc_fence_wait_pause_us`
      (`src/kc_fence_wait.cpp`, default -1 = stock spin; 0 = yield; N = sleep N us per spin call, REX_HOOK_RAW on
      sub_82474638), A/B on the Deck running (`kcfk1`, deck_2004 + --kc_start_mission=2004, pause 50 us).

48. **Deck experiments after the stack sample (2026-12-20 06:05-06:35, DeepSeek session).**
    - **Episode 2004 play baseline (kcfk1_a1, kchost1_a1, kcfk2_a1; deck_2004 + --kc_start_mission=2004,
      SAVE=1 = after_create save, cache-cold2, native):** 51.4 / 50.5 / 48.2 FPS, 0-3% of 2 s windows at
      60, APU 14.6-14.9 W, **GPU 99% busy at 1490-1600 MHz** (CPU 2.5-2.8 GHz), main thread 102%, render
      thread 76%, GPU Commands 73%, workers ~30%: this crowd fight is GPU-bound at the top clock (NOTES 46's
      59.5 FPS / 93-100% at 60 was deck_play.txt's first stage). So the 59.5 FPS figure does not cover the
      heaviest episode; 2004 needs GPU-work cuts (not found yet), not command-thread cuts.
    - **(Wrong conclusion, see NOTES 69.)** **kc_fence_wait_pause_us=50 (kcfk1_b1): bad.** The run never passed the title screen (script inputs
      missed: 1.8 s stalls every ~6 s, 15 FPS windows, APU 7.5 W, GPU 542 MHz): sleeping 50 us per spin
      call cripples loading/boot and the title. Not usable.
    - **kc_fence_wait_pause_us=0 (yield; kcfk2_b1):** reached play; 50.5 vs 48.2 FPS (A range 48.2-51.4
      across runs), GPU 1538 vs 1490 MHz, APU 14.5 vs 14.6 W: neutral within scene noise (one pair). No
      reason to turn it on; switch stays off (-1).
    - **Host render-target path on 2004 (kchost1_b1, --render_target_path_vulkan=host
      --vulkan_depth_unorm24_off=true):** 49.7 vs 50.5 FPS, GPU 1563 vs 1580 MHz, 14.5 vs 14.7 W: no gain
      for Knights Contract (unlike Top Spin 3's +15 FPS); FSI stays the default. (Log confirms "Using
      host/FBO render target path".)
    - **Slow-swap cold run dkncold4** (cache-cold4, MESA_SHADER_CACHE_DISABLE=true, deck_play, 480 s script):
      shader preparation took 182.7 s at start ("Prepared 5727 pipeline libraries for 1324 stored shaders on
      6 threads"; 1417 shaders / 291 pipelines added from the game in 65 ms); two "fragment output library
      made while playing" (0.03 / 0.04 ms, the known boot libraries). **The two present stalls did not
      reproduce:** no "Slow swap" / "VulkanPresenter: slow ..." line at all; play 51.3 FPS, 69% of 2 s windows
      at 60, worst frame 45.4 ms; menu worst 229.7 ms (loads). One cold run is still not a proof either way -
      the 434 / 152 ms present stalls of dkncold3 remain unexplained (earlier run only).
    - **GPU profile of episode 2004** (kchost1_a1, `--vulkan_gpu_timestamp_buckets=true`, play, FSI): span
      19.4-20.5 ms (buckets overlap): Main 9.3 ms, RtTransfer 6.3, CopyDump 5.8, CopyResolveFast32 5.0,
      TexUpCopy 4.0, TexUpload 3.6, Copy 3.5, PassEntry 3.1, NoPS 2.6, ResolveGap 2.4, SMUpload 1.6,
      Depth 1.3. Host path (kchost1_b1): span 19.8-20.2 ms, same shape (RtTransfer 7.4, Main 9.9): no gain.
    - **Copy-skip switch tried on 2004:** Top Spin 3's `rt_skip_overwritten_transfers` commits (31cee483,
      d2cf6f83, 7ecb539e) cherry-picked onto SDK `knightscontract` (baea1c75; conflict in
      render_target/cache.cpp resolved by taking the incoming cvar block and skip block). Deck A/B `kcskip1`
      running (A default, B `--rt_skip_overwritten_transfers=true`, deck_2004 + --kc_start_mission=2004).
    - **Play-only fence sleep recheck (kcps1, 2026-12-20 12:56, deck_2004 + kc_start_mission=2004, set
      kc_fence_wait_pause_us 50 1.5 s after the play phase starts):** A 52.8 FPS / 60-held 0% / CPU 2511 MHz /
      GPU 1572 MHz 99% / 14.5 W, B 50.6 / 0% / 2569 MHz / 1573 MHz 100% / 14.4 W: no benefit in this GPU-bound
      scene (the pause only helps CPU-bound scenes), stays -1.

49. **PC (RTX 4090) episode 2004 baseline and VRAM (2026-12-20 13:24, `kc_vram1`, deck_2004 + start_mission
    2004, after_create save, PC defaults = host/FBO path):** **play 60.0 FPS, 98% of 2 s windows at 60** (worst
    frame 52.1 ms), so the 48-54 FPS 2004 limit is the Deck's GPU only. GPU memory (Windows counters): dedicated
    VRAM peak **1400 MB** (median 1328), shared 83 MB; process working set ~6.99 GB / private ~7.18 GB from
    6.6 s on (constant; much larger than Forza's 1.86 / 2.9 GB).

50. **Episode 2004 / mission 103 GPU breakdown and upload cost (2026-12-20 14:04-14:40, PC per-draw traces
    `kc_trace1`, `kc_trace2`, `kc_texskip1`, `kc_fast32`, `kc_103loads*`; `tools/trace_report.py`).**
    - **Per-draw trace of a light play frame (PC, 2004):** GPU busy ~4.3 ms: **Main 2.06-2.30 ms (48%)**,
      **TexUpCopy 1.06 ms (23%, 31 calls)**, RtTransfer 0.42, CopyDump 0.22-0.77 (42), CopyResolveFast32 0.13
      (42), TexUpload 0.13 (31), SMUpload 0.12 (25), NoPS 0.09 (269 draws), PassEntry 0.06, Depth 0.03, Copy
      0.001, ResolveGap 0.01. One traced moment had two heavy frames (span 17.6 / 15.7 ms, Main 13.9 / 13.1) next
      to a 4.2 ms frame: the scene has bursty heavy moments (PC stays 60 with the odd drop).
    - **The 31 per-frame texture uploads are resolved-to-RAM render targets re-fetched each frame** (steady-state
      `[texture load]` log, `kc_103loads2`, 200 loads in 140 ms = ~24-31 a frame): 1280x720 depth
      (`k_24_8_FLOAT`) **3-4 times a frame** (the same base re-loaded after re-resolves), 1280x720 RGBA8 x2-3,
      1024x1024 depth shadow map, 640x360, 320x180 x3-4, 160x90 / 80x44 / 40x22 (bloom chain) x2 each: ~18 MB a
      frame uploaded guest RAM -> host images. `texture_skip_unchanged_reloads` cannot skip these (they change
      every frame; GPU-written); it only skips static DXT textures (kc_texskip1: 100+ skips in 70 s, mostly
      1024x512 DXT1 x55 and 64x64/32x32 DXT4_5, the per-frame TexUpCopy count stayed 32): ported to the KC SDK
      (`f8f79c25`, off by default), not a meaningful 2004 win.
    - **`vulkan_direct_resolve_fast32=true` on KC (kc_fast32):** converts 34 of the 42 fast32 resolves to direct
      compute (CopyDump calls 42 -> **8**, CopyDump 0.21-0.23 -> 0.05 ms, but CopyResolveFast32 0.13 -> 0.27 ms
      as the direct dispatch lands there): GPU span 4.13-4.96 vs 4.34-5.14 ms on the same light frames: neutral.
      The other 8 + 16 depth resolves are rejected (`rect-depth-format`). Not enabled.
    - **Deck mission 103 (first burning-village fight) baseline, new build, `kc103_a1`/`kc103_a2`,**
      `--kc_start_mission=103` (episode 1's start = mission 103; deck_103.txt = deck_2004.txt plus four B/START
      presses after the play phase starts to close the Combo List page): **play 51.1 FPS both runs, 60-held 68%
      / 66%, CPU 2739 / 2812 MHz, GPU 1082 / 1148 MHz busy 71% / 83%, APU 12.2 / 11.9 W**; CP waits: no commands
      8.5 ms/frame (0.3x) = the GPU Commands thread waits for the game's threads: CPU-bound, not GPU-bound like
      2004's 48-54 FPS at 14.6 W.
    - **(Wrong conclusion, see NOTES 69: b1 measured the title screen.)** **Fence spin-then-sleep (Top Spin 3 scheme) on KC: bad.** `kc_fence_wait_spin_us` + `kc_fence_wait_pause_us`
      changed to spin 200 us then sleep N us (`kc103_b1`/`b2`, 100 us): **40.9 / 35.4 FPS, 60-held 47% / 19%,
      worst frame 1.9 s / 1.8 s, APU 6.4-7.5 W, GPU 636 MHz** vs the 51.1 FPS baseline: the wait must not sleep
      (the game's threads hold the pipeline together while spinning). Reverted `src/kc_fence_wait.cpp` to the
      original per-call pause (default -1, off).
    - **CPU-flag pack ported to the KC SDK (`5933ac55`, off by default):** `gpu_batch_type0_writes` and
      `gpu_fast_state_register_writes` (same code as topspin3/forza3) in addition to the fetch-skip and
      reuse/push-descriptor flags KC already had. Deck A/B (with `gpu_command_thread_cpu=0` pinning):
      - **kc103c_a1/b1/a2/b2 (A B A B, mission 103):** A: **59.8 FPS / 97% at 60 / CPU 3096 MHz / GPU 1342 MHz
        93% / 14.0 W**, then **51.5 FPS / 69% / 2903 MHz / 1159 MHz 76% / 12.4 W**; B: **59.8 / 98% / 3170 MHz /
        1242 MHz 88% / 14.6 W** and **59.9 / 98% / 3223 MHz / 1277 MHz 98% / 14.9 W**. Both B runs hit ~60 FPS /
        98%; A is bimodal (one 60-FPS run at 14 W, one 51-FPS run at 12.4 W, like the earlier two A runs at 51.1
        FPS / 12 W): the scene sometimes runs in a low-clock state (CPU ~2.9 GHz / GPU ~1.16 GHz / ~12 W) where
        the GPU is 76% busy and CP waits "no commands" 8 ms (game threads slow), and sometimes at ~60 FPS with
        higher clocks (~14 W). Confirm pair `kc103d_a/b`: A **59.8 FPS / 98% / CPU 3139 MHz / GPU 1286 MHz 86%
        / 14.3 W**, B **59.1 FPS / 92% / 3105 MHz / 1218 MHz 97% / 14.6 W**: both in the high state, B not
        faster. So the low state is not reliably fixed by the flags/pin; the evidence for an FPS gain is
        inconclusive (B never ran low in 3 runs, A ran low in 3 of 5). **Decision:** the five GPU-command CPU
        flags (`gpu_batch_type0_writes`, `gpu_fast_state_register_writes`, `gpu_skip_unchanged_fetch_constant_writes`,
        `vulkan_reuse_unchanged_draw_bindings`, `vulkan_reuse_transient_texture_descriptors`,
        `vulkan_push_constants_descriptors`) are default ON on the KC SDK like Top Spin 3 / Forza 3 (same code,
        no regressions seen in any KC run); `gpu_command_thread_cpu` stays **-1 (off)** for KC (no evidence
        for the pin here; d_b with the pin was slightly slower and TS3's pin was negative). Defaults
        validation `kc103final` (new librexgpu-xenosrd.so with the flags default on, deck_103 + mission 103):
        **59.9 FPS, 98% of 2 s windows at 60, worst frame 28.1 ms, CPU 3101 MHz, GPU 1286 MHz 92% busy, APU
        14.74 W, 0 errors.**

51. **2026-12-21 - vertex residency fix, direct debug cvar, vblank lock (SDK `knightscontract` 28ba09b7, pushed):**
    - `VulkanCommandProcessor::WriteRegister` / `WriteRegistersFromMem`: with `gpu_skip_unchanged_fetch_constant_writes` on, an unchanged fetch-constant write now still invalidates vertex buffer residency (write watches do not clear it; in-place dynamic vertex buffer updates were skipped at the same address). Same fix as Top Spin 3 NOTES 55.
    - `texture/cache.cpp`: `vulkan_debug_log_team_profile_background_draws_remaining` declared and read with `REXCVAR_GET` instead of a registry lookup by name on every candidate team-profile binding.
    - `config/knightscontract.runtime.toml`: `vblank_from_display = true` (real 60 Hz vblanks from the display).
    - Smoke check `kc_dec22_smoke` (`tests/input/boot_start.txt`, PC RTX 4090, DLL 28ba09b7 synced to `out/build/win-amd64-relwithdebinfo`): boots to title and through the intro prompts, 0 errors, snaps written. Not re-run on the Deck yet; defaults/Deck numbers above (`kc103final`: 59.9 FPS, 98% at 60, 14.74 W) unchanged by these edits.

52. **2026-12-21 - 120 (smoothed) frame interpolation + host render targets + 4K Vulkan GPU cuts (RTX 4090):**
    - **SDK (`knightscontract`):** ported Top Spin 3's complete `frame_interpolation` stack (exact-frame capture into held presenter output, deferred even-cadence present, frozen vertex/index draw data, rotation slerp + shadow-consistent bone-only blending, `guest_frame_stats_presented`, VRR 2x display lock in `graphics_system.cpp`), plus the `vulkan_storage_image_texture_loads` guard (`texture_key.tiled && pipeline_float_convert == VK_NULL_HANDLE`, deferred `AcquireScratchGpuBuffer`).
    - **Main:** extended `kc_frame_rate` range to `30..120` (default stays `60`), added `"120 (smoothed)"` to `PC SETTINGS > Performance > Frame rate` (`src/kc_app.h`, `src/kc_probe.cpp`; hot-reloads `frame_interpolation` live). Enabled `render_target_path_vulkan = 'host'`, `vulkan_storage_image_texture_loads = true`, `rt_skip_overwritten_transfers = true`, `vulkan_deferred_resolve_clears = true`, `vulkan_scaled_resolve_write_barrier_overlap_only = true`, and `vulkan_submit_on_primary_buffer_end = false` in `config/knightscontract.runtime.toml`.
    - **Verified on RTX 4090 at 4K (`3x3`, borderless fullscreen, `--kc_frame_rate=120`, episode 2004 heaviest combat `deck_2004.txt`):**
      - `kc_120_verify1` / `kc_120_play2004`: `frame_interpolation` active (`96–99%` draw match, `0` jumped, exact frame captured, `0.3–1.0 ms` in-between replay at 4K; menu/steady paint cadence `8.57 ms` avg, `578/600` in `7.5–9 ms`).
      - `kc_120_host2004` (`host` only, 4K GPU cuts off): 4K combat snaps clean, `28.9` guest FPS (`avg 34.62 ms`, `gpu fence 22.57 ms`).
      - `kc_120_host2004_fast` (`host` + 5 Vulkan GPU cuts): **identical clean 4K combat snaps** (`h046/p03/s00`), **`44.3` guest FPS / `88.6` presented FPS (`avg 22.55 ms`, `gpu fence 14.19 ms`, `0` frames `>33 ms` — `-12.1 ms/frame` / `+53%` FPS on heaviest stage)**. Storage-image pipeline hit 32-bit resolves (`index 2`); `load_shader=36` (`storage_capable=true`) fell back due to no shader variant yet (future optimization lead for episode 2004).

53. **2026-12-21 - real frame rates above 60, the game's per-frame steps, the pause menu mapped (code and reading
    only: no game run, no Deck, no timing this round).**
    - **What the owner asked:** the game itself at the display's rate, no slowdown, no made-up frames. So the
      "120 (smoothed)" choice of NOTES 52 is gone from PC SETTINGS and the setup window. `frame_interpolation`
      stays in the SDK as a switch, off.
    - **Frame rate row: 30 / 60 / 90 / 120 / Display rate / Unlocked** (`kc_frame_rate` 30, 60, 90, 120, -1, 0;
      any rate to 360 on the command line; default still 60). New file `src/kc_frame_rate.cpp`. How:
      - The guest vblank runs at the chosen rate (new SDK cvar `guest_vblank_rate_hz`, live; 0 = the video mode's
        60). The video mode the game reads stays 60 Hz. The game's swap interval 2 becomes 1 (`sub_82484D08`).
      - Unlocked: interval 0, no limit (owner, 2026-12-21); `kc_unlocked_max_fps` sets one for who wants it.
      - Above 61 or unlocked, the idle workers' 16 ms sleep is capped at 1 ms.
      - **Not run yet.** Unknown: whether the game's threads and the GPU reach 90 / 120 in play. The only runs at
        120 Hz so far (NOTES 35) kept interval 2, so they show 60. (The "31-34 FPS at 120 Hz" of run
        worker120 were in-engine cutscenes, paced by their video.)
    - **In-engine cutscenes stay at ~30**: each frame waits for its ~30 FPS video, as on the console.
    - **Steps the game takes per frame.** The engine measures its frame (`sub_8231CDF8`) and most code moves by
      it. Read and found right at any rate: gravity and jumps, walking apart from one term, background
      nodes, movies, script timers, the effects system, the follow cameras. Fixed steps found, each now scaled
      by the frame's time (nothing changes at `kc_frame_rate` 30). The spring was run at 60 (NOTES 35); the
      rest are **not run yet, and are on at the default 60 too**:

      | What | Where | Before, at 60 / 120 | Switch |
      |---|---|---|---|
      | **physics (ragdolls, debris)** | `sub_822A5D08` | 2x / 4x too fast | `kc_physics_time_fix` |
      | walking speed | `sub_823D3940` | 2.6% / 3.9% too fast | `kc_step_time_fix` |
      | aiming: turn speed and coast | `sub_823C4910` | 2x / 4x | same |
      | dashes that speed up | `sub_824115A0` | 2x / 4x | same |
      | thrown / jumping arcs | `sub_823CE830` | 2x / 4x | same |
      | head turn and shiver | `sub_8242E578` | 2x / 4x | same |
      | pose blends (0.03 a frame) | `sub_824240C8` | 2x / 4x | same |
      | parts growing, parts changing | `sub_823E13D0`, `sub_82347DB0` | 2x / 4x | same |
      | scrolling screen filter | `sub_82352588` | 2x / 4x | same |
      | last frame's move used as a speed (body thrown, next action, "faster than" test, footprints) | `sub_823D3668`, `sub_823DF4E8`, `sub_823E4950`, `sub_823ED988` | 1/2 / 1/4 | same |
      | camera turn spring | `sub_8239AF90` | 2x / 4x | `kc_camera_time_fix` |
      | rail and circling cameras | `sub_8239A3C0`, `sub_823994C0` | 2x / 4x | same |

      Left as they are, counted in frames but harmless: the camera's 2-frame settle after a cut, the 3-frame delay
      before an effect is deleted, 10 frames after a menu closes, film grain, texture memory
      housekeeping. One to notice: 45 frames after choosing Continue at game over (1.5 s at 30, 0.4 s at 120).
      This list comes from scans of the code, so a step they missed can still show in play.
    - **No slowdown below 60 (item 3):** between 60 FPS and the 0.1 s cap two things slowed the game. Physics
      took at most 1/24 s a frame, so it ran slow below 24 FPS: now it gets the real time, in steps of at most
      1/30 s. Walking lost up to 5% x (30 / FPS): now the console's 0.95 at any rate. Below 10 FPS the
      whole game slows, as on the console.
    - **DeepSeek's unfinished depth-float loads** (`texture_cache.cpp`, `vulkan_storage_image_depth_float_loads`):
      the shader's 20e4-to-float maths is right at a read, including zero and very small values. Finished
      (the switch now works live) and **off**: no run has compared its pictures. Line removed from the
      runtime config.
    - `tools/measure_pc.ps1`, `tools/meas_analyze.py` (DeepSeek's): sound at a read, never produced a result yet.
    - **The game's pause menu** is mapped in `docs/PAUSE_MENU.md`: what opens it, what stops the game (mission
      state 13, not the engine's pause flags), what each tab and row does, what a menu of ours would hide.
    - **To run, in this order** (each from `after_create`, `--log_frame_stats=true`, RTX 4090):
      1. `pc_frame_rate_120.txt`: the row shows all six choices, 120 applies live, the menu reads ~120 FPS.
      2. `play_speed.txt` with `--kc_frame_rate=` 30, 60, 90, 120, -1, 0: FPS in play, worst frame; Heinrich at
         the same place in p001-p005 at every rate.
      3. `timing_dense.txt` and `camera_speed.txt` at 30 / 60 / 120: the camera stops at the same view.
      4. At 30, 60 and 120, side by side: a ragdoll's fall, an aimed turn over 1 s, a dash's length, a thrown
         arc, a head turn. Then at 120 with `--kc_physics_time_fix=false`, then `--kc_step_time_fix=false`: the
         difference must be plain, else the fix is on the wrong thing.
      5. The opening movie and an in-engine cutscene at 120 and unlocked: picture and sound together.
      6. `deck_2004.txt` at 4K, 60: no slow motion when the rate drops.
      7. `deck_2004.txt` with `--vulkan_storage_image_depth_float_loads=true` and `=false`: same pictures, and the
         GPU time of each.

54. **2026-12-21 - the game-style mouse cursor (not run yet).** SDK `menu_cursor.h` (a9788050 cherry-picked), KC's look
    in `src/knights_contract_cursor.h` (cracked steel shard, ember edge, drawn from code). Seen only in the game's
    menus with the mouse used last: in play the mouse is captured, a pad hides it (both the SDK's), and now a key
    press hides it until the mouse moves (`kc_mouse.cpp`). Switches `menu_cursor`, `menu_cursor_scale` (config or
    command line): the PC SETTINGS Display page already has its five rows, so the rows wait for the custom pause menu.
    `frame_interpolation` is forced off at start (`kc_app.h`), so an old settings file can't bring it back.
    To run: title, PC SETTINGS and pause menu with a real mouse at 1080p and 4K: right size, pressed look, no
    cursor in play or with a pad, gone after an arrow key and back on a mouse move.

55. **2026-12-21 - fewer texture-load copies at 1x, and the measuring queue (not run yet).**
    - Episode 2004 samples ~31 resolved render targets a frame (NOTES 50); each went guest buffer -> scratch buffer ->
      image. `vulkan_storage_image_texture_loads` writes the image directly, but only for scaled resolves, so the Deck
      (1x) got nothing from it. New SDK switch `vulkan_storage_image_unscaled_loads` (off): the same load shaders at
      scale 1, which is the plain tiled layout. Cost there now: TexUpCopy 4.0 + TexUpload 3.6 ms of a ~20 ms GPU frame
      on the Deck (buckets overlap, NOTES 48), 1.06 + 0.13 of 4.3 ms on the PC at 1x.
    - `tests/input/trace_2004.txt`: per-draw GPU timestamps at three moments, each with those loads off then on, so one
      run compares them (pictures too). To run at 4K and at 1x; then `deck_2004.txt` on the Deck, off / on.
    - `tools/runs.sh <list>` runs a list of runs through `_shared/game_run.ps1` and repeats one that gave way.
      `tools/measure_pc.ps1` (GPU %, W, CPU cores; `-Affinity 0xFF` = 4 cores / 8 threads) +
      `tools/meas_analyze.py`. First list: episode 2004 unlocked at 720p, 720p on 8 threads, 4K.

56. **2026-12-22 - the port's own pause menu is in** (`kc_pause_menu`, on; `src/kc_pause.cpp` on the SDK's `PauseMenu`,
    8 commits taken from the shared branch pause-menu up to 2ea1879f). How it works: docs/PAUSE_MENU.md.
    - Our `SettingsModel` has `GameRow` (the Frame rate row) and `PathConfig::log_root`, the shared branch has neither, so
      cherry-pick onto ours, never the other way round.
    - The menu reads real controllers only, not the input script's pad, and `snap` never shows it: test with
      `--hid_virtual_pad=xboxone --present_capture_interval_ms=600000` and `set present_capture_burst N`, which saves the next N
      pictures with the menu on them. Such pictures only come while an overlay is drawn; use `snap` for the game's own pages.
    - Run dpause2 (Deck) found two faults, both fixed: the frame (UI 1) opens its page (UI 40) inside `sub_821A9D88`, so the
      page's handle came first and was wiped, and Map, Record and the quits waited for it for ever; and the game's map page
      flashed for a frame when the menu closed (its Flash stays hidden now until its menu is gone).
    - Run dpause3 (Deck, native, 60, window 1920x1080): opens in 2-3 pictures without a frame of the stock menu, the world
      stands still, gauges and hints gone, B resumes without a flash, Map and Record open and B comes back, LB / RB switches the
      settings pages, No and Yes on Quit to Title Screen. After Map or Record the focus is on Resume again.
    - Runs dpause_b and dpause_c (Deck, episode 2004): the Map and Record pages as before, a setting changed and applied, one
      discarded, Defaults asks too, the combo list (START) untouched, Quit to Episode Select, Quit to Desktop with No and Yes (the
      game ends by itself, exit 0). 
    - Run dpause_k2 (Deck, own 1280x800 display, scripted keys and mouse events): Esc opens and closes, arrows, Enter, Q / E, Apply;
      pointing moves the focus, a click picks, a click beside does nothing, right click goes back, also from the Map page.
      dpause_k had the keyboard off (`mnk_mode` is false in scripted runs). **Not run yet**: Windows (`pause_own2.txt`, queued).

57. **2026-12-21 - what episode 2004's GPU time is, read again from `kc_trace1` / `kc_trace2` (PC, 1x, 4.3 ms light frame).**
    - **The HUD copies its depth buffer 10 times a frame.** Direct3D 9 clears a 1280-wide 1x surface as a 640-wide 4x one
      (`SURFACE_INFO` 0A020280 against the drawing's 14000500, `drawlogplay`), and the Flash HUD clears the stencil that
      way for each mask (vs 1E6883FCCDE1F688, `DEPTHCONTROL` 8701: stencil only). On the host render target path that is another render target:
      one full-screen copy there, the clear, one back. About 15 us each at 1x, 148 of the frame's 415 us of copies
      (34 in all); they grow with the pixels, so at 4K about 9 times as much. Menus with masks do the same.
      New SDK switch `vulkan_aliased_stencil_clears` (off, **not run yet**): such a clear is done as a plain clear in the
      render target that holds the memory. The full colour + depth clears go the same way and still cost the copy back
      (`rt_skip_overwritten_transfers` saves the first one); next if this one works.
    - **The texture copies are slow for what they are:** a 1280x720 RGBA8 image takes 5-7 us to untile (TexUpload) and
      67-77 us to copy from the scratch buffer to the image (TexUpCopy, ~50 GB/s on a 4090). 14 of the 31 are that
      size: 1.06 of 4.3 ms. So writing the image directly (NOTES 55) is the biggest single saving known at 1x.
    - Post-processing's full-screen draws are cheap (5-25 us each); the 3D is 2.05 ms for ~930 draws, and no
      shader pair takes more than 330 us of it (4CD129 / D6A88B), so there is no single thing to fix there.
    - To run: `trace_2004.txt` at 1x and 4K (switches off / on at three moments; the end logs what each copy is for),
      pictures of the HUD and of a menu with masks with the switch on and off.

58. **2026-12-21 - Deck runs wait for a free Deck.** Two games at once hung its driver today. `tools/deck/remote_run.sh` now
    waits while any game or compiler runs there (by program name, from Forza 3's script; 30 min, then 75; no SSH answer = busy)
    and prints OVERLAP if one starts during the run; `bench.sh` / `bench_ab.sh` leave such runs out. It no longer kills
    a running knightscontract (could be the owner's). `monitor.sh` averages the power over the interval (0.5 s readings);
    remote_run.sh sends it along each time. Checked: `CHECK_ONLY=1` waits while Forza 3 runs. The rest of a run not yet used.
    Watts measured before this were single whole-watt readings: don't compare them with new ones.

59. **2026-12-21 - Pointing at a menu row takes the focus (`kc_menu_hover`, src/kc_menu_rows.cpp).** Until now
    a click was A for the focused row wherever the pointer was. The movies have no mouse code, but nothing is guessed
    from the picture: `tools/gfx_bounds.py` gives each row's place on the movies' 1280 x 720 stage, and the focus is
    in the screen's object (offsets in the file) or, for the title, the Yes / No box and the continue screen, in a
    movie variable (`menuCursor`, `menuNewgameCursor`, `i_select`; read with sub_8236B050, up to a frame old).
    - Moves are the game's own: the options screen plays the row's label, the lists put the focus on the row
      beside the wanted one and get one d-pad step, the title gets its cursor set and then a LEFT (a key it does
      nothing with), which should bring the help line up to date.
    - A resting mouse never moves the focus; a click beside the rows does nothing; a click on a value's label only
      focuses, on an arrow it changes the value (in the game's own pages A, arrow, A).
    - Rows known: title, difficulty, Yes / No, continue, options and PC SETTINGS, pause RECORD and SYSTEM, Episode
      Select with its list, EXTRA (grimoire, galleries and their tabs, costumes), save / load (one slot at a time:
      its panel is a row, the wheel turns the slots). Not known, a click stays A there: witchcraft, equipment and
      combo pages, map, brightness picture.
    - Checked natively on the Deck with test events (`--mnk_mode=true --kc_log_menu_input=true`, the "kc rows:" lines and
      the pictures): `menu_rows.txt` (drows_title_2: title, options with their pages, arrows, the Yes / No box),
      `menu_rows2.txt` (drows_part2: PC SETTINGS, Display page, its question, difficulty list, LOAD GAME) and
      `menu_rows_hub.txt` (drows_hub_2, drows_hub_3: Data and System tabs, Episode Select, EXTRA, gallery, costumes).
    - The first runs showed: (1) the options' first page closes only with START, so the right button and Esc did nothing
      there; they now give START on it (`MenuBackIsStart`). (2) Episode Select's difficulty arrows weren't clickable; they
      are now. (3) On Linux scripted runs had no mouse at all: `CommandLineMentions` was a stub there, so `--mnk_mode=true`
      was switched off again; it reads /proc/self/cmdline now (drows_title and drows_hub, the first tries, say nothing).
    - No run yet: the continue screen, picking a save slot by click, `menu_mouse.txt` with `--kc_menu_hover=false` (the old
      way), these last fixes on Windows. A real mouse: owner check.
    - Tools of the same evening: `tools/freeze_build.sh <name>` copies a build to work/bins and `bin=work/bins/<name>` in
      a runs.sh list uses it, so queued runs don't block a build; `tools/wsl_build.sh` (Linux build and Deck package under
      build.lock); `tools/deck/locked_run.sh` (one native Deck run per deck.lock).

60. **2026-12-21 - Camera speed at 120 and unlocked: the follow stopped above ~160 FPS.** `camera_speed.txt`, 1280x720, RTX
    4090, FPS drawn in play: cam_30_4 30.0, cam_60_2 60.0, cam_120_4 120.0 (worst frame 13 ms), cam_unl 205-286 (CPU limit: the
    GPU thread waits for commands 1.6-3.4 ms of each 3.5-4.9 ms frame). Pictures: work/snaps/cam_cmp_30_60_120.png and
    cam_cmp_60_120_unl.png.
    - Turning by hand: the same views at the same moments at all four. Walking sideways: the same at 30, 60 and 120, but
      unlocked the camera hardly turned after Heinrich, so the walk after it went elsewhere.
    - Cause: `sub_82398488` turns the camera by the way the target moved this frame (+2240), only from 3 units a frame. That
      is 90 a second at 30 FPS, 360 at 120, 840 at 280: more than a walk. The code list of NOTES 53 had the follow cameras
      as right at any rate; wrong.
    - Fixed with `kc_camera_time_fix`, along with two more in the same camera: `sub_82398640` (holding still while the target
      fidgets: averages over 32 frames against units a frame) and the tilt's way back to its default (`sub_82395F38`, +2372:
      a fixed share a frame, twice as fast at 60). Runs camf_unl (137-207 FPS) and camf_60: the same views as
      cam_60_2 at every step, the sideways walk and what comes after it too (work/snaps/camf_cmp.png). 240 is queued.

61. **2026-12-22 - Walking speed at 30 / 60 / 120 / unlocked, and frames lost at 120.** `play_speed.txt`: dplay_30, dplay_60
    (Deck, native), play_120, play_unl (PC, 1280x720, RTX 4090). After 2 and 4 s of walking Heinrich is at the same place at
    all four; the fight after it goes its own way each time, so later pictures can't be compared
    (work/snaps/play_cmp_30_60_120.png, play_cmp_unl.png).
    - FPS drawn from the first step on: Deck 30.0 and 60.0 (worst frame 34.4 and 18.8 ms); PC 120: 100.5 on average, 90-120;
      unlocked: 162, 146-193 (worst 25 ms), the GPU thread waiting for the game's commands 3.6-4.8 ms of each frame.
    - So 120 seems to lose frames the PC can make. Not because late frames wait for the next vblank: see "Tried and wrong".
      The two runs weren't timed ones (`-Timing`); 2004 at 120 and unlocked is queued as such.

62. **2026-12-22 - No vibration in tests on the Steam Deck (owner).** `tools/deck/run.sh`, `run_native.sh` (with an input script)
    and `prepare.sh` start the game with `--hid_rumble_enabled=false`; `remote_run.sh` copies those scripts over before every run,
    so an older package can't bring vibration back. The default (on) and a player's setting stay: playing without a script
    isn't touched. The log says "Controller vibration: on / off" at the start (run dmouse_old: off).
    - A run could go on for ever: d2004n_on had no script on the Deck (only the package brings them) and played on for 20
      minutes until the coordinator saw it. `remote_run.sh` now copies the script over, `run_native.sh` / `run.sh` refuse to
      start without it, and every run has a time limit kept on the Deck (`timeout`, and the unit's RuntimeMaxSec): 77 = it hit
      that (run dlimit, 60 s).
    - `deck_2004.txt` never reached play on the native Deck build (d2004_on, d2004_off, d2004n_on_2: title and movies, not
      results): with a start mission the first frame, and so the title, comes 3 s later, and the START at 24 s was half a
      second early. It and `trace_2004.txt` now wait for the auto-save message and the main menu (`pressuntil`, `waitpixel`).

63. **2026-12-22 - Episode 2004 on the Deck, native, 720p internal, 1920x1080 window, 60 chosen: 51.3 and 52.0 FPS drawn** (d2004_on2, d2004_off2,
    the same settings in effect; 2 min of play, 5 % of the 2 s windows under 43, 13.0 W). The GPU thread waits 1-2 ms a frame
    for the game's commands and hardly for the vblank: the GPU is the limit there.

64. **2026-12-22 - `vulkan_aliased_stencil_clears` and `vulkan_storage_image_unscaled_loads` on: episode 2004 on the Deck 50.6 -> 56.5 FPS**
    (native, 720p, 60 chosen; frames drawn, 2 min of play; the GPU is the limit).
    - Whole runs, FPS: both off 51.3, 52.0, 48.6; stencil 54.7 (55.4 in dc_sten2, but that one died and went back to the title:
      not a result); loads 51.6, 51.6; both 56.5, 56.4 (dc_both2 ends in a game over). Watts the same, about 13.
    - In one fight, unlocked, changed every 5 s (`ab_2004.txt`, `tools/ab_2004.py`, dab1 + dab2, 61 windows of 2 s): off 19.6 ms, stencil
      18.5, loads 17.3, both 17.6. The windows of one setting differ by up to 3 ms, so loads against both says nothing.
    - Picture: `pic_ab.txt` + `tools/pic_ab.py` take the same paused scene with each on and off. Run dpic (Deck, 1x): three scenes
      identical to the pixel, redrawn each frame (the frame time changes with the switches). The Map page moves by itself; no
      difference beyond that, and 31 ms a frame there falls to 19 with both. On the PC at 4K the same (run menus4k, 3840x2160):
      identical to the pixel.
    - PC at 4K, unlocked, in one fight (run unl4k, `ab_2004.txt`, 720p x 3): off 14.6 ms, stencil 13.1, loads 14.3, both 12.9 (29 windows of
      2 s): **68 -> 77 FPS drawn**, GPU 99 % busy, so the graphics card is the limit there. The loads switch does nothing above 1x.

65. **2026-12-22 - faster tests** (ORDER.md, 03:10).
    - Episode 2004 at 120 on the PC, 720p: run late120_off 96.2 FPS drawn over 2 min, 80-110 in the thick of the fight, 120 once
      it calms down; the GPU thread waits 5-9 ms a frame for the game's commands there, so the CPU side is the limit. One
      stretch of 20 s went down to 17-60 FPS with frames of up to 187 ms: other programs on the PC (NOTES 67). late120_on is no result: the
      character died and it measured the title screen from the middle on.
    - The same unlocked (unl720): **116.6 FPS drawn, 84-160**, worst frame 104.5 ms, GPU 46 % busy, 2.7 cores: the GPU thread waits
      4-8 ms of each 6-12 ms frame for commands. So the CPU caps it, not a timer. Queued: where the game's threads spend it
      (`cpu720`: kc_probe_frame, kc_probe_stacks, kc_probe_all_threads).
    - A run that isn't where it should be ends at once with 78 and "NOT IN ITS SCENE": any `waitpixel` / `pressuntil` that times out.
      Pixel 1114,583 = 138,123,138 (tolerance 30) is the spell orb of the gauges: there in every good 2004 picture looked at,
      missing in every run known to have missed play. The 2004 speed scripts look for it before "phase: end" too.
    - `kc_test_full_life` (off; test runs only): Heinrich's and Gretchen's life stay full, found through the game's script calls
      (manager `*(0x82C32494)`, + 188 and + 192, life at + 2396). Works (unl4k): the fight lasted the whole two minutes. The log
      says "kc test: life kept full".
    - `menus_2004.txt`: the menu, settings, mouse, keyboard and picture checks in one start, with a shorter way in (START
      through the movies until the gauges are there). START only from 18 s on: tapped during the logos, the main menu ignored A
      afterwards in 2 of 3 Deck runs (ddepth2, ddepth4; both ended by themselves with 78). The rest is **not run yet**: on Windows the menu heard no pad without --input_backend=sdl.
    - `runs.sh`: "s" lines share the PC with another port's run (`-Share`).

66. **2026-12-22 - `vulkan_storage_image_depth_float_loads`: the next big GPU saving at 4K** (off until the PC run has passed).
    - Run trace4k (PC, 4K, episode 2004, GPU time stamps of 2 frames at three moments): with the stencil switch and this one a
      frame takes 14.0 / 15.2 -> 8.0 / 8.4 ms, 12.9 / 12.5 -> 7.4 / 9.2, 13.6 / 13.1 -> 9.0 / 7.6. The depth picture's copy from buffer
      to texture (TexUpCopy, 3.4-4.0 ms) is gone; the stencil switch halves the render target copies (2.4 -> 1.2 ms). Off and on
      are a few seconds apart, so the drawing itself differs too (Main 4.1 -> 3.0 ms in the first pair).
    - Steam Deck (native, 720p, unlocked, `depth_2004.txt`, switch changed every 5 s; runs ddepth, ddepth5, ddepth3): 18.9 -> 17.6 ms,
      17.8 -> 17.3, 17.2 -> 16.7; together 97 windows of 2 s, **55.2 -> 58.4 FPS drawn**.
    - Pictures on the Deck: nine paused scenes; on and off next to each other are identical to the pixel. In two of them some
      far scenery faded out a few seconds into the pause, just as the switch went on, and stayed gone with it off again; with on
      first (ddepth3) nothing changed.
    - **Not run yet:** the same script on the PC at 4K (`depth4k`, queued). If it passes, on in the shipped settings.
    - What is left of an 8 ms frame at 4K: drawing 3.0, texture loads 1.5, copies out of EDRAM 1.2 + 0.8, render target copies 1.2.

67. **2026-12-22 - what limits episode 2004 on the CPU, and the biggest saving found so far** (nothing of it built yet).
    - **The 20 s dip of late120_off was not the game.** From 02:56:54 to 02:57:25 the whole processor was busy (up to 100 %, 147 W
      against 75), the game's own share fell from 2.5 cores to 1.3 and back. Which program is not known. `tools/meas_analyze.py`
      now reports "OTHER PROGRAMS busy" (more than 6 cores beside the game) and the FPS without those seconds. unl720 and unl4k
      had company too (up to 8 and 14 cores): repeat unl720 before quoting it as the CPU limit.
    - **Menu checks on the Deck, one start (run dmenus): all pass** - settings applied, defaults, discarded; keyboard and mouse; Map
      and Record; Quit to Desktop with No and with Yes (exit 0). Pictures the same with all three GPU switches on and off.
      `locked_run.sh` now takes the game's own quit for a good end (dmenus still says rc=1). Windows still to come (menus4kb).
    - **CPU on the Deck** (runs ddepth3, ddepth5, dperf; unlocked): the game's main thread uses 100-106 % of a core all through the
      fight; GPU thread 60 %, render thread about 40 %, four more 28-32 % each. So the main thread is full there.
    - Profile (dperf, 60 s of the fight, `RUN_ENV=PERF=1`; SteamOS has perf, user code of our own process only, no setting changed):
      no hot spot. The biggest function of the main thread is sub_822E94C8, about 5 % of that thread; most are far below. dperf says
      78 because the fight was over when the last check came; the profile ended a minute earlier. The report by thread and with
      callers was fixed afterwards: **not run yet** (`dperf2`, perf_2004.txt; stopped for the pause).
    - **Cause to try first: every guest register goes through memory.** The recompiler's options that keep them in C++ locals
      (`non_volatile_as_local`, `non_argument_as_local`, `cr_as_local`, `ctr_as_local`, `xer_as_local`, `reserved_as_local`) are all off, here
      and in the four sibling ports. How much it saves is not measured. `skip_lr` stays off: our hooks read ctx.lr.
    - `tools/check_locals.py` reads the generated code and lists the functions that rely on a register passed through ctx
      (38,444 functions, 2 minutes, one core). What has to be right before it can be switched on:
      - sub_8269B060 / 8269B0B0 / 8269B270 / 8269B2BC / 8269CFA0 / 8269D238 are the register save / restore helpers, but scanned entries
        without a name hide that, and the option finds them by name (`__save...` / `__rest...`). Name them in
        config/knightscontract_scanned.toml: savegprlr_14, restgprlr_14, savefpr_14, restfpr_14, savevmx_14, restvmx_14. (The last two and
        the fpr pair are read from their callers and position, not checked instruction by instruction.)
      - The two non_* options only together: the helpers take r12 / r11 from the caller.
      - About 230 small functions read r12 as their frame (exception funclets): r12 must stay in ctx for them (codegen `r()`:
        not local when `fn.sharesRegisters()`), and it has to be checked that all of them are marked so.
      - sub_8269BF94 (stack probe, r12), sub_8257AC08 (r11), sub_8267B490 (ctr), sub_826A11C8 (r11) and nine callees with f0 (sub_82851738,
        sub_829E9B28 ...): look at each; then sub_82A2F6C0 / sub_82A2FA08 (v32-v63) and about 25 video functions around sub_82A4xxxx-82A5xxxx and
        sub_8277ED20 that use v14-v31 without saving them (sub_82A57A08 gets v23 / v25 / v29 / v31 back from sub_82A57880).
      - cr0 in the list is only mfcr saving a register nobody reads: harmless.

68. **2026-12-23 - hidden test runs, and registers in locals prepared** (built and tested without the game).
    - **Hidden runs.** SDK 2b1c856f (`test_run_hidden`) is in the build work/bins/hid1223: 99 steps, no error. `tools/runs.sh` starts the game only
      through Top Spin 3's `work/pc.py` with that switch, silent and without vibration, and refuses a build that doesn't know it. The scripts
      themselves refuse too when called directly (`tools/hidden_only.ps1`, exit 72; tried on five of them). `post_input.ps1` finds a hidden
      window by its class: Windows' "main window" of a process is empty for one. **Not run yet:** any of it with the game.
    - **A build that did nothing said "exit 0"**: Git Bash turns `cmd /c` into a path, so cmd opened and closed. `tools/build.sh` now only
      believes a line that the build itself writes at its end.
    - **Registers in locals, the generator** (SDK commit 2da15d55 on the shared SDK, 9747d7f4 here; off by default): each function is asked.
      Registers stay in ctx for the save / restore helpers, functions with exception scopes, funclets, callers of funclets and of setjmp, and
      for every function that passes a register on outside the calling convention or takes one. The generator finds those itself
      (`register_flow.cpp`): it follows each register through all functions and calls. The SDK session's review had shown that compiled code does
      this too (Top Spin 3: v92 through three functions). The generated function says why ("// Registers in ctx: ...").
      config/knightscontract_locals.toml only holds four functions that reach theirs through a pointer.
    - Here: 34,633 of 38,520 functions use locals, 534 are kept in ctx by the search. It finds what three readers found by hand: the video
      decoder keeps constants in v64-v72 across calls (nine functions), and the stack probe takes its size in r12.
    - **Proof without the game:** off = all 38,520 functions the same to the letter (`tools/locals.sh same`). 1,505 instruction tests, 24 of them
      new: 1,503 pass with and without locals, the same 2 fail in both and are known; with planted faults 268 fail (`tools/locals.sh test`).
      `tools/check_locals_code.py`: no rule broken. The trial program is built (work/bins/loc_on), 57.1 MB instead of 68.2.
    - Read, with a second opinion on each: waiting loops are safe (guest loads are volatile), callbacks, hooks, fibers and setjmp too.
      `PPCRegister x{}` clears only the first byte of the union; the locals say {.u64 = 0}.
    - Open: how much faster it is (work/lists/n2.txt, old and new in turns; both sides built from one tree).
    - **Second review by the SDK session (21:48): no function of this game or Top Spin 3 decided wrongly, may run; four gaps closed since**
      (8b340837; on the shared base 45158a02): a store only saves a register that still holds the caller's value; kept registers changed below a call, also
      through pointers; changes that must not get past a function in ctx for another reason; warnings that name the reader. Measured on both
      games: apart from exception code nothing changes an r or f register for good, only v14-v31 and a few from v64 up.
      `tools/locals_all.sh <label>` runs the whole trial: generator, tests, new code, checks, both programs, memory test.
    - **Corrected generator run over the game (22:29, kc_l9):** 1,512 of 1,514 instruction tests pass with registers in ctx and in locals (the two known
      failures), the planted faults fail 274; options off: all 38,520 functions identical; on: 540 in ctx (534 before), 14 functions differ from the
      reviewed build, rules kept. `cror a,b,b` disassembles as `crmove`, which the generator doesn't know; no such word in this game or Top Spin 3.
      Four warnings about readers without a setter: sub_82968AE4 is dead code (its only branch comes from 0x82968AD0, which nothing refers to); the
      other three were traced on 2026-12-23 and are false alarms too, so nobody has to be listed (45158a02 is approved by the SDK session):
      **sub_822529F0** (r14 r15): the only reader is `setjmp`, eleven calls further down, which stores every register for longjmp to put back.
      **sub_825C04C0** (f26-f30): the ways past the constants all go through the game's shader compiler error, sub_8257AC08 -> sub_8257AA58 -> longjmp, which
      never returns. **sub_8277ED20** (v14-v19, v58-v62): read only if r7 is 0, on a way that is only taken if r7 isn't 0; nothing in it writes r7.
    - **What the last reader found in the machine code** (counted in the object files, not timed; the 152 functions of the Deck profile, weighted):
      on Windows locals make them 18 % shorter. **On the Deck expect less:** there the compiler already keeps much of ctx in registers
      (loads of such registers 4.7 % of the instructions, stores 10.2 %, most of them cheap). So a gain on the PC says nothing about the Deck.
      Half of the Deck's removable stores are condition registers, ctr and xer: those three options alone would be a stage with little risk.
    - **Why Windows is so much worse: perhaps one flag.** `-fasync-exceptions` is on for every generated file (generated/rexglue.cmake), but only 63 of
      the 170 files hold a function with exception scopes. Not proven; `tools/flag_test.py` compiles a few files both ways and counts.
      If it is the cause, all ports gain on Windows without any change to the generator.
    - A risk only a run can show: the new code has 616 instructions that change guest memory in place (`or [mem],x`), the old one had none.
      The handler for device registers doesn't know them ("Unable to decode MMIO" = crash). Only sub_827E91D8 of those 366 functions names a device address.
    - The instruction tests are compiled with strict floating point, the game's code is not. So they say nothing about reordered float code.
      Not tested either: locals on Linux.
    - **A possible second step** (two other projects do it, PLAYBOOK G3): keep *all* registers in locals, r1, r3-r10, f1-f13 and v0-v13 too, and store the
      changed ones before each call and load them again after it. That needs no trust in the convention, so also no search; but it stores and loads
      more at calls. Ours leaves the arguments in ctx and costs nothing at a call. Best of both: ours for what the convention covers, theirs
      for the arguments between two calls. Only worth it if the first step shows a clear gain.

69. **2026-12-23 - three speed ideas prepared (PLAYBOOK part G), and an old mistake found** (nothing run in the game yet).
    - **The "stalls of the fence wait" were our own test switch.** Runs with `--kc_start_mission` searched all guest memory for the episode table
      every 5 s on the game's main thread: 0.2-0.3 s on the PC, 1.0-1.3 s on the Deck, 1.8 s with the processor clocked down. Of the Deck's logs 0 of
      25 runs without the switch have such stalls, 48 of 61 with it. They made the title and menus stop and go, so button presses at fixed times
      missed. kc103_b1, "40.9 FPS with spin-then-sleep", **shows the title screen in every picture** (work/snaps/kc103_cmp.png). So NOTES 48 and 50
      prove nothing about the fence wait. Players never had this: the switch is for tests. The search now takes 2 MB a frame.
    - **G7, fence wait:** `kc_fence_wait_pause_us` = N sleeps N us between checks, now only after `kc_fence_wait_spin_us` (200) of spinning; a new wait is
      recognised by the stamp the game puts on it. Off (-1). To decide on the Deck: `ab_fence.txt` at 60 FPS (off and 100 us in turns of 12 s;
      `tools/ab_watts.py` reads watts and clocks). Passed: fewer watts, no lost frames, and the processor clock looked at: a thread that rests can
      pull the clock down.
    - **G5, memcpy and memset by the host** (`kc_host_memory`, off; src/kc_memory.cpp). sub_8269AB30 is the library's memcpy (upwards only, returns the target),
      sub_8269B110 its memset. In dperf 5-6 % of the listed samples of the main and render threads, 10-11 % of two others. As hooks, not
      through `[rexcrt]`: that can be switched while playing, needs no new generated code, and leaves the odd cases to the original (copying upwards
      onto itself, device registers, the 0xE0000000 border). No memmove found that uses them. `tests/memory_test.cpp` compares both without the
      game (built with the next build). To decide: `ab_host_memory.txt`, 720p unlocked, off and on in turns of 5 s.
    - **G4, `skip_msr`, on paper:** no list of this game needs the lock. All 528 places enclose exactly one atomic operation with no other memory
      access in it: 403 counters, 19 exchanges, 1 bit, 105 compare-and-exchange. The 32 of those that belong to lists and queues (16 functions,
      e.g. sub_8229ACA8, sub_82A0C248) read their pointers *before* they take the lock, so it never protected them from A-B-A, here or on
      the console. What the lock also does is keep the game's counters waiting for the GPU thread and the handle table, which use the same
      one. So worth a trial after registers in locals; it needs new generated code, the instruction tests and many starts.

70. **2026-12-23, 22:00 - Linux preset v3, the night's hidden checks** (written, not run yet).
    - `linux-base` said x86-64-v2; the Linux builds so far got v3 on the command line (NOTES 43), but a new folder would have been v2, without fused
      multiply-add. Now v3 in the preset, and `tools/wsl_build.sh` configures each time and checks the cache: an existing folder keeps its old flags.
    - `play_2004.txt` (2 min of the fight, a picture every 10 s, paused pictures before and after) and `depth_pics.txt` (the picture part of `depth_2004.txt`)
      can share the PC. `tools/runs.sh` leaves the seat for a minute after each shared run. `tools/run_check.py <run> [<run>]` looks for trouble in logs.
    - **`-fasync-exceptions` is not worth taking off** (kc_flags, `tools/flag_test.py`, counted in machine code, nothing run): without it the test files have
      0.5 % fewer instructions and memory accesses with registers in ctx, 0.8-0.9 % fewer with locals. Locals themselves: 6 % fewer instructions, 22 % fewer
      memory accesses; in the four hot functions counted 1-26 % and 19-39 %.
    - **Both programs built** (kc_l9, 22:54): 57.1 MB with registers in locals, 68.2 MB without. `kc_memory_test`: the host's copy and fill give the same
      bytes as the game's in 200,000 calls and are faster at every size from 16 bytes to 16 KB (beside a build, so no exact figures; 1 KB: 370 -> 12 ns copy).

71. **2026-12-24 - no bands in Knights Contract** (question from the coordinator: GRAW's merged bands took 14-15 W down to 9-10 W on the Deck).
    Read from logs we already had, nothing run. 13,600 logged draws (drawlogplay: the first stage in play, about 800 draws a frame; drawlogmovie, drawlog2d):
    the window offset is 0 in every one, and no run of 12 draws comes twice in a frame. The scene is 1280x720 without MSAA, colour and depth
    together 7.4 MB, which fits the 10 MB of EDRAM. Every draw on a 4x MSAA surface is a single point or a 3-vertex rectangle, no scenery (rectangles
    are the usual fast clear; the points not looked at). Episode 2004 (trace4k): every logged pass starts at 0,0, every logged copy reads 1x. So
    `vulkan_merge_bands` has nothing to merge here. Not looked at: other episodes and boss fights.

72. **2026-12-24, 2:21 to 3:20 - registers in locals run in the game; the Deck with the package of 2026-12-22** (then everything paused for Twisted Metal).
    - **Registers in locals: the first run in the game passed** (PC, `kc_on_play_2`, program l8_on, hidden, 60 FPS setting): boot, menu, the whole fight of episode
      2004, pause; 16 clean pictures, no fault, no new kind of warning. Exit 78 only because the fight was won after about 1:45 and the next scene had begun; the
      script's last check looks for the fight's gauge. No speed figure: other programs kept the PC 98 % busy. `kc_on_play` before it was ended by a false alarm
      in pc.py after 95 s, while 1,349 shaders were being prepared (57.7 s beside that load; once per shader cache). **Not run: the program with registers in ctx (l8_off).**
    - **Deck, mission 103, the first village fight** (`fight_103.txt`, 76 s of play, `tools/play_parts.py`; every picture shows play in the village), the side
      before G3 / G5 / G7:

      | Setting | Runs | FPS | Slowest frame | Watts | Processor / graphics clock |
      |---|---|---|---|---|---|
      | 60 | df103_60a, b, c | 60.0, 60.0, 60.0 (every 2 s window) | 17.7, 32.3, 17.7 ms | 13.56, 13.43, 13.59 | 3345-3454 / 1053-1143 MHz |
      | unlocked | df103_0a, b, c | 81.1, 80.9, 78.2 | 32.6, 28.0, 31.5 ms | 15.02, 15.10, 14.93 | 2714-2760 / 1537-1574 MHz |

      Unlocked it is NOT plainly limited by the processor (as NOTES 50 says of an older build): graphics 83-100 % busy at nearly full clock, the main thread full too (104 %),
      the command thread waits 2.5-3.6 ms a frame for the game and 4.7-5.8 ms in the swap. Both share about 15 W. NOTES 50's 51.1 FPS runs are not
      comparable: longer script, a scene without a fight at the end.
    - **G7, fence wait with a 100 us sleep: slower in all three runs, no watts saved** (episode 2004, off / on in turns of 12 s): dfen60a 18.02 -> 18.78 ms, dfen60b
      17.83 -> 18.43, dfen0 (unlocked) 17.19 -> 18.09; watts 14.52 -> 14.55, 14.94 -> 15.03, 14.86 -> 15.41 (4 to 8 readings a side). Stays off on the Deck.
    - **Depth switch in turns of 12 s at the 60 setting: undecided.** ddep60a 18.78 -> 18.27 ms, ddep60b 17.87 -> 18.13; watts 15.06 -> 15.26, 14.92 -> 14.78. The fight
      itself changes more than that from turn to turn. NOTES 66 (turns of 5 s, 97 windows, 55.2 -> 58.4 FPS) stays the better measurement. For the next one: short turns,
      off / on / on / off (GRAW's way). In these runs too the fight was over before the end, so the last turns may show the next scene.
    - Episode 2004 doesn't hold 60 on the Deck: 54-56 FPS at the 60 setting, at 14.5-15.3 W.
    - **Profile** (`dperf2` episode 2004, `dperf103`; 60 s, unlocked, our own code only), share of all samples: main thread 30.9 / 30.6 %, command thread 18.1 / 16.2, render
      thread 13.3 / 14.5, four more 7.5-9.2 each. No hot spot: the biggest function of the main thread is sub_822E94C8 with 4.0 / 3.3 % of it, then sub_8269AB30, 822ECB98, 822E3CB8,
      822E4070, 829AA730. About 95 % of the main thread is the game's own translated code: what makes all of it cheaper (registers in locals) fits better than single
      functions. **Callers failed again:** perf records them, but finds no way up the stack (every function has the same value with and without its callees), although the program has
      `.eh_frame`. The samples lie on the Deck (`runs/dperf2.callers.data`, `dperf103.callers.data`). `KNIGHTSCONTRACT_ALLOW_PTRACE` + stacksample.sh is the other way.
    - `remote_run.sh` ends our run within seconds when a game is started from Steam (tested with a stand-in: seen after 2 s, our game gone after 4). `tools/deck/turn.sh`: one lock for a whole turn.

## Test loop

- `tools/iterate.ps1`: codegen, build, short run.
- `tools/run_script.ps1 -Script tests\input\<x>.txt -Name <run> [-Save work\saves\<s>] [-GameArgs ...]`:
  own user-data folder per run, `snap` pictures in `work/snaps/<run>/`, log in `work/runs/<run>.log`.
  `tools/grid.py <run>` makes a contact sheet.
- RTX 4090 only, never the integrated Radeon 780M (owner, 2026-12-19; NOTES 30): the run tools print
  "gpu: <name>" and stop a run whose log names another GPU.
- Before each run: no more than two games running on this PC (other sessions run GRAW 2, Top Spin 3,
  Forza 3); wait if two are running.
- Build: `bash tools/build.sh <label>` (in turn with the other ports; builds the SDK runtime too). Runs: `bash tools/runs.sh <list>`, hidden only (NOTES 68).

## Tried and wrong
- Showing late frames at once above 30 FPS (`kc_late_swap_now`, in 8210255, taken out again): the game's swap flags already say so
  (0x264 / 0x164, threshold 100 percent; "kc probe swap flags" in the old logs). Deck, episode 2004 at 60: 51.3 with, 52.0 without.
- Running the parallel-for's items on the game thread (`kc_jobs_inline`, run j120 / j60) to lift play above
  ~32: no change in cutscenes or play; the game thread's main wait is a lock (NOTES 35).
- Thinking the idle workers' 16 ms sleep held play near 30 above 30 Hz (NOTES 35): capped at 1 ms
  (`kc_worker_idle_sleep_ms=1`, run worker120, 12:04, 120 Hz) the workers slept 1 ms and play stayed 31-34 FPS;
  the game thread still waited 1,735 ms per 2 s on the task threads' done events. (Corrected in NOTES 35: those
  windows were in-engine cutscenes, so the run says nothing about play. The cap is used above 60 now, NOTES 53.)
- Taking the opening (RTM0001) for a video stretched at 21:9: it's a real-time movie drawn in-engine (NOTES 37).

- Running `devenv.bat` by bare name from a background shell: not found. Use its full quoted path.
- Taking the first scanned address list as is: jump-table bases split functions (NOTES 2).
- Looking for the LIVE box in `snap` pictures: they never show the SDK's overlay (NOTES 5).
- Recording the Windows audio mix: other sessions' games are in it. Use `audio_dump_wav` for ours and
  `work/bin/proc_audio_capture.exe` (tools/build_proc_audio_capture.ps1) for Xenia.
- Closing the first stage's tutorial popup with A / B (fps_phases.txt until 2026-12-19): only START closes it,
  so that run's "play" phase was the popup (NOTES 10).
- Comparing Xenia screen copies while a system prompt is open: Windows dims them (NOTES 12).
- Driving Xenia by keyboard: it reads real key state with its window focused; not done on the shared
  desktop.
- Thinking the "damaged" message came from the device data or free-space checks (sub_8223B958): those are
  for other commands; the result code of the enumerate decides it (NOTES 6).
