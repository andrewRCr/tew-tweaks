// SPDX-License-Identifier: MIT

// patch_test.cpp: checks the mod's rules, hooks and code matches outside the game, one function per case
//
//   patch_test.exe [--image <file>] [case ...]
//
// runs every case, or only the ones named. made-up images holding the expected code at the expected addresses check
// the code matches and the redirects; made-up game objects check the rules. with --image, a memory image of the
// running Steam EvilWithin.exe (its bytes from the image base to SizeOfImage), the code matches are also checked
// against the real code. exit status 0 if every case passes.
//
// the mod's source files are compiled into this one, so a case can reach a feature's own state; the start-up file
// (main.cpp) is left out

#include "features/buffer.cpp"
#include "features/camera.cpp"
#include "features/drain.cpp"
#include "core/game.cpp"
#include "core/game_state.cpp"
#include "features/hud.cpp"
#include "core/settings.cpp"
#include "features/stamina.cpp"

using namespace tew;

static int g_fail, g_checks;
static bool g_case_failed;
static const char *g_image_path;

static void check(bool ok, const char *what) {
    g_checks++;
    if (!ok) g_fail++, g_case_failed = true;
    printf("%s  %s\n", ok ? "ok  " : "FAIL", what);
}

static bool close_to(float a, float b) { return a - b < 0.01f && b - a < 0.01f; }

static uint8_t *new_image(size_t size) {
    return (uint8_t *)VirtualAlloc(nullptr, size, MEM_RESERVE | MEM_COMMIT, PAGE_EXECUTE_READWRITE);
}

// a call at rva to target, with the bytes before it (sig ends with the call's e8)
static void put_sig_call(uint8_t *base, uint32_t call, const uint8_t *sig, size_t n, uint32_t target) {
    memcpy(base + call - (n - 1), sig, n);
    int32_t rel = (int32_t)(target - (call + 5));
    memcpy(base + call + 1, &rel, 4);
}

// ---- camera ------------------------------------------------------------------------------------------------------

// a mode entry as the game copies it: an idStr name and the floats from +0x28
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

static Settings camera_settings(float fov, float aim_fov, float aim_distance) {
    Settings s;
    s.fov = fov, s.aim_fov = aim_fov, s.aim_distance = aim_distance;
    return s;
}

static void mode(const Settings &s, const char *name, float fov, float dist, float want_fov, float want_dist) {
    uint8_t in[ENTRY_SIZE], out[ENTRY_SIZE], before[ENTRY_SIZE];
    char what[160], seen[48];
    make_entry(in, name, fov, dist);
    memcpy(before, in, ENTRY_SIZE);
    camera::adjust(in, out, s, seen, sizeof seen);
    snprintf(what, sizeof what, "%s %.1f/%.1f -> %.1f/%.1f (want %.1f/%.1f), entry unchanged", name, fov, dist,
             f_at(out, ENTRY_FOV), f_at(out, ENTRY_DISTANCE), want_fov, want_dist);
    check(close_to(f_at(out, ENTRY_FOV), want_fov) && close_to(f_at(out, ENTRY_DISTANCE), want_dist) &&
              !memcmp(in, before, ENTRY_SIZE) && !memcmp(out + 0x2c, in + 0x2c, 8) &&
              !memcmp(out + 0x38, in + 0x38, ENTRY_SIZE - 0x38),
          what);
}

static void camera_modes_at_the_defaults() {  // fov 78, aim_fov 68, aim_distance 25
    Settings s;
    mode(s, "idle", 65, 95, 78, 95);
    mode(s, "sprint_forward", 65, 120, 78, 120);
    mode(s, "downstair", 60, 84, 72, 84);       // narrower than the standard view: in proportion
    mode(s, "sneak_idle", 75, 90, 78, 90);      // wider: stops at the standard view
    mode(s, "upstair", 70, 80, 78, 80);
    mode(s, "ladder", 80, 65, 80, 65);          // the game already sets it wider than 78: its own angle
    mode(s, "getup", 85, 80, 85, 80);
    mode(s, "shotgun_aim", 48, 10, 68, 35);
    mode(s, "Lying_Fire_Aim", 40, 175, 56.667f, 200);
    mode(s, "melee_aim", 60, 45, 78, 70);       // capped at the standard view
    mode(s, "rocketlauncher_aim", 60, 39, 78, 64);
    mode(s, "throwable_aim", 65, 70, 78, 70);   // not narrower than the standard view: a view
    mode(s, "sneaking_throwable_aim", 75, 100, 78, 100);
    mode(s, "rifle_aim0", 20, 50, 20, 50);      // scope
    mode(s, "rifle_aim1", 7, 50, 7, 50);
}

static void camera_other_standard_views() {
    Settings s = camera_settings(90, 68, 25);
    mode(s, "sneak_idle", 75, 90, 90, 90);
    mode(s, "getup", 85, 80, 90, 80);
    s.fov = 70;
    mode(s, "sneak_idle", 75, 90, 75, 90);      // the standard view set below the game's angle: the game's angle
    s.fov = 60;
    mode(s, "idle", 65, 95, 60, 95);
    mode(s, "sneak_idle", 75, 90, 69.231f, 90); // a narrower standard view narrows it in proportion
}

static void camera_settings_at_0_pass_through() {
    Settings s = camera_settings(0, 0, 0);
    mode(s, "idle", 65, 95, 65, 95);
    mode(s, "shotgun_aim", 48, 10, 48, 10);
    mode(s, "odd_aim", 30, -5, 30, -5);         // settings 0: passed through untouched
    s = camera_settings(200, 0, 0);
    mode(s, "idle", 65, 95, camera::MAX_FOV, 95);
}

