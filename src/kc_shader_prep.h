// Knights Contract PC port: shader preparation before the first frame (see kc_shader_prep.cpp).

#pragma once

#include <cstddef>
#include <cstdint>

namespace rex {
class Runtime;
}

namespace kc {

// Rebuilds the shaders listed in kc_shader_prep.inc from the player's game (program image, loose .fxb
// files, effects in FS/ShaderPack.pak), checks each against its hash, and appends them and the recorded
// pipelines that use them to the shader cache, so the SDK builds them at start instead of during play.
// Call after the module is loaded, before the GPU starts drawing (OnPreLaunchModule).
void PrepareShaders(rex::Runtime* runtime);

// Called by the hooks on the game's shader creation (kc_hooks.cpp) with each shader's microcode
// (big-endian words, as in the container; type 0 vertex, 1 pixel). Shaders the game compiles itself
// (Scaleform, the movie player: not in any file) are rebuilt in their draw-time form and saved to
// 4E4D0821.kc_made.xsh in the shader cache, so PrepareShaders has them from the next start on.
// kc_dump_created_shaders (debug) writes every created shader to a file for tools/make_shader_prep.py.
void OnShaderCreated(uint32_t type, const uint8_t* ucode, size_t size);

}  // namespace kc
