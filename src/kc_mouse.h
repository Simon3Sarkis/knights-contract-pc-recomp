// Knights Contract PC port: the mouse and Esc in the game's own menus (kc_mouse.cpp).

#pragma once

#include <cstdint>

namespace rex::ui {
class Window;
}

namespace kc {

// Starts listening to the game window's mouse and keys (call once the window exists).
void AttachMenuMouse(rex::ui::Window* window);

// A menu asked the game's UI input object for a button (the menu hooks call this).
void NoteMenuInputPoll();

// The game polled its menu input in the last 300 ms (a menu, the pause menu or a popup is up). Any thread.
bool MenuInputRecent();
// The pad buttons (XINPUT_GAMEPAD bits) the game was last given, any pad, the menus' mouse / key presses
// included.
uint16_t PadButtons();
// kc_log_menu_input: counts the menu wrappers' calls (false pressed, true repeat).
void CountMenuCall(bool repeat);

}  // namespace kc
