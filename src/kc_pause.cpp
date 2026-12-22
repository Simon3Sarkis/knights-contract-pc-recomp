// Knights Contract PC port: the port's own pause menu in place of the game's (docs/PAUSE_MENU.md).
//
// The game pauses, fades and leaves exactly as it always did: BACK opens UI 1 and mission state 13 stops
// the world. Only what is seen and pressed changes. The two movies of the game's menu are made invisible as
// soon as they are made, its update (sub_821886B0) is held, and the SDK's pause menu is drawn over the
// standing picture. A row then sets what the game's own row sets (task + 104, + 360, tab 7) and the game's
// update closes everything itself, still unseen.
// Map and Record have no other home than the game's menu: their rows show the game's own page, and B or BACK
// there comes back to ours. LB / RB still switch between the two; the SYSTEM tab (the quit rows, now ours)
// can't be reached.
//
// Switch: kc_pause_menu (off = the game's own menu, with kc_menu.cpp's PC SETTINGS page).

#include "kc_pause.h"

#include <atomic>
#include <chrono>
#include <memory>
#include <mutex>
#include <string>
#include <utility>
#include <vector>

#include <rex/cvar.h>
#include <rex/hook.h>
#include <rex/logging.h>

#include "generated/default/knightscontract_init.h"
#include "kc_menu.h"
#include "kc_mouse.h"

#if KC_HAS_PAUSE_MENU
#include <rex/ui/overlay/pause_menu.h>

#include "knights_contract_pause_style.h"
#endif

REXCVAR_DEFINE_BOOL(kc_pause_menu, true, "Knights Contract",
                    "The port's own pause menu (Resume, Map, Record, PC Settings, the quits) in place of the "
                    "game's (off = the game's own, with PC SETTINGS on a second page)")
    .lifecycle(rex::cvar::Lifecycle::kRequiresRestart);

REXCVAR_DEFINE_BOOL(kc_pause_hide_hud, true, "Knights Contract",
                    "The gauges, hints and subtitles aren't drawn while the port's own pause menu is up")
    .lifecycle(rex::cvar::Lifecycle::kHotReload);

#if !KC_HAS_PAUSE_MENU

namespace kc {
void CreatePauseMenu(PauseMenuSetup) {}
void DestroyPauseMenu() {}
bool PauseMenuUp() { return false; }
void PauseTick() {}
bool PauseUpdate(PPCContext&, uint8_t*) { return false; }
uint32_t PauseKeys(uint32_t mask, uint8_t*) { return mask; }
}  // namespace kc

#else

