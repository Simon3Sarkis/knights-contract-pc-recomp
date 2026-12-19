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
#include <thread>
#include <vector>

#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#include <dbghelp.h>
#include <timeapi.h>

#include <rex/cvar.h>
#include <rex/hook.h>
#include <rex/logging.h>

#include "kc_stage.h"

#include "generated/default/knightscontract_init.h"

REXCVAR_DEFINE_BOOL(kc_probe_stacks, false, "Knights Contract",
                    "Testing: with kc_probe_frame, the CPU sampler walks the game thread's stack (every 5 ms) and "
                    "logs who it is in: leaf, kernel export, first guest functions (\"kc probe stacks\")");
REXCVAR_DEFINE_BOOL(kc_probe_frame, false, "Knights Contract",
                    "Debug: log every 2 s the calls of the game's waits and clocks (Sleep, waits, "
                    "performance counter, present), the time spent in them and their callers");

namespace {

enum Probe { kSleep, kWait, kGpuWait, kClock, kPresent, kUpdate, kFixedDt, kMeasuredDt, kSwapWait, kFenceWait, kKick, kVblank, kTask, kCount };
const char* kNames[kCount] = {"Sleep", "WaitForSingleObjectEx", "gpu wait", "QPC",        "present",
                              "frame update", "fixed dt", "measured dt", "swap wait", "fence wait", "kick", "vblank", "task"};
// The game's main thread: the one that measures the frame's delta time (sub_8231CDF8). Its waits are also
// counted on their own ("MAIN"), so its CPU time per frame = the window minus its waits.
std::atomic<std::thread::id> g_main_thread{};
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
std::array<Stats, kCount> g_main_stats;
std::chrono::steady_clock::time_point g_window_start = std::chrono::steady_clock::now();

char buf_main[128];

void Flush(std::chrono::steady_clock::time_point now) {
  const double window = std::chrono::duration<double, std::milli>(now - g_window_start).count();
  std::string line = "kc probe " + std::to_string(int(window)) + " ms:";
  for (int j = 0; j < 2 * kCount; ++j) {
    const int i = j % kCount;
    if (j == kCount) line += " || MAIN";
    Stats& s = j < kCount ? g_stats[i] : g_main_stats[i];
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
    if (std::this_thread::get_id() == g_main_thread.load(std::memory_order_relaxed)) {
      Stats& m = g_main_stats[probe];
      ++m.calls;
      m.ms += std::chrono::duration<double, std::milli>(now - start).count();
      ++m.callers[lr];
      if (arg != INT64_MIN) ++m.args[arg];
    }
    if (now - g_window_start > std::chrono::seconds(2)) Flush(now);
  }
};

}  // namespace

// The engine's two idle worker loops (sub_829EC770 and sub_829F6C00; their Sleep returns to 0x829EC7D0 and
// 0x829F6C8C) sleep half a frame time (16 ms at the game's 30) whenever their queue is empty, so work handed to
// them waits up to that long; above 30 FPS the game thread waits on them ~16 ms twice a frame (NOTES 35).
// kc_worker_idle_sleep_ms caps that sleep (-1 = the game's).
REXCVAR_DEFINE_INT32(kc_worker_idle_sleep_ms, -1, "Knights Contract",
                     "Testing (60 FPS study): the engine's idle worker loops sleep at most this many ms when their "
                     "queue is empty (-1 = the game's half frame time, 16 ms)")
    .range(-1, 100)
    .lifecycle(rex::cvar::Lifecycle::kHotReload);

