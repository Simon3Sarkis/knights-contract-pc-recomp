// Knights Contract PC port: setup. Where the player's game is (a disc image, read in place, or an
// extracted folder) and the check the launcher shows. See kc_launcher.cpp.

#pragma once

#include <filesystem>

#include <rex/ui/overlay/launcher_overlay.h>

namespace kc {

// game_data_root (command line or the player's settings), else an extracted game\ folder next to the
// exe, else a disc image (.iso) next to the exe. Empty if none.
std::filesystem::path FindGame(const std::filesystem::path& exe_dir);

// Whether a disc image or folder holds Knights Contract, and which version. The version this port was
// recompiled from (Europe, 0.0.0.3; config/supported-discs.json) is "ready"; another is refused, since
// the program is built from that one Default.xex.
rex::ui::LauncherDialog::GameCheck CheckGame(const std::filesystem::path& path);

}  // namespace kc