namespace {

// Guest addresses (Knights Contract, Europe, Default.xex 0.0.0.3).
constexpr uint32_t kUiManagerPtr = 0x82C32480;
constexpr uint32_t kFlashManagerPtr = 0x82C4A8B4;
constexpr uint32_t kUiPauseFrame = 1, kUiPausePage = 40;  // UI_SYSTEM_MENU, UI_SYSTEM_MENU_INSIDE
constexpr uint32_t kNoHandle = 0xFFFFFFFF;
// TaskFlashMenuSystem.
constexpr uint32_t kTaskVisible = 88;    // the base update gives it to the task's movie every frame
constexpr uint32_t kTaskChoice = 104;    // 0 close, 1 title screen, 2 episode select
constexpr uint32_t kTaskQuits = 360;     // 1 with both quits
constexpr uint32_t kTaskMovie = 372;     // the movie's handle
constexpr uint32_t kTaskTab = 0x1D4, kTaskPage = 0x1D8, kTaskRow = 0x1E0, kTaskMap = 0x1E8;
constexpr uint32_t kTabMap = 2, kTabRecord = 3, kTabClose = 7;
// The movies' frame labels, as the game's LB / RB play them (sub_821886B0).
constexpr uint32_t kFrameMap = 0x820E2AC0, kPageMap = 0x820E2AB0;        // "sub_map", "subsys_map_Rin"
constexpr uint32_t kFrameRecord = 0x820E2D70, kPageRecord = 0x820E2D7C;  // "sub_record", "subsys_rec_Lin"
// The UI input's buttons (NOTES 24).
constexpr uint32_t kUiBack = 0x1, kUiB = 0x2000, kUiLB = 0x100, kUiRB = 0x200;
constexpr uint32_t kSoundAccept = 1, kSoundBack = 2, kSoundClose = 10;

enum class View {
  kNone,     // no pause menu, or the game's own
  kMenu,     // ours is up, the game's is hidden and stands still
  kPage,     // the game's Map or Record page is shown
  kLeaving,  // the game's menu closes itself, hidden
};
enum class Choice { kNone, kResume, kMap, kRecord, kEpisodeSelect, kTitle };

// Game thread only.
View g_view = View::kNone;
Choice g_choice = Choice::kNone;
uint32_t g_frame_movie = kNoHandle, g_page_movie = kNoHandle;  // the handles sub_821A9D88 gave
uint32_t g_task = 0;  // the pause menu's task, from its first update
int g_unseen = 0;     // game frames since the pause menu's last update
std::chrono::steady_clock::time_point g_seen;  // and when that was
bool g_updated = false;  // it has had one
bool g_waiting = false;  // a row was chosen whose page isn't loaded yet
std::chrono::steady_clock::time_point g_wait_since;
int g_gone = 0;       // updates since our menu closed without a row chosen
std::atomic<bool> g_up{false};
std::atomic<bool> g_no_flash{false};  // the game's Flash isn't drawn: ours is up, or the game's menu is closing

std::mutex g_menu_mutex;  // held while the game's thread is in the menu, so it isn't destroyed under it
std::unique_ptr<rex::ui::PauseMenu> g_menu;

void Call(PPCContext& ctx, uint8_t* base, void (*fn)(PPCContext&, uint8_t*), uint32_t r3, uint32_t r4 = 0,
          uint32_t r5 = 0) {
  PPCContext call = ctx;
  call.r3.u64 = r3;
  call.r4.u64 = r4;
  call.r5.u64 = r5;
  fn(call, base);
}
uint32_t Ask(PPCContext& ctx, uint8_t* base, void (*fn)(PPCContext&, uint8_t*), uint32_t r3, uint32_t r4 = 0) {
  PPCContext call = ctx;
  call.r3.u64 = r3;
  call.r4.u64 = r4;
  fn(call, base);
  return call.r3.u32;
}
void Sound(PPCContext& ctx, uint8_t* base, uint32_t id) { Call(ctx, base, sub_822C4550, id); }

// Shows or hides a movie: now (the game's own switch), and for its task's every update.
void SetVisible(PPCContext& ctx, uint8_t* base, uint32_t handle, bool visible) {
  if (handle == kNoHandle) return;
  if (const uint32_t task = Ask(ctx, base, sub_82363138, handle)) REX_STORE_U32(task + kTaskVisible, visible);
  Call(ctx, base, sub_823630B0, handle, visible);
}
void SetBothVisible(PPCContext& ctx, uint8_t* base, bool visible) {
  SetVisible(ctx, base, g_frame_movie, visible);
  SetVisible(ctx, base, g_page_movie, visible);
}

// The page's movie is loaded (the game waits for the same field before it touches it).
bool PageReady(PPCContext& ctx, uint8_t* base) {
  if (g_page_movie == kNoHandle) return false;
  const uint32_t movie = Ask(ctx, base, sub_82362A50, REX_LOAD_U32(kFlashManagerPtr), g_page_movie);
  return movie && REX_LOAD_U32(movie + 68) != 0;
}

rex::ui::PauseMenuRow Row(const char* id, const char* label, const char* help, rex::ui::PauseMenuRow::Place place,
                          Choice choice) {
  rex::ui::PauseMenuRow row;
  row.id = id;
  row.label = label;
  row.help = help;
  row.place = place;
  // Runs in RunActions, on the game's thread; the pause menu's next update carries it out.
  row.action = [choice] { g_choice = choice; };
  return row;
}

void OpenOurs() {
  using Place = rex::ui::PauseMenuRow::Place;
  std::vector<rex::ui::PauseMenuRow> rows;
  rows.push_back(Row("resume", "Resume", "Back to the fight.", Place::kResume, Choice::kResume));
  rows.push_back(Row("map", "Map", "Where Heinrich, the Witch and the key items are.", Place::kGame, Choice::kMap));
  rows.push_back(Row("record", "Record", "This episode so far.", Place::kGame, Choice::kRecord));
  rows.push_back(Row("settings", "PC Settings", "Display, graphics, performance, audio and controls.",
                     Place::kSettings, Choice::kNone));
  rows.push_back(Row("episodes", "Quit to Episode Select", "Return to the Episode Select screen.", Place::kLeave,
                     Choice::kEpisodeSelect));
  rows.back().confirm = "Return to the Episode Select screen? Progress since your last save will be lost.";
  rows.push_back(Row("title", "Quit to Title Screen", "Return to the Title Screen.", Place::kLeave, Choice::kTitle));
  rows.back().confirm = "Return to the Title Screen? Progress since your last save will be lost.";
  rows.push_back(Row("quit", "Quit to Desktop", "Close Knights Contract.", Place::kQuit, Choice::kNone));
  rows.back().confirm = "Quit Knights Contract? Progress since your last save will be lost.";
  rows.back().stay_open = true;
  rows.back().action = [] { kc::RequestQuit(); };

  g_choice = Choice::kNone;
  g_gone = 0;
  g_up.store(true, std::memory_order_relaxed);
  g_no_flash.store(true, std::memory_order_relaxed);
  std::lock_guard lock(g_menu_mutex);
  if (g_menu) g_menu->Open(std::move(rows));
}

bool OursOpen() {
  std::lock_guard lock(g_menu_mutex);
  return g_menu && g_menu->IsOpen();
}

// The game's Map or Record page, from the start of its own way in.
void ShowPage(PPCContext& ctx, uint8_t* base, uint32_t task, bool map) {
  const uint32_t page = REX_LOAD_U32(task + kTaskPage);
  REX_STORE_U32(task + kTaskTab, map ? kTabMap : kTabRecord);
  REX_STORE_U32(task + kTaskRow, 0);
  Call(ctx, base, __imp__sub_823631B0, REX_LOAD_U32(task + kTaskMovie), map ? kFrameMap : kFrameRecord, 1);
  Call(ctx, base, __imp__sub_823631B0, page, map ? kPageMap : kPageRecord, 1);
  if (!map) Call(ctx, base, sub_82187B58, task);  // fills in the record
  SetBothVisible(ctx, base, true);
}

// Closes the map's picture, as every way off the MAP tab does.
void CloseMapPicture(PPCContext& ctx, uint8_t* base, uint32_t task) {
  const uint32_t picture = REX_LOAD_U32(task + kTaskMap);
  if (picture == kNoHandle) return;
  Call(ctx, base, sub_82362C90, picture);
  REX_STORE_U32(task + kTaskMap, kNoHandle);
}

void Leave(PPCContext& ctx, uint8_t* base, uint32_t task, uint32_t choice) {
  Sound(ctx, base, choice ? kSoundAccept : kSoundClose);
  REX_STORE_U32(task + kTaskChoice, choice);
  if (choice) REX_STORE_U32(task + kTaskQuits, 1);
  REX_STORE_U32(task + kTaskTab, kTabClose);
  g_view = View::kLeaving;
}

}  // namespace

