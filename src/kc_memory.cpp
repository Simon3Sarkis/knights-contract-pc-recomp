// The game's memcpy and memset with the host's own (off by default).
//
// sub_8269AB30 is the console library's memcpy (r3 = to, r4 = from, r5 = bytes; returns r3): bytes to an 8-byte border, then 8, 4 or 1 at a
// time, always upwards. sub_8269B110 is its memset (r3, r4 = value, r5 = bytes; r3 stays). Translated they are loops of single loads and
// stores with a byte swap each. In episode 2004 on the Deck memcpy had 5 to 6 % of the listed samples of the main and render threads,
// memset 10 to 11 % of two others (run dperf, NOTES 69). There is no memmove in the game that would call them.
//
// The original runs where the host's could differ:
//  - copying upwards onto itself (to lies inside the source): the game's copy then repeats the first bytes;
//  - device registers and the write window at 0x7F000000: those need single accesses the emulator knows;
//  - a range that crosses 0xE0000000, above which guest memory is mapped 4 KB further on (Windows), or the end of memory.
// Pages that the graphics emulation watches are write protected; the fault handler lets any instruction through again.

#include <cstdint>
#include <cstring>

#include <rex/cvar.h>
#include <rex/hook.h>
#include <rex/ppc/func.h>

#include "knightscontract_init.h"

REXCVAR_DEFINE_BOOL(kc_host_memory, false, "Knights Contract",
                    "Copy and fill memory with the host's functions instead of the game's translated loops")
    .lifecycle(rex::cvar::Lifecycle::kHotReload);

namespace {

// One stretch of ordinary memory, so one stretch for the host too.
bool Plain(uint32_t address, uint32_t bytes) {
  const uint64_t end = uint64_t(address) + bytes;
  if (end > 0x100000000ull) return false;
  if (address < 0xE0000000u && end > 0xE0000000ull) return false;
  return end <= 0x7F000000ull || address >= 0x80000000u;
}

}  // namespace

REX_HOOK_RAW(sub_8269AB30) {
  const uint32_t to = ctx.r3.u32, from = ctx.r4.u32, bytes = ctx.r5.u32;
  if (!REXCVAR_GET(kc_host_memory) || !Plain(to, bytes) || !Plain(from, bytes) || (to > from && to - from < bytes)) {
    __imp__sub_8269AB30(ctx, base);
    return;
  }
  std::memmove(REX_RAW_ADDR(to), REX_RAW_ADDR(from), bytes);  // may overlap downwards, which the game's copy gets right too
}

REX_HOOK_RAW(sub_8269B110) {
  const uint32_t to = ctx.r3.u32, bytes = ctx.r5.u32;
  if (!REXCVAR_GET(kc_host_memory) || !Plain(to, bytes)) {
    __imp__sub_8269B110(ctx, base);
    return;
  }
  std::memset(REX_RAW_ADDR(to), int(ctx.r4.u8), bytes);
}
