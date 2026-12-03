// SPDX-License-Identifier: MIT

// hud_test.cpp: tests of the player HUD and the rifle scope (features/hud.cpp)
//
//   hud_test.exe [case ...]
//
// hud.cpp is compiled into this file, so a case can reach its own state, and camera.cpp with it: the HUD follows
// the camera's scope mode, which the cases set

#include "features/camera.cpp"
#include "features/hud.cpp"

#include "../fakes.h"
#include "arc-modkit/test.h"

using namespace tew;
using modkit::test::check;

// ---- HUD and scope -----------------------------------------------------------------------------------------------

// a stand-in for Calc that places like the game's for a top-left element (in * scale), and a way to call a stub as
// the game does: Calc's four arguments in rcx, rdx, r8 and r9, and the element in rbx, rsi, rdi and r14
static void *g_calc_seen;
static uint32_t g_calc_flags;
// Calc as the game's places a left or right, top or bottom anchored point (see hud.cpp)
static void fake_calc_anchored(void *calc, uint32_t flags, const float *in, float *out) {
    const float *c = (const float *)calc;
    float s = c[2];
    g_calc_flags = flags;
    out[0] = flags & 0x4 ? c[0] - (1280 - in[0]) * s + c[3] : in[0] * s - c[3];
    out[1] = flags & 0x40 ? c[1] - (720 - in[1]) * s + c[4] : in[1] * s - c[4];
    out[2] = out[3] = s;
}
static void fake_calc(void *calc, uint32_t flags, const float *in, float *out) {
    (void)flags;
    g_calc_seen = calc;
    float s = ((float *)calc)[2];
    out[0] = in[0] * s, out[1] = in[1] * s, out[2] = s, out[3] = s;
}
extern "C" void call_stub(void *stub, void *element, void *calc, uint32_t flags, const float *in, float *out,
                          void *frame);
__asm__(".text\n.globl call_stub\n.def call_stub; .scl 2; .type 32; .endef\n.seh_proc call_stub\ncall_stub:\n"
        "  pushq %rbp\n  .seh_pushreg %rbp\n  pushq %rbx\n  .seh_pushreg %rbx\n  pushq %rsi\n  .seh_pushreg %rsi\n"
        "  pushq %rdi\n  .seh_pushreg %rdi\n  pushq %r14\n  .seh_pushreg %r14\n  subq $0x20, %rsp\n"
        "  .seh_stackalloc 0x20\n  .seh_endprologue\n"
        "  movq %rcx, %rax\n  movq %rdx, %rbx\n  movq %rdx, %rsi\n  movq %rdx, %rdi\n  movq %rdx, %r14\n"
        "  movq %r8, %rcx\n  movl %r9d, %edx\n  movq 0x70(%rsp), %r8\n  movq 0x78(%rsp), %r9\n  movq 0x80(%rsp), %rbp\n"
        "  call *%rax\n  addq $0x20, %rsp\n  popq %r14\n  popq %rdi\n  popq %rsi\n  popq %rbx\n  popq %rbp\n  ret\n"
        ".seh_endproc\n");

static int g_test_letterbox;
static float g_calc_1080p[7] = {1920, 1080, 1.5f, 0, 0, 0, 0};

// a sprite render's frame: [frame + 0x4890] is the idSWF*, whose first field points to its file name
struct Swf {
    const char *name;
};
static Swf g_swf_hud = {"swf/life_gauge/life_gauge.swf"}, g_swf_pause = {"swf/pause/pause_en.swf"};
static uint8_t g_frame_hud[RENDER_THIS + 8], g_frame_pause[RENDER_THIS + 8];

static void hud_reset() {
    void *p = &g_swf_hud;
    memcpy(g_frame_hud + RENDER_THIS, &p, 8);
    p = &g_swf_pause;
    memcpy(g_frame_pause + RENDER_THIS, &p, 8);
    hud::o_calc = fake_calc;
    hud::g_letterbox = &g_test_letterbox;
    hud::g_settings = Settings();
    hud::g_scope_bars_off = false;
    camera::g_scoped = false;
}

