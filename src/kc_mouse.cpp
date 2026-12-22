// Knights Contract PC port: the mouse and Esc in the game's own menus (Stage B, owner's round 3).
//
// Keyboard and mouse play comes from the SDK's keyboard / mouse pad (mnk_mode, keys in the config): in
// play the mouse turns the camera (captured, no cursor), LMB / RMB are the weak / strong attacks and Esc
// opens the pause menu. In the game's menus those would be wrong, so while a menu is open:
// - the cursor is free and shown (the SDK's mouse look is off);
// - pointing at a row highlights it and LMB picks the row under the pointer (kc_menu_rows.cpp; on the few
//   screens it doesn't know, LMB is A); RMB goes back (B), Esc goes back or closes (B and BACK), the wheel moves up / down
//   (the D-pad);
// - LMB / RMB / Esc don't also give their play buttons (X / Y / BACK);
// - the cursor is the game-style one (knights_contract_cursor.h, the SDK's menu_cursor), and a key press
//   hides it until the mouse is used again (a pad hides it too, in the SDK);
// - the X key gives X (PC SETTINGS: Apply; the play bind of X is LMB / J).
// "A menu is open" = in the last 200 ms the game's menu code asked its UI input object for a button
// (sub_821B2BB8 pressed / sub_821B2C28 repeat: the options screens, the pause menu; 30 calls a second
// there, none in play, run paths1) or the title screen updated (sub_8218B2E0: its rows move inside its
// movie, so it makes none of those calls). Hooks in kc_menu.cpp. The presses go into
// the pad state the game reads (its XInputGetState wrapper, sub_827D4188), so every menu sees them as
// its own buttons. Switch: kc_menu_mouse (off = the SDK's keys and mouse only).

#include "kc_mouse.h"

#include <atomic>
#include <chrono>
#include <cstdint>
#include <cstdlib>
#include <deque>
#include <mutex>
#include <string>

#include <rex/cvar.h>
#include <rex/hook.h>
#include <rex/input/mnk/mnk_input_driver.h>
#include <rex/logging.h>
#include <rex/ui/ui_event.h>
#include <rex/ui/virtual_key.h>
#include <rex/ui/window.h>
#include <rex/ui/window_listener.h>

#include "generated/default/knightscontract_init.h"
#include "kc_menu_rows.h"
#include "kc_pause.h"
#include "kc_prompts.h"
#include "knights_contract_cursor.h"

REXCVAR_DEFINE_BOOL(kc_menu_mouse, true, "Knights Contract",
                    "Keyboard / mouse play: in the game's menus the cursor is shown, LMB confirms, RMB and "
                    "Esc go back, the wheel moves up / down (off = the keys and mouse of mnk_mode only)");
REXCVAR_DEFINE_BOOL(kc_log_menu_input, false, "Knights Contract/Debug",
                    "Log menu / play changes and the presses the mouse and Esc give in menus");
REXCVAR_DEFINE_STRING(kc_test_mouse, "", "Knights Contract/Debug",
                      "Test runs (input script `set kc_test_mouse lmb`): acts as if lmb / rmb / esc / key_x / "
                      "wheel_up / wheel_down happened in the window, then clears itself; `move,X,Y` / "
                      "`click,X,Y` in the menus' 1280 x 720 coordinates");
REXCVAR_DECLARE(bool, mnk_mode);

