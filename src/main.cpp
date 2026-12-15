// SPDX-License-Identifier: MIT

// main.cpp: the DLL's entry points, and the start-up thread that checks the game and installs each part
//
// TEW_Tweaks for The Evil Within (Steam): finds its hooks by byte patterns and whole-function masked hashes (game.cpp),
// leaving any missing or changed part untouched. TEW_Tweaks.asi, loaded by Ultimate ASI Loader; or, renamed
// dinput8.dll, loaded by the game itself, which imports it: DirectInput8Create then forwards to the system's own
// dinput8.dll. no game files are replaced.
//
// what it changes, a file each: the camera's field of view (camera.cpp); the player HUD with the letterbox off, raised
// or moved to the bottom right (hud.cpp); the rifle scope without the game's bars (scope.cpp); the gun crosshair while
// lowered (crosshair.cpp); the stamina of the game's newer PC version, with its sprint times on the upgrade screen
// (stamina.cpp); tighter Handgun and Magnum base accuracy, with its angles on the upgrade screen (accuracy.cpp); grabs'
// health drains, paced to the 30 fps rate the game was made for (drain.cpp); the trigger buffer, which fires a press
// let go of a moment before the gun is ready (buffer.cpp). game.cpp and game_patterns.h find and verify the game's code;
// settings.cpp reads TEW_Tweaks.ini.
//
// the executable's code is encrypted on disk and decrypted by Steam's DRM wrapper as the game starts: as dinput8.dll
// this DLL loads before that, and the loader loads plugins once the game's own code starts (its default, which its
// README says holds for games in a protection stub too). a worker thread waits for the expected code to appear before
// changing anything, either way

#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <wchar.h>

#include "features/accuracy.h"
#include "features/buffer.h"
#include "features/camera.h"
#include "features/crosshair.h"
#include "features/drain.h"
#include "core/game.h"
#include "core/game_state.h"
#include "features/hud.h"
#include "arc-modkit/check.h"
#include "arc-modkit/ini.h"
#include "arc-modkit/log.h"
#include "arc-modkit/mem.h"
#include "features/scope.h"
#include "core/settings.h"
#include "features/stamina.h"

#define VERSION "1.3"

