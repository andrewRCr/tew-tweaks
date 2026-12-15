// SPDX-License-Identifier: MIT

// skill_menu.cpp: shared detour on the upgrade screen's key formatter for features that update chair values

#include "core/skill_menu.h"

#include "arc-modkit/hook.h"
#include "arc-modkit/mem.h"

namespace tew::skill_menu {

typedef const char *(*skill_key_fn)(void *menu, int suffix, int item, int level, int sub);

static constexpr int MAX_REWRITERS = 4;

static uint8_t *g_skill_key;
static const uint8_t *g_sys_lang_str;
static skill_key_fn o_skill_key;
static Rewriter g_rewriters[MAX_REWRITERS];
static int g_num_rewriters;

static const char *h_skill_key(void *menu, int suffix, int item, int level, int sub) {
    const char *key = o_skill_key(menu, suffix, item, level, sub);
    if (!key || g_num_rewriters <= 0) return key;
    char lang[16] = "";
    const char *text = nullptr;
    if (g_sys_lang_str && modkit::read(g_sys_lang_str, &text) && text) modkit::read(text, lang, sizeof lang - 1);
    for (int i = 0; i < g_num_rewriters; i++) {
        const char *out = g_rewriters[i](key, lang);
        if (out) return out;
    }
    return key;
}

static void add_rewriter(Rewriter fn) {
    if (!fn) return;
    for (int i = 0; i < g_num_rewriters; i++)
        if (g_rewriters[i] == fn) return;
    if (g_num_rewriters < MAX_REWRITERS) g_rewriters[g_num_rewriters++] = fn;
}

Status attach(const SkillMenuCode &code, Rewriter fn) {
    if (!code.ok || !code.skill_key) return MISMATCH;
    if (g_skill_key != code.skill_key || code.skill_key[0] != 0xe9) {
        g_skill_key = nullptr;
        g_sys_lang_str = nullptr;
        o_skill_key = nullptr;
        g_num_rewriters = 0;
    }
    if (!g_skill_key) {
        if (!modkit::detour(code.skill_key, SKILL_KEY_MOVED, (const void *)h_skill_key, (void **)&o_skill_key))
            return DETOUR_FAIL;
        g_skill_key = code.skill_key;
        g_sys_lang_str = code.sys_lang_str;
    }
    add_rewriter(fn);
    return ATTACHED;
}

}  // namespace tew::skill_menu
