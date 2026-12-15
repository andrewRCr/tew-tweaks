// SPDX-License-Identifier: MIT

// accuracy.cpp: tighter Handgun and Magnum spread and aim sway, and matching upgrade screen text
//
// Handgun (standard and 3-round burst, sharing weapon/upgrade/handgun) and Magnum (weapon/upgrade/magnum) are the only
// weapons with accuracy upgrades. both have a 5.0 degree base spread on their projectile decl and an identical 5-level
// accuracyOfFireLv table of coneScale values (1.0, 0.9, 0.8, 0.7, 0.5 -> 5.0, 4.5, 4.0, 3.5, 2.5 degrees). one getter
// (AccuracyCode::cone_scale) returns coneScale for both shot spread and aim reticle sway (all five sway sites).
// detouring cone_scale keeps bullet spread and reticle sway in sync without mutating the game's decls:
// when the setting applies (main story; Casual and Survival, or every difficulty with extra_base_accuracy=all) and the
// weapon is Handgun or Magnum with the expected 5-level table, each tier shifts down by 0.2 (1.0 degree: 0.8, 0.7,
// 0.6, 0.5, 0.3 -> 4.0, 3.5, 3.0, 2.5, 1.5 degrees), keeping every upgrade step's delta identical (-0.5, -0.5, -0.5,
// -1.0 degrees). Shotgun, Sniper Rifle, Crossbow and Machine Gun are left untouched.
//
// the upgrade chair's displayed spread angles are strings in the language files ("5.0°" or "5,0°" across the seven
// shipped languages), looked up through SkillMenuCode::skill_key. because every step's delta is unchanged, only _value
// and _percent keys for weapon_handgun_accuracy and weapon_magnum_accuracy are rewritten through core/skill_menu.cpp.

#include "features/accuracy.h"

#include <math.h>
#include <string.h>

#include "arc-modkit/hook.h"
#include "arc-modkit/log.h"
#include "arc-modkit/mem.h"
#include "core/game.h"
#include "core/game_state.h"
#include "core/skill_menu.h"

