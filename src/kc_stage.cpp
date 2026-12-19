// Later stages by script (PLAN Stage B, NOTES 38): start NEW GAME at another mission.
//
// The game's episode table (ModFsEpisode, field table registered in sub_82AAA2F0 / sub_82AAA5C0):
//   +8     _episodeDataArray[21], 128 bytes each (EpisodeData):
//            +44 _episodeName[36], +80 _episodeNumber, +84 _startMissionNumber, +88 _nextMissionNumber[10]
//   +2696  _mEpisodeNumber, +2700 _mUsedEpisode
// The table isn't at a fixed address, so it is found in guest memory by its shape: records 128 bytes apart
// numbered 1, 2, 3, ... (or from 0), each with a start mission. kc_start_mission (0 = off) then replaces episode 1's start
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

// Scans committed memory in [base, base + 4 GB) for the episode records.
uint8_t* FindEpisodeTable(uint8_t* base) {
  uint8_t* p = base;
  uint8_t* const end = base + 0x100000000ull;
  while (p < end) {
    MEMORY_BASIC_INFORMATION mi{};
    if (!VirtualQuery(p, &mi, sizeof(mi))) break;
    uint8_t* const region = static_cast<uint8_t*>(mi.BaseAddress);
    uint8_t* const region_end = region + mi.RegionSize;
    if (mi.State == MEM_COMMIT && !(mi.Protect & (PAGE_NOACCESS | PAGE_GUARD)) && (mi.Protect & 0xEE)) {
      // q = a record's _episodeNumber (+80): five records in a row numbered n, n+1, ... (n = 0 or 1), each
      // with a start mission (+84) between 1 and 99999. Returns episode 1's _startMissionNumber.
      for (uint8_t* q = region; q + 5 * 128 <= region_end; q += 4) {
        const uint32_t n = LoadBe(q);
        if (n > 1) continue;
        bool ok = true;
        for (uint32_t k = 0; k < 5 && ok; ++k) {
          const uint32_t m = LoadBe(q + 128 * k + 4);
          ok = LoadBe(q + 128 * k) == n + k && m >= 1 && m < 100000;
        }
        if (ok) return q + 4 + (n == 0 ? 128 : 0);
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
