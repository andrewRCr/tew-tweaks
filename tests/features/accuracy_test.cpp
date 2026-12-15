// SPDX-License-Identifier: MIT

// accuracy_test.cpp: tests of Handgun and Magnum base accuracy boost (features/accuracy.cpp)
//
//   accuracy_test.exe [case ...]
//
// accuracy.cpp is compiled into this file, so a case can reach its own state

#include "features/accuracy.cpp"

#include "../fakes.h"
#include "arc-modkit/test.h"
#include "features/stamina.h"

using namespace tew;
using modkit::test::check;

// ---- made-up weapon and coneScale stand-in --------------------------------------------------------------------------

static constexpr int TEST_WEAPON_UPGRADE_DECL = 0x98;
static constexpr int TEST_WEAPON_DECL = 8;
static constexpr int TEST_WEAPON_ACCURACY_LEVEL = 0x80;
static constexpr int TEST_DECL_UPGRADE_SETTINGS = 0x2a8;
static constexpr int TEST_UPGRADE_ACCURACY_LIST = 0x78;
static constexpr int TEST_UPGRADE_ACCURACY_NUM = 0x80;

static void set_accuracy_offsets() {
    accuracy::g_code = {};
    accuracy::g_code.ok = true;
    accuracy::g_code.weapon_upgrade_decl = TEST_WEAPON_UPGRADE_DECL;
    accuracy::g_code.weapon_decl = TEST_WEAPON_DECL;
    accuracy::g_code.weapon_accuracy_level = TEST_WEAPON_ACCURACY_LEVEL;
    accuracy::g_code.decl_upgrade_settings = TEST_DECL_UPGRADE_SETTINGS;
    accuracy::g_code.upgrade_accuracy_list = TEST_UPGRADE_ACCURACY_LIST;
    accuracy::g_code.upgrade_accuracy_num = TEST_UPGRADE_ACCURACY_NUM;
}

struct FakeAccEntry {
    float cone_scale;
    float add_spread;
};

static uint8_t g_weapon[0xb0], g_wdecl[DECL_WEAPON_TYPE + 8];
static FakeAccEntry g_entries[5];

static void make_weapon(int weapon_type, int num, int level, const float *scales, bool use_upgrade_slot = true) {
    memset(g_weapon, 0, sizeof g_weapon);
    memset(g_wdecl, 0, sizeof g_wdecl);
    for (int i = 0; i < 5; i++) {
        g_entries[i].cone_scale = scales[i];
        g_entries[i].add_spread = 0.0f;
    }
    uint8_t *dp = g_wdecl;
    FakeAccEntry *ep = g_entries;
    memcpy(g_weapon + (use_upgrade_slot ? TEST_WEAPON_UPGRADE_DECL : TEST_WEAPON_DECL), &dp, 8);
    memcpy(g_weapon + TEST_WEAPON_ACCURACY_LEVEL, &level, 4);
    memcpy(g_wdecl + TEST_DECL_UPGRADE_SETTINGS + TEST_UPGRADE_ACCURACY_LIST, &ep, 8);
    memcpy(g_wdecl + TEST_DECL_UPGRADE_SETTINGS + TEST_UPGRADE_ACCURACY_NUM, &num, 4);
    memcpy(g_wdecl + DECL_WEAPON_TYPE, &weapon_type, 4);
}

static float cone_scale_stand_in(void *weapon) {
    const uint8_t *w = (const uint8_t *)weapon;
    const uint8_t *decl = nullptr;
    memcpy(&decl, w + TEST_WEAPON_UPGRADE_DECL, 8);
    if (!decl) memcpy(&decl, w + TEST_WEAPON_DECL, 8);
    if (!decl) return 1.0f;
    int num = 0, level = 0;
    memcpy(&num, decl + TEST_DECL_UPGRADE_SETTINGS + TEST_UPGRADE_ACCURACY_NUM, 4);
    if (num <= 0) return 1.0f;
    FakeAccEntry *list = nullptr;
    memcpy(&list, decl + TEST_DECL_UPGRADE_SETTINGS + TEST_UPGRADE_ACCURACY_LIST, 8);
    memcpy(&level, w + TEST_WEAPON_ACCURACY_LEVEL, 4);
    if (level < 1 || level > num) return 1.0f;
    return list[level - 1].cone_scale;
}

