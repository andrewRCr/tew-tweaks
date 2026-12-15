// SPDX-License-Identifier: MIT

// accuracy.h: base accuracy boost for Handgun and Magnum, and their angles on the upgrade screen

#pragma once

#include <stdint.h>

#include "core/settings.h"

namespace tew::accuracy {

/// wrap the weapon accuracy cone-scale getter, then attach the upgrade screen's angle text (after game.h's
/// accuracy_code_matches; the upgrade screen only if skill_code_matches too). logs each result.
/// @return false if the cone-scale getter couldn't be wrapped; true even if the upgrade screen is left alone
bool install(uint8_t *base, const Settings &s);

}  // namespace tew::accuracy
