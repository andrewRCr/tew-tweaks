// SPDX-License-Identifier: MIT

// game_state.cpp: the game's difficulty, game type and clock, through idGameLocal's resolved functions

#include "core/game_state.h"

#define WIN32_LEAN_AND_MEAN
#include <windows.h>

#include "arc-modkit/mem.h"

namespace tew::game_state {

typedef int (*game_int_fn)(void *game);

static GameStateCode g_code;
static volatile bool g_main_story;
static volatile ULONGLONG g_main_story_at;

void init(const GameStateCode &code) {
    g_code = code;
    g_main_story_at = 0;
}

bool read(int *difficulty, int *type) {
    uint8_t *game = nullptr, *vt = nullptr;
    void *fd = nullptr, *ft = nullptr;
    *difficulty = *type = -1;
    if (!g_code.ok || !g_code.game_ptr || !g_code.game_vtable) return false;
    if (!modkit::read(g_code.game_ptr, &game) || !game || !modkit::read(game, &vt) || vt != g_code.game_vtable)
        return false;
    if (!modkit::read(vt + 8 * SLOT_DIFFICULTY, &fd) || !modkit::read(vt + 8 * SLOT_GAME_TYPE, &ft)) return false;
    if (fd != (const void *)g_code.difficulty || ft != (const void *)g_code.game_type) return false;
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

bool time_us(int64_t *out) {
    uint8_t *game = nullptr;
    if (!g_code.ok || !g_code.time_ok || !g_code.game_ptr) return false;
    return modkit::read(g_code.game_ptr, &game) && game && modkit::read(game + g_code.game_time_us, out);
}

}  // namespace tew::game_state
