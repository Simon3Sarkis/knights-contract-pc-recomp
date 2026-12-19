// Knights Contract PC port: the program's icon, made from the player's own game.
//
// Every Xbox 360 game carries its dashboard data (XDBF: achievements, strings, images) in a resource of
// its program. Image 0x8000 is the title's tile, the picture the console's dashboard shows for the game
// (Knights Contract: Gretchen's portrait, 64x64 PNG). Once the program is loaded, it is read from guest
// memory and wrapped as an .ico for the window; knightscontract.ico beside the exe (for the window and the
// shortcuts) gets every size from 16 to 256 px (SDK setup::WriteIcon) where the setup window exists.

#include "kc_icon.h"

#include <cstdio>
#include <cstring>

#include <rex/filesystem.h>
#include <rex/logging.h>
#include <rex/runtime.h>
#include <rex/platform.h>
#include <rex/system/xmemory.h>
#include <rex/ui/image_decode.h>
#if REX_PLATFORM_WIN32
#include <rex/ui/native_setup.h>
#endif

namespace kc {
namespace {

constexpr uint32_t kImageBase = 0x82000000;
constexpr uint32_t kImageSize = 0x00E80000;  // config/supported-discs.json
constexpr uint64_t kTitleImageId = 0x8000;
constexpr uint16_t kImageNamespace = 2;

uint16_t Be16(const uint8_t* p) { return uint16_t(p[0] << 8 | p[1]); }
uint32_t Be32(const uint8_t* p) {
  return uint32_t(p[0]) << 24 | uint32_t(p[1]) << 16 | uint32_t(p[2]) << 8 | p[3];
}
uint64_t Be64(const uint8_t* p) { return uint64_t(Be32(p)) << 32 | Be32(p + 4); }

}  // namespace

std::vector<uint8_t> MakeGameIcon(rex::Runtime* runtime) {
  std::vector<uint8_t> ico;
  if (!runtime || !runtime->memory()) return ico;
  const uint8_t* image = runtime->memory()->TranslateVirtual(kImageBase);
  if (!image) return ico;
  // XDBF header: magic, version, table length, table count, free length, free count; then the table
  // (namespace u16, id u64, offset u32, length u32) and the free list; data after them.
  for (uint32_t x = 0; x + 24 <= kImageSize; x += 4) {
    if (std::memcmp(image + x, "XDBF", 4) != 0) continue;
    const uint32_t table_len = Be32(image + x + 8), table_count = Be32(image + x + 12);
    const uint32_t free_len = Be32(image + x + 16);
    if (table_count > table_len || table_len > 0x10000 || free_len > 0x10000) continue;
    const uint64_t data = uint64_t(x) + 24 + uint64_t(table_len) * 18 + uint64_t(free_len) * 8;
    for (uint32_t i = 0; i < table_count; ++i) {
      const uint8_t* e = image + x + 24 + i * 18;
      if (Be16(e) != kImageNamespace || Be64(e + 2) != kTitleImageId) continue;
      const uint64_t at = data + Be32(e + 10);
      const uint32_t len = Be32(e + 14);
      if (at + len > kImageSize || len < 24 || std::memcmp(image + at, "\x89PNG", 4) != 0) break;
      const uint32_t w = Be32(image + at + 16), h = Be32(image + at + 20);
      // .ico: header, one directory entry, the PNG.
      ico.resize(22);
      const uint8_t header[6] = {0, 0, 1, 0, 1, 0};
      std::memcpy(ico.data(), header, 6);
      uint8_t* d = ico.data() + 6;
      d[0] = uint8_t(w >= 256 ? 0 : w);
      d[1] = uint8_t(h >= 256 ? 0 : h);
      d[2] = 0;   // palette
      d[3] = 0;
      d[4] = 1;   // planes
      d[5] = 0;
      d[6] = 32;  // bits per pixel
      d[7] = 0;
      std::memcpy(d + 8, &len, 4);  // little-endian (x86/ARM hosts)
      const uint32_t offset = 22;
      std::memcpy(d + 12, &offset, 4);
      ico.insert(ico.end(), image + at, image + at + len);
      return ico;
    }
  }
  REXLOG_WARN("kc: the game's dashboard tile was not found; the program keeps its default icon");
  return ico;
}

std::vector<uint8_t> ReadIconFile(const std::filesystem::path& path) {
  std::vector<uint8_t> ico;
  if (FILE* f = rex::filesystem::OpenFile(path, "rb")) {
    ico.resize(1 << 20);
    ico.resize(fread(ico.data(), 1, ico.size(), f));
    fclose(f);
  }
  if (ico.size() < 22 || ico[2] != 1) ico.clear();  // not an .ico
  return ico;
}

void SaveIcon(const std::vector<uint8_t>& ico, const std::filesystem::path& path) {
  if (ico.empty()) return;
#if REX_PLATFORM_WIN32
  // The tile (the PNG after the 22-byte .ico header) in every size Windows asks for; made once.
  if (const auto old = ReadIconFile(path); old.size() > 6 && old[4] > 1) return;
  int w = 0, h = 0;
  const std::vector<uint8_t> rgba = rex::ui::DecodeImageRGBA(ico.data() + 22, ico.size() - 22, w, h);
  if (!rgba.empty() && rex::ui::setup::WriteIcon(rgba, w, h, path)) return;
#endif
  std::vector<uint8_t> old;
  if (FILE* f = rex::filesystem::OpenFile(path, "rb")) {
    old.resize(ico.size() + 1);
    old.resize(fread(old.data(), 1, old.size(), f));
    fclose(f);
  }
  if (old == ico) return;
  if (FILE* f = rex::filesystem::OpenFile(path, "wb")) {
    fwrite(ico.data(), 1, ico.size(), f);
    fclose(f);
  }
}

}  // namespace kc
