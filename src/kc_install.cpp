// Knights Contract PC port: setup, a small install window on the first start, as a PC game's setup
// (Windows).
//
// The owner's ask (2026-12-18): no configuration window before the game; the settings live in PC
// SETTINGS in the game's menus. The first start shows a small window (SDK rex/ui/native_setup.h, taken
// from Forza 3) that asks for the disc image and where to install, checks the disc's game program
// against the one this port is made from (another game or version is refused before anything is
// copied), then: copies the port's files there, extracts the disc into game\, prepares every shader
// (the installed exe once more, headless, with a progress file; it also writes the icon made from the
// game's dashboard tile), makes the Start menu and desktop shortcuts, and ends with Play. setup.txt in
// the install folder marks it done; later starts go straight into the game. The window comes back only
// when a port update needs part of the install redone (kSetupVersion), or when no playable game is
// found. gpu.txt holds the graphics card and driver the shaders were compiled for: when they change, a
// small "Updating shaders" window compiles them again before the game starts, never during play.
//
// Switches: kc_setup (false: never show it), kc_setup_force (tests: show it even with a game),
// kc_gpu_check, the SDK's setup_* test switches (setup_test_choices "iso|folder",
// setup_shortcut_folder, setup_test_snap_dir, setup_test_play).

#include "kc_install.h"

#include <algorithm>
#include <chrono>
#include <cstdio>
#include <cwchar>
#include <cstdlib>
#include <string>
#include <vector>

#include <fmt/format.h>

#include <rex/cvar.h>
#include <rex/filesystem.h>
#include <rex/logging.h>
#include <rex/platform.h>
#include <rex/ui/native_setup.h>

#include "kc_launcher.h"

#if REX_PLATFORM_WIN32
#include <windows.h>
#endif

REXCVAR_DEFINE_BOOL(kc_setup, true, "Knights Contract",
                    "Show the setup window (disc, install location, shortcuts) when no playable game is "
                    "found, and after a port update that has to redo part of the install");
REXCVAR_DEFINE_BOOL(kc_prepare, false, "Knights Contract",
                    "RecompLauncher's setup step (recomplauncher.json prepare): compile the game's shaders "
                    "with no window, print progress lines, then exit (0 = done)");
REXCVAR_DEFINE_BOOL(kc_setup_force, false, "Knights Contract/Debug",
                    "Tests: show the setup window even when a playable game is found");
REXCVAR_DEFINE_BOOL(kc_match_display_resolution, true, "Knights Contract",
                    "Until the player picks an internal resolution in PC SETTINGS: draw at the display's size "
                    "(the smallest multiple of 1280x720 at least as wide as the 16:9 picture on the monitor; "
                    "1440p -> 2x, 4K -> 3x, 1280x800 -> 1x). Off = the shipped knightscontract.toml's value");
REXCVAR_DEFINE_BOOL(kc_gpu_check, true, "Knights Contract",
                    "Installed copies: when the graphics card or driver changed since the shaders were "
                    "compiled (gpu.txt), compile them again in a small window before the game starts");

