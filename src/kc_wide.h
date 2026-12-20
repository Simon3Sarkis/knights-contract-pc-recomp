#pragma once

// Wide pictures (kc_wide.cpp, NOTES 37).
namespace kc {
// The picture shape asked for (aspect_ratio), when wider than 16:9 (else 0).
double WideAspect();
// Sets the SDK's wide-picture settings for aspect_ratio; true when a wide picture is on.
bool ApplyWideScreenSettings();
// Once a frame (the game thread): the HUD pieces to the sides in play only (wide_hud).
void WideHudTick();
}  // namespace kc
