# Knights Contract (Xbox 360, Europe) PC port: plan

## Resume here (2026-12-23, 22:00: the hidden checks of the night have the coordinator's word)

Rules: `_shared/ORDER.md` from "2026-12-23 16:15" on, last part "the night's test order". Runs only hidden and only through `tools/runs.sh`
(NOTES 68); builds only through `tools/build.sh <label>`. Work since then lies on the local branches `wip-pause` (this repository) and
`wip-pause` / `locals` (SDK clone). Nothing of the SDK is pushed until the owner has answered the licence question.

**Tonight, beside others, starts by itself when the PC is ours, no end time** (`work/lists/start_night.sh`: `first.txt`, then `rest.txt`).
Both programs from one build (kc_l9, 22:54): `l8_off` = registers in ctx, `l8_on` = in locals. Results: NOTES 70.

| Run | What it decides | Passed when |
|---|---|---|
| `kc_on_play` (first) | Does the game run with registers in locals? | comes to its end, no TROUBLE line (`run_check.py`), pictures of the fight. Then `touch work/lists/l8_ok` |
| `kc_off_play` | The same with registers in ctx | no kind of warning that only one has, pictures show the same things |
| `kc_off_menus`, `kc_on_menus` | Does the pause menu work on Windows by pad, keys and mouse, hidden, in both? | exit 0 (ends by its own Quit to Desktop), 15 menu pictures as in the Deck run dmenus, all 13 key and mouse actions sent, GPU switches at 4K: 0.000 % different (`pic_ab.py`) |
| `kc_depth_pics` | `vulkan_storage_image_depth_float_loads`: same picture at 4K? | on / off 0.000 % different where on / on is |
| `kc_mem_try`, `kc_fence_try`, `kc_perf_try`, `kc_rates_try` | Do the scripts of the quiet blocks reach their end? No figures | exit 0 |

If keys and mouse do nothing in the menu runs but the pad works, that is the hidden mode, not the menu: it goes on the list below.

**Speed: quiet blocks A (40 min) and B (30 min).** Off for the night of 2026-12-24 (the owner plays); the coordinator gives a new time, probably in the
morning. Nothing starts by itself. Then: `work/lists/start_speed.sh a|b HH:MM` (the end); it refuses while `owner-plays.txt` or a `quiet-*.lock` is there or
`work/lists/l8_ok` is missing.
- **Block A** (`speed_a.txt`, 9 runs, a fourth pair if there is time): registers in locals, 3 pairs (`ab_pairs.py`: clock, load, others beside each) of 76 s of the 2004 fight at 720p unlocked (passed: less time per frame in all
  three, the slowest 1 % not worse); `kc_host_memory` (G5) and the depth switch at 4K off / on inside one run (`ab_2004.py --names off,on`); the
  fence wait (G7) at 60 (`ab_watts.py`: watts, busy processors, no lost frames; the Deck decides).
