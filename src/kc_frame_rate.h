#pragma once
#include <cstdint>

// Real frame rates and the game's few per-frame steps (kc_frame_rate.cpp, NOTES 53).
namespace kc {
// Once a frame on the game thread, before the game measures the frame's time.
void FrameRateTick();
// Longest sleep of the engine's idle workers in ms at the chosen frame rate, -1 = the game's own.
int32_t IdleWorkerSleepCapMs();
}  // namespace kc
