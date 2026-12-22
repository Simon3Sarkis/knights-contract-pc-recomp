// Knights Contract PC port: real frame rates (30 / 60 / 90 / 120 / the display's / unlocked) and the places
// where the game steps something by a fixed amount per frame (NOTES 53).
//
// The engine measures each frame (sub_8231CDF8: _deltaTime, at most 0.1 s, and _deltaTimeRatio = _deltaTime x
// 30) and nearly everything moves by it, so the game itself can run at any rate. What holds the rate is the
// swap interval (2 vblanks in play); what gets the speed wrong is a short list of fixed steps, handled here:
// each is scaled by the frame's ratio r (1 at 30 FPS, 0.5 at 60, 0.25 at 120), so it moves as far per second
// as on the console. With kc_frame_rate = 30 nothing here changes the game.

#include "kc_frame_rate.h"

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cmath>
#include <cstring>
#include <iterator>
#include <thread>

#include <rex/cvar.h>
#include <rex/hook.h>
#include <rex/logging.h>
#include <rex/ui/flags.h>
#include <rex/ui/window.h>

#include "generated/default/knightscontract_init.h"

REXCVAR_DEFINE_INT32(kc_frame_rate, 60, "Knights Contract",
                     "Frame rate: 30 (the console's), 60, 90, 120 or any rate up to 360, -1 = the display's refresh "
                     "rate, 0 = unlocked (no limit). Every frame is the game's own, none made up")
    .range(-1, 360)
    .lifecycle(rex::cvar::Lifecycle::kHotReload);

// The Frame rate row in PC SETTINGS > Performance (kc_app.h). On since 60 was shown to keep the game's speed
// (NOTES 35: walking, the camera, script timers); 60 is the default (owner, 2026-12-19).
REXCVAR_DEFINE_BOOL(kc_offer_frame_rate, true, "Knights Contract",
                    "PC SETTINGS offers the frame rate (30 / 60 / 90 / 120 / display / unlocked)")
    .lifecycle(rex::cvar::Lifecycle::kRequiresRestart);

REXCVAR_DEFINE_INT32(kc_unlocked_max_fps, 0, "Knights Contract",
                     "With kc_frame_rate 0: at most this many frames a second, for those who want a limit of their "
                     "own (0 = none)")
    .range(0, 1000)
    .lifecycle(rex::cvar::Lifecycle::kHotReload);

REXCVAR_DEFINE_INT32(kc_present_interval, -1, "Knights Contract",
                     "Testing (60 FPS study): swaps wait this many vblanks after the last one (-1 = the game's, 2 "
                     "in play: 30 FPS at 60 Hz)")
    .range(-1, 4)
    .lifecycle(rex::cvar::Lifecycle::kHotReload);

REXCVAR_DEFINE_BOOL(kc_late_swap_now, true, "Knights Contract",
                    "Above 30 FPS a frame that missed its vblank is shown at once. Off: the game's way, it waits for "
                    "the next vblank, so a 9 ms frame takes 16.7 ms at 120")
    .lifecycle(rex::cvar::Lifecycle::kHotReload);

REXCVAR_DEFINE_BOOL(kc_camera_time_fix, true, "Knights Contract",
                    "Above 30 FPS the camera's turn speed rises and falls per second as at 30 (off: per frame, "
                    "twice as fast at 60)")
    .lifecycle(rex::cvar::Lifecycle::kHotReload);

REXCVAR_DEFINE_BOOL(kc_physics_time_fix, true, "Knights Contract",
                    "Physics (ragdolls, debris) advances by the frame's real time. Off: the game's own step, at "
                    "least 1/30 s and at most 1/24 s a frame: twice as fast at 60 FPS, four times at 120, and "
                    "slower below 24")
    .lifecycle(rex::cvar::Lifecycle::kHotReload);

REXCVAR_DEFINE_BOOL(kc_step_time_fix, true, "Knights Contract",
                    "The game's fixed per-frame steps (aiming, dashes, thrown arcs, head turns, blends...) are "
                    "scaled by the frame's time, so they last as long as at 30 FPS")
    .lifecycle(rex::cvar::Lifecycle::kHotReload);

