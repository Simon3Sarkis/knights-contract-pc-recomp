// Knights Contract PC port: the mouse and Esc in the game's own menus (kc_mouse.cpp).

#pragma once

#include <cstdint>
#include <functional>

namespace rex::ui {
class Window;
}

namespace kc {

// The game's picture in the window (pixels, as the mouse events'). False while there is none.
using PictureRect = std::function<bool(float& x, float& y, float& width, float& height)>;
// Starts listening to the game window's mouse and keys (call once the window exists).
void AttachMenuMouse(rex::ui::Window* window, PictureRect picture);

// One press for the menus through the pad state (XINPUT_GAMEPAD bits), after those already waiting.
void QueueMenuPress(uint16_t buttons);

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