static void camera_other_gun_aims() {
    Settings s = camera_settings(78, 90, 20);
    mode(s, "shotgun_aim", 48, 10, 90, 30);     // a gun aim set wider than the standard view is honoured
    mode(s, "melee_aim", 60, 45, 90, 65);
    s.fov = 50, s.aim_fov = 68;
    mode(s, "melee_aim", 60, 45, 68, 65);
    s.fov = 40, s.aim_fov = 40;
    mode(s, "melee_aim", 60, 45, 50, 65);       // a narrower gun aim narrows it in proportion; the cap never does
    mode(Settings(), "scope_test", 0.5f, -3, 0.5f, -3);  // a scope's values pass through untouched
}

static uint8_t g_seen_entry[ENTRY_SIZE];
static void *g_seen_view;
static void record(void *view, const void *entry) {
    g_seen_view = view;
    memcpy(g_seen_entry, entry, ENTRY_SIZE);
}

static void camera_hooks_pass_a_changed_copy() {  // never the caller's entry
    uint8_t in[ENTRY_SIZE], before[ENTRY_SIZE];
    camera::g_settings = Settings();
    make_entry(in, "shotgun_aim", 48, 10);
    memcpy(before, in, ENTRY_SIZE);
    camera::o_blend = record;
    camera::h_blend((void *)0x1234, in);
    check(g_seen_view == (void *)0x1234 && close_to(f_at(g_seen_entry, ENTRY_FOV), 68) &&
              close_to(f_at(g_seen_entry, ENTRY_DISTANCE), 35) && !memcmp(in, before, ENTRY_SIZE),
          "blend hook passes the view and a changed copy");
    camera::o_set = record;
    camera::h_set((void *)0x5678, in);
    check(g_seen_view == (void *)0x5678 && close_to(f_at(g_seen_entry, ENTRY_FOV), 68),
          "set hook passes the view and a changed copy");
}

// a mode change as the camera's hooks see it (for the scope state).
// each change of mode tells whether the camera is in the gun aim or a scope, which the trigger buffer goes by.
static void camera_knows_the_gun_aim() {
    struct {
        const char *name;
        float fov;
        bool want;
    } modes[] = {{"shotgun_aim", 48, true},  {"idle", 65, false},       {"melee_aim", 60, false},
                 {"scope_test", 0.5f, true}, {"sp_damage", 85, false}, {"throwable_aim", 60, false}};
    for (const auto &m : modes) {
        uint8_t in[ENTRY_SIZE], out[ENTRY_SIZE];
        make_entry(in, m.name, m.fov, 10);
        camera::mode_change(in, out);
        char what[80];
        snprintf(what, sizeof what, "after %s, a gun aim: %d (want %d)", m.name, camera::gun_aim(), m.want);
        check(camera::gun_aim() == m.want, what);
    }
}

static void camera_mode(const char *name, float fov, float dist) {
    uint8_t e[ENTRY_SIZE], o[ENTRY_SIZE];
    make_entry(e, name, fov, dist);
    camera::mode_change(e, o);
}

static void camera_code_match_and_redirect() {
    size_t size = RVA_BLEND_CALL + 0x1000;
    uint8_t *base = new_image(size);
    check(!code_matches(base), "an empty image doesn't match");
    memcpy(base + RVA_BLEND, SIG_BLEND, sizeof SIG_BLEND);
    memcpy(base + RVA_SET, SIG_SET, sizeof SIG_SET);
    put_sig_call(base, RVA_BLEND_CALL, SIG_BLEND_CALL, sizeof SIG_BLEND_CALL, RVA_BLEND);
    put_sig_call(base, RVA_SET_CALL, SIG_SET_CALL, sizeof SIG_SET_CALL, RVA_SET + 0x10);
    check(!code_matches(base), "a call aimed elsewhere doesn't match");
    put_sig_call(base, RVA_SET_CALL, SIG_SET_CALL, sizeof SIG_SET_CALL, RVA_SET);
    check(code_matches(base), "the expected code matches");
    check(modkit::executable(base + RVA_BLEND_CALL), "executable() sees an executable page");
    check(modkit::redirect_call(base + RVA_BLEND_CALL, (const void *)camera::h_blend), "redirect the blend call");
    int32_t rel;
    memcpy(&rel, base + RVA_BLEND_CALL + 1, 4);
    uint8_t *stub = base + RVA_BLEND_CALL + 5 + rel;
    uint64_t target;
    memcpy(&target, stub + 6, 8);
    check(base[RVA_BLEND_CALL] == 0xe8 && stub[0] == 0xff && stub[1] == 0x25 && target == (uint64_t)camera::h_blend,
          "the call reaches h_blend through its stub");
    check(!code_matches(base), "a redirected image no longer matches (no second install)");
    VirtualFree(base, 0, MEM_RELEASE);
}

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

