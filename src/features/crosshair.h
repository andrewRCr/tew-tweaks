// SPDX-License-Identifier: MIT

// crosshair.h: reticle visibility when the player lowers a gun

#pragma once

#include <stdint.h>

#include "core/game.h"

namespace tew::crosshair {

/// redirect the sighting HUD's visibility check using resolved CrosshairCode
bool install(const CrosshairCode &code);

}  // namespace tew::crosshair
