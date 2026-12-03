// SPDX-License-Identifier: MIT

// scope_test.cpp: tests of the rifle scope full-screen, without the game's letterbox bars (features/scope.cpp)
//
//   scope_test.exe [case ...]
//
// scope.cpp is compiled into this file, so a case can reach its own state, and camera.cpp with it: the scope follows
// the camera's scope mode, which the cases set

#include "features/camera.cpp"
#include "features/scope.cpp"

#include "../fakes.h"
#include "arc-modkit/test.h"

using namespace tew;
using modkit::test::check;

static int g_test_letterbox;

static void scope_reset() {
    scope::g_letterbox = &g_test_letterbox;
    scope::g_full_screen = false;
    camera::g_scoped = false;
}

// ---- the forced letterbox ------------------------------------------------------------------------------------------

static uint8_t *g_lb_seen;
static float g_lb_seen_t;
static int g_game_forces;
static void fake_lbforce(uint8_t *ctl, float now) {  // the game deciding whether to force the bars
    g_lb_seen = ctl, g_lb_seen_t = now;
    ctl[0] = (uint8_t)g_game_forces, ctl[1] = (uint8_t)g_game_forces;
    if (g_game_forces) memset(ctl + 4, 0, 4);
}

// one frame of the forced letterbox; scoped_ago: ms since a scope mode came through the camera; drawn_ago: since the
// scope's image was placed
static void lb(const char *what, int letterbox, int forces, int scoped, ULONGLONG scoped_ago, ULONGLONG drawn_ago,
               int want_gone) {
    uint8_t ctl[0x24] = {0};
    int state, two = 2;
    char buf[160];
    memcpy(ctl + 4, &two, 4);
    g_test_letterbox = letterbox;
    g_game_forces = forces;
    camera::g_scoped = scoped;
    camera::g_scoped_at = GetTickCount64() - scoped_ago;
    scope::g_scope_drawn_at = GetTickCount64() - drawn_ago;
    g_lb_seen = nullptr;
    scope::h_lbforce(ctl, 12.5f);
    scope::g_lb_began -= 1000;  // the next call is a later frame
    memcpy(&state, ctl + 4, 4);
    snprintf(buf, sizeof buf, "%s: on %d forced %d state %d", what, ctl[0], ctl[1], state);
    bool gone = ctl[0] == 0 && ctl[1] == 0 && state == 2;
    check(g_lb_seen == ctl && close_to(g_lb_seen_t, 12.5f) && (want_gone ? gone : !forces || !gone), buf);
}

// frame by frame: a forcing that starts just after the camera enters a scope mode is removed until the game stops it;
// any other is the game's
static void letterbox_forced_in_the_scope_only() {
    scope_reset();
    scope::o_lbforce = fake_lbforce;
    lb("not forced", 0, 0, 0, 100000, 100000, 0);
    lb("scope: forced 33 ms after the camera, image not drawn yet: bars gone", 0, 1, 1, 33, 100000, 1);
    lb("held in the scope, image drawn: still gone", 0, 1, 1, 20000, 10, 1);
    lb("paused in the scope (image not drawn, game still forcing): the game's", 0, 1, 1, 20000, 500, 0);
    lb("back from the pause, image drawn: gone again", 0, 1, 1, 20000, 10, 1);
    lb("camera out, game still forcing for a frame: still gone", 0, 1, 0, 20000, 10, 1);
    lb("the game stops forcing", 0, 0, 0, 20000, 10, 0);
    lb("forced while not scoped (title screens): the game's", 0, 1, 0, 100000, 100000, 0);
    lb("still forced: still the game's", 0, 1, 0, 100000, 100000, 0);
    lb("not forced", 0, 0, 0, 100000, 100000, 0);
    lb("forced with a stale scope flag (quit to title while scoped): the game's", 0, 1, 1, 5000, 5000, 0);
    lb("not forced", 0, 0, 1, 5000, 5000, 0);
    lb("scope, paused, then quit to the title, forced all along: the game's", 0, 1, 1, 33, 100000, 1);
    lb("  (paused)", 0, 1, 1, 3000, 2000, 0);
    lb("  (title)", 0, 1, 1, 30000, 29000, 0);
    lb("not forced", 0, 0, 0, 100000, 100000, 0);
    lb("scope with the letterbox on: the game's", 1, 1, 1, 33, 10, 0);
    lb("not forced", 0, 0, 0, 100000, 100000, 0);
    camera::g_scoped = false;
}

static void letterbox_code_match_and_redirect() {
    size_t size = RVA_LB_FORCE + 0x1000;
    uint8_t *base = new_image(size);
    check(!lb_code_matches(base), "no letterbox code: it doesn't match");
    memcpy(base + RVA_LB_FORCE, SIG_LB_FORCE, sizeof SIG_LB_FORCE);
    put_sig_call(base, RVA_LB_FORCE_CALL, SIG_LB_FORCE_CALL, sizeof SIG_LB_FORCE_CALL, RVA_LB_FORCE + 16);
    check(!lb_code_matches(base), "a letterbox call aimed elsewhere doesn't match");
    put_sig_call(base, RVA_LB_FORCE_CALL, SIG_LB_FORCE_CALL, sizeof SIG_LB_FORCE_CALL, RVA_LB_FORCE);
    check(lb_code_matches(base), "the expected letterbox code matches");
    check(modkit::redirect_call(base + RVA_LB_FORCE_CALL, (const void *)scope::h_lbforce) && !lb_code_matches(base),
          "redirect the letterbox call; it no longer matches");
    VirtualFree(base, 0, MEM_RELEASE);
}

