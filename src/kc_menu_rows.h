// Knights Contract PC port: the mouse on the game's menu rows (kc_menu_rows.cpp).

#pragma once

#include <cstdint>
#include <string>

struct PPCContext;

namespace kc {

// --- From the window's mouse (kc_mouse.cpp). Menu coordinates: the menus' own 1280 x 720 stage. ---
void NotePointer(float x, float y);
void NoteMenuClick(float x, float y);
// A screen whose rows are known is on top: a left click belongs to its rows, it is not a plain A.
bool MenuRowsUp();
// The options' first page is on top: only START closes it, so the right mouse button and Esc give that there.
bool MenuBackIsStart();

// --- Game thread --------------------------------------------------------------------------------------
// Every game frame (sub_8231CDF8): the Yes / No box and the continue screen.
void MenuRowsTick(PPCContext& ctx, uint8_t* base);
// The title screen's update, after the game's own.
void TitleRows(PPCContext& ctx, uint8_t* base, uint32_t task);
// Before the options screen's update. pc_page: a PC SETTINGS page is shown, with pc_rows settings.
void OptionRows(PPCContext& ctx, uint8_t* base, uint32_t task, bool pc_page, int pc_rows);
// Before the pause menu's SYSTEM tab.
void PauseSystemRows(PPCContext& ctx, uint8_t* base, uint32_t task);
// A text the game sets in a movie: tells the Yes / No box and the continue screen by their fields.
void NoteMovieText(uint32_t movie, const std::string& field);
// The keys the mouse gives the screen being updated now (UI input bits), for sub_821B2BB8 / sub_821B2C28.
uint32_t MenuRowKeys(bool pressed);
// After the update of a screen that OptionRows / PauseSystemRows gave keys to.
void EndMenuRowKeys();

}  // namespace kc