namespace kc {

namespace fs = std::filesystem;
namespace setup = rex::ui::setup;

#if !REX_PLATFORM_WIN32

bool RunSetup(const fs::path&, bool, fs::path*, const fs::path&) {
  return true;
}
void ApplyGameIcon(void*) {}
std::string MatchDisplayResolution(const fs::path&, bool) { return {}; }
int DisplayScale(uint32_t*, uint32_t*) { return 0; }
bool ApplyDisplayResolution() { return false; }
bool CommandLineMentions(const char* text) {
  // The arguments one after another, each ended by a zero.
  std::string line;
  if (FILE* f = fopen("/proc/self/cmdline", "rb")) {
    char part[4096];
    for (size_t n; (n = fread(part, 1, sizeof(part), f)) > 0;) line.append(part, n);
    fclose(f);
  }
  return line.find(text) != std::string::npos;
}

#else

namespace {

constexpr const char* kGameName = "Knights Contract";
constexpr const char* kExeName = "knightscontract.exe";
constexpr const char* kIconName = "knightscontract.ico";
// Raised when a port update needs part of the install done again (setup.txt holds the last one done).
constexpr int kSetupVersion = 1;
constexpr const char* kMarker = "setup.txt";
constexpr const char* kGpuFile = "gpu.txt";

// config/supported-discs.json
constexpr const char* kDiscName = "Knights Contract (Europe).iso";
constexpr uint64_t kDiscSize = 7838695424ull;
constexpr const char* kDiscSha1 = "CB4142E51E98126EF55DE24DC5D606D90DA46269";

int ReadMarker(const fs::path& dir) {
  int version = 0;
  if (FILE* f = rex::filesystem::OpenFile(dir / kMarker, "rb")) {
    if (fscanf(f, "%d", &version) != 1) version = 0;
    fclose(f);
  }
  return version;
}

std::string WriteMarker(const fs::path& dir) {
  FILE* f = rex::filesystem::OpenFile(dir / kMarker, "wb");
  if (!f) return "Couldn't write setup.txt in the install folder.";
  fprintf(f, "%d\n", kSetupVersion);
  return fclose(f) == 0 ? std::string() : std::string("Couldn't write setup.txt in the install folder.");
}

std::string ReadGpuFile(const fs::path& dir) {
  std::string line;
  if (FILE* f = rex::filesystem::OpenFile(dir / kGpuFile, "rb")) {
    char buffer[512] = {};
    if (fgets(buffer, sizeof(buffer), f)) line = buffer;
    fclose(f);
  }
  while (!line.empty() && (line.back() == '\n' || line.back() == '\r')) line.pop_back();
  return line;
}

// "<done> <total>" from the SDK's shader build progress file (0 0 if none yet).
void ReadProgress(const fs::path& file, uint64_t* done, uint64_t* total) {
  *done = *total = 0;
  if (FILE* f = rex::filesystem::OpenFile(file, "rb")) {
    unsigned long long d = 0, t = 0;
    if (fscanf(f, "%llu %llu", &d, &t) == 2) {
      *done = d;
      *total = t;
    }
    fclose(f);
  }
}

bool IsIso(const fs::path& p) {
  std::string ext = p.extension().string();
  for (auto& c : ext) c = char(tolower(static_cast<unsigned char>(c)));
  return ext == ".iso";
}

// The disc image (.iso) or an extracted game folder, checked by its game program (Default.xex): the
// recompiled code is made from that one file, so another version, region or game is refused. Any dump
// with that program is accepted; one that isn't the recommended dump (another size, or a folder) gets a
// "not tested" note.
setup::DiscCheck CheckDisc(const fs::path& path) {
  std::error_code ec;
  const bool folder = fs::is_directory(path, ec);
  if (!folder && !IsIso(path)) {
    return {false, "Select the game's disc image (.iso) or a folder with its files."};
  }
  const GameCheck check = CheckGame(path);
  if (!check.ok) return {false, check.message};
  if (!folder && fs::file_size(path, ec) == kDiscSize) return {true, check.message};
  return {true,
          std::string("Knights Contract (Europe), version 0.0.0.3: the right game program, but not the "
                      "recommended dump") +
              (folder ? " (an extracted folder)" : "") + ", so not tested. It should work the same.",
          true};
}

// The driver-side step: the installed exe prepares the game's shaders and builds every pipeline
// (headless, the SDK's --build_shaders with a progress file; that run also writes the icon), then the
// graphics card and driver they were built for go to gpu.txt (in gpu_dir: the install folder, or for a
// RecompLauncher copy its shader cache folder, so clearing the cache there redoes this step).
setup::Step ShaderStep(const fs::path& install, const fs::path& gpu_dir,
                       std::vector<std::string> extra_args = {}) {
  return {"Compiling shaders", 2.0, [=](setup::StepContext& ctx) {
            const fs::path exe = install / kExeName;
            const fs::path progress = install / "setup_progress.txt";
            std::error_code ec;
            fs::remove(progress, ec);
            ctx.Detail("Reading the game's shaders");
            std::vector<std::string> args = {"--build_shaders=true",
                                             "--shader_build_progress_file=" + rex::path_to_utf8(progress)};
            args.insert(args.end(), extra_args.begin(), extra_args.end());
            std::string error = setup::RunProgram(
                exe, args,
                install, ctx, [&]() {
                  uint64_t done, total;
                  ReadProgress(progress, &done, &total);
                  if (total) {
                    ctx.Progress(double(done) / double(total));
                    ctx.Detail(fmt::format("{} of {} compiled", done, total));
                  }
                });
            fs::remove(progress, ec);
            if (!error.empty()) return error;
            const std::string gpu = setup::GpuFingerprint();
            fs::create_directories(gpu_dir, ec);
            if (FILE* f = rex::filesystem::OpenFile(gpu_dir / kGpuFile, "wb")) {
              fprintf(f, "%s\n", gpu.c_str());
              fclose(f);
            }
            REXLOG_INFO("Setup: shaders compiled for {}", gpu);
            return std::string();
          }};
}

std::vector<setup::Step> MakeSteps(const setup::Choices& c, const fs::path& exe_dir, bool update_only) {
  const fs::path install = c.install_dir;
  const fs::path exe = install / kExeName;
  std::vector<setup::Step> steps;
  if (!update_only) {
    // Again just before copying: the disc may have changed since it was picked.
    const fs::path disc = c.discs[0];
    steps.push_back({"Checking the disc", 0.05, [=](setup::StepContext& ctx) {
                       ctx.Detail(rex::path_to_utf8(disc.filename()));
                       const auto check = CheckDisc(disc);
                       ctx.Progress(1.0);
                       return check.ok ? std::string() : check.message;
                     }});
    steps.push_back({"Installing the game", 0.2, [=](setup::StepContext& ctx) {
                       std::string error = setup::CopyFolder(
                           exe_dir, install, {"licenses"},
                           {"knightscontract.user.toml", kIconName, kMarker, kGpuFile, "portable.txt",
                            "setup_progress.txt", "*.iso", "*.pdb", "*.ilk", "*.exp", "*.lib", "*.bin",
                            "*.part", "*.ninja", ".ninja_deps", ".ninja_log", "*.cmake", "*.rc", "*.in",
                            "*.pc", "*.log", "CMakeCache.txt", "compile_commands.json"},
                           ctx);
                       if (!error.empty()) return error;
                       std::error_code ec;
                       if (!fs::exists(exe, ec)) {
                         return std::string("The program (knightscontract.exe) isn't in the install folder.");
                       }
                       // Saves, settings, shaders and logs stay in the install folder (one folder to keep
                       // or delete).
                       if (!fs::exists(install / "portable.txt", ec)) {
                         if (FILE* f = rex::filesystem::OpenFile(install / "portable.txt", "wb")) fclose(f);
                       }
                       return std::string();
                     }});
    steps.push_back({"Installing the game", 6.0, [=](setup::StepContext& ctx) {
                       std::error_code ec;
                       if (fs::is_directory(disc, ec)) {
                         return setup::CopyFolder(disc, install / "game", {"*"}, {}, ctx);
                       }
                       return setup::ExtractDiscImage(disc, install / "game", ctx);
                     }});
  }
  steps.push_back(ShaderStep(install, install));
  const bool desktop = c.desktop_shortcut, start_menu = c.start_menu_shortcut;
  steps.push_back({"Creating shortcuts", 0.1, [=](setup::StepContext& ctx) {
                     const fs::path icon = install / kIconName;
                     std::error_code ec;
                     if (!fs::exists(icon, ec)) {
                       REXLOG_WARN("Setup: no icon from the game (the shortcuts keep the program's)");
                     }
                     const std::string lnk = std::string(kGameName) + ".lnk";
                     if (start_menu) {
                       ctx.Detail("Start menu");
                       std::string error =
                           setup::MakeShortcut(setup::StartMenuFolder() / fs::u8path(lnk), exe, icon, kGameName);
                       if (!error.empty()) return error;
                     }
                     if (desktop) {
                       ctx.Detail("Desktop");
                       std::string error =
                           setup::MakeShortcut(setup::DesktopFolder() / fs::u8path(lnk), exe, icon, kGameName);
                       if (!error.empty()) return error;
                     }
                     ctx.Progress(1.0);
                     return WriteMarker(install);
                   }});
  return steps;
}

bool StartInstalled(const fs::path& install) {
  const fs::path exe = install / kExeName;
  std::wstring cmd = L"\"" + exe.wstring() + L"\"";
  STARTUPINFOW si{};
  si.cb = sizeof(si);
  PROCESS_INFORMATION pi{};
  if (!CreateProcessW(exe.c_str(), cmd.data(), nullptr, nullptr, FALSE, 0, nullptr, install.c_str(), &si,
                      &pi)) {
    REXLOG_ERROR("Setup: couldn't start {} ({})", rex::path_to_utf8(exe), GetLastError());
    return false;
  }
  REXLOG_INFO("Setup: started the installed game (pid {})", pi.dwProcessId);
  CloseHandle(pi.hThread);
  CloseHandle(pi.hProcess);
  return true;
}

fs::path FindIsoNextTo(const fs::path& dir) {
  std::error_code ec;
  if (fs::is_regular_file(dir / kDiscName, ec)) return dir / kDiscName;
  for (const auto& entry : fs::directory_iterator(dir, ec)) {
    if (IsIso(entry.path()) && CheckGame(entry.path()).ok) return entry.path();
  }
  return {};
}

// kc_prepare: the step's progress as RecompLauncher reads it, "progress <0-1> <text>" lines on stdout (at
// most two a second), each also logged.
class PrintContext : public setup::StepContext {
 public:
  void Progress(double fraction) override {
    fraction_ = fraction;
    Print(false);
  }
  void Detail(std::string text) override {
    detail_ = std::move(text);
    Print(false);
  }
  bool Cancelled() const override { return false; }
  static void Line(const std::string& line) {
    const std::string text = line + "\n";
    DWORD written = 0;
    HANDLE out = GetStdHandle(STD_OUTPUT_HANDLE);
    if (out && out != INVALID_HANDLE_VALUE) {
      WriteFile(out, text.data(), DWORD(text.size()), &written, nullptr);
    }
    REXLOG_INFO("Prepare: {}", line);
  }
  void Print(bool last) {
    const auto now = std::chrono::steady_clock::now();
    if (!last && now - printed_ < std::chrono::milliseconds(500)) return;
    printed_ = now;
    Line(fmt::format("progress {:.3f} {}", fraction_, detail_.empty() ? "Compiling shaders" : detail_));
  }

