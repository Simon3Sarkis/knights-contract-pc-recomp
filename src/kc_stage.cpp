// Later stages by script (PLAN Stage B, NOTES 38): start NEW GAME at another mission.
//
// The game's episode table (ModFsEpisode, field table registered in sub_82AAA2F0 / sub_82AAA5C0):
//   +8     _episodeDataArray[21], 128 bytes each (EpisodeData):
//            +44 _episodeName[36], +80 _episodeNumber, +84 _startMissionNumber, +88 _nextMissionNumber[10]
//   +2696  _mEpisodeNumber, +2700 _mUsedEpisode
// The table isn't at a fixed address, so it is found in guest memory by its shape: records 128 bytes apart
// numbered 1, 2, 3, ... (or from 0), each with a start mission. kc_start_mission (0 = off) then replaces episode 1's start
// mission, so NEW GAME starts there. Testing only: the rest of episode 1's state (characters, items) stays.

#include <rex/platform.h>
#if REX_PLATFORM_WIN32
#define NOMINMAX
#include <windows.h>
#else
#include <fstream>
#include <sstream>
#endif

#include <atomic>
#include <chrono>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <algorithm>
#include <string>
#include <vector>

#include <rex/cvar.h>
#include <rex/hook.h>
#include <rex/logging.h>

#include "kc_stage.h"

#include "knightscontract_init.h"

REXCVAR_DEFINE_INT32(kc_start_mission, 0, "Knights Contract",
                     "Testing (later stages): NEW GAME starts at this mission number (episode 1's start mission is "
                     "replaced in the game's episode table; 0 = the game's, 103)")
    .range(0, 99999)
    .lifecycle(rex::cvar::Lifecycle::kHotReload);
REXCVAR_DEFINE_BOOL(kc_log_episodes, false, "Knights Contract",
                    "Testing: find the game's episode table and log it (\"kc episodes\")");
REXCVAR_DEFINE_BOOL(kc_test_full_life, false, "Knights Contract/Debug",
                    "Test runs: keeps Heinrich's and Gretchen's life full, so a scripted fight never ends in DEFEATED and "
                    "the title screen (which spoiled about a third of the speed runs)")
    .lifecycle(rex::cvar::Lifecycle::kHotReload);

namespace {
constexpr uint32_t Be(uint32_t v) {
  return (v >> 24) | ((v >> 8) & 0xFF00u) | ((v << 8) & 0xFF0000u) | (v << 24);
}
uint32_t LoadBe(const uint8_t* p) { return Be(*reinterpret_cast<const uint32_t*>(p)); }

std::vector<uint8_t*> g_starts;  // host addresses of episode 1's _startMissionNumber in every copy found
// Missions changed 103 -> kc_start_mission by the hook below. A successful start sets the mission twice (NEW
// GAME, then the real start: NOTES 38); after that the episode tables aren't needed, and the search for them ends.
std::atomic<int> g_jumps{0};

// Readable regions overlapping [base, base + 4 GB): VirtualQuery on Windows, /proc/self/maps on Linux.
std::vector<std::pair<uint8_t*, uint8_t*>> ReadableRegions(uint8_t* base) {
  std::vector<std::pair<uint8_t*, uint8_t*>> regions;
  uint8_t* const end = base + 0x100000000ull;
#if REX_PLATFORM_WIN32
  uint8_t* p = base;
  while (p < end) {
    MEMORY_BASIC_INFORMATION mi{};
    if (!VirtualQuery(p, &mi, sizeof(mi))) break;
    uint8_t* const region = static_cast<uint8_t*>(mi.BaseAddress);
    uint8_t* const region_end = region + mi.RegionSize;
    if (mi.State == MEM_COMMIT && !(mi.Protect & (PAGE_NOACCESS | PAGE_GUARD)) && (mi.Protect & 0xEE)) {
      regions.emplace_back(std::max(region, base), std::min(region_end, end));
    }
    p = region_end;
  }
#else
  std::ifstream maps("/proc/self/maps");
  std::string line;
  while (std::getline(maps, line)) {
    // "start-end perms offset dev inode path"
    std::istringstream in(line);
    std::string range, perms;
    in >> range >> perms;
    const size_t dash = range.find('-');
    if (dash == std::string::npos || perms.empty() || perms[0] != 'r') continue;
    uint8_t* const region = reinterpret_cast<uint8_t*>(std::stoull(range.substr(0, dash), nullptr, 16));
    uint8_t* const region_end = reinterpret_cast<uint8_t*>(std::stoull(range.substr(dash + 1), nullptr, 16));
    if (region_end <= base || region >= end) continue;
    regions.emplace_back(std::max(region, base), std::min(region_end, end));
  }
#endif
  return regions;
}

// Looks for the episode records in readable memory, a slice at each call: the whole at once stopped the game for 0.2 s (PC) to 1.8 s
// (Deck) every 5 s in the title and menus, and timed button presses missed (NOTES 69). Returns what this slice found.
std::vector<uint8_t*> FindEpisodeTables(uint8_t* base) {
  static std::vector<std::pair<uint8_t*, uint8_t*>> regions;
  static uint8_t* at = nullptr;  // everything below is done in this pass
  static std::chrono::steady_clock::time_point listed{};
  constexpr ptrdiff_t kSlice = 2 << 20, kTable = 5 * 128;
  std::vector<uint8_t*> found;
  const auto now = std::chrono::steady_clock::now();
  if (now - listed > std::chrono::milliseconds(500)) {  // memory comes and goes
    regions = ReadableRegions(base);
    listed = now;
  }
  ptrdiff_t left = kSlice;
  for (const auto& [region, region_end] : regions) {
    if (region_end <= at || region_end - region < kTable) continue;
    // q = a record's _episodeNumber (+80): five records in a row numbered n, n+1, ... (n = 0 or 1), each
    // with a start mission (+84) between 1 and 99999. Returns episode 1's _startMissionNumber.
    uint8_t* q = std::max(region, at);
    for (; q + kTable <= region_end && left > 0; q += 4, left -= 4) {
      const uint32_t n = LoadBe(q);
      if (n > 1) continue;
      bool ok = true;
      for (uint32_t k = 0; k < 5 && ok; ++k) {
        const uint32_t m = LoadBe(q + 128 * k + 4);
        ok = LoadBe(q + 128 * k) == n + k && m >= 1 && m < 100000;
      }
      if (ok) {
        found.push_back(q + 4 + (n == 0 ? 128 : 0));
        q += kTable;
      }
    }
    if (left <= 0) {
      at = q;  // goes on here next time
      return found;
    }
    at = region_end;
  }
  at = nullptr;  // once through: from the start again (copies are made later too)
  return found;
}

void LogTable(uint8_t* base, uint8_t* start) {
  // start = episode 1 + 84; the array begins at episode 1 - 0 (episode 1 is entry 0 or 1: logged as found).
  uint8_t* first = start - 84;
  while (first - 128 >= base && LoadBe(first - 128 + 80) + 1 == LoadBe(first + 80)) first -= 128;
  std::string line = "kc episodes at " + std::to_string(uint64_t(first - base)) + ":";
  for (int k = 0; k < 21; ++k) {
    const uint8_t* e = first + 128 * k;
    char name[37] = {};
    std::memcpy(name, e + 44, 36);
    for (char& c : name) if (c && (c < 32 || c > 126)) c = '?';
    line += " | #" + std::to_string(LoadBe(e + 80)) + " '" + name + "' start " + std::to_string(LoadBe(e + 84)) + " next";
    for (int n = 0; n < 10; ++n) {
      const uint32_t m = LoadBe(e + 88 + 4 * n);
      if (m && m < 100000) line += " " + std::to_string(m);
    }
  }
  REXLOG_INFO("{}", line);
}
}  // namespace

