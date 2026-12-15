// SPDX-License-Identifier: MIT

// skill_menu.cpp: shared detour on RVA_SKILL_KEY for features that update upgrade-chair values

#include "core/skill_menu.h"

#include "arc-modkit/hook.h"
#include "arc-modkit/mem.h"
#include "core/game.h"

namespace tew::skill_menu {

typedef const char *(*skill_key_fn)(void *menu, int suffix, int item, int level, int sub);

static constexpr int MAX_REWRITERS = 4;

static uint8_t *g_base;
static skill_key_fn o_skill_key;
static Rewriter g_rewriters[MAX_REWRITERS];
static int g_num_rewriters;

static const char *h_skill_key(void *menu, int suffix, int item, int level, int sub) {
    const char *key = o_skill_key(menu, suffix, item, level, sub);
    if (!key || g_num_rewriters <= 0) return key;
    char lang[16] = "";
    const char *text = nullptr;
    if (modkit::read(g_base + RVA_SYS_LANG + 8, &text) && text) modkit::read(text, lang, sizeof lang - 1);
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

Status attach(uint8_t *base, Rewriter fn) {
    if (g_base != base || !base || base[RVA_SKILL_KEY] != 0xe9) {
        g_base = nullptr;
        o_skill_key = nullptr;
        g_num_rewriters = 0;
    }
    if (!g_base) {
        if (!skill_code_matches(base)) return MISMATCH;
        if (!modkit::detour(base + RVA_SKILL_KEY, 5, (const void *)h_skill_key, (void **)&o_skill_key))
            return DETOUR_FAIL;
        g_base = base;
    }
    add_rewriter(fn);
    return ATTACHED;
}

}  // namespace tew::skill_menu