static void accuracy_curve_follows_difficulty_story_and_weapon() {
    using accuracy::ACCURACY_BOOSTED, accuracy::ACCURACY_GAME;
    static const float shotgun_table[5] = {1.0f, 0.9f, 0.8f, 0.7f, 0.6f};
    uint8_t *base = state_image();
    set_accuracy_offsets();
    accuracy::o_cone_scale = cone_scale_stand_in;

    // every level 1..5 for Handgun and Magnum on Survival
    accuracy::g_setting = 1;
    game_says(base, 1, 0, true);
    static const int wtypes[2] = {WEAPON_TYPE_HANDGUN, WEAPON_TYPE_MAGNUM};
    for (int wt : wtypes) {
        for (int lv = 1; lv <= 5; lv++) {
            make_weapon(wt, 5, lv, ACCURACY_GAME);
            float got = accuracy::h_cone_scale(g_weapon);
            char what[128];
            snprintf(what, sizeof what, "accuracy: %s level %d on Survival is %.2f (want %.2f)",
                     wt == WEAPON_TYPE_HANDGUN ? "handgun" : "magnum", lv, got, ACCURACY_BOOSTED[lv - 1]);
            check(close_to(got, ACCURACY_BOOSTED[lv - 1]), what);
        }
    }

    struct {
        const char *what;
        int setting, difficulty, type, wtype, num, level, game_set;
        const float *table;
        bool use_upgrade;
        float want;
    } cases[] = {
        {"Casual Handgun lv1: boosted", 1, 0, 0, WEAPON_TYPE_HANDGUN, 5, 1, 1, ACCURACY_GAME, true, 0.8f},
        {"Nightmare Handgun lv1 (casual_survival): game's own", 1, 2, 0, WEAPON_TYPE_HANDGUN, 5, 1, 1, ACCURACY_GAME,
         true, 1.0f},
        {"AKUMU Magnum lv5 (casual_survival): game's own", 1, 3, 0, WEAPON_TYPE_MAGNUM, 5, 5, 1, ACCURACY_GAME, true,
         0.5f},
        {"Nightmare Handgun lv1 (all): boosted", 2, 2, 0, WEAPON_TYPE_HANDGUN, 5, 1, 1, ACCURACY_GAME, true, 0.8f},
        {"AKUMU Magnum lv5 (all): boosted", 2, 3, 0, WEAPON_TYPE_MAGNUM, 5, 5, 1, ACCURACY_GAME, true, 0.3f},
        {"DLC on Casual: game's own", 2, 0, 1, WEAPON_TYPE_HANDGUN, 5, 1, 1, ACCURACY_GAME, true, 1.0f},
        {"no game object: game's own", 2, 0, 0, WEAPON_TYPE_HANDGUN, 5, 1, 0, ACCURACY_GAME, true, 1.0f},
        {"Shotgun: left untouched", 2, 0, 0, 1, 5, 1, 1, shotgun_table, true, 1.0f},
        {"Sniper Rifle (even with matching table): left untouched", 2, 0, 0, 2, 5, 1, 1, ACCURACY_GAME, true, 1.0f},
        {"Crossbow: left untouched", 2, 0, 0, 4, 5, 1, 1, ACCURACY_GAME, true, 1.0f},
        {"unknown table: left untouched", 2, 0, 0, WEAPON_TYPE_HANDGUN, 5, 1, 1, shotgun_table, true, 1.0f},
        {"4-entry table: left untouched", 2, 0, 0, WEAPON_TYPE_HANDGUN, 4, 1, 1, ACCURACY_GAME, true, 1.0f},
        {"decl fallback when upgrade slot null: boosted", 1, 0, 0, WEAPON_TYPE_HANDGUN, 5, 3, 1, ACCURACY_GAME, false,
         0.6f},
    };
    for (const auto &c : cases) {
        accuracy::g_setting = c.setting;
        game_says(base, c.difficulty, c.type, c.game_set);
        make_weapon(c.wtype, c.num, c.level, c.table, c.use_upgrade);
        float got = accuracy::h_cone_scale(g_weapon);
        char what[160];
        snprintf(what, sizeof what, "accuracy: %s (got %.2f, want %.2f)", c.what, got, c.want);
        check(close_to(got, c.want), what);
    }
    accuracy::g_setting = 1;
    VirtualFree(base, 0, MEM_RELEASE);
}

