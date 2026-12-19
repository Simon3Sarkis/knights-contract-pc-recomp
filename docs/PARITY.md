# 1:1 checklist (Stage A)

"Works" means seen working in this port; "matches" means compared against the Xbox 360 (Xenia set for
accuracy, or console footage). The owner signs off on the gate.

Runs: `tests/input/*.txt` with `tools/run_script.ps1`. Pictures: `work/snaps/<run>/`, logs:
`work/runs/<run>.log` (local only, they hold game pictures).

## Front end and menus

| Item | Status | Evidence |
|---|---|---|
| Logos: BANDAI NAMCO Games, BANDAI, HEXA DRIVE | Matches Xenia (timing and picture) | NOTES 3, `logos_vk_fix1` |
| Title: "Press START button", copyright line | Matches Xenia (whole-frame mean within 0.5 of 255) | NOTES 3, 12 |
| Attract movie | Works | NOTES 2 |
| Xbox LIVE warning (system box, focus No) | Works | NOTES 4 |
| Fresh profile: "No save data present... Create?" | Works | NOTES 6, `create1` |
| Create save, auto-save note, "Saving content" | Works | NOTES 7, `menu3` |
| Existing save loads at start | Works | NOTES 8, `newgame2` |
| Main menu, difficulty list | Works | NOTES 7 |
| LOAD GAME: slots, cancel box | Works | NOTES 13 |
| OPTIONS: Sound, System (Brightness card, camera, subtitles, tutorial), Controller Setting | Works | NOTES 13 |
| LEADERBOARDS without LIVE: "You need to be signed into Xbox LIVE..." | Works | NOTES 13 |
| Pause menu: Episode Select, ALL RESULTS, OPTIONS, EXTRA, SAVE slot list, QUIT | Opens and works (QUIT and EXTRA not entered) | NOTES 17 |
| Title / menu music: plays about 28 s, then silence until the next screen | Matches Xenia | NOTES 14 |

## Game

| Item | Status | Evidence |
|---|---|---|
| Opening movie (RTM0001.wmv), fade to white then black | Plays | NOTES 8-9, 16 |
| First in-engine cutscene | Plays | NOTES 8 |
| First stage, play: tutorial popup (START closes it), walk, weak / strong attacks, enemies | Works | NOTES 9, 11, `stage1` |
| Every stage, boss, cutscene (62 WMV + in-engine) | Not checked | |

## Areas of the gate

| Area | Status | Evidence |
|---|---|---|
| Picture | Logos and title match Xenia; brightness card steps even; rest not compared (Xenia can't be driven here). Renders at the console's 1280x720 by default; 2x, 3x (4K) and 4x (5K) are clean with the half-pixel switch off (no edge lines or bands; edges differ from 1x no more than the middle); the game's 1080p mode draws 720p, as on the console; small green specks on character outlines at 1x and 2x, not yet explained | NOTES 3, 12, 13, 21, 23 |
| Movies | Opening (RTM0001) and attract (MOV0001) play; 60 others not checked | NOTES 9, 16 |
| Audio | No underruns, no empty frames, no clipping, real time over 6.5 min; title music length matches Xenia; level 4.2-4.7 dB below Xenia from the SDK's normalised stereo fold (prevents clipping) | NOTES 14 |
| Timing / frame rate / 50 Hz | 30.0 FPS everywhere measured (every second 60 Hz vblank); Xenia 29.9-30.1 FPS; no 50 Hz mode in the code | NOTES 10, 12 |
| Input | Pad via scripts (system boxes included) | NOTES 4 |
| Saves | Create and load work | NOTES 7-8 |
| Shaders (Stage B) | Every used shader found or caught (182 of 182: 171 from the player's files, 11 compiled by the game). First start on an empty cache: 1 pipeline built in a 16-min tour (was 236), second start 0; with the SDK's offline mode (now the default) 0 built on the first start, worst hitch 76 ms | NOTES 18, 25 |
| PC SETTINGS / EXIT GAME (Stage B, `kc_pc_menu`, on by default since the installer) | Main menu and pause menu (System tab, second page) work: the game's own options screen with Display / Graphics / Performance pages, its own Yes/No; Yes closes the game | NOTES 24, `pcm2`, `pcs2`, `pcp7` |
| PC SETTINGS pending changes and Apply (Stage B, `kc_pc_menu`) | A change waits for Apply (X / X key, "[X] Apply" in the footer), asked with the game's Yes/No; leaving with a change asks the same (No puts it back); DEFAULT keeps the game's question and applies the defaults (resolution at the display's size); every row live, the internal resolution through a GPU state rebuild (~1 s; 7-26 s the first time at a scale on a PC) | NOTES 31, `apply2`, `applykb2`, `applyp1`, `apply3` |
| Installer (Stage B): disc check, extract, shaders, icon, shortcuts, driver-change update | Works: wrong game / version / file refused; install 15 s; later starts go straight in; faked new driver -> update window, then 0 pipelines built in 19,796 frames | NOTES 28, `install1`, `drv1` |
| Installer round 3: game art and icon, folder or ISO, "not tested" note, plain refusals, Play opens the game, display-sized resolution (`kc_match_display_resolution`) | Works: folder install 10 s, same 2,943 files; another version / game / no game refused with the brief's wording; the game opened after Play. display match 2560x1440 -> 2x applied (installed start 21:18) | NOTES 29, `install2`, `refuse_*2` |
| Keyboard / mouse (Stage B, `mnk_mode` on for players, off in tests) | PC action-game layout on the game's TYPE A buttons; console: pad only | NOTES 29 |
| Mouse in menus (`kc_menu_mouse`) | LMB confirm, RMB / Esc back, wheel up / down, cursor shown in menus; console: no mouse. Title and options screens checked | NOTES 29, `mouse2` |
| Keyboard prompts (`kc_prompts` auto / keyboard / pad) | The game's [B0]-[B14], [BD], [BC] button pictures become the bound key as text ("[Space] Confirm"); pad = the console's pictures | NOTES 29, `prompts_kb1`, `prompts_pad1` |
| Xbox LIVE start box (`xam_message_box_auto_answer`) | Answered Yes without showing (a PC has no Xbox LIVE); console: "start without connecting to Xbox LIVE?" every start | NOTES 34, `live1` |
| Button prompts by controller family (SDK input layer) | Keys / PlayStation / Nintendo names / Xbox pictures from the device in use; console: Xbox pictures | NOTES 34 |
| Performance overlay (PC SETTINGS, F2; off by default) | Game's font and colours, clear of the HUD and menu text, in the bars where there are bars; console: none | NOTES 36, `ovl169`, `ovl1610`, `ovl219`, `ovlsmall` |
| Picture shape (`aspect_ratio`, default 16:9) | 21:9 / 32:9: Hor+ world, menus and HUD in the 16:9 middle; console: 16:9 only. HUD at the edges not yet | NOTES 37, `wide219`, `wide329` |
| Frame rate above 30 (Stage B) | Not offered: at 120 Hz play stays ~32 FPS (menus 60). Game time follows the real clock; play is held by the game thread's CPU side, not vblank | NOTES 26, 35, `probe120` |
| Stability | No crash in any run; longest 26 min (10 min of play, then pause menus); memory 2.2 -> 3.2 GB, flat in menus. Hitches up to 421 ms, 23 of 32 from first-use pipeline builds (Stage B shader prep) | NOTES 17 |
| Content | Not checked | |
