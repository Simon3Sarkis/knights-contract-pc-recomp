// Knights Contract's look for the SDK's performance overlay (rex/ui/overlay/perf_overlay.h): the
// game's theme, its own font read from the player's files, and the screen areas its HUD uses.
// Example for the other ports; the values are from Knights Contract's NOTES 33 (its movies and
// pictures). Nothing here is shipped: the font is read from the game's files at run time.
//
// The screen kind (play, menus, cutscenes): menus while the game polls its menu input (kc_mouse's
// MenuInputRecent: title, options, pause menu, popups), else kc::SetPerfOverlayScreen's (play by default;
// in-engine cutscenes keep the play areas, which hold the subtitles). From the SDK session's example
// (_shared/perf-overlay, 2026-12-19); KC: the menu signal.

#include <algorithm>
#include <atomic>
#include <cstdint>
#include <cstring>
#include <span>
#include <string_view>
#include <unordered_map>
#include <vector>

#include <rex/cvar.h>
#include <rex/filesystem/entry.h>
#include <rex/filesystem/file.h>
#include <rex/filesystem/vfs.h>
#include <rex/logging.h>
#include <rex/system/kernel_state.h>
#include <rex/ui/overlay/perf_overlay.h>

#include "kc_mouse.h"

REXCVAR_DEFINE_INT32(kc_overlay_screen, -1, "Knights Contract",
                     "Testing: the screen the performance overlay keeps clear of: -1 = the game's "
                     "(SetPerfOverlayScreen), 0 play, 1 menus, 2 cutscenes")
    .range(-1, 2)
    .lifecycle(rex::cvar::Lifecycle::kHotReload);

namespace kc {

enum class PerfOverlayScreen { kPlay, kMenu, kCutscene };
void SetPerfOverlayScreen(PerfOverlayScreen screen);

namespace {

namespace po = rex::ui::perf_overlay;

std::atomic<PerfOverlayScreen> g_screen{PerfOverlayScreen::kPlay};

// FOT-Rodin Pro DB, the game's one font: a Scaleform compacted font (tag 1005) in
// FS/ui/gfxfontlib_jp/gfxfontlib.gfx. Format: Knights Contract's tools/kc_font.py.
constexpr std::string_view kFontPath = "game:\\finalizedXbox360\\FS\\ui\\gfxfontlib_jp\\gfxfontlib.gfx";
constexpr std::string_view kFontName{"FOT-Rodin Pro DB\0", 17};

class Reader {
 public:
  Reader(const std::vector<uint8_t>& b, size_t p) : b_(b), p_(p) {}
  bool ok() const { return ok_; }
  size_t pos() const { return p_; }
  uint32_t Bytes(size_t n) {  // little-endian
    if (p_ + n > b_.size()) {
      ok_ = false;
      return 0;
    }
    uint32_t v = 0;
    for (size_t i = 0; i < n; ++i) {
      v |= uint32_t(b_[p_ + i]) << (8 * i);
    }
    p_ += n;
    return v;
  }
  // SInt15 / UInt15: an even first byte is a 1-byte value, an odd one a 2-byte value; >> 1.
  int S15() {
    if (p_ >= b_.size()) {
      ok_ = false;
      return 0;
    }
    if (b_[p_] & 1) {
      return int16_t(Bytes(2)) >> 1;
    }
    return int8_t(Bytes(1)) >> 1;
  }
  int U15() {
    if (p_ >= b_.size()) {
      ok_ = false;
      return 0;
    }
    if (b_[p_] & 1) {
      return int(Bytes(2) >> 1);
    }
    return int(Bytes(1) >> 1);
  }
  uint8_t Peek() const { return p_ < b_.size() ? b_[p_] : 0; }
  uint64_t Wide(size_t n) {
    if (p_ + n > b_.size()) {
      ok_ = false;
      return 0;
    }
    uint64_t v = 0;
    for (size_t i = 0; i < n; ++i) {
      v |= uint64_t(b_[p_ + i]) << (8 * i);
    }
    p_ += n;
    return v;
  }

