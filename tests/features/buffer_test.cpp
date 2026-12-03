// SPDX-License-Identifier: MIT

// buffer_test.cpp: tests of the trigger buffer (features/buffer.cpp)
//
//   buffer_test.exe [case ...]
//
// buffer.cpp is compiled into this file, so a case can reach its own state, and with it camera.cpp and
// game_state.cpp, whose gun aim and story time the cases set

#include "core/game_state.cpp"
#include "features/buffer.cpp"
#include "features/camera.cpp"

#include "../fakes.h"
#include "arc-modkit/test.h"

using namespace tew;
using modkit::test::check;

// ---- trigger buffer ----------------------------------------------------------------------------------------------

static bool allow_all(void *) { return true; }
static bool allow_none(void *) { return false; }
static int g_allowed_asks;
static bool allow_counting(void *) {
    g_allowed_asks++;
    return true;
}

// the rule over a run of commands a 60th of a second apart, from per-command strings: fire 'F' (held by the player) or
// '.', aim 'A' or '.', and the shot count so far as a digit. held gets 'H' where the rule keeps fire held, '.'
// elsewhere; ends gets a letter for each hold that ended: F fired, A aim let go, P pressed again, T time up.
static void buffer_run(const char *what, const char *fire, const char *aim, const char *shots, int window_ms,
                       buffer::allowed_fn allow, const char *want_held, const char *want_ends) {
    buffer::Hold h = {};
    char held[64] = "", ends[16] = "";
    int n = (int)strlen(fire), ne = 0;
    for (int i = 0; i < n; i++) {
        buffer::End end;
        int64_t t = 1000000 + (int64_t)(i * 1e6 / 60 + 0.5);
        held[i] = buffer::hold(&h, fire[i] == 'F', aim[i] == 'A', t, (uint32_t)(shots[i] - '0'),
                               (int64_t)window_ms * 1000, allow, nullptr, &end)
                      ? 'H'
                      : '.';
        if (end != buffer::NONE) ends[ne++] = " FAPT"[end];
    }
    held[n] = 0;
    ends[ne] = 0;
    char line[200];
    snprintf(line, sizeof line, "%s: held %s (want %s), ends \"%s\" (want \"%s\")", what, held, want_held, ends,
             want_ends);
    check(!strcmp(held, want_held) && !strcmp(ends, want_ends), line);
}

static void buffer_rule_over_presses() {
    buffer_run("a tap when the gun is ready: it fires on the press, nothing held", "FF..", "AAAA", "0111", 150,
               allow_all, "....", "");
    buffer_run("a 100 ms press let go before the gun is ready: held until the shot", "FFFFFF....", "AAAAAAAAAA",
               "0000000011", 150, allow_all, "......HH..", "F");
    buffer_run("no shot: held 150 ms after letting go, then let go", "FFF...........", "AAAAAAAAAAAAAA",
               "00000000000000", 150, allow_all, "...HHHHHHHHH..", "T");
    buffer_run("aim let go while held: fire let go with it, no shot", "FF...", "AAA..", "00000", 150, allow_all,
               "..H..", "A");
    buffer_run("hip fire (no aim): never held", "FF....", "......", "000000", 150, allow_all, "......", "");
    buffer_run("a hold not allowed (a charged weapon, an item, a DLC): never held", "FFFFFF....", "AAAAAAAAAA",
               "0000000011", 150, allow_none, "..........", "");
    buffer_run("pressed again while held: the player's own hold, then a new one", "FF..FF..", "AAAAAAAA",
               "00000001", 150, allow_all, "..HH..H.", "PF");
    buffer_run("a press that fired, let go while the shot is counted: nothing held", "FF....", "AAAAAA", "011111",
               150, allow_all, "......", "");
    buffer_run("trigger_buffer_ms 0: never held", "FF....", "AAAAAA", "000000", 0, allow_all, "......", "");
    buffer_run("an automatic weapon: one shot, then let go", "FF.....", "AAAAAAA", "0000123", 150, allow_all,
               "..HH...", "F");
    g_allowed_asks = 0;
    buffer_run("held to the end", "FFF...........", "AAAAAAAAAAAAAA", "00000000000000", 150, allow_counting,
               "...HHHHHHHHH..", "T");
    check(g_allowed_asks == 1, "whether a hold may start is asked once, when fire is let go");
    buffer::Hold c = {};
    buffer::End e;
    for (int i = 0; i < 14; i++)
        buffer::hold(&c, i < 3, true, 1000000 + (int64_t)(i * 1e6 / 60 + 0.5), 0, 150000, allow_all, nullptr, &e);
    char counted[80];
    snprintf(counted, sizeof counted, "a hold to the end at 60 fps is held in %u commands (want 9)", c.cmds);
    check(c.cmds == 9, counted);
    buffer::Hold h = {};
    buffer::End end;
    buffer::hold(&h, true, true, 5000000, 0, 150000, allow_all, nullptr, &end);
    bool on = buffer::hold(&h, false, true, 5100000, 0, 150000, allow_all, nullptr, &end);
    bool back = buffer::hold(&h, false, true, 400000, 0, 150000, allow_all, nullptr, &end);
    check(on && !back && end == buffer::TIME_UP, "time going back while held (a load): let go");
}

