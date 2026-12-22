// Knights Contract PC port: the port's own pause menu in place of the game's (kc_pause.cpp).
// The menu itself is the SDK's (rex/ui/overlay/pause_menu.h). Until the SDK has it, everything here
// stands aside and the game's own pause menu stays, with its PC SETTINGS page (kc_menu.cpp).

#pragma once

#include <cstdint>
#include <filesystem>
#include <functional>

#if __has_include(<rex/ui/overlay/pause_menu.h>)
#define KC_HAS_PAUSE_MENU 1
#else
#define KC_HAS_PAUSE_MENU 0
#endif

struct PPCContext;

namespace rex::ui {
class ImGuiDrawer;
class SettingsModel;
class Window;
struct PauseMenuConfig;
}  // namespace rex::ui

namespace kc {

struct PauseMenuSetup {
  rex::ui::ImGuiDrawer* drawer = nullptr;
  rex::ui::Window* window = nullptr;
  rex::ui::SettingsModel* settings = nullptr;  // outlives the menu
  std::filesystem::path settings_path;         // the player's settings file, empty = nothing is saved
  std::filesystem::path defaults_path;         // the settings the port ships with
  std::function<void(rex::ui::PauseMenuConfig&)> connect;  // ReXApp::ConnectPauseMenu
};
// UI thread, once the window, the drawer and the settings exist. Does nothing without the SDK's menu.
void CreatePauseMenu(PauseMenuSetup setup);
// UI thread, before the drawer and the settings go.
void DestroyPauseMenu();

// The port's menu is up, so nothing may act on input meant for the game's menus. Any thread.
bool PauseMenuUp();

// --- Game thread --------------------------------------------------------------------------------------
// Every game frame, paused or not (kc_probe.cpp, sub_8231CDF8).
void PauseTick();
// The pause menu's update (sub_821886B0). True: done for this frame, the game's own must not run.
bool PauseUpdate(PPCContext& ctx, uint8_t* base);
// The buttons the game's menus read: on the Map and Record pages, without the way to the SYSTEM tab.
uint32_t PauseKeys(uint32_t mask, uint8_t* base);

}  // namespace kc