// ---- upgrade screen text --------------------------------------------------------------------------------------------

static void accuracy_text_by_language() {
    const char *en1 = accuracy::accuracy_text(1, "english");
    const char *en5 = accuracy::accuracy_text(5, "english");
    const char *fr2 = accuracy::accuracy_text(2, "french");
    const char *de4 = accuracy::accuracy_text(4, "german");
    const char *ru3 = accuracy::accuracy_text(3, "russian");
    const char *pl5 = accuracy::accuracy_text(5, "polish");
    check(en1 && !strcmp(en1, "4.0\xc2\xb0"), "accuracy text: english lv1 is 4.0 deg");
    check(en5 && !strcmp(en5, "1.5\xc2\xb0"), "accuracy text: english lv5 is 1.5 deg");
    check(fr2 && !strcmp(fr2, "3,5\xc2\xb0"), "accuracy text: french lv2 is 3,5 deg");
    check(de4 && !strcmp(de4, "2,5\xc2\xb0"), "accuracy text: german lv4 is 2,5 deg");
    check(ru3 && !strcmp(ru3, "3.0\xc2\xb0"), "accuracy text: russian lv3 is 3.0 deg");
    check(pl5 && !strcmp(pl5, "1.5\xc2\xb0"), "accuracy text: polish lv5 is 1.5 deg");
    check(!accuracy::accuracy_text(1, "japanese") && !accuracy::accuracy_text(0, "english") &&
              !accuracy::accuracy_text(6, "english"),
          "accuracy text: unknown language or out-of-range level returns null");
}

static void accuracy_upgrade_screen_keys() {
    uint8_t *base = state_image();
    struct {
        const char *what, *key, *lang, *want;
        int setting, difficulty, type;
    } cases[] = {
        {"handgun lv1 value on Survival", "#str_skillmenu_text_weapon_handgun_accuracy_lv1_value", "english",
         "4.0\xc2\xb0", 1, 1, 0},
        {"handgun lv5 percent in German", "#str_skillmenu_text_weapon_handgun_accuracy_lv5_percent", "german",
         "1,5\xc2\xb0", 1, 0, 0},
        {"magnum lv3 value on Survival", "#str_skillmenu_text_weapon_magnum_accuracy_lv3_value", "english",
         "3.0\xc2\xb0", 1, 1, 0},
        {"handgun lv2 increase stays game's", "#str_skillmenu_text_weapon_handgun_accuracy_lv2_increase", "english",
         nullptr, 1, 0, 0},
        {"shotgun accuracy untouched", "#str_skillmenu_text_weapon_shotgun_accuracy_lv1_value", "english", nullptr, 1,
         0, 0},
        {"stamina key untouched", "#str_skillmenu_text_ability_stamina_lv1_value", "english", nullptr, 1, 0, 0},
        {"Nightmare under casual_survival stays game's", "#str_skillmenu_text_weapon_handgun_accuracy_lv1_value",
         "english", nullptr, 1, 2, 0},
        {"Nightmare under all is shifted", "#str_skillmenu_text_weapon_magnum_accuracy_lv4_value", "english",
         "2.5\xc2\xb0", 2, 2, 0},
        {"DLC on Casual stays game's", "#str_skillmenu_text_weapon_handgun_accuracy_lv1_value", "english", nullptr, 2,
         0, 1},
    };
    for (const auto &c : cases) {
        accuracy::g_setting = c.setting;
        game_says(base, c.difficulty, c.type, true);
        const char *got = accuracy::rewrite_key(c.key, c.lang);
        bool ok = c.want ? (got && !strcmp(got, c.want)) : (got == nullptr);
        char what[160];
        snprintf(what, sizeof what, "accuracy menu: %s -> %s", c.what, got ? got : "(unchanged)");
        check(ok, what);
    }
    accuracy::g_setting = 1;
    VirtualFree(base, 0, MEM_RELEASE);
}

// ---- installing -----------------------------------------------------------------------------------------------------

static const uint8_t CONE_PROLOGUE[CONE_SCALE_MOVED] = {0x48, 0x8b, 0x81, 0x98, 0x00, 0x00, 0x00};
static const uint8_t SKILL_PROLOGUE[SKILL_KEY_MOVED] = {0x48, 0x89, 0x5c, 0x24, 0x08};

