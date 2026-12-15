// SPDX-License-Identifier: MIT

// stamina.h: the stamina of the game's newer PC version, and its sprint times on the upgrade screen

#pragma once

#include <stdint.h>

#include "core/game.h"
#include "core/settings.h"

namespace tew::stamina {

/// redirect the sprint setup's call, then attach the upgrade screen's sprint times (when menu.ok is true). logs each
/// result.
/// @return false if the sprint setup's call couldn't be redirected; true even if the upgrade screen is left alone
bool install(const StaminaCode &code, const SkillMenuCode &menu, const Settings &s);

}  // namespace tew::stamina