- **Block B** (`speed_b.txt`, 4 runs): `kc_cpu720` (own work of the main thread over 85 % = go on with registers; waits over 30 % = first a map of who
  waits for whom, PLAYBOOK E4); `kc_rates60` / `kc_ratesunl` ("Unlocked" as the PC's default: same scenes, same moves, `rates_cmp.py`); `kc_loc_open`
  (the opening with registers in locals, against kc_rates60).

**Steam Deck, 2026-12-24 after GRAW, about 3:30, 2 hours at most, the package of 2026-12-22 03:17** (`tools/deck/turn.sh work/lists/deck_turn.txt 120`, one
deck.lock for the whole turn; starts on GRAW's word = `work/lists/deck_go`, or from 3:30 when the lock has been free for 3 minutes). None of it has run yet.
- `df103_60a-c`, `df103_0a-c` (`fight_103.txt`): second heavy scene, limited by the processor: time per frame and watts before G3, G5, G7. Only windows
  whose pictures show the fight count.
- `dperf2`, `dperf103`: where the processor time goes, by thread and with callers, in both scenes. Not a speed figure.
- `ddep60a/b` (`ab_depth12.txt`): the depth switch at 60, off and on in turns of 12 s: watts, lost frames.
- `dfen60a/b`, `dfen0`: G7 itself, already in this package (`kc_fence_wait_pause_us` -1 / 100, only switched during play): watts at 60, time per frame unlocked.
- Not in this package: `kc_host_memory` (G5) and registers in locals (G3). They need a new Linux build.

**The next Linux build** configures itself for x86-64-v3 each time (preset and `tools/wsl_build.sh`); not built yet. The Deck folder had v3 by hand already
(NOTES 43), so the Deck's old figures stay comparable in this point.

**Dropped:** `unl720` (its answer, the 720p limit, is worthless: other programs ran beside it, and the owner has lowered the processor clock
since; the locals test measures both sides anew).

**Needs a visible window: a time the owner chooses.** The look of the cursor and a real mouse; fullscreen, the display row and the refresh rate row;
sound; a real controller; the setup window and RecompLauncher (`tools/test_recomplauncher.ps1`); pictures against Xenia; one final speed figure in
fullscreen at 4K.
**Needs the queue's help first:** the test with 4 cores / 8 threads. The queue puts every run on processors 8 to 31 and moves it back every 2 s.

Unfinished work, most valuable first:
1. **Guest registers in locals** (NOTES 68): built and tested without the game; the SDK session reviews 2da15d55.
2. **Move to the shared SDK** (docs/SHARED_SDK.md): the list is written, waits for the coordinator's word.
3. Deck 2004 at a locked 60 (58 FPS unlocked with the depth switch, before the Linux code model change).
4. Small: after Map / Record the pause menu's focus goes back to Resume. Needs a way to open the menu on another row (SDK request).

## Update (2026-12-20 14:55, DeepSeek later session): PC baselines, 2004/103 traces, skip/fast32/fence/sleep, CPU flags

- **PC (RTX 4090):** episode 2004 runs **60.0 FPS** (98% at 60, worst 52 ms) and uses **1400 MB dedicated VRAM**
  (kc_vram1): the 48-54 FPS 2004 limit is Deck-only. PC VRAM is in the same class as Forza's 1.38 GB (host/FBO
  path; not attributed further yet).
- **Deck mission 103 (`--kc_start_mission=103`, new `deck_103.txt` = deck_2004 inputs + B/START to close the
  Combo List page):** 51.1 FPS both baseline runs, 60-held 68%/66%, CPU 2.74-2.81 GHz, GPU 1.08-1.15 GHz 71-83%
  busy, **APU 12.2/11.9 W**, CP waits "no commands" 8.5 ms/frame -> **CPU-bound** (the game's threads), unlike
  2004's GPU-bound 48-54 FPS at 14.6 W.
- **Per-draw GPU traces (PC, 2004/103):** light frame ~4.3 ms = Main 2.0-2.3 + TexUpCopy 1.0-1.5 (31-32 uploads
  a frame, ~18 MB: resolved-to-RAM render targets re-fetched: 1280x720 depth x3-4, color x2-3, 1024x1024 depth,
  640x360, 320x180 x3-4, bloom chain) + RtTransfer 0.42 + CopyDump 0.22-0.77 + TexUpload 0.13 + others; bursts
  reach 15.7-17.6 ms. Uploads are genuine per-frame content (texture_skip only catches static DXT textures: 100+
  in 70 s, per-frame upload count unchanged). `vulkan_direct_resolve_fast32` converts 34/42 fast32 resolves
  (CopyDump 42 -> 8 calls) but the direct dispatch costs the same: GPU span neutral (4.13 vs 4.34 ms).
- **Fence spin-then-sleep (TS3 scheme) on KC: worse** (40.9/35.4 FPS, worst frame 1.9 s on mission 103):
  reverted `src/kc_fence_wait.cpp` to the original per-call pause (default -1). On KC the wait must spin.
- **SDK `knightscontract` 5933ac55 (pushed):** texture_skip_unchanged_reloads + diagnostics (off),
  gpu_batch_type0_writes, gpu_fast_state_register_writes (off until the Deck A/B kc103c decides).
- **Still open:** 2004 GPU cuts (uploads/resolves are the cost; needs a deeper resolve->fetch shortcut), KC above
  60 FPS on PC (written 2026-12-21, not run yet: NOTES 53), cold present stalls, AppImage runtime, owner play checks.

## DeepSeek session (2026-12-20 05:50-07:00): stacks, fence pause, cold swap log, copy-skip on 2004

- **Item 1 (what keeps play from a locked 60):** stack-sampled the native Deck build in play (run `kstk3`,
  40 samples, after rebuilding the package which lacked the ptrace switch): the `[HX] Main Thread` (24/40) and
  the render thread XThread7B7FF6C0 (22/40) both spin in the graphics library's GPU-fence wait
  (sub_82474638 <- sub_8247F968); all other guest threads sleep/idle. Same pattern as Forza 3. NOTES 47.
- **Fence pause switch built (`src/kc_fence_wait.cpp`, `kc_fence_wait_pause_us`, default -1 off):**
  - 50 us sleep per spin check (kcfk1): **unusable** - the run never got past the title screen (1.8 s stalls,
    15 FPS windows, 7.5 W). The spin is also on the boot/loading path.
  - 0 = yield (kcfk2): reached play, 50.5 vs 48.2 FPS, GPU 1538 vs 1490 MHz, 14.5 vs 14.6 W: neutral in one
    pair. Left off.
- **Episode 2004 (the burning-town crowd fight) is GPU-bound:** baseline 48-54 FPS, 0-60% of windows at 60,
  GPU 99% at 1490-1600 MHz, ~14.6 W, main thread 102% / render thread 76% / GPU Commands 73%. `deck_play.txt`
  normal play is still 58.9-59.5 FPS / 93-100% at 60 / ~14.2 W. GPU profile of 2004: Main 9.3 ms, RtTransfer
  6.3, CopyDump 5.8, CopyResolveFast32 5.0, TexUpCopy 4.0, TexUpload 3.6, Copy 3.5, PassEntry 3.1, NoPS 2.6
  (buckets overlap, span 19.4-20.5 ms). Host render-target path: no gain on 2004 (49.7 vs 50.5 FPS).
- **Copy-skip cherry-picked onto SDK `knightscontract`** (Top Spin 3's 31cee483, d2cf6f83, 7ecb539e ->
  baea1c75; conflict in render_target/cache.cpp resolved by taking the incoming blocks):
  `rt_skip_overwritten_transfers` (default off) skips copies in KC (2,049 skipped in ~15 s) and cuts RtTransfer
  buckets 4.3 -> 3.8 ms, but GPU span 15.7 -> 15.8 ms and FPS 54.1 -> 53.5 (1 pair, deck_2004): no gain, stays
  off. (kcskip1 was a lighter scene stretch than kcfk1: 54.1 FPS at 12.2 W / GPU 1113 MHz vs 51.4 at 14.9 W.)
- **Item 2 (present stalls on a cold run):** dkncold4 (cache-cold4, Mesa cache off): prep 182.7 s (5,727
  libraries, 1,324 shaders), two known fragment-output libraries; **no "Slow swap" / slow presenter lines: the
  434/152 ms stalls did not reproduce**; play 51.3 FPS / 69% at 60 / worst 45.4 ms, menu worst 229.7 ms. Still
  unexplained; needs more cold runs (each ~12 min).
- **Still open:** the 2004 GPU work cuts, cold present stalls, AppImage runtime (owner OK), owner play checks.
  Fence toggle remains available (off) for future tuning; 2004's GPU profile points at the resolve/upload
  round trips (CopyDump/CopyResolve/TexUpload/TexUpCopy), not at copies alone.

## Handoff (DeepSeek, 2026-12-20)

Read F:\Xbox 360 Recomps\DEEPSEEK-HANDOFF.md and RECOMP_BRIEF.md first. Their rules hold here:
- Deck, PC run slots and builds go through `_shared/locks`.
- Never change the Deck's TDP or settings.
- Interleaved A/B only.
- Push `main` and SDK branch `knightscontract` with `--no-tags`; no game files in git.

Background is NOTES.md 41-46.

**State at handoff:** everything is committed and pushed. The current SDK pointer has the native Linux fixes:
- `e7417549`: the thread-exit heap corruption, and the case-free Default.xex check.
- `8cdf7975`: slow-swap logs.

Windows release and the RecompLauncher manifest + prepare step are done and tested (NOTES 42). The native Linux
build runs on the Deck. Proton vs native, warm, deck_play.txt (NOTES 46):

| | FPS in play | Frames held at 60 | APU power |
|---|---|---|---|
| Proton | 57.7 | 40-78% | 14.1 W |
| Native | 59.5 | 93-100% | 14.2 W |

Cold first boot: start-up preparation takes 184 s, then **zero builds in play**.

**Focus (owner): a locked 60 FPS on the Deck at lower watts, native build.**

Build and run the native Deck package (WSL Ubuntu-24.04, from PowerShell). Each step needs `deck.lock` in
`_shared/locks` (write "KnightsContract <what> <time>", delete it after).
```
wsl -d Ubuntu-24.04 -u root -- bash -c "bash '/mnt/f/Xbox 360 Recomps/Knights Contract/tools/wsl_sync.sh' && cd /root/kc && cmake --build out/build/linux-amd64-relwithdebinfo && bash tools/make_deck_package_linux.sh && rm -rf '/mnt/f/Xbox 360 Recomps/Knights Contract/dist/knightscontract-deck-linux' && cp -r dist/knightscontract-deck-linux '/mnt/f/Xbox 360 Recomps/Knights Contract/dist/'"
bash tools/deck/push_native.sh                       # Git Bash, from the project folder
RUN=run_native.sh DEST=knightscontract-native CACHE_ROOT=cache-cold2 bash tools/deck/remote_run.sh <name> tests/input/deck_play.txt --input_script_clock_from_first_poll=true --log_frame_stats=true --debug_log_frame_timing=200000
B_ENV="RUN=run_native.sh DEST=knightscontract-native CACHE_ROOT=cache-cold2" bash tools/deck/bench_ab.sh <label> 2 "<A flags>" "<B flags>"   # A = Proton unless A_ENV is set the same way
```

**Open items, in order:**

1. **What keeps play from a locked 60.**
   - Found (dknfix1 / dkncold3 frame logs, "[frame cpu]" lines): about 80% of play frames are on time. There the
     GPU command thread uses about 8 ms of CPU and waits about 8.5 ms for the game (`wait_reg_mem`).
   - The rest take 33 ms. On those frames the command thread waits about 30 ms with **no commands** from the
     game, and they have fewer draws (about 290 vs 730).
   - So the **game's own CPU threads** miss the frame, not the SDK's command thread (unlike Forza 3's limit).
   - Under Proton, the episode 2004 crowd fight (tests/input/deck_2004.txt) is much worse, 42-46 FPS. There the
     game's main thread is about 93% busy.
   - Next: stack-sample the game's threads in play. Built and in the current package, but **not run yet**:
     src/kc_ptrace.cpp (`KNIGHTSCONTRACT_ALLOW_PTRACE=1` lets eu-stack attach), tools/deck/stacksample.sh (on the
     Deck) and tools/stack_summary.py (on the PC).
     ```
     RUN=run_native.sh DEST=knightscontract-native CACHE_ROOT=cache-cold2 RUN_ENV=KNIGHTSCONTRACT_ALLOW_PTRACE=1 bash tools/deck/remote_run.sh dkstk1 tests/input/deck_2004.txt --input_script_clock_from_first_poll=true --log_frame_stats=true &
     ssh $DECK 'cd knightscontract-native && bash tools/deck/stacksample.sh runs/dkstk1.stacks play 40 0.4'
     scp $DECK:knightscontract-native/runs/dkstk1.stacks* work/runs/ && python tools/stack_summary.py work/runs/dkstk1.stacks 10 8
     ```
     (`$DECK` from tools/deck/deck.local.) Look for the busiest game threads (XThread names) and their guest
     functions (`sub_8...`). Check whether one is a D3D fence spin, as in Forza 3: its render thread spun in
     sub_824AAA68 / sub_824B4F78 (their NOTES "Steam Deck, native build").
   - Also: dknfix1 (with `--debug_log_frame_timing`) played at 49.9 FPS against 59-60 in the A/B runs without
     it. Check whether the per-frame log line costs frames on the Deck before trusting timings taken with it.
2. **Two present stalls in the cold run** (dkncold3, 434 ms and 152 ms in play).
   - Both are inside IssueSwap (`swap_us` 429 / 141 ms) with `pipelines=0`, so nothing was built.
   - The presenter's own pipelines are made at start-up, and guest backpressure is off.
   - SDK `8cdf7975` now logs "Slow swap: N ms" plus "VulkanPresenter: slow paint / guest output refresh waited / refresher took" lines.
   - Next: one more cold run, then grep those lines:
     ```
     RUN=run_native.sh DEST=knightscontract-native CACHE_ROOT=cache-cold4 RUN_ENV=MESA_SHADER_CACHE_DISABLE=true bash tools/deck/remote_run.sh dkncold4 tests/input/deck_play.txt --input_script_clock_from_first_poll=true --log_frame_stats=true
     grep -a "Slow swap\|VulkanPresenter: slow\|waited\|refresher took" work/runs/dkncold4.log
     ```
   - Suspects: the UI thread's X11 acquire/present holding a queue lock, or the compositor.
3. **Lower watts at 60.**
   - After item 1: if a game thread spins on a fence, test a yielding / sleeping spin. That is a change from
     stock, so it needs a cvar and an A/B: FPS, % at 60, APU W.
   - Pick up Forza 3's SDK fixes as they land in `_shared/SDK-FIXES.md`. For example, the `gpu_batch_type0_writes`
     A/B was running at handoff. Matters less here: KC's command thread isn't the limit.
4. **AppImage.** `RUNTIME=<file> bash tools/make_release_linux.sh` (in WSL) packs it. It needs the AppImage
   type-2 runtime (github.com/AppImage/type2-runtime, "continuous", runtime-x86_64). Download approval was asked
   and not answered: it needs the owner's OK.
5. Not yet done anywhere: owner play checks (PLAN 9).

Static recompilation with the owner's ReXGlue SDK fork (branch `knightscontract`, started from
`fifastreet3`). Same shape as the FIFA Street 3 port. Stages are never mixed: A first, then B, then C.

## 1. Where we start (checked on this PC, 2026-12-17)

- Disc: `F:\Xbox 360 Recomps\Knights Contract (Europe).iso`, PAL only, version 0.0.0.3. The game has no title update (owner, 2026-12-17): the base disc is the 1:1 target.
  Facts in `docs/ANALYSIS.md` and `config/supported-discs.json`.
- Project: `F:\Xbox 360 Recomps\Knights Contract`; pushed to github.com/Simon3Sarkis/knights-contract-pc-recomp
  (`main`; SDK branch `knightscontract`). No releases or tags yet (owner's call).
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
7. **60 FPS (overnight item 5). Done: 60 by default, offered.** (NOTES 35) The game asks for every 2nd vblank in
   play; `kc_frame_rate=60` (default) halves that: play runs 60.0 FPS at 60 Hz; in-engine cutscenes keep their own
   ~30 (their video). Same speed as 30 (stopwatch runs): walking, script timers (counted by the frame-time
   ratio), the camera by hand. The camera's turn-speed spring stepped per frame (sub_8239AF90), so it is scaled
   per second (`kc_camera_time_fix`). Left, small: the tutorial hint / subtitle end 0.25-0.5 s sooner at 60; the
   camera's coast after a flick a few % shorter. PC SETTINGS > Performance > Frame rate 30 / 60 (live; SDK
   Config::game_rows; `kc_offer_frame_rate`).
   **Above 60 (2026-12-21, NOTES 53): written, not run yet.** Real 90 / 120 / display rate / unlocked in the same
   row, physics and the other per-frame steps scaled by time. Next: the seven runs listed at the end of NOTES 53.
   **Custom pause menu:** the game's own is mapped (docs/PAUSE_MENU.md) and the hooks for the
   shared component are written (`src/kc_pause.cpp`, NOTES 56); **in since 2026-12-22 and checked on the Deck** (NOTES 56); Windows still to run.
8. **Wide pictures (overnight item 6, NOTES 37 / 38). Done.** `aspect_ratio` 16:9 (default) / auto / 21:9 / 32:9:
   Hor+ 3D (the in-engine opening too), menus and popups in the 16:9 middle, the play HUD's corner pieces at the
   screen's corners (`wide_hud`, on): SDK `ui_wide_hud_regions` moves only draws wholly inside the gauges' and
   icons' corners (from the movies' own bounds), so text and centred pieces stay put. KC's 2D shaders are `:s`
   (screen rows in c0 / c1; the old `:t` read zeros, which is why every earlier try moved nothing or split).
   16:10 and 4:3 keep bars.
8b. **Later stages by script (overnight item 7). The jump works** (NOTES 38): `kc_start_mission=<n>` turns
   NEW GAME's first mission (103) into mission n (`sub_8221EC20`); every episode's start mission is listed in
   NOTES 38. Tour ep*b (START + B pairs): 2004, 3002, 4001, 5002, 5012, 6009 and 1005 reached play with no errors; 6001
   went back to the title only because the script pressed A too soon after SQUIRE (the 5 s trace ep6001t
   reached play). All 8 checked.
8c. **Offline-shader switches (SDK offline-shaders up to 449baf3c): tried, kept off.** Merged; one cold run with
   all three on (`coldos1`, NOTES 39): 40 hitches against 17, worst 1.5 s; 90 fragment shader libraries made while
   playing (6.5 s) against 7 (0.04 ms). The SDK session's numbers (main pass 1-2% under stock in menus) don't
   pay for that here. Off in KC (the SDK defaults); told the SDK session.
8d. **Final check (2026-12-19): done.** One cold run with every default (`coldfinal`, NOTES 39): play 60 FPS,
   9 hitches in 14 min (worst 146 ms at boot), nothing built while playing, no errors.
8e. **RecompLauncher ready (owner, 2026-12-19; _shared/RECOMPLAUNCHER-TASK.md). Done, not released.**
   `packaging/recomplauncher.json` (one `game` input, ISO or folder, `check.ids` 4E4D0821; `start` with no
   arguments; `prepare` = `--kc_prepare=true` (the shaders compiled in Easy Setup, NOTES 42); `config` = knightscontract.user.toml with `game_path` game_data_root; settings = the PC
   SETTINGS rows; saves `{data}`; logs; actions; exit codes), checked by `tools/check_manifest.py` (the schema,
   no packages). Code (opt-in, nothing changes without the variables): RECOMPLAUNCHER_DATA = saves, its
   cache\ = shaders; RECOMPLAUNCHER set = the setup window installs in place, no shortcuts (SDK
   `setup::Options::in_place`); RECOMPLAUNCHER_MODE=bigpicture = full screen; RECOMPLAUNCHER_PAD = the first
   prompts. `tools/make_release.ps1` -> dist\knightscontract-v0.1.0-windows-x64.zip (23.8 MB, the manifest at
   its top). `tools/test_recomplauncher.ps1` (run rltest, 4090): saves, cache and logs in {install}, the game
   found from the settings file, nothing written outside. Not done: a run in the real launcher, the setup
   window's in-place path (Easy Setup skipped) on screen, `dumps` (needs Redump values), the catalog badge (no
   listing yet).
8f. **Native Linux build (owner, 2026-12-19, RECOMP_BRIEF Stage C; NOTES 43, 45, 46). Runs on the Deck.**
   WSL Ubuntu 24.04, x86-64-v3; `tools/make_release_linux.sh` -> knightscontract-v0.1.0-linux-x86_64.tar.gz
   (checked: starts from anywhere, finds the disc, writes only to {data} under the launcher). Deck: native 59.5 FPS
   vs Proton 57.7 (A/B, 2 pairs), 14.2 W, cold first boot 184 s preparation and zero builds in play. Left: the
   AppImage (needs the AppImage runtime file: asked); one 434 ms present stall in the cold run.
9. **Owner play checks** when a person's eyes are needed.

## 5. Stage C: Steam Deck, locked 60

After B. Measured on the Deck, with the perf lock rules in `_shared\locks`.

## 6. Risks

- The frame-rate question above decides Stage A's pacing target.
- In-engine cutscenes and bosses may use effects not seen in the first stage (GPU paths to check one by one).
- Movies are played by the game's own XMV library (in guest code), so their speed depends on correct
  timing, not on a host decoder.
