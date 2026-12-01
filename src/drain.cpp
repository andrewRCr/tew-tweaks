// SPDX-License-Identifier: MIT

// drain.cpp: attacks that drain the player's health every frame, paced to the rate the game was made for.
//
// While an enemy holds the player (a grab's "choking", from the moment it takes hold until the player breaks free or
// is bitten), the game applies a damage type to the player once every game frame, a fixed amount each time. The
// engine has a guard against repeated damage (a repeat within pm_ignoreContinuousDamageTime, 1500 ms, counts only
// beyond the largest hit in that time), but these damage types switch it off (idDeclDamage's
// ignoreContinuousDamageSkip). Their amounts were set for 30 frames a second, the rate the game shipped at: measured
// in game 2026-11-30 on Nightmare, choking took 0.75 every 33.3 ms at 30 fps (22.5 health a second) and 0.75 every
// 16.7 ms at 60 fps (45 a second).
//
// The player's Damage is reached through its vtable (slot 80, shared by idPlayer and The Executioner's player), and
// the mod puts its own function in that slot. For a damage type with the guard switched off, a repeat in a later game
// frame goes through only once a 30th of a second of game time has built up since the last one that did, the
// remainder carried, so the drain runs at the 30 fps rate at any frame rate. A repeat that is held back deals nothing,
// as when the game itself refuses damage; neither caller uses the amount. A first hit, a repeat in the same frame and
// any other damage go through unchanged. Damage runs on the game's thread only.
#include "drain.hpp"

#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <string.h>

#include "game.hpp"
#include "modkit/log.hpp"
#include "modkit/mem.hpp"

namespace tew::drain {

constexpr int64_t TICK_US = 1000000 / 30;  // one frame at 30 fps, in microseconds of game time
constexpr int64_t SLACK_US = 1000;         // a frame's time may fall short of a 30th by this much and still count
constexpr int64_t GAP_US = 200000;         // longer between two hits: a new drain
constexpr int PACES = 8;                   // drains paced at once (one per damage type)
constexpr int NOTED = 16;                  // damage types logged once each

// One drain: its damage type, the game time of its last hit (passed or held back), and the time built up since the
// last one passed.
struct Pace {
    const void *decl;
    int64_t last_us;
    int64_t owed_us;
};

typedef float (*damage_fn)(void *self, uintptr_t a2, uintptr_t a3, const uint8_t *decl, uintptr_t a5, uintptr_t a6,
                           uintptr_t a7, uintptr_t a8);

static uint8_t *g_base;
static damage_fn o_damage;
static Pace g_paces[PACES];
static const void *g_noted[NOTED];
static int g_nnoted;

// The rule, for one hit of a guard-off damage type at game time now_us: true if it goes through. A damage type not
// among paces takes a free slot, or else the one used longest ago; a long gap, or time going back (a load), starts its
// drain again.
static bool pass(Pace *paces, int n, const void *decl, int64_t now_us) {
    Pace *p = nullptr, *spare = nullptr;
    for (int i = 0; i < n && !p; i++) {
        if (paces[i].decl == decl) p = &paces[i];
        else if (!spare || (spare->decl && (!paces[i].decl || paces[i].last_us < spare->last_us))) spare = &paces[i];
    }
    if (!p || now_us < p->last_us || now_us - p->last_us > GAP_US) {
        p = p ? p : spare;
        *p = {decl, now_us, 0};
        return true;
    }
    int64_t dt = now_us - p->last_us;
    if (dt == 0) return true;
    p->last_us = now_us;
    p->owed_us += dt;
    if (p->owed_us + SLACK_US < TICK_US) return false;
    p->owed_us -= TICK_US;
    if (p->owed_us > TICK_US) p->owed_us = TICK_US;  // below 30 fps every frame passes; build up no more than one
    return true;
}

// The game's time in microseconds, read from idGameLocal (game.hpp's drain_code_matches checked where it is).
static bool game_time_us(int64_t *out) {
    uint8_t *game = nullptr;
    return modkit::read(g_base + RVA_GAME, &game) && game && modkit::read(game + GAME_TIME_US, out);
}

// Log a damage type's name the first time it is paced.
static void note(const uint8_t *decl) {
    for (int i = 0; i < g_nnoted; i++)
        if (g_noted[i] == decl) return;
    if (g_nnoted < NOTED) g_noted[g_nnoted++] = decl;
    char name[96];
    void *np = nullptr;
    if (modkit::read(decl + 8, &np)) modkit::read_text(np, name, sizeof name);  // its idResource name
    else strcpy(name, "?");
    modkit::log::line(1, "drain paced to 30 fps: %s", name);
}

static float h_damage(void *self, uintptr_t a2, uintptr_t a3, const uint8_t *decl, uintptr_t a5, uintptr_t a6,
                      uintptr_t a7, uintptr_t a8) {
    uint8_t guard_off = 0;
    int64_t now;
    if (decl && modkit::read(decl + DECL_IGNORE_SKIP, &guard_off) && guard_off && game_time_us(&now) &&
        !pass(g_paces, PACES, decl, now)) {
        if (modkit::log::on(1)) note(decl);
        return 0.0f;
    }
    return o_damage(self, a2, a3, decl, a5, a6, a7, a8);
}

// Write one vtable slot, an aligned 8 bytes in a read-only page.
static bool put_slot(uint8_t *slot, const void *fn) {
    DWORD old;
    if (!VirtualProtect(slot, 8, PAGE_READWRITE, &old)) return false;
    __atomic_store_n((uint64_t *)slot, (uint64_t)fn, __ATOMIC_SEQ_CST);
    VirtualProtect(slot, 8, old, &old);
    return true;
}

bool install(uint8_t *base, const Settings &) {
    g_base = base;
    o_damage = (damage_fn)(void *)(base + RVA_PLAYER_DAMAGE);
    uint8_t *player = base + RVA_PLAYER_VTABLE + 8 * SLOT_DAMAGE, *boxman = base + RVA_BOXMAN_VTABLE + 8 * SLOT_DAMAGE;
    bool ok = put_slot(player, (const void *)h_damage);
    if (ok && !put_slot(boxman, (const void *)h_damage)) {  // both or neither
        put_slot(player, (const void *)o_damage);
        ok = false;
    }
    modkit::log::line(1, ok ? "grab drains paced to 30 fps"
                            : "couldn't write the player's damage slots; drains as the game has them");
    return ok;
}

}  // namespace tew::drain
