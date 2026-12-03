// SPDX-License-Identifier: MIT

// game_state.cpp: the game's difficulty and game type, through idGameLocal's own functions (see game.h)

#include "core/game_state.h"

#define WIN32_LEAN_AND_MEAN
#include <windows.h>

#include "core/game.h"
#include "arc-modkit/mem.h"

namespace tew::game_state {

typedef int (*game_int_fn)(void *game);

static uint8_t *g_base;
static volatile bool g_functions_match;
static volatile bool g_main_story;
static volatile ULONGLONG g_main_story_at;

void init(uint8_t *base, bool functions_match) {
    g_base = base;
    g_functions_match = functions_match;
    g_main_story_at = 0;
}

bool read(int *difficulty, int *type) {
    uint8_t *game = nullptr, *vt = nullptr;
    void *fd = nullptr, *ft = nullptr;
    *difficulty = *type = -1;
    if (!g_functions_match) return false;
    if (!modkit::read(g_base + RVA_GAME, &game) || !game || !modkit::read(game, &vt) || vt != g_base + RVA_GAME_VTABLE)
        return false;
    if (!modkit::read(vt + 8 * SLOT_DIFFICULTY, &fd) || !modkit::read(vt + 8 * SLOT_GAME_TYPE, &ft)) return false;
    if (fd != (void *)(g_base + RVA_DIFFICULTY) || ft != (void *)(g_base + RVA_GAME_TYPE)) return false;
    *type = ((game_int_fn)ft)(game);
    *difficulty = ((game_int_fn)fd)(game);
    return true;
}

bool main_story() {
    ULONGLONG now = GetTickCount64();
    if (!g_main_story_at || now - g_main_story_at >= 1000) {
        int difficulty, type;
        g_main_story = read(&difficulty, &type) && type == 0;
        g_main_story_at = now ? now : 1;
    }
    return g_main_story;
}

bool time_us(const uint8_t *base, int64_t *out) {
    uint8_t *game = nullptr;
    return modkit::read(base + RVA_GAME, &game) && game && modkit::read(game + GAME_TIME_US, out);
}

}  // namespace tew::game_state