namespace kc {
// The way the game's own mission script calls get at them (evRecoveryPlayerLifeControl, sub_821E76F8, and evGetGirlLife,
// sub_821E7D70): the character manager's two characters, each checked by the game's own type test; the life at + 2396
// (+ 8 now, + 12 and + 16 together the most).
void TestFullLife(PPCContext& ctx, uint8_t* base) {
  if (!REXCVAR_GET(kc_test_full_life)) return;
  const auto ask = [&](void (*fn)(PPCContext&, uint8_t*), uint32_t object) {
    PPCContext call = ctx;
    call.r3.u64 = object;
    fn(call, base);
    return call.r3.u32;
  };
  const uint32_t manager = ask(sub_82160630, REX_LOAD_U32(0x82C32494));
  if (!manager) return;
  static uint32_t topped_up = 0;
  for (const uint32_t slot : {188u, 192u}) {
    const uint32_t character = ask(sub_8216B1E8, REX_LOAD_U32(manager + slot));
    if (!character) continue;
    const uint32_t most = REX_LOAD_U32(character + 2408) + REX_LOAD_U32(character + 2412);
    if (REX_LOAD_U32(character + 2404) >= most) continue;
    REX_STORE_U32(character + 2404, most);
    if (++topped_up == 1 || topped_up % 50 == 0) {
      REXLOG_INFO("kc test: life kept full, {} times so far ({}: {})", topped_up, slot == 188 ? "Heinrich" : "Gretchen", most);
    }
  }
}

void StageTick(uint8_t* base) {
  const int32_t mission = REXCVAR_GET(kc_start_mission);
  const bool log = REXCVAR_GET(kc_log_episodes);
  if (!mission && !log) return;
  if (g_jumps.load(std::memory_order_relaxed) >= 2 && !log) return;
  for (uint8_t* start : FindEpisodeTables(base)) {
    if (std::find(g_starts.begin(), g_starts.end(), start) != g_starts.end()) continue;
    g_starts.push_back(start);
    REXLOG_INFO("kc episodes: episode 1's start mission found at guest {:08X}", uint32_t(start - base));
    if (log) LogTable(base, start);
  }
  for (uint8_t* start : g_starts) {
    if (mission && LoadBe(start) != uint32_t(mission) && LoadBe(start) == 103) {
      *reinterpret_cast<uint32_t*>(start) = Be(uint32_t(mission));
      REXLOG_INFO("kc episodes: NEW GAME starts at mission {} (copy at guest {:08X})", mission, uint32_t(start - base));
    }
  }
}
}  // namespace kc

// The game's "set the current mission" (sub_8221EC20, r3 = the game state, r4 = the mission: remapped by
// sub_821E0480, stored at state + 96 with the previous one at + 100, its episode found with sub_8221AF90).
// With kc_start_mission, NEW GAME's first mission (103) becomes that mission; kc_log_episodes logs each one.
REX_HOOK_RAW(sub_8221EC20) {
  const int32_t mission = REXCVAR_GET(kc_start_mission);
  if (REXCVAR_GET(kc_log_episodes)) {
    REXLOG_INFO("kc mission set {} (from {:08X})", ctx.r4.u32, uint32_t(ctx.lr));
  }
  if (mission && ctx.r4.u32 == 103) {
    REXLOG_INFO("kc mission: 103 -> {}", mission);
    ctx.r4.u32 = uint32_t(mission);
    g_jumps.fetch_add(1, std::memory_order_relaxed);
  }
  __imp__sub_8221EC20(ctx, base);
}
