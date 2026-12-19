// Knights Contract PC port: where the player's game is (an extracted folder, or a disc image read in
// place) and the check the setup window shows. See kc_launcher.cpp.

#pragma once

#include <filesystem>

#include <cstdint>
#include <string>
#include <vector>

namespace kc {

struct GameCheck {
  bool ok = false;
  std::string message;
};

// game_data_root (command line or the player's settings), else an extracted game\ folder next to the
// exe, else a disc image (.iso) next to the exe. Empty if none.
std::filesystem::path FindGame(const std::filesystem::path& exe_dir);

// Whether a disc image or folder holds Knights Contract, and which version. The version this port was
// recompiled from (Europe, 0.0.0.3; config/supported-discs.json) is "ready"; another is refused, since
// the program is built from that one Default.xex.
GameCheck CheckGame(const std::filesystem::path& path);

// The game's own picture from a disc image or folder: the title thumbnail (64x64 PNG) in NxeArt's
// package header. Empty if not found. Nothing is shipped with the port.
std::vector<uint8_t> ReadGameArt(const std::filesystem::path& path);

}  // namespace kc