namespace kc {
namespace {

constexpr uint16_t kDpadUp = 0x0001, kDpadDown = 0x0002, kBack = 0x0020, kStart = 0x0010;
constexpr uint16_t kA = 0x1000, kB = 0x2000, kX = 0x4000, kY = 0x8000;
// A press lasts this long (two frames at 30 FPS and a little), and the same button rests as long
// before its next press, so the game sees each one.
constexpr int64_t kPressMs = 80;

int64_t NowMs() {
  return std::chrono::duration_cast<std::chrono::milliseconds>(
             std::chrono::steady_clock::now().time_since_epoch())
      .count();
}

std::atomic<int64_t> g_menu_poll_ms{-1000000};
// Keyboard / mouse activity, so a pad state change that comes from them (the SDK's keyboard pad) isn't
// taken for a real pad: the last key / mouse event, and how many keys are held.
std::atomic<int64_t> g_kbm_ms{-1000000};
std::atomic<int> g_keys_held{0};
bool g_key_down[256];

void NoteKbm(bool device_switch) {
  g_kbm_ms.store(NowMs(), std::memory_order_relaxed);
  if (device_switch) NoteInputDevice(true);
}

struct Input {
  std::mutex mutex;
  bool lmb = false, rmb = false, esc = false;  // held now
  std::deque<uint16_t> queue;                   // presses still to give
  uint16_t current = 0;                         // the press being given
  int64_t current_until = 0, rest_until = 0;
  bool menu = false;
  uint32_t packet_bump = 0;
} g_in;

// The window whose cursor the listener shows and hides (UI thread only).
rex::ui::Window* g_window = nullptr;
bool g_key_hid_cursor = false;
PictureRect g_picture;

// Window pixels to the menus' 1280 x 720 stage: the picture's full height, 16:9 in its middle (kc_wide.cpp).
bool MenuPoint(const rex::ui::MouseEvent& e, float& x, float& y) {
  float px = 0, py = 0, pw = 0, ph = 0;
  if (!g_picture || !g_picture(px, py, pw, ph) || ph <= 0) return false;
  const float scale = 720.0f / ph;
  x = 640.0f + (float(e.x()) - (px + pw / 2)) * scale;
  y = (float(e.y()) - py) * scale;
  return true;
}

void HideCursorForKeys() {
  using Visibility = rex::ui::Window::CursorVisibility;
  // (kc_test_mouse calls the listener from the game's thread: not the window's business.)
  if (!g_window || !g_window->app_context().IsInUIThread() || g_key_hid_cursor || !REXCVAR_GET(kc_menu_mouse) ||
      !REXCVAR_GET(mnk_mode) || !MenuInputRecent() || rex::input::mnk::IsMouseCaptured() || g_window->GetCursorVisibility() == Visibility::kHidden) {
    return;
  }
  g_key_hid_cursor = true;
  g_window->SetCursorVisibility(Visibility::kHidden);
}
void ShowCursorForMouse() {
  // In play the mouse is captured: the cursor comes back with the next menu's first move.
  if (!g_window || !g_window->app_context().IsInUIThread() || !g_key_hid_cursor ||
      rex::input::mnk::IsMouseCaptured()) {
    return;
  }
  g_key_hid_cursor = false;
  g_window->SetCursorVisibility(rex::ui::Window::CursorVisibility::kVisible);
}

class Listener : public rex::ui::WindowInputListener {
 public:
  void OnMouseDown(rex::ui::MouseEvent& e) override {
    NoteKbm(true);
    ShowCursorForMouse();
    std::lock_guard lock(g_in.mutex);
    if (e.button() == rex::ui::MouseEvent::Button::kLeft) {
      g_in.lmb = true;
      if (!g_in.menu) return;
      if (!MenuRowsUp()) {
        g_in.queue.push_back(kA);
      } else if (float x = 0, y = 0; MenuPoint(e, x, y)) {
        NoteMenuClick(x, y);
      }
    } else if (e.button() == rex::ui::MouseEvent::Button::kRight) {
      g_in.rmb = true;
      if (g_in.menu) g_in.queue.push_back(MenuBackIsStart() ? kStart : kB);
    }
  }
  void OnMouseMove(rex::ui::MouseEvent& e) override {
    NoteKbm(false);
    ShowCursorForMouse();
    // In play the mouse is captured: its moves turn the camera.
    if (float x = 0, y = 0; !rex::input::mnk::IsMouseCaptured() && MenuPoint(e, x, y)) NotePointer(x, y);
  }
  void OnMouseUp(rex::ui::MouseEvent& e) override {
    NoteKbm(false);
    std::lock_guard lock(g_in.mutex);
    if (e.button() == rex::ui::MouseEvent::Button::kLeft) g_in.lmb = false;
    if (e.button() == rex::ui::MouseEvent::Button::kRight) g_in.rmb = false;
  }
  void OnMouseWheel(rex::ui::MouseEvent& e) override {
    NoteKbm(true);
    ShowCursorForMouse();
    std::lock_guard lock(g_in.mutex);
    if (!g_in.menu || e.scroll_y() == 0) return;
    g_in.queue.push_back(e.scroll_y() > 0 ? kDpadUp : kDpadDown);
  }
  void OnKeyDown(rex::ui::KeyEvent& e) override {
    NoteKbm(true);
    HideCursorForKeys();
    const auto vk = static_cast<uint16_t>(e.virtual_key());
    const bool repeat = vk < 256 && g_key_down[vk];
    if (vk < 256 && !g_key_down[vk]) {
      g_key_down[vk] = true;
      g_keys_held.fetch_add(1, std::memory_order_relaxed);
    }
    if (e.virtual_key() == rex::ui::VirtualKey::kX) {
      std::lock_guard lock(g_in.mutex);
      if (!repeat && g_in.menu) g_in.queue.push_back(kX);
      return;
    }
    if (e.virtual_key() != rex::ui::VirtualKey::kEscape) return;
    std::lock_guard lock(g_in.mutex);
    // B and BACK together: some menus go back with B (options), others close with BACK (the pause
    // menu's MAP tab: "Close" is BACK there, pmouse1). Either way Esc leaves, as its prompt says.
    if (!g_in.esc && g_in.menu) g_in.queue.push_back(MenuBackIsStart() ? kStart : uint16_t(kB | kBack));
    g_in.esc = true;
  }
  void OnKeyUp(rex::ui::KeyEvent& e) override {
    NoteKbm(false);
    const auto vk = static_cast<uint16_t>(e.virtual_key());
    if (vk < 256 && g_key_down[vk]) {
      g_key_down[vk] = false;
      g_keys_held.fetch_sub(1, std::memory_order_relaxed);
    }
    if (e.virtual_key() != rex::ui::VirtualKey::kEscape) return;
    std::lock_guard lock(g_in.mutex);
    g_in.esc = false;
  }
};

Listener g_listener;

// The pad buttons the game was last given (any slot), menu presses included.
std::atomic<uint16_t> g_pad_buttons[4];

// "<verb>X,Y" of kc_test_mouse.
bool TestPoint(const std::string& what, const char* verb, float& x, float& y) {
  if (what.rfind(verb, 0) != 0) return false;
  char* rest = nullptr;
  x = std::strtof(what.c_str() + std::char_traits<char>::length(verb), &rest);
  y = *rest == ',' ? std::strtof(rest + 1, nullptr) : 0.0f;
  return true;
}

// kc_test_mouse: one event, given to the listener as the window would.
void TakeTestEvent() {
  const std::string what = REXCVAR_GET(kc_test_mouse);
  if (what.empty()) return;
  rex::cvar::SetFlagByName("kc_test_mouse", "");
  using B = rex::ui::MouseEvent::Button;
  REXLOG_INFO("kc mouse: test event {}", what);
  if (what == "lmb" || what == "rmb") {
    rex::ui::MouseEvent e(nullptr, what == "lmb" ? B::kLeft : B::kRight, 0, 0);
    g_listener.OnMouseDown(e);
    g_listener.OnMouseUp(e);
  } else if (what == "wheel_up" || what == "wheel_down") {
    rex::ui::MouseEvent e(nullptr, B::kNone, 0, 0, 0,
                          what == "wheel_up" ? int32_t(rex::ui::MouseEvent::kScrollPerDetent)
                                             : -int32_t(rex::ui::MouseEvent::kScrollPerDetent));
    g_listener.OnMouseWheel(e);
  } else if (what == "esc" || what == "key_x") {
    rex::ui::KeyEvent e(nullptr, what == "esc" ? rex::ui::VirtualKey::kEscape : rex::ui::VirtualKey::kX, 1,
                        false, false, false, false, false);
    g_listener.OnKeyDown(e);
    g_listener.OnKeyUp(e);
  } else if (float x = 0, y = 0; TestPoint(what, "move,", x, y)) {
    NoteKbm(true);
    NotePointer(x, y);
  } else if (TestPoint(what, "click,", x, y)) {
    NoteKbm(true);
    NotePointer(x, y);
    if (MenuRowsUp()) {
      NoteMenuClick(x, y);
    } else {
      std::lock_guard lock(g_in.mutex);
      if (g_in.menu) g_in.queue.push_back(kA);
    }
  }
}

}  // namespace

void NoteMenuInputPoll() { g_menu_poll_ms.store(NowMs(), std::memory_order_relaxed); }

bool MenuInputRecent() { return NowMs() - g_menu_poll_ms.load(std::memory_order_relaxed) < 300; }

uint16_t PadButtons() {
  return uint16_t(g_pad_buttons[0].load(std::memory_order_relaxed) | g_pad_buttons[1].load(std::memory_order_relaxed) |
                  g_pad_buttons[2].load(std::memory_order_relaxed) | g_pad_buttons[3].load(std::memory_order_relaxed));
}

void QueueMenuPress(uint16_t buttons) {
  std::lock_guard lock(g_in.mutex);
  if (g_in.menu) g_in.queue.push_back(buttons);
}

void AttachMenuMouse(rex::ui::Window* window, PictureRect picture) {
  if (!window) return;
  g_picture = std::move(picture);
  g_window = window;
  window->SetMenuCursor(MakeMenuCursor());
  window->AddInputListener(&g_listener, 0);
}

}  // namespace kc

