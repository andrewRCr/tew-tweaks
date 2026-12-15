// SPDX-License-Identifier: MIT

// game_state.h: the difficulty, game type and game time, asked of the game's own functions

#pragma once

#include <stdint.h>

#include "core/game.h"

namespace tew::game_state {

/// store the resolved idGameLocal accessors found by find_game. until initialized with ok == true, read() returns
/// false and nothing calls into the game.
void init(const GameStateCode &code);

/// the difficulty and the game type, from the game's own functions
/// @param difficulty set to 0 Casual, 1 Survival, 2 Nightmare or 3 AKUMU
/// @param type set to 0 for the main story, others for the DLCs
/// @return false if they can't be called (no game object yet, or not resolved)
bool read(int *difficulty, int *type);

/// in the main story (not a DLC, which has its own HUD), asked of the game at most once a second
bool main_story();

/// the game's time in microseconds, from idGameLocal's timer
/// @return false if game time wasn't resolved or there is no game object yet
bool time_us(int64_t *out);

}  // namespace tew::game_state
