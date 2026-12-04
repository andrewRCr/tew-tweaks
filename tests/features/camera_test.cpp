// SPDX-License-Identifier: MIT

// camera_test.cpp: tests of the camera's field of view and the gun aim (features/camera.cpp)
//
//   camera_test.exe [case ...]
//
// camera.cpp is compiled into this file, so a case can reach its own state

#include <initializer_list>

#include "features/camera.cpp"

#include "../fakes.h"
#include "arc-modkit/test.h"

using namespace tew;
using modkit::test::check;

// ---- modes ----------------------------------------------------------------------------------------------------------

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

static void camera_hub_distance_tracks_the_active_profile() {
    uint8_t view[0x90]{}, decl[0x50]{}, in[ENTRY_SIZE];
    const void *pref = decl;
    memcpy(view + 0x78, &pref, sizeof pref);
    camera::o_set = record;
    camera::o_blend = record;
    struct {
        const char *profile, *mode;
        int preset;
        float distance, want;
    } cases[] = {
        {"playerviewpref/st00", "idle", 2, 39, 39},
        {"playerviewpref/saferoom", "idle", 2, 39, 95},
        {"playerviewpref/lockerroom", "run_left", 2, 39, 39},
        {"playerviewpref/saferoom", "run_backward", 1, 74, 102},
        {"playerviewpref/saferoom", "sneak_backward", 2, 70, 90},
        {"playerviewpref/saferoom", "sneak_idle", 2, 55, 90},
        {"playerviewpref/saferoom", "idle", 0, 39, 39},
        {"playerviewpref/saferoom", "idle", 2, 52, 52},
        {"playerviewpref/saferoom", "upstair", 2, 80, 80},
        {"playerviewpref/saferoom", "shotgun_aim", 2, 29, 35},
        {"playerviewpref/saferoom", "rifle_aim0", 2, 50, 50},
        {nullptr, "idle", 2, 39, 39},
    };
    for (const auto &c : cases) {
        memcpy(decl + 8, &c.profile, sizeof c.profile);
        camera::g_settings.safe_haven_camera = c.preset;
        float fov = !strcmp(c.mode, "shotgun_aim") ? 40 : !strcmp(c.mode, "rifle_aim0") ? 20 : 65;
        make_entry(in, c.mode, fov, c.distance);
        for (auto hook : {camera::h_set, camera::h_blend}) {
            hook(view, in);
            check(close_to(f_at(g_seen_entry, ENTRY_DISTANCE), c.want) &&
                      close_to(f_at(in, ENTRY_DISTANCE), c.distance), c.mode);
        }
    }
    camera::g_settings = Settings();
}

static void camera_hub_uses_the_chapter_frame_before_ini_settings() {
    uint8_t view[0x90]{}, decl[0x50]{}, in[ENTRY_SIZE];
    const void *pref = decl;
    const char *profile = "playerviewpref/saferoom";
    memcpy(view + 0x78, &pref, sizeof pref);
    memcpy(decl + 8, &profile, sizeof profile);
    camera::o_set = record;
    camera::g_settings = camera_settings(91, 73, 14);
    camera::g_settings.safe_haven_camera = 2;
    struct {
        const char *mode;
        float source[6], want[6];  // fov, height, slide, distance, roll, pivot
    } cases[] = {
        {"idle", {65, 11, 7, 39, 0, 17}, {91, 5, 27, 95, 0, 0}},
        {"shotgun_aim", {40, 7, 16, 29, 0, 17}, {73, 6, 24, 24, 0, 25}},
        {"sneak_right", {65, -45, 21.451613f, 55.129032f, 0, 24.885305f}, {91, -27, 25, 90, 0, 0}},
    };
    for (const auto &c : cases) {
        make_entry(in, c.mode, 0, 0);
        memcpy(in + ENTRY_FOV, c.source, sizeof c.source);
        camera::h_set(view, in);
        for (int i = 0; i < 6; ++i)
            check(close_to(f_at(g_seen_entry, ENTRY_FOV + i * 4), c.want[i]), c.mode);
        camera::g_settings.safe_haven_camera = 1;
        camera::h_set(view, in);
        for (int i = 0; i < 6; ++i) {
            float expected = i == 3 ? c.want[i] * 0.85f : c.want[i];
            check(close_to(f_at(g_seen_entry, ENTRY_FOV + i * 4), expected), c.mode);
        }
        camera::g_settings.safe_haven_camera = 2;
        check(!memcmp(in + ENTRY_FOV, c.source, sizeof c.source), "original frame preserved");
    }
    camera::g_settings = camera_settings(0, 0, 0);
    camera::g_settings.safe_haven_camera = 2;
    make_entry(in, "shotgun_aim", 40, 29);
    camera::h_set(view, in);
    check(f_at(g_seen_entry, ENTRY_FOV) == 48 && f_at(g_seen_entry, ENTRY_DISTANCE) == 10,
          "with the FOV and aim distance overrides off, use the chapter gun aim");
    camera::g_settings = Settings();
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
        camera::mode_change(nullptr, in, out);
        char what[80];
        snprintf(what, sizeof what, "after %s, a gun aim: %d (want %d)", m.name, camera::gun_aim(), m.want);
        check(camera::gun_aim() == m.want, what);
    }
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

// ---- installing -----------------------------------------------------------------------------------------------------

// each part's install() on a made-up image holding the expected code, as the start-up thread calls it once the code
// checks pass: every patched call or function start is followed to the handler it should reach, and the log line is
// the one the C build wrote in game with the same settings

static uint8_t *camera_image() {
    uint8_t *base = new_image(RVA_BLEND_CALL + 0x1000);
    memcpy(base + RVA_BLEND, SIG_BLEND, sizeof SIG_BLEND);
    memcpy(base + RVA_SET, SIG_SET, sizeof SIG_SET);
    put_sig_call(base, RVA_BLEND_CALL, SIG_BLEND_CALL, sizeof SIG_BLEND_CALL, RVA_BLEND);
    put_sig_call(base, RVA_SET_CALL, SIG_SET_CALL, sizeof SIG_SET_CALL, RVA_SET);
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

static const modkit::test::Case CASES[] = {
    CASE(camera_modes_at_the_defaults),
    CASE(camera_other_standard_views),
    CASE(camera_settings_at_0_pass_through),
    CASE(camera_other_gun_aims),
    CASE(camera_hooks_pass_a_changed_copy),
    CASE(camera_hub_distance_tracks_the_active_profile),
    CASE(camera_hub_uses_the_chapter_frame_before_ini_settings),
    CASE(camera_code_match_and_redirect),
    CASE(camera_knows_the_gun_aim),
    CASE(install_camera),
};

int main(int argc, char **argv) { return modkit::test::run(CASES, argc, argv); }
