// Knights Contract PC port: frame-pacing probe (debug, kc_probe_frame, default off; NOTES 35).
//
// Finds what holds the game at 30 FPS in play: counts, per 2-second window, the calls of the game's
// waits and clocks, the host time spent inside them and their callers (the guest return address).
// The originals always run unchanged; with the switch off the hooks only test one flag.
//   sub_82694658  SleepEx (KeDelayExecutionThread), r3 = milliseconds
//   sub_826946E8  WaitForSingleObjectEx (NtWaitForSingleObjectEx), r4 = timeout ms
//   sub_82490440  the graphics library's KeWaitForSingleObject wait
//   sub_82691F70  QueryPerformanceCounter (mftb)
//   sub_824853C0  the graphics library's present (VdSwap)
//   sub_829ECDF0  the engine's frame update (fixed step: ratio = _deltaTimeFactor, dt = factor / _frameRate)
//   sub_8226D448  a fixed-step delta time setter (same formula); sub_8231CDF8 the measured one (counter)
// With the frame updates, the log also gives the main object's _deltaTime / _deltaTimeRatio / _frameRate.

#include <algorithm>
#include <array>
#include <atomic>
#include <chrono>
#include <climits>
#include <cstdio>
#include <cstdint>
#include <cstring>
#include <map>
#include <mutex>
#include <string>
#include <vector>

#include <rex/cvar.h>
#include <rex/hook.h>
#include <rex/logging.h>

#include "generated/default/knightscontract_init.h"

REXCVAR_DEFINE_BOOL(kc_probe_frame, false, "Knights Contract",
                    "Debug: log every 2 s the calls of the game's waits and clocks (Sleep, waits, "
                    "performance counter, present), the time spent in them and their callers");

namespace {

enum Probe { kSleep, kWait, kGpuWait, kClock, kPresent, kUpdate, kFixedDt, kMeasuredDt, kCount };
const char* kNames[kCount] = {"Sleep", "WaitForSingleObjectEx", "gpu wait", "QPC",        "present",
                              "frame update", "fixed dt", "measured dt"};
std::atomic<uint32_t> g_main{0};  // hx::System::Main, from the frame update
uint8_t* g_base = nullptr;          // guest memory, from the same hook

struct Stats {
  uint64_t calls = 0;
  double ms = 0;
  std::map<uint32_t, uint64_t> callers;
  std::map<int64_t, uint64_t> args;  // Sleep / wait arguments
};

std::mutex g_mutex;
std::array<Stats, kCount> g_stats;
std::chrono::steady_clock::time_point g_window_start = std::chrono::steady_clock::now();

char buf_main[128];

void Flush(std::chrono::steady_clock::time_point now) {
  const double window = std::chrono::duration<double, std::milli>(now - g_window_start).count();
  std::string line = "kc probe " + std::to_string(int(window)) + " ms:";
  for (int i = 0; i < kCount; ++i) {
    Stats& s = g_stats[i];
    if (!s.calls) continue;
    char buf[96];
    std::snprintf(buf, sizeof(buf), " | %s %llu calls %.1f ms", kNames[i], (unsigned long long)s.calls, s.ms);
    line += buf;
    std::vector<std::pair<uint64_t, uint32_t>> top;
    for (auto& [lr, n] : s.callers) top.push_back({n, lr});
    std::sort(top.rbegin(), top.rend());
    for (size_t k = 0; k < top.size() && k < 4; ++k) {
      std::snprintf(buf, sizeof(buf), " %08X x%llu", top[k].second, (unsigned long long)top[k].first);
      line += buf;
    }
    if (!s.args.empty()) {
      line += " args";
      size_t k = 0;
      for (auto& [a, n] : s.args) {
        if (k++ == 5) break;
        std::snprintf(buf, sizeof(buf), " %lld:%llu", (long long)a, (unsigned long long)n);
        line += buf;
      }
    }
    s = Stats();
  }
  if (const uint32_t main = g_main.load(std::memory_order_relaxed); main && g_base) {
    uint8_t* base = g_base;
    auto f = [main, base](uint32_t off) {
      const uint32_t v = REX_LOAD_U32(main + off);
      float x;
      std::memcpy(&x, &v, 4);
      return x;
    };
    std::snprintf(buf_main, sizeof(buf_main), " | main factor %.3f dt %.5f ratio %.3f frameRate %.1f", f(0x150F0),
                  f(0x150F4), f(0x150F8), f(0x15104));
    line += buf_main;
  }
  REXLOG_INFO("{}", line);
  g_window_start = now;
}

struct Scope {
  Probe probe;
  uint32_t lr;
  int64_t arg;
  bool on;
  std::chrono::steady_clock::time_point start;
  Scope(Probe p, uint32_t caller, int64_t a, bool with_arg)
      : probe(p), lr(caller), arg(with_arg ? a : INT64_MIN), on(REXCVAR_GET(kc_probe_frame)) {
    if (on) start = std::chrono::steady_clock::now();
  }
  ~Scope() {
    if (!on) return;
    const auto now = std::chrono::steady_clock::now();
    std::lock_guard lock(g_mutex);
    Stats& s = g_stats[probe];
    ++s.calls;
    s.ms += std::chrono::duration<double, std::milli>(now - start).count();
    ++s.callers[lr];
    if (arg != INT64_MIN) ++s.args[arg];
    if (now - g_window_start > std::chrono::seconds(2)) Flush(now);
  }
};

}  // namespace

REX_HOOK_RAW(sub_82694658) {
  Scope scope(kSleep, ctx.lr, int32_t(ctx.r3.u32), true);
  __imp__sub_82694658(ctx, base);
}

REX_HOOK_RAW(sub_826946E8) {
  Scope scope(kWait, ctx.lr, int32_t(ctx.r4.u32), true);
  __imp__sub_826946E8(ctx, base);
}

REX_HOOK_RAW(sub_82490440) {
  Scope scope(kGpuWait, ctx.lr, 0, false);
  __imp__sub_82490440(ctx, base);
}

REX_HOOK_RAW(sub_82691F70) {
  Scope scope(kClock, ctx.lr, 0, false);
  __imp__sub_82691F70(ctx, base);
}

REX_HOOK_RAW(sub_824853C0) {
  Scope scope(kPresent, ctx.lr, 0, false);
  __imp__sub_824853C0(ctx, base);
}

REX_HOOK_RAW(sub_829ECDF0) {
  if (REXCVAR_GET(kc_probe_frame)) {
    g_base = base;
    g_main.store(ctx.r3.u32, std::memory_order_relaxed);
  }
  Scope scope(kUpdate, ctx.lr, 0, false);
  __imp__sub_829ECDF0(ctx, base);
}

REX_HOOK_RAW(sub_8226D448) {
  Scope scope(kFixedDt, ctx.lr, 0, false);
  __imp__sub_8226D448(ctx, base);
}

REX_HOOK_RAW(sub_8231CDF8) {
  Scope scope(kMeasuredDt, ctx.lr, 0, false);
  __imp__sub_8231CDF8(ctx, base);
}
