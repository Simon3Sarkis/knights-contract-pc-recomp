// Knights Contract PC port: the game's menus (NOTES 20, 23).
//
// kc_log_menus (debug): what the menu movies send the game and what the game reads or calls in them.
// kc_pc_menu (Stage B, default off = console): PC SETTINGS and EXIT GAME in the game's own menus, made
// from the game's own movies and screens. Off, every hook here only logs (when asked) and runs the
// original unchanged.
//
// What the code is (found 2026-12-18, NOTES 23):
//   Command handlers (vtable slot 4 of the TaskFlash* screens; the title's is sub_8218C9B0): r6 holds the
//   command, two lists of values (+92/+96 and +116/+120) whose first value has its string at +8.
//   sub_82164098 (message table r3 = *0x82C324EC, id r4 like "m_title_00022"): the text of a message id,
//   a UTF-8 byte string.
//   sub_8236AF38 (r3 = *0x82C4A8B4 Flash manager, movie handle r4, name r5 like "game_extra.text", text r6):
//   sets a text in the movie (copied, applied later). sub_82364DB0 (task r3, name r4, text r5) wraps it.
//   sub_8236AEA8 (r5 name: builds "_root.<name>"), sub_8236B340 and sub_8236B200 (r5 name / format):
//   the game's calls into a movie.
//   sub_82364E00 (task r3, name r4, bool r5): sets a variable in the task's movie (title: "keyLock",
//   "select_continue_enable"; TaskFlashMenuDialogEx: "_enable_yes_no").
// The title movie (menu_titlemenu.gfx) has six rows: NEW GAME, CONTINUE, LOAD GAME, OPTIONS, LEADERBOARDS
// ('record', cursor 4, command SELECT_RANKING, help m_title_00021) and INSTALL ('game_extra', cursor 5,
// SELECT_INSTALL, help m_title_00022), which shows only when _root.select_install_enable == 1 (this game
// never sets it). With kc_pc_menu, LEADERBOARDS (on a PC it can only say that Xbox LIVE is not there)
// becomes PC SETTINGS and the hidden sixth row EXIT GAME, so the movie itself is not changed.

#include <algorithm>
#include <atomic>
#include <cstdio>
#include <cstdint>
#include <cstring>
#include <functional>
#include <map>
#include <memory>
#include <mutex>
#include <optional>
#include <vector>
#include <set>
#include <string>
#include <string_view>

#include <rex/cvar.h>
#include <rex/hook.h>
#include <rex/logging.h>
#include <rex/system/kernel_state.h>
#include <rex/system/xmemory.h>

#include <rex/ui/overlay/launcher_overlay.h>

#include "generated/default/knightscontract_init.h"
#include "kc_install.h"
#include "kc_menu.h"
#include "kc_menu_rows.h"
#include "kc_mouse.h"
#include "kc_pause.h"
#include "kc_prompts.h"

REXCVAR_DEFINE_BOOL(kc_dump_replace_texts, false, "Knights Contract/Debug",
                    "Log the game's text replacement pairs (tokens such as [Hard_12] and the button "
                    "pictures they become) at the first message lookup");
REXCVAR_DEFINE_BOOL(kc_log_menus, false, "Knights Contract",
                    "Debug: log the commands the menu movies send and the names the game uses in them");
REXCVAR_DEFINE_BOOL(kc_pc_menu, true, "Knights Contract",
                    "PC SETTINGS and EXIT GAME in the game's own main and pause menus (the only place for the settings; off = as the console)")
    .lifecycle(rex::cvar::Lifecycle::kRequiresRestart);

