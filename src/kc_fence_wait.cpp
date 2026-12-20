// kc_power: the game's GPU fence wait spin with a pause between checks (test switch, off = stock).
//
// sub_8247F968 (the graphics library's wait for a GPU fence, NOTES "fence wait") loops calling
// sub_82474638 until it returns 0. sub_82474638 does 32 db16cyc (a guest yield of the hardware
// thread on the console, nothing in the recompiled code), checks the fence state and the tick
// count, and returns 1 while still waiting. On the Steam Deck the game's main thread and render
// thread spend over half their samples in this spin (run kstk3, NOTES): a whole core spinning,
// power the GPU/command thread could use under the APU limit.
//
//   kc_fence_wait_pause_us   -1: stock (spin). 0: yield the thread after each check. N > 0: sleep N us.

#include <chrono>
#include <thread>

#include <rex/cvar.h>
#include <rex/hook.h>
#include <rex/ppc/func.h>

#include "generated/default/knightscontract_init.h"

REXCVAR_DEFINE_INT32(kc_fence_wait_pause_us, -1, "Knights Contract",
                     "The game's GPU fence wait spin: -1 spins as the game does, 0 yields the thread after "
                     "each check, N sleeps N microseconds (less power on a power-limited PC or Steam Deck)")
    .lifecycle(rex::cvar::Lifecycle::kHotReload);

REX_HOOK_RAW(sub_82474638) {
  __imp__sub_82474638(ctx, base);
  const int32_t pause_us = REXCVAR_GET(kc_fence_wait_pause_us);
  if (pause_us < 0 || ctx.r3.u32 == 0) return;  // stock, or the wait is over
  if (pause_us == 0) {
    std::this_thread::yield();
  } else {
    std::this_thread::sleep_for(std::chrono::microseconds(pause_us));
  }
}
