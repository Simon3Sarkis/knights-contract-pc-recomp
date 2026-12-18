# Knights Contract (Xbox 360, Europe): what the disc holds

Checked on this PC, 2026-12-17, from `Knights Contract (Europe).iso` (read only; extracted copy in
`game/`). Every number here comes from the files; the tools that read them are named.

## The disc

| Item | Value | How |
|---|---|---|
| Title ID | 4E4D0821 | `tools/xex_info.py` |
| Media ID | 0D4248FC | same |
| Version / base version | 0.0.0.3 / 0.0.0.3 | same |
| Disc | 1 of 1 | same |
| Region field | 00FF0000 (PAL only) | same |
| XDK | 2.0.11775 | import library versions |
| ISO | 7,838,695,424 bytes, SHA-1 CB4142E51E98126EF55DE24DC5D606D90DA46269 | `sha1sum` |
| Default.xex | 13,250,560 bytes, SHA-1 467C093B0789A305B76CC3AC535A8C06D26AD8EE | same |
| Decrypted image | SHA-1 E391961033A90934BC89D8A5128B3F0D7B0F4186 | `rexgluerd dump-xex` |
| Original PE name | FS.exe (internal project name "FS") | XEX header |
| Image | base 82000000, size 00E80000, entry 82691548 | same |
| Title update | none: the owner confirmed on 2026-12-17 that the game has no update; none on the web, no `default.xexp` on the disc. The base disc is the 1:1 target. | owner, web search 2026-12-17 |

All of it is in `config/supported-discs.json`; other images are refused.

Engine: Game Republic's "hx" engine (`hx::render` strings), UI in Scaleform (`.gfx`, CFX compressed, with
`_dds.pak` texture packs). Studio logos at boot: BANDAI NAMCO Games, BANDAI, HEXA DRIVE.

## Sections and code

| Section | Range |
|---|---|
| .text | 82160000 - 82BB0870 |
| .pdata | 8211F800, 25,695 entries |
| .XBMOVIE | present (the XMV movie library, XMCORE) |

- setjmp at 8269DAE0 (size 0x2CC) and longjmp at 8269D7C0 (size 0x314), both without .pdata.
- SEH is used: `__C_specific_handler`, `RtlUnwind`, `RtlCaptureContext` are imported, so codegen runs with
  `generate_exception_handlers = true`.
- One leaf without .pdata, 822D6E38-822D6FD4, reached by a tail branch at 822D2478.

## Imports

xam: 94 records; xboxkrnl: 308 records (195 functions). All are present in the SDK. 12 are harmless stubs
in the SDK: Io*Share* (share access), IoDeleteDevice, IoDismountVolume, ObIsTitleObject, ObReferenceObject,
RtlUpcaseUnicodeChar, XamShowGamerCardUIForXUID, XamUserCreateStatsEnumerator. `XamLoaderLaunchTitle` is
imported (used for returning to the dashboard). `XGetVideoMode` is imported and called from 4 places.

## Codegen

`rexgluerd codegen knightscontract_manifest.toml`: 28,926 functions, 0 errors, about 13 s. The build takes
about 1 min, exe 64 MB.

- `config/knightscontract_functions.toml`: setjmp/longjmp, the leaf above.
- `config/knightscontract_scanned.toml`: 147 functions found by the data-pointer and code-pointer scanners
  (`tools/scan_data_ptrs.py`, `tools/scan_code_ptrs.py`, picked with `tools/pick_missed.py`). Seven
  addresses were jump-table bases, not functions (lis/addi that feeds add + mtctr + bctr), and are dropped
  by the picker: 824EE378, 8258DBA4, 8267C0F0, 8267C15C, 8267C1C4, 8267C224, 8267C3C0.

## Data

6.39 GiB, 2,945 files.

| Kind | What |
|---|---|
| Packages (`.pak`, "kap" container) | rtd x128 (real-time demo / cutscene data), stg x57 (stages), txm_stg x41, chr x101 (characters), gim x140, M x51, ECA x13, sgm x13, title |
| Movies | 62 WMV files (WMV3 1280x720, mostly WMA Pro 5.1 at 48 kHz), 122.7 min in all: MOV0001-0003, RTM00xx, mvs_dmy (`tools/asf_info.py`). RTM ids with no WMV (0011, 0018, 0046, 0047, 0059-0062, 0065, 0068) are likely the in-engine cutscenes. |
| Shaders | `FS/ShaderPack.pak`: about 1,262 (0x4EE) precompiled `gx/system/GxShader/dynamic/<hex>` permutations, plus `.fxb` effects. This is the list for Stage B's "every shader prepared before play". |
| Audio | GHS `.gtd`, S_PACK `.ged`; speech English and Japanese |
| Text | us, fr, gr, it, sp, jp |
| Debug files | `FS/develop/tool/missionselect.csh`, `FS/data/param/missionjumptable.csh` (mission jump table: useful for the shader collection tours) |
| Other | `$SystemUpdate` on the disc |

## Frame rate and 50 Hz

- The disc is PAL only (region 00FF0000). There are no 50Hz / PAL60 strings in the image.
- Strings `_fixFrameRateFlag`, `mSceneFPS` and `PRESENTINTERVAL` exist: the engine has a fixed-rate switch and
  a per-scene FPS value.
- `XGetVideoMode` is called from 4 places; none reads RefreshRate (+0x14) or VideoStandard (+0x18), only
  width, height and widescreen. So the game code has **no 50 Hz mode** (no branch on the TV's rate); the
  target is a PAL console on a 60 Hz TV.
- **Measured** (NOTES 10): 30.0 FPS in logos, title, menus, movie, cutscene and play; the game waits for
  every second 60 Hz vblank. The 1:1 target is 30 FPS at 60 Hz (to be confirmed against Xenia / footage).

## Saves

- System data: content type 1 (saved game), file name `FSSaveData`, 1,824 KB required (the game's own
  message), files `save00.dat` - `save40.dat` (40,960 bytes each) and `__thumbnail.png`.
- The save manager: per-frame dispatcher sub_82239070, 15 commands at +0x6C (12 = enumerate the device;
  creating the save ran 4 and then 3, both ending with +0x7C = 2). User and device objects are at [82C32540] and [82C32544]. Command 12 (sub_822394A8) enumerates the device with an overlapped XEnumerate; the
  task "LoadCheckSystemSaveData" (vtable 820F16E8, step function 8223E4C0) reads the result at +0x8C:
  5 = our save found (load it), 6 = no save of ours (ask to create), anything else = device error
  ("The save file appears to be damaged...").
- The game expects an overlapped enumerate that fails (an empty list included) to complete with
  ERROR_FUNCTION_FAILED (0x65B), as on the console and in Xenia. See NOTES 6.