namespace {

// Guest addresses (Knights Contract, Europe, Default.xex 0.0.0.3).
constexpr uint32_t kNameSelectLoadgameEnable = 0x820E2F54;  // "select_loadgame_enable"
constexpr uint32_t kNameGameRecordText = 0x820E3008;        // "game_record.text"
constexpr uint32_t kNameGameExtraText = 0x820E301C;         // "game_extra.text"
constexpr uint32_t kTextLimit = 512;

std::mutex g_menu_mutex;
std::set<std::string> g_menu_names_seen;

bool GuestPtrOk(uint32_t p) { return p >= 0x40000000u && p < 0xFFFF0000u; }

std::string GuestStr(uint32_t p, uint8_t* base) {
  std::string s;
  if (!GuestPtrOk(p)) return "?";
  for (uint32_t i = 0; i < 96; ++i) {
    const uint8_t c = REX_LOAD_U8(p + i);
    if (!c) break;
    s.push_back(c >= 32 && c < 127 ? char(c) : '.');
  }
  return s;
}


std::string FirstValue(uint32_t args, uint32_t list, uint32_t count, uint8_t* base) {
  if (!REX_LOAD_U32(args + count)) return "";
  const uint32_t items = REX_LOAD_U32(args + list);
  if (!GuestPtrOk(items)) return "?";
  const uint32_t value = REX_LOAD_U32(items);
  if (!GuestPtrOk(value)) return "?";
  return GuestStr(REX_LOAD_U32(value + 8), base);
}

// Guest copies of the texts this file gives the game, made once and kept for the whole run.
uint32_t GuestAscii(std::string_view s) {
  const uint32_t p = rex::system::kernel_memory()->SystemHeapAlloc(uint32_t(s.size() + 1));
  uint8_t* host = rex::system::kernel_memory()->TranslateVirtual(p);
  std::memcpy(host, s.data(), s.size());
  host[s.size()] = 0;
  return p;
}


struct GuestTexts {
  uint32_t select_install_enable = 0;
  uint32_t pc_settings = 0;
  uint32_t pc_settings_help = 0;
  uint32_t exit_game = 0;
  uint32_t exit_game_help = 0;
  uint32_t exit_question = 0;
  uint32_t apply_question = 0;
};

const GuestTexts& Texts() {
  static const GuestTexts texts = [] {
    GuestTexts t;
    t.select_install_enable = GuestAscii("select_install_enable");
    t.pc_settings = GuestAscii("PC SETTINGS");
    t.pc_settings_help = GuestAscii("Change the display, graphics and performance settings.");
    t.exit_game = GuestAscii("EXIT GAME");
    t.exit_game_help = GuestAscii("Quit Knights Contract.");
    t.exit_question = GuestAscii("Quit Knights Contract? Progress since your last save will be lost.");
    t.apply_question = GuestAscii("Apply these settings?");
    return t;
  }();
  return texts;
}

// Set while the title screen handles a command from its movie (help line requests among them).
thread_local bool t_in_title_command = false;

// The pause menu's SYSTEM tab (below).
struct PauseMenu {
  int page = 0;                  // 1: PC SETTINGS / EXIT GAME
  uint32_t options = 0xFFFFFFFF;  // the options screen opened from here, while it is open
};
PauseMenu g_pause;  // the game's UI thread only
// The pause menu's texts on page 1.
std::optional<std::string> PauseText(const std::string& field) {
  if (field == "text_quitES.text" || field == "text_quitES_gray.text") return std::string("PC SETTINGS");
  if (field == "text_quitTM.text" || field == "text_quitTM_gray.text") return std::string("EXIT GAME");
  if (field == "text_ESinfo.text") return std::string("Change the display, graphics and performance settings.");
  if (field == "text_TMinfo.text") return std::string("Quit Knights Contract.");
  if (field == "text_TMok.text") return std::string("Progress since your last save will be lost.");
  return std::nullopt;
}

// EXIT GAME: the question's message id (its text comes from the message hook) and the title screen
// waiting for the answer (0: none).
constexpr const char* kExitQuestionId = "kc_pc_00001";
constexpr const char* kApplyQuestionId = "kc_pc_00002";  // PC SETTINGS: Apply, or leaving with changes
constexpr uint32_t kUiManagerPtr = 0x82C32480;  // the UI manager (input, popups)
uint32_t g_exit_title = 0;

// The game's own Yes/No popup, asked as the title asks its own questions (sub_8218B2E0 at 0x8218C33C):
// sub_821ACB00(out, UI manager, caption message id, "s_360_00014" Yes, "s_360_00015" No).
void AskYesNo(PPCContext& ctx, uint8_t* base, const char* question_id) {
  static const uint32_t yes = GuestAscii("s_360_00014"), no = GuestAscii("s_360_00015");
  static std::map<std::string, uint32_t> ids;
  uint32_t& question = ids[question_id];
  if (!question) question = GuestAscii(question_id);
  const PPCContext saved = ctx;
  ctx.r1.u64 = saved.r1.u32 - 128;
  REX_STORE_U32(ctx.r1.u32, saved.r1.u32);
  ctx.r3.u64 = ctx.r1.u32 + 96;
  ctx.r4.u64 = REX_LOAD_U32(kUiManagerPtr);
  ctx.r5.u64 = question;
  ctx.r6.u64 = yes;
  ctx.r7.u64 = no;
  sub_821ACB00(ctx, base);
  ctx = saved;
}

// The popup's answer: -1 while it is still asking (sub_821AD8C0 = 0x1C), else sub_821ADA10's 2 (Yes)
// or 3 (No, or B).
int YesNoAnswer(PPCContext& ctx, uint8_t* base) {
  const uint32_t ui = REX_LOAD_U32(kUiManagerPtr);
  PPCContext probe = ctx;
  probe.r3.u64 = ui;
  sub_821AD8C0(probe, base);
  if (int32_t(probe.r3.u32) == 0x1C) return -1;
  probe = ctx;
  probe.r3.u64 = ui;
  probe.r4.u64 = REX_LOAD_U32(ui + 0x3C8);
  sub_821ADA10(probe, base);
  return int(probe.r3.u32);
}
std::function<void()> g_quit;  // closes the game as the window's close button does

// --- PC SETTINGS pages --------------------------------------------------------------------------------
// PC SETTINGS opens the game's options screen (TaskFlashMenuOption, menu_option_360.gfx) the way OPTIONS
// does, in a PC mode. Its three top rows (Sound, System, Controller Setting) read Display, Graphics and
// Performance; each opens the SYSTEM page's layout (five rows with left/right arrows and DEFAULT), whose
// labels and values come from the SDK's settings model (the launcher's settings). Left/Right (or A)
// change a row; DEFAULT asks with the game's own Yes/No question and restores the defaults. The screen's
// code does the rest (moving, B back, START to close).
// The options screen (found 2026-12-18, NOTES 23): update sub_8217C2B8 (state at +0x1D4: 0xC..0x16 the
// SYSTEM rows), label texts sub_8217AA10, value texts sub_8217B5F8, game defaults sub_8217BEE0, close
// sub_8218A7B8; frame labels played by sub_823631B0 (movie r3, label r4); input read by sub_821B2BB8
// (pressed) and sub_821B2C28 (repeated) on the UI manager *0x82C32480; cursor sound sub_822C4550(0).

std::mutex g_settings_mutex;
std::unique_ptr<rex::ui::SettingsModel> g_settings;

constexpr uint32_t kOptionState = 0x1D4;
constexpr uint32_t kPadLeft = 0x80 | 0x80000, kPadRight = 0x20 | 0x20000, kPadA = 0x4000;
constexpr uint32_t kPadB = 0x2000, kPadStart = 0x8;  // the UI input's bits (NOTES 24)
constexpr uint16_t kXinputX = 0x4000;              // XINPUT_GAMEPAD_X (the UI input has no X bit we use)

struct Slot {
  uint32_t label;           // the row's frame label (guest string)
  const char* label_field;  // its label text
  const char* value_field;  // its value text, if it has one
  uint32_t arrow_l, arrow_r;  // "<row>_cursor_l._alpha" / "_r" (guest strings), if it has arrows
  uint32_t state;           // the screen's state while the cursor is on it
};
// The SYSTEM page: BRIGHTNESS (no value: the label shows "Label: value"), CAMERA HORIZONTAL and
// VERTICAL, SUBTITLES, TUTORIAL, DEFAULT.
constexpr Slot kSlots[6] = {
    {0x820E06B4, "text_brightness_.text", nullptr, 0, 0, 0xC},
    {0x820E076C, "text_cam_hori.text", "cam_hori_select.text", 0x820E07A4, 0x820E07C4, 0xE},
    {0x820E0794, "text_cam_verti.text", "cam_verti_select.text", 0x820E07F4, 0x820E0814, 0x10},
    {0x820E07E4, "text_subtitles.text", "subtitles_select.text", 0x820E0844, 0x820E0864, 0x12},
    {0x820E0834, "text_tutorial.text", "tutorial_select.text", 0x820E0884, 0x820E08A4, 0x14},
    {0x820E077C, "text_default_system.text", nullptr, 0, 0, 0x16},
};
constexpr int kValueRows = 5;  // slots 0-4
constexpr uint32_t kFirstRowWidth = 520;  // pixels of the 1280x720 movie
constexpr uint32_t kLabelOptionSound = 0x820E06A4, kLabelOptionSystem = 0x820E067C,
                   kLabelOptionPad = 0x820E068C, kLabelSoundBgm = 0x820E0698,
                   kLabelSysBrightness = 0x820E06B4, kLabelOptionPadA = 0x820E06C4;
const char* const kPages[3] = {"Display", "Graphics", "Performance"};
constexpr uint32_t kPageTopLabel[3] = {kLabelOptionSound, kLabelOptionSystem, kLabelOptionPad};
// The top rows' label texts and the page heading (the options movie's names; NOTES 23).
const char* const kTopFields[3] = {"text_sound_.text", "text_system_.text", "text_pad_.text"};
const char* const kHeadingField = "text_system.text";
const char* const kCameraHeadingField = "text_cam.text";

struct PcMenu {
  bool active = false;  // the options screen was opened by PC SETTINGS
  uint32_t task = 0;    // the options screen object
  int page = -1;        // -1 the top rows, else into kPages
  int slot = 0;         // the row the cursor was on at the last update
  bool refresh = false;  // labels and values to rewrite after this update
  bool arrows = false;   // arrows to show or hide after this update
  uint32_t pressed = 0, repeat = 0;  // the input kept from the game during this update
  std::vector<rex::ui::SettingsModel::Row> rows;  // the page's settings
  std::map<std::string, int> first;  // each setting's choice when PC SETTINGS first showed it
  // Pending changes (the SDK's HoldChanges while a page is open): a change waits for Apply (X), and
  // leaving the page with one (B, or START closing the screen) asks first.
  bool pending = false;   // the page has a change not applied yet (at the start of this update)
  int ask = 0;            // the question up: 0 none, else an Ask
  uint32_t inject = 0;    // a press kept from the game, given back after the question (B or START)
  uint32_t inject_now = 0;  // ... during this update
  bool x_was = false;     // X held at the last update
};
enum Ask { kAskApply = 1, kAskBack = 2, kAskClose = 3 };
PcMenu g_pc;  // the game's UI thread only
thread_local bool t_in_option_update = false;
std::map<std::string, uint32_t> g_text_buffers;  // a guest buffer per field PC SETTINGS writes

void LoadPageRows() {
  g_pc.rows.clear();
  if (g_pc.page < 0) return;
  std::lock_guard<std::mutex> lock(g_settings_mutex);
  if (!g_settings) return;
  for (auto& row : g_settings->Rows()) {
    if (row.page != kPages[g_pc.page] || row.choices.empty()) continue;
    if (int(g_pc.rows.size()) == kValueRows) {
      REXLOG_WARN("kc menu: PC SETTINGS {} has more than {} settings; '{}' left out", kPages[g_pc.page],
                  kValueRows, row.label);
      continue;
    }
    g_pc.first.emplace(row.key, row.index);
    g_pc.rows.push_back(std::move(row));
  }
}

std::string ValueText(const rex::ui::SettingsModel::Row& row) {
  std::string value = row.choices[size_t(row.index)];
  const auto it = g_pc.first.find(row.key);
  if (row.restart && it != g_pc.first.end() && it->second != row.index) value += " (after restart)";
  return value;
}

// The text PC SETTINGS puts in an options-movie field, if it changes that field.
std::optional<std::string> PcText(const std::string& field) {
  for (int i = 0; i < 3; ++i) {
    if (field == kTopFields[i]) return std::string(kPages[i]);
  }
  if (g_pc.page < 0) return std::nullopt;
  if (field == kHeadingField) return std::string(kPages[g_pc.page]);
  if (field == kCameraHeadingField) return std::string();
  for (int i = 0; i < 6; ++i) {
    const Slot& s = kSlots[i];
    const bool used = i < int(g_pc.rows.size());
    if (field == s.label_field) {
      if (i == 5) return std::string("Default");
      if (!used) return std::string();
      const auto& row = g_pc.rows[size_t(i)];
      return s.value_field ? row.label : row.label + ":  " + ValueText(row);
    }
    if (s.value_field && field == s.value_field) {
      return used ? ValueText(g_pc.rows[size_t(i)]) : std::string();
    }
  }
  return std::nullopt;
}

uint32_t TextBuffer(const std::string& field, const std::string& text) {
  uint32_t& buffer = g_text_buffers[field];
  if (!buffer) buffer = rex::system::kernel_memory()->SystemHeapAlloc(kTextLimit);
  uint8_t* host = rex::system::kernel_memory()->TranslateVirtual(buffer);
  const size_t n = std::min<size_t>(text.size(), kTextLimit - 1);
  std::memcpy(host, text.data(), n);
  host[n] = 0;
  return buffer;
}

int SlotOfState(uint32_t state) {
  for (int i = 0; i < 6; ++i) {
    if (kSlots[i].state == state) return i;
  }
  return -1;
}

// Calls a guest function with up to three arguments and leaves the caller's registers as they were.
void CallGuest(PPCContext& ctx, uint8_t* base, void (*fn)(PPCContext&, uint8_t*), uint32_t r3,
               uint32_t r4 = 0, uint32_t r5 = 0) {
  const PPCContext saved = ctx;
  ctx.r3.u64 = r3;
  ctx.r4.u64 = r4;
  ctx.r5.u64 = r5;
  fn(ctx, base);
  ctx = saved;
}

// The game's text for a message id (its own lookup, unhooked), "" if it has none.
std::string GameMessage(PPCContext& ctx, uint8_t* base, const char* id) {
  const PPCContext saved = ctx;
  ctx.r3.u64 = REX_LOAD_U32(0x82C324EC);
  ctx.r4.u64 = GuestAscii(id);
  __imp__sub_82164098(ctx, base);
  const uint32_t text = ctx.r3.u32;
  ctx = saved;
  return GuestPtrOk(text) ? GuestStr(text, base) : std::string();
}

void MenuName(const char* fn, uint32_t layer, uint32_t name, uint8_t* base) {
  if (!REXCVAR_GET(kc_log_menus)) return;
  const std::string n = GuestStr(name, base);
  std::lock_guard<std::mutex> lock(g_menu_mutex);
  if (g_menu_names_seen.insert(std::string(fn) + n).second) {
    REXLOG_INFO("kc menu: {} layer {} name '{}'", fn, int32_t(layer), n);
  }
}

// The first value of a command, e.g. "SELECT_INSTALL" for the title's 'MOVE' command.
std::string CommandValue(uint32_t args, uint8_t* base) {
  return GuestPtrOk(args) ? FirstValue(args, 116, 120, base) : std::string();
}

void MenuCommand(const char* fn, uint32_t task, uint32_t args, uint8_t* base) {
  if (!REXCVAR_GET(kc_log_menus) || !GuestPtrOk(args)) return;
  const std::string a = FirstValue(args, 92, 96, base), b = FirstValue(args, 116, 120, base);
  std::lock_guard<std::mutex> lock(g_menu_mutex);
  REXLOG_INFO("kc menu: {} task {:08X} command '{}' '{}'", fn, task, a, b);
}

}  // namespace