// a camera mode change, as the game makes one
static void camera_mode(const char *name, float fov, float dist) {
    uint8_t e[ENTRY_SIZE], o[ENTRY_SIZE];
    make_entry(e, name, fov, dist);
    camera::mode_change(e, o);
}

// a made-up element that names itself both ways: as a sprite record (+0x38 its instance, whose +0x60 points to its
// name) and as an effect (+0x80 its decl, whose +0x8 points to its name)
static uint8_t g_elem[0x90], g_elem_inst[0x68], g_elem_decl[0xc8];
static void make_element() {
    void *p = g_elem_inst;
    memcpy(g_elem + 0x38, &p, 8);
    const char *n = "test_sprite";
    memcpy(g_elem_inst + 0x60, &n, 8);
    p = g_elem_decl;
    memcpy(g_elem + 0x80, &p, 8);
    n = "test_effect";
    memcpy(g_elem_decl + 0x8, &n, 8);
}

static void ui(const char *what, void *stub, void *frame, int letterbox, float raise, uint32_t flags, float *calc,
               float want_y) {
    float in[2] = {100, 50}, out[4] = {0};
    char buf[200], want[48];
    int kind = stub == (void *)hud::hud_stub_fx1   ? 1
               : stub == (void *)hud::hud_stub_fx2 ? 2
               : stub == (void *)hud::hud_stub_fx3 ? 3
                                                   : 0;
    g_test_letterbox = letterbox;
    hud::g_settings.hud_toward_edge = raise;
    g_calc_seen = nullptr;
    make_element();
    memset(hud::g_ui_seen, 0, sizeof hud::g_ui_seen);  // so this placement is logged
    capture_log();
    call_stub(stub, g_elem, calc, flags, in, out, frame);
    modkit::log::close();
    if (kind) snprintf(want, sizeof want, "ui effect%d test_effect align", kind);
    else snprintf(want, sizeof want, " test_sprite align %#x", flags);
    snprintf(buf, sizeof buf, "%s: y %.1f (want %.1f), x %.1f", what, out[1], want_y, out[0]);
    check(close_to(out[1], want_y) && close_to(out[0], 100 * calc[2]) && g_calc_seen == calc &&
              strstr(g_log_text, want),
          buf);
}

static void *const SP = (void *)hud::hud_stub_sprite, *const F1 = (void *)hud::hud_stub_fx1,
                  *const F2 = (void *)hud::hud_stub_fx2,
                  *const F3 = (void *)hud::hud_stub_fx3;

static void hud_raise_through_each_stub() {  // 62 layout units; scale 1.5 at 1080 lines = 93
    hud_reset();
    ui("HUD sprite, top-left, letterbox off: raised 93", SP, g_frame_hud, 0, 62, 0x22, g_calc_1080p, 75 - 93);
    ui("another SWF's top-left sprite: unchanged", SP, g_frame_pause, 0, 62, 0x22, g_calc_1080p, 75);
    ui("a sprite whose SWF can't be read: unchanged", SP, nullptr, 0, 62, 0x22, g_calc_1080p, 75);
    ui("top-left effect, stub 1: raised", F1, nullptr, 0, 62, 0x22, g_calc_1080p, 75 - 93);
    ui("top-left effect, stub 2: raised", F2, nullptr, 0, 62, 0x22, g_calc_1080p, 75 - 93);
    ui("top-left effect, stub 3: raised", F3, nullptr, 0, 62, 0x22, g_calc_1080p, 75 - 93);
    check(strstr(g_log_text, "ui effect3 test_effect") != nullptr, "the stub passes its kind");
    ui("letterbox on: unchanged", SP, g_frame_hud, 1, 62, 0x22, g_calc_1080p, 75);
    ui("raise 0: unchanged", SP, g_frame_hud, 0, 0, 0x22, g_calc_1080p, 75);
    ui("top-right: unchanged", SP, g_frame_hud, 0, 62, 0x24, g_calc_1080p, 75);
    ui("bottom-left: unchanged", F1, nullptr, 0, 62, 0x42, g_calc_1080p, 75);
    ui("top-centre: unchanged", SP, g_frame_hud, 0, 62, 0x21, g_calc_1080p, 75);
    ui("centre-left: unchanged", F2, nullptr, 0, 62, 0x12, g_calc_1080p, 75);
    float k4[7] = {3840, 2160, 3, 38.4f, 0, 0, 0};
    ui("4K: raised 62 x 3 = 186", SP, g_frame_hud, 0, 62, 0x22, k4, 150 - 186);
    float wide[7] = {3840, 1080, 1.5f, 0, 0, 0, 0};
    ui("32:9: the same layout amount", F3, nullptr, 0, 62, 0x22, wide, 75 - 93);
}