namespace tew {

typedef HRESULT(WINAPI *di8create_fn)(HINSTANCE, DWORD, REFIID, LPVOID *, void *);

static HMODULE g_self;

static DWORD WINAPI worker(LPVOID) {
    wchar_t dir[MAX_PATH], path[MAX_PATH];
    modkit::ini::module_dir(g_self, dir, MAX_PATH);
    _snwprintf(path, MAX_PATH, L"%lsTEW_Tweaks.ini", dir);
    Settings s = read_settings(path);
    _snwprintf(path, MAX_PATH, L"%lsTEW_Tweaks.log", dir);
    modkit::log::Options log;
    log.path = s.log > 0 ? path : nullptr;
    log.level = s.log;
    modkit::log::open(log);
    uint8_t *base = (uint8_t *)GetModuleHandleW(nullptr);
    uint32_t ts = modkit::pe_timestamp(base);
    modkit::log::line(1,
                      "TEW_Tweaks %s: game timestamp %08x, fov=%.1f aim_fov=%.1f aim_distance=%.1f safe_haven_camera=%s hud "
                      "toward_edge=%.1f position=%s fullscreen_scope=%d hide_crosshair_when_gun_lowered=%d stamina extra_base=%s fixes "
                      "grab_drain_30fps=%d gunplay trigger_buffer_ms=%d extra_base_accuracy=%s log=%d",
                      VERSION, ts, s.fov, s.aim_fov, s.aim_distance, SAFE_HAVEN_CAMERAS[s.safe_haven_camera], s.hud_toward_edge,
                      HUD_POSITIONS[s.hud_position], s.fullscreen_scope, s.hide_crosshair_when_gun_lowered, STAMINA_NAMES[s.stamina], s.grab_drain_30fps,
                      s.trigger_buffer_ms, ACCURACY_NAMES[s.extra_base_accuracy], s.log);
    wchar_t exe[MAX_PATH] = {};
    GetModuleFileNameW(nullptr, exe, MAX_PATH);
    if (!is_game(exe)) {
        modkit::log::line(1, "not EvilWithin.exe (PE timestamp %08x); nothing changed", ts);
        return 0;
    }
    // wait for the DRM wrapper to decrypt the code (up to 2 minutes), then scan .text once
    int i;
    for (i = 0; i < 2400 && !code_ready(base); i++) Sleep(50);
    if (i == 2400) {
        modkit::log::line(1, "game code did not appear within 2 minutes; nothing changed");
        return 0;
    }
    LARGE_INTEGER freq = {}, t0 = {}, t1 = {};
    QueryPerformanceFrequency(&freq);
    QueryPerformanceCounter(&t0);
    GameCode g = {};
    find_game(base, &g);
    QueryPerformanceCounter(&t1);
    double scan_ms = freq.QuadPart > 0 ? (double)(t1.QuadPart - t0.QuadPart) * 1000.0 / (double)freq.QuadPart : 0.0;
    if (!g.has_sections) {
        modkit::log::line(1, "couldn't scan game image: %s; nothing changed", g.why);
        return 0;
    }
    modkit::log::line(1, "scanned game in %.1f ms (PE timestamp %08x%s)", scan_ms, ts,
                      ts == KNOWN_STEAM_TIMESTAMP ? ", known Steam build" : ", unknown build");
    for (i = 0; i < 1000; i++) {
        bool ready = true;
        if (g.camera.ok) ready = ready && modkit::executable(g.camera.blend_call) && modkit::executable(g.camera.set_call);
        if (g.hud.ok) ready = ready && modkit::executable(g.hud.ui_sprite) && modkit::executable(g.hud.ui_fx1);
        if (ready) break;
        Sleep(10);
    }
    Sleep(500);
    bool camera_on = false;  // the buffer and crosshair go by the camera's mode
    if (!g.camera.ok)
        modkit::log::line(1, "camera: %s; field of view unchanged", g.camera.why);
    else
        camera_on = camera::install(g.camera, s);
    game_state::init(g.game_state);
    if (!g.game_state.ok) modkit::log::line(1, "game state: %s", g.game_state.why);
    if (s.hud_position == 1 && !g.game_state.ok)
        modkit::log::line(1, "game state unavailable; HUD stays top left");
    if (s.stamina) {
        if (!g.stamina.ok)
            modkit::log::line(1, "stamina: %s; stamina as the game has it", g.stamina.why);
        else if (!g.game_state.ok)
            modkit::log::line(1, "stamina: game state unavailable; stamina as the game has it");
        else
            stamina::install(g.stamina, g.skill_menu, s);
    }
    bool ui_on = false;  // the scope goes by the UI calls: they stretch its image and say when it is drawn
    if (hud::ui_calls_needed(s)) {
        if (!g.hud.ok) modkit::log::line(1, "UI: %s; HUD unchanged", g.hud.why);
        else ui_on = hud::install(g.hud, s);
    }
    if (s.fullscreen_scope) {
        if (!g.scope.ok)
            modkit::log::line(1, "scope: %s; scope as the game has it", g.scope.why);
        else if (!ui_on)
            modkit::log::line(1, "no UI calls to draw the scope by; scope as the game has it");
        else
            scope::install(g.scope, s);
    }
    if (s.hide_crosshair_when_gun_lowered) {
        if (camera_on)
            crosshair::install(g.crosshair);
        else
            modkit::log::line(1, "scope camera state unavailable; crosshair as the game has it");
    }
    if (s.grab_drain_30fps) {
        if (!g.drain.ok)
            modkit::log::line(1, "damage: %s; drains as the game has them", g.drain.why);
        else if (!g.game_state.ok || !g.game_state.time_ok)
            modkit::log::line(1, "game time: %s; drains as the game has them",
                              g.game_state.ok ? g.game_state.time_why : g.game_state.why);
        else
            drain::install(g.drain, s);
    }
    if (s.trigger_buffer_ms > 0) {
        if (!g.buffer.ok)
            modkit::log::line(1, "fire: %s; no trigger buffer", g.buffer.why);
        else if (!g.game_state.ok || !g.game_state.time_ok)
            modkit::log::line(1, "game time: %s; no trigger buffer",
                              g.game_state.ok ? g.game_state.time_why : g.game_state.why);
        else if (!camera_on)
            modkit::log::line(1, "no camera mode to tell a gun aim by; no trigger buffer");
        else
            buffer::install(g.buffer, s);
    }
    if (s.extra_base_accuracy) {
        if (!g.accuracy.ok)
            modkit::log::line(1, "accuracy: %s; accuracy as the game has it", g.accuracy.why);
        else if (!g.game_state.ok)
            modkit::log::line(1, "accuracy: game state unavailable; accuracy as the game has it");
        else
            accuracy::install(g.accuracy, g.skill_menu, s);
    }
    return 0;
}

}  // namespace tew

extern "C" __declspec(dllexport) HRESULT WINAPI DirectInput8Create(HINSTANCE inst, DWORD ver, REFIID riid,
                                                                   LPVOID *out, void *outer) {
    static tew::di8create_fn real;
    if (!real) {
        wchar_t sys[MAX_PATH], p[MAX_PATH], got[MAX_PATH];
        UINT ns = GetSystemDirectoryW(sys, MAX_PATH);
        _snwprintf(p, MAX_PATH, L"%ls\\dinput8.dll", sys);
        HMODULE m = LoadLibraryW(p);
        DWORD ng = m ? GetModuleFileNameW(m, got, MAX_PATH) : 0;
        if (m && ng > ns && _wcsnicmp(got, sys, ns) == 0 && m != tew::g_self)
            real = (tew::di8create_fn)(void *)GetProcAddress(m, "DirectInput8Create");
        if (!real) modkit::log::line(1, "system dinput8.dll not found");
    }
    if (!real) return E_FAIL;
    return real(inst, ver, riid, out, outer);
}

extern "C" BOOL WINAPI DllMain(HINSTANCE inst, DWORD reason, LPVOID) {
    if (reason == DLL_PROCESS_ATTACH) {
        tew::g_self = inst;
        DisableThreadLibraryCalls(inst);
        HANDLE t = CreateThread(nullptr, 0, tew::worker, nullptr, 0, nullptr);
        if (t) CloseHandle(t);
    }
    return TRUE;
}
