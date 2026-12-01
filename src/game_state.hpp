// SPDX-License-Identifier: MIT

// game_state.hpp: the difficulty and whether this is the main story, asked of the game's own functions.
#pragma once

#include <stdint.h>

namespace tew::game_state {

/// Where the game was loaded, and whether its difficulty and game-type functions are the expected ones. Until this
/// says they are, nothing calls them.
/// @param functions_match game.hpp's stamina_code_matches, checked before anything redirects calls near them
void init(uint8_t *base, bool functions_match);

/// The difficulty and the game type, from the game's own functions.
/// @param difficulty set to 0 Casual, 1 Survival, 2 Nightmare or 3 AKUMU
/// @param type set to 0 for the main story, others for the DLCs
/// @return false if they can't be called (no game object yet, or not the expected functions).
bool read(int *difficulty, int *type);

/// In the main story (not a DLC, which has its own HUD), asked of the game at most once a second.
bool main_story();

/// The game's time in microseconds, from idGameLocal's timer. Only for code that game.hpp's drain_code_matches or
/// buffer_code_matches has checked, which checks where the time is.
/// @return false if there is no game object yet.
bool time_us(const uint8_t *base, int64_t *out);

}  // namespace tew::game_state