REX_HOOK_RAW(sub_82694658) {
  if (const int32_t cap = REXCVAR_GET(kc_worker_idle_sleep_ms);
      cap >= 0 && (ctx.lr == 0x829EC7D0 || ctx.lr == 0x829F6C8C) && int32_t(ctx.r3.u32) > cap) {
    ctx.r3.u32 = uint32_t(cap);
  }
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

// CPU sampler: every ~1 ms the game thread is paused for a moment and its host instruction pointer kept;
// every 2 s the samples are named by function (the build's symbols: guest functions are sub_XXXXXXXX), so the
// log says where the game thread's CPU time goes ("kc probe cpu").
namespace {
std::atomic<bool> g_sampler_started{false};
std::map<std::vector<DWORD64>, uint64_t> g_stacks;  // sampler thread only
void SamplerThread(DWORD tid) {
  HANDLE thread = OpenThread(THREAD_SUSPEND_RESUME | THREAD_GET_CONTEXT | THREAD_QUERY_INFORMATION, FALSE, tid);
  if (!thread) return;
  HANDLE process = GetCurrentProcess();
  SymSetOptions(SYMOPT_UNDNAME | SYMOPT_DEFERRED_LOADS);
  SymInitialize(process, nullptr, TRUE);
  std::map<DWORD64, uint64_t> hist;
  uint64_t total = 0;
  auto start = std::chrono::steady_clock::now();
  timeBeginPeriod(1);
  while (REXCVAR_GET(kc_probe_frame)) {
    const bool stacks = REXCVAR_GET(kc_probe_stacks);
    if (SuspendThread(thread) != DWORD(-1)) {
      CONTEXT c{};
      c.ContextFlags = stacks ? CONTEXT_FULL : CONTEXT_CONTROL;
      if (GetThreadContext(thread, &c)) {
        ++hist[c.Rip];
        ++total;
        if (stacks) {
          STACKFRAME64 f{};
          f.AddrPC.Offset = c.Rip; f.AddrPC.Mode = AddrModeFlat;
          f.AddrFrame.Offset = c.Rbp; f.AddrFrame.Mode = AddrModeFlat;
          f.AddrStack.Offset = c.Rsp; f.AddrStack.Mode = AddrModeFlat;
          std::vector<DWORD64> pcs;
          for (int k = 0; k < 40 && StackWalk64(IMAGE_FILE_MACHINE_AMD64, process, thread, &f, &c, nullptr,
                                                 SymFunctionTableAccess64, SymGetModuleBase64, nullptr);
               ++k) {
            if (!f.AddrPC.Offset) break;
            pcs.push_back(f.AddrPC.Offset);
          }
          ++g_stacks[pcs];
        }
      }
      ResumeThread(thread);
    }
    Sleep(stacks ? 5 : 1);
    const auto now = std::chrono::steady_clock::now();
    if (now - start < std::chrono::seconds(2)) continue;
    std::map<std::string, uint64_t> by_name;
    alignas(SYMBOL_INFO) char buf[sizeof(SYMBOL_INFO) + 256];
    for (auto& [rip, n] : hist) {
      auto* sym = reinterpret_cast<SYMBOL_INFO*>(buf);
      sym->SizeOfStruct = sizeof(SYMBOL_INFO);
      sym->MaxNameLen = 255;
      DWORD64 disp = 0;
      by_name[SymFromAddr(process, rip, &disp, sym) ? std::string(sym->Name) : "?"] += n;
    }
    std::vector<std::pair<uint64_t, std::string>> top;
    for (auto& [name, n] : by_name) top.push_back({n, name});
    std::sort(top.rbegin(), top.rend());
    std::string line = "kc probe cpu " + std::to_string(total) + " samples:";
    for (size_t k = 0; k < top.size() && k < 16; ++k) {
      char b[160];
      std::snprintf(b, sizeof(b), " | %s %.1f%%", top[k].second.c_str(), 100.0 * top[k].first / std::max<uint64_t>(total, 1));
      line += b;
    }
    REXLOG_INFO("{}", line);
    if (!g_stacks.empty()) {
      // Key: leaf | the first kernel / runtime frame (rex::) | the first three guest functions.
      std::map<std::string, uint64_t> by_stack;
      uint64_t stack_total = 0;
      for (auto& [pcs, n] : g_stacks) {
        std::string leaf, rex_frame, guest;
        int guests = 0;
        for (DWORD64 pc : pcs) {
          auto* sym = reinterpret_cast<SYMBOL_INFO*>(buf);
          sym->SizeOfStruct = sizeof(SYMBOL_INFO);
          sym->MaxNameLen = 255;
          DWORD64 disp = 0;
          const std::string name = SymFromAddr(process, pc, &disp, sym) ? std::string(sym->Name) : "?";
          if (leaf.empty()) leaf = name;
          if (name.rfind("__imp__sub_", 0) == 0 || name.rfind("sub_", 0) == 0) {
            guest += (guests ? " < " : "") + name.substr(name.find("sub_"));
            if (++guests == 3) break;
          } else if (rex_frame.empty() && guests == 0 && name.rfind("rex::", 0) == 0) {
            rex_frame = name;
          }
        }
        by_stack[leaf + " | " + rex_frame + " | " + guest] += n;
        stack_total += n;
      }
      std::vector<std::pair<uint64_t, std::string>> st;
      for (auto& [k, n] : by_stack) st.push_back({n, k});
      std::sort(st.rbegin(), st.rend());
      std::string sl = "kc probe stacks " + std::to_string(stack_total) + ":";
      for (size_t k = 0; k < st.size() && k < 14; ++k) {
        char b[400];
        std::snprintf(b, sizeof(b), " || %.1f%% %s", 100.0 * st[k].first / std::max<uint64_t>(stack_total, 1),
                      st[k].second.c_str());
        sl += b;
      }
      REXLOG_INFO("{}", sl);
      g_stacks.clear();
    }
    hist.clear();
    total = 0;
    start = now;
  }
  timeEndPeriod(1);
  CloseHandle(thread);
}
}  // namespace

REX_HOOK_RAW(sub_8231CDF8) {
  if (REXCVAR_GET(kc_probe_frame)) {
    if (!g_sampler_started.exchange(true)) {
      std::thread(SamplerThread, GetCurrentThreadId()).detach();
    }
    g_main_thread.store(std::this_thread::get_id(), std::memory_order_relaxed);
    g_base = base;
    g_main.store(ctx.r3.u32, std::memory_order_relaxed);
  }
  kc::StageTick(base);
  Scope scope(kMeasuredDt, ctx.lr, 0, false);
  __imp__sub_8231CDF8(ctx, base);
}

// The wait for the previous frame's swap (asks the graphics library, sub_82484F60, with Sleep(1) between).
REX_HOOK_RAW(sub_82257DE0) {
  Scope scope(kSwapWait, ctx.lr, 0, false);
  __imp__sub_82257DE0(ctx, base);
}

// The graphics library's wait for a GPU fence (r4 = the fence; spins with sub_82474638 until the GPU's
// fence at *(device + 10896) passes it). Argument: how many fences behind the newest one (device + 10908).
REX_HOOK_RAW(sub_8247F968) {
  const int64_t behind = REXCVAR_GET(kc_probe_frame)
                             ? int64_t(int32_t(REX_LOAD_U32(ctx.r3.u32 + 10908) - ctx.r4.u32))
                             : 0;
  Scope scope(kFenceWait, ctx.lr, behind, true);
  __imp__sub_8247F968(ctx, base);
}

// The graphics library's kick (new commands to the GPU).
REX_HOOK_RAW(sub_82480AB8) {
  Scope scope(kKick, ctx.lr, 0, false);
  __imp__sub_82480AB8(ctx, base);
}

// The vblank interrupt handler: count +1 at device + 16760; releases queued swaps whose target vblank
// (entries at device + 16788 + 8 i, target at + 4) has come. Argument: queued swaps (16920 - 16916).
REX_HOOK_RAW(sub_82484BE8) {
  const int64_t queued = REXCVAR_GET(kc_probe_frame)
                             ? int64_t(REX_LOAD_U32(ctx.r3.u32 + 16920) - REX_LOAD_U32(ctx.r3.u32 + 16916))
                             : 0;
  Scope scope(kVblank, ctx.lr, queued, true);
  __imp__sub_82484BE8(ctx, base);
}

// One task of the engine's task threads (sub_829EA958 waits on its event, runs this, signals done; the game
// thread waits for each done event at 0x82A13ECC). Its time against the game thread's waits says whether
// the waits are work or hand-off latency.
REX_HOOK_RAW(sub_829EA190) {
  Scope scope(kTask, ctx.lr, 0, false);
  __imp__sub_829EA190(ctx, base);
}

// The engine's parallel-for (sub_829EA458: r3 = the pool, r4 = mode, r5 = 0 for "on this thread only"). With
// more than one pool thread it wakes each worker (event at worker + 92), takes a share itself (sub_829EA190
// pulls items off a shared counter), then waits on each worker's done event (0x82A13ECC). In play that is
// ~35 calls a frame, ~3 waits each, ~0.1-0.17 ms per wait: hand-off latency, while the items themselves take
// ~14 us each (NOTES 35). kc_jobs_inline takes the game's own one-thread path (as with a one-thread pool or
// r5 = 0), so the game thread runs the items itself and nothing is handed over.
REXCVAR_DEFINE_BOOL(kc_jobs_inline, false, "Knights Contract",
                    "Testing (60 FPS study): the engine's parallel-for runs its items on the calling thread (its "
                    "own one-thread path) instead of waking the worker threads and waiting for them")
    .lifecycle(rex::cvar::Lifecycle::kHotReload);

REX_HOOK_RAW(sub_829EA458) {
  if (REXCVAR_GET(kc_jobs_inline)) ctx.r5.u32 = 0;
  __imp__sub_829EA458(ctx, base);
}

// Queue a swap (sub_82484D08, r3 = flags: bits 8-11 the presentation interval in vblanks, low byte a "late"
// threshold in percent). The swap is released at the vblank last-swap + interval (the vblank handler
// sub_82484BE8), so interval 2 is the console's 30 FPS on a 60 Hz screen. kc_present_interval replaces the
// interval (-1 = the game's).
REXCVAR_DEFINE_INT32(kc_present_interval, -1, "Knights Contract",
                     "Testing (60 FPS study): swaps wait this many vblanks after the last one (-1 = the game's, 2 "
                     "in play: 30 FPS at 60 Hz)")
    .range(-1, 4)
    .lifecycle(rex::cvar::Lifecycle::kHotReload);

REX_HOOK_RAW(sub_82484D08) {
  static std::atomic<uint32_t> last_logged{0xFFFFFFFFu};
  if (REXCVAR_GET(kc_probe_frame) && last_logged.exchange(ctx.r3.u32) != ctx.r3.u32) {
    REXLOG_INFO("kc probe swap flags {:08X} (interval {}) from {:08X}", ctx.r3.u32, (ctx.r3.u32 >> 8) & 0xF,
                uint32_t(ctx.lr));
  }
  if (const int32_t interval = REXCVAR_GET(kc_present_interval); interval >= 0) {
    ctx.r3.u32 = (ctx.r3.u32 & ~0xF00u) | (uint32_t(interval) << 8);
  }
  __imp__sub_82484D08(ctx, base);
}