// ---- the scope's image ---------------------------------------------------------------------------------------------

// the scope decl's stages, each a particle stage -> tngPrt_t -> tngPrtUi_t holding its positions
static uint8_t g_fx_stage[2][0x110], g_fx_prt[2][0xc8], g_fx_ui[2][0x20];
static void *g_fx_stages[2];
static int16_t ui_x(int i) {
    int16_t v;
    memcpy(&v, g_fx_ui[i], 2);
    return v;
}
static void fx_stages() {  // a centred piece and a side fill at x 362
    int16_t centre[6] = {640, 360, 0, 0, 0, 0}, fill[6] = {362, 360, 0, 0, 0, 0};
    void *p, *l = g_fx_stages;
    int n = 2;
    for (int i = 0; i < 2; i++) {
        memset(g_fx_ui[i], 0, sizeof g_fx_ui[i]);
        memcpy(g_fx_ui[i], i ? fill : centre, 12);
        p = g_fx_ui[i], memcpy(g_fx_prt[i] + 0x60, &p, 8);
        p = g_fx_prt[i], memcpy(g_fx_stage[i], &p, 8);
        g_fx_stages[i] = g_fx_stage[i];
    }
    memcpy(g_fx_decl + 104, &l, 8);
    memcpy(g_fx_decl + 112, &n, 4);
}
static float model_sx() {
    float v;
    memcpy(&v, g_fx_model + 0x114, 4);
    return v;
}
// the scope's image: the game's height stretch flag on its decl, and the same scale on its width
static void scope_image_fills_the_screen() {
    uint8_t ctl[0x24] = {0};
    scope::g_lb_ctl = ctl;
    scope::g_scope_decl = nullptr;
    fx_named("_2d/sighting/handgun");
    scope::effect_placed(g_fx, 0);
    check(g_fx_decl[0xc1] == 0 && close_to(model_sx(), 1.0f), "another effect: untouched");
    fx_named("_2d/sighting/sniper");
    fx_stages();
    scope::effect_placed(g_fx, 0);
    check(g_fx_decl[0xc1] == 2 && close_to(model_sx(), 1.40625f) && scope::g_scope_decl == g_fx_decl,
          "the scope, letterbox off, no bars: stretch flag set, width 1.40625");
    check(ui_x(0) == 640 && ui_x(1) == 249 && GetTickCount64() - scope::g_scope_drawn_at < 1000,
          "the side fill moves out with it (362 -> 249), the centred piece stays; drawn time noted");
    ctl[0] = 1;
    scope::effect_placed(g_fx, 0);
    check(close_to(model_sx(), 1.0f) && ui_x(1) == 362, "the scope with the game's bars showing: width 1, fill back");
    ctl[0] = 0;
    g_fx_decl[0xc1] = 0;  // the decl loaded again in its place, with the game's values
    fx_stages();
    scope::effect_placed(g_fx, 0);
    check(g_fx_decl[0xc1] == 2 && ui_x(1) == 249, "a reloaded decl is found again and stretched");
    ctl[0] = 1;
    scope::effect_placed(g_fx, 0);
    ctl[0] = 0;
    scope::effect_placed(g_fx, 1);
    check(close_to(model_sx(), 1.0f), "the scope with the letterbox on: width 1");
    memset(g_fx + 0x88, 0, 8);
    scope::effect_placed(g_fx, 0);
    check(true, "no render model: nothing written, no crash");
    scope::g_lb_ctl = nullptr;
}

// ---- installing -----------------------------------------------------------------------------------------------------

static void install_scope() {
    uint8_t *base = new_image(RVA_LB_FORCE + 0x1000);
    memcpy(base + RVA_LB_FORCE, SIG_LB_FORCE, sizeof SIG_LB_FORCE);
    put_sig_call(base, RVA_LB_FORCE_CALL, SIG_LB_FORCE_CALL, sizeof SIG_LB_FORCE_CALL, RVA_LB_FORCE);
    check(lb_code_matches(base), "install: the made-up letterbox image matches");
    capture_log();
    bool ok = scope::install(base, Settings());
    modkit::log::close();
    check(ok && scope::g_full_screen && call_reaches(base + RVA_LB_FORCE_CALL, (const void *)scope::h_lbforce) &&
              scope::o_lbforce == (void *)(base + RVA_LB_FORCE),
          "install: the letterbox call reaches h_lbforce, which passes on to the game's");
    check(strstr(g_log_text, " full-screen scope on\n") != nullptr, "install: logs \"full-screen scope on\"");
    scope_reset();
}

static const modkit::test::Case CASES[] = {
    CASE(letterbox_forced_in_the_scope_only),
    CASE(scope_image_fills_the_screen),
    CASE(letterbox_code_match_and_redirect),
    CASE(install_scope),
};

int main(int argc, char **argv) { return modkit::test::run(CASES, argc, argv); }