namespace kc {
namespace {
// kc_log_menu_input: calls per second of the game's input readers, to tell menus from play.
std::atomic<uint32_t> g_count[4];
std::atomic<int64_t> g_count_since{0};
void CountCall(int which) {
  if (!REXCVAR_GET(kc_log_menu_input)) return;
  g_count[which].fetch_add(1, std::memory_order_relaxed);
  const int64_t now = NowMs();
  int64_t since = g_count_since.load(std::memory_order_relaxed);
  if (now - since >= 1000 && g_count_since.compare_exchange_strong(since, now)) {
    REXLOG_INFO("kc mouse: calls/s pad-8236E198 {} pad-829EF5C8 {} menu-pressed {} menu-repeat {}",
                g_count[0].exchange(0), g_count[1].exchange(0), g_count[2].exchange(0), g_count[3].exchange(0));
  }
}
}  // namespace
void CountMenuCall(bool repeat) { CountCall(repeat ? 3 : 2); }
}  // namespace kc

REX_HOOK_RAW(sub_8236E198) {
  kc::CountCall(0);
  __imp__sub_8236E198(ctx, base);
}

REX_HOOK_RAW(sub_829EF5C8) {
  kc::CountCall(1);
  __imp__sub_829EF5C8(ctx, base);
}

// The game's XInputGetState(user, state): the mouse's and Esc's menu presses go into the pad it reads.
REX_HOOK_RAW(sub_827D4188) {
  const uint32_t user = ctx.r3.u32;
  const uint32_t state = ctx.r4.u32;
  __imp__sub_827D4188(ctx, base);
  if (ctx.r3.u32 == 0) {
    // A pad state change with no key held and no keyboard / mouse event just before: a real pad.
    static uint16_t last_buttons[4];
    static int16_t last_lx[4], last_ly[4];
    const uint32_t slot = user & 3;
    const uint16_t buttons = REX_LOAD_U16(state + 4);
    const int16_t lx = int16_t(REX_LOAD_U16(state + 8)), ly = int16_t(REX_LOAD_U16(state + 10));
    const bool moved = buttons != last_buttons[slot] || std::abs(lx - last_lx[slot]) > 8000 ||
                       std::abs(ly - last_ly[slot]) > 8000;
    last_buttons[slot] = buttons;
    kc::g_pad_buttons[slot].store(buttons, std::memory_order_relaxed);
    if (moved) last_lx[slot] = lx, last_ly[slot] = ly;
    if (moved && (buttons || std::abs(lx) > 8000 || std::abs(ly) > 8000) &&
        kc::g_keys_held.load(std::memory_order_relaxed) == 0 &&
        kc::NowMs() - kc::g_kbm_ms.load(std::memory_order_relaxed) > 300) {
      kc::NoteInputDevice(false);
    }
  }
  (void)user;  // any pad slot: the keyboard / mouse pad may be any user
  if (!REXCVAR_GET(kc_menu_mouse) || !REXCVAR_GET(mnk_mode)) return;
  const int64_t now = kc::NowMs();
  const bool menu = now - kc::g_menu_poll_ms.load(std::memory_order_relaxed) < 200;
  rex::input::mnk::SetMouseLookActive(!menu);
  kc::TakeTestEvent();
  std::lock_guard lock(kc::g_in.mutex);
  if (menu != kc::g_in.menu) {
    kc::g_in.menu = menu;
    kc::g_in.queue.clear();
    if (REXCVAR_GET(kc_log_menu_input)) REXLOG_INFO("kc mouse: {}", menu ? "menu (cursor shown)" : "play");
  }
  // The port's own pause menu takes the mouse and keys itself: nothing may wait for the game's next menu.
  if (kc::PauseMenuUp()) kc::g_in.queue.clear();
  if (!menu || ctx.r3.u32 != 0) return;  // play, or no pad state this call
  if (kc::g_in.current && now >= kc::g_in.current_until) {
    kc::g_in.current = 0;
    kc::g_in.rest_until = now + kc::kPressMs;
  }
  if (!kc::g_in.current && now >= kc::g_in.rest_until && !kc::g_in.queue.empty()) {
    kc::g_in.current = kc::g_in.queue.front();
    kc::g_in.queue.pop_front();
    kc::g_in.current_until = now + kc::kPressMs;
    ++kc::g_in.packet_bump;
    if (REXCVAR_GET(kc_log_menu_input)) REXLOG_INFO("kc mouse: menu press {:04X}", kc::g_in.current);
  }
  uint16_t buttons = REX_LOAD_U16(state + 4);
  const uint16_t before = buttons;
  // The mouse buttons and Esc are menu buttons here, not their play buttons.
  if (kc::g_in.lmb) buttons &= ~kc::kX;
  if (kc::g_in.rmb) buttons &= ~kc::kY;
  if (kc::g_in.esc) buttons &= ~kc::kBack;
  buttons |= kc::g_in.current;
  kc::g_pad_buttons[user & 3].store(buttons, std::memory_order_relaxed);
  if (buttons != before) {
    REX_STORE_U16(state + 4, buttons);
    // A new packet number, as a pad whose state changed.
    REX_STORE_U32(state, REX_LOAD_U32(state) + (kc::g_in.packet_bump << 20));
  }
}
