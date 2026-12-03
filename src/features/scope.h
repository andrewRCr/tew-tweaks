// SPDX-License-Identifier: MIT

// scope.h: the rifle scope full-screen, without the game's letterbox bars

#pragma once

#include <stdint.h>

#include "core/settings.h"

namespace tew::scope {

/// redirect the forced letterbox's call, so the scope has no bars (after game.h's lb_code_matches). logs the
/// result.
/// @return false if it couldn't be redirected; the scope then stays as the game has it
bool install(uint8_t *base, const Settings &s);

/// whether the scope is full-screen: the forced letterbox's call is redirected
bool full_screen();

/// on each effect the UI calls place (hud.cpp): the scope's image stretched to the screen while no bars are drawn
/// @param effect the effect being placed
/// @param letterbox the game's letterbox setting, 0 when off
void effect_placed(uint8_t *effect, int letterbox);

}  // namespace tew::scope
