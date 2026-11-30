// SPDX-License-Identifier: MIT

// hud.hpp: the player HUD and the rifle scope.
//
// The HUD is raised with the letterbox off, or moved to the bottom right; the scope is shown full-screen without the
// game's bars.
#pragma once

#include <stdint.h>

#include "settings.hpp"

namespace tew::hud {

/// Redirect the four UI placement calls (after game.hpp's hud_code_matches). Logs the result.
/// @return false if they couldn't be redirected; the HUD then stays as the game has it.
bool install(uint8_t *base, const Settings &s);

/// Redirect the forced letterbox's call, so the scope has no bars (after game.hpp's lb_code_matches). Logs the
/// result.
/// @return false if it couldn't be redirected; the scope then stays as the game has it.
bool install_scope(uint8_t *base, const Settings &s);

}  // namespace tew::hud
