// SPDX-License-Identifier: MIT

// buffer.h: the trigger buffer: a press of fire let go of a moment before the gun is ready still fires

#pragma once

#include <stdint.h>

#include "core/game.h"
#include "core/settings.h"

namespace tew::buffer {

/// put the trigger buffer in front of the player's command setter, and count shots at the fire function's spread
/// read (after find_game resolves BufferCode). logs the result.
/// @return false if the code couldn't be patched; the buffer is then off
bool install(const BufferCode &code, const Settings &s);

}  // namespace tew::buffer