#define KC_MENU_COMMAND_HOOK(addr)                                                 \
  REX_HOOK_RAW(sub_##addr) {                                                       \
    MenuCommand(#addr, ctx.r3.u32, ctx.r6.u32, base);                              \
    __imp__sub_##addr(ctx, base);                                                  \
  }

KC_MENU_COMMAND_HOOK(821784C8)
KC_MENU_COMMAND_HOOK(821798B8)
KC_MENU_COMMAND_HOOK(8217E4F0)
KC_MENU_COMMAND_HOOK(82181118)
KC_MENU_COMMAND_HOOK(82182480)
KC_MENU_COMMAND_HOOK(82182798)
KC_MENU_COMMAND_HOOK(8218E148)

// The title menu's command handler.
REX_HOOK_RAW(sub_8218C9B0) {
  MenuCommand("8218C9B0", ctx.r3.u32, ctx.r6.u32, base);
  if (REXCVAR_GET(kc_pc_menu)) {
    const std::string command = CommandValue(ctx.r6.u32, base);
    if (command == "SELECT_RANKING") {
      // OPTIONS' own path opens the options screen; the hooks below make it the PC pages.
      REXLOG_INFO("kc menu: PC SETTINGS chosen");
      g_pc.active = true;
      g_pc.page = -1;
      g_pc.rows.clear();
      const uint32_t value = REX_LOAD_U32(REX_LOAD_U32(ctx.r6.u32 + 116));
      const uint32_t command_text = REX_LOAD_U32(value + 8);
      static const uint32_t select_option = GuestAscii("SELECT_OPTION");
      REX_STORE_U32(value + 8, select_option);
      t_in_title_command = true;
      __imp__sub_8218C9B0(ctx, base);
      t_in_title_command = false;
      REX_STORE_U32(value + 8, command_text);
      return;
    }
    if (command == "SELECT_INSTALL") {
      // The game's own Yes/No popup, asked as the title asks its own questions (sub_8218B2E0 at
      // 0x8218C33C): the title's keys locked, the answer polled by the title's update below.
      REXLOG_INFO("kc menu: EXIT GAME chosen");
      const uint32_t title = ctx.r4.u32 - 0x50;
      constexpr uint32_t key_lock = 0x820E3204;
      AskYesNo(ctx, base, kExitQuestionId);
      CallGuest(ctx, base, __imp__sub_82364E00, title, key_lock, 1);
      g_exit_title = title;
      return;
    }
  }
  t_in_title_command = true;
  __imp__sub_8218C9B0(ctx, base);
  t_in_title_command = false;
}

// The text of a message id. kc_pc_menu: the help lines of the PC SETTINGS and EXIT GAME rows, asked for
// by the title movie (m_title_00021/22 are not used by the program itself).
REX_HOOK_RAW(sub_82164098) {
  const uint32_t id = ctx.r4.u32;
  static std::atomic<bool> dumped{false};
  if (REXCVAR_GET(kc_dump_replace_texts) && !dumped.exchange(true)) {
    // The text replacer (sub_821A86E8) walks these pairs: tokens and the button pictures they become.
    const char* kSets[][2] = {{"replace_text_before_%04d", "replace_text_after_%04d"},
                              {"hard_replace_text_before_%04d", "360_replace_text_after_%04d"}};
    for (const auto& set : kSets) {
      for (int i = 0, misses = 0; i < 400 && misses < 8; ++i) {
        char before_id[64], after_id[64];
        std::snprintf(before_id, sizeof(before_id), set[0], i);
        std::snprintf(after_id, sizeof(after_id), set[1], i);
        const std::string before = GameMessage(ctx, base, before_id);
        if (before.empty() || before == before_id) {
          ++misses;
          continue;
        }
        misses = 0;
        REXLOG_INFO("kc prompts: {} '{}' -> '{}'", before_id, before, GameMessage(ctx, base, after_id));
      }
    }
  }
  __imp__sub_82164098(ctx, base);
  if (GuestPtrOk(id)) {
    // Keyboard prompts: the text replacer asks for the button pictures here (kc_prompts.cpp).
    const uint8_t* text = base + id;
    if (std::memcmp(text, "replace_text_after_", 19) == 0) {
      if (const uint32_t keys = kc::PromptMessage(GuestStr(id, base))) ctx.r3.u64 = keys;
      return;
    }
  }
  if (REXCVAR_GET(kc_pc_menu) && GuestPtrOk(id) && GuestStr(id, base) == kExitQuestionId) {
    ctx.r3.u64 = Texts().exit_question;
  }
  if (REXCVAR_GET(kc_pc_menu) && GuestPtrOk(id) && GuestStr(id, base) == kApplyQuestionId) {
    ctx.r3.u64 = Texts().apply_question;
  }
  // PC SETTINGS: the options screen's footer "[B12] Select  [BD] Confirm  [BC] Back  [B9] Close" gets
  // "[B0] Apply" (X; the X key with keyboard prompts) before Close, in its own spacing (U+3000).
  if (g_pc.active && GuestPtrOk(ctx.r3.u32)) {
    std::string raw;
    for (uint32_t i = 0; i < 400; ++i) {
      const uint8_t c = REX_LOAD_U8(ctx.r3.u32 + i);
      if (!c) break;
      raw.push_back(char(c));
    }
    if (raw.rfind("[B12] Select", 0) == 0 && raw.find("[BC] Back") != std::string::npos &&
        raw.find("[B9] Close") != std::string::npos && raw.find("Apply") == std::string::npos) {
      const std::string space = "\xE3\x80\x80";
      if (kc::TextPromptsShown()) {
        // Key / button names are wider than the pictures: two spaces between items, or "Close" wraps (applykb1).
        std::string tight;
        for (size_t i = 0; i < raw.size();) {
          size_t run = 0;
          while (i + run * 3 + 3 <= raw.size() && raw.compare(i + run * 3, 3, space) == 0) ++run;
          if (run) {
            tight += space + space;
            i += run * 3;
          } else {
            tight += raw[i++];
          }
        }
        raw = tight;
      }
      const size_t at = raw.find("[B9] Close");
      raw.insert(at, kc::MenuButtonPrompt(0, "X") + " Apply" + space + space +
                         (kc::TextPromptsShown() ? "" : space + space));
      ctx.r3.u64 = TextBuffer("kc_pc_footer", raw);
    }
  }
  // Not only while the title handles a command: the movie's REQUEST_TEXT comes by another path, and the
  // game expands tokens ([Hard_14] = LEADERBOARDS) in a copy, so the text has to be ours at the lookup.
  if (REXCVAR_GET(kc_pc_menu) && GuestPtrOk(id)) {
    const std::string name = GuestStr(id, base);
    if (name == "m_title_00021") ctx.r3.u64 = Texts().pc_settings_help;
    if (name == "m_title_00022") ctx.r3.u64 = Texts().exit_game_help;
  }
}

// Sets a text in a movie. kc_pc_menu: the fifth and sixth title rows read PC SETTINGS and EXIT GAME.
REX_HOOK_RAW(sub_8236AF38) {
  if (GuestPtrOk(ctx.r5.u32)) kc::NoteMovieText(ctx.r4.u32, GuestStr(ctx.r5.u32, base));
  if (REXCVAR_GET(kc_log_menus)) {
    const std::string n = GuestStr(ctx.r5.u32, base), t = GuestStr(ctx.r6.u32, base);
    std::lock_guard<std::mutex> lock(g_menu_mutex);
    if (g_menu_names_seen.insert("8236AF38" + n + "=" + t).second) {
      REXLOG_INFO("kc menu: 8236AF38 movie {} name '{}' text '{}'", int32_t(ctx.r4.u32), n, t);
    }
  }
  if (REXCVAR_GET(kc_pc_menu) && g_pause.page == 1 && GuestPtrOk(ctx.r5.u32)) {
    const std::string field = GuestStr(ctx.r5.u32, base);
    if (const auto text = PauseText(field)) {
      ctx.r6.u64 = TextBuffer(field, *text);
    }
  }
  if (g_pc.active && GuestPtrOk(ctx.r5.u32)) {
    const std::string field = GuestStr(ctx.r5.u32, base);
    if (const auto text = PcText(field)) {
      ctx.r6.u64 = TextBuffer(field, *text);
    }
  }
  // The help line under the title rows: the game's own LEADERBOARDS / INSTALL lines (in the game's
  // language) are swapped for ours.
  if (REXCVAR_GET(kc_pc_menu) && !g_pc.active && GuestPtrOk(ctx.r5.u32) && GuestPtrOk(ctx.r6.u32) &&
      GuestStr(ctx.r5.u32, base) == "info_box.text") {
    static const std::string record_help = GameMessage(ctx, base, "m_title_00021"),
                             extra_help = GameMessage(ctx, base, "m_title_00022");
    const std::string text = GuestStr(ctx.r6.u32, base);
    if (REXCVAR_GET(kc_log_menus)) {
      REXLOG_INFO("kc menu: help '{}' (m_title_00021 '{}', m_title_00022 '{}')", text, record_help, extra_help);
    }
    if (!record_help.empty() && text == record_help) ctx.r6.u64 = Texts().pc_settings_help;
    if (!extra_help.empty() && text == extra_help) ctx.r6.u64 = Texts().exit_game_help;
  }
  if (REXCVAR_GET(kc_pc_menu) && ctx.r5.u32 == kNameGameRecordText) {
    ctx.r6.u64 = Texts().pc_settings;
  }
  if (REXCVAR_GET(kc_pc_menu) && ctx.r5.u32 == kNameGameExtraText) {
    ctx.r6.u64 = Texts().exit_game;
  }
  __imp__sub_8236AF38(ctx, base);
}

REX_HOOK_RAW(sub_8236AEA8) { MenuName("8236AEA8", ctx.r4.u32, ctx.r5.u32, base); __imp__sub_8236AEA8(ctx, base); }
REX_HOOK_RAW(sub_8236B340) { MenuName("8236B340", ctx.r4.u32, ctx.r5.u32, base); __imp__sub_8236B340(ctx, base); }
REX_HOOK_RAW(sub_8236B200) { MenuName("8236B200", ctx.r4.u32, ctx.r5.u32, base); __imp__sub_8236B200(ctx, base); }

// Sets a variable in a task's movie. kc_pc_menu: with the title's select_loadgame_enable, also
// select_install_enable = 1, which shows the sixth row (EXIT GAME).
REX_HOOK_RAW(sub_82364E00) {
  MenuName("82364E00", ctx.r5.u32, ctx.r4.u32, base);
  const uint32_t task = ctx.r3.u32, name = ctx.r4.u32;
  __imp__sub_82364E00(ctx, base);
  if (REXCVAR_GET(kc_pc_menu) && name == kNameSelectLoadgameEnable) {
    const PPCContext saved = ctx;
    ctx.r3.u64 = task;
    ctx.r4.u64 = Texts().select_install_enable;
    ctx.r5.u64 = 1;
    __imp__sub_82364E00(ctx, base);
    ctx = saved;
  }
}

// --- The options screen in PC mode ----------------------------------------------------------------------

// The options screen's update. In PC mode: Left/Right/A on a PC row are kept from the game (the input
// hooks below) and change the setting here, after the game's own update.
REX_HOOK_RAW(sub_8217C2B8) {
  const uint32_t task = ctx.r3.u32;
  if (!g_pc.active) {
    kc::OptionRows(ctx, base, task, false, 0);
    __imp__sub_8217C2B8(ctx, base);
    kc::EndMenuRowKeys();
    return;
  }
  g_pc.task = task;
  const bool x = kc::PadButtons() & kXinputX;
  const bool x_pressed = x && !g_pc.x_was;
  g_pc.x_was = x;
  if (g_pc.ask) {
    // The question is up: the screen waits, as the pause menu waits under PC SETTINGS.
    const int answer = YesNoAnswer(ctx, base);
    if (answer < 0) return;
    const bool yes = answer == 2;
    const int ask = g_pc.ask;
    g_pc.ask = 0;
    {
      std::lock_guard<std::mutex> lock(g_settings_mutex);
      if (g_settings && yes) g_settings->ApplyChanges();
      if (g_settings && !yes && ask != kAskApply) g_settings->RevertChanges();
    }
    REXLOG_INFO("kc menu: PC SETTINGS {} answer {}: {}", ask == kAskApply ? "apply" : "leave", answer,
                yes ? "applied" : ask == kAskApply ? "still pending" : "put back");
    if (ask == kAskBack) g_pc.inject = kPadB;
    if (ask == kAskClose) g_pc.inject = kPadStart;
    LoadPageRows();
    g_pc.refresh = true;
    return;  // the button that answered doesn't reach the screen too; it goes on at the next update
  }
  g_pc.inject_now = g_pc.inject;
  g_pc.inject = 0;
  {
    std::lock_guard<std::mutex> lock(g_settings_mutex);
    g_pc.pending = g_settings && g_settings->HasPendingChanges();
  }
  g_pc.pressed = g_pc.repeat = 0;
  kc::OptionRows(ctx, base, task, g_pc.page >= 0, int(g_pc.rows.size()));
  t_in_option_update = true;
  __imp__sub_8217C2B8(ctx, base);
  t_in_option_update = false;
  kc::EndMenuRowKeys();

  const int slot = SlotOfState(REX_LOAD_U32(task + kOptionState));
  if (g_pc.page >= 0 && slot >= 0) {
    g_pc.slot = slot;
    const uint32_t keys = g_pc.pressed | g_pc.repeat;
    const int step = (keys & kPadLeft) ? -1 : (keys & kPadRight) || (g_pc.pressed & kPadA) ? 1 : 0;
    if (step && slot < kValueRows && slot < int(g_pc.rows.size())) {
      auto& row = g_pc.rows[size_t(slot)];
      const int n = int(row.choices.size());
      const int index = (row.index + step + n) % n;
      {
        // Held (HoldChanges): nothing is applied or saved until Apply.
        std::lock_guard<std::mutex> lock(g_settings_mutex);
        if (g_settings) g_settings->Choose(row.key, index);
      }
      REXLOG_INFO("kc menu: PC SETTINGS {} = {} (pending)", row.key, row.choices[size_t(index)]);
      LoadPageRows();  // a choice can change other rows (display -> refresh rates)
      CallGuest(ctx, base, sub_822C4550, 0);  // the cursor sound
      g_pc.refresh = true;
    }
    bool pending = false;
    {
      std::lock_guard<std::mutex> lock(g_settings_mutex);
      pending = g_settings && g_settings->HasPendingChanges();
    }
    // X: Apply. B / START with a change pending (kept from the game by KeepPcKeys): the same question
    // first, then the press is given back.
    int ask = 0;
    if (x_pressed && pending) ask = kAskApply;
    if (g_pc.pressed & kPadB) ask = kAskBack;
    if (g_pc.pressed & kPadStart) ask = kAskClose;
    if (ask) {
      REXLOG_INFO("kc menu: PC SETTINGS asks to apply ({})", ask == kAskApply ? "X" : ask == kAskBack ? "B" : "START");
      CallGuest(ctx, base, sub_822C4550, 1);  // the decide sound
      AskYesNo(ctx, base, kApplyQuestionId);
      g_pc.ask = ask;
    }
  }
  if (g_pc.refresh) {
    g_pc.refresh = false;
    CallGuest(ctx, base, sub_8217AA10, task);
    CallGuest(ctx, base, sub_8217B5F8, task);
    // The first row shows "Label:  value" in the BRIGHTNESS label, sized for "Brightness": widen it
    // over the empty arrow column (back to the movie's own width once the screen closes).
    static const uint32_t width = GuestAscii("text_brightness_._width");
    CallGuest(ctx, base, __imp__sub_82364E00, task, width, kFirstRowWidth);
  }
  if (g_pc.arrows) {
    g_pc.arrows = false;
    for (int i = 1; i < kValueRows; ++i) {
      const uint32_t alpha = g_pc.page < 0 ? 50 : i < int(g_pc.rows.size()) ? 100 : 0;
      CallGuest(ctx, base, __imp__sub_82364E00, task, kSlots[i].arrow_l, alpha);
      CallGuest(ctx, base, __imp__sub_82364E00, task, kSlots[i].arrow_r, alpha);
    }
  }
}

// The input the options screen reads: in PC mode, on a PC row, Left/Right and A are kept for the hook
// above (A would open BRIGHTNESS' test picture or the game's edit mode).
// Pending changes: B and START are kept on any row of a page, for the question above; a press kept
// that way is given back here after the answer (inject).
uint32_t KeepPcKeys(uint32_t mask, bool pressed, uint8_t* base) {
  if (!t_in_option_update || g_pc.page < 0) return mask;
  if (pressed && g_pc.inject_now) return mask | g_pc.inject_now;
  const int slot = g_pc.task ? SlotOfState(REX_LOAD_U32(g_pc.task + kOptionState)) : -1;
  if (slot < 0) return mask;
  uint32_t keep = 0;
  if (slot < kValueRows) keep |= kPadLeft | kPadRight | (pressed ? kPadA : 0);
  if (pressed && g_pc.pending) keep |= kPadB | kPadStart;
  (pressed ? g_pc.pressed : g_pc.repeat) |= mask & keep;
  return mask & ~keep;
}

REX_HOOK_RAW(sub_821B2BB8) {
  kc::NoteMenuInputPoll();
  kc::CountMenuCall(false);
  __imp__sub_821B2BB8(ctx, base);
  ctx.r3.u64 = kc::PauseKeys(KeepPcKeys(ctx.r3.u32 | kc::MenuRowKeys(true), true, base), base);
}

REX_HOOK_RAW(sub_821B2C28) {
  kc::NoteMenuInputPoll();
  kc::CountMenuCall(true);
  __imp__sub_821B2C28(ctx, base);
  ctx.r3.u64 = kc::PauseKeys(KeepPcKeys(ctx.r3.u32 | kc::MenuRowKeys(false), false, base), base);
}

// The options screen's frame labels. In PC mode: the three top rows open the SYSTEM page's layout,
// B goes back to the row it came from, and the cursor skips rows a page doesn't use.
REX_HOOK_RAW(sub_823631B0) {
  if (g_pc.active && t_in_option_update) {
    const uint32_t label = ctx.r4.u32;
    int page = -2;  // unchanged
    if (label == kLabelSoundBgm) page = 0;
    if (label == kLabelSysBrightness && g_pc.page < 0) page = 1;
    if (label == kLabelOptionPadA) page = 2;
    if (page >= 0) {
      g_pc.page = page;
      {
        std::lock_guard<std::mutex> lock(g_settings_mutex);
        if (g_settings) g_settings->HoldChanges(true);
      }
      LoadPageRows();
      ctx.r4.u64 = kLabelSysBrightness;
      g_pc.slot = 0;
      g_pc.refresh = g_pc.arrows = true;
    } else if (label == kLabelOptionSystem && g_pc.page >= 0) {
      ctx.r4.u64 = kPageTopLabel[g_pc.page];
      g_pc.page = -1;
      {
        std::lock_guard<std::mutex> lock(g_settings_mutex);
        if (g_settings) g_settings->HoldChanges(false);
      }
      g_pc.rows.clear();
      g_pc.refresh = g_pc.arrows = true;
    } else if (g_pc.page >= 0) {
      for (int j = 1; j < kValueRows; ++j) {
        if (label != kSlots[j].label || j < int(g_pc.rows.size())) continue;
        const bool down = j == g_pc.slot + 1;
        ctx.r4.u64 = kSlots[down ? 5 : std::max(0, int(g_pc.rows.size()) - 1)].label;
      }
    }
  }
  __imp__sub_823631B0(ctx, base);
}

// The game's DEFAULT (after its own Yes/No question). In PC mode: the PC settings' defaults instead.
REX_HOOK_RAW(sub_8217BEE0) {
  if (g_pc.active && g_pc.page >= 0) {
    {
      std::lock_guard<std::mutex> lock(g_settings_mutex);
      if (g_settings) {
        // After the game's own Yes/No: the defaults, applied at once (held pages too). The internal
        // resolution as a fresh install picks it, the display's size (kc_install), not the shipped 1x.
        g_settings->RestoreDefaults();
        if (const int scale = kc::DisplayScale(); scale > 1) {
          const std::string size = std::to_string(1280 * scale) + " x " + std::to_string(720 * scale);
          for (const auto& row : g_settings->Rows()) {
            if (row.key != "resolution") continue;
            const auto it = std::find(row.choices.begin(), row.choices.end(), size);
            if (it != row.choices.end()) g_settings->Choose(row.key, int(it - row.choices.begin()));
          }
        }
        g_settings->ApplyChanges();
      }
    }
    REXLOG_INFO("kc menu: PC SETTINGS back to the defaults");
    LoadPageRows();
    g_pc.refresh = true;
    return;
  }
  __imp__sub_8217BEE0(ctx, base);
}

// A screen closes. The options screen opened by PC SETTINGS: the arrows as the game left them, and
// the next OPTIONS is the game's own again.
REX_HOOK_RAW(sub_8218A7B8) {
  if (g_pc.active && ctx.r3.u32 == g_pc.task) {
    for (int i = 1; i < kValueRows; ++i) {
      CallGuest(ctx, base, __imp__sub_82364E00, g_pc.task, kSlots[i].arrow_l, 50);
      CallGuest(ctx, base, __imp__sub_82364E00, g_pc.task, kSlots[i].arrow_r, 50);
    }
    {
      std::lock_guard<std::mutex> lock(g_settings_mutex);
      if (g_settings) g_settings->HoldChanges(false);
    }
    g_pc = PcMenu{.first = std::move(g_pc.first)};
    REXLOG_INFO("kc menu: PC SETTINGS closed");
  }
  __imp__sub_8218A7B8(ctx, base);
}

// The title screen's update. EXIT GAME's question answered: Yes quits, No gives the title its keys back.
REX_HOOK_RAW(sub_8218B2E0) {
  const uint32_t title = ctx.r3.u32;
  kc::NoteMenuInputPoll();  // the title's rows move inside its movie: no UI input calls to see (NOTES 29)
  __imp__sub_8218B2E0(ctx, base);
  {
    PPCContext rows = ctx;
    kc::TitleRows(rows, base, title);
  }
  if (!g_exit_title || title != g_exit_title) return;
  const int answer = YesNoAnswer(ctx, base);
  if (answer < 0) return;  // still asking
  g_exit_title = 0;
  REXLOG_INFO("kc menu: EXIT GAME answer {} ({})", answer, answer == 2 ? "yes" : "no");
  if (answer == 2 && g_quit) {
    g_quit();
    return;
  }
  static const uint32_t decide_tmp = GuestAscii("_isDecideTmp");
  CallGuest(ctx, base, __imp__sub_82364E00, title, 0x820E3204, 0);  // keyLock
  CallGuest(ctx, base, __imp__sub_82364E00, title, decide_tmp, 0);
}

// --- The in-game pause menu's SYSTEM tab ----------------------------------------------------------------
//
// TaskFlashMenuSystem (menu_subsystem_inside_360.gfx): update sub_821886B0 (r3 task; +0x1D4 tab: 2 MAP,
// 3 RECORD, 1 SYSTEM, 7 closing; +0x1DC 0 = set the texts again), its SYSTEM tab sub_82189F70 (+0x1E0
// state: 0 "episele" row 1, 1 "epi_yes", 2 "epi_no", 3 "menu_sele" row 2, 4 "menu_sele_yes",
// 5 "menu_sele_no"). Two rows, QUIT TO EPISODE SELECT and QUIT TO TITLE, no free one, and the movie
// has only their frames. kc_pc_menu: past either end of the two rows the same two rows turn into a
// second page, PC SETTINGS and EXIT GAME (their texts swapped, the frames the game's own). PC SETTINGS
// opens the options screen in PC mode over the paused menu (the title's and hub's way); EXIT GAME's
// question is QUIT TO TITLE's own (its frames, its unsaved-progress line), and Yes closes the game.

constexpr uint32_t kLabelEpisele = 0x820E2E6C, kLabelMenuSele = 0x820E2E60;

// Moves the SYSTEM tab's cursor as the game does (state, then the frame).
void PauseState(PPCContext& ctx, uint8_t* base, uint32_t task, uint32_t state, uint32_t label) {
  PPCContext probe = ctx;
  probe.r3.u64 = REX_LOAD_U32(task + 0x1D8);
  sub_82363138(probe, base);
  const uint32_t movie = probe.r3.u32;
  if (!movie) return;
  REX_STORE_U32(task + 0x1E0, state);
  CallGuest(ctx, base, __imp__sub_823631B0, REX_LOAD_U32(movie + 0x174), label, 1);
}

// Screens are drawn by depth (sub_821A9D88 gives each UI id one: options 500, the pause menu's tabs 600
// and its pages 800), so the options screen opened from the pause menu would be under it: it is moved
// above them with the game's depth setter (sub_8236A8D0, as sub_821A9D88 calls it).
constexpr uint32_t kPauseOptionsDepth = 900;
void RaiseScreen(PPCContext& ctx, uint8_t* base, uint32_t handle, uint32_t depth) {
  PPCContext probe = ctx;
  probe.r3.u64 = handle;
  sub_82363138(probe, base);
  if (!probe.r3.u32) return;
  const uint32_t movie = REX_LOAD_U32(probe.r3.u32 + 0x174);
  probe = ctx;
  probe.r3.u64 = REX_LOAD_U32(0x82C4A8B4);  // the Flash manager
  probe.r4.u64 = movie;
  probe.r5.u64 = depth;
  sub_8236A8D0(probe, base);
}
uint32_t UiInput(PPCContext& ctx, uint8_t* base, void (*fn)(PPCContext&, uint8_t*)) {
  PPCContext probe = ctx;
  probe.r3.u64 = REX_LOAD_U32(kUiManagerPtr);
  fn(probe, base);
  return probe.r3.u32;
}

// The pause menu's update: waits while PC SETTINGS is open over it; back on the first page when it
// leaves the SYSTEM tab.
REX_HOOK_RAW(sub_821886B0) {
  if (kc::PauseUpdate(ctx, base)) return;  // the port's own pause menu is up (kc_pause.cpp)
  const uint32_t task = ctx.r3.u32;
  if (REXCVAR_GET(kc_pc_menu)) {
    if (g_pause.options != 0xFFFFFFFF) {
      PPCContext probe = ctx;
      probe.r3.u64 = g_pause.options;
      sub_82363138(probe, base);
      if (probe.r3.u32) return;  // still open: the paused menu takes no input
      g_pause.options = 0xFFFFFFFF;
      REXLOG_INFO("kc menu: pause PC SETTINGS closed");
    }
    if (g_pause.page != 0 && REX_LOAD_U32(task + 0x1D4) != 1) {
      g_pause.page = 0;
      REX_STORE_U32(task + 0x1DC, 0);  // the game's own texts again
    }
  }
  __imp__sub_821886B0(ctx, base);
}

void SystemTab(PPCContext& ctx, uint8_t* base) {
  if (!REXCVAR_GET(kc_pc_menu)) {
    __imp__sub_82189F70(ctx, base);
    return;
  }
  const uint32_t task = ctx.r3.u32;
  const uint32_t state = REX_LOAD_U32(task + 0x1E0);
  const uint32_t pressed = UiInput(ctx, base, sub_821B2BB8), repeat = UiInput(ctx, base, sub_821B2C28);
  const bool down = repeat & (0x40 | 0x40000), up = repeat & (0x10 | 0x10000), a = pressed & 0x4000;
  if ((state == 3 && down) || (state == 0 && up)) {
    // Past the end of this page's two rows: the other page, the cursor on its near row.
    g_pause.page ^= 1;
    REX_STORE_U32(task + 0x1DC, 0);  // the update sets the texts again (ours on page 1)
    CallGuest(ctx, base, sub_822C4550, 0);  // the cursor sound
    if (state == 3) {
      PauseState(ctx, base, task, 0, kLabelEpisele);
    } else {
      PauseState(ctx, base, task, 3, kLabelMenuSele);
    }
    return;
  }
  if (g_pause.page == 1 && state == 0 && a) {
    REXLOG_INFO("kc menu: pause PC SETTINGS chosen");
    CallGuest(ctx, base, sub_822C4550, 1);
    g_pc.active = true;
    g_pc.page = -1;
    g_pc.rows.clear();
    // The options movie's texture pack is in the title's and the hub's UI lists (FS/ui/uif/title,
    // episode) but not a stage's (mission): load it into the scene's UI group as those lists do
    // (sub_8226F6E0, mode 0 = loaded on return), freed with the stage's own UI at the next scene.
    // Without it the movie asks for loose menu_option_360_I2D.dds and the game stops (run pcp4).
    {
      static const uint32_t dds_name = GuestAscii("UI_OPTION_MENU_DDS");
      PPCContext probe = ctx;
      probe.r3.u64 = dds_name;
      sub_829FD200(probe, base);  // the table's name hash
      const uint32_t hash = probe.r3.u32;
      probe = ctx;
      probe.r3.u64 = REX_LOAD_U32(0x82C9DC00);  // the UI file table
      probe.r4.u64 = hash;
      probe.r5.u64 = REX_LOAD_U32(REX_LOAD_U32(kUiManagerPtr) + 0x1D4);  // the scene's UI group
      probe.r6.u64 = 0;
      sub_8226F6E0(probe, base);
    }
    CallGuest(ctx, base, sub_82237018, 0x82C4B018);  // the settings as they are (the hub's call)
    const PPCContext saved = ctx;
    ctx.r3.u64 = REX_LOAD_U32(kUiManagerPtr);
    ctx.r4.u64 = 0x25;
    ctx.r5.u64 = 0;
    ctx.r6.u64 = 0;
    ctx.r7.u64 = 0x25;
    sub_821A9D88(ctx, base);
    g_pause.options = ctx.r3.u32;
    ctx = saved;
    RaiseScreen(ctx, base, g_pause.options, kPauseOptionsDepth);
    return;
  }
  if (g_pause.page == 1 && state == 4 && a) {
    REXLOG_INFO("kc menu: pause EXIT GAME yes");
    if (g_quit) g_quit();
    return;
  }
  __imp__sub_82189F70(ctx, base);
}

REX_HOOK_RAW(sub_82189F70) {
  kc::PauseSystemRows(ctx, base, ctx.r3.u32);
  SystemTab(ctx, base);
  kc::EndMenuRowKeys();
}

namespace kc {
void SetQuitAction(std::function<void()> quit) { g_quit = std::move(quit); }
void RequestQuit() {
  if (g_quit) g_quit();
}

rex::ui::SettingsModel* GetSettingsModel() {
  std::lock_guard<std::mutex> lock(g_settings_mutex);
  return g_settings.get();
}

void SetSettingsModel(std::unique_ptr<rex::ui::SettingsModel> model) {
  std::lock_guard<std::mutex> lock(g_settings_mutex);
  g_settings = std::move(model);
}
}  // namespace kc