// Knights Contract PC port: setup. The small install window on the first start (Windows), the
// installed layout and the graphics-driver check. See kc_install.cpp.

#pragma once

#include <cstdint>
#include <filesystem>
#include <string>

namespace kc {

// Called first thing at start (OnConfigurePaths). Without a playable game (or after a port update that
// has to redo part of the install) a player's start shows the setup window; an installed copy whose
// graphics card or driver changed since its shaders were compiled shows "Updating shaders" first, and so
// does a RecompLauncher copy on its first start ("Compiling the game's shaders").
// Returns true when this process goes on into the game (*game_path may be updated), false when it
// should end (setup closed, or the installed copy was started in its place). Scripted runs and the
// setup's own child runs never show the setup window (an installed copy's driver check runs for them
// too, so it can be tested).
// cache_root: the shader cache folder (a RecompLauncher copy keeps its gpu.txt there).
bool RunSetup(const std::filesystem::path& exe_dir, bool scripted, std::filesystem::path* game_path,
              const std::filesystem::path& cache_root);

// Until the player picks an internal resolution (PC SETTINGS): the display's size (2x on 1440p, 3x on
// 4K, 1x on 1280x800), for the game and the setup's shader step alike (kc_match_display_resolution).
std::string MatchDisplayResolution(const std::filesystem::path& user_settings, bool scripted);
// The internal-resolution scale for the display the game opens on (2 on 1440p, 3 on 4K, 1 on 1280x800),
// whatever the settings say; 0 if its mode can't be read. PC SETTINGS' Restore defaults uses it too.
int DisplayScale(uint32_t* width = nullptr, uint32_t* height = nullptr);
// Sets the scale MatchDisplayResolution chose (call once the GPU settings exist: OnFinalizePaths).
bool ApplyDisplayResolution();

// Whether the program's command line contains `text` (e.g. a cvar name given there).
bool CommandLineMentions(const char* text);

// The icon made from the game's own files (knightscontract.ico next to the exe) on the game window.
void ApplyGameIcon(void* native_window);

}  // namespace kc
