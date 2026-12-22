// Knights Contract PC port: the app. Stage A (1:1) behaviour by default; PC additions each have a
// switch (shader preparation: kc_prepare_shaders; the setup window: kc_setup; PC SETTINGS: kc_pc_menu). Paths resolve next to the
// exe so the build folder looks like a release folder.

#pragma once

#include <filesystem>
#include <functional>
#include <memory>
#include <optional>
#include <cstdlib>
#include <string_view>
#include <string>
#include <vector>

#include <rex/cvar.h>
#include <rex/filesystem.h>
#include <rex/input/active_device.h>  // RECOMPLAUNCHER_PAD
#include <rex/logging.h>
#include <rex/rex_app.h>
#include <rex/runtime.h>
#include <rex/system/interfaces/graphics.h>  // RequestContextReset
#include <rex/ui/overlay/launcher_overlay.h>  // SettingsModel (PC SETTINGS)
#include <rex/ui/windowed_app_context.h>

#include "kc_icon.h"
#include "kc_install.h"
#include "kc_mouse.h"
#include "kc_launcher.h"
#include "kc_menu.h"
#include "kc_pause.h"
#include "kc_shader_prep.h"
#include "kc_wide.h"

REXCVAR_DECLARE(bool, kc_check_setup);
REXCVAR_DECLARE(bool, kc_pc_menu);
REXCVAR_DECLARE(bool, kc_offer_frame_rate);

class KnightsContractApp : public rex::ReXApp {
 public:
  using rex::ReXApp::ReXApp;

  static std::unique_ptr<rex::ui::WindowedApp> Create(rex::ui::WindowedAppContext& ctx) {
    return std::unique_ptr<KnightsContractApp>(
        new KnightsContractApp(ctx, "knightscontract", knightscontract_PPCImageConfig));
  }

  // Installed copies keep everything in their folder (portable.txt, written by the setup): saves in
  // userdata\, shaders in userdata\cache\. An explicitly set user_data_root / cache_root (test runs
  // pass their own) wins. The player's settings (PC SETTINGS: knightscontract.user.toml beside the exe)
  // on top of the shipped knightscontract.toml; scripted runs (tests) leave them out so they stay
  // reproducible. Command-line values still win. The game: game_data_root, else game\ next to the exe,
  // else a disc image next to the exe (kc_launcher.cpp). No playable game (the first start): the setup
  // window (kc_install.cpp) before the game's window; closed, or the installed copy started in this
  // one's place, this process ends here.
  // Started by RecompLauncher (packaging/recomplauncher.json; nothing changes without its variables):
  // RECOMPLAUNCHER_DATA holds the saves, its cache\ the shaders (it wins over portable.txt);
  // RECOMPLAUNCHER_MODE=bigpicture starts full screen; RECOMPLAUNCHER_PAD sets the first prompts
  // (OnPostSetup); with RECOMPLAUNCHER set the setup window installs in place (kc_install.cpp).
  void OnConfigurePaths(rex::PathConfig& paths) override {
    const auto exe_dir = rex::filesystem::GetExecutableFolder();
    std::error_code ec;
    if (std::filesystem::exists(exe_dir / "portable.txt", ec)) {
      if (!rex::cvar::HasNonDefaultValue("user_data_root")) paths.user_data_root = exe_dir / "userdata";
      if (!rex::cvar::HasNonDefaultValue("cache_root")) paths.cache_root = paths.user_data_root / "cache";
    }
    if (const std::filesystem::path data_dir = DataFolder(); !data_dir.empty()) {
      if (!rex::cvar::HasNonDefaultValue("user_data_root")) paths.user_data_root = data_dir;
      if (!rex::cvar::HasNonDefaultValue("cache_root")) paths.cache_root = data_dir / "cache";
      // Logs too (and the settings file, UserSettingsPath): nothing beside the program, which an update
      // replaces and which a Linux AppImage keeps in usr/bin (RecompLauncher's "Where your game writes").
      paths.log_root = data_dir / "logs";
    }
    if (!IsScriptedRun()) {
      paths.config_path = UserSettingsPath();
      rex::cvar::LoadConfig(paths.config_path);
    }
    if (const char* mode = std::getenv("RECOMPLAUNCHER_MODE");
        mode && std::string_view(mode) == "bigpicture" && !kc::CommandLineMentions("fullscreen")) {
      rex::cvar::SetFlagByName("fullscreen", "true");
    }
    resolution_note_ = kc::MatchDisplayResolution(UserSettingsPath(), IsScriptedRun());
    // Scripted runs (tests) drive the pad themselves: no keyboard / mouse device and no captured mouse
    // unless the command line asks for it (--mnk_mode=true).
    if (IsScriptedRun() && !kc::CommandLineMentions("mnk_mode")) {
      rex::cvar::SetFlagByName("mnk_mode", "false");
    }
    paths.game_data_root = kc::FindGame(exe_dir);
    if (!kc::RunSetup(exe_dir, IsScriptedRun(), &paths.game_data_root, paths.cache_root)) std::exit(0);
  }