// the mod's log, captured: the HUD's hook names each element it places at log level 2, which shows the stub passed
// its element and its kind
static char g_log_text[16384];
static size_t g_log_n;
static void capture(void *, const char *text, size_t n) {
    if (g_log_n + n < sizeof g_log_text) memcpy(g_log_text + g_log_n, text, n), g_log_n += n, g_log_text[g_log_n] = 0;
}
static void capture_log() {
    g_log_n = 0, g_log_text[0] = 0;
    modkit::log::Options o;
    o.level = 2;
    o.output = {capture, nullptr};
    modkit::log::open(o);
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

// ---- the game's state and stamina --------------------------------------------------------------------------------

// a made-up image for the game's state: the two game functions (each "mov eax, imm32; ret", set per case),
// idGameLocal's vtable pointing at them, and its pointer to a made-up game object
static const size_t STATE_IMAGE = RVA_GAME + 0x1000;
static uint8_t g_game[64];

static uint8_t *state_image() {
    uint8_t *base = new_image(STATE_IMAGE);
    uint64_t slot = (uint64_t)(base + RVA_DIFFICULTY);
    memcpy(base + RVA_GAME_VTABLE + 8 * SLOT_DIFFICULTY, &slot, 8);
    slot = (uint64_t)(base + RVA_GAME_TYPE);
    memcpy(base + RVA_GAME_VTABLE + 8 * SLOT_GAME_TYPE, &slot, 8);
    uint8_t *vt = base + RVA_GAME_VTABLE, *gp = g_game;
    memcpy(g_game, &vt, 8);
    memcpy(base + RVA_GAME, &gp, 8);
    game_state::init(base, true);
    return base;
}

// the game's functions in a state image return difficulty and type; game says whether the game object is there
static void game_says(uint8_t *base, int difficulty, int type, bool game) {
    uint8_t ret_d[6] = {0xb8, 0, 0, 0, 0, 0xc3}, ret_t[6] = {0xb8, 0, 0, 0, 0, 0xc3};
    memcpy(ret_d + 1, &difficulty, 4);
    memcpy(ret_t + 1, &type, 4);
    memcpy(base + RVA_DIFFICULTY, ret_d, 6);
    memcpy(base + RVA_GAME_TYPE, ret_t, 6);
    FlushInstructionCache(GetCurrentProcess(), base, STATE_IMAGE);
    uint8_t *g = game ? g_game : nullptr;
    memcpy(base + RVA_GAME, &g, 8);
    game_state::init(base, true);
}

static void stamina_code_match_and_redirect() {
    uint8_t *base = new_image(STATE_IMAGE);
    check(!stamina_code_matches(base), "stamina: an empty image doesn't match");
    memcpy(base + RVA_STAMINA_ADD, SIG_STAMINA_ADD, sizeof SIG_STAMINA_ADD);
    memcpy(base + RVA_DIFFICULTY, SIG_DIFFICULTY, sizeof SIG_DIFFICULTY);
    memcpy(base + RVA_GAME_TYPE, SIG_GAME_TYPE, sizeof SIG_GAME_TYPE);
    uint64_t slot = (uint64_t)(base + RVA_DIFFICULTY);
    memcpy(base + RVA_GAME_VTABLE + 8 * SLOT_DIFFICULTY, &slot, 8);
    slot = (uint64_t)(base + RVA_GAME_TYPE);
    memcpy(base + RVA_GAME_VTABLE + 8 * SLOT_GAME_TYPE, &slot, 8);
    put_sig_call(base, RVA_STAMINA_ADD_CALL, SIG_STAMINA_ADD_CALL, sizeof SIG_STAMINA_ADD_CALL, RVA_STAMINA_ADD + 4);
    check(!stamina_code_matches(base), "stamina: a call aimed elsewhere doesn't match");
    put_sig_call(base, RVA_STAMINA_ADD_CALL, SIG_STAMINA_ADD_CALL, sizeof SIG_STAMINA_ADD_CALL, RVA_STAMINA_ADD);
    check(stamina_code_matches(base), "stamina: the expected code matches");
    slot = (uint64_t)(base + RVA_GAME_TYPE + 1);
    memcpy(base + RVA_GAME_VTABLE + 8 * SLOT_GAME_TYPE, &slot, 8);
    check(!stamina_code_matches(base), "stamina: a vtable slot pointing elsewhere doesn't match");
    slot = (uint64_t)(base + RVA_GAME_TYPE);
    memcpy(base + RVA_GAME_VTABLE + 8 * SLOT_GAME_TYPE, &slot, 8);
    check(modkit::redirect_call(base + RVA_STAMINA_ADD_CALL, (const void *)stamina::h_stamina_add) &&
              !stamina_code_matches(base),
          "stamina: redirect the call; it no longer matches");
    VirtualFree(base, 0, MEM_RELEASE);
}

// a made-up player whose loaded upgrade table is table, and a stand-in for the game's stamina function: the loaded
// table's entry for the player's level, as it reads it
static uint8_t g_player[PLAYER_STAMINA_LEVEL + 8], g_decl[DECL_STAMINA_NUM + 8];
static float g_table[5];
static void make_player(int num, int level, const float *table) {
    uint8_t *dp = g_decl;
    float *tp = g_table;
    memcpy(g_player + PLAYER_UPGRADES, &dp, 8);
    memcpy(g_decl + DECL_STAMINA_LIST, &tp, 8);
    memcpy(g_decl + DECL_STAMINA_NUM, &num, 4);
    memcpy(g_player + PLAYER_STAMINA_LEVEL, &level, 4);
    memcpy(g_table, table, sizeof g_table);
}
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

static void stamina_table_follows_difficulty_and_story() {
    using stamina::STAMINA_GAME, stamina::STAMINA_NEWER;
    uint8_t *base = state_image();
    stamina::o_stamina_add = stamina_add_stand_in;
    struct {
        const char *what;
        int setting, difficulty, type, num, level, game_set;
        const float *before, *after;
        float add;
    } cases[] = {
        {"Casual, main story: the newer version's table", 1, 0, 0, 5, 1, 1, STAMINA_GAME, STAMINA_NEWER, 2},
        {"Survival: the newer version's", 1, 1, 0, 5, 3, 1, STAMINA_NEWER, STAMINA_NEWER, 5},
        {"Nightmare: back to the game's own", 1, 2, 0, 5, 1, 1, STAMINA_NEWER, STAMINA_GAME, 0},
        {"AKUMU: the game's own", 1, 3, 0, 5, 5, 1, STAMINA_GAME, STAMINA_GAME, 7},
        {"every difficulty asked for, Nightmare: the newer version's", 2, 2, 0, 5, 1, 1, STAMINA_GAME, STAMINA_NEWER,
         2},
        {"every difficulty asked for, AKUMU: the newer version's", 2, 3, 0, 5, 2, 1, STAMINA_GAME, STAMINA_NEWER, 3},
        {"a DLC on Casual: the game's own", 1, 0, 3, 5, 1, 1, STAMINA_NEWER, STAMINA_GAME, 0},
        {"no game object: left as it is", 1, 0, 0, 5, 1, 0, STAMINA_GAME, STAMINA_GAME, 0},
        {"a table of 4: left as it is", 1, 0, 0, 4, 1, 1, STAMINA_GAME, STAMINA_GAME, 0},
    };
    for (const auto &c : cases) {
        stamina::g_setting = c.setting;
        game_says(base, c.difficulty, c.type, c.game_set);
        make_player(c.num, c.level, c.before);
        float add = stamina::h_stamina_add(g_player);
        char what[160];
        snprintf(what, sizeof what, "stamina: %s (level %d adds %.0f)", c.what, c.level, add);
        check(!memcmp(g_table, c.after, sizeof g_table) && close_to(add, c.add) &&
                  stamina::g_newer == !memcmp(g_table, STAMINA_NEWER, sizeof g_table),
              what);
    }
    stamina::g_setting = 1;
    VirtualFree(base, 0, MEM_RELEASE);
}

static void stamina_leaves_an_unknown_table() {  // a table that is neither of the two: never written
    static const float other[5] = {0, 1, 3, 5, 8};
    uint8_t *base = state_image();
    stamina::o_stamina_add = stamina_add_stand_in;
    stamina::g_setting = 1;
    game_says(base, 0, 0, true);
    make_player(5, 1, other);
    stamina::h_stamina_add(g_player);
    check(!memcmp(g_table, other, sizeof g_table), "stamina: an unknown table is left as it is");
    VirtualFree(base, 0, MEM_RELEASE);
}

static void settings_read_extra_base() {
    wchar_t tmp[MAX_PATH], path[MAX_PATH];
    GetTempPathW(MAX_PATH, tmp);
    _snwprintf(path, MAX_PATH, L"%lstew_tweaks_patch_test.ini", tmp);
    struct {
        const wchar_t *value;
        int want;
    } values[] = {{L"off", 0}, {L"0", 0}, {L"OFF", 0}, {L"casual_survival", 1}, {L"1", 1}, {L"all", 2},
                  {L"2", 2},   {L"All", 2}, {L"", 1}, {L"3", 1}, {L"everything", 1}, {nullptr, 1}};
    for (const auto &v : values) {
        DeleteFileW(path);
        if (v.value) WritePrivateProfileStringW(L"stamina", L"extra_base", v.value, path);
        else WritePrivateProfileStringW(L"main", L"log", L"1", path);
        WritePrivateProfileStringW(nullptr, nullptr, nullptr, path);
        char what[96];
        snprintf(what, sizeof what, "stamina: extra_base=%ls reads as %s", v.value ? v.value : L"(none)",
                 STAMINA_NAMES[v.want]);
        check(read_settings(path).stamina == v.want, what);
    }
    DeleteFileW(path);
}

static void settings_read_toward_edge() {
    wchar_t tmp[MAX_PATH], path[MAX_PATH];
    GetTempPathW(MAX_PATH, tmp);
    _snwprintf(path, MAX_PATH, L"%lstew_tweaks_patch_test.ini", tmp);
    struct {
        const wchar_t *key, *value;
        float want;
    } values[] = {{L"toward_edge", L"30", 30}, {L"toward_edge", L"0", 0}, {L"toward_edge", L"500", 360},
                  {L"toward_edge", L"-5", 0},  {L"toward_edge", L"x", 62}, {L"raise", L"10", 62},
                  {nullptr, nullptr, 62}};
    for (const auto &v : values) {
        DeleteFileW(path);
        if (v.key) WritePrivateProfileStringW(L"hud", v.key, v.value, path);
        else WritePrivateProfileStringW(L"main", L"log", L"1", path);
        WritePrivateProfileStringW(nullptr, nullptr, nullptr, path);
        float got = read_settings(path).hud_toward_edge;
        char what[96];
        snprintf(what, sizeof what, "hud: %ls=%ls reads as %.0f (want %.0f)", v.key ? v.key : L"(none)",
                 v.value ? v.value : L"", got, v.want);
        check(close_to(got, v.want), what);
    }
    DeleteFileW(path);
}

// the camera settings and the log level held to their ranges; 0 or less turns a field of view off
static void settings_read_camera_ranges() {
    wchar_t tmp[MAX_PATH], path[MAX_PATH];
    GetTempPathW(MAX_PATH, tmp);
    _snwprintf(path, MAX_PATH, L"%lstew_tweaks_patch_test.ini", tmp);
    struct {
        const wchar_t *section, *key, *value;
        float want;
    } values[] = {{L"fov", L"fov", L"90", 90},         {L"fov", L"fov", L"0", 0},
                  {L"fov", L"fov", L"-10", 0},        {L"fov", L"fov", L"20", 40},
                  {L"fov", L"fov", L"200", 120},      {L"fov", L"fov", L"x", 78},
                  {L"fov", L"aim_fov", L"50", 50},    {L"fov", L"aim_fov", L"0", 0},
                  {L"fov", L"aim_fov", L"10", 30},    {L"fov", L"aim_fov", L"150", 120},
                  {L"fov", L"aim_distance", L"40", 40}, {L"fov", L"aim_distance", L"0", 0},
                  {L"fov", L"aim_distance", L"-5", 0},  {L"fov", L"aim_distance", L"300", 85},
                  {L"main", L"log", L"2", 2},          {L"main", L"log", L"7", 2},
                  {L"main", L"log", L"-1", 0},         {nullptr, nullptr, nullptr, 0}};
    for (const auto &v : values) {
        DeleteFileW(path);
        if (v.key) WritePrivateProfileStringW(v.section, v.key, v.value, path);
        else WritePrivateProfileStringW(L"hud", L"position", L"top_left", path);
        WritePrivateProfileStringW(nullptr, nullptr, nullptr, path);
        Settings s = read_settings(path);
        if (!v.key) {  // a file without them: the shipped values
            check(close_to(s.fov, 78) && close_to(s.aim_fov, 68) && close_to(s.aim_distance, 25) && s.log == 1,
                  "fov, aim_fov, aim_distance and log missing read as 78, 68, 25 and 1");
            continue;
        }
        float got = !wcscmp(v.key, L"fov")       ? s.fov
                    : !wcscmp(v.key, L"aim_fov") ? s.aim_fov
                    : !wcscmp(v.key, L"log")     ? (float)s.log
                                                 : s.aim_distance;
        char what[96];
        snprintf(what, sizeof what, "%ls=%ls reads as %.0f (want %.0f)", v.key, v.value, got, v.want);
        check(close_to(got, v.want), what);
    }
    DeleteFileW(path);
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

// ---- the upgrade screen ------------------------------------------------------------------------------------------

static void upgrade_text_by_language() {
    char buf[24];
    const char *t1 = stamina::stamina_text(1, "english", buf, sizeof buf);
    check(t1 && !strcmp(t1, "5.0s"), "upgrade text: english level 1 is 5.0s");
    check(!strcmp(stamina::stamina_text(5, "english", buf, sizeof buf), "12.0s+"),
          "upgrade text: english level 5 is 12.0s+");
    check(!strcmp(stamina::stamina_text(4, "french", buf, sizeof buf), "10,0s"),
          "upgrade text: french level 4 is 10,0s");
    check(!strcmp(stamina::stamina_text(2, "russian", buf, sizeof buf), "6.0 \xd1\x81"),
          "upgrade text: russian level 2 is 6.0 (Cyrillic s)");
    check(!strcmp(stamina::stamina_text(5, "polish", buf, sizeof buf), "12.0 s+"),
          "upgrade text: polish level 5 is 12.0 s+");
    check(!stamina::stamina_text(1, "japanese", buf, sizeof buf) &&
              !stamina::stamina_text(0, "english", buf, sizeof buf) &&
              !stamina::stamina_text(6, "english", buf, sizeof buf),
          "upgrade text: another language, or a level outside 1 to 5: none");
}

static const size_t UPGRADE_IMAGE = RVA_SYS_LANG + 0x1000;

static void upgrade_screen_code_match() {
    uint8_t *base = new_image(UPGRADE_IMAGE);
    check(!skill_code_matches(base), "upgrade screen: an empty image doesn't match");
    memcpy(base + RVA_SKILL_KEY, SIG_SKILL_KEY, sizeof SIG_SKILL_KEY);
    int32_t rel = (int32_t)(RVA_SKILL_FMT - (RVA_SKILL_KEY_FMT + 7));
    uint8_t lea[7] = {0x48, 0x8d, 0x15};
    memcpy(lea + 3, &rel, 4);
    memcpy(base + RVA_SKILL_KEY_FMT, lea, 7);
    check(!skill_code_matches(base), "upgrade screen: no key format: doesn't match");
    memcpy(base + RVA_SKILL_FMT, SKILL_FMT, sizeof SKILL_FMT);
    check(skill_code_matches(base), "upgrade screen: the expected code matches");
    VirtualFree(base, 0, MEM_RELEASE);
}

static const char *g_key;

static void upgrade_screen_key_answers() {
    // a stand-in key function, starting with the game's own first instruction: it returns the key set below
    uint8_t *base = new_image(UPGRADE_IMAGE);
    stamina::g_base = base;
    uint8_t *fn = modkit::alloc_near((const void *)stamina::stamina_text);
    uint8_t code[] = {0x48, 0x89, 0x5c, 0x24, 0x08, 0x48, 0xb8, 0, 0, 0, 0, 0, 0, 0, 0, 0x48, 0x8b, 0x00, 0xc3};
    uint64_t pk = (uint64_t)&g_key;
    memcpy(code + 7, &pk, 8);  // mov rax, &g_key; mov rax, [rax]; ret
    memcpy(fn, code, sizeof code);
    check(modkit::detour(fn, 5, (const void *)stamina::h_skill_key, (void **)&stamina::o_skill_key) && fn[0] == 0xe9,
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
        {"newer table, level 3's time (percent)", "#str_skillmenu_text_ability_stamina_lv3_percent", 1, "english",
         "8.0s"},
        {"newer table, in German", "#str_skillmenu_text_ability_stamina_lv4_value", 1, "german", "10,0s"},
        {"newer table, the increase: the game's", "#str_skillmenu_text_ability_stamina_lv2_increase", 1, "english",
         nullptr},
        {"newer table, health: the game's", "#str_skillmenu_text_ability_life_lv1_value", 1, "english", nullptr},
        {"newer table, a language it lacks: the game's", "#str_skillmenu_text_ability_stamina_lv1_value", 1,
         "japanese", nullptr},
        {"the game's table: the game's", "#str_skillmenu_text_ability_stamina_lv1_value", 0, "english", nullptr},
    };
    typedef const char *(*key_fn)(void *, int, int, int, int);
    for (const auto &k : keys) {
        g_key = k.key;
        stamina::g_newer = k.newer;
        snprintf(lang, sizeof lang, "%s", k.lang);
        const char *got = ((key_fn)(void *)fn)(nullptr, 0, 1, 0, 0);
        const char *want = k.want ? k.want : k.key;
        char what[160];
        snprintf(what, sizeof what, "upgrade screen: %s: %s", k.what, got ? got : "(null)");
        check(got && !strcmp(got, want), what);
    }
    stamina::g_newer = false;
    VirtualFree(fn, 0, MEM_RELEASE);
    VirtualFree(base, 0, MEM_RELEASE);
}

// ---- installing each part ---------------------------------------------------------------------------------------

// each part's install() on a made-up image holding the expected code, as the start-up thread calls it once the code
// checks pass: every patched call or function start is followed to the handler it should reach, and the log line is
// the one the C build wrote in game with the same settings

// a 5-byte call that now reaches fn through a 14-byte jump
static bool call_reaches(const uint8_t *call, const void *fn) {
    int32_t rel;
    memcpy(&rel, call + 1, 4);
    const uint8_t *stub = call + 5 + rel;
    uint64_t target;
    memcpy(&target, stub + 6, 8);
    return call[0] == 0xe8 && stub[0] == 0xff && stub[1] == 0x25 && target == (uint64_t)fn;
}

static uint8_t *camera_image() {
    uint8_t *base = new_image(RVA_BLEND_CALL + 0x1000);
    memcpy(base + RVA_BLEND, SIG_BLEND, sizeof SIG_BLEND);
    memcpy(base + RVA_SET, SIG_SET, sizeof SIG_SET);
    put_sig_call(base, RVA_BLEND_CALL, SIG_BLEND_CALL, sizeof SIG_BLEND_CALL, RVA_BLEND);
    put_sig_call(base, RVA_SET_CALL, SIG_SET_CALL, sizeof SIG_SET_CALL, RVA_SET);
    return base;
}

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
static uint8_t *stamina_image(bool with_skill) {
    uint8_t *base = new_image(STATE_IMAGE);
    memcpy(base + RVA_STAMINA_ADD, SIG_STAMINA_ADD, sizeof SIG_STAMINA_ADD);
    memcpy(base + RVA_DIFFICULTY, SIG_DIFFICULTY, sizeof SIG_DIFFICULTY);
    memcpy(base + RVA_GAME_TYPE, SIG_GAME_TYPE, sizeof SIG_GAME_TYPE);
    uint64_t slot = (uint64_t)(base + RVA_DIFFICULTY);
    memcpy(base + RVA_GAME_VTABLE + 8 * SLOT_DIFFICULTY, &slot, 8);
    slot = (uint64_t)(base + RVA_GAME_TYPE);
    memcpy(base + RVA_GAME_VTABLE + 8 * SLOT_GAME_TYPE, &slot, 8);
    put_sig_call(base, RVA_STAMINA_ADD_CALL, SIG_STAMINA_ADD_CALL, sizeof SIG_STAMINA_ADD_CALL, RVA_STAMINA_ADD);
    if (with_skill) {
        memcpy(base + RVA_SKILL_KEY, SIG_SKILL_KEY, sizeof SIG_SKILL_KEY);
        int32_t rel = (int32_t)(RVA_SKILL_FMT - (RVA_SKILL_KEY_FMT + 7));
        uint8_t lea[7] = {0x48, 0x8d, 0x15};
        memcpy(lea + 3, &rel, 4);
        memcpy(base + RVA_SKILL_KEY_FMT, lea, 7);
        memcpy(base + RVA_SKILL_FMT, SKILL_FMT, sizeof SKILL_FMT);
    }
    return base;
}

static void install_camera() {
    uint8_t *base = camera_image();
    check(code_matches(base), "install: the made-up camera image matches");
    capture_log();
    bool ok = camera::install(base, Settings());
    modkit::log::close();
    check(ok && call_reaches(base + RVA_BLEND_CALL, (const void *)camera::h_blend) &&
              call_reaches(base + RVA_SET_CALL, (const void *)camera::h_set),
          "install: the blend call reaches h_blend, the set call h_set");
    check(camera::o_blend == (void *)(base + RVA_BLEND) && camera::o_set == (void *)(base + RVA_SET),
          "install: the hooks pass on to the game's blend and set");
    check(strstr(g_log_text, " camera field of view on\n") != nullptr, "install: logs \"camera field of view on\"");
}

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

static void install_stamina() {
    uint8_t *base = stamina_image(true);
    check(stamina_code_matches(base) && skill_code_matches(base), "install: the made-up stamina image matches");
    Settings s;
    s.stamina = 2;
    capture_log();
    bool ok = stamina::install(base, s);
    modkit::log::close();
    check(ok && call_reaches(base + RVA_STAMINA_ADD_CALL, (const void *)stamina::h_stamina_add) &&
              stamina::o_stamina_add == (void *)(base + RVA_STAMINA_ADD) && stamina::g_setting == 2,
          "install: the stamina call reaches h_stamina_add, which passes on to the game's");
    // the key function's start: a jump to a stub that jumps to h_skill_key; o_skill_key runs the moved instruction,
    // then jumps back past it
    uint8_t *fn = base + RVA_SKILL_KEY, *stub;
    int32_t rel;
    memcpy(&rel, fn + 1, 4);
    stub = fn + 5 + rel;
    uint64_t to, back;
    memcpy(&to, stub + 6, 8);
    memcpy(&back, stub + 16 + 5 + 6, 8);
    check(fn[0] == 0xe9 && stub[0] == 0xff && stub[1] == 0x25 && to == (uint64_t)stamina::h_skill_key &&
              (uint8_t *)(void *)stamina::o_skill_key == stub + 16 && !memcmp(stub + 16, SIG_SKILL_KEY, 5) &&
              back == (uint64_t)(fn + 5),
          "install: the upgrade screen's key function reaches h_skill_key, and the original runs on");
    check(strstr(g_log_text, " stamina on (every difficulty)\n") &&
              strstr(g_log_text, " upgrade screen's sprint times follow the stamina table\n"),
          "install: logs \"stamina on (every difficulty)\" and the upgrade screen's line");

    uint8_t *plain = stamina_image(false);
    s.stamina = 1;
    capture_log();
    ok = stamina::install(plain, s);
    modkit::log::close();
    check(ok && call_reaches(plain + RVA_STAMINA_ADD_CALL, (const void *)stamina::h_stamina_add) &&
              plain[RVA_SKILL_KEY] == 0 && strstr(g_log_text, " stamina on (Casual and Survival)\n") &&
              strstr(g_log_text, " upgrade screen code differs"),
          "install: without the upgrade screen's code, stamina alone, logged as such");
    stamina::g_setting = 1;
}

// ---- the real game -----------------------------------------------------------------------------------------------

static void real_game_code_matches() {
    if (!g_image_path) {
        printf("      (no --image: the real code isn't checked)\n");
        return;
    }
    HANDLE f = CreateFileA(g_image_path, GENERIC_READ, FILE_SHARE_READ, nullptr, OPEN_EXISTING, 0, nullptr);
    LARGE_INTEGER sz = {};
    GetFileSizeEx(f, &sz);
    uint8_t *img = (uint8_t *)VirtualAlloc(nullptr, (SIZE_T)sz.QuadPart, MEM_RESERVE | MEM_COMMIT, PAGE_READWRITE);
    DWORD got = 0;
    size_t done = 0;
    while (img && done < (size_t)sz.QuadPart &&
           ReadFile(f, img + done,
                    (DWORD)((size_t)sz.QuadPart - done > (1u << 30) ? (1u << 30) : (size_t)sz.QuadPart - done), &got,
                    nullptr) &&
           got)
        done += got;
    CloseHandle(f);
    bool all = done == (size_t)sz.QuadPart && done > 0x400;
    check(all && modkit::pe_timestamp(img) == EXPECT_TIMESTAMP, "the image's PE timestamp is the supported build's");
    check(all && code_matches(img), "the real code matches");
    check(all && hud_code_matches(img), "the real UI code matches");
    check(all && lb_code_matches(img), "the real letterbox code matches");
    check(all && skill_code_matches(img), "the real upgrade screen code matches");
    check(all && stamina_code_matches_at(img, 0x140000000ull),
          "the real stamina code matches (vtable slots as written at the image's base, 0x140000000)");
    check(all && drain_code_matches_at(img, 0x140000000ull), "the real damage code and game time match");
    check(all && buffer_code_matches_at(img, 0x140000000ull), "the real fire and command code matches");
    if (img) VirtualFree(img, 0, MEM_RELEASE);
}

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

static void drain_code_match_and_install() {
    uint8_t *base = new_image(RVA_GAME + 0x1000);
    uint8_t *game = new_image(GAME_TIME_US + 0x1000);
    check(!drain_code_matches(base), "no damage code: it doesn't match");
    memcpy(base + RVA_PLAYER_DAMAGE, SIG_PLAYER_DAMAGE, sizeof SIG_PLAYER_DAMAGE);
    memcpy(base + RVA_GAME_TIME, SIG_GAME_TIME, sizeof SIG_GAME_TIME);
    int32_t rel = (int32_t)(RVA_TIME_MS - (RVA_GAME_TIME + sizeof SIG_GAME_TIME + 4));
    memcpy(base + RVA_GAME_TIME + sizeof SIG_GAME_TIME, &rel, 4);
    memcpy(base + RVA_TIME_MS, SIG_TIME_MS, sizeof SIG_TIME_MS);
    uint64_t fn = (uint64_t)(base + RVA_PLAYER_DAMAGE), time_fn = (uint64_t)(base + RVA_GAME_TIME);
    memcpy(base + RVA_PLAYER_VTABLE + 8 * SLOT_DAMAGE, &fn, 8);
    memcpy(base + RVA_GAME_VTABLE + 8 * SLOT_GAME_TIME, &time_fn, 8);
    check(!drain_code_matches(base), "one player vtable not pointing at Damage: it doesn't match");
    memcpy(base + RVA_BOXMAN_VTABLE + 8 * SLOT_DAMAGE, &fn, 8);
    check(drain_code_matches(base), "the expected damage code matches");
    memcpy(base + RVA_GAME, &game, 8);

    check(drain::install(base, Settings()), "install the pacing function");
    uint64_t slot1, slot2;
    memcpy(&slot1, base + RVA_PLAYER_VTABLE + 8 * SLOT_DAMAGE, 8);
    memcpy(&slot2, base + RVA_BOXMAN_VTABLE + 8 * SLOT_DAMAGE, 8);
    check(slot1 == (uint64_t)drain::h_damage && slot2 == slot1 && !drain_code_matches(base),
          "both players' Damage slots hold it, and the code no longer matches");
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
        memcpy(game + GAME_TIME_US, &times[i], 8);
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
    memcpy(game + GAME_TIME_US, &times[4], 8);
    check(close_to(call((void *)1, 2, 3, other, 5, 6, 7, 8), 0.75f) &&
              close_to(call((void *)1, 2, 3, other, 5, 6, 7, 8), 0.75f) && g_damage_calls == 5,
          "damage with the guard on goes through every time");
    check(close_to(call((void *)1, 2, 3, nullptr, 5, 6, 7, 8), 0.75f), "a call without a damage type goes through");
    VirtualFree(game, 0, MEM_RELEASE);
    VirtualFree(base, 0, MEM_RELEASE);
}

static void settings_read_grab_drain_30fps() {
    wchar_t tmp[MAX_PATH], path[MAX_PATH];
    GetTempPathW(MAX_PATH, tmp);
    _snwprintf(path, MAX_PATH, L"%lstew_tweaks_patch_test.ini", tmp);
    struct {
        const wchar_t *value;
        bool want;
    } values[] = {{L"1", true}, {L"0", false}, {nullptr, true}};
    for (const auto &v : values) {
        DeleteFileW(path);
        if (v.value) WritePrivateProfileStringW(L"fixes", L"grab_drain_30fps", v.value, path);
        else WritePrivateProfileStringW(L"main", L"log", L"1", path);
        WritePrivateProfileStringW(nullptr, nullptr, nullptr, path);
        bool got = read_settings(path).grab_drain_30fps;
        char what[80];
        snprintf(what, sizeof what, "fixes: grab_drain_30fps=%ls reads as %d (want %d)", v.value ? v.value : L"(none)",
                 got, v.want);
        check(got == v.want, what);
    }
    DeleteFileW(path);
}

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

static void settings_read_trigger_buffer_ms() {
    wchar_t tmp[MAX_PATH], path[MAX_PATH];
    GetTempPathW(MAX_PATH, tmp);
    _snwprintf(path, MAX_PATH, L"%lstew_tweaks_patch_test.ini", tmp);
    struct {
        const wchar_t *value;
        int want;
    } values[] = {{L"150", 150}, {L"0", 0}, {L"80", 80}, {L"-20", 0}, {L"900", 500}, {L"x", 0}, {nullptr, 150}};
    for (const auto &v : values) {
        DeleteFileW(path);
        if (v.value) WritePrivateProfileStringW(L"gunplay", L"trigger_buffer_ms", v.value, path);
        else WritePrivateProfileStringW(L"main", L"log", L"1", path);
        WritePrivateProfileStringW(nullptr, nullptr, nullptr, path);
        int got = read_settings(path).trigger_buffer_ms;
        char what[96];
        snprintf(what, sizeof what, "gunplay: trigger_buffer_ms=%ls reads as %d (want %d)",
                 v.value ? v.value : L"(none)", got, v.want);
        check(got == v.want, what);
    }
    DeleteFileW(path);
}

// ---- runner ------------------------------------------------------------------------------------------------------

struct Case {
    const char *name;
    void (*fn)();
};
#define CASE(f) {#f, f}
static const Case CASES[] = {
    CASE(camera_modes_at_the_defaults),
    CASE(camera_other_standard_views),
    CASE(camera_settings_at_0_pass_through),
    CASE(camera_other_gun_aims),
    CASE(camera_hooks_pass_a_changed_copy),
    CASE(camera_code_match_and_redirect),
    CASE(camera_knows_the_gun_aim),
    CASE(hud_raise_through_each_stub),
    CASE(hud_back_under_the_scope_bars),
    CASE(hud_stays_raised_in_a_scope_without_bars),
    CASE(letterbox_forced_in_the_scope_only),
    CASE(scope_image_fills_the_screen),
    CASE(hud_swf_is_the_life_gauge),
    CASE(hud_code_match_and_redirect),
    CASE(letterbox_code_match_and_redirect),
    CASE(stamina_code_match_and_redirect),
    CASE(stamina_table_follows_difficulty_and_story),
    CASE(stamina_leaves_an_unknown_table),
    CASE(settings_read_extra_base),
    CASE(settings_read_toward_edge),
    CASE(settings_read_camera_ranges),
    CASE(hud_bottom_right_placement),
    CASE(upgrade_text_by_language),
    CASE(upgrade_screen_code_match),
    CASE(upgrade_screen_key_answers),
    CASE(install_camera),
    CASE(install_hud),
    CASE(install_scope),
    CASE(hud_ui_calls_for_the_scope),
    CASE(install_stamina),
    CASE(drain_paced_at_each_frame_rate),
    CASE(drain_leaves_other_hits),
    CASE(drain_two_drains_at_once),
    CASE(drain_code_match_and_install),
    CASE(settings_read_grab_drain_30fps),
    CASE(buffer_rule_over_presses),
    CASE(buffer_code_match_and_install),
    CASE(settings_read_trigger_buffer_ms),
    CASE(real_game_code_matches),
};

int main(int argc, char **argv) {
    const char *wanted[64];
    int nwanted = 0, run = 0, cases_failed = 0;
    for (int i = 1; i < argc; i++) {
        if (!strcmp(argv[i], "--image") && i + 1 < argc) g_image_path = argv[++i];
        else if (nwanted < 64) wanted[nwanted++] = argv[i];
    }
    for (const Case &c : CASES) {
        bool want = !nwanted;
        for (int i = 0; i < nwanted; i++) want = want || !strcmp(wanted[i], c.name);
        if (!want) continue;
        printf("== %s\n", c.name);
        g_case_failed = false;
        c.fn();
        run++;
        if (g_case_failed) cases_failed++, printf("== FAIL %s\n", c.name);
    }
    if (!run) {
        printf("no case named that\n");
        return 2;
    }
    printf("%d of %d cases passed, %d of %d checks\n", run - cases_failed, run, g_checks - g_fail, g_checks);
    return cases_failed ? 1 : 0;
}
