// Knights Contract - wide pictures (21:9, 32:9 and other shapes wider than 16:9; NOTES 37, PLAN B7).
//
// The game keeps drawing its 1280 x 720 frame. As in Forza 3's port (forza3_widescreen.cpp, the SDK's
// wide-picture layer):
// - the 3D cameras get the wide aspect. KC's field of view is vertical (hx::task::Camera +616, degrees),
//   so this is Hor+: the same height, more to the sides;
// - the 2D layer (Scaleform menus, HUD, text) is drawn narrower by the GPU emulation, picked by its vertex
//   shaders (SDK ui_squeeze_vs / ui_squeeze_x), so it keeps the 16:9 shape in the middle (no fill to the
//   sides, no HUD to the sides by default: NOTES 37);
// - the frame is shown at the wide shape (present_display_aspect) and drawn with more pixels across
//   (draw_resolution_scale_x_factor), so it stays sharp.
// 16:9 (the default, as the console) changes nothing. Shapes narrower than 16:9 (16:10, 4:3) keep the
// console's picture with bars.

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <string>

#include <rex/cvar.h>
#include <rex/hook.h>
#include <rex/logging.h>
#include <rex/ui/window.h>

#include "generated/default/knightscontract_init.h"
#include "kc_mouse.h"
#include "kc_wide.h"

REXCVAR_DEFINE_STRING(aspect_ratio, "16:9", "Knights Contract",
                      "Picture shape: 16:9 (the console's), auto (the display's), 21:9, 32:9, or any W:H "
                      "wider than 16:9. Wider screens see more to the sides; menus and HUD keep 16:9")
    .lifecycle(rex::cvar::Lifecycle::kHotReload);
REXCVAR_DEFINE_BOOL(wide_hud, true, "Knights Contract",
                    "Wide pictures: the play HUD's corner pieces at the screen's sides (true) or in the "
                    "16:9 middle (false). The pieces wholly inside the HUD's corners move (SDK ui_wide_hud_regions, "
                    "NOTES 37); never while a menu or popup is up")
    .lifecycle(rex::cvar::Lifecycle::kHotReload);
REXCVAR_DEFINE_STRING(kc_debug_ui_vs, "", "Knights Contract/Debug",
                      "Testing: the 2D layer's vertex shader list for wide pictures (as ui_squeeze_vs), in "
                      "place of the built-in one; '-' = none (3D view widened, 2D shown stretched)");
REXCVAR_DEFINE_BOOL(kc_debug_log_camera, false, "Knights Contract/Debug",
                    "Testing: log each camera's aspect (first 64 projection builds)");

namespace {
constexpr double kGameAspect = 16.0 / 9.0;

// The game's 2D vertex shaders (ucode hashes), from the draw log of the title menu, OPTIONS and the brightness
// screen (run drawlog2d, 2026-12-19: every draw of those frames is 2D). Scaleform's shape / text shaders keep
// the screen rows in c0 / c1 (clip x = dot(c0, pos), c0.x = 2 / (1280 x 20) for twips, c0.w the offset; run
// hudlog3): :s (the earlier :t read c3, which is 0, so every HUD piece seemed to sit at the centre). D3207A36 draws the masks (stencil, no pixel
// shader), squeezed with the shapes they cut. Not listed: the rect-list copies and post passes (71F25153,
// 0DAA10CA, 22E2D800, 1E6883FC, B6C9863F), drawn across the frame.
constexpr const char* kUiVertexShaders =
    "2D12E1F6FA78C277:s,D19182BE0951A742:s,103B6AAEE41C86E1:s,D3207A360ED87E80:s";

std::string UiVertexShaders() {
  const std::string& test = REXCVAR_GET(kc_debug_ui_vs);
  if (test == "-") return "";
  return test.empty() ? kUiVertexShaders : test;
}

double g_camera_aspect = 0.0;
bool g_hud_sides = false;      // ui_wide_hud as last set
int g_logged = 0;

double ParseAspect(std::string text) {
  for (auto& c : text) c = char(std::tolower(static_cast<unsigned char>(c)));
  if (text.empty() || text == "16:9" || text == "original") return 0.0;
  if (text == "auto") {
    const auto displays = rex::ui::EnumerateDisplays();
    if (displays.empty()) return 0.0;
    int index = rex::cvar::Query<int32_t>("monitor") - 1;
    if (index < 0 || index >= int(displays.size())) index = 0;
    const auto& d = displays[size_t(index)];
    return d.width > 0 && d.height > 0 ? double(d.width) / double(d.height) : 0.0;
  }
  if (text == "21:9") return 64.0 / 27.0;  // the marketing name of 2560 x 1080 (64:27) displays
  const size_t colon = text.find(':');
  if (colon == std::string::npos) return 0.0;
  try {
    const double w = std::stod(text.substr(0, colon));
    const double h = std::stod(text.substr(colon + 1));
    return w > 0.0 && h > 0.0 ? w / h : 0.0;
  } catch (...) {
    return 0.0;
  }
}

float LoadF(uint8_t* base, uint32_t a) {
  const uint32_t v = REX_LOAD_U32(a);
  float f;
  std::memcpy(&f, &v, 4);
  return f;
}
void StoreF(uint8_t* base, uint32_t a, float f) {
  uint32_t v;
  std::memcpy(&v, &f, 4);
  REX_STORE_U32(a, v);
}
bool IsGameAspect(float a) { return std::abs(double(a) - kGameAspect) < 0.01; }
}  // namespace

