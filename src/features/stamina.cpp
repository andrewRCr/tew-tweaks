// SPDX-License-Identifier: MIT

// stamina.cpp: stamina, and the upgrade screen's sprint times
//
// the player's sprint setup (game.h has its address; it runs once as a level loads) sets the sprint's
// full-speed time to pm_sprintFullSpeedTime (3 s) plus the stamina upgrade's added seconds, and its total to
// pm_sprintMaxTime (5 s) plus 1.25 times them. the added seconds come from the upgrade table the game loads
// (player/upgradesettingbase: 0, 1, 3, 5, 7 for levels 1 to 5), read through one small function. the game's newer PC
// version (read from the Microsoft Store's, 1.4.0.0) has the same table, setup and settings, and one change: in one of
// the player's functions (its vtable slot 229), in the main story (not a DLC) and on Casual or Survival, and with a new
// setting of its own on (g_difficulty_super_easy, on by default), it writes 2, 3, 5, 7, 9 over the loaded table, so
// every level sprints 2 s longer at full speed (5 s before any upgrade) and has 2.5 s more stamina in all. here the
// setup's call to that function is redirected: before the game reads the table, the table is set to the one the current
// game calls for, by the same checks (the game's own difficulty and game-type functions), and set back when they no
// longer hold, since the loaded table outlives a change of difficulty.
//
// the upgrade screen. its sprint times are text in the game's language files ("3.0s" for level 1 and so on, under
// "#str_skillmenu_text_ability_stamina_lv1_value"), not worked out from the table, so on their own they keep the old
// times. the newer version adds a second set of entries, 2 s more and each language writing the number its own way
// (5.0s, 6.0s, 8.0s, 10.0s, 12.0s+ in English), and uses them while its table applies. the menu asks one function
// for each entry's key and hands the key to its Flash UI, which shows the text a key names and any other text as it
// is. that function is wrapped: while the newer table is set, the stamina levels' time keys are answered with the
// newer version's text for the game's language (sys_lang).

#include "features/stamina.h"

#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <stdio.h>
#include <string.h>

#include "core/game.h"
#include "core/game_state.h"
#include "arc-modkit/hook.h"
#include "arc-modkit/log.h"
#include "arc-modkit/mem.h"

