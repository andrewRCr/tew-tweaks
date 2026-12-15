// SPDX-License-Identifier: MIT

// drain_test.cpp: tests of attacks that drain the player's health every frame (features/drain.cpp)
//
//   drain_test.exe [case ...]
//
// drain.cpp is compiled into this file, so a case can reach its own state

#include "features/drain.cpp"

#include "../fakes.h"
#include "arc-modkit/test.h"

using namespace tew;
using modkit::test::check;

// ---- grab drains --------------------------------------------------------------------------------------------------

// one second of a drain's hits at a frame rate, one a frame, its game time in microseconds (or whole milliseconds, as
// a timer kept in ms would give): how many go through
static int drain_passes(double fps, bool whole_ms) {
    drain::Pace paces[drain::PACES] = {};
    static const char decl = 0;
    int n = (int)(fps + 0.5), passed = 0;
    for (int i = 0; i < n; i++) {
        double us = i * 1e6 / fps;
        int64_t t = whole_ms ? (int64_t)(us / 1000) * 1000 : (int64_t)(us + 0.5);
        passed += drain::pass(paces, drain::PACES, &decl, t);
    }
    return passed;
}

static void drain_paced_at_each_frame_rate() {
    struct {
        const char *what;
        double fps;
        bool whole_ms;
        int lo, hi;
    } rates[] = {
        {"30 fps: every hit, as the game has it", 30, false, 30, 30},
        {"30 fps in whole ms (33, 33, 34): every hit", 30, true, 30, 30},
        {"60 fps: every other hit", 60, false, 30, 30},
        {"60 fps in whole ms (16, 17, 17)", 60, true, 30, 31},
        {"45 fps: two hits in three", 45, false, 30, 31},
        {"120 fps", 120, false, 30, 30},
        {"144 fps", 144, false, 29, 31},
        {"20 fps: every hit, none added", 20, false, 20, 20},
    };
    for (const auto &r : rates) {
        int got = drain_passes(r.fps, r.whole_ms);
        char what[120];
        snprintf(what, sizeof what, "drain at %s: %d hits in 1 s (want %d to %d)", r.what, got, r.lo, r.hi);
        check(got >= r.lo && got <= r.hi, what);
    }
}

static void drain_leaves_other_hits() {
    drain::Pace p[drain::PACES] = {};
    static const char a = 0, b = 0;
    check(drain::pass(p, drain::PACES, &a, 1000000) && drain::pass(p, drain::PACES, &a, 1000000),
          "a drain's first hit goes through, and a repeat in the same frame");
    check(!drain::pass(p, drain::PACES, &a, 1016667), "a repeat a 60th of a second later is held back");
    check(drain::pass(p, drain::PACES, &b, 1016667), "another damage type's first hit goes through");
    check(drain::pass(p, drain::PACES, &a, 1033334), "a 30th of a second after the last that went through: through");
    check(drain::pass(p, drain::PACES, &a, 1300000), "after a gap longer than 200 ms, a new drain: through");
    check(!drain::pass(p, drain::PACES, &a, 1316667) && drain::pass(p, drain::PACES, &a, 500000),
          "time going back (a load) starts the drain again: through");
}

// two drains at once, each paced by its own damage type: at 60 fps each lets 30 hits through in a second
static void drain_two_drains_at_once() {
    drain::Pace p[drain::PACES] = {};
    static const char a = 0, b = 0;
    int na = 0, nb = 0;
    for (int i = 0; i < 60; i++) {
        int64_t t = (int64_t)(i * 1e6 / 60 + 0.5);
        na += drain::pass(p, drain::PACES, &a, t);
        nb += drain::pass(p, drain::PACES, &b, t);
    }
    char what[96];
    snprintf(what, sizeof what, "two drains at 60 fps: %d and %d hits in 1 s (want 30 each)", na, nb);
    check(na == 30 && nb == 30, what);
}