namespace {

constexpr uint32_t kMainPtr = 0x82C324F4u;  // hx::System::Main
constexpr uint32_t kDeltaTime = 0x150F4u;
constexpr uint32_t kDeltaTimeRatio = 0x150F8u;
constexpr uint32_t kFrameRate = 0x15104u;

float LoadF(uint8_t* base, uint32_t addr) {
  const uint32_t v = REX_LOAD_U32(addr);
  float x;
  std::memcpy(&x, &v, 4);
  return x;
}
void StoreF(uint8_t* base, uint32_t addr, float x) {
  uint32_t v;
  std::memcpy(&v, &x, 4);
  REX_STORE_U32(addr, v);
}

// This frame's length against the console's 1/30 s. 1 = leave the game alone: 30 FPS chosen, no clock yet, or
// a value the engine can't have measured (its cap is 0.1 s, ratio 3).
float FrameRatio(uint8_t* base) {
  if (REXCVAR_GET(kc_frame_rate) == 30) return 1.0f;
  const uint32_t main = REX_LOAD_U32(kMainPtr);
  if (!main) return 1.0f;
  const float ratio = LoadF(base, main + kDeltaTimeRatio);
  return ratio > 0.0f && ratio < 4.0f ? ratio : 1.0f;
}
float StepRatio(uint8_t* base) { return REXCVAR_GET(kc_step_time_fix) ? FrameRatio(base) : 1.0f; }

// A field multiplied for one call and put back after it, unless the call gave it a new value.
class Scaled {
 public:
  Scaled(uint8_t* base, uint32_t addr, float factor) : base_(base), addr_(addr) {
    old_ = LoadF(base, addr);
    StoreF(base, addr, old_ * factor);
    now_ = REX_LOAD_U32(addr);
  }
  ~Scaled() {
    uint8_t* base = base_;
    if (REX_LOAD_U32(addr_) == now_) StoreF(base, addr_, old_);
  }
  Scaled(const Scaled&) = delete;
  Scaled& operator=(const Scaled&) = delete;

 private:
  uint8_t* base_;
  uint32_t addr_;
  float old_;
  uint32_t now_;
};

// A field the call adds `step` to once: moved by step x (r - 1) first, so it ends at old + step x r, with the
// game's own limits applied to the right value. Put back if the call never stepped it.
class Stepped {
 public:
  Stepped(uint8_t* base, uint32_t addr, float step, float ratio) : base_(base), addr_(addr) {
    old_ = REX_LOAD_U32(addr);
    StoreF(base, addr, LoadF(base, addr) + step * (ratio - 1.0f));
    now_ = REX_LOAD_U32(addr);
  }
  ~Stepped() {
    uint8_t* base = base_;
    if (REX_LOAD_U32(addr_) == now_) REX_STORE_U32(addr_, old_);
  }
  Stepped(const Stepped&) = delete;
  Stepped& operator=(const Stepped&) = delete;

 private:
  uint8_t* base_;
  uint32_t addr_;
  uint32_t old_;
  uint32_t now_;
};

// The rate in force: 0 = unlocked, else the vblank rate in Hz (30 = the console's way, on a 60 Hz vblank).
std::atomic<double> g_rate{60.0};

// The display's refresh rate, or for very fast displays its highest whole fraction up to 360 Hz; 0 = unknown.
double DisplayRate() {
  const double hz = rex::ui::Window::CachedDisplayRefreshHz();
  if (hz < 31.0) return 0.0;
  return hz / std::ceil(hz / 360.5);
}

}  // namespace

namespace kc {

void FrameRateTick() {
  const int32_t chosen = REXCVAR_GET(kc_frame_rate);
  double rate = chosen;
  double vblank = 0.0;  // the video mode's 60 Hz, as the console
  if (chosen < 0) {
    rate = DisplayRate();
    if (rate <= 0.0) rate = 60.0;
    else vblank = rate;
  } else if (chosen == 0) {
    vblank = DisplayRate();  // swaps don't wait for it; the presenter's pacing reads it
  } else if (chosen < 30) {
    rate = 30.0;
  } else if (chosen != 30 && chosen != 60) {
    vblank = rate;
  }
  if (std::abs(REXCVAR_GET(guest_vblank_rate_hz) - vblank) > 0.01) REXCVAR_SET(guest_vblank_rate_hz, vblank);
  if (g_rate.exchange(rate, std::memory_order_relaxed) != rate) {
    REXLOG_INFO("Frame rate: {} (guest vblank {:.2f} Hz)", chosen == 0 ? std::string("unlocked") : fmt::format("{:.2f}", rate),
                vblank > 0.0 ? vblank : 60.0);
  }
  if (chosen == 0) {
    if (const int32_t max = REXCVAR_GET(kc_unlocked_max_fps); max > 0) {
      using Clock = std::chrono::steady_clock;
      static Clock::time_point next{};
      const auto period = std::chrono::nanoseconds(1000000000ll / max);
      auto now = Clock::now();
      if (next > now + period) next = now + period;
      while (now < next) {
        if (next - now > std::chrono::microseconds(1500)) std::this_thread::sleep_for(std::chrono::milliseconds(1));
        else std::this_thread::yield();
        now = Clock::now();
      }
      next = std::max(next + period, now);
    }
  }
}

int32_t IdleWorkerSleepCapMs() {
  const double rate = g_rate.load(std::memory_order_relaxed);
  return rate == 0.0 || rate > 61.0 ? 1 : -1;
}

}  // namespace kc

