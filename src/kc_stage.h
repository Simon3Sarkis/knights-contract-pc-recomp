#pragma once
#include <cstdint>

#include <rex/hook.h>

namespace kc {
// Later stages (kc_start_mission, kc_log_episodes): called once a frame from the game thread.
void StageTick(uint8_t* base);
// kc_test_full_life: the same, once a frame.
void TestFullLife(PPCContext& ctx, uint8_t* base);
}  // namespace kc
