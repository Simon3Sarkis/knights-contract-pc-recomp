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

// The game's menus (logging, PC SETTINGS and EXIT GAME): kc_menu.cpp.