namespace kc {

void CreatePauseMenu(PauseMenuSetup setup) {
  if (!REXCVAR_GET(kc_pause_menu) || !setup.drawer || !setup.window) return;
  rex::ui::PauseMenuExtras extras;
  extras.settings_path = std::move(setup.settings_path);
  extras.defaults_path = std::move(setup.defaults_path);
  extras.rows = {
      {"menu_cursor", "Display", "Game cursor", "The mouse cursor in the game's style. Off: the system's arrow.",
       {"Off", "On"}, {"false", "true"}},
      {"menu_cursor_scale", "Display", "Cursor size", "Size of the game's mouse cursor.",
       {"Small", "Normal", "Large", "Largest"}, {"0.75", "1.0", "1.5", "2.0"}},
  };
  extras.keys = {
      {"Weak attack", "keybind_x"},          {"Strong attack", "keybind_y"},
      {"Evade / action", "keybind_a"},       {"Grab", "keybind_b"},
      {"Lock on", "keybind_left_shoulder"},  {"Call / hold the Witch", "keybind_right_shoulder"},
      {"Special move", "keybind_left_trigger"}, {"Witchcraft", "keybind_right_trigger"},
      {"Forward", "keybind_lstick_up"},      {"Back", "keybind_lstick_down"},
      {"Left", "keybind_lstick_left"},       {"Right", "keybind_lstick_right"},
      {"Witchcraft 1 (up)", "keybind_dpad_up"},       {"Witchcraft 2 (right)", "keybind_dpad_right"},
      {"Witchcraft 3 (down)", "keybind_dpad_down"},   {"Witchcraft 4 (left)", "keybind_dpad_left"},
      {"Combo list", "keybind_start"},       {"Pause", "keybind_back"},
  };
  rex::ui::PauseMenuConfig config;
  config.style = pause_styles::knights_contract::MakePauseMenuStyle();
  config.settings = rex::ui::MakePauseMenuSettings(setup.settings, std::move(extras));
  if (setup.connect) setup.connect(config);
  auto menu = std::make_unique<rex::ui::PauseMenu>(setup.drawer, setup.window, std::move(config));
  menu->Prepare();
  std::lock_guard lock(g_menu_mutex);
  g_menu = std::move(menu);
  REXLOG_INFO("kc pause: the port's own pause menu is ready");
}

void DestroyPauseMenu() {
  std::unique_ptr<rex::ui::PauseMenu> menu;
  {
    std::lock_guard lock(g_menu_mutex);
    menu = std::move(g_menu);
  }
}

bool PauseMenuUp() { return g_up.load(std::memory_order_relaxed); }

void PauseTick() {
  {
    std::lock_guard lock(g_menu_mutex);
    if (g_menu) g_menu->RunActions();
  }
  if (g_view == View::kNone) return;
  // The menu went without us (closed at last, or the game left it by itself): no update for some frames
  // and some time (at any frame rate, and past a hitch). Its movies may take a while to load at first.
  ++g_unseen;
  if (g_view == View::kLeaving) {
    if (g_unseen <= 2) return;  // it was closing: two frames without it are enough, so the gauges are back at once
  } else {
    if (g_unseen <= 5) return;
    if (std::chrono::steady_clock::now() - g_seen < std::chrono::milliseconds(g_updated ? 250 : 5000)) return;
  }
  if (g_view != View::kLeaving) REXLOG_INFO("kc pause: the game left the pause menu by itself");
  g_view = View::kNone;
  g_frame_movie = g_page_movie = kNoHandle;
  g_task = 0;
  g_up.store(false, std::memory_order_relaxed);
  g_no_flash.store(false, std::memory_order_relaxed);
  std::lock_guard lock(g_menu_mutex);
  if (g_menu && g_menu->IsOpen()) g_menu->Close();
}

bool PauseUpdate(PPCContext& ctx, uint8_t* base) {
  if (g_view == View::kNone) return false;
  const uint32_t task = ctx.r3.u32;
  g_task = task;
  g_unseen = 0;
  g_seen = std::chrono::steady_clock::now();
  g_updated = true;

  if (g_view == View::kPage) {
    const uint32_t pressed = Ask(ctx, base, sub_821B2BB8, REX_LOAD_U32(kUiManagerPtr));
    if (!(pressed & (kUiBack | kUiB))) return false;  // the game's own page, its own keys
    Sound(ctx, base, kSoundBack);
    CloseMapPicture(ctx, base, task);
    SetBothVisible(ctx, base, false);
    g_view = View::kMenu;
    OpenOurs();
    Call(ctx, base, sub_82365108, task);
    return true;
  }

  // Every frame: a movie that had only just been made may not have taken the first call.
  SetBothVisible(ctx, base, false);

  if (g_view == View::kMenu) {
    NoteMenuInputPoll();  // a menu is up: the mouse is free and its cursor shown (kc_mouse.cpp)
    // Closed without a row (Close(), the window going): the game goes on.
    if (g_choice == Choice::kNone && !OursOpen() && ++g_gone > 30) g_choice = Choice::kResume;
    const Choice choice = g_choice;
    switch (choice) {
      case Choice::kNone:
        break;
      case Choice::kResume:
        Leave(ctx, base, task, 0);
        break;
      case Choice::kTitle:
        Leave(ctx, base, task, 1);
        break;
      case Choice::kEpisodeSelect:
        Leave(ctx, base, task, 2);
        break;
      case Choice::kMap:
      case Choice::kRecord:
        if (!PageReady(ctx, base)) {  // chosen before the page was loaded: next frame, but not for ever
          const auto now = std::chrono::steady_clock::now();
          if (!g_waiting) g_wait_since = now;
          g_waiting = true;
          if (now - g_wait_since < std::chrono::seconds(3)) break;
          REXLOG_WARN("kc pause: the game's page never loaded; back to the menu");
          g_waiting = false;
          OpenOurs();
          break;
        }
        g_waiting = false;
        Sound(ctx, base, kSoundAccept);
        ShowPage(ctx, base, task, choice == Choice::kMap);
        g_no_flash.store(false, std::memory_order_relaxed);
        g_view = View::kPage;
        break;
    }
    if (g_view != View::kMenu) {
      REXLOG_INFO("kc pause: choice {}", int(choice));
      g_choice = Choice::kNone;
      g_up.store(false, std::memory_order_relaxed);
    }
    Call(ctx, base, sub_82365108, task);
    return true;
  }
  return false;  // kLeaving: the game's own closing
}

uint32_t PauseKeys(uint32_t mask, uint8_t* base) {
  if (g_view != View::kPage || !g_task) return mask;
  const uint32_t tab = REX_LOAD_U32(g_task + kTaskTab);
  if (tab == kTabMap) return mask & ~kUiLB;
  if (tab == kTabRecord) return mask & ~kUiRB;
  return mask;
}

}  // namespace kc

