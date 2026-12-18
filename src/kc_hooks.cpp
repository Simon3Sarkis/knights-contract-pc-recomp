// Knights Contract PC port: guest function hooks.
//
// Rule for this file (Stage A, 1:1): a hook may change how the host spends time, never what the game
// computes. Every hook has a switch (a cvar) and a NOTES.md entry with its evidence.

#include <cstdint>
#include <mutex>

#include <rex/cvar.h>
#include <rex/hook.h>
#include <rex/logging.h>

#include "generated/default/knightscontract_init.h"

REXCVAR_DEFINE_BOOL(kc_log_save_manager, false, "Knights Contract",
                    "Debug: log every state change of the game's save manager (sub_82239070)");

namespace {

// Save manager object fields read by the dispatcher sub_82239070 and its command handlers.
constexpr uint32_t kSaveFields[] = {0x6C, 0x74, 0x78, 0x7C, 0x84, 0x88, 0x8C, 0x90};
constexpr int kFieldCount = sizeof(kSaveFields) / sizeof(kSaveFields[0]);

std::mutex g_save_log_mutex;
uint32_t g_save_last[kFieldCount] = {};
uint32_t g_save_last_obj = 0;

}  // namespace

// sub_82239070: the save manager's per-frame dispatcher (switch on the command at +0x6C, 15 entries).
// Debug only: when kc_log_save_manager is on, log the fields after each step whenever one changed.
// The original always runs unchanged.
REX_HOOK_RAW(sub_82239070) {
  const uint32_t obj = ctx.r3.u32;
  __imp__sub_82239070(ctx, base);
  if (!REXCVAR_GET(kc_log_save_manager)) {
    return;
  }
  std::lock_guard<std::mutex> lock(g_save_log_mutex);
  uint32_t now[kFieldCount];
  bool changed = obj != g_save_last_obj;
  for (int i = 0; i < kFieldCount; ++i) {
    now[i] = REX_LOAD_U32(obj + kSaveFields[i]);
    changed |= now[i] != g_save_last[i];
  }
  if (!changed) {
    return;
  }
  REXLOG_INFO("save mgr {:08X}: cmd(6C)={} 74={} 78={} 7C={} 84={} 88={} 8C={} 90={}", obj, now[0],
              now[1], now[2], now[3], now[4], now[5], now[6], now[7]);
  g_save_last_obj = obj;
  for (int i = 0; i < kFieldCount; ++i) {
    g_save_last[i] = now[i];
  }
}

// --- The game's shader creation -----------------------------------------------------------------------
// Every shader the game creates passes through one of two functions (found 2026-12-18 by the code that
// tests for the Xbox 360 shader container magic 0x102A1100/0x102A1101, NOTES 18):
//   sub_824FE5A8 (container in r4): D3D's vertex / pixel shader creation (callers 824C586C, 824C6CD4),
//                 used for the shaders in the game's files;
//   sub_8249BC88 (container in r3): used by Scaleform's renderer (caller 82593158), which compiles its
//                 shaders from HLSL text in the program.
// The hooks read the microcode and hand it to kc::OnShaderCreated (kc_shader_prep.cpp), which keeps the
// shaders the game compiles itself for shader preparation at the next start. kc_log_shader_create logs
// each one. The originals always run unchanged.
REXCVAR_DEFINE_BOOL(kc_log_shader_create, false, "Knights Contract",
                    "Debug: log the shaders the game creates (function, type, size, hash)");

#define XXH_INLINE_ALL
#include <xxhash.h>
#include <set>
#include <vector>

#include "kc_shader_prep.h"

namespace {
std::mutex g_shader_log_mutex;
std::set<uint64_t> g_shader_logged;

void ShaderCreated(const char* fn, uint32_t c, uint32_t lr, uint8_t* base) {
  if (c < 0x10000 || c >= 0xFFFF0000u) return;
  const uint32_t magic = REX_LOAD_U32(c);
  if ((magic & 0xFFFFFFFEu) != 0x102A1100u) return;
  const uint32_t vsize = REX_LOAD_U32(c + 4), so = REX_LOAD_U32(c + 24);
  if (so < 0x24 || so >= vsize || vsize > 0x100000) return;
  const uint32_t po = REX_LOAD_U32(c + so), size = REX_LOAD_U32(c + so + 4);
  if (!size || size % 4 || size > 0x100000) return;
  std::vector<uint8_t> ucode(size);
  for (uint32_t k = 0; k < size; ++k) ucode[k] = REX_LOAD_U8(c + vsize + po + k);
  const uint32_t type = (magic & 1) ? 0u : 1u;  // the shader cache's bit: 0 vertex, 1 pixel
  kc::OnShaderCreated(type, ucode.data(), ucode.size());
  if (!REXCVAR_GET(kc_log_shader_create)) return;
  const uint64_t h = XXH3_64bits(ucode.data(), ucode.size());
  std::lock_guard<std::mutex> lock(g_shader_log_mutex);
  if (!g_shader_logged.insert(h).second) return;
  REXLOG_INFO("shader create {} {:08X}: {} {} words, hash {:016X} (lr {:08X})", fn, c,
              type ? "pixel" : "vertex", size / 4, h, lr);
}
}  // namespace

