// SPDX-License-Identifier: MIT

// drain.h: attacks that drain the player's health every frame, paced to the rate the game was made for

#pragma once

#include <stdint.h>

#include "core/game.h"
#include "core/settings.h"

namespace tew::drain {

/// put the pacing function in the player's Damage slot of both player vtables (after find_game resolves DrainCode).
/// logs the result.
/// @return false if a slot couldn't be written; both are then left as the game has them
bool install(const DrainCode &code, const Settings &s);

}  // namespace tew::drain