// Opens a UI screen by id (r4) and returns its movie's handle. The pause menu's two are hidden here, before
// they can be drawn once.
REX_HOOK_RAW(sub_821A9D88) {
  const uint32_t id = ctx.r4.u32;
  if (id == kUiPauseFrame) g_page_movie = kNoHandle;
  __imp__sub_821A9D88(ctx, base);  // the frame (UI 1) opens its page (UI 40) in here, so the page comes back first
  if (id != kUiPauseFrame && id != kUiPausePage) return;
  const uint32_t handle = ctx.r3.u32;
  if (handle == kNoHandle) return;
  if (id == kUiPauseFrame) {
    {
      std::lock_guard lock(g_menu_mutex);
      if (!g_menu) return;
    }
    g_frame_movie = handle;
    g_view = View::kMenu;
    g_task = 0;
    g_unseen = 0;
    g_seen = std::chrono::steady_clock::now();
    g_updated = false;
    SetBothVisible(ctx, base, false);
    OpenOurs();
  } else {
    g_page_movie = handle;
    if (g_view != View::kNone) SetVisible(ctx, base, handle, false);
  }
}

// Draws the game's Flash movies of one layer (r4): the gauges, hints, subtitles and its own menus. It only
// draws (each movie's time runs elsewhere), so nothing is lost by leaving it out while our menu stands there.
REX_HOOK_RAW(sub_823681E8) {
  if (g_no_flash.load(std::memory_order_relaxed) && REXCVAR_GET(kc_pause_hide_hud)) return;
  __imp__sub_823681E8(ctx, base);
}

#endif  // KC_HAS_PAUSE_MENU
