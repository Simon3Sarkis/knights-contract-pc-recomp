// Knights Contract PC port: the mouse and Esc in the game's own menus (kc_mouse.cpp).

#pragma once

namespace rex::ui {
class Window;
}

namespace kc {

// Starts listening to the game window's mouse and keys (call once the window exists).
void AttachMenuMouse(rex::ui::Window* window);

// A menu asked the game's UI input object for a button (the menu hooks call this).
void NoteMenuInputPoll();
// kc_log_menu_input: counts the menu wrappers' calls (false pressed, true repeat).
void CountMenuCall(bool repeat);

}  // namespace kc
