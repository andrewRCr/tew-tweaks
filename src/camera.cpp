// SPDX-License-Identifier: MIT

// camera.cpp: the camera's field of view.
//
// The game's third-person camera (idPlayerView) runs in modes named in the level's camera settings (a playerViewPref
// decl): "idle", "run_forward", "sneak_idle", "shotgun_aim" (the handgun's aim, and the general gun aim) and so on.
// Each mode has its own horizontal field of view ("viewingAngle"), camera distance, height, side offset and blend
// time. On a mode change the game looks the new mode up by name, copies its entry to the stack and hands the copy to
// one of two idPlayerView functions: one blends every camera value toward the entry's over the mode's blend time (the
// usual path), the other sets them at once. Each has exactly one caller. Both calls are redirected here. The entry is
// copied again, its field of view (and, for an aim, its distance) is changed, and the game's function runs on the
// changed copy. The level's settings are never written, and the game's own blend carries the change smoothly into and
// out of aiming.
//
// In the unmodded game the standard view is 65 degrees horizontally and the gun aim 48, with the aim camera 10 units
// from the character; at 16:9 that is 39.6 and 28.2 degrees vertically (measured in game 2026-11-28).
#include "camera.hpp"

#include <stdio.h>
#include <string.h>

#include "game.hpp"
#include "modkit/hook.hpp"
#include "modkit/log.hpp"
#include "modkit/mem.hpp"

