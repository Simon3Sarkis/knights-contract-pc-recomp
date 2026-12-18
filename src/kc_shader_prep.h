// Knights Contract PC port: shader preparation before the first frame (see kc_shader_prep.cpp).

#pragma once

namespace rex {
class Runtime;
}

namespace kc {

// Rebuilds the shaders listed in kc_shader_prep.inc from the player's game (program image, loose .fxb
// files, effects in FS/ShaderPack.pak), checks each against its hash, and appends them and the recorded
// pipelines that use them to the shader cache, so the SDK builds them at start instead of during play.
// Call after the module is loaded, before the GPU starts drawing (OnPreLaunchModule).
void PrepareShaders(rex::Runtime* runtime);

}  // namespace kc
