# The game's own pause menu: how it works, and what a replacement has to do

Read from the code on 2026-12-21 for the owner's custom pause menu, which is `src/kc_pause.cpp` (last section;
not run yet: the SDK part is missing on purpose). Nothing here was checked in a run, except what NOTES 24 already showed (runs `pcp4`-`pcp7`: the tabs, the SYSTEM rows, our
second page).

## Entering

1. **The play state's update looks at the pad** (`sub_8222B0C0`, mission state 1). It gives up unless
   `sub_8221FCB0` agrees (the player is there and in control, no screen fade is running, no other state is
   waiting), no save is running (`*(0x82C324E4) + 60` is 0) and a pad is in use. Then, with the pad's button
   mask:
   - mask at pad object + 1184 (START): asks for UI 11, the combo list;
   - mask at pad object + 1148 (BACK): asks for **UI 1, `UI_SYSTEM_MENU`**, the pause menu.
   The pad object is `*(0x82C3248C)`.
2. **The request goes in a queue** in the UI manager (`*(0x82C32480)`: list + 712, count + 724), only if the
   queue is empty. `sub_821AD0A0` says whether a UI id is allowed now; `sub_821AD630` opens it
   (`sub_821A9D88(manager, 1, 0, 0, 1)`).
3. **The mission goes to state 13** (`sub_82221A98(scene, 13, ...)`; the scene is `*(0x82C324AC)`, its state
   machine at + 136: + 12 current state, + 16 next state). State 13 is "a menu is open"; dialogs, the combo
   list and game over's Continue use it too.
4. **State 13 is what stops the game.** A state change switches all 25 of the game's systems off (state
   machine + 8 -> switches + 8..+ 104, 2 = off), then the new state switches its own back on (1).
   `sub_822299F8` passes the changes on (mostly to the task system `*(0x82C32488)`). State 13's list is in
   `sub_8222E380`. So the 3D picture stays and the characters, enemies and mission script stand still.
5. **The engine's pause flags have no part in it** (`main + 20744` / `+ 20748`, `_pauseFlag`): 13 functions
   read them, but the only writes found in the game's code set them to 0. They look like a leftover from development.
   A menu of ours could use them, but none of the game's own screens show they still work.
6. While the menu exists, UI manager + 1072 is 1 (the Xbox LIVE status text reads it).

## The menu

`TaskFlashMenuSystem`, vtable 0x820E2EB0, made by `sub_821878F0`. Two movies, sometimes three:

| Movie | UI id | Depth | Where its handle is |
|---|---|---|---|
| the tabs' frame, `UI_SYSTEM_MENU` | 1 | 600 | task + 372 |
| the page, `UI_SYSTEM_MENU_INSIDE` | 40 | 800 | task + 0x1D8 (opened by vtable slot 9, `sub_82187AA0`) |
| the map picture, `UI_MAP_FRAME` | 25 | see `sub_821A9D88` | task + 0x1E8, only on MAP |

Update: `sub_821886B0`. Tab at task + 0x1D4. It always opens on MAP. LB / RB move between the tabs, BACK closes
from any tab (on SYSTEM only while no Yes / No is up).

| Tab | + 0x1D4 | Update | What it does |
|---|---|---|---|
| MAP | 2 | `sub_82189E88` | opens the map picture and the help line; no rows. Closing or leaving the tab frees it |
| RECORD | 3 | `sub_82187B58` fills it once, `sub_82188E90` scrolls it | the mission's score lines and ranks, tips and the like; nothing to choose |
| SYSTEM | 1 | `sub_82189F70`, row at + 0x1E0 | the two rows below |
| closing | 7, then 8 | in `sub_821886B0` | 7 starts a 0.2 s fade (`sub_82191568`), 8 waits for it and closes the movies |

| SYSTEM row | + 0x1E0 | A / Yes does |
|---|---|---|
| Quit to Episode Select | 0, Yes 1, No 2 | task + 104 = 2, + 360 = 1, tab = 7 |
| Quit to Title Screen | 3, Yes 4, No 5 | task + 104 = 1, + 360 = 1, tab = 7 |
| PC SETTINGS / EXIT GAME | ours (page 2, `src/kc_menu.cpp`, NOTES 24) | options screen in PC mode / closes the game |

## Leaving