 private:
  const std::vector<uint8_t>& b_;
  size_t p_;
  bool ok_ = true;
};

int SignExtend(uint64_t v, int bits) {
  const uint64_t m = 1ull << (bits - 1);
  return int(int64_t((v & ((1ull << bits) - 1)) ^ m) - int64_t(m));
}

bool ReadGameFile(std::string_view path, std::vector<uint8_t>& out) {
  auto* kernel = rex::system::kernel_state();
  auto* vfs = kernel ? kernel->file_system() : nullptr;
  rex::filesystem::Entry* entry = vfs ? vfs->ResolvePath(path) : nullptr;
  rex::filesystem::File* file = nullptr;
  if (!entry || XFAILED(entry->Open(0x80000000 /* generic read */, &file)) || !file) {
    return false;
  }
  out.resize(entry->size());
  size_t got = 0;
  const bool ok = !XFAILED(file->ReadSync(std::span<uint8_t>(out), 0, &got)) && got == out.size();
  file->Destroy();
  return ok;
}

bool ReadFont(po::Font& font) {
  std::vector<uint8_t> data;
  if (!ReadGameFile(kFontPath, data)) {
    return false;  // not mounted yet, or not there: the overlay asks again, then uses its own
  }
  if (data.size() < 64 || std::memcmp(data.data(), "GFX", 3) != 0) {
    REXLOG_WARN("kc: performance overlay font: {} isn't an uncompressed movie", kFontPath);
    return false;
  }
  data.erase(data.begin(), data.begin() + 8);  // the movie header
  auto it = std::search(data.begin(), data.end(), kFontName.begin(), kFontName.end());
  if (it == data.end()) {
    return false;
  }
  const size_t base = size_t(it - data.begin());
  Reader r(data, base + kFontName.size());
  r.Bytes(2);  // flags
  r.Bytes(2);  // nominal size (256 units)
  const int ascent = int16_t(r.Bytes(2)), descent = int16_t(r.Bytes(2));
  r.Bytes(2);  // leading
  const uint32_t count = r.Bytes(4), table = r.Bytes(4);
  const size_t table_at = base + kFontName.size() + 18 + table;
  if (!r.ok() || table_at + size_t(count) * 8 > data.size()) {
    return false;
  }
  std::unordered_map<uint32_t, std::pair<int, uint32_t>> glyphs;  // code: advance, offset
  Reader t(data, table_at);
  for (uint32_t i = 0; i < count; ++i) {
    const uint32_t code = t.Bytes(2), advance = t.Bytes(2), offset = t.Bytes(4);
    glyphs[code] = {int(advance), offset};
  }
  // Edge type: bytes, fields, bits per field (0-1 horizontal, 2-3 vertical, 4-7 line, 8-13 curve).
  static constexpr int kEdges[14][3] = {{2, 1, 12}, {3, 1, 20}, {2, 1, 12}, {3, 1, 20},
                                        {2, 2, 6},  {3, 2, 10}, {4, 2, 14}, {5, 2, 18},
                                        {3, 4, 5},  {4, 4, 7},  {5, 4, 9},  {6, 4, 11},
                                        {7, 4, 13}, {8, 4, 15}};
  std::vector<uint32_t> codes;
  for (uint32_t c = 32; c < 127; ++c) {
    codes.push_back(c);
  }
  codes.push_back(0xB0);
  for (uint32_t code : codes) {
    auto g = glyphs.find(code);
    if (g == glyphs.end()) {
      continue;
    }
    po::Font::Outline outline;
    outline.codepoint = code;
    outline.advance = float(g->second.first);
    Reader p(data, base + g->second.second);
    for (int i = 0; i < 4; ++i) {
      p.S15();  // bounds
    }
    const int contours = p.U15();
    for (int c = 0; c < contours && p.ok(); ++c) {
      int x = p.S15(), y = p.S15();
      const int edges = p.U15() >> 2;
      std::vector<po::Font::OutlinePoint> points{{float(x), float(y), false}};
      for (int e = 0; e < edges && p.ok(); ++e) {
        const int type = p.Peek() & 15;
        if (type > 13) {
          return false;
        }
        const int size = kEdges[type][0], fields = kEdges[type][1], bits = kEdges[type][2];
        const uint64_t v = p.Wide(size_t(size)) >> 4;
        int f[4] = {};
        for (int k = 0; k < fields; ++k) {
          f[k] = SignExtend(v >> (bits * k), bits);
        }
        if (type <= 1) {
          x += f[0];
          points.push_back({float(x), float(y), false});
        } else if (type <= 3) {
          y += f[0];
          points.push_back({float(x), float(y), false});
        } else if (type <= 7) {
          x += f[0];
          y += f[1];
          points.push_back({float(x), float(y), false});
        } else {
          const int cx = x + f[0], cy = y + f[1];
          x = cx + f[2];
          y = cy + f[3];
          points.push_back({float(cx), float(cy), true});
          points.push_back({float(x), float(y), false});
        }
      }
      outline.contours.push_back(std::move(points));
    }
    if (!p.ok()) {
      return false;
    }
    font.outlines.push_back(std::move(outline));
  }
  font.name = "FOT-Rodin Pro DB (gfxfontlib.gfx)";
  font.ascent = float(ascent);
  font.descent = float(descent);
  font.even_odd = true;
  return !font.outlines.empty();
}

// Picture fractions (x0, y0, x1, y1) of the HUD, NOTES 33.
struct Area {
  float x0, y0, x1, y1;
};
constexpr Area kPlay[] = {
    {0.000f, 0.053f, 0.400f, 0.353f},  // Gretchen HP, magic, EXP
    {0.767f, 0.641f, 0.962f, 0.976f},  // key / witchcraft icons
    {0.000f, 0.000f, 0.451f, 0.753f},  // combo rank and score
    {0.061f, 0.706f, 0.599f, 0.927f},  // boss HP
    {0.404f, 0.045f, 0.545f, 0.207f},  // count-down
    {0.588f, 0.073f, 0.896f, 0.309f},  // tutorial hint box
    {0.100f, 0.780f, 0.931f, 0.910f},  // messages and subtitles
    {0.748f, 0.683f, 0.977f, 0.997f},  // saving / loading icon
    {0.310f, 0.254f, 0.690f, 0.616f},  // yes / no popup
};
// Menus, measured on the game's frames with tools/text_boxes.py (NOTES 33, 2026-12-19 correction: the first list
// had only the options screen's title and footer): title menu (hud219 h01, pcm2 m02), OPTIONS (menus3 m07),
// PC SETTINGS pages (apply2 a01), pause menu tabs (pcp6 q01 / q02), tutorial popup (pcp6 q00), and NOW LOADING...
// (SDK picture 16x9 menu). The top right (x > 0.82, y < 0.25) is empty in all of them.
constexpr Area kMenu[] = {
    {0.278f, 0.171f, 0.563f, 0.699f},  // title menu rows
    {0.112f, 0.805f, 0.475f, 0.847f},  // title menu / OPTIONS description line
    {0.058f, 0.082f, 0.476f, 0.189f},  // options and PC SETTINGS page titles
    {0.230f, 0.256f, 0.925f, 0.682f},  // options and PC SETTINGS rows (Display's values and arrows to 0.925)
    {0.177f, 0.083f, 0.726f, 0.724f},  // pause menu tabs and rows
    {0.234f, 0.035f, 0.702f, 0.868f},  // tutorial popup
    {0.212f, 0.868f, 0.945f, 0.921f},  // footers (PC SETTINGS' Close to 0.94)
    {0.800f, 0.230f, 0.930f, 0.420f},  // NEW GAME's difficulty list (PAGE / SQUIRE / KNIGHT)
    {0.130f, 0.365f, 0.855f, 0.635f},  // title screen logo with its glow (ovl169 present_020050)
    {0.380f, 0.730f, 0.620f, 0.792f},  // title screen "Press START button" (copyright: in the footers' area)
    {0.748f, 0.683f, 0.977f, 0.997f},  // NOW LOADING... / saving icon
};
constexpr Area kCutscene[] = {
    {0.100f, 0.780f, 0.931f, 0.910f},  // subtitles
};

void HudAreas(const po::Screen& screen, std::vector<po::Rect>& areas) {
  std::span<const Area> list;
  const int forced = REXCVAR_GET(kc_overlay_screen);
  const PerfOverlayScreen now = forced >= 0         ? PerfOverlayScreen(forced)
                                : MenuInputRecent() ? PerfOverlayScreen::kMenu
                                                    : g_screen.load(std::memory_order_relaxed);
  switch (now) {
    case PerfOverlayScreen::kMenu:
      list = kMenu;
      break;
    case PerfOverlayScreen::kCutscene:
      list = kCutscene;
      break;
    default:
      list = kPlay;
      break;
  }
  for (const Area& a : list) {
    areas.push_back(screen.Picture(a.x0, a.y0, a.x1, a.y1));
  }
}

// The game's hint box: black at about 60%, rounded, no border; labels #cccccc, values white,
// the game's amber for slow frames; text 0.024 of the height (the font's em; the line is
// ascent + descent = 1.24 em).
struct Install {
  Install() {
    po::Theme theme;
    theme.box = 0x00000099;
    theme.border = 0x00000000;
    theme.text = 0xFFFFFFFF;
    theme.label = 0xCCCCCCFF;
    theme.graph_line = 0xFFFFFFFF;
    theme.graph_fill = 0xFFFFFF33;
    theme.graph_target = 0xCCCCCC80;
    theme.graph_spike = 0xF9B94FFF;
    theme.text_size = 32.0f;  // 0.024 x 1080 em
    theme.small_text_size = 27.0f;
    theme.corner_radius = 12.0f;
    theme.padding_x = 18.0f;
    theme.padding_y = 10.0f;
    theme.line_gap = 3.0f;
    theme.margin = 13.0f;
    theme.graph_width = 220.0f;
    theme.graph_height = 44.0f;
    theme.corner = 0;  // top right: free in play above the hint box, and in menus
    po::SetTheme(theme);
    po::SetFontCallback(ReadFont);
    po::SetHudAreasCallback(HudAreas);
  }
};
const Install g_install;

}  // namespace

void SetPerfOverlayScreen(PerfOverlayScreen screen) {
  g_screen.store(screen, std::memory_order_relaxed);
}

}  // namespace kc
