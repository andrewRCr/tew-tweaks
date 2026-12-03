// SPDX-License-Identifier: MIT

// stamina_test.cpp: tests of stamina, and the upgrade screen's sprint times (features/stamina.cpp)
//
//   stamina_test.exe [case ...]
//
// stamina.cpp is compiled into this file, so a case can reach its own state

#include "features/stamina.cpp"

#include "../fakes.h"
#include "arc-modkit/test.h"

using namespace tew;
using modkit::test::check;

// ---- stamina --------------------------------------------------------------------------------------------------------

static void stamina_code_match_and_redirect() {
    uint8_t *base = new_image(STATE_IMAGE);
    check(!stamina_code_matches(base), "stamina: an empty image doesn't match");
    memcpy(base + RVA_STAMINA_ADD, SIG_STAMINA_ADD, sizeof SIG_STAMINA_ADD);
    memcpy(base + RVA_DIFFICULTY, SIG_DIFFICULTY, sizeof SIG_DIFFICULTY);
    memcpy(base + RVA_GAME_TYPE, SIG_GAME_TYPE, sizeof SIG_GAME_TYPE);
    uint64_t slot = (uint64_t)(base + RVA_DIFFICULTY);
    memcpy(base + RVA_GAME_VTABLE + 8 * SLOT_DIFFICULTY, &slot, 8);
    slot = (uint64_t)(base + RVA_GAME_TYPE);
    memcpy(base + RVA_GAME_VTABLE + 8 * SLOT_GAME_TYPE, &slot, 8);
    put_sig_call(base, RVA_STAMINA_ADD_CALL, SIG_STAMINA_ADD_CALL, sizeof SIG_STAMINA_ADD_CALL, RVA_STAMINA_ADD + 4);
    check(!stamina_code_matches(base), "stamina: a call aimed elsewhere doesn't match");
    put_sig_call(base, RVA_STAMINA_ADD_CALL, SIG_STAMINA_ADD_CALL, sizeof SIG_STAMINA_ADD_CALL, RVA_STAMINA_ADD);
    check(stamina_code_matches(base), "stamina: the expected code matches");
    slot = (uint64_t)(base + RVA_GAME_TYPE + 1);
    memcpy(base + RVA_GAME_VTABLE + 8 * SLOT_GAME_TYPE, &slot, 8);
    check(!stamina_code_matches(base), "stamina: a vtable slot pointing elsewhere doesn't match");
    slot = (uint64_t)(base + RVA_GAME_TYPE);
    memcpy(base + RVA_GAME_VTABLE + 8 * SLOT_GAME_TYPE, &slot, 8);
    check(modkit::redirect_call(base + RVA_STAMINA_ADD_CALL, (const void *)stamina::h_stamina_add) &&
              !stamina_code_matches(base),
          "stamina: redirect the call; it no longer matches");
    VirtualFree(base, 0, MEM_RELEASE);
}

// a made-up player whose loaded upgrade table is table, and a stand-in for the game's stamina function: the loaded
// table's entry for the player's level, as it reads it
static uint8_t g_player[PLAYER_STAMINA_LEVEL + 8], g_decl[DECL_STAMINA_NUM + 8];
static float g_table[5];
static void make_player(int num, int level, const float *table) {
    uint8_t *dp = g_decl;
    float *tp = g_table;
    memcpy(g_player + PLAYER_UPGRADES, &dp, 8);
    memcpy(g_decl + DECL_STAMINA_LIST, &tp, 8);
    memcpy(g_decl + DECL_STAMINA_NUM, &num, 4);
    memcpy(g_player + PLAYER_STAMINA_LEVEL, &level, 4);
    memcpy(g_table, table, sizeof g_table);
}
static float stamina_add_stand_in(void *player) {
    uint8_t *decl;
    float *lv;
    int n, level;
    memcpy(&decl, (uint8_t *)player + PLAYER_UPGRADES, 8);
    memcpy(&n, decl + DECL_STAMINA_NUM, 4);
    if (n <= 0) return 0;
    memcpy(&lv, decl + DECL_STAMINA_LIST, 8);
    memcpy(&level, (uint8_t *)player + PLAYER_STAMINA_LEVEL, 4);
    return lv[level - 1];
}