static uint8_t *accuracy_image(AccuracyCode *ac, StaminaCode *sc, SkillMenuCode *mc, bool with_skill) {
    uint8_t *base = new_image(0x2000);
    memcpy(base + 0x100, CONE_PROLOGUE, sizeof CONE_PROLOGUE);
    *ac = {};
    ac->ok = true;
    ac->cone_scale = base + 0x100;
    ac->weapon_upgrade_decl = TEST_WEAPON_UPGRADE_DECL;
    ac->weapon_decl = TEST_WEAPON_DECL;
    ac->weapon_accuracy_level = TEST_WEAPON_ACCURACY_LEVEL;
    ac->decl_upgrade_settings = TEST_DECL_UPGRADE_SETTINGS;
    ac->upgrade_accuracy_list = TEST_UPGRADE_ACCURACY_LIST;
    ac->upgrade_accuracy_num = TEST_UPGRADE_ACCURACY_NUM;

    put_call(base, 0x300, 0x200);
    *sc = {};
    sc->ok = true;
    sc->stamina_add = base + 0x200;
    sc->stamina_add_call = base + 0x300;
    sc->player_upgrades = 0x8b08;
    sc->player_stamina_level = 0x8b28;
    sc->decl_stamina_list = 0xa8;
    sc->decl_stamina_num = 0xb0;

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

static void install_accuracy_and_stamina_share_upgrade_screen() {
    AccuracyCode bad = {};
    SkillMenuCode no_menu = {};
    check(!accuracy::install(bad, no_menu, Settings()), "install: refuses unresolved AccuracyCode");

    AccuracyCode ac = {};
    StaminaCode sc = {};
    SkillMenuCode mc = {};
    uint8_t *base = accuracy_image(&ac, &sc, &mc, true);
    Settings s;
    s.stamina = 1;
    s.extra_base_accuracy = 2;
    capture_log();
    bool ok_s = stamina::install(sc, mc, s);
    bool ok_a = accuracy::install(ac, mc, s);
    modkit::log::close();

    uint8_t *fn = ac.cone_scale;
    int32_t rel = 0;
    memcpy(&rel, fn + 1, 4);
    uint8_t *stub = fn + 5 + rel;
    uint64_t to = 0, back = 0;
    memcpy(&to, stub + 6, 8);
    memcpy(&back, stub + 16 + CONE_SCALE_MOVED + 6, 8);
    check(ok_s && ok_a && fn[0] == 0xe9 && stub[0] == 0xff && stub[1] == 0x25 &&
              to == (uint64_t)accuracy::h_cone_scale && (uint8_t *)(void *)accuracy::o_cone_scale == stub + 16 &&
              !memcmp(stub + 16, CONE_PROLOGUE, CONE_SCALE_MOVED) && back == (uint64_t)(fn + CONE_SCALE_MOVED),
          "install: cone_scale detours cleanly to h_cone_scale and runs moved 7-byte instruction");
    check(strstr(g_log_text, " accuracy on (every difficulty)\n") &&
              strstr(g_log_text, " upgrade screen's sprint times follow the stamina table\n") &&
              strstr(g_log_text, " upgrade screen's accuracy angles follow the accuracy boost\n"),
          "install: stamina and accuracy share the single upgrade-screen detour cleanly");
    VirtualFree(base, 0, MEM_RELEASE);

    uint8_t *plain = accuracy_image(&ac, &sc, &mc, false);
    s.extra_base_accuracy = 1;
    capture_log();
    bool ok = accuracy::install(ac, mc, s);
    modkit::log::close();
    check(ok && plain[0x400] == 0 && strstr(g_log_text, " accuracy on (Casual and Survival)\n") &&
              strstr(g_log_text, " upgrade screen: skill_key anchor missing"),
          "install: without upgrade-screen code, accuracy installs alone");
    VirtualFree(plain, 0, MEM_RELEASE);
    accuracy::g_setting = 1;
}

static const modkit::test::Case CASES[] = {
    CASE(accuracy_curve_follows_difficulty_story_and_weapon),
    CASE(accuracy_text_by_language),
    CASE(accuracy_upgrade_screen_keys),
    CASE(install_accuracy_and_stamina_share_upgrade_screen),
};

int main(int argc, char **argv) { return modkit::test::run(CASES, argc, argv); }
