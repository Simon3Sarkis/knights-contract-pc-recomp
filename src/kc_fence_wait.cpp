// The game's wait for a GPU fence: spin first, then sleep between checks (off = as the game does, spinning).
//
// sub_8247F968 (the graphics library's wait) calls sub_82474638 until it returns 0. That one does 32 db16cyc (on the console they
// hand the core to its other thread; here they do nothing), checks the fence and the tick count, and returns 1 while the wait goes on.
// In play on the Steam Deck the main thread and the render thread spent over half their samples in it (NOTES 47): two cores at full
// clock for nothing, out of the 15 W that the graphics card needs too.
//
// The original step runs every time, so its fence compare, its 5000-tick hang check and its return value are untouched; only the time
// between two steps changes. Short waits stay as they are: the sleep starts after kc_fence_wait_spin_us. The scheme is Top Spin 3's.
// The runs that called it bad here (NOTES 48, 50) had never left the title screen: see NOTES 69.

#include <chrono>
#include <cstdint>
#include <thread>

#include <rex/cvar.h>
#include <rex/hook.h>
#include <rex/ppc/func.h>

#include "knightscontract_init.h"

#if defined(_WIN32)
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#endif

REXCVAR_DEFINE_INT32(kc_fence_wait_pause_us, -1, "Knights Contract",
                     "The game's wait for the graphics card: -1 spins as the game does; 0 yields the thread between checks; "
                     "N sleeps N microseconds between checks once the wait has lasted kc_fence_wait_spin_us (less power "
                     "on a Steam Deck; Windows can't sleep that short)")
    .lifecycle(rex::cvar::Lifecycle::kHotReload);
REXCVAR_DEFINE_INT32(kc_fence_wait_spin_us, 200, "Knights Contract",
                     "With kc_fence_wait_pause_us above 0: spin this long before the first sleep")
    .range(0, 100000)
    .lifecycle(rex::cvar::Lifecycle::kHotReload);

namespace {

void SleepMicroseconds(int64_t us) {
#if defined(_WIN32)
  // 100 ns units; Windows rounds up to its timer (0.5 ms at best), Proton keeps to it.
  using NtDelayExecutionFn = LONG(NTAPI*)(BOOLEAN, PLARGE_INTEGER);
  static const auto delay =
      reinterpret_cast<NtDelayExecutionFn>(GetProcAddress(GetModuleHandleW(L"ntdll.dll"), "NtDelayExecution"));
  if (delay) {
    LARGE_INTEGER interval;
    interval.QuadPart = -us * 10;
    delay(FALSE, &interval);
    return;
  }
#endif
  std::this_thread::sleep_for(std::chrono::microseconds(us));
}

}  // namespace

REX_HOOK_RAW(sub_82474638) {
  const uint32_t wait = ctx.r3.u32;
  __imp__sub_82474638(ctx, base);
  const int32_t pause_us = REXCVAR_GET(kc_fence_wait_pause_us);
  if (pause_us < 0 || ctx.r3.u32 == 0) return;  // as the game does, or the wait is over
  if (pause_us == 0) {
    std::this_thread::yield();
    return;
  }
  // A new wait: sub_82474528 has stamped the block on the stack with the time base (+ 20).
  thread_local uint32_t t_wait = 0, t_stamp = 0;
  thread_local std::chrono::steady_clock::time_point t_since;
  const uint32_t stamp = REX_LOAD_U32(wait + 20);
  const auto now = std::chrono::steady_clock::now();
  if (wait != t_wait || stamp != t_stamp) {
    t_wait = wait;
    t_stamp = stamp;
    t_since = now;
  }
  if (now - t_since >= std::chrono::microseconds(REXCVAR_GET(kc_fence_wait_spin_us))) SleepMicroseconds(pause_us);
}
