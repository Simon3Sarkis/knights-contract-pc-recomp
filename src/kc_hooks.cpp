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