// the game's side of the buffer, for the install case: the setter records what it was given; the hand holds a weapon
// whose decl gives its kind
static const uint8_t *g_set_cmd[2];
static uint8_t g_set_copy[2][USERCMD_SIZE];
static uint32_t g_set_buttons[2];
static uint64_t fake_set(void *, const uint8_t *cmd, const uint8_t *cmd2) {
    g_set_cmd[0] = cmd, g_set_cmd[1] = cmd2;
    memcpy(g_set_copy[0], cmd, USERCMD_SIZE);
    memcpy(g_set_copy[1], cmd2, USERCMD_SIZE);
    memcpy(&g_set_buttons[0], cmd, 4);
    memcpy(&g_set_buttons[1], cmd2, 4);
    return 0x1234;
}
static float fake_spread(void *) { return 0.875f; }
static uint8_t g_buffer_player[TRACKER2_CMD + USERCMD_SIZE], g_weapon[16], g_weapon_decl[DECL_WEAPON_KIND + 8];
static void *g_in_hand;
static void *fake_in_hand(void *, int slot) { return slot == SLOT_IN_HAND ? g_in_hand : nullptr; }
static void *fake_as_weapon(void *item) { return item == g_weapon ? item : nullptr; }

static uint8_t *buffer_image(uint8_t *game) {
    uint8_t *base = state_image();
    memcpy(base + RVA_SET_USERCMD, SIG_SET_USERCMD, sizeof SIG_SET_USERCMD);
    memcpy(base + RVA_SPREAD, SIG_SPREAD, sizeof SIG_SPREAD);
    put_sig_call(base, RVA_SPREAD_CALL, SIG_SPREAD_CALL, sizeof SIG_SPREAD_CALL, RVA_SPREAD);
    memcpy(base + RVA_IN_HAND, SIG_IN_HAND, sizeof SIG_IN_HAND);
    memcpy(base + RVA_AS_WEAPON, SIG_AS_WEAPON, sizeof SIG_AS_WEAPON);
    memcpy(base + RVA_GAME_TIME, SIG_GAME_TIME, sizeof SIG_GAME_TIME);
    int32_t rel = (int32_t)(RVA_TIME_MS - (RVA_GAME_TIME + sizeof SIG_GAME_TIME + 4));
    memcpy(base + RVA_GAME_TIME + sizeof SIG_GAME_TIME, &rel, 4);
    memcpy(base + RVA_TIME_MS, SIG_TIME_MS, sizeof SIG_TIME_MS);
    uint64_t time_fn = (uint64_t)(base + RVA_GAME_TIME);
    memcpy(base + RVA_GAME_VTABLE + 8 * SLOT_GAME_TIME, &time_fn, 8);
    game_says(base, 2, 0, true);
    uint8_t *vt = base + RVA_GAME_VTABLE;  // a game object big enough to hold the time
    memcpy(game, &vt, 8);
    memcpy(base + RVA_GAME, &game, 8);
    return base;
}

