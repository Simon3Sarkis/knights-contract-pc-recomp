// Knights Contract PC port: the app. Stage A (1:1) behaviour by default; PC additions each have a
// switch (shader preparation: kc_prepare_shaders). Paths resolve next to the exe so the build folder looks like a release folder.

#pragma once

#include <filesystem>
#include <memory>

#include <rex/cvar.h>
#include <rex/filesystem.h>
#include <rex/rex_app.h>
#include <rex/ui/windowed_app_context.h>

#include "kc_shader_prep.h"

class KnightsContractApp : public rex::ReXApp {
 public:
  using rex::ReXApp::ReXApp;

  static std::unique_ptr<rex::ui::WindowedApp> Create(rex::ui::WindowedAppContext& ctx) {
    return std::unique_ptr<KnightsContractApp>(
        new KnightsContractApp(ctx, "knightscontract", knightscontract_PPCImageConfig));
  }

  // A relative game folder resolves next to the exe, not the working directory; an explicit
  // --game_data_root still wins.
  void OnConfigurePaths(rex::PathConfig& paths) override {
    const auto exe_dir = rex::filesystem::GetExecutableFolder();
    if (!rex::cvar::HasNonDefaultValue("game_data_root") && std::filesystem::exists(exe_dir / "game")) {
      paths.game_data_root = exe_dir / "game";
    }
  }

  // Runtime built, XEX loaded, game not started yet: put the game's shaders and the recorded
  // pipelines in the shader cache, so the SDK builds them before the first frame
  // (kc_prepare_shaders, kc_shader_prep.cpp).
  void OnPreLaunchModule() override { kc::PrepareShaders(runtime()); }
};