// Queue a swap (sub_82484D08, r3 = flags: bits 8-11 the presentation interval in vblanks, low byte a "late"
// threshold in percent). The swap is released at the vblank last-swap + interval (the vblank handler
// sub_82484BE8), so interval 2 is the console's 30 FPS on a 60 Hz screen; interval 0 is released at once.
// Above 30 the interval is halved (2 -> 1, 1 stays 1) on a vblank at the chosen rate (guest_vblank_rate_hz; the
// video mode the game reads stays 60 Hz). A swap queued after its vblank goes out at once if no more than the
// threshold of the current vblank has gone by, else at the next one; with kc_late_swap_now it is always at once
// (100 percent), as waiting cost up to a third of the frames at 120 (run play_120 against play_unl).
// In-engine cutscenes stay paced by their ~30 fps video (NOTES 35).
REX_HOOK_RAW(sub_82484D08) {
  static std::atomic<uint32_t> last_logged{0xFFFFFFFFu};
  if (rex::cvar::Query<bool>("kc_probe_frame") && last_logged.exchange(ctx.r3.u32) != ctx.r3.u32) {
    REXLOG_INFO("kc probe swap flags {:08X} (interval {}) from {:08X}", ctx.r3.u32, (ctx.r3.u32 >> 8) & 0xF,
                uint32_t(ctx.lr));
  }
  const double rate = g_rate.load(std::memory_order_relaxed);
  if (const int32_t interval = REXCVAR_GET(kc_present_interval); interval >= 0) {
    ctx.r3.u32 = (ctx.r3.u32 & ~0xF00u) | (uint32_t(interval) << 8);
  } else if (rate == 0.0) {
    ctx.r3.u32 &= ~0xF00u;
  } else if (rate != 30.0) {
    const uint32_t game = (ctx.r3.u32 >> 8) & 0xF;
    ctx.r3.u32 = (ctx.r3.u32 & ~0xF00u) | ((game ? std::max<uint32_t>(1, game / 2) : 0) << 8);
    if (REXCVAR_GET(kc_late_swap_now)) ctx.r3.u32 = (ctx.r3.u32 & ~0xFFu) | 100u;
  }
  __imp__sub_82484D08(ctx, base);
}

// The camera's turn-speed spring (sub_8239AF90: speed += (stick x rate - speed) x k, k = task + 1888 from the
// camera parameters, sub_823934C8) steps a fixed fraction per frame: at 60 FPS the speed rises and dies away
// twice as fast in time, so the camera stops turning sooner after the stick is let go (runs dense30 / dense60,
// NOTES 35). The step becomes k' = 1 - (1 - k)^r, the same fall per second as at 30.
REX_HOOK_RAW(sub_8239AF90) {
  const float r = REXCVAR_GET(kc_camera_time_fix) ? FrameRatio(base) : 1.0f;
  const uint32_t k_addr = ctx.r3.u32 + 1888;
  const float k = LoadF(base, k_addr);
  if (r == 1.0f || !(k > 0.0f && k < 1.0f)) {
    __imp__sub_8239AF90(ctx, base);
    return;
  }
  Scaled spring(base, k_addr, (1.0f - std::pow(1.0f - k, r)) / k);
  __imp__sub_8239AF90(ctx, base);
}

