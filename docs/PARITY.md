# 1:1 checklist (Stage A)

"Works" means seen working in this port; "matches" means compared against the Xbox 360 (Xenia set for
accuracy, or console footage). The owner signs off on the gate.

Runs: `tests/input/*.txt` with `tools/run_script.ps1`. Pictures: `work/snaps/<run>/`, logs:
`work/runs/<run>.log` (local only, they hold game pictures).

## Front end and menus

| Item | Status | Evidence |
|---|---|---|
| Logos: BANDAI NAMCO Games, BANDAI, HEXA DRIVE | Matches Xenia (timing and picture) | NOTES 3, `logos_vk_fix1` |
| Title: "Press START button", copyright line | Matches Xenia | NOTES 3 |
| Attract movie | Works | NOTES 2 |
| Xbox LIVE warning (system box, focus No) | Works | NOTES 4 |
| Fresh profile: "No save data present... Create?" | Works | NOTES 6, `create1` |
| Create save, auto-save note, "Saving content" | Works | NOTES 7, `menu3` |
| Existing save loads at start | Works | NOTES 8, `newgame2` |
| Main menu, difficulty list | Works | NOTES 7 |
| LOAD GAME, OPTIONS, LEADERBOARDS | Not checked | |

## Game

| Item | Status | Evidence |
|---|---|---|
| Opening movie | Plays | NOTES 8-9 |
| First in-engine cutscene | Plays | NOTES 8 |
| First stage, play: tutorial popup (START closes it), walk, weak / strong attacks, enemies | Works | NOTES 9, 11, `stage1` |
| Every stage, boss, cutscene (62 WMV + in-engine) | Not checked | |

## Areas of the gate

| Area | Status | Evidence |
|---|---|---|
| Picture | Logos and title match Xenia; rest not compared | NOTES 3 |
| Movies | Opening and attract play | |
| Audio | Not checked | |
| Timing / frame rate / 50 Hz | 30.0 FPS everywhere measured (every second 60 Hz vblank); no 50 Hz mode in the code; not yet compared | NOTES 10 |
| Input | Pad via scripts (system boxes included) | NOTES 4 |
| Saves | Create and load work | NOTES 7-8 |
| Stability | No crash so far (runs up to about 7 min) | |
| Content | Not checked | |