namespace tew::accuracy {

static const float ACCURACY_GAME[5] = {1.0f, 0.9f, 0.8f, 0.7f, 0.5f};     // unmodded coneScale (5.0 to 2.5 deg)
static const float ACCURACY_BOOSTED[5] = {0.8f, 0.7f, 0.6f, 0.5f, 0.3f};  // shifted -1.0 deg (4.0 to 1.5 deg)
static const char HANDGUN_KEY[] = "#str_skillmenu_text_weapon_handgun_accuracy_lv";
static const char MAGNUM_KEY[] = "#str_skillmenu_text_weapon_magnum_accuracy_lv";

typedef float (*cone_scale_fn)(void *weapon);

static int g_setting = 1;  // Settings::extra_base_accuracy
static AccuracyCode g_code;
static cone_scale_fn o_cone_scale;

// applies in the main story on Casual and Survival, or on every difficulty with extra_base_accuracy=all (setting 2)
static bool wanted(int difficulty, int type, int setting) {
    return type == 0 && (setting == 2 || difficulty <= 1);
}

// 1 if the boost applies now, 0 if not, -1 if the game can't be asked
static int wanted_now(int *difficulty, int *type) {
    if (!game_state::read(difficulty, type)) return -1;
    return wanted(*difficulty, *type, g_setting);
}

// whether decl is Handgun or Magnum and holds the expected 5-level unmodded coneScale table (8-byte entries)
static bool table_matches(const uint8_t *decl, int *weapon_type) {
    int wtype = -1, num = 0;
    const uint8_t *list = nullptr;
    if (!decl || !modkit::read(decl + DECL_WEAPON_TYPE, &wtype)) return false;
    if (wtype != WEAPON_TYPE_HANDGUN && wtype != WEAPON_TYPE_MAGNUM) return false;
    const uint8_t *upg = decl + g_code.decl_upgrade_settings;
    if (!modkit::read(upg + g_code.upgrade_accuracy_num, &num) || num != 5) return false;
    if (!modkit::read(upg + g_code.upgrade_accuracy_list, &list) || !list) return false;
    for (int i = 0; i < 5; i++) {
        float scale = 0.0f;
        if (!modkit::read(list + 8 * i, &scale) || fabsf(scale - ACCURACY_GAME[i]) > 1e-4f) return false;
    }
    *weapon_type = wtype;
    return true;
}

static float h_cone_scale(uint8_t *weapon) {
    static int last_wtype = -2, last_level = -2, last_diff = -2, last_type = -2, last_want = -2;
    float orig = o_cone_scale(weapon);
    if (!weapon) return orig;
    const uint8_t *decl = nullptr;
    if (!modkit::read(weapon + g_code.weapon_upgrade_decl, &decl) || !decl) {
        if (!modkit::read(weapon + g_code.weapon_decl, &decl) || !decl) return orig;
    }
    int wtype = -1, level = 0;
    if (!table_matches(decl, &wtype)) return orig;
    if (!modkit::read(weapon + g_code.weapon_accuracy_level, &level) || level < 1 || level > 5) return orig;
    int difficulty = -1, type = -1;
    int want = wanted_now(&difficulty, &type);
    float out = want == 1 ? ACCURACY_BOOSTED[level - 1] : orig;
    if (wtype != last_wtype || level != last_level || difficulty != last_diff || type != last_type ||
        want != last_want) {
        modkit::log::line(1, "accuracy (%s, level %d): difficulty %d, game type %d, coneScale %.2f (%s)",
                          wtype == WEAPON_TYPE_HANDGUN ? "handgun" : "magnum", level, difficulty, type, out,
                          want == 1   ? "boosted"
                          : want == 0 ? "game's own"
                                      : "game's own (game state unavailable)");
        last_wtype = wtype, last_level = level, last_diff = difficulty, last_type = type, last_want = want;
    }
    return out;
}

// the shifted spread angle for upgrade level 1 to 5 in the language's own format; nullptr for any other language or
// level. degree sign is UTF-8 U+00B0 (0xc2 0xb0), matching strings/*/skill_menu.lang.
static const char *accuracy_text(int level, const char *lang) {
    static const char *const DOT[5] = {"4.0\xc2\xb0", "3.5\xc2\xb0", "3.0\xc2\xb0", "2.5\xc2\xb0", "1.5\xc2\xb0"};
    static const char *const COMMA[5] = {"4,0\xc2\xb0", "3,5\xc2\xb0", "3,0\xc2\xb0", "2,5\xc2\xb0", "1,5\xc2\xb0"};
    if (!lang || level < 1 || level > 5) return nullptr;
    if (!strcmp(lang, "english") || !strcmp(lang, "russian") || !strcmp(lang, "polish")) return DOT[level - 1];
    if (!strcmp(lang, "french") || !strcmp(lang, "italian") || !strcmp(lang, "german") || !strcmp(lang, "spanish"))
        return COMMA[level - 1];
    return nullptr;
}

// returns the 1-based upgrade level if key is a Handgun or Magnum accuracy value/percent key, else 0
static int accuracy_key_level(const char *key) {
    if (!key) return 0;
    size_t n = 0;
    if (!strncmp(key, HANDGUN_KEY, sizeof HANDGUN_KEY - 1)) n = sizeof HANDGUN_KEY - 1;
    else if (!strncmp(key, MAGNUM_KEY, sizeof MAGNUM_KEY - 1)) n = sizeof MAGNUM_KEY - 1;
    else return 0;
    int lv = key[n] - '0';
    if (lv < 1 || lv > 5) return 0;
    if (strcmp(key + n + 1, "_value") && strcmp(key + n + 1, "_percent")) return 0;
    return lv;
}

static const char *rewrite_key(const char *key, const char *lang) {
    int lv = accuracy_key_level(key);
    if (!lv) return nullptr;
    int difficulty = -1, type = -1;
    if (wanted_now(&difficulty, &type) != 1) return nullptr;
    const char *t = accuracy_text(lv, lang);
    static bool logged;
    if (!logged) {
        logged = true;
        modkit::log::line(1, "upgrade screen: accuracy angles %s (%s)", t ? "shifted (-1.0 deg)" : "left", lang);
    }
    return t;
}

bool install(const AccuracyCode &code, const SkillMenuCode &menu, const Settings &s) {
    if (!code.ok) return false;
    g_setting = s.extra_base_accuracy;
    g_code = code;
    bool ok = modkit::detour(code.cone_scale, CONE_SCALE_MOVED, (const void *)h_cone_scale, (void **)&o_cone_scale);
    modkit::log::line(1, ok ? (g_setting == 2 ? "accuracy on (every difficulty)" : "accuracy on (Casual and Survival)")
                            : "couldn't wrap the accuracy getter; accuracy as the game has it");
    if (!ok) return false;
    skill_menu::Status st = skill_menu::attach(menu, rewrite_key);
    if (st == skill_menu::MISMATCH) {
        modkit::log::line(1, "upgrade screen: %s; its accuracy angles as the game has them",
                          menu.why[0] ? menu.why : "not resolved");
        return true;
    }
    modkit::log::line(1, st == skill_menu::ATTACHED
                             ? "upgrade screen's accuracy angles follow the accuracy boost"
                             : "couldn't wrap the upgrade screen's text; its accuracy angles as the game has them");
    return true;
}

}  // namespace tew::accuracy
