// SPDX-License-Identifier: MIT

// fakes.h: the made-up game the tests share: images holding code, a mode entry, the game's state, the captured log,
// a UI effect
//
// each test file includes it after the sources it compiles in

#pragma once

#include "arc-modkit/log.h"
#include "core/game.h"
#include "core/game_state.h"

#include <stdint.h>
#include <string.h>
#include <windows.h>

namespace tew {

/// whether two floats are equal to 0.01
inline bool close_to(float a, float b) { return a - b < 0.01f && b - a < 0.01f; }

/// a made-up image of the game's memory: size bytes, zeroed, readable, writable and executable
inline uint8_t *new_image(size_t size) {
    return (uint8_t *)VirtualAlloc(nullptr, size, MEM_RESERVE | MEM_COMMIT, PAGE_EXECUTE_READWRITE);
}

/// write a 5-byte relative call (e8 rel32) at base + call aiming at base + target
inline void put_call(uint8_t *base, uint32_t call, uint32_t target) {
    base[call] = 0xe8;
    int32_t rel = (int32_t)(target - (call + 5));
    memcpy(base + call + 1, &rel, 4);
}

/// a mode entry as the game copies it: an idStr name and the floats from +0x28
inline void make_entry(uint8_t *e, const char *name, float fov, float dist) {
    memset(e, 0, ENTRY_SIZE);
    int32_t len = (int32_t)strlen(name);
    memcpy(e, &len, 4);
    memcpy(e + 8, &name, 8);
    memcpy(e + ENTRY_FOV, &fov, 4);
    memcpy(e + ENTRY_DISTANCE, &dist, 4);
}

/// the mod's log as captured since capture_log(): the HUD's hook names each element it places at log level 2, which
/// shows the stub passed its element and its kind
inline char g_log_text[16384];

/// how much of g_log_text is filled
inline size_t g_log_n;

/// the log's output while captured: each line added to g_log_text
inline void capture(void *, const char *text, size_t n) {
    if (g_log_n + n < sizeof g_log_text) memcpy(g_log_text + g_log_n, text, n), g_log_n += n, g_log_text[g_log_n] = 0;
}

/// open the mod's log at level 2 with its lines captured in g_log_text, emptied first
inline void capture_log() {
    g_log_n = 0, g_log_text[0] = 0;
    modkit::log::Options o;
    o.level = 2;
    o.output = {capture, nullptr};
    modkit::log::open(o);
}

/// offsets inside a made-up state image (small enough to allocate in a few pages)
inline constexpr size_t STATE_IMAGE = 0x4000;
inline constexpr uint32_t FAKE_DIFFICULTY = 0x100;
inline constexpr uint32_t FAKE_GAME_TYPE = 0x180;
inline constexpr uint32_t FAKE_GAME_VTABLE = 0x1000;
inline constexpr uint32_t FAKE_GAME_PTR = 0x2000;
inline constexpr int FAKE_GAME_TIME_US = 0x20;

/// the made-up game object a state image points to
inline uint8_t g_game[64];

/// build a GameStateCode pointing at a state image
inline GameStateCode make_state_code(const uint8_t *base, bool ok = true, bool time_ok = true) {
    GameStateCode c = {};
    c.ok = ok;
    c.game_ptr = base + FAKE_GAME_PTR;
    c.game_vtable = base + FAKE_GAME_VTABLE;
    c.difficulty = base + FAKE_DIFFICULTY;
    c.game_type = base + FAKE_GAME_TYPE;
    c.time_ok = time_ok;
    c.game_time_us = FAKE_GAME_TIME_US;
    return c;
}

/// a new state image, given to game_state::init
inline uint8_t *state_image() {
    uint8_t *base = new_image(STATE_IMAGE);
    uint64_t slot = (uint64_t)(base + FAKE_DIFFICULTY);
    memcpy(base + FAKE_GAME_VTABLE + 8 * SLOT_DIFFICULTY, &slot, 8);
    slot = (uint64_t)(base + FAKE_GAME_TYPE);
    memcpy(base + FAKE_GAME_VTABLE + 8 * SLOT_GAME_TYPE, &slot, 8);
    uint8_t *vt = base + FAKE_GAME_VTABLE, *gp = g_game;
    memcpy(g_game, &vt, 8);
    memcpy(base + FAKE_GAME_PTR, &gp, 8);
    game_state::init(make_state_code(base));
    return base;
}

/// set what the game's functions in a state image return: its difficulty and its type; game says whether the game
/// object is there
inline void game_says(uint8_t *base, int difficulty, int type, bool game) {
    uint8_t ret_d[6] = {0xb8, 0, 0, 0, 0, 0xc3}, ret_t[6] = {0xb8, 0, 0, 0, 0, 0xc3};
    memcpy(ret_d + 1, &difficulty, 4);
    memcpy(ret_t + 1, &type, 4);
    memcpy(base + FAKE_DIFFICULTY, ret_d, 6);
    memcpy(base + FAKE_GAME_TYPE, ret_t, 6);
    FlushInstructionCache(GetCurrentProcess(), base, STATE_IMAGE);
    uint8_t *g = game ? g_game : nullptr;
    memcpy(base + FAKE_GAME_PTR, &g, 8);
    game_state::init(make_state_code(base));
}

/// whether a 5-byte call now reaches fn through a 14-byte jump, as a part's install() leaves each call it redirects
inline bool call_reaches(const uint8_t *call, const void *fn) {
    int32_t rel;
    memcpy(&rel, call + 1, 4);
    const uint8_t *stub = call + 5 + rel;
    uint64_t target;
    memcpy(&target, stub + 6, 8);
    return call[0] == 0xe8 && stub[0] == 0xff && stub[1] == 0x25 && target == (uint64_t)fn;
}

/// a made-up effect: +0x80 its decl (name pointer at +8), +0x88 its render model (scale x, y, z at +0x110)
inline uint8_t g_fx[0xa0], g_fx_decl[0xc8], g_fx_model[0x120];

/// make g_fx an effect named name, its decl cleared and its model's scale 1
inline void fx_named(const char *name) {
    void *p = g_fx_decl, *m = g_fx_model;
    const char *n = name;
    memset(g_fx_decl, 0, sizeof g_fx_decl);
    memcpy(g_fx_decl + 8, &n, 8);
    memcpy(g_fx + 0x80, &p, 8);
    memcpy(g_fx + 0x88, &m, 8);
    float one = 1.0f;
    for (int i = 0; i < 3; i++) memcpy(g_fx_model + 0x110 + 4 * i, &one, 4);
}

}  // namespace tew
