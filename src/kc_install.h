// Knights Contract PC port: setup. The small install window on the first start (Windows), the
// installed layout and the graphics-driver check. See kc_install.cpp.

#pragma once

#include <filesystem>

namespace kc {

// Called first thing at start (OnConfigurePaths). Without a playable game (or after a port update that
// has to redo part of the install) a player's start shows the setup window; an installed copy whose
// graphics card or driver changed since its shaders were compiled shows "Updating shaders" first.
// Returns true when this process goes on into the game (*game_path may be updated), false when it
// should end (setup closed, or the installed copy was started in its place). Scripted runs and the
// setup's own child runs never show the setup window (an installed copy's driver check runs for them
// too, so it can be tested).
bool RunSetup(const std::filesystem::path& exe_dir, bool scripted, std::filesystem::path* game_path);

// The icon made from the game's own files (knightscontract.ico next to the exe) on the game window.
void ApplyGameIcon(void* native_window);

}  // namespace kc
