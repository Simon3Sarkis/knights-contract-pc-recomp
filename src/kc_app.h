// Knights Contract PC port: the app. Stage A (1:1) behaviour by default; PC additions each have a
// switch (shader preparation: kc_prepare_shaders; the launcher: launcher). Paths resolve next to the
// exe so the build folder looks like a release folder.

#pragma once

#include <filesystem>
#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <vector>

#include <rex/cvar.h>
#include <rex/filesystem.h>
#include <rex/logging.h>
#include <rex/rex_app.h>
#include <rex/ui/overlay/launcher_overlay.h>
#include <rex/ui/windowed_app_context.h>

#include "kc_icon.h"
#include "kc_launcher.h"
#include "kc_menu.h"
#include "kc_shader_prep.h"

REXCVAR_DECLARE(bool, launcher);
REXCVAR_DECLARE(bool, kc_check_setup);
REXCVAR_DECLARE(bool, kc_pc_menu);

class KnightsContractApp : public rex::ReXApp {
 public:
  using rex::ReXApp::ReXApp;

  static std::unique_ptr<rex::ui::WindowedApp> Create(rex::ui::WindowedAppContext& ctx) {
    return std::unique_ptr<KnightsContractApp>(
        new KnightsContractApp(ctx, "knightscontract", knightscontract_PPCImageConfig));
  }

  // The player's settings (knightscontract.user.toml beside the exe) on top of the shipped
  // knightscontract.toml; the launcher saves the game location there. Scripted runs (tests) leave them
  // out so they stay reproducible. Command-line values still win. The game: game_data_root, else game\
  // next to the exe, else a disc image next to the exe (kc_launcher.cpp).
  void OnConfigurePaths(rex::PathConfig& paths) override {
    const auto exe_dir = rex::filesystem::GetExecutableFolder();
    if (!IsScriptedRun()) {
      paths.config_path = UserSettingsPath();
      rex::cvar::LoadConfig(paths.config_path);
    }
    paths.game_data_root = kc::FindGame(exe_dir);
  }

  // The launcher: shown at the first start (no shader cache yet: the player can prepare the shaders
  // there), while there is no playable game, or always with launcher = true. Later starts go straight
  // to the game. Scripted runs never show it.
  std::optional<rex::PathConfig> OnFinalizePaths(
      const rex::PathConfig& defaults, std::function<void(rex::PathConfig)> resume) override {
    const auto check = kc::CheckGame(defaults.game_data_root);
    // In every log, so a report says which game it ran from.
    REXLOG_INFO("Setup: game {} - {}", rex::path_to_utf8(defaults.game_data_root), check.message);
    if (REXCVAR_GET(kc_check_setup)) {
      std::exit(check.ok ? 0 : 2);  // the check only (tests, support): no window, no game
    }
    std::error_code ec;
    const bool first_start = !std::filesystem::exists(
        defaults.cache_root / "shaders" / "shareable" / "4E4D0821.xsh", ec);
    if (IsScriptedRun() || (check.ok && !first_start && !REXCVAR_GET(launcher)) || !imgui_drawer()) {
      return defaults;
    }
    // The icon saved at an earlier start (made from the game), before the game is loaded.
    if (auto ico = kc::ReadIconFile(rex::filesystem::GetExecutableFolder() / "knightscontract.ico");
        !ico.empty()) {
      window()->SetIcon(ico.data(), ico.size());
    }
    rex::ui::LauncherDialog::Options options;
    options.title = "Knights Contract";
    options.subtitle = "PC port  |  work in progress";
    options.game_path = defaults.game_data_root;
    options.settings_path = UserSettingsPath();
    options.defaults_path = rex::filesystem::GetExecutableFolder() / "knightscontract.toml";
    if (!REXCVAR_GET(kc_pc_menu)) options.game_menus_note.clear();  // the game's menus as the console's
    options.picker_hint =
        "Select your Knights Contract disc image (.iso), read as it is, or an extracted game folder.";
    // "Build shaders now": this program again, without a window, on the same folders.
    options.build_shaders_args = [defaults](const std::filesystem::path& game) {
      return std::vector<std::string>{"--build_shaders=true", "--launcher=false",
                                      "--game_data_root=" + rex::path_to_utf8(game),
                                      "--user_data_root=" + rex::path_to_utf8(defaults.user_data_root),
                                      "--cache_root=" + rex::path_to_utf8(defaults.cache_root)};
    };
    auto play = [this, defaults, resume](const std::filesystem::path& game) {
      rex::PathConfig paths = defaults;
      paths.game_data_root = game;
      // After the launcher's last frame: the runtime starts outside the UI drawer.
      app_context().CallInUIThreadDeferred([this, paths, resume]() {
        launcher_.reset();
        resume(paths);
      });
    };
    auto quit = [this]() {
      app_context().CallInUIThreadDeferred([this]() {
        launcher_.reset();
        app_context().QuitFromUIThread();
      });
    };
    launcher_ = std::make_unique<rex::ui::LauncherDialog>(imgui_drawer(), window(), std::move(options),
                                                          kc::CheckGame, std::move(play),
                                                          std::move(quit));
    return std::nullopt;
  }

  // Runtime built, XEX loaded, game not started yet: put the game's shaders and the recorded
  // pipelines in the shader cache, so the SDK builds them before the first frame
  // (kc_prepare_shaders, kc_shader_prep.cpp).
  void OnPreLaunchModule() override { kc::PrepareShaders(runtime()); }

  // The program's icon from the player's own game: its dashboard tile (kc_icon.cpp), for the window
  // and, as knightscontract.ico beside the exe, for shortcuts. No art ships with the port.
  void OnPostLoadXexImage() override {
    MakeSettingsModel();
    auto ico = kc::MakeGameIcon(runtime());
    if (ico.empty()) return;
    if (!IsScriptedRun()) {
      kc::SaveIcon(ico, rex::filesystem::GetExecutableFolder() / "knightscontract.ico");
    }
    app_context().CallInUIThreadDeferred([this, ico = std::move(ico)]() {
      if (auto* w = window()) w->SetIcon(ico.data(), ico.size());
    });
  }

  // The settings behind the game's PC SETTINGS pages (kc_pc_menu, kc_menu.cpp): the launcher's, read
  // from the cvars. Scripted runs change them but never save them.
  void MakeSettingsModel() {
    if (!REXCVAR_GET(kc_pc_menu)) return;
    kc::SetQuitAction([this]() {
      app_context().CallInUIThreadDeferred([this]() {
        if (auto* w = window()) w->RequestClose();
      });
    });
    app_context().CallInUIThreadDeferred([this]() {
      rex::ui::SettingsModel::Config config;
      if (!IsScriptedRun()) config.settings_path = UserSettingsPath();
      config.defaults_path = rex::filesystem::GetExecutableFolder() / "knightscontract.toml";
      config.in_game = true;
      kc::SetSettingsModel(std::make_unique<rex::ui::SettingsModel>(window(), std::move(config)));
    });
  }

 private:
  static bool IsScriptedRun() { return !rex::cvar::Query<std::string>("input_script").empty(); }
  static std::filesystem::path UserSettingsPath() {
    return rex::filesystem::GetExecutableFolder() / "knightscontract.user.toml";
  }

  std::unique_ptr<rex::ui::LauncherDialog> launcher_;
};