// The camera's own follow while Heinrich walks (NOTES 60; run cam_unl). The camera's task keeps how far its target
// moved this frame (+2240) and turns after it by that much, but only from 3 units a frame: 90 a second at 30 FPS,
// 840 at 280, more than a walk, so the follow stopped there. It gets the way of a 1/30 s frame instead, and
// the turn it answers (in proportion to the way) is taken back to this frame's share.
REX_HOOK_RAW(sub_82398488) {
  const float r = REXCVAR_GET(kc_camera_time_fix) ? FrameRatio(base) : 1.0f;
  if (r == 1.0f) {
    __imp__sub_82398488(ctx, base);
    return;
  }
  Scaled way(base, ctx.r3.u32 + 2240, 1.0f / r);
  __imp__sub_82398488(ctx, base);
  ctx.f1.f64 *= r;
}

// The same camera holds still when its target only fidgets: it keeps the last 32 frames' way and change of direction
// and compares their averages with 0.98, 2 and 10 units a frame. Those 32 frames stay about a second long: the way
// is that of a 1/30 s frame, and an entry stays only once 1/30 s has gone by (until then it is the newest, provisional).
REX_HOOK_RAW(sub_82398640) {
  const uint32_t task = ctx.r4.u32;
  const float r = REXCVAR_GET(kc_camera_time_fix) ? FrameRatio(base) : 1.0f;
  if (r == 1.0f || !REX_LOAD_U32(task + 2160)) {
    __imp__sub_82398640(ctx, base);
    return;
  }
  struct Pending {
    uint32_t task = 0;
    float ratio = 0, way = 0;
  };
  static thread_local Pending pending;
  if (pending.task != task) pending = {.task = task};
  pending.ratio += r;
  pending.way += LoadF(base, task + 2240);
  const bool keep = pending.ratio >= 0.95f;
  const uint32_t at = REX_LOAD_U32(task + 3008) & 31;
  const uint32_t fields[] = {task + 2736, task + 2740, task + 2744,  // the last entry's direction
                             task + 2752 + 4 * at, task + 2880 + 4 * at, task + 3008, task + 3044};
  uint32_t before[std::size(fields)];
  for (size_t i = 0; i < std::size(fields); ++i) before[i] = REX_LOAD_U32(fields[i]);
  const uint32_t held = REX_LOAD_U32(task + 3012), way = REX_LOAD_U32(task + 2240);
  StoreF(base, task + 2240, pending.way / pending.ratio);
  __imp__sub_82398640(ctx, base);
  REX_STORE_U32(task + 2240, way);
  if (keep) {
    pending.ratio = pending.way = 0;
  } else if (REX_LOAD_U32(task + 3012) == held) {  // else it has just begun or ended a hold, and set its list anew
    for (size_t i = 0; i < std::size(fields); ++i) REX_STORE_U32(fields[i], before[i]);
  }
}

// The camera's angles. Its tilt goes back to the default (+2372, from sub_823946A8) by +1676 x 0.06 of the way a
// frame: the same fall per second as at 30.
REX_HOOK_RAW(sub_82395F38) {
  const float r = REXCVAR_GET(kc_camera_time_fix) ? FrameRatio(base) : 1.0f;
  const uint32_t task = ctx.r3.u32;
  const float k = LoadF(base, task + 1676) * 0.06f;
  if (r == 1.0f || !(k > 0.0f && k < 1.0f)) {
    __imp__sub_82395F38(ctx, base);
    return;
  }
  Scaled back(base, task + 2372, (1.0f - std::pow(1.0f - k, r)) / k);
  __imp__sub_82395F38(ctx, base);
}

// The rail camera's value task + 2000 goes to its target + 2004 by x 0.9 or x 1.1 a frame.
REX_HOOK_RAW(sub_8239A3C0) {
  const float r = REXCVAR_GET(kc_camera_time_fix) ? FrameRatio(base) : 1.0f;
  const uint32_t task = ctx.r3.u32;
  const float before = LoadF(base, task + 2000);
  __imp__sub_8239A3C0(ctx, base);
  if (r == 1.0f || !(before > 0.0f)) return;
  const float after = LoadF(base, task + 2000), target = LoadF(base, task + 2004);
  const float step = before > target ? 0.9f : 1.1f;
  const float stock = before > target ? std::max(before * step, target) : std::min(before * step, target);
  if (before == target || std::abs(after - stock) > 1e-4f * before) return;  // set anew by the game
  const float next = before * std::pow(step, r);
  StoreF(base, task + 2000, before > target ? std::max(next, target) : std::min(next, target));
}

