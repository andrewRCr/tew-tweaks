// SPDX-License-Identifier: MIT

// hud.h: the player HUD, raised with the letterbox off or moved to the bottom right

#pragma once

#include <stdint.h>

#include "core/game.h"
#include "core/settings.h"

namespace tew::hud {

/// whether the four UI placement calls are needed: to move the HUD, or for the full-screen scope, whose image they
/// stretch and whose drawing they report to the letterbox hook
bool ui_calls_needed(const Settings &s);

/// redirect the four UI placement calls (after find_game resolves HudCode). logs the result.
/// @return false if they couldn't be redirected; the HUD then stays as the game has it
bool install(const HudCode &code, const Settings &s);

}  // namespace tew::hud