When the menu closes, `sub_8218A7B8` turns task + 104 into a result (table at task + 388) and hands it to the UI
manager (`sub_821ADAA8`). State 13's update (`sub_8222E4D8`) sees the queue empty, fetches it
(`sub_821ADA10`), waits for the fade, counts 10 frames, and picks what comes next. Its exit (`sub_8222E840`)
does the rest.

| Chosen | + 104 | Result | Next mission state (`sub_8222E6F0`) | On the way out (`sub_8222E840`) |
|---|---|---|---|---|
| close | 0 | 6 | 1, play | nothing |
| Quit to Title | 1 | 5 | 0 | `sub_82221BD8(.., scene, 3, 0)`: the title scene |
| Quit to Episode Select | 2 | 17 | 0 | `sub_82221BD8(.., scene, 4, 0)`: the episode select scene |

The 10 frames are counted, not timed: 0.33 s at 30 FPS, 0.08 s at 120. Harmless, so left as it is.

## What a menu of our own would do

- **Keep the game's own entry and exit.** Let UI 1 and state 13 happen as they do. The game then stops, fades
  and changes scene by its own code.
- **Hide the game's movies** while ours is drawn: the tabs' frame and the page (and never open the map picture).
  `sub_823630B0(movie, 0)` is the game's own visible switch, and `sub_823681E8` skips a movie whose switch is off.
  Each movie has a task of its own (`sub_82363138(handle)`), whose base update `sub_82365108` sets the switch again
  every frame from task + 88. So both tasks need + 88 = 0, and the call for the frame at hand.
- **Take the input:** don't call `sub_821886B0` while ours is up (as PC SETTINGS already does), only
  `sub_82365108`, so the tabs neither move nor make their sounds.
- **Each row then sets what the game's row sets:** Resume: + 104 = 0, tab = 7. Quit to Episode Select: + 104 = 2.
  Quit to Title: + 104 = 1. Both quits also + 360 = 1. Then let `sub_821886B0` run again and close itself.
- **Map and Record have no other home.** Either our menu gets a row for each that shows the game's tab for as
  long as it is open, or they are drawn anew. The first needs far less and loses nothing.
- **The combo list (START) is a separate screen** (UI 11, same state 13). It can stay, or become a row.
- Sounds: `sub_822C4550(id)`: 0 move, 1 accept, 2 back, 9 open, 10 close, 11 change tab.

## The port's menu (`src/kc_pause.cpp`, switch `kc_pause_menu`)

Only the hooks are in; without the SDK's `rex/ui/overlay/pause_menu.h` the file compiles to nothing and the game's
menu stays, with our PC SETTINGS page. With the header there, nothing else has to change.

| When | What |
|---|---|
| UI 1 is made (`sub_821A9D88` returns its movie) | the movie is hidden before it can be drawn once; our menu opens |
| UI 40 is made | hidden too |
| `sub_821886B0`, ours up | doesn't run; both movies are hidden again; only the base update `sub_82365108` |
| Resume (also Esc, B, START) | + 104 = 0, tab = 7: the game closes its menu itself, hidden |
| Quit to Title / Episode Select | + 104 = 1 / 2, + 360 = 1, tab = 7, after our question |
| Map, Record | tab 2 / 3 with the labels LB / RB play (`sub_map` + `subsys_map_Rin`, `sub_record` + `subsys_rec_Lin`, and `sub_82187B58` for Record), movies visible: the game's own page |
| B or BACK on such a page | the map picture is freed (`sub_82362C90`), movies hidden, our menu again |
| LB on MAP, RB on RECORD | kept from the game: they lead to the SYSTEM tab, whose rows are ours now |
| PC Settings, Quit to Desktop | the SDK menu's settings page; the window's own close |
| `sub_823681E8` (draws the Flash movies, a call a layer), ours up | left out: no gauges, hints or subtitles behind our menu (`kc_pause_hide_hud`) |
| every game frame (`sub_8231CDF8`) | `RunActions()`; no update of the game's menu for 0.25 s and 5 frames: it is gone, ours closes |

**First run to check** (`tests/input/pause_own.txt`, needs the SDK part): no stock frame at opening, closing or coming
back from a page (o01, o03, o10); the picture behind stands still; no black flash from the stock 0.2 s fade on Resume
(else set tab 8 instead of 7); Map and Record look as before; the third tab's icon still shows there and does nothing;
both quits reach their scene; the combo list (START) is untouched; mouse and keyboard; `kc_pause_menu = false` gives
the old menu.
