#pragma once
#include <cstdint>

namespace kc {
// Later stages (kc_start_mission, kc_log_episodes): called once a frame from the game thread.
void StageTick(uint8_t* base);
}  // namespace kc