static void stamina_table_follows_difficulty_and_story() {
    using stamina::STAMINA_GAME, stamina::STAMINA_NEWER;
    uint8_t *base = state_image();
    stamina::o_stamina_add = stamina_add_stand_in;
    struct {
        const char *what;
        int setting, difficulty, type, num, level, game_set;
        const float *before, *after;
        float add;
    } cases[] = {
        {"Casual, main story: the newer version's table", 1, 0, 0, 5, 1, 1, STAMINA_GAME, STAMINA_NEWER, 2},
        {"Survival: the newer version's", 1, 1, 0, 5, 3, 1, STAMINA_NEWER, STAMINA_NEWER, 5},
        {"Nightmare: back to the game's own", 1, 2, 0, 5, 1, 1, STAMINA_NEWER, STAMINA_GAME, 0},
        {"AKUMU: the game's own", 1, 3, 0, 5, 5, 1, STAMINA_GAME, STAMINA_GAME, 7},
        {"every difficulty asked for, Nightmare: the newer version's", 2, 2, 0, 5, 1, 1, STAMINA_GAME, STAMINA_NEWER,
         2},
        {"every difficulty asked for, AKUMU: the newer version's", 2, 3, 0, 5, 2, 1, STAMINA_GAME, STAMINA_NEWER, 3},
        {"a DLC on Casual: the game's own", 1, 0, 3, 5, 1, 1, STAMINA_NEWER, STAMINA_GAME, 0},
        {"no game object: left as it is", 1, 0, 0, 5, 1, 0, STAMINA_GAME, STAMINA_GAME, 0},
        {"a table of 4: left as it is", 1, 0, 0, 4, 1, 1, STAMINA_GAME, STAMINA_GAME, 0},
    };
    for (const auto &c : cases) {
        stamina::g_setting = c.setting;
        game_says(base, c.difficulty, c.type, c.game_set);
        make_player(c.num, c.level, c.before);
        float add = stamina::h_stamina_add(g_player);
        char what[160];
        snprintf(what, sizeof what, "stamina: %s (level %d adds %.0f)", c.what, c.level, add);
        check(!memcmp(g_table, c.after, sizeof g_table) && close_to(add, c.add) &&
                  stamina::g_newer == !memcmp(g_table, STAMINA_NEWER, sizeof g_table),
              what);
    }
    stamina::g_setting = 1;
    VirtualFree(base, 0, MEM_RELEASE);
}

static void stamina_leaves_an_unknown_table() {  // a table that is neither of the two: never written
    static const float other[5] = {0, 1, 3, 5, 8};
    uint8_t *base = state_image();
    stamina::o_stamina_add = stamina_add_stand_in;
    stamina::g_setting = 1;
    game_says(base, 0, 0, true);
    make_player(5, 1, other);
    stamina::h_stamina_add(g_player);
    check(!memcmp(g_table, other, sizeof g_table), "stamina: an unknown table is left as it is");
    VirtualFree(base, 0, MEM_RELEASE);
}

// ---- the upgrade screen ------------------------------------------------------------------------------------------

static void upgrade_text_by_language() {
    char buf[24];
    const char *t1 = stamina::stamina_text(1, "english", buf, sizeof buf);
    check(t1 && !strcmp(t1, "5.0s"), "upgrade text: english level 1 is 5.0s");
    check(!strcmp(stamina::stamina_text(5, "english", buf, sizeof buf), "12.0s+"),
          "upgrade text: english level 5 is 12.0s+");
    check(!strcmp(stamina::stamina_text(4, "french", buf, sizeof buf), "10,0s"),
          "upgrade text: french level 4 is 10,0s");
    check(!strcmp(stamina::stamina_text(2, "russian", buf, sizeof buf), "6.0 \xd1\x81"),
          "upgrade text: russian level 2 is 6.0 (Cyrillic s)");
    check(!strcmp(stamina::stamina_text(5, "polish", buf, sizeof buf), "12.0 s+"),
          "upgrade text: polish level 5 is 12.0 s+");
    check(!stamina::stamina_text(1, "japanese", buf, sizeof buf) &&
              !stamina::stamina_text(0, "english", buf, sizeof buf) &&
              !stamina::stamina_text(6, "english", buf, sizeof buf),
          "upgrade text: another language, or a level outside 1 to 5: none");
}

static const size_t UPGRADE_IMAGE = RVA_SYS_LANG + 0x1000;