 private:
  double fraction_ = 0;
  std::string detail_;
  std::chrono::steady_clock::time_point printed_{};
};

// RecompLauncher's setup step: the game check (a wrong pick goes back to its row), then the shader step
// as the setup window's, with gpu.txt next to the launcher's shader cache.
int RunPrepare(const fs::path& exe_dir, const fs::path& game, const fs::path& cache_root) {
  const GameCheck check = CheckGame(game);
  if (!check.ok) {
    PrintContext::Line("wrong-input game " + check.message);
    return 1;
  }
  PrintContext ctx;
  ctx.Detail("Reading the game's shaders");
  const fs::path gpu_dir = cache_root.empty() ? exe_dir : cache_root;
  const std::string error =
      ShaderStep(exe_dir, gpu_dir, {"--game_data_root=" + rex::path_to_utf8(game)}).run(ctx);
  if (!error.empty()) {
    PrintContext::Line(error);
    return 1;
  }
  PrintContext::Line("progress 1 Shaders compiled for your graphics card");
  return 0;
}

}  // namespace

bool RunSetup(const fs::path& exe_dir, bool scripted, fs::path* game_path, const fs::path& cache_root) {
  if (REXCVAR_GET(kc_prepare)) {
    // Exactly the copy the launcher passes (game_data_root), never one found elsewhere (FindGame's
    // fallbacks): a wrong pick goes back to its row.
    const fs::path given = fs::u8path(rex::cvar::Query<std::string>("game_data_root"));
    const int code = RunPrepare(exe_dir, given, cache_root);
    rex::FlushLogging();
    std::_Exit(code);
  }
  const bool test = !rex::cvar::GetFlagByName("setup_test_choices").empty();
  if (!REXCVAR_GET(kc_setup) || rex::cvar::GetFlagByName("build_shaders") == "true" ||
      rex::cvar::GetFlagByName("kc_check_setup") == "true") {
    return true;
  }
  const bool playable = CheckGame(*game_path).ok;
  const int marker = ReadMarker(exe_dir);
  // RecompLauncher manages this copy (RECOMPLAUNCHER set): installed by the launcher, not by this setup.
  const char* recomp_launcher = std::getenv("RECOMPLAUNCHER");
  const bool in_place = recomp_launcher && *recomp_launcher;
  // An installed copy (scripted runs too): a new graphics card or driver gets its pipelines before play.
  // A RecompLauncher copy too, and on its first start (no gpu.txt next to its cache): without this step
  // the first start prepares every shader before its first frame with nothing on screen (154 s on the
  // Steam Deck, 2 s on the PC: NOTES 42).
  const fs::path gpu_dir = in_place && !cache_root.empty() ? cache_root : exe_dir;
  if (playable && (marker >= kSetupVersion || in_place) && !test && !REXCVAR_GET(kc_setup_force)) {
    if (!REXCVAR_GET(kc_gpu_check)) return true;
    const std::string gpu = setup::GpuFingerprint();
    const std::string saved = ReadGpuFile(gpu_dir);
    if (gpu.empty() || gpu == saved) return true;
    REXLOG_INFO("Setup: graphics card or driver changed ({} -> {}): updating the shaders",
                saved.empty() ? std::string("none saved") : saved, gpu);
    setup::Options update;
    update.game_name = kGameName;
    update.window_title = kGameName;
    update.intro = saved.empty() ? "Compiling the game's shaders for your graphics card (once, before the first start)."
                                 : "Updating shaders for your new graphics driver.";
    update.run_at_once = true;
    update.play_when_done = true;
    update.preset.install_dir = exe_dir;
    update.art = ReadGameArt(*game_path);
    update.make_steps = [exe_dir, gpu_dir](const setup::Choices&) {
      return std::vector<setup::Step>{ShaderStep(exe_dir, gpu_dir)};
    };
    const setup::Outcome outcome = setup::Run(update, nullptr);
    return outcome != setup::Outcome::kClosed;
  }
  if (scripted && !test) return true;
  // A RecompLauncher copy without a playable game (its Easy Setup gives the game's path in the settings
  // file; this is a player who skipped it): install here, no other folder, no shortcuts.
  const bool update = playable && marker > 0 && marker < kSetupVersion;
  if (playable && !update && !REXCVAR_GET(kc_setup_force) && !test) return true;

  setup::Options options;
  options.game_name = kGameName;
  options.intro = "Installs the game from your own disc image or game folder. They are only read.";
  options.discs.push_back({"Game disc", kDiscName, kDiscSize, kDiscSha1, false, "", true});
  options.check_disc = [](size_t, const fs::path& p) { return CheckDisc(p); };
  options.disc_art = [](size_t, const fs::path& p) { return ReadGameArt(p); };
  options.space_needed = [](const setup::Choices& c) {
    uint64_t bytes = uint64_t(1024) << 20;  // shaders, saves, logs
    if (c.discs.empty() || c.discs[0].empty()) return bytes;
    std::error_code ec;
    if (fs::is_directory(c.discs[0], ec)) {
      for (const auto& e : fs::recursive_directory_iterator(c.discs[0], ec)) {
        if (e.is_regular_file(ec)) bytes += e.file_size(ec);
      }
    } else {
      bytes += setup::DiscImageBytes(c.discs[0]);
    }
    return bytes;
  };
  options.make_steps = [exe_dir, update](const setup::Choices& c) { return MakeSteps(c, exe_dir, update); };
  options.done_text =
      "Press Play to start it, now or later from the Start menu or the desktop. The disc image or game folder "
      "isn't needed any more. The options are in PC SETTINGS in the game's main menu and pause menu.";
  options.preset.discs.resize(1);
  if (in_place) {
    options.in_place = true;
    options.preset.install_dir = exe_dir;
    options.done_text =
        "Press Play to start it, now or later from RecompLauncher. The disc image or game folder isn't needed any "
        "more. The options are in PC SETTINGS in the game's main menu and pause menu.";
  }
  if (update) {
    options.run_at_once = true;
    options.preset.install_dir = exe_dir;
    options.preset.desktop_shortcut = false;  // kept as they are
    options.preset.start_menu_shortcut = false;
    options.intro = "Updating the install for this version of the port.";
  } else {
    if (marker > 0 || in_place) options.preset.install_dir = exe_dir;  // repair where it is installed
    options.preset.discs[0] = FindIsoNextTo(exe_dir);
  }

  setup::Choices chosen;
  const setup::Outcome outcome = setup::Run(options, &chosen);
  switch (outcome) {
    case setup::Outcome::kUnavailable:
      return playable;
    case setup::Outcome::kClosed:
      return false;
    case setup::Outcome::kPlay:
      break;
  }
  std::error_code ec;
  if (fs::equivalent(chosen.install_dir, exe_dir, ec)) {
    if (!update) *game_path = exe_dir / "game";
    return true;
  }
  StartInstalled(chosen.install_dir);
  return false;
}

void ApplyGameIcon(void* native_window) {
  setup::ApplyWindowIcon(native_window, rex::filesystem::GetExecutableFolder() / kIconName);
}

bool CommandLineMentions(const char* text) {
  const std::string line = rex::path_to_utf8(fs::path(GetCommandLineW()));
  return line.find(text) != std::string::npos;
}

namespace {
int g_display_scale = 0;  // MatchDisplayResolution's choice, 0 = none
}  // namespace

bool ApplyDisplayResolution() {
  if (!g_display_scale) return false;
  const std::string value = std::to_string(g_display_scale);
  return rex::cvar::SetFlagByName("draw_resolution_scale_x", value) &&
         rex::cvar::SetFlagByName("draw_resolution_scale_y", value);
}

std::string MatchDisplayResolution(const fs::path& user_settings, bool scripted) {
  // Scripted runs (tests) keep the shipped value, so their pictures stay comparable; a value on the
  // command line or in the player's settings wins.
  if (!REXCVAR_GET(kc_match_display_resolution)) return "internal resolution as set (kc_match_display_resolution off)";
  if (scripted) return "internal resolution as set (scripted run)";
  if (CommandLineMentions("draw_resolution_scale")) return "internal resolution from the command line";
  if (FILE* f = rex::filesystem::OpenFile(user_settings, "rb")) {
    std::string text(1 << 16, '\0');
    text.resize(fread(text.data(), 1, text.size(), f));
    fclose(f);
    if (text.find("draw_resolution_scale_x") != std::string::npos) return "internal resolution from the player's settings";
  }
  uint32_t width = 0, height = 0;
  const int scale = DisplayScale(&width, &height);
  if (!scale) return "internal resolution as set (display mode not read)";
  // Applied by ApplyDisplayResolution: the scale cvars live in the GPU module, not registered yet this
  // early (a value set now is dropped and the shipped toml's 1 applies when they register; install2,
  // 2026-12-18). Logging isn't open yet either: the caller logs this once it is.
  g_display_scale = scale;
  return fmt::format("display {}x{}: internal resolution {}x{} ({}x)", width, height, 1280 * scale, 720 * scale,
                     scale);
}

int DisplayScale(uint32_t* width, uint32_t* height) {
  // The monitor the game opens on (the SDK's `monitor`: 0 / 1 = primary, n = the n-th), in real pixels
  // (its display mode, not DPI-scaled numbers).
  struct Find {
    int wanted, seen = 0;
    std::wstring device;
  } find{std::max(rex::cvar::Query<int32_t>("monitor"), 1)};
  if (find.wanted > 1) {
    EnumDisplayMonitors(
        nullptr, nullptr,
        [](HMONITOR m, HDC, LPRECT, LPARAM data) -> BOOL {
          auto* f = reinterpret_cast<Find*>(data);
          if (++f->seen != f->wanted) return TRUE;
          MONITORINFOEXW mi{};
          mi.cbSize = sizeof(mi);
          if (GetMonitorInfoW(m, &mi)) f->device = mi.szDevice;
          return FALSE;
        },
        reinterpret_cast<LPARAM>(&find));
  }
  if (find.device.empty()) {
    MONITORINFOEXW mi{};
    mi.cbSize = sizeof(mi);
    if (GetMonitorInfoW(MonitorFromPoint(POINT{0, 0}, MONITOR_DEFAULTTOPRIMARY), &mi)) find.device = mi.szDevice;
  }
  DEVMODEW mode{};
  mode.dmSize = sizeof(mode);
  if (find.device.empty() || !EnumDisplaySettingsW(find.device.c_str(), ENUM_CURRENT_SETTINGS, &mode) ||
      !mode.dmPelsWidth || !mode.dmPelsHeight) {
    return 0;
  }
  if (width) *width = mode.dmPelsWidth;
  if (height) *height = mode.dmPelsHeight;
  // The 16:9 picture's width on this display, then the smallest 1280x720 multiple that covers it
  // (an exact match when there is one; else the next one up, drawn larger and scaled down).
  const uint32_t picture_w = std::min<uint32_t>(mode.dmPelsWidth, mode.dmPelsHeight * 16 / 9);
  return std::clamp(int((picture_w + 1279) / 1280), 1, 4);
}

#endif

}  // namespace kc