// one command through the installed setter at game time ms: the player's buttons, and what the game's setter got
static void buffer_cmd(void *set, uint8_t *game, int64_t ms, uint32_t buttons) {
    int64_t us = ms * 1000;
    memcpy(game + GAME_TIME_US, &us, 8);
    static uint8_t cmd[USERCMD_SIZE], cmd2[USERCMD_SIZE];
    memset(cmd, 0x11, sizeof cmd);
    memset(cmd2, 0x22, sizeof cmd2);
    memcpy(cmd, &buttons, 4);
    memcpy(cmd2, &buttons, 4);
    g_set_cmd[0] = g_set_cmd[1] = nullptr;
    typedef uint64_t (*set_fn)(void *, const uint8_t *, const uint8_t *);
    uint64_t r = ((set_fn)set)(g_buffer_player, cmd, cmd2);
    check(r == 0x1234 && g_set_cmd[0] && g_set_cmd[1], "the game's setter is called, and its result passed back");
}

static void buffer_code_match_and_install() {
    uint8_t *game = new_image(GAME_TIME_US + 0x1000);
    uint8_t *base = buffer_image(game);
    check(buffer_code_matches(base), "the expected fire and command code matches");
    base[RVA_SPREAD_CALL - 3] ^= 1;
    check(!buffer_code_matches(base), "a spread call with other code before it doesn't match");
    base[RVA_SPREAD_CALL - 3] ^= 1;
    Settings s;
    capture_log();
    bool ok = buffer::install(base, s);
    modkit::log::close();
    uint8_t *fn = base + RVA_SET_USERCMD, *stub;
    int32_t rel;
    memcpy(&rel, fn + 1, 4);
    stub = fn + 5 + rel;
    uint64_t to, back;
    memcpy(&to, stub + 6, 8);
    memcpy(&back, stub + 16 + SET_USERCMD_MOVED + 6, 8);
    check(ok && fn[0] == 0xe9 && stub[0] == 0xff && stub[1] == 0x25 && to == (uint64_t)buffer::h_set &&
              (uint8_t *)(void *)buffer::o_set == stub + 16 && !memcmp(stub + 16, SIG_SET_USERCMD, SET_USERCMD_MOVED) &&
              back == (uint64_t)(fn + SET_USERCMD_MOVED),
          "install: the command setter reaches h_set, and the original runs on");
    check(call_reaches(base + RVA_SPREAD_CALL, (const void *)buffer::h_spread) &&
              buffer::o_spread == (void *)(base + RVA_SPREAD) && buffer::o_in_hand == (void *)(base + RVA_IN_HAND) &&
              buffer::o_as_weapon == (void *)(base + RVA_AS_WEAPON) && buffer::g_window_us == 150000,
          "install: the spread call reaches h_spread, and the game's functions are kept");
    check(strstr(g_log_text, " trigger buffer: fire held up to 150 ms after an early release while aiming\n"),
          "install: logs the buffer's time");

    // the game's side, made up, through the installed setter
    buffer::o_set = fake_set;
    buffer::o_spread = fake_spread;
    buffer::o_in_hand = fake_in_hand;
    buffer::o_as_weapon = fake_as_weapon;
    const uint8_t *decl = g_weapon_decl;
    memcpy(g_weapon + WEAPON_DECL, &decl, 8);
    const char *weapon_name = "weapon/test/handgun";
    memcpy(g_weapon_decl + 8, &weapon_name, 8);
    int kind = 1;
    memcpy(g_weapon_decl + DECL_WEAPON_KIND, &kind, 4);
    g_in_hand = g_weapon;
    buffer::g_hold = {};
    buffer::g_shots = 0;
    game_state::g_main_story_at = 0;
    camera::g_gun_aim = true;
    const uint32_t FA = BUTTON_FIRE | BUTTON_AIM, A = BUTTON_AIM;
    capture_log();
    buffer_cmd(fn, game, 10000, FA);
    bool own = g_set_buttons[0] == FA && g_set_buttons[1] == FA;
    buffer_cmd(fn, game, 10100, A);
    bool both = g_set_buttons[0] == FA && g_set_buttons[1] == FA && g_set_copy[0][4] == 0x11 &&
                g_set_copy[1][4] == 0x22 && g_set_cmd[0] != g_set_cmd[1];
    buffer_cmd(fn, game, 10117, A);
    bool still = g_set_buttons[0] == FA;
    check(close_to(((float (*)(void *))(void *)buffer::h_spread)(nullptr), 0.875f) && buffer::g_shots == 1,
          "a shot: h_spread counts it and returns the game's spread");
    buffer_cmd(fn, game, 10133, A);
    bool after = g_set_buttons[0] == A && g_set_buttons[1] == A;
    modkit::log::close();
    check(own && both && still && after,
          "a press let go before the shot: fire held in copies of both commands until the shot, then the player's own");
    check(strstr(g_log_text, " trigger buffer: holding fire for weapon/test/handgun (kind 1)\n") &&
              strstr(g_log_text,
                     " trigger buffer: fired 33 ms after fire was let go (a 100 ms press), held in 2 commands\n"),
          "logs the weapon at the hold's start, and the buffered shot with its commands");

    typedef uint64_t (*set_fn)(void *, const uint8_t *, const uint8_t *);
    buffer_cmd(fn, game, 11000, FA);
    buffer_cmd(fn, game, 11100, A);
    uint8_t *again = g_buffer_player + TRACKER2_CMD;
    memcpy(again, &FA, 4);
    ((set_fn)(void *)fn)(g_buffer_player, again, again);
    check(g_set_cmd[0] == again && g_set_cmd[1] == again, "tracker 2's command applied again goes through as it is");

    struct {
        const char *what;
        int kind, type;
        void *in_hand;
        bool gun_aim;
    } nots[] = {{"a charged weapon (kind 6)", KIND_CHARGED, 0, g_weapon, true},
                {"a DLC", 1, 1, g_weapon, true},
                {"an item that isn't a weapon", 1, 0, g_weapon_decl, true},
                {"nothing in hand", 1, 0, nullptr, true},
                {"the camera not in a gun aim (a draw from the holster, a grab)", 1, 0, g_weapon, false}};
    int64_t t = 20000;
    for (const auto &c : nots) {
        memcpy(g_weapon_decl + DECL_WEAPON_KIND, &c.kind, 4);
        game_says(base, 2, c.type, true);
        memcpy(base + RVA_GAME, &game, 8);
        game_state::g_main_story_at = 0;
        g_in_hand = c.in_hand;
        camera::g_gun_aim = c.gun_aim;
        buffer_cmd(fn, game, t, FA);
        buffer_cmd(fn, game, t + 100, A);
        char what[96];
        snprintf(what, sizeof what, "%s: fire let go as the player let it go", c.what);
        check(g_set_buttons[0] == A, what);
        t += 1000;
    }
    VirtualFree(game, 0, MEM_RELEASE);
    VirtualFree(base, 0, MEM_RELEASE);
}

static const modkit::test::Case CASES[] = {
    CASE(buffer_rule_over_presses),
    CASE(buffer_code_match_and_install),
};

int main(int argc, char **argv) { return modkit::test::run(CASES, argc, argv); }
