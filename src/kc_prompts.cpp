// Knights Contract PC port: keyboard / mouse button prompts (Stage B, owner's round 3).
//
// The game writes buttons in its texts as tokens ([B0] = X ... [B14], 311 uses in fs_text_us.msg: combo
// list, controls, tutorials, menu footers) and its text replacer (sub_821A86E8) swaps them for pictures
// of the pad's buttons: "replace_text_after_NNNN" in its message table holds
// [[img src="common_button_[Hard_12]_sb_X" ...]] for [B0], and so on (dump: kc_dump_replace_texts). The
// menu footers' [BD] Confirm / [BC] Back use two fixed strings in the program instead (0x820E73E0 the A
// picture, 0x820E7438 the B picture, 79 bytes each, given to sub_821A8540 with the token).
//
// While keyboard prompts show, those lookups get the key bound to that button instead, written as the
// game's other highlighted words are (its own text and colour tags: no picture, no art shipped):
// [B0] -> "[LMB]" in the game's amber #f9b94f. The keys come from the keybind_* settings, so a rebound key
// shows as bound. Which set shows: kc_prompts = auto (the SDK input layer's last-used device,
// rex::input::PromptFamily(): a key / click / mouse move, or a real pad; input_prompts pins one), keyboard,
// or pad (the console's pictures). An Xbox or Steam pad gets the console's pictures; a PlayStation or
// Nintendo pad gets its own button names in the same amber ([Cross], [Circle]; a Switch pad its letters by
// position, or by label with hid_nintendo_button_labels, and L / R / ZL / ZR / - / +). A text the game
// built earlier keeps its set until the game builds it again (next time that screen opens).

#include "kc_prompts.h"

#include <atomic>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <map>
#include <mutex>
#include <string>

#include <rex/cvar.h>
#include <rex/input/active_device.h>
#include <rex/logging.h>
#include <rex/system/kernel_state.h>
#include <rex/system/xmemory.h>

REXCVAR_DEFINE_STRING(kc_prompts, "auto", "Knights Contract",
                      "Button prompts in the game's texts: auto (the last device used), keyboard (the bound "
                      "keys, as text in the game's colours) or pad (the console's pictures)");
REXCVAR_DECLARE(bool, mnk_mode);
REXCVAR_DECLARE(bool, mnk_mouse);
REXCVAR_DECLARE(bool, kc_menu_mouse);
REXCVAR_DECLARE(bool, hid_nintendo_button_labels);

