// Knights Contract PC port: keyboard / mouse button prompts in the game's own texts (kc_prompts.cpp).

#pragma once

#include <cstdint>
#include <string>
#include <string_view>

namespace kc {

// The guest text to give for message `id` instead of the game's, or 0 (keep the game's). Answers the
// text replacer's "replace_text_after_NNNN" lookups (the [B0]..[B14] button pictures) while keyboard
// prompts are showing.
uint32_t PromptMessage(std::string_view id);

// A button prompt to put in a game text before the game expands its tokens: "[B<token>]" (the
// game's picture, or the bound key) or, while keyboard prompts show, `key` in the keys' style. For
// menu-only keys whose play bind differs (PC SETTINGS' Apply: X on the pad, the X key).
std::string MenuButtonPrompt(int token, std::string_view key);

// Keyboard prompts are showing now (kc_prompts, the last device).
bool KeyboardPromptsShown();

// Prompts show as text now (keys, or a PlayStation / Nintendo pad's names), not the console's pictures.
bool TextPromptsShown();

// A key, click or wheel in the window (true), or a real pad's buttons / sticks moved (false).
void NoteInputDevice(bool keyboard);

}  // namespace kc
