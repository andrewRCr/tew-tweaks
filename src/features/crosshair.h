// SPDX-License-Identifier: MIT

// crosshair.h: reticle visibility when the player lowers a gun

#pragma once

#include <stdint.h>

namespace tew::crosshair {

/// redirect the sighting HUD's visibility check if the game code matches
bool install(uint8_t *base);

}  // namespace tew::crosshair