namespace kc {
double WideAspect() {
  const double a = ParseAspect(REXCVAR_GET(aspect_ratio));
  // Only wider than 16:9 (narrower shapes keep the console's picture with bars), up to 32:9.
  return a > kGameAspect + 0.01 ? std::min(a, 32.0 / 9.0) : 0.0;
}

bool ApplyWideScreenSettings() {
  double a = WideAspect();
  const std::string ui = UiVertexShaders();
  if (a > 0.0 && ui.empty() && REXCVAR_GET(kc_debug_ui_vs) != "-") {
    REXLOG_WARN("kc: wide picture {} asked for, but the 2D layer's shaders aren't listed yet: kept 16:9",
                REXCVAR_GET(aspect_ratio));
    a = 0.0;
  }
  g_camera_aspect = a;
  g_hud_sides = false;
  rex::cvar::SetFlagByName("ui_wide_hud", "false");
  // With wide_hud: only draws wholly inside the HUD's corner pieces move, each to its side (NOTES 33's picture
  // fractions, from the movies): the player's gauges and EXP (indicator_trap_gh) and the combo rank
  // (indicator_combo) top left, the key / witchcraft icons bottom right. By each draw's own centre KC's
  // glyph-at-a-time text split; by each element's origin one gauge's bar and frame parted (NOTES 37).
  rex::cvar::SetFlagByName("ui_wide_hud_by_origin", "false");
  rex::cvar::SetFlagByName("ui_wide_hud_regions", "L:0,0,0.5,0.37;L:0,0,0.25,0.76;R:0.74,0.62,1,1");
  if (a <= 0.0) {
    rex::cvar::SetFlagByName("ui_squeeze_vs", "");
    rex::cvar::SetFlagByName("ui_wide_fill", "false");
    rex::cvar::SetFlagByName("ui_squeeze_x", "1");
    rex::cvar::SetFlagByName("present_display_aspect", "0");
    rex::cvar::SetFlagByName("draw_resolution_scale_x_factor", "1");
    return false;
  }
  rex::cvar::SetFlagByName("draw_resolution_scale_x_factor", std::to_string(a / kGameAspect));
  const bool ok = rex::cvar::SetFlagByName("ui_squeeze_vs", ui) &&
                  rex::cvar::SetFlagByName("ui_squeeze_x", std::to_string(kGameAspect / a)) &&
                  // No fill to the sides: KC's footers are one text field nearly as wide as the frame, which the
                  // fill stretched with the backgrounds (wide219c w02); menu backgrounds stay in the middle.
                  rex::cvar::SetFlagByName("ui_wide_fill", "false") &&
                  rex::cvar::SetFlagByName("present_display_aspect", std::to_string(a));
  REXLOG_INFO("kc: wide picture {:.3f}:1 (3D cameras Hor+, menus and HUD at 16:9){}", a,
              ok ? "" : " - the GPU settings for it are missing");
  return ok;
}
}  // namespace kc

// hx::task::Camera, auto aspect (+608 set): the aspect from the render size (1280 / 720) into +612.
REX_HOOK_RAW(sub_829DFBB0) {
  const uint32_t cam = ctx.r3.u32;
  __imp__sub_829DFBB0(ctx, base);
  if (g_camera_aspect > 0.0 && IsGameAspect(LoadF(base, cam + 612))) {
    StoreF(base, cam + 612, float(g_camera_aspect));
  }
}

// HUD pieces to the sides only in play (wide_hud): menus and popups keep everything in the middle. Once a frame
// (the projection build above runs only when a camera changes, so it can't decide this).
void kc::WideHudTick() {
  const bool hud_sides = g_camera_aspect > 0.0 && REXCVAR_GET(wide_hud) && !kc::MenuInputRecent();
  if (hud_sides != g_hud_sides) {
    g_hud_sides = hud_sides;
    rex::cvar::SetFlagByName("ui_wide_hud", hud_sides ? "true" : "false");
    REXLOG_INFO("kc wide: HUD to the sides {}", hud_sides ? "on (play)" : "off");
  }
}

// hx::task::Camera's projection (matrix and frustum, +628..+640) from +612 aspect and +616 vertical field of
// view. Cameras with a fixed 16:9 aspect get the wide one for the build and keep their own value.
REX_HOOK_RAW(sub_829E1800) {
  const uint32_t cam = ctx.r3.u32;
  const bool auto_aspect = REX_LOAD_U32(cam + 608) != 0;
  const float stock = LoadF(base, cam + 612);
  if (REXCVAR_GET(kc_debug_log_camera) && g_logged < 64) {
    ++g_logged;
    REXLOG_INFO("kc camera {:08X} auto {} aspect {:.4f} fov {:.2f} near {:.3f} far {:.1f}", cam, auto_aspect,
                stock, LoadF(base, cam + 616), LoadF(base, cam + 620), LoadF(base, cam + 624));
  }
  const bool widen = g_camera_aspect > 0.0 && !auto_aspect && IsGameAspect(stock);
  if (widen) StoreF(base, cam + 612, float(g_camera_aspect));
  __imp__sub_829E1800(ctx, base);
  if (widen) StoreF(base, cam + 612, stock);
}