// the game's Damage, for the install case: what it was given, and 0.75 dealt
static uintptr_t g_damage_args[8];
static int g_damage_calls;
static float fake_damage(void *self, uintptr_t a2, uintptr_t a3, const uint8_t *decl, uintptr_t a5, uintptr_t a6,
                         uintptr_t a7, uintptr_t a8) {
    uintptr_t got[8] = {(uintptr_t)self, a2, a3, (uintptr_t)decl, a5, a6, a7, a8};
    memcpy(g_damage_args, got, sizeof got);
    g_damage_calls++;
    return 0.75f;
}

static void drain_install_and_dispatch() {
    DrainCode bad = {};
    check(!drain::install(bad, Settings()), "install: refuses unresolved DrainCode");

    uint8_t *state = state_image();
    uint8_t *base = new_image(0x2000);
    uint64_t fn = (uint64_t)(base + 0x100);
    memcpy(base + 0x800, &fn, 8);
    memcpy(base + 0x808, &fn, 8);
    DrainCode code = {};
    code.ok = true;
    code.player_damage = base + 0x100;
    code.player_slot = base + 0x800;
    code.boxman_slot = base + 0x808;

    check(drain::install(code, Settings()), "install the pacing function");
    uint64_t slot1, slot2;
    memcpy(&slot1, code.player_slot, 8);
    memcpy(&slot2, code.boxman_slot, 8);
    check(slot1 == (uint64_t)drain::h_damage && slot2 == slot1, "both players' Damage slots hold it");
    drain::o_damage = fake_damage;  // the game's Damage
    memset(drain::g_paces, 0, sizeof drain::g_paces);
    typedef float (*slot_fn)(void *, uintptr_t, uintptr_t, const uint8_t *, uintptr_t, uintptr_t, uintptr_t,
                             uintptr_t);
    slot_fn call = (slot_fn)(void *)slot1;
    static uint8_t choking[0xd0], other[0xd0];
    const char *name = "damage/test/choking";
    memcpy(choking + 8, &name, 8);
    choking[DECL_IGNORE_SKIP] = 1;
    float got[5];
    int64_t times[5] = {5000000, 5016667, 5033334, 5050000, 5066667};
    for (int i = 0; i < 5; i++) {
        memcpy(g_game + FAKE_GAME_TIME_US, &times[i], 8);
        got[i] = call((void *)1, 2, 3, choking, 5, 6, 7, 8);
    }
    char what[160];
    snprintf(what, sizeof what, "a guard-off drain at 60 fps through the slot: %.2f %.2f %.2f %.2f %.2f (want 0.75 0 "
                                "0.75 0 0.75)",
             got[0], got[1], got[2], got[3], got[4]);
    check(close_to(got[0], 0.75f) && got[1] == 0 && close_to(got[2], 0.75f) && got[3] == 0 &&
              close_to(got[4], 0.75f) && g_damage_calls == 3,
          what);
    uintptr_t want[8] = {1, 2, 3, (uintptr_t)choking, 5, 6, 7, 8};
    check(!memcmp(g_damage_args, want, sizeof want), "the game's Damage is given every argument, stack ones too");
    memcpy(g_game + FAKE_GAME_TIME_US, &times[4], 8);
    check(close_to(call((void *)1, 2, 3, other, 5, 6, 7, 8), 0.75f) &&
              close_to(call((void *)1, 2, 3, other, 5, 6, 7, 8), 0.75f) && g_damage_calls == 5,
          "damage with the guard on goes through every time");
    check(close_to(call((void *)1, 2, 3, nullptr, 5, 6, 7, 8), 0.75f), "a call without a damage type goes through");
    VirtualFree(base, 0, MEM_RELEASE);
    VirtualFree(state, 0, MEM_RELEASE);
}

static const modkit::test::Case CASES[] = {
    CASE(drain_paced_at_each_frame_rate),
    CASE(drain_leaves_other_hits),
    CASE(drain_two_drains_at_once),
    CASE(drain_install_and_dispatch),
};

int main(int argc, char **argv) { return modkit::test::run(CASES, argc, argv); }
