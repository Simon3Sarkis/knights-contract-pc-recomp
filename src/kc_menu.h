// Knights Contract PC port: PC SETTINGS and EXIT GAME in the game's own menus (kc_menu.cpp).

#pragma once

#include <functional>
#include <memory>

namespace rex::ui {
class SettingsModel;
}

namespace kc {

// The settings the PC SETTINGS pages show and change (the launcher's, as rows). Made by the app on
// the UI thread once the window exists; used from the game's thread.
void SetSettingsModel(std::unique_ptr<rex::ui::SettingsModel> model);
rex::ui::SettingsModel* GetSettingsModel();

// EXIT GAME's Yes: closes the game as the window's close button does. Called on the game's thread.
void SetQuitAction(std::function<void()> quit);
// Does it: any thread.
void RequestQuit();

}  // namespace kc