namespace tew::stamina {

static const float STAMINA_GAME[5] = {0, 1, 3, 5, 7};   // the loaded table, as this version leaves it
static const float STAMINA_NEWER[5] = {2, 3, 5, 7, 9};  // as the newer version sets it
static const char STAMINA_KEY[] = "#str_skillmenu_text_ability_stamina_lv";

typedef float (*stamina_add_fn)(void *player);
typedef const char *(*skill_key_fn)(void *menu, int suffix, int item, int level, int sub);

static int g_setting = 1;  // Settings::stamina
static uint8_t *g_base;
static stamina_add_fn o_stamina_add;
static skill_key_fn o_skill_key;
static volatile bool g_newer;  // the loaded table is the newer version's, as last seen by the sprint setup
static char g_text[5][24];

// the newer version's table applies: in the main story, on Casual or Survival, or on every difficulty with
// extra_base=all (setting 2). off (setting 0) is never asked.
static bool wanted(int difficulty, int type, int setting) {
    return type == 0 && (setting == 2 || difficulty <= 1);
}

// 1 if the newer version's table applies now, 0 if not, -1 if the game can't be asked
static int wanted_now(int *difficulty, int *type) {
    if (!game_state::read(difficulty, type)) return -1;
    return wanted(*difficulty, *type, g_setting);
}

static float h_stamina_add(uint8_t *player) {
    static int last_want = -2, last_difficulty = -2, last_type = -2, last_level = -2, last_set = -2;
    static LONG calls;
    uint8_t *decl = nullptr;
    float *lv = nullptr, cur[5];
    int n = 0, level = 0, set = -1, difficulty = -1, type = -1, want = -1;
    InterlockedIncrement(&calls);
    if (modkit::read(player + PLAYER_UPGRADES, &decl) && decl && modkit::read(decl + DECL_STAMINA_LIST, &lv) && lv &&
        modkit::read(decl + DECL_STAMINA_NUM, &n) && n == 5 && modkit::read(lv, cur, sizeof cur)) {
        want = wanted_now(&difficulty, &type);
        bool is_game = !memcmp(cur, STAMINA_GAME, sizeof cur), is_newer = !memcmp(cur, STAMINA_NEWER, sizeof cur);
        if (want >= 0 && (is_game || is_newer)) {
            const float *to = want ? STAMINA_NEWER : STAMINA_GAME;
            if (memcmp(cur, to, sizeof cur)) memcpy(lv, to, sizeof cur);
            set = want;
        }
        g_newer = set >= 0 ? set == 1 : is_newer;
    }
    modkit::read(player + PLAYER_STAMINA_LEVEL, &level);
    if (want != last_want || difficulty != last_difficulty || type != last_type || level != last_level ||
        set != last_set) {
        modkit::log::line(1, "stamina setup (call %ld): difficulty %d, game type %d, stamina level %d, table %s", calls,
                          difficulty, type, level,
                          set == 1   ? "the newer version's (2 3 5 7 9)"
                          : set == 0 ? "the game's own (0 1 3 5 7)"
                                     : "left as it is (not one of the two known, or the game couldn't be checked)");
        last_want = want, last_difficulty = difficulty, last_type = type, last_level = level, last_set = set;
    }
    return o_stamina_add(player);
}

// the newer version's sprint time for upgrade level 1 to 5 as its text in a language has it; nullptr for any other
// language or level
static const char *stamina_text(int level, const char *lang, char *out, size_t size) {
    static const int secs[5] = {5, 6, 8, 10, 12};
    const char *fmt = nullptr;
    if (!strcmp(lang, "english")) fmt = "%d.0s%s";
    else if (!strcmp(lang, "french") || !strcmp(lang, "italian") || !strcmp(lang, "german") ||
             !strcmp(lang, "spanish"))
        fmt = "%d,0s%s";
    else if (!strcmp(lang, "russian")) fmt = "%d.0 \xd1\x81%s";  // "с", Cyrillic
    else if (!strcmp(lang, "polish")) fmt = "%d.0 s%s";
    if (!fmt || level < 1 || level > 5) return nullptr;
    snprintf(out, size, fmt, secs[level - 1], level == 5 ? "+" : "");
    return out;
}

static const char *h_skill_key(void *menu, int suffix, int item, int level, int sub) {
    const char *key = o_skill_key(menu, suffix, item, level, sub);
    size_t n = sizeof STAMINA_KEY - 1;
    if (!g_newer || !key || strncmp(key, STAMINA_KEY, n)) return key;
    int lv = key[n] - '0';
    if (lv < 1 || lv > 5 || (strcmp(key + n + 1, "_value") && strcmp(key + n + 1, "_percent"))) return key;
    char lang[16] = "";
    const char *text = nullptr;
    if (modkit::read(g_base + RVA_SYS_LANG + 8, &text) && text) modkit::read(text, lang, sizeof lang - 1);
    const char *t = stamina_text(lv, lang, g_text[lv - 1], sizeof g_text[0]);
    static bool logged;
    if (!logged) {
        logged = true;
        modkit::log::line(1, "upgrade screen: stamina times %s (%s)", t ? "as the newer version's" : "left", lang);
    }
    return t ? t : key;
}

bool install(uint8_t *base, const Settings &s) {
    g_setting = s.stamina;
    g_base = base;
    o_stamina_add = (stamina_add_fn)(void *)(base + RVA_STAMINA_ADD);
    bool ok = modkit::redirect_call(base + RVA_STAMINA_ADD_CALL, (const void *)h_stamina_add);
    modkit::log::line(1, ok ? (g_setting == 2 ? "stamina on (every difficulty)" : "stamina on (Casual and Survival)")
                            : "couldn't redirect the stamina call; stamina as the game has it");
    if (!ok) return false;
    if (!skill_code_matches(base)) {
        modkit::log::line(1, "upgrade screen code differs from the supported version; its sprint times as the game "
                             "has them");
        return true;
    }
    bool wrapped = modkit::detour(base + RVA_SKILL_KEY, 5, (const void *)h_skill_key, (void **)&o_skill_key);
    modkit::log::line(1, wrapped ? "upgrade screen's sprint times follow the stamina table"
                                 : "couldn't wrap the upgrade screen's text; its sprint times as the game has them");
    return true;
}

}  // namespace tew::stamina
