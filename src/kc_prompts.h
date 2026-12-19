// Knights Contract PC port: keyboard / mouse button prompts in the game's own texts (kc_prompts.cpp).

#pragma once

#include <cstdint>
#include <string_view>

namespace kc {

// The guest text to give for message `id` instead of the game's, or 0 (keep the game's). Answers the
// text replacer's "replace_text_after_NNNN" lookups (the [B0]..[B14] button pictures) while keyboard
// prompts are showing.
uint32_t PromptMessage(std::string_view id);

// A key, click or wheel in the window (true), or a real pad's buttons / sticks moved (false).
void NoteInputDevice(bool keyboard);

}  // namespace kc
