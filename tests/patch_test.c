// patch_test.c: checks src/tew_tweaks.c outside the game.
//
//   patch_test.exe [image]
//
// Without an argument: a made-up image holding the expected code at the expected addresses checks the code match,
// the call redirect and the mode rules. With [image], a memory image of the running Steam EvilWithin.exe (its bytes
// from the image base to SizeOfImage), the code match is also checked against the real code. Exit status 0 if every
// check passes.
#include "../src/tew_tweaks.c"

static int g_fail, g_checks;

static void check(int ok, const char *what) {
    g_checks++;
    if (!ok) g_fail++;
    printf("%s  %s\n", ok ? "ok  " : "FAIL", what);
}

static int close_to(float a, float b) { return a - b < 0.01f && b - a < 0.01f; }

// A mode entry as the game copies it: an idStr name and the floats from +0x28.
static void make_entry(uint8_t *e, const char *name, float fov, float dist) {
    memset(e, 0, ENTRY_SIZE);
    int32_t len = (int32_t)strlen(name);
    memcpy(e, &len, 4);
    memcpy(e + 8, &name, 8);
    memcpy(e + ENTRY_FOV, &fov, 4);
    memcpy(e + ENTRY_DISTANCE, &dist, 4);
}

static float f_at(const uint8_t *e, int off) {
    float v;
    memcpy(&v, e + off, 4);
    return v;
}

static uint8_t g_seen_entry[ENTRY_SIZE];
static void *g_seen_view;
static void record(void *view, const void *entry) {
    g_seen_view = view;
    memcpy(g_seen_entry, entry, ENTRY_SIZE);
}

static void mode(const char *name, float fov, float dist, float want_fov, float want_dist) {
    uint8_t in[ENTRY_SIZE], out[ENTRY_SIZE], before[ENTRY_SIZE];
    char what[160];
    make_entry(in, name, fov, dist);
    memcpy(before, in, ENTRY_SIZE);
    adjust(in, out);
    snprintf(what, sizeof what, "%s %.1f/%.1f -> %.1f/%.1f (want %.1f/%.1f), entry unchanged", name, fov, dist,
             f_at(out, ENTRY_FOV), f_at(out, ENTRY_DISTANCE), want_fov, want_dist);
    check(close_to(f_at(out, ENTRY_FOV), want_fov) && close_to(f_at(out, ENTRY_DISTANCE), want_dist) &&
              !memcmp(in, before, ENTRY_SIZE) && !memcmp(out + 0x2c, in + 0x2c, 8) &&
              !memcmp(out + 0x38, in + 0x38, ENTRY_SIZE - 0x38),
          what);
}