// The physics step (r3 = the dynamics object, its Bullet world at + 24). The game calls the world's
// stepSimulation (sub_829919D0) with the frame time held between 1 / _frameRate and 1 / (_frameRate - 6) and no
// substeps, so the world advances 1/30 s in a 1/60 s frame. Here it advances by the frame's real time; a frame
// longer than 1/30 s is split into steps of at most that, each the same call as the game's.
REX_HOOK_RAW(sub_822A5D08) {
  const uint32_t main = REX_LOAD_U32(kMainPtr);
  if (REXCVAR_GET(kc_physics_time_fix) && FrameRatio(base) != 1.0f && main) {
    const uint32_t object = ctx.r3.u32;
    const uint32_t scene = REX_LOAD_U32(object + 192);
    const uint32_t world = REX_LOAD_U32(object + 24);
    const float dt = LoadF(base, main + kDeltaTime), rate = LoadF(base, main + kFrameRate);
    if (scene && REX_LOAD_U32(scene + 16) && world && dt > 0.0f && dt <= 0.11f && rate > 1.0f &&
        REX_LOAD_U32(REX_LOAD_U32(world) + 28) == 0x829919D0u) {
      const int steps = std::max(1, int(std::ceil(dt * rate - 0.05f)));
      for (int i = 0; i < steps; ++i) {
        ctx.r3.u64 = world;
        ctx.r5.u64 = 0;
        ctx.f1.f64 = double(dt / float(steps));
        ctx.f2.f64 = double(1.0f / rate);
        sub_829919D0(ctx, base);
      }
      return;
    }
  }
  __imp__sub_822A5D08(ctx, base);
}

// Walking (sub_823D3940): the ground move is r x (1 - 0.05 r) x speed, 0.95 of the speed at 30 FPS but 0.975 at
// 60. task + 2760 is a one-frame factor on that move (set back to 1 by the call), + 16 the task's ratio, + 8 its
// own time scale. The condition is the function's own test for "on the ground".
REX_HOOK_RAW(sub_823D3940) {
  const uint32_t task = ctx.r3.u32, mover = REX_LOAD_U32(task + 2756);
  const float r = StepRatio(base);
  if (r != 1.0f && mover &&
      (REX_LOAD_U32(mover + 160) || !REX_LOAD_U32(mover + 156) || REX_LOAD_U32(mover + 148) == 1)) {
    const float step = LoadF(base, task + 16);
    if (step > 0.0f && step < 8.0f) {
      const float factor = (1.0f - 0.05f * step / r) / (1.0f - 0.05f * step);
      StoreF(base, task + 2760, LoadF(base, task + 2760) * factor);
    }
  }
  __imp__sub_823D3940(ctx, base);
}

// Aiming (character command slot 140): the aim angles + 1584 / + 1588 turn by stick x speed a frame, and the
// stick's value dies away by a factor a frame. Speed and factor are the aim camera's + 1636 (degrees) and + 1632;
// the camera is the task the function itself looks up (sub_8237F9C0, manager, 10, 1).
REX_HOOK_RAW(sub_823C4910) {
  const float r = StepRatio(base);
  uint32_t camera = 0;
  if (r != 1.0f) {
    const PPCContext saved = ctx;
    ctx.r3.u64 = REX_LOAD_U32(0x82C32498u);
    ctx.r4.u64 = 10;
    ctx.r5.u64 = 1;
    sub_8237F9C0(ctx, base);
    camera = ctx.r3.u32;
    ctx = saved;
  }
  if (!camera) {
    __imp__sub_823C4910(ctx, base);
    return;
  }
  const float inertia = LoadF(base, camera + 1632), speed = LoadF(base, camera + 1636);
  if (!(inertia > 0.0f && inertia < 1.0f && speed > 0.0f && speed < 360.0f)) {
    __imp__sub_823C4910(ctx, base);
    return;
  }
  Scaled turn(base, camera + 1636, r);
  Scaled fall(base, camera + 1632, std::pow(inertia, r) / inertia);
  __imp__sub_823C4910(ctx, base);
}

