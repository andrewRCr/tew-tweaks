// SPDX-License-Identifier: MIT

// buffer.cpp: the trigger buffer: a press of fire let go of a moment before the gun is ready still fires.
//
// While the player aims, the game's weapon logic (RVA 0x914710) asks for a shot on each frame that fire is held and the
// gun is ready: raised (240 to 350 ms after aim is pressed, as measured) and recovered from its last shot (about a
// second for the handgun). A press let go of before then is lost: measured in game 2026-11-29 with the handgun, 4 quick
// presses of 6 during the raise, and every quick press between shots. The weapon logic reads the buttons from the
// player's commands, which reach it through one setter (game.hpp's RVA_SET_USERCMD), and the mod stands in front of
// that setter. When the player lets go of fire while aiming and no shot has gone off since the press, the mod keeps
// fire held in the commands for up to trigger_buffer_ms of game time, so the shot goes off as soon as the gun is ready,
// as if the press had lasted that long. The hold ends at the first shot (counted where the fire function reads the
// spread, once per shot), when aim is let go, when the player presses fire again (their own hold takes over), or when
// the time is up. It starts only with the camera in the gun aim or a scope (camera.cpp), so never for hip fire, while a
// gun is drawn, in a grab or a melee stance; never for an item that isn't a weapon, for the kind of weapon that charges
// while fire is held and fires when it is let go (the crossbow), or in the DLCs. The setter and the fire function run
// on the game's thread.
#include "buffer.hpp"

#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <string.h>

#include "camera.hpp"
#include "game.hpp"
#include "game_state.hpp"
#include "modkit/hook.hpp"
#include "modkit/log.hpp"
#include "modkit/mem.hpp"