static void upgrade_screen_code_match() {
    uint8_t *base = new_image(UPGRADE_IMAGE);
    check(!skill_code_matches(base), "upgrade screen: an empty image doesn't match");
    memcpy(base + RVA_SKILL_KEY, SIG_SKILL_KEY, sizeof SIG_SKILL_KEY);
    int32_t rel = (int32_t)(RVA_SKILL_FMT - (RVA_SKILL_KEY_FMT + 7));
    uint8_t lea[7] = {0x48, 0x8d, 0x15};
    memcpy(lea + 3, &rel, 4);
    memcpy(base + RVA_SKILL_KEY_FMT, lea, 7);
    check(!skill_code_matches(base), "upgrade screen: no key format: doesn't match");
    memcpy(base + RVA_SKILL_FMT, SKILL_FMT, sizeof SKILL_FMT);
    check(skill_code_matches(base), "upgrade screen: the expected code matches");
    VirtualFree(base, 0, MEM_RELEASE);
}

static const char *g_key;

static void upgrade_screen_key_answers() {
    // a stand-in key function, starting with the game's own first instruction: it returns the key set below
    uint8_t *base = new_image(UPGRADE_IMAGE);
    stamina::g_base = base;
    uint8_t *fn = modkit::alloc_near((const void *)stamina::stamina_text);
    uint8_t code[] = {0x48, 0x89, 0x5c, 0x24, 0x08, 0x48, 0xb8, 0, 0, 0, 0, 0, 0, 0, 0, 0x48, 0x8b, 0x00, 0xc3};
    uint64_t pk = (uint64_t)&g_key;
    memcpy(code + 7, &pk, 8);  // mov rax, &g_key; mov rax, [rax]; ret
    memcpy(fn, code, sizeof code);
    check(modkit::detour(fn, 5, (const void *)stamina::h_skill_key, (void **)&stamina::o_skill_key) && fn[0] == 0xe9,
          "upgrade screen: the key function is wrapped");
    static char lang[16] = "english";
    char *lp = lang;
    memcpy(base + RVA_SYS_LANG + 8, &lp, 8);
    struct {
        const char *what, *key;
        int newer;
        const char *lang, *want;
    } keys[] = {
        {"newer table, level 1's time", "#str_skillmenu_text_ability_stamina_lv1_value", 1, "english", "5.0s"},
        {"newer table, level 3's time (percent)", "#str_skillmenu_text_ability_stamina_lv3_percent", 1, "english",
         "8.0s"},
        {"newer table, in German", "#str_skillmenu_text_ability_stamina_lv4_value", 1, "german", "10,0s"},
        {"newer table, the increase: the game's", "#str_skillmenu_text_ability_stamina_lv2_increase", 1, "english",
         nullptr},
        {"newer table, health: the game's", "#str_skillmenu_text_ability_life_lv1_value", 1, "english", nullptr},
        {"newer table, a language it lacks: the game's", "#str_skillmenu_text_ability_stamina_lv1_value", 1,
         "japanese", nullptr},
        {"the game's table: the game's", "#str_skillmenu_text_ability_stamina_lv1_value", 0, "english", nullptr},
    };
    typedef const char *(*key_fn)(void *, int, int, int, int);
    for (const auto &k : keys) {
        g_key = k.key;
        stamina::g_newer = k.newer;
        snprintf(lang, sizeof lang, "%s", k.lang);
        const char *got = ((key_fn)(void *)fn)(nullptr, 0, 1, 0, 0);
        const char *want = k.want ? k.want : k.key;
        char what[160];
        snprintf(what, sizeof what, "upgrade screen: %s: %s", k.what, got ? got : "(null)");
        check(got && !strcmp(got, want), what);
    }
    stamina::g_newer = false;
    VirtualFree(fn, 0, MEM_RELEASE);
    VirtualFree(base, 0, MEM_RELEASE);
}

// ---- installing -----------------------------------------------------------------------------------------------------

// each part's install() on a made-up image holding the expected code, as the start-up thread calls it once the code
// checks pass: every patched call or function start is followed to the handler it should reach, and the log line is
// the one the C build wrote in game with the same settings