namespace tew::camera {

constexpr float STANDARD_FOV = 65.0f;  // the unmodded standard view
constexpr float AIM_FOV = 48.0f;       // the unmodded gun aim
constexpr float SCOPE_BELOW = 25.0f;   // narrower modes are scopes, left alone
constexpr float MAX_FOV = 150.0f;

enum Kind { VIEW, AIM, SCOPE };
static const char *const KIND_NAMES[] = {"view", "aim", "scope, unchanged"};

typedef void (*entry_fn)(void *view, const void *entry);

static Settings g_settings;
static entry_fn o_blend, o_set;
// Set while the camera is in a scope mode, with the time a scope mode last came through (on a change of mode, not
// every frame): the game forces its letterbox bars on there even with the letterbox off (see hud.cpp).
static volatile bool g_scoped;
static volatile ULONGLONG g_scoped_at;
static volatile bool g_gun_aim;  // the gun aim or a scope (see camera.hpp)
static volatile LONG g_mode_changes;
// Modes already logged (level 1 logs each mode the first time it is used).
static char g_seen[256][48];
static int g_nseen;
static SRWLOCK g_seen_lock = SRWLOCK_INIT;

bool scoped() { return g_scoped; }
bool gun_aim() { return g_gun_aim; }
ULONGLONG scoped_at() { return g_scoped_at; }
LONG take_mode_changes() { return InterlockedExchange(&g_mode_changes, 0); }

// The mode's name, lower-cased, from the entry's idStr; "?" if it can't be read.
static void entry_name(const uint8_t *entry, char *out, size_t size) {
    int32_t len;
    const char *text;
    memcpy(&len, entry, 4);
    memcpy(&text, entry + 8, 8);
    if (len <= 0 || (size_t)len >= size || !modkit::read(text, out, (size_t)len)) {
        snprintf(out, size, "?");
        return;
    }
    out[len] = 0;
    for (char *c = out; *c; c++)
        if (*c >= 'A' && *c <= 'Z') *c = (char)(*c - 'A' + 'a');
}

// A mode's field of view moved by k in proportion, but no wider than cap, or than the game's own angle where the game
// already sets the mode wider than cap. The cap only stops a mode widening; it never narrows one below k.
static float scaled(float fov, float k, float cap) {
    float n = fov * k;
    if (n > cap) {
        float hold = cap > fov ? cap : fov;
        if (n > hold) n = hold;
    }
    return n > MAX_FOV ? MAX_FOV : n;
}

// Copy a mode entry into out and change its field of view and, for an aim, its distance. Every mode moves in
// proportion with its anchor: the standard view for views, the gun aim for aims. None ends up wider than the standard
// view (or the gun aim, if that is set wider) unless the game already sets it wider: at the defaults sneaking (75
// unmodded) and stairs (70) come to 78 with walking, ladders keep 80, and a melee or launcher aim of 60 stops at 78,
// not 85. Scopes pass through unchanged.
static Kind adjust(const uint8_t *in, uint8_t *out, const Settings &s, char *name, size_t name_size) {
    float fov, dist;
    memcpy(out, in, ENTRY_SIZE);
    memcpy(&fov, in + ENTRY_FOV, 4);
    memcpy(&dist, in + ENTRY_DISTANCE, 4);
    entry_name(in, name, name_size);
    float nfov = fov, ndist = dist;
    Kind kind;
    if (!(fov >= SCOPE_BELOW)) {
        kind = SCOPE;
    } else if (strstr(name, "aim") && fov < STANDARD_FOV) {
        kind = AIM;
        if (s.aim_fov > 0) {
            float cap = s.fov > 0 ? s.fov : STANDARD_FOV;
            if (s.aim_fov > cap) cap = s.aim_fov;
            nfov = scaled(fov, s.aim_fov / AIM_FOV, cap);
        }
        if (s.aim_distance != 0) {
            ndist = dist + s.aim_distance;
            if (ndist < 0.0f) ndist = 0.0f;
        }
    } else {
        kind = VIEW;
        if (s.fov > 0) nfov = scaled(fov, s.fov / STANDARD_FOV, s.fov);
    }
    memcpy(out + ENTRY_FOV, &nfov, 4);
    memcpy(out + ENTRY_DISTANCE, &ndist, 4);
    return kind;
}

static void log_mode(const char *name, Kind kind, float fov0, float fov1, float d0, float d1) {
    if (!modkit::log::on(1)) return;
    AcquireSRWLockExclusive(&g_seen_lock);
    for (int i = 0; i < g_nseen; i++)
        if (!strcmp(g_seen[i], name)) {
            ReleaseSRWLockExclusive(&g_seen_lock);
            return;
        }
    if (g_nseen < 256) snprintf(g_seen[g_nseen++], sizeof g_seen[0], "%s", name);
    ReleaseSRWLockExclusive(&g_seen_lock);
    if (d0 != d1)
        modkit::log::line(1, "mode %s (%s): fov %.1f -> %.1f, distance %.1f -> %.1f", name, KIND_NAMES[kind], fov0,
                          fov1, d0, d1);
    else
        modkit::log::line(1, "mode %s (%s): fov %.1f -> %.1f", name, KIND_NAMES[kind], fov0, fov1);
}

// A mode change: the entry changed into out by the settings, the scope state noted, the mode logged.
static void mode_change(const uint8_t *in, uint8_t *out) {
    char name[48];
    Kind kind = adjust(in, out, g_settings, name, sizeof name);
    bool scope = kind == SCOPE;
    if (scope) g_scoped_at = GetTickCount64();
    if (g_scoped != scope) modkit::log::line(2, "camera %s scope (%s)", scope ? "into" : "out of", name);
    g_scoped = scope;
    g_gun_aim = scope || !strcmp(name, "shotgun_aim");
    InterlockedIncrement(&g_mode_changes);
    float f0, f1, d0, d1;
    memcpy(&f0, in + ENTRY_FOV, 4), memcpy(&f1, out + ENTRY_FOV, 4);
    memcpy(&d0, in + ENTRY_DISTANCE, 4), memcpy(&d1, out + ENTRY_DISTANCE, 4);
    log_mode(name, kind, f0, f1, d0, d1);
}

static void h_blend(void *view, const void *entry) {
    uint64_t copy[ENTRY_SIZE / 8];
    mode_change((const uint8_t *)entry, (uint8_t *)copy);
    o_blend(view, copy);
}

static void h_set(void *view, const void *entry) {
    uint64_t copy[ENTRY_SIZE / 8];
    mode_change((const uint8_t *)entry, (uint8_t *)copy);
    o_set(view, copy);
}

bool install(uint8_t *base, const Settings &s) {
    g_settings = s;
    o_blend = (entry_fn)(void *)(base + RVA_BLEND);
    o_set = (entry_fn)(void *)(base + RVA_SET);
    bool ok = modkit::redirect_call(base + RVA_BLEND_CALL, (const void *)h_blend) &&
              modkit::redirect_call(base + RVA_SET_CALL, (const void *)h_set);
    modkit::log::line(1, ok ? "camera field of view on"
                            : "couldn't redirect the camera calls; field of view unchanged");
    return ok;
}

}  // namespace tew::camera