namespace tew::buffer {

// The rule's state: the player's own fire button in the last command, and the hold kept for them.
struct Hold {
    bool was_held;       // fire in the player's last command
    bool on;             // fire kept held for the player
    int64_t press_us;    // game time of the player's last press
    int64_t release_us;  // game time they let go, while on
    uint32_t shots;      // shots counted at the last press
    uint32_t cmds;       // commands fire was held in
};

// How a hold ended.
enum End { NONE, FIRED, AIM_LET_GO, PRESSED_AGAIN, TIME_UP };

typedef bool (*allowed_fn)(void *ctx);
typedef uint64_t (*set_fn)(void *self, const uint8_t *cmd, const uint8_t *cmd2);
typedef float (*spread_fn)(void *player);
typedef void *(*in_hand_fn)(void *self, int slot);
typedef void *(*as_weapon_fn)(void *item);

static uint8_t *g_base;
static int64_t g_window_us;
static set_fn o_set;
static spread_fn o_spread;
static in_hand_fn o_in_hand;
static as_weapon_fn o_as_weapon;
static uint32_t g_shots;
static Hold g_hold;

// The rule, for one command: true to report fire held although the player has let go. fire and aim are the player's
// own buttons in the command; shots counts the shots so far; allowed(ctx) is asked only when a hold would start. end
// is set to how a hold ended in this command, if one did.
static bool hold(Hold *h, bool fire, bool aim, int64_t now_us, uint32_t shots, int64_t window_us, allowed_fn allowed,
                 void *ctx, End *end) {
    *end = NONE;
    if (h->on && shots != h->shots) *end = FIRED;
    bool pressed = fire && !h->was_held, released = !fire && h->was_held;
    h->was_held = fire;
    if (pressed) {
        if (h->on && *end == NONE) *end = PRESSED_AGAIN;
        h->on = false;
        h->press_us = now_us;
        h->shots = shots;
        return false;
    }
    if (*end != NONE || fire) {
        h->on = false;
        return false;
    }
    if (released && aim && shots == h->shots && window_us > 0 && allowed(ctx)) {
        h->on = true;
        h->release_us = now_us;
        h->cmds = 0;
    }
    if (!h->on) return false;
    if (!aim) *end = AIM_LET_GO;
    else if (now_us < h->release_us || now_us - h->release_us >= window_us) *end = TIME_UP;  // or time went back
    if (*end != NONE) h->on = false;
    else h->cmds++;
    return h->on;
}

// Whether a hold may start for the player self: in the main story, with the camera in the gun aim or a scope (not
// drawing a gun from its holster, where the game lets a held press fire as the gun comes up, about 240 ms after aim
// is pressed, before the aim camera has moved; not in a grab or a melee stance), and with a weapon in hand that fires
// when pressed. Logs (at level 2) which weapon, and why not.
static bool allowed(void *self) {
    if (!camera::gun_aim()) {
        modkit::log::line(2, "trigger buffer: not in a gun aim");
        return false;
    }
    if (!game_state::main_story()) {
        modkit::log::line(2, "trigger buffer: not in the main story");
        return false;
    }
    void *item = o_in_hand(self, SLOT_IN_HAND);
    void *weapon = item ? o_as_weapon(item) : nullptr;
    const uint8_t *decl = nullptr;
    int kind = -1;
    if (!weapon || !modkit::read((const uint8_t *)weapon + WEAPON_DECL, &decl) || !decl ||
        !modkit::read(decl + DECL_WEAPON_KIND, &kind)) {
        modkit::log::line(2, "trigger buffer: no weapon in hand");
        return false;
    }
    char name[96] = "?";
    void *np = nullptr;
    if (modkit::log::on(2) && modkit::read(decl + 8, &np)) modkit::read_text(np, name, sizeof name);  // its name
    modkit::log::line(2, "trigger buffer: %s %s (kind %d)", kind == KIND_CHARGED ? "not for" : "holding fire for", name,
                      kind);
    return kind != KIND_CHARGED;
}

static void log_end(End end, int64_t now_us) {
    if (end == NONE || !modkit::log::on(2)) return;
    double held = (now_us - g_hold.release_us) / 1000.0, early = (g_hold.release_us - g_hold.press_us) / 1000.0;
    unsigned n = g_hold.cmds;
    if (end == FIRED)
        modkit::log::line(2,
                          "trigger buffer: fired %.0f ms after fire was let go (a %.0f ms press), held in %u commands",
                          held, early, n);
    else if (end == TIME_UP)
        modkit::log::line(2,
                          "trigger buffer: no shot within %.0f ms of letting go (a %.0f ms press), held in %u commands",
                          held, early, n);
    else if (end == AIM_LET_GO)
        modkit::log::line(2, "trigger buffer: aim let go %.0f ms after fire; no shot, held in %u commands", held, n);
    else
        modkit::log::line(2, "trigger buffer: fire pressed again %.0f ms after letting go, held in %u commands", held,
                          n);
}

static float h_spread(void *player) {
    g_shots++;
    return o_spread(player);
}

static uint64_t h_set(void *self, const uint8_t *cmd, const uint8_t *cmd2) {
    int64_t now;
    // The two callers that apply tracker 2's command again pass it as cmd: not a new command, so it is left alone.
    if (!cmd || cmd == (const uint8_t *)self + TRACKER2_CMD || !game_state::time_us(g_base, &now))
        return o_set(self, cmd, cmd2);
    uint32_t buttons;
    memcpy(&buttons, cmd, 4);
    End end;
    bool keep = hold(&g_hold, buttons & BUTTON_FIRE, buttons & BUTTON_AIM, now, g_shots, g_window_us, allowed, self,
                     &end);
    log_end(end, now);
    if (!keep) return o_set(self, cmd, cmd2);
    // Fire held in copies of both commands, so the two trackers agree, as they do when the player holds it.
    uint8_t one[USERCMD_SIZE], two[USERCMD_SIZE];
    memcpy(one, cmd, USERCMD_SIZE);
    buttons |= BUTTON_FIRE;
    memcpy(one, &buttons, 4);
    const uint8_t *second = one;
    if (cmd2 && cmd2 != cmd) {
        memcpy(two, cmd2, USERCMD_SIZE);
        uint32_t b2;
        memcpy(&b2, two, 4);
        b2 |= BUTTON_FIRE;
        memcpy(two, &b2, 4);
        second = two;
    } else if (!cmd2) second = nullptr;
    return o_set(self, one, second);
}

bool install(uint8_t *base, const Settings &s) {
    g_base = base;
    g_window_us = (int64_t)s.trigger_buffer_ms * 1000;
    o_spread = (spread_fn)(void *)(base + RVA_SPREAD);
    o_in_hand = (in_hand_fn)(void *)(base + RVA_IN_HAND);
    o_as_weapon = (as_weapon_fn)(void *)(base + RVA_AS_WEAPON);
    // Shots are counted first, so a hold never starts without them.
    bool ok = modkit::redirect_call(base + RVA_SPREAD_CALL, (const void *)h_spread) &&
              modkit::detour(base + RVA_SET_USERCMD, SET_USERCMD_MOVED, (const void *)h_set, (void **)&o_set);
    if (ok) modkit::log::line(1, "trigger buffer: fire held up to %d ms after an early release while aiming",
                              s.trigger_buffer_ms);
    else modkit::log::line(1, "couldn't patch the fire and command code; no trigger buffer");
    return ok;
}

}  // namespace tew::buffer
