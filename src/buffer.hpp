// SPDX-License-Identifier: MIT

// buffer.hpp: the trigger buffer: a press of fire let go of a moment before the gun is ready still fires

#pragma once

#include <stdint.h>

#include "settings.hpp"

namespace tew::buffer {

/// put the trigger buffer in front of the player's command setter, and count shots at the fire function's spread
/// read (after game.hpp's buffer_code_matches). logs the result.
/// @return false if the code couldn't be patched; the buffer is then off
bool install(uint8_t *base, const Settings &s);

}  // namespace tew::buffer