static uint8_t *stamina_image(bool with_skill) {
    uint8_t *base = new_image(STATE_IMAGE);
    memcpy(base + RVA_STAMINA_ADD, SIG_STAMINA_ADD, sizeof SIG_STAMINA_ADD);
    memcpy(base + RVA_DIFFICULTY, SIG_DIFFICULTY, sizeof SIG_DIFFICULTY);
    memcpy(base + RVA_GAME_TYPE, SIG_GAME_TYPE, sizeof SIG_GAME_TYPE);
    uint64_t slot = (uint64_t)(base + RVA_DIFFICULTY);
    memcpy(base + RVA_GAME_VTABLE + 8 * SLOT_DIFFICULTY, &slot, 8);
    slot = (uint64_t)(base + RVA_GAME_TYPE);
    memcpy(base + RVA_GAME_VTABLE + 8 * SLOT_GAME_TYPE, &slot, 8);
    put_sig_call(base, RVA_STAMINA_ADD_CALL, SIG_STAMINA_ADD_CALL, sizeof SIG_STAMINA_ADD_CALL, RVA_STAMINA_ADD);
    if (with_skill) {
        memcpy(base + RVA_SKILL_KEY, SIG_SKILL_KEY, sizeof SIG_SKILL_KEY);
        int32_t rel = (int32_t)(RVA_SKILL_FMT - (RVA_SKILL_KEY_FMT + 7));
        uint8_t lea[7] = {0x48, 0x8d, 0x15};
        memcpy(lea + 3, &rel, 4);
        memcpy(base + RVA_SKILL_KEY_FMT, lea, 7);
        memcpy(base + RVA_SKILL_FMT, SKILL_FMT, sizeof SKILL_FMT);
    }
    return base;
}

static void install_stamina() {
    uint8_t *base = stamina_image(true);
    check(stamina_code_matches(base) && skill_code_matches(base), "install: the made-up stamina image matches");
    Settings s;
    s.stamina = 2;
    capture_log();
    bool ok = stamina::install(base, s);
    modkit::log::close();
    check(ok && call_reaches(base + RVA_STAMINA_ADD_CALL, (const void *)stamina::h_stamina_add) &&
              stamina::o_stamina_add == (void *)(base + RVA_STAMINA_ADD) && stamina::g_setting == 2,
          "install: the stamina call reaches h_stamina_add, which passes on to the game's");
    // the key function's start: a jump to a stub that jumps to h_skill_key; o_skill_key runs the moved instruction,
    // then jumps back past it
    uint8_t *fn = base + RVA_SKILL_KEY, *stub;
    int32_t rel;
    memcpy(&rel, fn + 1, 4);
    stub = fn + 5 + rel;
    uint64_t to, back;
    memcpy(&to, stub + 6, 8);
    memcpy(&back, stub + 16 + 5 + 6, 8);
    check(fn[0] == 0xe9 && stub[0] == 0xff && stub[1] == 0x25 && to == (uint64_t)stamina::h_skill_key &&
              (uint8_t *)(void *)stamina::o_skill_key == stub + 16 && !memcmp(stub + 16, SIG_SKILL_KEY, 5) &&
              back == (uint64_t)(fn + 5),
          "install: the upgrade screen's key function reaches h_skill_key, and the original runs on");
    check(strstr(g_log_text, " stamina on (every difficulty)\n") &&
              strstr(g_log_text, " upgrade screen's sprint times follow the stamina table\n"),
          "install: logs \"stamina on (every difficulty)\" and the upgrade screen's line");

    uint8_t *plain = stamina_image(false);
    s.stamina = 1;
    capture_log();
    ok = stamina::install(plain, s);
    modkit::log::close();
    check(ok && call_reaches(plain + RVA_STAMINA_ADD_CALL, (const void *)stamina::h_stamina_add) &&
              plain[RVA_SKILL_KEY] == 0 && strstr(g_log_text, " stamina on (Casual and Survival)\n") &&
              strstr(g_log_text, " upgrade screen code differs"),
          "install: without the upgrade screen's code, stamina alone, logged as such");
    stamina::g_setting = 1;
}

static const modkit::test::Case CASES[] = {
    CASE(stamina_code_match_and_redirect),
    CASE(stamina_table_follows_difficulty_and_story),
    CASE(stamina_leaves_an_unknown_table),
    CASE(upgrade_text_by_language),
    CASE(upgrade_screen_code_match),
    CASE(upgrade_screen_key_answers),
    CASE(install_stamina),
};

int main(int argc, char **argv) { return modkit::test::run(CASES, argc, argv); }
