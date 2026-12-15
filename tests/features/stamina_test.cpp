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

static constexpr int TEST_PLAYER_UPGRADES = 0x8b08;
static constexpr int TEST_PLAYER_STAMINA_LEVEL = 0x8b28;
static constexpr int TEST_DECL_STAMINA_LIST = 0xa8;
static constexpr int TEST_DECL_STAMINA_NUM = 0xb0;

static void set_stamina_offsets() {
    stamina::g_code = {};
    stamina::g_code.ok = true;
    stamina::g_code.player_upgrades = TEST_PLAYER_UPGRADES;
    stamina::g_code.player_stamina_level = TEST_PLAYER_STAMINA_LEVEL;
    stamina::g_code.decl_stamina_list = TEST_DECL_STAMINA_LIST;
    stamina::g_code.decl_stamina_num = TEST_DECL_STAMINA_NUM;
}

// a made-up player whose loaded upgrade table is table, and a stand-in for the game's stamina function: the loaded
// table's entry for the player's level, as it reads it
static uint8_t g_player[TEST_PLAYER_STAMINA_LEVEL + 8], g_decl[TEST_DECL_STAMINA_NUM + 8];
static float g_table[5];
static void make_player(int num, int level, const float *table) {
    uint8_t *dp = g_decl;
    float *tp = g_table;
    memcpy(g_player + TEST_PLAYER_UPGRADES, &dp, 8);
    memcpy(g_decl + TEST_DECL_STAMINA_LIST, &tp, 8);
    memcpy(g_decl + TEST_DECL_STAMINA_NUM, &num, 4);
    memcpy(g_player + TEST_PLAYER_STAMINA_LEVEL, &level, 4);
    memcpy(g_table, table, sizeof g_table);
}
static float stamina_add_stand_in(void *player) {
    uint8_t *decl;
    float *lv;
    int n, level;
    memcpy(&decl, (uint8_t *)player + TEST_PLAYER_UPGRADES, 8);
    memcpy(&n, decl + TEST_DECL_STAMINA_NUM, 4);
    if (n <= 0) return 0;
    memcpy(&lv, decl + TEST_DECL_STAMINA_LIST, 8);
    memcpy(&level, (uint8_t *)player + TEST_PLAYER_STAMINA_LEVEL, 4);
    return lv[level - 1];
}

static void stamina_table_follows_difficulty_and_story() {
    using stamina::STAMINA_GAME, stamina::STAMINA_NEWER;
    uint8_t *base = state_image();
    set_stamina_offsets();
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
    set_stamina_offsets();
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

static void upgrade_screen_key_answers() {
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
    for (const auto &k : keys) {
        stamina::g_newer = k.newer;
        const char *got = stamina::rewrite_key(k.key, k.lang);
        bool ok = k.want ? (got && !strcmp(got, k.want)) : (got == nullptr);
        char what[160];
        snprintf(what, sizeof what, "upgrade screen: %s: %s", k.what, got ? got : "(unchanged)");
        check(ok, what);
    }
    stamina::g_newer = false;
}

// ---- installing -----------------------------------------------------------------------------------------------------

static const uint8_t SKILL_PROLOGUE[5] = {0x48, 0x89, 0x5c, 0x24, 0x08};

static uint8_t *stamina_image(StaminaCode *sc, SkillMenuCode *mc, bool with_skill) {
    uint8_t *base = new_image(0x2000);
    put_call(base, 0x200, 0x100);
    *sc = {};
    sc->ok = true;
    sc->stamina_add = base + 0x100;
    sc->stamina_add_call = base + 0x200;
    sc->player_upgrades = TEST_PLAYER_UPGRADES;
    sc->player_stamina_level = TEST_PLAYER_STAMINA_LEVEL;
    sc->decl_stamina_list = TEST_DECL_STAMINA_LIST;
    sc->decl_stamina_num = TEST_DECL_STAMINA_NUM;
    *mc = {};
    if (with_skill) {
        memcpy(base + 0x400, SKILL_PROLOGUE, sizeof SKILL_PROLOGUE);
        mc->ok = true;
        mc->skill_key = base + 0x400;
        mc->sys_lang_str = base + 0x800;
    } else {
        snprintf(mc->why, sizeof mc->why, "skill_key anchor missing");
    }
    return base;
}

static void install_stamina() {
    StaminaCode bad = {};
    SkillMenuCode no_menu = {};
    check(!stamina::install(bad, no_menu, Settings()), "install: refuses unresolved StaminaCode");

    StaminaCode sc = {};
    SkillMenuCode mc = {};
    uint8_t *base = stamina_image(&sc, &mc, true);
    Settings s;
    s.stamina = 2;
    capture_log();
    bool ok = stamina::install(sc, mc, s);
    modkit::log::close();
    check(ok && call_reaches(sc.stamina_add_call, (const void *)stamina::h_stamina_add) &&
              stamina::o_stamina_add == (void *)sc.stamina_add && stamina::g_setting == 2,
          "install: the stamina call reaches h_stamina_add, which passes on to the game's");
    uint8_t *fn = mc.skill_key;
    int32_t rel;
    memcpy(&rel, fn + 1, 4);
    uint8_t *stub = fn + 5 + rel;
    uint64_t back;
    memcpy(&back, stub + 16 + 5 + 6, 8);
    check(fn[0] == 0xe9 && stub[0] == 0xff && stub[1] == 0x25 && !memcmp(stub + 16, SKILL_PROLOGUE, 5) &&
              back == (uint64_t)(fn + 5),
          "install: the upgrade screen's key function is detoured and the original runs on");
    check(strstr(g_log_text, " stamina on (every difficulty)\n") &&
              strstr(g_log_text, " upgrade screen's sprint times follow the stamina table\n"),
          "install: logs \"stamina on (every difficulty)\" and the upgrade screen's line");
    VirtualFree(base, 0, MEM_RELEASE);

    uint8_t *plain = stamina_image(&sc, &mc, false);
    s.stamina = 1;
    capture_log();
    ok = stamina::install(sc, mc, s);
    modkit::log::close();
    check(ok && call_reaches(sc.stamina_add_call, (const void *)stamina::h_stamina_add) && plain[0x400] == 0 &&
              strstr(g_log_text, " stamina on (Casual and Survival)\n") &&
              strstr(g_log_text, " upgrade screen: skill_key anchor missing"),
          "install: without the upgrade screen's code, stamina alone, logged as such");
    VirtualFree(plain, 0, MEM_RELEASE);
    stamina::g_setting = 1;
}

static const modkit::test::Case CASES[] = {
    CASE(stamina_table_follows_difficulty_and_story),
    CASE(stamina_leaves_an_unknown_table),
    CASE(upgrade_text_by_language),
    CASE(upgrade_screen_key_answers),
    CASE(install_stamina),
};

int main(int argc, char **argv) { return modkit::test::run(CASES, argc, argv); }