REX_HOOK_RAW(sub_824FE5A8) {
  ShaderCreated("824FE5A8", ctx.r4.u32, uint32_t(ctx.lr), base);
  __imp__sub_824FE5A8(ctx, base);
}

REX_HOOK_RAW(sub_8249BC88) {
  ShaderCreated("8249BC88", ctx.r3.u32, uint32_t(ctx.lr), base);
  __imp__sub_8249BC88(ctx, base);
}

// --- The game's menus (NOTES 20) -------------------------------------------------------------------------
// Debug only (kc_log_menus): what the menu movies send the game and what the game reads or calls in them,
// to plan PC SETTINGS and EXIT GAME in the game's own menus. The originals always run unchanged.
//   Command handlers (vtable slot 4 of the TaskFlash* screens; the title's is sub_8218C9B0): r6 holds the
//   command, two lists of values (+92/+96 and +116/+120) whose first value has its string at +8.
//   sub_8236AEA8 (r5 name: builds "_root.<name>"), sub_8236B340 and sub_8236B200 (r5 name / format):
//   the game's calls into a movie, each distinct name logged once.

REXCVAR_DEFINE_BOOL(kc_log_menus, false, "Knights Contract",
                    "Debug: log the commands the menu movies send and the names the game uses in them");

#include <string>

namespace {

std::mutex g_menu_log_mutex;
std::set<std::string> g_menu_names_seen;

bool GuestPtrOk(uint32_t p) { return p >= 0x40000000u && p < 0xFFFF0000u; }

std::string GuestStr(uint32_t p, uint8_t* base) {
  std::string s;
  if (!GuestPtrOk(p)) return "?";
  for (uint32_t i = 0; i < 96; ++i) {
    const uint8_t c = REX_LOAD_U8(p + i);
    if (!c) break;
    s.push_back(c >= 32 && c < 127 ? char(c) : '.');
  }
  return s;
}

std::string FirstValue(uint32_t args, uint32_t list, uint32_t count, uint8_t* base) {
  if (!REX_LOAD_U32(args + count)) return "";
  const uint32_t items = REX_LOAD_U32(args + list);
  if (!GuestPtrOk(items)) return "?";
  const uint32_t value = REX_LOAD_U32(items);
  if (!GuestPtrOk(value)) return "?";
  return GuestStr(REX_LOAD_U32(value + 8), base);
}

void MenuCommand(const char* fn, uint32_t task, uint32_t args, uint8_t* base) {
  if (!REXCVAR_GET(kc_log_menus) || !GuestPtrOk(args)) return;
  const std::string a = FirstValue(args, 92, 96, base), b = FirstValue(args, 116, 120, base);
  std::lock_guard<std::mutex> lock(g_menu_log_mutex);
  REXLOG_INFO("kc menu: {} task {:08X} command '{}' '{}'", fn, task, a, b);
}

void MenuName(const char* fn, uint32_t layer, uint32_t name, uint8_t* base) {
  if (!REXCVAR_GET(kc_log_menus)) return;
  const std::string n = GuestStr(name, base);
  std::lock_guard<std::mutex> lock(g_menu_log_mutex);
  if (g_menu_names_seen.insert(std::string(fn) + n).second) {
    REXLOG_INFO("kc menu: {} layer {} name '{}'", fn, int32_t(layer), n);
  }
}

}  // namespace

#define KC_MENU_COMMAND_HOOK(addr)                                                 \
  REX_HOOK_RAW(sub_##addr) {                                                       \
    MenuCommand(#addr, ctx.r3.u32, ctx.r6.u32, base);                              \
    __imp__sub_##addr(ctx, base);                                                  \
  }

KC_MENU_COMMAND_HOOK(8218C9B0)  // title
KC_MENU_COMMAND_HOOK(821784C8)
KC_MENU_COMMAND_HOOK(821798B8)
KC_MENU_COMMAND_HOOK(8217E4F0)
KC_MENU_COMMAND_HOOK(82181118)
KC_MENU_COMMAND_HOOK(82182480)
KC_MENU_COMMAND_HOOK(82182798)
KC_MENU_COMMAND_HOOK(8218E148)

REX_HOOK_RAW(sub_8236AEA8) { MenuName("8236AEA8", ctx.r4.u32, ctx.r5.u32, base); __imp__sub_8236AEA8(ctx, base); }
REX_HOOK_RAW(sub_8236B340) { MenuName("8236B340", ctx.r4.u32, ctx.r5.u32, base); __imp__sub_8236B340(ctx, base); }
REX_HOOK_RAW(sub_8236B200) { MenuName("8236B200", ctx.r4.u32, ctx.r5.u32, base); __imp__sub_8236B200(ctx, base); }
// sub_82364E00 (task r3, name r4, bool r5): sets a variable in the task's movie (title: "keyLock";
// TaskFlashMenuDialogEx: "_enable_yes_no").
REX_HOOK_RAW(sub_82364E00) { MenuName("82364E00", ctx.r5.u32, ctx.r4.u32, base); __imp__sub_82364E00(ctx, base); }