// a scope mode puts the HUD back at the game's height until the next mode
static void hud_back_under_the_scope_bars() {
    hud_reset();
    camera_mode("rifle_aim0", 20, 50);
    ui("scoped: unchanged", SP, g_frame_hud, 0, 62, 0x22, g_calc_1080p, 75);
    ui("scoped, effect: unchanged", F3, nullptr, 0, 62, 0x22, g_calc_1080p, 75);
    camera_mode("idle", 65, 95);
    ui("out of the scope: raised again", SP, g_frame_hud, 0, 62, 0x22, g_calc_1080p, 75 - 93);
}

static void hud_stays_raised_in_a_scope_without_bars() {
    hud_reset();
    hud::g_scope_bars_off = true;
    camera_mode("rifle_aim0", 20, 50);
    ui("scoped, bars removed: still raised", SP, g_frame_hud, 0, 62, 0x22, g_calc_1080p, 75 - 93);
    camera_mode("idle", 65, 95);
    hud::g_scope_bars_off = false;
    check(GetTickCount64() - camera::g_scoped_at < 1000, "entering a scope mode records the time");
}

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
    hud::g_scope_drawn_at = GetTickCount64() - drawn_ago;
    g_lb_seen = nullptr;
    hud::h_lbforce(ctl, 12.5f);
    hud::g_lb_began -= 1000;  // the next call is a later frame
    memcpy(&state, ctl + 4, 4);
    snprintf(buf, sizeof buf, "%s: on %d forced %d state %d", what, ctl[0], ctl[1], state);
    bool gone = ctl[0] == 0 && ctl[1] == 0 && state == 2;
    check(g_lb_seen == ctl && close_to(g_lb_seen_t, 12.5f) && (want_gone ? gone : !forces || !gone), buf);
}

