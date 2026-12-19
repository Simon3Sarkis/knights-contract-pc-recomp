// Later stages by script (PLAN Stage B, NOTES 38): start NEW GAME at another mission.
//
// The game's episode table (ModFsEpisode, field table registered in sub_82AAA2F0 / sub_82AAA5C0):
//   +8     _episodeDataArray[21], 128 bytes each (EpisodeData):
//            +44 _episodeName[36], +80 _episodeNumber, +84 _startMissionNumber, +88 _nextMissionNumber[10]
//   +2696  _mEpisodeNumber, +2700 _mUsedEpisode
// The table isn't at a fixed address, so it is found in guest memory by its contents: episode 1's start
// mission 103 followed by its next mission 104, and episode 2's start mission 1003 one record on (the mission
// list in FS/develop/tool/missionselect.csh). kc_start_mission (0 = off) then replaces episode 1's start
// mission, so NEW GAME starts there. Testing only: the rest of episode 1's state (characters, items) stays.

#include <windows.h>

#include <atomic>
#include <chrono>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <string>

#include <rex/cvar.h>
#include <rex/logging.h>

#include "kc_stage.h"

REXCVAR_DEFINE_INT32(kc_start_mission, 0, "Knights Contract",
                     "Testing (later stages): NEW GAME starts at this mission number (episode 1's start mission is "
                     "replaced in the game's episode table; 0 = the game's, 103)")
    .range(0, 99999)
    .lifecycle(rex::cvar::Lifecycle::kHotReload);
REXCVAR_DEFINE_BOOL(kc_log_episodes, false, "Knights Contract",
                    "Testing: find the game's episode table and log it (\"kc episodes\")");

namespace {
constexpr uint32_t Be(uint32_t v) {
  return (v >> 24) | ((v >> 8) & 0xFF00u) | ((v << 8) & 0xFF0000u) | (v << 24);
}
uint32_t LoadBe(const uint8_t* p) { return Be(*reinterpret_cast<const uint32_t*>(p)); }

uint8_t* g_start = nullptr;  // host address of episode 1's _startMissionNumber, once found
std::chrono::steady_clock::time_point g_next_scan{};

// Scans committed memory in [base, base + 4 GB) for episode 1's record (+84 = 103, +88 = 104, +84 + 128 = 1003).
uint8_t* FindEpisodeTable(uint8_t* base) {
  uint8_t* p = base;
  uint8_t* const end = base + 0x100000000ull;
  while (p < end) {
    MEMORY_BASIC_INFORMATION mi{};
    if (!VirtualQuery(p, &mi, sizeof(mi))) break;
    uint8_t* const region = static_cast<uint8_t*>(mi.BaseAddress);
    uint8_t* const region_end = region + mi.RegionSize;
    if (mi.State == MEM_COMMIT && !(mi.Protect & (PAGE_NOACCESS | PAGE_GUARD)) && (mi.Protect & 0xEE)) {
      for (uint8_t* q = region; q + 136 <= region_end; q += 4) {
        if (*reinterpret_cast<const uint32_t*>(q) == Be(103) && LoadBe(q + 4) == 104 && LoadBe(q + 128) == 1003) {
          return q;
        }
      }
    }
    p = region_end;
  }
  return nullptr;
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
void StageTick(uint8_t* base) {
  const int32_t mission = REXCVAR_GET(kc_start_mission);
  const bool log = REXCVAR_GET(kc_log_episodes);
  if (!mission && !log) return;
  const auto now = std::chrono::steady_clock::now();
  if (!g_start) {
    if (now < g_next_scan) return;
    g_next_scan = now + std::chrono::seconds(5);
    g_start = FindEpisodeTable(base);
    if (!g_start) return;
    REXLOG_INFO("kc episodes: episode 1's start mission found at guest {:08X}", uint32_t(g_start - base));
    if (log) LogTable(base, g_start);
  }
  if (mission && LoadBe(g_start) != uint32_t(mission)) {
    *reinterpret_cast<uint32_t*>(g_start) = Be(uint32_t(mission));
    REXLOG_INFO("kc episodes: NEW GAME starts at mission {}", mission);
  }
}
}  // namespace kc
