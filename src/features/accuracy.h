// SPDX-License-Identifier: MIT

// accuracy.h: base accuracy boost for Handgun and Magnum, and their angles on the upgrade screen

#pragma once

#include <stdint.h>

#include "core/game.h"
#include "core/settings.h"

namespace tew::accuracy {

/// wrap the weapon accuracy cone-scale getter, then attach the upgrade screen's angle text (when menu.ok is true).
/// logs each result.
/// @return false if the cone-scale getter couldn't be wrapped; true even if the upgrade screen is left alone
bool install(const AccuracyCode &code, const SkillMenuCode &menu, const Settings &s);

}  // namespace tew::accuracy