// A dash that speeds up (command slot 127, state 1 or 2): speed + 1584 += parameter + 176 a frame.
REX_HOOK_RAW(sub_824115A0) {
  const float r = StepRatio(base);
  const uint32_t state = REX_LOAD_U32(ctx.r3.u32 + 1948);
  if (r == 1.0f || (state != 1 && state != 2)) {
    __imp__sub_824115A0(ctx, base);
    return;
  }
  Stepped speed(base, ctx.r3.u32 + 1584, LoadF(base, ctx.r4.u32 + 176), r);
  __imp__sub_824115A0(ctx, base);
}

// A model part growing or shrinking (command slot 125, state 1): scale + 1584 += parameter + 144 a frame.
REX_HOOK_RAW(sub_823E13D0) {
  const float r = StepRatio(base);
  if (r == 1.0f || REX_LOAD_U32(ctx.r3.u32 + 1948) != 1) {
    __imp__sub_823E13D0(ctx, base);
    return;
  }
  Stepped scale(base, ctx.r3.u32 + 1584, LoadF(base, ctx.r4.u32 + 144), r);
  __imp__sub_823E13D0(ctx, base);
}

// Parts changing places on a model (_modChangeParts): + 216 += + 220 a frame, 0 to 2.
REX_HOOK_RAW(sub_82347DB0) {
  const float r = StepRatio(base);
  if (r == 1.0f) {
    __imp__sub_82347DB0(ctx, base);
    return;
  }
  Stepped t(base, ctx.r3.u32 + 216, LoadF(base, ctx.r3.u32 + 220), r);
  __imp__sub_82347DB0(ctx, base);
}

// The circling camera (TaskCameraRotate): angle + 1408 += + 1412 a frame.
REX_HOOK_RAW(sub_823994C0) {
  const float r = REXCVAR_GET(kc_camera_time_fix) ? FrameRatio(base) : 1.0f;
  if (r == 1.0f) {
    __imp__sub_823994C0(ctx, base);
    return;
  }
  Stepped angle(base, ctx.r3.u32 + 1408, LoadF(base, ctx.r3.u32 + 1412), r);
  __imp__sub_823994C0(ctx, base);
}

// A screen filter's scrolling patterns (TfilterProjectionLerp): four offsets, each += speed / size a frame.
REX_HOOK_RAW(sub_82352588) {
  static constexpr uint32_t kOffsets[4] = {368, 372, 432, 436};
  const float r = StepRatio(base);
  const uint32_t filter = ctx.r3.u32;
  float before[4];
  for (int i = 0; i < 4; ++i) before[i] = LoadF(base, filter + kOffsets[i]);
  __imp__sub_82352588(ctx, base);
  if (r == 1.0f) return;
  for (int i = 0; i < 4; ++i) {
    const float after = LoadF(base, filter + kOffsets[i]);
    StoreF(base, filter + kOffsets[i], before[i] + (after - before[i]) * r);
  }
}

// The character update. Its arc module (task + 2672, set up by command slot 175) moves a character along a
// parabola (+ 36 += + 40 a frame) or a sine (+ 32 += + 28 a frame).
REX_HOOK_RAW(sub_823CE830) {
  const float r = StepRatio(base);
  const uint32_t arc = REX_LOAD_U32(ctx.r3.u32 + 2672);
  if (r == 1.0f || !arc || !REX_LOAD_U32(arc + 96) || !REX_LOAD_U32(arc + 44)) {
    __imp__sub_823CE830(ctx, base);
    return;
  }
  Scaled distance(base, arc + 40, r);
  Scaled angle(base, arc + 28, r);
  __imp__sub_823CE830(ctx, base);
}

// A pose blending in over ~1/2 s (state + 16 == 1): each frame the kept pose moves to the target by t = + 64,
// then t += 0.03. The move becomes 1 - (1 - t)^r and t grows by 0.03 r.
REX_HOOK_RAW(sub_824240C8) {
  const float r = StepRatio(base);
  const uint32_t blend = ctx.r3.u32;
  const float t = LoadF(base, blend + 64);
  if (r == 1.0f || REX_LOAD_U32(blend + 16) != 1 || !(t >= 0.0f && t < 1.0f)) {
    __imp__sub_824240C8(ctx, base);
    return;
  }
  const float part = 1.0f - std::pow(1.0f - t, r);
  StoreF(base, blend + 64, part);
  __imp__sub_824240C8(ctx, base);
  const float after = LoadF(base, blend + 64);
  if (after == part) StoreF(base, blend + 64, t);
  else if (std::abs(after - (part + 0.03f)) < 1e-4f) StoreF(base, blend + 64, t + 0.03f * r);
}

