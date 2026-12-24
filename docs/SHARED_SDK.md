# Moving to the shared SDK

State 2026-12-23: not moved. We build on our own branch `knightscontract` (501756bc, with the hidden test switch: `wip-pause`). The SDK
session merged that branch into `shared` (71b98536) and has built this port with it on Windows and Linux; nobody has started it.
What was merged and why: `docs/merges/2026-12-23-topspin3-knightscontract.md` in the SDK. Every line below was checked against both sources.

## What changes in this repository

1. **SDK commit:** `third_party/rexglue-sdk` to the commit agreed with the SDK session, `branch = shared` in `.gitmodules`. Then once
   `git -C third_party/rexglue-sdk submodule update --init thirdparty/freetype` (new submodule, a download from GitHub: ask first; a copy is
   in `_shared/sdk-shared`). The WSL tree gets it through `tools/wsl_sync.sh`.
2. **`config/knightscontract.runtime.toml`**, three lines. Without them the port behaves worse, and nothing says so:
   ```toml
   xam_enumerate_overlapped_failure = true   # "The save file appears to be damaged" on a fresh profile without it
   xam_message_box_gamepad = true            # message boxes only by mouse and keyboard without it
   xam_ui_hides_input_from_title = true      # the press that answers a dialog also acts in the game without it
   ```
   All other settings we set exist there under the same name.
3. **`src/kc_install.cpp`, `MakeSteps`:** the copy of a disc *folder* gets `true` as its last argument (`keep_same_size`), so a stopped install
   goes on. The copy of the program's own files stays without it: a new .exe can have the old one's size. The line doesn't compile with
   today's SDK, so it goes in with the move.

Not needed: generating the code again (the SDK session compared it, the same to the letter), and new prepared shaders (the shader
text only changes with `gpu_vfetch_physical_address`, which is off for us).

## What to check after the move, in this order

| Check | Why |
|---|---|
| Fresh profile: create a save, load it, start again | the first of the three lines, and the message boxes |
| A message box and the Leaderboards box by controller; the game doesn't see the press | the other two |
| `menus_2004.txt`: pause menu, settings, quits, the pictures with the GPU switches | merged by hand: `vulkan/command_processor.cpp`, launcher settings |
| Wide picture (21:9): gauges and subtitles | the 2D placement was merged by hand |
| 2004 against our last own build: mean, slowest 1 %, longest frame; no pipeline built in play | the draw path changed |
| Setup with a disc image, a folder, and in RecompLauncher's place | needs a window: a time the owner chooses |
| Linux: many starts and ends; count the calls again; all Deck figures anew | small code model (E1): figures from before can't be compared |

## The vertex buffer fix 28ba09b7 (NOTES 51) does nothing

Confirmed in our source on 2026-12-23. The commit clears the "current" mark when the game writes the same fetch constant again. But the next
draw compares only address and size, finds them unchanged and sets the mark again without asking for the memory
(`src/graphics/vulkan/command_processor.cpp` 5784). So a vertex buffer the game rewrites in place, and that no other
buffer replaced in the same slot in between, is still drawn with old data. The second half of the commit (reading a debug
setting directly) works.

The shared SDK has the real switch: `vulkan_vertex_buffer_skip_same_range = false`. It then logs how often it mattered
("[vertex buffers] N draws read a vertex buffer the CPU rewrote in place"). One run of 2004 decides: no such line = leave it on (stock);
lines = compare pictures and the cost per draw, then set it.
