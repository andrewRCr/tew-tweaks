// SPDX-License-Identifier: MIT

// camera.h: the camera's field of view and the gun aim's distance

#pragma once

#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <stdint.h>

#include "core/game.h"
#include "core/settings.h"

namespace tew::camera {

/// redirect the camera's two mode-change calls (after find_game resolves CameraCode). logs the result.
/// @return false if they couldn't be redirected; the camera then stays as the game has it
bool install(const CameraCode &code, const Settings &s);

/// the camera is in a scope mode (the rifle's)
bool scoped();
/// when a scope mode last came through, in GetTickCount64() milliseconds
ULONGLONG scoped_at();

/// the camera is in the gun aim ("shotgun_aim", the general gun aim) or a scope mode, as of the last change of mode:
/// a gun is in hand and raised or being raised, not being drawn, swung or held in a grab
bool gun_aim();

/// mode changes since the last call, for the log's per-10-second counts
LONG take_mode_changes();

}  // namespace tew::camera
