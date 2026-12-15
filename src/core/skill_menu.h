// SPDX-License-Identifier: MIT

// skill_menu.h: shared wrapper on the upgrade screen's text key lookup
//
// the upgrade chair asks one function (RVA_SKILL_KEY) for each stat line's localization key, and hands the returned
// string to its Flash UI, which shows localized text for a key and any other text as written. stamina and accuracy
// both replace lines there, so this module installs the one detour on RVA_SKILL_KEY and lets each feature register a
// handler.

#pragma once

#include <stdint.h>

namespace tew::skill_menu {

/// a feature's key rewriter: given the game's key and the current language (sys_lang), returns replacement text or
/// nullptr to leave the key alone
typedef const char *(*Rewriter)(const char *key, const char *lang);

/// outcome of attaching a rewriter to the upgrade screen
enum Status {
    ATTACHED,     ///< the detour is installed (now or earlier) and the rewriter is registered
    MISMATCH,     ///< skill_code_matches failed; nothing patched
    DETOUR_FAIL,  ///< skill_code_matches passed, but modkit::detour failed
};

/// install the detour on RVA_SKILL_KEY if not yet installed for base, and register fn
/// @param base where EvilWithin.exe is loaded
/// @param fn rewriter called for each looked-up key
/// @return whether the upgrade screen hook is active for fn
Status attach(uint8_t *base, Rewriter fn);

}  // namespace tew::skill_menu