// A character's head turn and shiver (task + 2540): the turn + 48.. and + 96 go to their targets by at most a
// fixed angle a frame (parameters + 52, + 56), the direction + 80 turns by at most 2 degrees a frame once + 96 is
// up, and the shiver + 100 falls by + 40 a frame. The pose uses this frame's full step; the kept value the
// scaled one, so the turn takes as long as at 30.
REX_HOOK_RAW(sub_8242E578) {
  const float r = StepRatio(base);
  const uint32_t head = ctx.r3.u32, param = REX_LOAD_U32(head + 32);
  if (r == 1.0f || !param || !REX_LOAD_U32(head + 28) || !REX_LOAD_U32(head + 36)) {
    __imp__sub_8242E578(ctx, base);
    return;
  }
  static constexpr uint32_t kTurns[4] = {48, 52, 56, 96};
  float turn[4], dir[3];
  for (int i = 0; i < 4; ++i) turn[i] = LoadF(base, head + kTurns[i]);
  for (int i = 0; i < 3; ++i) dir[i] = LoadF(base, head + 80 + 4 * i);
  const float step = std::abs(LoadF(base, param + 52)), step96 = std::abs(LoadF(base, param + 56));
  const float shiver = LoadF(base, head + 104);
  {
    Stepped fall(base, head + 100, shiver > 1e-6f ? -LoadF(base, head + 40) : 0.0f, r);
    __imp__sub_8242E578(ctx, base);
  }
  if (r > 1.0f) return;  // a slow frame: the game's own step
  for (int i = 0; i < 4; ++i) {
    const float limit = (i == 3 ? step96 : step) * r;
    const float moved = LoadF(base, head + kTurns[i]) - turn[i];
    StoreF(base, head + kTurns[i], turn[i] + std::clamp(moved, -limit, limit));
  }
  const float length = std::sqrt(dir[0] * dir[0] + dir[1] * dir[1] + dir[2] * dir[2]);
  if (turn[3] == 0.0f || length < 1e-3f) return;  // the game snaps the direction
  float to[3], sum = 0.0f;
  for (int i = 0; i < 3; ++i) {
    to[i] = dir[i] + (LoadF(base, head + 80 + 4 * i) - dir[i]) * r;
    sum += to[i] * to[i];
  }
  if (sum < 1e-6f) return;
  const float keep = length / std::sqrt(sum);
  for (int i = 0; i < 3; ++i) StoreF(base, head + 80 + 4 * i, to[i] * keep);
}

// The mover's + 192..200 is how far the character moved in the last frame. These four take it as a speed:
//   sub_823D3668  a body handed to the physics starts at 15 x it
//   sub_823DF4E8  the next action goes on with it (as a move per 1/30 s)
//   sub_823E4950  an action's "moving faster than" condition
//   sub_823ED988  the mark a moving character leaves (its size)
namespace {
void WithMoveAt30(PPCContext& ctx, uint8_t* base, uint32_t task, void (*fn)(PPCContext&, uint8_t*)) {
  const float r = StepRatio(base);
  const uint32_t mover = task ? REX_LOAD_U32(task + 2756) : 0;
  if (r == 1.0f || !mover) {
    fn(ctx, base);
    return;
  }
  // r is this frame's; the move was the last one's. Bounded, for a frame right after a long one.
  const float up = 1.0f / std::max(r, 0.05f);
  Scaled x(base, mover + 192, up), y(base, mover + 196, up), z(base, mover + 200, up);
  fn(ctx, base);
}
}  // namespace

REX_HOOK_RAW(sub_823D3668) { WithMoveAt30(ctx, base, ctx.r3.u32, __imp__sub_823D3668); }
REX_HOOK_RAW(sub_823DF4E8) { WithMoveAt30(ctx, base, ctx.r3.u32, __imp__sub_823DF4E8); }
REX_HOOK_RAW(sub_823E4950) { WithMoveAt30(ctx, base, ctx.r4.u32, __imp__sub_823E4950); }
REX_HOOK_RAW(sub_823ED988) { WithMoveAt30(ctx, base, REX_LOAD_U32(ctx.r3.u32 + 44), __imp__sub_823ED988); }
