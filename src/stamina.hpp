// SPDX-License-Identifier: MIT

// stamina.hpp: the stamina of the game's newer PC version, and its sprint times on the upgrade screen.
#pragma once

#include <stdint.h>

#include "settings.hpp"

namespace tew::stamina {

/// Redirect the sprint setup's call, then wrap the upgrade screen's key function (after game.hpp's
/// stamina_code_matches; the upgrade screen only if skill_code_matches too). Logs each result.
/// @return false if the sprint setup's call couldn't be redirected; true even if the upgrade screen is left alone.
bool install(uint8_t *base, const Settings &s);

}  // namespace tew::stamina