namespace kc {
namespace {

std::atomic<bool> g_keyboard_last{true};  // KC's own guess, for the log only (the SDK layer decides)

// The prompt sets: the console's pictures, the bound keys, a PlayStation pad's names, a Nintendo pad's.
enum Set { kPictures = 0, kKeys = 1, kPlayStation = 2, kNintendo = 3 };

Set PromptSet() {
  const std::string mode = REXCVAR_GET(kc_prompts);
  if (mode == "pad") return kPictures;
  if (mode == "keyboard") return REXCVAR_GET(mnk_mode) ? kKeys : kPictures;
  switch (rex::input::PromptFamily()) {
    case rex::input::InputFamily::kKeyboardMouse: return REXCVAR_GET(mnk_mode) ? kKeys : kPictures;
    case rex::input::InputFamily::kPlayStation: return kPlayStation;
    case rex::input::InputFamily::kNintendo: return kNintendo;
    default: return kPictures;
  }
}

bool KeyboardPrompts() { return PromptSet() == kKeys; }

// The first key of a bind ("LMB,J" -> "LMB") as the player reads it.
std::string KeyName(const std::string& bind) {
  std::string key = bind.substr(0, bind.find(','));
  while (!key.empty() && key.front() == ' ') key.erase(key.begin());
  while (!key.empty() && key.back() == ' ') key.pop_back();
  static const std::map<std::string, std::string> kNames = {
      {"LMB", "Left Click"}, {"RMB", "Right Click"}, {"MMB", "Middle Click"}, {"Escape", "Esc"},
      {"Return", "Enter"},   {"Control", "Ctrl"},    {"Backtick", "`"},       {"Semicolon", ";"},
      {"Quote", "'"},        {"Comma", ","},         {"Period", "."},         {"Slash", "/"},
      {"Backslash", "\\"},   {"LBracket", "("},      {"RBracket", ")"},       {"Minus", "-"},
      {"Plus", "="}};
  const auto it = kNames.find(key);
  return it != kNames.end() ? it->second : key;
}

std::string Bind(const char* cvar) { return KeyName(rex::cvar::Query<std::string>(cvar)); }

// Four direction binds as one label: "WASD" when they are single letters, else "Up/Left/Down/Right".
std::string Directions(const char* up, const char* left, const char* down, const char* right) {
  const std::string u = Bind(up), l = Bind(left), d = Bind(down), r = Bind(right);
  if (u.size() == 1 && l.size() == 1 && d.size() == 1 && r.size() == 1) return u + l + d + r;
  if (u == "Up" && l == "Left" && d == "Down" && r == "Right") return "Arrow Keys";
  return u + "/" + l + "/" + d + "/" + r;
}

// The label for token [Bn], or "" for tokens that aren't buttons.
std::string TokenKey(int n) {
  const std::string move = Directions("keybind_lstick_up", "keybind_lstick_left", "keybind_lstick_down",
                                      "keybind_lstick_right");
  const std::string look = REXCVAR_GET(mnk_mouse)
                               ? std::string("Mouse")
                               : Directions("keybind_rstick_up", "keybind_rstick_left", "keybind_rstick_down",
                                            "keybind_rstick_right");
  switch (n) {
    case 0: return Bind("keybind_x");
    case 1: return Bind("keybind_y");
    case 2: return Bind("keybind_a");
    case 3: return Bind("keybind_b");
    case 4: return Bind("keybind_left_shoulder");
    case 5: return Bind("keybind_left_trigger");
    case 6: return Bind("keybind_right_shoulder");
    case 7: return Bind("keybind_right_trigger");
    case 8: return Bind("keybind_back");
    case 9: return Bind("keybind_start");
    case 10: case 13: return move;   // left stick
    case 11: case 14: return look;   // right stick
    case 12: return move;            // the menus' cursor (D-pad or left stick)
    default: return {};
  }
}

std::string KeyText(const std::string& key) { return "<font color=\"#f9b94f\">[" + key + "]</font>"; }

// A PlayStation / Nintendo pad's name for token [Bn] (n as in TokenKey), or "".
std::string PadName(Set set, int n) {
  if (set == kPlayStation) {
    static const char* kNames[] = {"Square", "Triangle", "Cross", "Circle", "L1", "L2", "R1", "R2",
                                   "Create", "Options", "Left Stick", "Right Stick", "D-Pad", "Left Stick",
                                   "Right Stick"};
    return n >= 0 && n < 15 ? kNames[n] : "";
  }
  if (set == kNintendo) {
    // By position (default) the game's A is the bottom button, which a Switch pad labels B, and so on.
    const bool labels = REXCVAR_GET(hid_nintendo_button_labels);
    static const char* kPosition[] = {"Y", "X", "B", "A"};
    static const char* kLabel[] = {"X", "Y", "A", "B"};
    static const char* kRest[] = {"L", "ZL", "R", "ZR", "-", "+", "Left Stick", "Right Stick", "D-Pad",
                                  "Left Stick", "Right Stick"};
    if (n >= 0 && n < 4) return labels ? kLabel[n] : kPosition[n];
    return n >= 4 && n < 15 ? kRest[n - 4] : "";
  }
  return {};
}

// The label of token [Bn] in a text set (keys or pad names).
std::string SetKey(Set set, int n) { return set == kKeys ? TokenKey(n) : PadName(set, n); }

std::mutex g_mutex;
std::map<std::string, uint32_t> g_guest_texts;  // one guest copy per distinct text, kept for the run

uint32_t GuestText(const std::string& text) {
  std::lock_guard lock(g_mutex);
  auto it = g_guest_texts.find(text);
  if (it != g_guest_texts.end()) return it->second;
  auto* memory = rex::system::kernel_memory();
  const uint32_t p = memory->SystemHeapAlloc(uint32_t(text.size() + 1));
  std::memcpy(memory->TranslateVirtual(p), text.c_str(), text.size() + 1);
  g_guest_texts.emplace(text, p);
  return p;
}

// The menu footers' fixed Confirm / Back pictures, rewritten in place when the set changes.
constexpr uint32_t kFixedA = 0x820E73E0, kFixedB = 0x820E7438, kFixedRoom = 79;
char g_fixed_a[kFixedRoom + 1], g_fixed_b[kFixedRoom + 1];  // the game's own, kept at the first change
int g_fixed_set = -1;  // -1 untouched, else the Set written; 99 = not the expected strings

void WriteFixed(uint32_t address, const char* text) {
  char buffer[kFixedRoom + 1] = {};
  std::strncpy(buffer, text, kFixedRoom);
  std::memcpy(rex::system::kernel_memory()->TranslateVirtual(address), buffer, kFixedRoom);
}

void UpdateFixed(Set set) {
  std::lock_guard lock(g_mutex);
  if (g_fixed_set == int(set)) return;
  auto* memory = rex::system::kernel_memory();
  if (g_fixed_set < 0) {
    std::memcpy(g_fixed_a, memory->TranslateVirtual(kFixedA), kFixedRoom);
    std::memcpy(g_fixed_b, memory->TranslateVirtual(kFixedB), kFixedRoom);
    if (std::strncmp(g_fixed_a, "[[img src=\"common_button_", 25) != 0 ||
        std::strncmp(g_fixed_b, "[[img src=\"common_button_", 25) != 0) {
      g_fixed_set = 99;  // not the strings this was made for: leave them alone
      REXLOG_WARN("kc prompts: the fixed Confirm / Back pictures aren't where expected; left as they are");
      return;
    }
  }
  if (g_fixed_set == 99) return;
  if (set == kKeys) {
    const std::string confirm = KeyText(Bind("keybind_a"));
    const std::string back = KeyText(REXCVAR_GET(kc_menu_mouse) ? std::string("Esc") : Bind("keybind_b"));
    WriteFixed(kFixedA, confirm.c_str());
    WriteFixed(kFixedB, back.c_str());
  } else if (set != kPictures) {
    WriteFixed(kFixedA, KeyText(PadName(set, 2)).c_str());
    WriteFixed(kFixedB, KeyText(PadName(set, 3)).c_str());
  } else {
    WriteFixed(kFixedA, g_fixed_a);
    WriteFixed(kFixedB, g_fixed_b);
  }
  g_fixed_set = int(set);
}

}  // namespace

void NoteInputDevice(bool keyboard) {
  if (g_keyboard_last.exchange(keyboard, std::memory_order_relaxed) != keyboard) {
    REXLOG_INFO("kc prompts: last input {}", keyboard ? "keyboard / mouse" : "pad");
  }
}

bool KeyboardPromptsShown() { return KeyboardPrompts(); }

bool TextPromptsShown() { return PromptSet() != kPictures; }

std::string MenuButtonPrompt(int token, std::string_view key) {
  const Set set = PromptSet();
  if (set == kKeys) return KeyText(std::string(key));
  if (set != kPictures) return KeyText(PadName(set, token));
  return "[B" + std::to_string(token) + "]";
}

uint32_t PromptMessage(std::string_view id) {
  constexpr std::string_view kAfter = "replace_text_after_";
  if (id.substr(0, kAfter.size()) != kAfter) return 0;
  const Set set = PromptSet();
  UpdateFixed(set);  // the replacer runs now: its fixed strings must match the same set
  if (set == kPictures) return 0;
  const int n = std::atoi(std::string(id.substr(kAfter.size())).c_str());
  const std::string key = SetKey(set, n);
  return key.empty() ? 0 : GuestText(KeyText(key));
}

}  // namespace kc