  // Just the game's name: no version, build or other numbers (the owner's ask).
  std::string GetWindowTitle() const override { return "Knights Contract"; }

  // No window before the game (the owner's ask: the settings live in PC SETTINGS). The game check is
  // logged, so a report says which game it ran from.
  std::optional<rex::PathConfig> OnFinalizePaths(
      const rex::PathConfig& defaults, std::function<void(rex::PathConfig)> resume) override {
    (void)resume;
    const auto check = kc::CheckGame(defaults.game_data_root);
    REXLOG_INFO("Setup: game {} - {}", rex::path_to_utf8(defaults.game_data_root), check.message);
    if (!resolution_note_.empty()) {
      const bool applied = kc::ApplyDisplayResolution();
      REXLOG_INFO("Setup: {}{}; draw_resolution_scale {}x{}", resolution_note_, applied ? " (applied)" : "",
                  rex::cvar::Query<int32_t>("draw_resolution_scale_x"),
                  rex::cvar::Query<int32_t>("draw_resolution_scale_y"));
    }
    if (REXCVAR_GET(kc_check_setup)) {
      std::exit(check.ok ? 0 : 2);  // the check only (tests, support): no window, no game
    }
    return defaults;
  }

  // The icon made from the game's files (the setup's shader run writes it) on the window and taskbar.
  void OnPostSetup() override {
    // RecompLauncher's controller (xbox / playstation): the prompts start as that pad's; the first key
    // press or mouse use switches them as always (kc_prompts auto, input_prompts auto).
    if (const char* pad = std::getenv("RECOMPLAUNCHER_PAD"); pad && *pad) {
      const std::string_view p(pad);
      if (p == "playstation") rex::input::NoteInputUsed(rex::input::InputFamily::kPlayStation);
      else if (p == "xbox") rex::input::NoteInputUsed(rex::input::InputFamily::kXbox);
    }
    // Wide pictures (kc_wide.cpp): the GPU's settings exist once the graphics system is up; a wide picture
    // rebuilds the GPU context once, before the first frame, for its X render scale.
    if (kc::ApplyWideScreenSettings() && runtime() && runtime()->graphics_system()) {
      runtime()->graphics_system()->RequestContextReset();
    }
    // Real frames only (owner, 2026-12-21): an old settings file can't bring the made-up in-between frames back.
    rex::cvar::SetFlagByName("frame_interpolation", "false");
    // In every log: tests on the Steam Deck must run with vibration off (tools/deck/run_native.sh).
    REXLOG_INFO("Controller vibration: {}", rex::cvar::Query<bool>("hid_rumble_enabled") ? "on" : "off");
    if (auto* w = window()) {
      kc::ApplyGameIcon(w->GetNativeWindowHandle());
      kc::AttachMenuMouse(w, [this](float& x, float& y, float& width, float& height) {
        auto* graphics = runtime() ? runtime()->graphics_system() : nullptr;
        auto* presenter = graphics ? graphics->presenter() : nullptr;
        if (!presenter) return false;
        const auto rect = presenter->GetLastGuestOutputPaintRect();
        x = float(rect.x), y = float(rect.y), width = float(rect.width), height = float(rect.height);
        return rect.width && rect.height;
      });
    }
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

  // The settings behind the game's PC SETTINGS pages (kc_pc_menu, kc_menu.cpp): the SDK's, read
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
      // Picture shape: 16:9 as the console, or wider (kc_wide.cpp). No 16:10 / 4:3 choice: those keep 16:9 with bars.
      config.aspect_values = {"16:9", "auto", "21:9", "32:9"};
      config.aspect_label = "Picture shape";
      // Real frame rates, all of them the game's own frames (kc_frame_rate, kc_frame_rate.cpp). Applies at once.
      if (REXCVAR_GET(kc_offer_frame_rate)) {
        rex::ui::SettingsModel::Config::GameRow row;
        row.key = "kc_frame_rate";
        row.page = "Performance";
        row.label = "Frame rate";
        row.help = "30 FPS as on the console, or more. The game keeps its speed; cutscenes keep their own 30.";
        row.cvar = "kc_frame_rate";
        row.values = {"30", "60", "90", "120", "-1", "0"};
        row.labels = {"30 FPS", "60 FPS", "90 FPS", "120 FPS", "Display rate", "Unlocked"};
        row.restart = false;
        config.game_rows.push_back(std::move(row));
      }
      // A new render scale applies at once: the GPU's host state is rebuilt after the frame
      // (IGraphicsSystem::RequestContextReset; the game's own 1280x720 mode is the only one).
      config.reset_gpu_context = [this]() {
        auto* gpu = runtime() ? runtime()->graphics_system() : nullptr;
        return gpu && gpu->RequestContextReset();
      };
      // A new picture shape applies at once: the wide-picture settings, then (when the X render scale
      // changes) the GPU state rebuilt as for the render scale.
      config.apply_aspect_ratio = [this]() {
        const std::string factor = rex::cvar::GetFlagByName("draw_resolution_scale_x_factor");
        kc::ApplyWideScreenSettings();
        auto* gpu = runtime() ? runtime()->graphics_system() : nullptr;
        if (gpu && rex::cvar::GetFlagByName("draw_resolution_scale_x_factor") != factor) gpu->RequestContextReset();
      };
      kc::SetSettingsModel(std::make_unique<rex::ui::SettingsModel>(window(), std::move(config)));
      MakePauseMenu();
    });
  }

  // The port's own pause menu (kc_pause_menu, kc_pause.cpp), with the settings above as its PC Settings.
  void MakePauseMenu() {
    kc::PauseMenuSetup setup;
    setup.drawer = imgui_drawer();
    setup.window = window();
    setup.settings = kc::GetSettingsModel();
    if (!IsScriptedRun()) setup.settings_path = UserSettingsPath();
    setup.defaults_path = rex::filesystem::GetExecutableFolder() / "knightscontract.toml";
#if KC_HAS_PAUSE_MENU
    setup.connect = [this](rex::ui::PauseMenuConfig& config) { ConnectPauseMenu(config); };
#endif
    kc::CreatePauseMenu(std::move(setup));
  }

  // Before the drawer and the window go.
  void OnShutdown() override { kc::DestroyPauseMenu(); }

 private:
  static bool IsScriptedRun() { return !rex::cvar::Query<std::string>("input_script").empty(); }
  // One folder for everything the game writes (saves, settings, shaders, logs), when one is given:
  // RecompLauncher's RECOMPLAUNCHER_DATA, else KNIGHTSCONTRACT_DATA (the Linux AppImage's AppRun sets it
  // to ~/.local/share/knightscontract when the image runs on its own, mounted read-only). Empty = none.
  static std::filesystem::path DataFolder() {
    for (const char* name : {"RECOMPLAUNCHER_DATA", "KNIGHTSCONTRACT_DATA"}) {
      if (const char* data = std::getenv(name); data && *data) return std::filesystem::u8path(data);
    }
    return {};
  }
  // Beside the program; with a data folder (RecompLauncher's: recomplauncher.json `config`), there.
  static std::filesystem::path UserSettingsPath() {
    if (const std::filesystem::path data = DataFolder(); !data.empty()) return data / "knightscontract.user.toml";
    return rex::filesystem::GetExecutableFolder() / "knightscontract.user.toml";
  }

  std::string resolution_note_;  // MatchDisplayResolution's result, logged once logging is open
};