// frame by frame: a forcing that starts just after the camera enters a scope mode is removed until the game stops it;
// any other is the game's
static void letterbox_forced_in_the_scope_only() {
    hud_reset();
    hud::o_lbforce = fake_lbforce;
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

// a made-up effect: +0x80 its decl (name pointer at +8), +0x88 its render model (scale x, y, z at +0x110)
static uint8_t g_fx[0xa0], g_fx_decl[0xc8], g_fx_model[0x120];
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
static void fx_named(const char *name) {
    void *p = g_fx_decl, *m = g_fx_model;
    const char *n = name;
    memset(g_fx_decl, 0, sizeof g_fx_decl);
    memcpy(g_fx_decl + 8, &n, 8);
    memcpy(g_fx + 0x80, &p, 8);
    memcpy(g_fx + 0x88, &m, 8);
    float one = 1.0f;
    for (int i = 0; i < 3; i++) memcpy(g_fx_model + 0x110 + 4 * i, &one, 4);
}

// the scope's image: the game's height stretch flag on its decl, and the same scale on its width
static void scope_image_fills_the_screen() {
    uint8_t ctl[0x24] = {0};
    hud::g_lb_ctl = ctl;
    hud::g_scope_decl = nullptr;
    fx_named("_2d/sighting/handgun");
    hud::scope_fill(g_fx, 0);
    check(g_fx_decl[0xc1] == 0 && close_to(model_sx(), 1.0f), "another effect: untouched");
    fx_named("_2d/sighting/sniper");
    fx_stages();
    hud::scope_fill(g_fx, 0);
    check(g_fx_decl[0xc1] == 2 && close_to(model_sx(), 1.40625f) && hud::g_scope_decl == g_fx_decl,
          "the scope, letterbox off, no bars: stretch flag set, width 1.40625");
    check(ui_x(0) == 640 && ui_x(1) == 249 && GetTickCount64() - hud::g_scope_drawn_at < 1000,
          "the side fill moves out with it (362 -> 249), the centred piece stays; drawn time noted");
    ctl[0] = 1;
    hud::scope_fill(g_fx, 0);
    check(close_to(model_sx(), 1.0f) && ui_x(1) == 362, "the scope with the game's bars showing: width 1, fill back");
    ctl[0] = 0;
    g_fx_decl[0xc1] = 0;  // the decl loaded again in its place, with the game's values
    fx_stages();
    hud::scope_fill(g_fx, 0);
    check(g_fx_decl[0xc1] == 2 && ui_x(1) == 249, "a reloaded decl is found again and stretched");
    ctl[0] = 1;
    hud::scope_fill(g_fx, 0);
    ctl[0] = 0;
    hud::scope_fill(g_fx, 1);
    check(close_to(model_sx(), 1.0f), "the scope with the letterbox on: width 1");
    memset(g_fx + 0x88, 0, 8);
    hud::scope_fill(g_fx, 0);
    check(true, "no render model: nothing written, no crash");
    hud::g_lb_ctl = nullptr;
}

static void hud_swf_is_the_life_gauge() {
    check(hud::is_hud_swf("swf/life_gauge/life_gauge.swf") && hud::is_hud_swf("swf/dlc/Life_Gauge_kid.swf") &&
              !hud::is_hud_swf("swf/pause/pause_en.swf") &&
              !hud::is_hud_swf("swf/load_screen/load_screen_en_xb1.swf") &&
              !hud::is_hud_swf("life_gaug") && !hud::is_hud_swf(""),
          "is_hud_swf matches the life gauge's file, in any case");
    check(hud::is_hud_swf("swf/life_gauge/life_gauge_npc.swf") &&
              hud::has("swf/life_gauge/Life_Gauge_NPC.swf", PARTNER_SWF) &&
              !hud::has("swf/life_gauge/life_gauge.swf", PARTNER_SWF),
          "the partner's gauge is a HUD SWF, told apart from the player's");
}

static void hud_code_match_and_redirect() {
    size_t size = RVA_UI_FX3 + 0x1000;
    uint8_t *base = new_image(size);
    check(!hud_code_matches(base), "no UI code: the HUD code doesn't match");
    memcpy(base + RVA_CALC, SIG_CALC, sizeof SIG_CALC);
    memcpy(base + RVA_UI_RENDER, SIG_UI_RENDER, sizeof SIG_UI_RENDER);
    put_sig_call(base, RVA_UI_SPRITE, SIG_UI_SPRITE, sizeof SIG_UI_SPRITE, RVA_CALC);
    put_sig_call(base, RVA_UI_FX1, SIG_UI_FX1, sizeof SIG_UI_FX1, RVA_CALC);
    put_sig_call(base, RVA_UI_FX2, SIG_UI_FX2, sizeof SIG_UI_FX2, RVA_CALC);
    put_sig_call(base, RVA_UI_FX3, SIG_UI_FX3, sizeof SIG_UI_FX3, RVA_CALC + 4);
    check(!hud_code_matches(base), "a UI call aimed elsewhere doesn't match");
    put_sig_call(base, RVA_UI_FX3, SIG_UI_FX3, sizeof SIG_UI_FX3, RVA_CALC);
    check(hud_code_matches(base), "the expected UI code matches");
    check(modkit::redirect_call(base + RVA_UI_SPRITE, (const void *)hud::hud_stub_sprite),
          "redirect the sprite's UI call");
    int32_t rel;
    memcpy(&rel, base + RVA_UI_SPRITE + 1, 4);
    uint8_t *stub = base + RVA_UI_SPRITE + 5 + rel;
    uint64_t target;
    memcpy(&target, stub + 6, 8);
    check(stub[0] == 0xff && stub[1] == 0x25 && target == (uint64_t)hud::hud_stub_sprite,
          "the sprite's UI call reaches its stub");
    check(!hud_code_matches(base), "a redirected UI call no longer matches");
    VirtualFree(base, 0, MEM_RELEASE);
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
    check(modkit::redirect_call(base + RVA_LB_FORCE_CALL, (const void *)hud::h_lbforce) && !lb_code_matches(base),
          "redirect the letterbox call; it no longer matches");
    VirtualFree(base, 0, MEM_RELEASE);
}

// the HUD in the bottom right, at 3840x2160 (scale 3, safe margin 38.4) with the game's anchoring: the block's far
// corner lands as far from the bottom and right edges as the game puts its near corner from the top and left. the
// game functions say main story (type 0) or a DLC (3).
static void hud_bottom_right_placement() {
    using hud::HUD_BLOCK_X, hud::HUD_BLOCK_Y, hud::HUD_BLOCK_W, hud::HUD_BLOCK_H, hud::HUD_NUDGE;
    using hud::PARTNER_TOP, hud::PARTNER_H, hud::PARTNER_GAP, hud::PARTNER_ROOM;
    hud_reset();
    uint8_t *base = state_image();
    static float k4[7] = {3840, 2160, 3, 38.4f, 0, 0, 0};
    static Swf swf_inv = {INVENTORY_SWF}, swf_other = {"swf/make_bolt/make_bolt.swf"},
               swf_sub = {"swf/subtitles/subtitle_fr.swf"}, swf_partner = {"swf/life_gauge/life_gauge_npc.swf"};
    static uint8_t frame_inv[RENDER_THIS + 8], frame_other[RENDER_THIS + 8], frame_sub[RENDER_THIS + 8],
        frame_partner[RENDER_THIS + 8], counts[0x40], counts_inst[0x68];
    void *q = &swf_partner;
    memcpy(frame_partner + RENDER_THIS, &q, 8);
    q = &swf_inv;
    memcpy(frame_inv + RENDER_THIS, &q, 8);
    q = &swf_sub;
    memcpy(frame_sub + RENDER_THIS, &q, 8);
    q = &swf_other;
    memcpy(frame_other + RENDER_THIS, &q, 8);
    q = counts_inst;
    memcpy(counts + 0x38, &q, 8);
    const char *counts_name = INVENTORY_COUNTS;
    memcpy(counts_inst + 0x60, &counts_name, 8);
    hud::o_calc = fake_calc_anchored;
    fx_named("_2d/inventory/match_icon");
    float left = HUD_BLOCK_X * 3 - 38.4f;  // the game's margins: 159 px from the left
    float nudge = HUD_NUDGE * 3;            // set by eye: further from the right edge, nearer the bottom
    struct {
        const char *what;
        int corner, type, letterbox, scoped, kind;
        void *frame, *element;
        uint32_t flags;
        float in_x, in_y, want_x, want_y;
        uint32_t want_flags;
    } hud[] = {
        {"bottom right: the gauge's far corner, raise 62 pushing it down", 1, 0, 0, 0, 0, g_frame_hud, counts, 0x22,
         HUD_BLOCK_X + HUD_BLOCK_W, HUD_BLOCK_Y + HUD_BLOCK_H, 3840 - left - nudge,
         2160 - (HUD_BLOCK_Y - 62) * 3 + nudge, 0x44},
        {"bottom right: an effect's near corner", 1, 0, 0, 0, 2, nullptr, g_fx, 0x22, HUD_BLOCK_X, HUD_BLOCK_Y,
         3840 - left - HUD_BLOCK_W * 3 - nudge, 2160 - (HUD_BLOCK_Y - 62 + HUD_BLOCK_H) * 3 + nudge, 0x44},
        {"bottom right, letterbox on: no raise", 1, 0, 1, 0, 0, g_frame_hud, counts, 0x22, HUD_BLOCK_X + HUD_BLOCK_W,
         HUD_BLOCK_Y + HUD_BLOCK_H, 3840 - left - nudge, 2160 - HUD_BLOCK_Y * 3 + nudge, 0x44},
        {"bottom right, scoped with the game's bars: no raise", 1, 0, 0, 1, 2, nullptr, g_fx, 0x22,
         HUD_BLOCK_X + HUD_BLOCK_W, HUD_BLOCK_Y + HUD_BLOCK_H, 3840 - left - nudge, 2160 - HUD_BLOCK_Y * 3 + nudge,
         0x44},
        {"bottom right in a DLC: top left, raised", 1, 3, 0, 0, 0, g_frame_hud, counts, 0x22, 100, 50, 300 - 38.4f,
         150 - 186, 0x22},
        {"bottom right: the partner's gauge's bottom, the game's gap and the room above the HUD", 1, 0, 0, 0, 0,
         frame_partner, counts, 0x22, HUD_BLOCK_X, PARTNER_TOP + PARTNER_H, 3840 - left - HUD_BLOCK_W * 3 - nudge,
         2160 - (HUD_BLOCK_Y - 62 + HUD_BLOCK_H + PARTNER_GAP + PARTNER_ROOM) * 3 + nudge, 0x44},
        {"bottom right: the partner's gauge's top", 1, 0, 0, 0, 0, frame_partner, counts, 0x22, HUD_BLOCK_X,
         PARTNER_TOP, 3840 - left - HUD_BLOCK_W * 3 - nudge,
         2160 - (HUD_BLOCK_Y - 62 + HUD_BLOCK_H + PARTNER_GAP + PARTNER_ROOM + PARTNER_H) * 3 + nudge, 0x44},
        {"top left: the partner's gauge raised with the HUD", 0, 0, 0, 0, 0, frame_partner, counts, 0x22, 100, 50,
         300 - 38.4f, 150 - 186, 0x22},
        {"bottom right in a DLC: the partner's gauge top left, raised", 1, 3, 0, 0, 0, frame_partner, counts, 0x22,
         100, 50, 300 - 38.4f, 150 - 186, 0x22},
        {"top left: raised", 0, 0, 0, 0, 2, nullptr, g_fx, 0x22, 100, 50, 300 - 38.4f, 150 - 186, 0x22},
        {"bottom right: another SWF's top-left sprite stays", 1, 0, 0, 0, 0, g_frame_pause, counts, 0x22, 100, 50,
         300 - 38.4f, 150, 0x22},
        {"bottom right: the inventory's counts move up 46", 1, 0, 0, 0, 0, frame_inv, counts, 0x44, 770, 630,
         3840 - 510 * 3 + 38.4f, 2160 - 90 * 3 - 46 * 3, 0x44},
        {"bottom right: the subtitles' prompt moves down 30", 1, 0, 0, 0, 0, frame_sub, counts, 0x44, 770, 641,
         3840 - 510 * 3 + 38.4f, 2160 - 79 * 3 + 30 * 3, 0x44},
        {"bottom right: another SWF's bottom-right sprite stays", 1, 0, 0, 0, 0, frame_other, counts, 0x44, 770, 630,
         3840 - 510 * 3 + 38.4f, 2160 - 90 * 3, 0x44},
        {"bottom right: the inventory's top-right sprite stays", 1, 0, 0, 0, 0, frame_inv, counts, 0x24, 648, 391,
         3840 - (1280 - 648) * 3 + 38.4f, 391 * 3, 0x24},
        {"top left: the inventory's counts stay", 0, 0, 0, 0, 0, frame_inv, counts, 0x44, 770, 630,
         3840 - 510 * 3 + 38.4f, 2160 - 90 * 3, 0x44},
        {"bottom right in a DLC: the inventory's counts stay", 1, 3, 0, 0, 0, frame_inv, counts, 0x44, 770, 630,
         3840 - 510 * 3 + 38.4f, 2160 - 90 * 3, 0x44},
    };
    for (const auto &h : hud) {
        hud::g_settings.hud_position = h.corner;
        hud::g_settings.hud_toward_edge = 62;
        g_test_letterbox = h.letterbox;
        camera::g_scoped = h.scoped;
        hud::g_scope_bars_off = false;
        game_says(base, 0, h.type, true);
        float in[2] = {h.in_x, h.in_y}, out[4] = {0};
        hud::hud_calc(k4, h.flags, in, out, h.element, h.kind, h.frame);
        char what[200];
        snprintf(what, sizeof what, "%s: %.1f,%.1f (want %.1f,%.1f), flags %#x", h.what, out[0], out[1], h.want_x,
                 h.want_y, g_calc_flags);
        check(close_to(out[0], h.want_x) && close_to(out[1], h.want_y) && g_calc_flags == h.want_flags &&
                  in[0] == h.in_x && in[1] == h.in_y,
              what);
    }
    {
        hud::g_settings.hud_position = 1;
        game_state::init(base, false);
        g_test_letterbox = 0;
        camera::g_scoped = false;
        float in[2] = {100, 50}, out[4];
        hud::hud_calc(k4, 0x22, in, out, counts, 0, g_frame_hud);
        check(close_to(out[1], 150 - 186) && g_calc_flags == 0x22,
              "bottom right, the game's functions unchecked: top left, raised");
    }
    // whatever toward_edge is, the partner's gauge ends the game's gap and the room above the HUD's top, both moved by
    // it
    game_says(base, 0, 0, true);
    g_test_letterbox = 0;
    static const float lifts[] = {0.0f, 30.0f, 62.0f, 120.0f};
    for (float lift : lifts) {
        hud::g_settings.hud_toward_edge = lift;
        float top_in[2] = {HUD_BLOCK_X, HUD_BLOCK_Y}, bottom_in[2] = {HUD_BLOCK_X, PARTNER_TOP + PARTNER_H};
        float top[4], bottom[4], want_top = 2160 - (HUD_BLOCK_Y - lift + HUD_BLOCK_H) * 3 + nudge;
        hud::hud_calc(k4, 0x22, top_in, top, g_fx, 2, nullptr);
        hud::hud_calc(k4, 0x22, bottom_in, bottom, counts, 0, frame_partner);
        char what[160];
        snprintf(what, sizeof what, "toward_edge %.0f: the HUD's top at %.1f (want %.1f), the partner's gap %.1f",
                 lift, top[1], want_top, top[1] - bottom[1]);
        check(close_to(top[1], want_top) && close_to(top[1] - bottom[1], (PARTNER_GAP + PARTNER_ROOM) * 3), what);
    }
    hud_reset();
    VirtualFree(base, 0, MEM_RELEASE);
}

// ---- installing -----------------------------------------------------------------------------------------------------

// each part's install() on a made-up image holding the expected code, as the start-up thread calls it once the code
// checks pass: every patched call or function start is followed to the handler it should reach, and the log line is
// the one the C build wrote in game with the same settings

static uint8_t *hud_image() {
    uint8_t *base = new_image(RVA_UI_FX3 + 0x1000);
    memcpy(base + RVA_CALC, SIG_CALC, sizeof SIG_CALC);
    memcpy(base + RVA_UI_RENDER, SIG_UI_RENDER, sizeof SIG_UI_RENDER);
    put_sig_call(base, RVA_UI_SPRITE, SIG_UI_SPRITE, sizeof SIG_UI_SPRITE, RVA_CALC);
    put_sig_call(base, RVA_UI_FX1, SIG_UI_FX1, sizeof SIG_UI_FX1, RVA_CALC);
    put_sig_call(base, RVA_UI_FX2, SIG_UI_FX2, sizeof SIG_UI_FX2, RVA_CALC);
    put_sig_call(base, RVA_UI_FX3, SIG_UI_FX3, sizeof SIG_UI_FX3, RVA_CALC);
    return base;
}

// the stamina code and the game's two functions; with_skill adds the upgrade screen's key function and its format

static void install_hud() {
    for (int position = 0; position < 2; position++) {
        uint8_t *base = hud_image();
        Settings s;
        s.hud_position = position;
        capture_log();
        bool ok = hud::install(base, s);
        modkit::log::close();
        char what[160];
        snprintf(what, sizeof what, "install (position=%s): each UI call reaches its own stub",
                 HUD_POSITIONS[position]);
        check(ok && call_reaches(base + RVA_UI_SPRITE, (const void *)hud::hud_stub_sprite) &&
                  call_reaches(base + RVA_UI_FX1, (const void *)hud::hud_stub_fx1) &&
                  call_reaches(base + RVA_UI_FX2, (const void *)hud::hud_stub_fx2) &&
                  call_reaches(base + RVA_UI_FX3, (const void *)hud::hud_stub_fx3),
              what);
        snprintf(what, sizeof what, "install (position=%s): Calc and the letterbox setting are the game's",
                 HUD_POSITIONS[position]);
        check(hud::o_calc == (void *)(base + RVA_CALC) &&
                  hud::g_letterbox == (const volatile int *)(base + RVA_LETTERBOX) &&
                  hud::g_settings.hud_position == position,
              what);
        const char *want = position ? " HUD in the bottom right\n" : " HUD raise on\n";
        snprintf(what, sizeof what, "install (position=%s): logs \"%.*s\"", HUD_POSITIONS[position],
                 (int)strlen(want) - 2, want + 1);
        check(strstr(g_log_text, want) != nullptr, what);
    }
    hud_reset();
}

static void hud_ui_calls_for_the_scope() {
    Settings s;
    check(hud::ui_calls_needed(s), "the UI calls: needed at the defaults");
    s.hud_toward_edge = 0.0f;
    check(hud::ui_calls_needed(s), "the UI calls: needed for the full-screen scope with the HUD left where it is");
    s.fullscreen_scope = 0;
    check(!hud::ui_calls_needed(s), "the UI calls: not needed with the HUD left where it is and the scope's bars kept");
    s.hud_position = 1;
    check(hud::ui_calls_needed(s), "the UI calls: needed for the bottom right at toward_edge=0");
    s.hud_position = 0, s.hud_toward_edge = 1.0f;
    check(hud::ui_calls_needed(s), "the UI calls: needed for any raise");
    uint8_t *base = hud_image();
    s = Settings();
    s.hud_toward_edge = 0.0f;
    capture_log();
    bool ok = hud::install(base, s);
    modkit::log::close();
    check(ok && strstr(g_log_text, " UI calls redirected for the scope; HUD unchanged\n") != nullptr,
          "install (toward_edge=0, top_left): logs that the UI calls serve the scope alone");
    hud_reset();
}

static void install_scope() {
    uint8_t *base = new_image(RVA_LB_FORCE + 0x1000);
    memcpy(base + RVA_LB_FORCE, SIG_LB_FORCE, sizeof SIG_LB_FORCE);
    put_sig_call(base, RVA_LB_FORCE_CALL, SIG_LB_FORCE_CALL, sizeof SIG_LB_FORCE_CALL, RVA_LB_FORCE);
    check(lb_code_matches(base), "install: the made-up letterbox image matches");
    capture_log();
    bool ok = hud::install_scope(base, Settings());
    modkit::log::close();
    check(ok && hud::g_scope_bars_off && call_reaches(base + RVA_LB_FORCE_CALL, (const void *)hud::h_lbforce) &&
              hud::o_lbforce == (void *)(base + RVA_LB_FORCE),
          "install: the letterbox call reaches h_lbforce, which passes on to the game's");
    check(strstr(g_log_text, " full-screen scope on\n") != nullptr, "install: logs \"full-screen scope on\"");
    hud_reset();
}

static const modkit::test::Case CASES[] = {
    CASE(hud_raise_through_each_stub),
    CASE(hud_back_under_the_scope_bars),
    CASE(hud_stays_raised_in_a_scope_without_bars),
    CASE(letterbox_forced_in_the_scope_only),
    CASE(scope_image_fills_the_screen),
    CASE(hud_swf_is_the_life_gauge),
    CASE(hud_code_match_and_redirect),
    CASE(letterbox_code_match_and_redirect),
    CASE(hud_bottom_right_placement),
    CASE(install_hud),
    CASE(install_scope),
    CASE(hud_ui_calls_for_the_scope),
};

int main(int argc, char **argv) { return modkit::test::run(CASES, argc, argv); }