// HUD: a stand-in for Calc that places like the game's for a top-left element (in * scale), and a way to call a
// stub as the game does: Calc's four arguments in rcx, rdx, r8 and r9, and the element in rbx, rsi, rdi and r14.
static void *g_calc_seen;
static uint32_t g_calc_flags;
// Calc as the game's places a left or right, top or bottom anchored point (see hud_calc).
static void fake_calc_anchored(void *calc, uint32_t flags, const float *in, float *out) {
    const float *c = calc;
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
void call_stub(void *stub, void *element, void *calc, uint32_t flags, const float *in, float *out, void *frame);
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

// A sprite render's frame: [frame + 0x4890] is the idSWF*, whose first field points to its file name.
static struct {
    const char *name;
} g_swf_hud = {"swf/life_gauge/life_gauge.swf"}, g_swf_pause = {"swf/pause/pause_en.swf"};
static uint8_t g_frame_hud[RENDER_THIS + 8], g_frame_pause[RENDER_THIS + 8];

static void ui(const char *what, void *stub, void *frame, int letterbox, float raise, uint32_t flags, float *calc,
               float want_y) {
    float in[2] = {100, 50}, out[4] = {0};
    char buf[200];
    g_test_letterbox = letterbox, g_hud_raise = raise;
    g_last_element = NULL, g_last_kind = -1, g_calc_seen = NULL;
    call_stub(stub, (void *)0x1230, calc, flags, in, out, frame);
    snprintf(buf, sizeof buf, "%s: y %.1f (want %.1f), x %.1f", what, out[1], want_y, out[0]);
    check(close_to(out[1], want_y) && close_to(out[0], 100 * calc[2]) && g_calc_seen == calc &&
              g_last_element == (void *)0x1230,
          buf);
}

static uint8_t *g_lb_seen;
static float g_lb_seen_t;
static int g_game_forces;
static void fake_lbforce(uint8_t *ctl, float now) {  // the game deciding whether to force the bars
    g_lb_seen = ctl, g_lb_seen_t = now;
    ctl[0] = (uint8_t)g_game_forces, ctl[1] = (uint8_t)g_game_forces;
    if (g_game_forces) memset(ctl + 4, 0, 4);
}

// One frame of the forced letterbox; scoped_ago: ms since a scope mode came through adjust(); drawn_ago: since the
// scope's image was placed.
static void lb(const char *what, int letterbox, int forces, int scoped, ULONGLONG scoped_ago, ULONGLONG drawn_ago,
               int want_gone) {
    uint8_t ctl[0x24] = {0};
    int state, two = 2;
    char buf[160];
    memcpy(ctl + 4, &two, 4);
    g_test_letterbox = letterbox, g_game_forces = forces, g_scoped = scoped;
    g_scoped_at = GetTickCount64() - scoped_ago;
    g_scope_drawn_at = GetTickCount64() - drawn_ago;
    g_lb_seen = NULL;
    h_lbforce(ctl, 12.5f);
    g_lb_began -= 1000;  // the next call is a later frame
    memcpy(&state, ctl + 4, 4);
    snprintf(buf, sizeof buf, "%s: on %d forced %d state %d", what, ctl[0], ctl[1], state);
    int gone = ctl[0] == 0 && ctl[1] == 0 && state == 2;
    check(g_lb_seen == ctl && close_to(g_lb_seen_t, 12.5f) && (want_gone ? gone : !forces || !gone), buf);
}

// A made-up effect: +0x80 its decl (name pointer at +8), +0x88 its render model (scale x, y, z at +0x110).
static uint8_t g_fx[0xa0], g_fx_decl[0xc8], g_fx_model[0x120];
static uint8_t g_fx_stage[2][0x110], g_fx_prt[2][0xc8], g_fx_ui[2][0x20];
static void *g_fx_stages[2];
static int16_t ui_x(int i) {
    int16_t v;
    memcpy(&v, g_fx_ui[i], 2);
    return v;
}
static void fx_stages(void) {  // a centred piece and a side fill at x 362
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
static float model_sx(void) {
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

static void put_sig_call(uint8_t *base, uint32_t call, const uint8_t *sig, size_t n, uint32_t target) {
    memcpy(base + call - (n - 1), sig, n);
    int32_t rel = (int32_t)(target - (call + 5));
    memcpy(base + call + 1, &rel, 4);
}

static void put_call(uint8_t *base, uint32_t rva, const uint8_t *before, uint32_t target) {
    memcpy(base + rva - 8, before, 9);
    int32_t rel = (int32_t)(target - (rva + 5));
    memcpy(base + rva + 1, &rel, 4);
}

// Stand-in for the game's stamina function: the loaded table's entry for the player's level, as it reads it.
static float stamina_add_stand_in(void *player) {
    uint8_t *decl;
    float *lv;
    int n, level;
    memcpy(&decl, (uint8_t *)player + PLAYER_UPGRADES, 8);
    memcpy(&n, decl + DECL_STAMINA_NUM, 4);
    if (n <= 0) return 0;
    memcpy(&lv, decl + DECL_STAMINA_LIST, 8);
    memcpy(&level, (uint8_t *)player + PLAYER_STAMINA_LEVEL, 4);
    return lv[level - 1];
}

int main(int argc, char **argv) {
    InitializeCriticalSection(&g_cs);
    g_t0 = GetTickCount64();

    // The mode rules, at the defaults (fov 78, aim_fov 68, aim_distance 25).
    mode("idle", 65, 95, 78, 95);
    mode("sprint_forward", 65, 120, 78, 120);
    mode("downstair", 60, 84, 72, 84);       // narrower than the standard view: in proportion
    mode("sneak_idle", 75, 90, 78, 90);      // wider: stops at the standard view
    mode("upstair", 70, 80, 78, 80);
    mode("ladder", 80, 65, 80, 65);          // the game already sets it wider than 78: its own angle
    mode("getup", 85, 80, 85, 80);
    mode("shotgun_aim", 48, 10, 68, 35);
    mode("Lying_Fire_Aim", 40, 175, 56.667f, 200);
    mode("melee_aim", 60, 45, 78, 70);       // capped at the standard view
    mode("rocketlauncher_aim", 60, 39, 78, 64);
    mode("throwable_aim", 65, 70, 78, 70);   // not narrower than the standard view: a view
    mode("sneaking_throwable_aim", 75, 100, 78, 100);
    mode("rifle_aim0", 20, 50, 20, 50);      // scope
    mode("rifle_aim1", 7, 50, 7, 50);
    g_fov = 90;
    mode("sneak_idle", 75, 90, 90, 90);
    mode("getup", 85, 80, 90, 80);
    g_fov = 70;
    mode("sneak_idle", 75, 90, 75, 90);      // the standard view set below the game's angle: the game's angle
    g_fov = 60;
    mode("idle", 65, 95, 60, 95);
    mode("sneak_idle", 75, 90, 69.231f, 90); // a narrower standard view narrows it in proportion
    g_fov = 78;
    g_fov = 0, g_aim_fov = 0, g_aim_distance = 0;
    mode("idle", 65, 95, 65, 95);
    mode("shotgun_aim", 48, 10, 48, 10);
    mode("odd_aim", 30, -5, 30, -5);         // settings 0: passed through untouched
    g_fov = 200;
    mode("idle", 65, 95, MAX_FOV, 95);
    g_fov = 78, g_aim_fov = 90, g_aim_distance = 20;
    mode("shotgun_aim", 48, 10, 90, 30);     // a gun aim set wider than the standard view is honoured
    mode("melee_aim", 60, 45, 90, 65);
    g_fov = 50, g_aim_fov = 68;
    mode("melee_aim", 60, 45, 68, 65);
    g_fov = 40, g_aim_fov = 40;
    mode("melee_aim", 60, 45, 50, 65);       // a narrower gun aim narrows it in proportion; the cap never does
    g_fov = 78, g_aim_fov = 68, g_aim_distance = 25;
    mode("scope_test", 0.5f, -3, 0.5f, -3);  // a scope's values pass through untouched

    // The hook hands the game's function a changed copy, never the caller's entry.
    {
        uint8_t in[ENTRY_SIZE], before[ENTRY_SIZE];
        make_entry(in, "shotgun_aim", 48, 10);
        memcpy(before, in, ENTRY_SIZE);
        o_blend = record;
        h_blend((void *)0x1234, in);
        check(g_seen_view == (void *)0x1234 && close_to(f_at(g_seen_entry, ENTRY_FOV), 68) &&
                  close_to(f_at(g_seen_entry, ENTRY_DISTANCE), 35) && !memcmp(in, before, ENTRY_SIZE),
              "blend hook passes the view and a changed copy");
        o_set = record;
        h_set((void *)0x5678, in);
        check(g_seen_view == (void *)0x5678 && close_to(f_at(g_seen_entry, ENTRY_FOV), 68),
              "set hook passes the view and a changed copy");
    }

    // The HUD rule, through each stub as the game calls it (62 layout units; scale 1.5 at 1080 lines = 93).
    o_calc = fake_calc;
    g_letterbox = &g_test_letterbox;
    {
        void *p = &g_swf_hud;
        memcpy(g_frame_hud + RENDER_THIS, &p, 8);
        p = &g_swf_pause;
        memcpy(g_frame_pause + RENDER_THIS, &p, 8);
    }
    void *sp = (void *)hud_stub_sprite, *f1 = (void *)hud_stub_fx1, *f2 = (void *)hud_stub_fx2, *f3 = (void *)hud_stub_fx3;
    g_scoped = 0;
    ui("HUD sprite, top-left, letterbox off: raised 93", sp, g_frame_hud, 0, 62, 0x22, g_calc_1080p, 75 - 93);
    ui("another SWF's top-left sprite: unchanged", sp, g_frame_pause, 0, 62, 0x22, g_calc_1080p, 75);
    ui("a sprite whose SWF can't be read: unchanged", sp, NULL, 0, 62, 0x22, g_calc_1080p, 75);
    ui("top-left effect, stub 1: raised", f1, NULL, 0, 62, 0x22, g_calc_1080p, 75 - 93);
    ui("top-left effect, stub 2: raised", f2, NULL, 0, 62, 0x22, g_calc_1080p, 75 - 93);
    ui("top-left effect, stub 3: raised", f3, NULL, 0, 62, 0x22, g_calc_1080p, 75 - 93);
    check(g_last_kind == 3, "the stub passes its kind");
    ui("letterbox on: unchanged", sp, g_frame_hud, 1, 62, 0x22, g_calc_1080p, 75);
    ui("raise 0: unchanged", sp, g_frame_hud, 0, 0, 0x22, g_calc_1080p, 75);
    ui("top-right: unchanged", sp, g_frame_hud, 0, 62, 0x24, g_calc_1080p, 75);
    ui("bottom-left: unchanged", f1, NULL, 0, 62, 0x42, g_calc_1080p, 75);
    ui("top-centre: unchanged", sp, g_frame_hud, 0, 62, 0x21, g_calc_1080p, 75);
    ui("centre-left: unchanged", f2, NULL, 0, 62, 0x12, g_calc_1080p, 75);
    {
        float k4[7] = {3840, 2160, 3, 38.4f, 0, 0, 0};
        ui("4K: raised 62 x 3 = 186", sp, g_frame_hud, 0, 62, 0x22, k4, 150 - 186);
        float wide[7] = {3840, 1080, 1.5f, 0, 0, 0, 0};
        ui("32:9: the same layout amount", f3, NULL, 0, 62, 0x22, wide, 75 - 93);
    }
    {  // a scope mode puts the HUD back at the game's height until the next mode
        uint8_t e[ENTRY_SIZE], o[ENTRY_SIZE];
        make_entry(e, "rifle_aim0", 20, 50);
        adjust(e, o);
        ui("scoped: unchanged", sp, g_frame_hud, 0, 62, 0x22, g_calc_1080p, 75);
        ui("scoped, effect: unchanged", f3, NULL, 0, 62, 0x22, g_calc_1080p, 75);
        make_entry(e, "idle", 65, 95);
        adjust(e, o);
        ui("out of the scope: raised again", sp, g_frame_hud, 0, 62, 0x22, g_calc_1080p, 75 - 93);
    }
    {  // with the scope's bars removed, the HUD stays raised in the scope
        uint8_t e[ENTRY_SIZE], o[ENTRY_SIZE];
        g_scope_bars_off = 1;
        make_entry(e, "rifle_aim0", 20, 50);
        adjust(e, o);
        ui("scoped, bars removed: still raised", sp, g_frame_hud, 0, 62, 0x22, g_calc_1080p, 75 - 93);
        make_entry(e, "idle", 65, 95);
        adjust(e, o);
        g_scope_bars_off = 0;
        check(GetTickCount64() - g_scoped_at < 1000, "entering a scope mode records the time");
    }
    // The forced letterbox, frame by frame: a forcing that starts just after the camera enters a scope mode is
    // removed until the game stops it; any other is the game's.
    o_lbforce = fake_lbforce;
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
    g_scoped = 0;
    {  // the scope's image: the game's height stretch flag on its decl, and the same scale on its width
        uint8_t ctl[0x24] = {0};
        g_lb_ctl = ctl;
        g_scope_decl = NULL;
        fx_named("_2d/sighting/handgun");
        scope_fill(g_fx, 0);
        check(g_fx_decl[0xc1] == 0 && close_to(model_sx(), 1.0f), "another effect: untouched");
        fx_named("_2d/sighting/sniper");
        fx_stages();
        scope_fill(g_fx, 0);
        check(g_fx_decl[0xc1] == 2 && close_to(model_sx(), 1.40625f) && g_scope_decl == g_fx_decl,
              "the scope, letterbox off, no bars: stretch flag set, width 1.40625");
        check(ui_x(0) == 640 && ui_x(1) == 249 && GetTickCount64() - g_scope_drawn_at < 1000,
              "the side fill moves out with it (362 -> 249), the centred piece stays; drawn time noted");
        ctl[0] = 1;
        scope_fill(g_fx, 0);
        check(close_to(model_sx(), 1.0f) && ui_x(1) == 362, "the scope with the game's bars showing: width 1, fill back");
        ctl[0] = 0;
        g_fx_decl[0xc1] = 0;  // the decl loaded again in its place, with the game's values
        fx_stages();
        scope_fill(g_fx, 0);
        check(g_fx_decl[0xc1] == 2 && ui_x(1) == 249, "a reloaded decl is found again and stretched");
        ctl[0] = 1;
        scope_fill(g_fx, 0);
        ctl[0] = 0;
        scope_fill(g_fx, 1);
        check(close_to(model_sx(), 1.0f), "the scope with the letterbox on: width 1");
        memset(g_fx + 0x88, 0, 8);
        scope_fill(g_fx, 0);
        check(1, "no render model: nothing written, no crash");
        g_lb_ctl = NULL;
    }
    check(is_hud_swf("swf/life_gauge/life_gauge.swf") && is_hud_swf("swf/dlc/Life_Gauge_kid.swf") &&
              !is_hud_swf("swf/pause/pause_en.swf") && !is_hud_swf("swf/load_screen/load_screen_en_xb1.swf") &&
              !is_hud_swf("life_gaug") && !is_hud_swf(""),
          "is_hud_swf matches the life gauge's file, in any case");
    g_hud_raise = 62;

    // A made-up image: the code match and the redirect.
    {
        size_t size = RVA_BLEND_CALL + 0x1000;
        uint8_t *base = VirtualAlloc(NULL, size, MEM_RESERVE | MEM_COMMIT, PAGE_EXECUTE_READWRITE);
        check(!code_matches(base), "an empty image doesn't match");
        memcpy(base + RVA_BLEND, SIG_BLEND, sizeof SIG_BLEND);
        memcpy(base + RVA_SET, SIG_SET, sizeof SIG_SET);
        put_call(base, RVA_BLEND_CALL, SIG_BLEND_CALL, RVA_BLEND);
        put_call(base, RVA_SET_CALL, SIG_SET_CALL, RVA_SET + 0x10);
        check(!code_matches(base), "a call aimed elsewhere doesn't match");
        put_call(base, RVA_SET_CALL, SIG_SET_CALL, RVA_SET);
        check(code_matches(base), "the expected code matches");
        check(executable(base + RVA_BLEND_CALL), "executable() sees an executable page");
        check(redirect_call(base + RVA_BLEND_CALL, (void *)h_blend), "redirect the blend call");
        int32_t rel;
        memcpy(&rel, base + RVA_BLEND_CALL + 1, 4);
        uint8_t *stub = base + RVA_BLEND_CALL + 5 + rel;
        uint64_t target;
        memcpy(&target, stub + 6, 8);
        check(base[RVA_BLEND_CALL] == 0xe8 && stub[0] == 0xff && stub[1] == 0x25 && target == (uint64_t)h_blend,
              "the call reaches h_blend through its stub");
        check(!code_matches(base), "a redirected image no longer matches (no second install)");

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
        check(redirect_call(base + RVA_UI_SPRITE, (void *)hud_stub_sprite), "redirect the sprite's UI call");
        memcpy(&rel, base + RVA_UI_SPRITE + 1, 4);
        stub = base + RVA_UI_SPRITE + 5 + rel;
        memcpy(&target, stub + 6, 8);
        check(stub[0] == 0xff && stub[1] == 0x25 && target == (uint64_t)hud_stub_sprite,
              "the sprite's UI call reaches its stub");
        check(!hud_code_matches(base), "a redirected UI call no longer matches");
        check(!lb_code_matches(base), "no letterbox code: it doesn't match");
        memcpy(base + RVA_LB_FORCE, SIG_LB_FORCE, sizeof SIG_LB_FORCE);
        put_sig_call(base, RVA_LB_FORCE_CALL, SIG_LB_FORCE_CALL, sizeof SIG_LB_FORCE_CALL, RVA_LB_FORCE + 16);
        check(!lb_code_matches(base), "a letterbox call aimed elsewhere doesn't match");
        put_sig_call(base, RVA_LB_FORCE_CALL, SIG_LB_FORCE_CALL, sizeof SIG_LB_FORCE_CALL, RVA_LB_FORCE);
        check(lb_code_matches(base), "the expected letterbox code matches");
        check(redirect_call(base + RVA_LB_FORCE_CALL, (void *)h_lbforce) && !lb_code_matches(base),
              "redirect the letterbox call; it no longer matches");
    }

    // Stamina: a made-up image with the two game functions (each "mov eax, imm32; ret"), idGameLocal's vtable and its
    // pointer, and a player whose loaded upgrade table is the game's own.
    {
        size_t size = RVA_GAME + 0x1000;
        uint8_t *base = VirtualAlloc(NULL, size, MEM_RESERVE | MEM_COMMIT, PAGE_EXECUTE_READWRITE);
        check(!stamina_code_matches(base), "stamina: an empty image doesn't match");
        memcpy(base + RVA_STAMINA_ADD, SIG_STAMINA_ADD, sizeof SIG_STAMINA_ADD);
        memcpy(base + RVA_DIFFICULTY, SIG_DIFFICULTY, sizeof SIG_DIFFICULTY);
        memcpy(base + RVA_GAME_TYPE, SIG_GAME_TYPE, sizeof SIG_GAME_TYPE);
        uint64_t slot = (uint64_t)(base + RVA_DIFFICULTY);
        memcpy(base + RVA_GAME_VTABLE + 8 * SLOT_DIFFICULTY, &slot, 8);
        slot = (uint64_t)(base + RVA_GAME_TYPE);
        memcpy(base + RVA_GAME_VTABLE + 8 * SLOT_GAME_TYPE, &slot, 8);
        put_sig_call(base, RVA_STAMINA_ADD_CALL, SIG_STAMINA_ADD_CALL, sizeof SIG_STAMINA_ADD_CALL,
                     RVA_STAMINA_ADD + 4);
        check(!stamina_code_matches(base), "stamina: a call aimed elsewhere doesn't match");
        put_sig_call(base, RVA_STAMINA_ADD_CALL, SIG_STAMINA_ADD_CALL, sizeof SIG_STAMINA_ADD_CALL, RVA_STAMINA_ADD);
        check(stamina_code_matches(base), "stamina: the expected code matches");
        slot = (uint64_t)(base + RVA_GAME_TYPE + 1);
        memcpy(base + RVA_GAME_VTABLE + 8 * SLOT_GAME_TYPE, &slot, 8);
        check(!stamina_code_matches(base), "stamina: a vtable slot pointing elsewhere doesn't match");
        slot = (uint64_t)(base + RVA_GAME_TYPE);
        memcpy(base + RVA_GAME_VTABLE + 8 * SLOT_GAME_TYPE, &slot, 8);
        check(redirect_call(base + RVA_STAMINA_ADD_CALL, (void *)h_stamina_add) && !stamina_code_matches(base),
              "stamina: redirect the call; it no longer matches");

        // The rules, on made-up objects: the game functions return what each case sets.
        static uint8_t game[64], player[PLAYER_STAMINA_LEVEL + 8], decl[DECL_STAMINA_NUM + 8];
        static float table[5];
        uint8_t *gp = game, *vt = base + RVA_GAME_VTABLE, *dp = decl;
        float *tp = table;
        memcpy(game, &vt, 8);
        memcpy(player + PLAYER_UPGRADES, &dp, 8);
        memcpy(decl + DECL_STAMINA_LIST, &tp, 8);
        g_base = base;
        g_game_fns = 1;
        o_stamina_add = stamina_add_stand_in;
        struct {
            const char *what;
            int sprint, difficulty, type, num, level, game_set;
            const float *before, *after;
            float add;
        } cases[] = {
            {"Casual, main story: the newer version's table", 1, 0, 0, 5, 1, 1, STAMINA_GAME, STAMINA_NEWER, 2},
            {"Survival: the newer version's", 1, 1, 0, 5, 3, 1, STAMINA_NEWER, STAMINA_NEWER, 5},
            {"Nightmare: back to the game's own", 1, 2, 0, 5, 1, 1, STAMINA_NEWER, STAMINA_GAME, 0},
            {"AKUMU: the game's own", 1, 3, 0, 5, 5, 1, STAMINA_GAME, STAMINA_GAME, 7},
            {"every difficulty asked for, Nightmare: the newer version's", 2, 2, 0, 5, 1, 1, STAMINA_GAME,
             STAMINA_NEWER, 2},
            {"every difficulty asked for, AKUMU: the newer version's", 2, 3, 0, 5, 2, 1, STAMINA_GAME, STAMINA_NEWER,
             3},
            {"a DLC on Casual: the game's own", 1, 0, 3, 5, 1, 1, STAMINA_NEWER, STAMINA_GAME, 0},
            {"no game object: left as it is", 1, 0, 0, 5, 1, 0, STAMINA_GAME, STAMINA_GAME, 0},
            {"a table of 4: left as it is", 1, 0, 0, 4, 1, 1, STAMINA_GAME, STAMINA_GAME, 0},
        };
        for (size_t k = 0; k < sizeof cases / sizeof cases[0]; k++) {
            g_stamina = cases[k].sprint;
            uint8_t ret_d[6] = {0xb8, 0, 0, 0, 0, 0xc3}, ret_t[6] = {0xb8, 0, 0, 0, 0, 0xc3};
            memcpy(ret_d + 1, &cases[k].difficulty, 4);
            memcpy(ret_t + 1, &cases[k].type, 4);
            memcpy(base + RVA_DIFFICULTY, ret_d, 6);
            memcpy(base + RVA_GAME_TYPE, ret_t, 6);
            FlushInstructionCache(GetCurrentProcess(), base, size);
            uint8_t *g = cases[k].game_set ? gp : NULL;
            memcpy(base + RVA_GAME, &g, 8);
            memcpy(decl + DECL_STAMINA_NUM, &cases[k].num, 4);
            memcpy(player + PLAYER_STAMINA_LEVEL, &cases[k].level, 4);
            memcpy(table, cases[k].before, sizeof table);
            float add = h_stamina_add(player);
            char what[160];
            snprintf(what, sizeof what, "stamina: %s (level %d adds %.0f)", cases[k].what, cases[k].level, add);
            check(!memcmp(table, cases[k].after, sizeof table) && close_to(add, cases[k].add) &&
                      g_stamina_newer == !memcmp(table, STAMINA_NEWER, sizeof table),
                  what);
        }
        {  // a table that is neither of the two: never written
            static const float other[5] = {0, 1, 3, 5, 8};
            g_stamina = 1;
            uint8_t ret[6] = {0xb8, 0, 0, 0, 0, 0xc3};
            memcpy(base + RVA_DIFFICULTY, ret, 6);
            memcpy(base + RVA_GAME_TYPE, ret, 6);
            FlushInstructionCache(GetCurrentProcess(), base, size);
            memcpy(base + RVA_GAME, &gp, 8);
            int five = 5;
            memcpy(decl + DECL_STAMINA_NUM, &five, 4);
            memcpy(table, other, sizeof table);
            h_stamina_add(player);
            check(!memcmp(table, other, sizeof table), "stamina: an unknown table is left as it is");
        }
        g_stamina = 1;

        // The setting's values, read from an ini.
        wchar_t tmp[MAX_PATH], path[MAX_PATH];
        GetTempPathW(MAX_PATH, tmp);
        _snwprintf(path, MAX_PATH, L"%lstew_tweaks_patch_test.ini", tmp);
        struct {
            const wchar_t *value;
            int want;
        } values[] = {{L"off", 0}, {L"0", 0}, {L"OFF", 0}, {L"casual_survival", 1}, {L"1", 1}, {L"all", 2},
                      {L"2", 2},   {L"All", 2}, {L"", 1}, {L"3", 1}, {L"everything", 1}, {NULL, 1}};
        for (size_t k = 0; k < sizeof values / sizeof values[0]; k++) {
            DeleteFileW(path);
            if (values[k].value) WritePrivateProfileStringW(L"stamina", L"extra_base", values[k].value, path);
            else WritePrivateProfileStringW(L"main", L"log", L"1", path);
            WritePrivateProfileStringW(NULL, NULL, NULL, path);
            char what[96];
            snprintf(what, sizeof what, "stamina: extra_base=%ls reads as %s",
                     values[k].value ? values[k].value : L"(none)", STAMINA_NAMES[values[k].want]);
            check(ini_stamina(path) == values[k].want, what);
        }
        DeleteFileW(path);

        // The HUD in the bottom right, at 3840x2160 (scale 3, safe margin 38.4) with the game's anchoring: the block's
        // far corner lands as far from the bottom and right edges as the game puts its near corner from the top and
        // left. The game functions say main story (type 0) or a DLC (3).
        static float k4[7] = {3840, 2160, 3, 38.4f, 0, 0, 0};
        static struct {
            const char *name;
        } swf_inv = {INVENTORY_SWF}, swf_other = {"swf/make_bolt/make_bolt.swf"},
          swf_sub = {"swf/subtitles/subtitle_fr.swf"};
        static uint8_t frame_inv[RENDER_THIS + 8], frame_other[RENDER_THIS + 8], frame_sub[RENDER_THIS + 8],
            counts[0x40], counts_inst[0x68];
        void *q = &swf_inv;
        memcpy(frame_inv + RENDER_THIS, &q, 8);
        q = &swf_sub;
        memcpy(frame_sub + RENDER_THIS, &q, 8);
        q = &swf_other;
        memcpy(frame_other + RENDER_THIS, &q, 8);
        q = counts_inst;
        memcpy(counts + 0x38, &q, 8);
        const char *counts_name = INVENTORY_COUNTS;
        memcpy(counts_inst + 0x60, &counts_name, 8);
        o_calc = fake_calc_anchored;
        g_game_fns = 1;
        memcpy(base + RVA_GAME, &gp, 8);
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
            {"bottom right: an effect's near corner", 1, 0, 0, 0, 2, NULL, g_fx, 0x22, HUD_BLOCK_X, HUD_BLOCK_Y,
             3840 - left - HUD_BLOCK_W * 3 - nudge, 2160 - (HUD_BLOCK_Y - 62 + HUD_BLOCK_H) * 3 + nudge, 0x44},
            {"bottom right, letterbox on: no raise", 1, 0, 1, 0, 0, g_frame_hud, counts, 0x22,
             HUD_BLOCK_X + HUD_BLOCK_W, HUD_BLOCK_Y + HUD_BLOCK_H, 3840 - left - nudge, 2160 - HUD_BLOCK_Y * 3 + nudge,
             0x44},
            {"bottom right, scoped with the game's bars: no raise", 1, 0, 0, 1, 2, NULL, g_fx, 0x22,
             HUD_BLOCK_X + HUD_BLOCK_W, HUD_BLOCK_Y + HUD_BLOCK_H, 3840 - left - nudge, 2160 - HUD_BLOCK_Y * 3 + nudge,
             0x44},
            {"bottom right in a DLC: top left, raised", 1, 3, 0, 0, 0, g_frame_hud, counts, 0x22, 100, 50, 300 - 38.4f,
             150 - 186, 0x22},
            {"top left: raised", 0, 0, 0, 0, 2, NULL, g_fx, 0x22, 100, 50, 300 - 38.4f, 150 - 186, 0x22},
            {"bottom right: another SWF's top-left sprite stays", 1, 0, 0, 0, 0, g_frame_pause, counts, 0x22, 100, 50,
             300 - 38.4f, 150, 0x22},
            {"bottom right: the inventory's counts move up 46", 1, 0, 0, 0, 0, frame_inv, counts, 0x44, 770, 630,
             3840 - 510 * 3 + 38.4f, 2160 - 90 * 3 - 46 * 3, 0x44},
            {"bottom right: the subtitles' prompt moves down 30", 1, 0, 0, 0, 0, frame_sub, counts, 0x44, 770, 641,
             3840 - 510 * 3 + 38.4f, 2160 - 79 * 3 + 30 * 3, 0x44},
            {"bottom right: another SWF's bottom-right sprite stays", 1, 0, 0, 0, 0, frame_other, counts, 0x44, 770,
             630, 3840 - 510 * 3 + 38.4f, 2160 - 90 * 3, 0x44},
            {"bottom right: the inventory's top-right sprite stays", 1, 0, 0, 0, 0, frame_inv, counts, 0x24, 648, 391,
             3840 - (1280 - 648) * 3 + 38.4f, 391 * 3, 0x24},
            {"top left: the inventory's counts stay", 0, 0, 0, 0, 0, frame_inv, counts, 0x44, 770, 630,
             3840 - 510 * 3 + 38.4f, 2160 - 90 * 3, 0x44},
            {"bottom right in a DLC: the inventory's counts stay", 1, 3, 0, 0, 0, frame_inv, counts, 0x44, 770, 630,
             3840 - 510 * 3 + 38.4f, 2160 - 90 * 3, 0x44},
        };
        for (size_t k = 0; k < sizeof hud / sizeof hud[0]; k++) {
            g_hud_corner = hud[k].corner, g_hud_raise = 62, g_test_letterbox = hud[k].letterbox;
            g_scoped = hud[k].scoped, g_scope_bars_off = 0;
            uint8_t ret[6] = {0xb8, 0, 0, 0, 0, 0xc3};
            memcpy(ret + 1, &hud[k].type, 4);
            memcpy(base + RVA_GAME_TYPE, ret, 6);
            FlushInstructionCache(GetCurrentProcess(), base, size);
            g_main_story_at = 0;
            float in[2] = {hud[k].in_x, hud[k].in_y}, out[4] = {0};
            hud_calc(k4, hud[k].flags, in, out, hud[k].element, hud[k].kind, hud[k].frame);
            char what[200];
            snprintf(what, sizeof what, "%s: %.1f,%.1f (want %.1f,%.1f), flags %#x", hud[k].what, out[0], out[1],
                     hud[k].want_x, hud[k].want_y, g_calc_flags);
            check(close_to(out[0], hud[k].want_x) && close_to(out[1], hud[k].want_y) &&
                      g_calc_flags == hud[k].want_flags && in[0] == hud[k].in_x && in[1] == hud[k].in_y,
                  what);
        }
        {
            g_hud_corner = 1, g_game_fns = 0, g_main_story_at = 0, g_test_letterbox = 0, g_scoped = 0;
            float in[2] = {100, 50}, out[4];
            hud_calc(k4, 0x22, in, out, counts, 0, g_frame_hud);
            check(close_to(out[1], 150 - 186) && g_calc_flags == 0x22,
                  "bottom right, the game's functions unchecked: top left, raised");
        }
        g_hud_corner = 0, g_game_fns = 0, g_main_story_at = 0, o_calc = fake_calc;

        // The upgrade screen's text: the newer version's times by language, and the key function wrapped.
        {
            char buf[24];
            const char *t1 = stamina_text(1, "english", buf, sizeof buf);
            check(t1 && !strcmp(t1, "5.0s"), "upgrade text: english level 1 is 5.0s");
            check(!strcmp(stamina_text(5, "english", buf, sizeof buf), "12.0s+"),
                  "upgrade text: english level 5 is 12.0s+");
            check(!strcmp(stamina_text(4, "french", buf, sizeof buf), "10,0s"),
                  "upgrade text: french level 4 is 10,0s");
            check(!strcmp(stamina_text(2, "russian", buf, sizeof buf), "6.0 \xd1\x81"),
                  "upgrade text: russian level 2 is 6.0 (Cyrillic s)");
            check(!strcmp(stamina_text(5, "polish", buf, sizeof buf), "12.0 s+"),
                  "upgrade text: polish level 5 is 12.0 s+");
            check(!stamina_text(1, "japanese", buf, sizeof buf) && !stamina_text(0, "english", buf, sizeof buf) &&
                      !stamina_text(6, "english", buf, sizeof buf),
                  "upgrade text: another language, or a level outside 1 to 5: none");
        }
        {
            memset(base + RVA_SKILL_KEY, 0, 64);
            check(!skill_code_matches(base), "upgrade screen: an empty image doesn't match");
            memcpy(base + RVA_SKILL_KEY, SIG_SKILL_KEY, sizeof SIG_SKILL_KEY);
            int32_t rel = (int32_t)(RVA_SKILL_FMT - (RVA_SKILL_KEY_FMT + 7));
            uint8_t lea[7] = {0x48, 0x8d, 0x15};
            memcpy(lea + 3, &rel, 4);
            memcpy(base + RVA_SKILL_KEY_FMT, lea, 7);
            check(!skill_code_matches(base), "upgrade screen: no key format: doesn't match");
            memcpy(base + RVA_SKILL_FMT, SKILL_FMT, sizeof SKILL_FMT);
            check(skill_code_matches(base), "upgrade screen: the expected code matches");
        }
        {
            // A stand-in key function, starting with the game's own first instruction: it returns the key set below.
            static const char *g_key;
            uint8_t *fn = alloc_near((uint8_t *)stamina_text);
            uint8_t code[] = {0x48, 0x89, 0x5c, 0x24, 0x08, 0x48, 0xb8, 0, 0, 0, 0, 0, 0, 0, 0, 0x48, 0x8b, 0x00, 0xc3};
            uint64_t pk = (uint64_t)&g_key;
            memcpy(code + 7, &pk, 8);  // mov rax, &g_key; mov rax, [rax]; ret
            memcpy(fn, code, sizeof code);
            check(detour(fn, (void *)h_skill_key, (void **)&o_skill_key) && fn[0] == 0xe9,
                  "upgrade screen: the key function is wrapped");
            static char lang[16] = "english";
            char *lp = lang;
            memcpy(base + RVA_SYS_LANG + 8, &lp, 8);
            struct {
                const char *what, *key;
                int newer;
                const char *lang, *want;
            } keys[] = {
                {"newer table, level 1's time", "#str_skillmenu_text_ability_stamina_lv1_value", 1, "english", "5.0s"},
                {"newer table, level 3's time (percent)", "#str_skillmenu_text_ability_stamina_lv3_percent", 1,
                 "english", "8.0s"},
                {"newer table, in German", "#str_skillmenu_text_ability_stamina_lv4_value", 1, "german", "10,0s"},
                {"newer table, the increase: the game's", "#str_skillmenu_text_ability_stamina_lv2_increase", 1,
                 "english", NULL},
                {"newer table, health: the game's", "#str_skillmenu_text_ability_life_lv1_value", 1, "english", NULL},
                {"newer table, a language it lacks: the game's", "#str_skillmenu_text_ability_stamina_lv1_value", 1,
                 "japanese", NULL},
                {"the game's table: the game's", "#str_skillmenu_text_ability_stamina_lv1_value", 0, "english", NULL},
            };
            typedef const char *(*key_fn)(void *, int, int, int, int);
            for (size_t k = 0; k < sizeof keys / sizeof keys[0]; k++) {
                g_key = keys[k].key, g_stamina_newer = keys[k].newer;
                snprintf(lang, sizeof lang, "%s", keys[k].lang);
                const char *got = ((key_fn)(void *)fn)(NULL, 0, 1, 0, 0);
                const char *want = keys[k].want ? keys[k].want : keys[k].key;
                char what[160];
                snprintf(what, sizeof what, "upgrade screen: %s: %s", keys[k].what, got ? got : "(null)");
                check(got && !strcmp(got, want), what);
            }
            g_stamina_newer = 0;
        }
    }

    // The real code, from a memory image of the running game.
    if (argc > 1) {
        HANDLE f = CreateFileA(argv[1], GENERIC_READ, FILE_SHARE_READ, NULL, OPEN_EXISTING, 0, NULL);
        LARGE_INTEGER sz = {0};
        GetFileSizeEx(f, &sz);
        uint8_t *img = VirtualAlloc(NULL, (SIZE_T)sz.QuadPart, MEM_RESERVE | MEM_COMMIT, PAGE_READWRITE);
        DWORD got = 0;
        size_t done = 0;
        while (img && done < (size_t)sz.QuadPart &&
               ReadFile(f, img + done, (DWORD)((size_t)sz.QuadPart - done > (1u << 30) ? (1u << 30)
                                                                                     : (size_t)sz.QuadPart - done),
                        &got, NULL) && got)
            done += got;
        CloseHandle(f);
        uint32_t ts = done > 0x400 ? *(uint32_t *)(img + *(uint32_t *)(img + 0x3c) + 8) : 0;
        check(ts == EXPECT_TIMESTAMP, "the image's PE timestamp is the supported build's");
        check(done == (size_t)sz.QuadPart && code_matches(img), "the real code matches");
        check(done == (size_t)sz.QuadPart && hud_code_matches(img), "the real UI code matches");
        check(done == (size_t)sz.QuadPart && lb_code_matches(img), "the real letterbox code matches");
        check(done == (size_t)sz.QuadPart && skill_code_matches(img), "the real upgrade screen code matches");
        check(done == (size_t)sz.QuadPart && stamina_code_matches_at(img, 0x140000000ull),
              "the real stamina code matches (vtable slots as written at the image's base, 0x140000000)");
    }

    printf("%d of %d checks passed\n", g_checks - g_fail, g_checks);
    return g_fail != 0;
}
