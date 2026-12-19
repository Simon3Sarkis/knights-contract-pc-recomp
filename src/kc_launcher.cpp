// Knights Contract PC port: the player's game, as an extracted folder (game\ next to the exe, where the
// setup window puts it, kc_install.cpp) or a disc image (.iso, read in place), and its check.

#include "kc_launcher.h"

#include <algorithm>
#include <cctype>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <span>
#include <string>
#include <vector>

#include <fmt/format.h>

#include <rex/cvar.h>
#include <rex/filesystem.h>
#include <rex/filesystem/devices/disc_image_device.h>
#include <rex/filesystem/entry.h>
#include <rex/filesystem/file.h>
#include <rex/logging.h>
#include <rex/system/xtypes.h>

REXCVAR_DEFINE_BOOL(kc_check_setup, false, "Knights Contract",
                    "Log which game would be used and its check, then exit: 0 = playable");

namespace kc {
namespace fs = std::filesystem;
namespace {

// The Default.xex this port was recompiled from (Knights Contract, Europe, 0.0.0.3; SHA-1 467C093B...,
// config/supported-discs.json): size and FNV-1a 64.
constexpr uint64_t kXexSize = 13250560;
constexpr uint64_t kXexFnv1a64 = 0x632a416a85146218ull;
constexpr uint32_t kTitleId = 0x4E4D0821;

uint64_t Fnv1a64(std::span<const uint8_t> data) {
  uint64_t h = 0xcbf29ce484222325ull;
  for (uint8_t b : data) h = (h ^ b) * 0x100000001b3ull;
  return h;
}

uint32_t ReadBe32(const std::vector<uint8_t>& d, size_t at) {
  return at + 4 <= d.size() ? uint32_t(d[at]) << 24 | uint32_t(d[at + 1]) << 16 |
                                  uint32_t(d[at + 2]) << 8 | uint32_t(d[at + 3])
                            : 0;
}

// Title ID and version from the XEX2 execution info header (key 0x00040006); 0 if absent.
void ReadExecutionInfo(const std::vector<uint8_t>& xex, uint32_t& title_id, uint32_t& version) {
  title_id = version = 0;
  const uint32_t count = ReadBe32(xex, 0x14);
  for (uint32_t i = 0; i < count && i < 64; ++i) {
    const size_t entry = 0x18 + size_t(i) * 8;
    if (ReadBe32(xex, entry) == 0x00040006) {
      const size_t info = ReadBe32(xex, entry + 4);
      version = ReadBe32(xex, info + 4);
      title_id = ReadBe32(xex, info + 12);
      return;
    }
  }
}

bool IsIso(const fs::path& p) {
  std::string ext = p.extension().string();
  for (auto& c : ext) c = char(std::tolower(static_cast<unsigned char>(c)));
  return ext == ".iso";
}

// A top-level file of a game folder or disc image (empty on failure); *image_ok false if a file
// path is no disc image.
std::vector<uint8_t> ReadGameFile(const fs::path& path, const char* name, bool* image_ok) {
  std::vector<uint8_t> data;
  *image_ok = true;
  std::error_code ec;
  if (fs::is_directory(path, ec)) {
    for (const auto& entry : fs::directory_iterator(path, ec)) {
      std::string file = rex::path_to_utf8(entry.path().filename());
      std::string want = name;
      for (auto& c : file) c = char(std::tolower(static_cast<unsigned char>(c)));
      for (auto& c : want) c = char(std::tolower(static_cast<unsigned char>(c)));
      if (file != want || !entry.is_regular_file(ec)) continue;
      if (FILE* f = rex::filesystem::OpenFile(entry.path(), "rb")) {
        data.resize(size_t(entry.file_size(ec)));
        data.resize(fread(data.data(), 1, data.size(), f));
        fclose(f);
      }
      break;
    }
    return data;
  }
  rex::filesystem::DiscImageDevice device("\\Device\\LauncherCheck", path);
  if (!device.Initialize()) {
    *image_ok = false;
    return data;
  }
  rex::filesystem::Entry* entry = device.ResolvePath(name);
  rex::filesystem::File* file = nullptr;
  if (!entry || XFAILED(entry->Open(0x80000000 /* GENERIC_READ */, &file)) || !file) {
    return data;
  }
  data.resize(entry->size());
  size_t read = 0;
  if (XFAILED(file->ReadSync(std::span<uint8_t>(data), 0, &read)) || read != data.size()) {
    data.clear();
  }
  file->Destroy();
  return data;
}

std::string VersionText(uint32_t v) {
  return fmt::format("{}.{}.{}.{}", v >> 28, (v >> 24) & 0xF, (v >> 8) & 0xFFFF, v & 0xFF);
}

std::vector<fs::path> IsosIn(const fs::path& dir) {
  std::vector<fs::path> isos;
  std::error_code ec;
  if (dir.empty() || !fs::is_directory(dir, ec)) return isos;
  for (const auto& entry : fs::directory_iterator(dir, ec)) {
    if (IsIso(entry.path()) && entry.is_regular_file(ec)) isos.push_back(entry.path());
  }
  std::sort(isos.begin(), isos.end());
  return isos;
}

}  // namespace

fs::path FindGame(const fs::path& exe_dir) {
  std::error_code ec;
  // 1. The command line or the player's settings file.
  fs::path configured = rex::cvar::Query<std::string>("game_data_root");
  if (!configured.empty()) {
    configured = configured.is_relative() ? exe_dir / configured : configured;
    if (fs::exists(configured, ec)) return configured;
  }
  // 2. An extracted game folder next to the exe.
  if (fs::is_regular_file(exe_dir / "game" / "Default.xex", ec) ||
      fs::is_regular_file(exe_dir / "game" / "default.xex", ec)) {
    return exe_dir / "game";
  }
  // 3. A disc image next to the exe.
  const auto isos = IsosIn(exe_dir);
  return isos.empty() ? configured : isos.front();
}

GameCheck CheckGame(const fs::path& path) {
  std::error_code ec;
  if (path.empty() || !fs::exists(path, ec)) {
    return {false, "Select your Knights Contract disc image (.iso) or a folder with its files."};
  }
  bool image_ok = true;
  const std::vector<uint8_t> xex = ReadGameFile(path, "default.xex", &image_ok);
  if (!image_ok) return {false, "This file isn't an Xbox 360 disc image."};
  if (xex.size() < 4 || std::memcmp(xex.data(), "XEX2", 4) != 0) {
    return {false, "This has no Xbox 360 game executable (Default.xex)."};
  }
  uint32_t title_id, version;
  ReadExecutionInfo(xex, title_id, version);
  const uint64_t hash = Fnv1a64(xex);
  if (xex.size() == kXexSize && hash == kXexFnv1a64) {
    return {true, "Ready: Knights Contract (Europe), version 0.0.0.3, the version this port was made from."};
  }
  // Logged so a report says which version it was.
  REXLOG_WARN("Game check: other version: title {:08X}, version {:08X}, Default.xex {} bytes, FNV-1a "
              "64 {:016x}",
              title_id, version, xex.size(), hash);
  // The owner's wording (2026-12-18): plainly that it can't be installed, and why.
  constexpr const char* kCant =
      "This isn't Knights Contract version 0.0.0.3 (Europe), the version this port was made from. It can't be "
      "installed";
  if (title_id != kTitleId) {
    return {false, fmt::format("{}: it's another game (title {:08X}).", kCant, title_id)};
  }
  if (version != 3) {
    return {false, fmt::format("{}: this is version {}.", kCant, VersionText(version))};
  }
  return {false, fmt::format("{}: its game program differs (another region or a changed file).", kCant)};
}

std::vector<uint8_t> ReadGameArt(const fs::path& path) {
  // NxeArt: an STFS (PIRS) package; its header carries the title's thumbnail (64x64 PNG), the same
  // picture as the dashboard tile in Default.xex, readable without decrypting anything.
  bool image_ok = true;
  const std::vector<uint8_t> pkg = ReadGameFile(path, "NxeArt", &image_ok);
  for (const auto& [size_at, data_at] : {std::pair<size_t, size_t>{0x1716, 0x571A}, {0x1712, 0x171A}}) {
    const uint32_t size = ReadBe32(pkg, size_at);
    if (size >= 8 && size <= 0x4000 && data_at + size <= pkg.size() &&
        std::memcmp(pkg.data() + data_at, "\x89PNG", 4) == 0) {
      return std::vector<uint8_t>(pkg.begin() + data_at, pkg.begin() + data_at + size);
    }
  }
  return {};
}

}  // namespace kc
