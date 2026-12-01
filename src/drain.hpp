// SPDX-License-Identifier: MIT

// drain.hpp: attacks that drain the player's health every frame, paced to the rate the game was made for.
#pragma once

#include <stdint.h>

#include "settings.hpp"

namespace tew::drain {

/// Put the pacing function in the player's Damage slot of both player vtables (after game.hpp's drain_code_matches).
/// Logs the result.
/// @return false if a slot couldn't be written; both are then left as the game has them.
bool install(uint8_t *base, const Settings &s);

}  // namespace tew::drain
