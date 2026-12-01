// SPDX-License-Identifier: MIT

// camera.hpp: the camera's field of view and the gun aim's distance.
#pragma once

#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <stdint.h>

#include "settings.hpp"

namespace tew::camera {

/// Redirect the camera's two mode-change calls (after game.hpp's code_matches). Logs the result.
/// @return false if they couldn't be redirected; the camera then stays as the game has it.
bool install(uint8_t *base, const Settings &s);

/// The camera is in a scope mode (the rifle's).
bool scoped();
/// When a scope mode last came through, in GetTickCount64() milliseconds.
ULONGLONG scoped_at();

/// The camera is in the gun aim ("shotgun_aim", the general gun aim) or a scope mode, as of the last change of mode:
/// a gun is in hand and raised or being raised, not being drawn, swung or held in a grab.
bool gun_aim();

/// Mode changes since the last call, for the log's per-10-second counts.
LONG take_mode_changes();

}  // namespace tew::camera
