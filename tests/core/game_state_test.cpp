// SPDX-License-Identifier: MIT

// game_state_test.cpp: tests of the difficulty, game type and game time (core/game_state.cpp)
//
//   game_state_test.exe [case ...]
//
// game_state.cpp is compiled into this file, so a case can reach its own state. the game's two functions in a state
// image jump to counting stand-ins here, so a case sees whether read() called them, and with which game object.

#include "core/game_state.cpp"

#include "../fakes.h"
#include "arc-modkit/test.h"

using namespace tew;
using modkit::test::check;

// ---- the game's functions, counted -------------------------------------------------------------------------------

static int g_difficulty, g_type, g_calls;
static void *g_called_with;

static int counted_difficulty(void *game) {
    g_calls++, g_called_with = game;
    return g_difficulty;
}

static int counted_type(void *game) {
    g_calls++, g_called_with = game;
    return g_type;
}

// at the game's function, "mov rax, fn; jmp rax": the call reaches fn with the game object still in rcx
static void jump_to(uint8_t *at, int (*fn)(void *)) {
    uint64_t to = (uint64_t)fn;
    at[0] = 0x48, at[1] = 0xb8;
    memcpy(at + 2, &to, 8);
    at[10] = 0xff, at[11] = 0xe0;
}

// a state image whose functions answer difficulty and type through the counting stand-ins
static uint8_t *counted_image(int difficulty, int type) {
    uint8_t *base = state_image();
    jump_to(base + FAKE_DIFFICULTY, counted_difficulty);
    jump_to(base + FAKE_GAME_TYPE, counted_type);
    FlushInstructionCache(GetCurrentProcess(), base, STATE_IMAGE);
    g_difficulty = difficulty, g_type = type, g_calls = 0, g_called_with = nullptr;
    return base;
}

// read() refused: false, both values -1, and neither of the game's functions called
static void refused(const char *what) {
    int difficulty = 7, type = 7;
    bool ok = game_state::read(&difficulty, &type);
    char buf[160];
    snprintf(buf, sizeof buf, "%s: refused without calling the game (read %d, %d/%d, %d calls)", what, ok, difficulty,
             type, g_calls);
    check(!ok && difficulty == -1 && type == -1 && !g_calls, buf);
}

// ---- read --------------------------------------------------------------------------------------------------------

static void read_asks_the_games_own_functions() {
    uint8_t *base = counted_image(2, 3);
    int difficulty = 7, type = 7;
    check(game_state::read(&difficulty, &type) && difficulty == 2 && type == 3,
          "read: the difficulty and the type, as the game's functions return them");
    check(g_calls == 2 && g_called_with == g_game, "read: each function called once, given the game object");
    VirtualFree(base, 0, MEM_RELEASE);
}

static void read_refuses_unchecked_functions() {
    uint8_t *base = counted_image(2, 0);
    game_state::init(make_state_code(base, false));
    refused("functions not checked");
    VirtualFree(base, 0, MEM_RELEASE);
}

static void read_refuses_without_a_game_object() {
    uint8_t *base = counted_image(2, 0);
    void *none = nullptr;
    memcpy(base + FAKE_GAME_PTR, &none, 8);
    refused("no game object");
    VirtualFree(base, 0, MEM_RELEASE);
}

static void read_refuses_another_vtable() {
    uint8_t *base = counted_image(2, 0);
    // another object's vtable, a copy of idGameLocal's whose slots still hold the game's two functions
    uint8_t *copy = base + FAKE_GAME_PTR + 0x100;
    memcpy(copy + 8 * SLOT_DIFFICULTY, base + FAKE_GAME_VTABLE + 8 * SLOT_DIFFICULTY, 8);
    memcpy(copy + 8 * SLOT_GAME_TYPE, base + FAKE_GAME_VTABLE + 8 * SLOT_GAME_TYPE, 8);
    memcpy(g_game, &copy, 8);
    refused("the game object's vtable isn't idGameLocal's");
    VirtualFree(base, 0, MEM_RELEASE);
}

