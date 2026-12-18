// Knights Contract PC port: the program's icon, made from the player's own game (see kc_icon.cpp).

#pragma once

#include <cstdint>
#include <filesystem>
#include <vector>

namespace rex {
class Runtime;
}

namespace kc {

// The game's dashboard tile (the title image, id 0x8000, in the XDBF data of the loaded program) as a
// Windows .ico file (one 64x64 PNG entry). Empty if not found. No art ships with the port.
std::vector<uint8_t> MakeGameIcon(rex::Runtime* runtime);

// The saved icon (empty if none).
std::vector<uint8_t> ReadIconFile(const std::filesystem::path& path);

// Writes `ico` to `path` if that file is missing or different (shortcuts can use it).
void SaveIcon(const std::vector<uint8_t>& ico, const std::filesystem::path& path);

}  // namespace kc