static void read_refuses_a_slot_holding_another_function() {
    uint8_t *base = counted_image(2, 0);
    // other functions beside the game's, which answer as the game's would
    uint8_t *other_d = base + FAKE_DIFFICULTY + 0x20, *other_t = base + FAKE_GAME_TYPE + 0x20;
    jump_to(other_d, counted_difficulty);
    jump_to(other_t, counted_type);
    FlushInstructionCache(GetCurrentProcess(), base, STATE_IMAGE);
    uint64_t slot, elsewhere = (uint64_t)other_d;
    memcpy(&slot, base + FAKE_GAME_VTABLE + 8 * SLOT_DIFFICULTY, 8);
    memcpy(base + FAKE_GAME_VTABLE + 8 * SLOT_DIFFICULTY, &elsewhere, 8);
    refused("the difficulty slot holds another function");
    memcpy(base + FAKE_GAME_VTABLE + 8 * SLOT_DIFFICULTY, &slot, 8);
    elsewhere = (uint64_t)other_t;
    memcpy(base + FAKE_GAME_VTABLE + 8 * SLOT_GAME_TYPE, &elsewhere, 8);
    refused("the game-type slot holds another function");
    VirtualFree(base, 0, MEM_RELEASE);
}

// ---- time_us -----------------------------------------------------------------------------------------------------

static void time_us_reads_game_timer() {
    uint8_t *base = state_image();
    int64_t want = 123456789, got = 0;
    memcpy(g_game + FAKE_GAME_TIME_US, &want, 8);
    check(game_state::time_us(&got) && got == want, "time_us reads idGameLocal's timer");
    game_state::init(make_state_code(base, true, false));
    check(!game_state::time_us(&got), "time_us refuses when time_ok is false");
    VirtualFree(base, 0, MEM_RELEASE);
}

// ---- main_story --------------------------------------------------------------------------------------------------

static void main_story_follows_the_game_type() {
    uint8_t *base = counted_image(2, 0);
    check(game_state::main_story(), "main story: game type 0");
    g_type = 3;
    game_state::init(make_state_code(base));
    check(!game_state::main_story(), "a DLC: game type 3");
    game_state::init(make_state_code(base, false));
    check(!game_state::main_story(), "not known (the functions not checked): not the main story");
    VirtualFree(base, 0, MEM_RELEASE);
}

static void main_story_asks_again_at_most_once_a_second() {
    uint8_t *base = counted_image(2, 0);
    check(game_state::main_story() && g_calls == 2, "the first question asks the game");
    g_type = 3;
    check(game_state::main_story() && g_calls == 2, "asked again at once: the answer kept, the game not asked");
    game_state::g_main_story_at = game_state::g_main_story_at - 900;  // as if 900 ms had passed
    check(game_state::main_story() && g_calls == 2, "900 ms later: the answer kept");
    game_state::g_main_story_at = game_state::g_main_story_at - 100;
    check(!game_state::main_story() && g_calls == 4, "a second later: the game asked again, now a DLC");
    g_type = 0;
    game_state::init(make_state_code(base));
    check(game_state::main_story() && g_calls == 6, "init: the game asked again at once");
    VirtualFree(base, 0, MEM_RELEASE);
}

static const modkit::test::Case CASES[] = {
    CASE(read_asks_the_games_own_functions),
    CASE(read_refuses_unchecked_functions),
    CASE(read_refuses_without_a_game_object),
    CASE(read_refuses_another_vtable),
    CASE(read_refuses_a_slot_holding_another_function),
    CASE(time_us_reads_game_timer),
    CASE(main_story_follows_the_game_type),
    CASE(main_story_asks_again_at_most_once_a_second),
};

int main(int argc, char **argv) { return modkit::test::run(CASES, argc, argv); }
