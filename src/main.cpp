// SPDX-License-Identifier: MIT

// main.cpp: the DLL's entry points, and the start-up thread that checks the game and installs each part
//
// TEW_Tweaks for The Evil Within, Steam build (EvilWithin.exe with PE timestamp 0x5566c3d1; anything else: nothing is
// changed). TEW_Tweaks.asi, loaded by Ultimate ASI Loader; or, renamed dinput8.dll, loaded by the game itself, which
// imports it: DirectInput8Create then forwards to the system's own dinput8.dll. no game files are replaced.
//
// what it changes, a file each: the camera's field of view (camera.cpp); the player HUD with the letterbox off, raised
// or moved to the bottom right (hud.cpp); the rifle scope without the game's bars (scope.cpp); the gun crosshair while
// lowered (crosshair.cpp); the stamina of the game's newer PC version, with its sprint times on the upgrade screen
// (stamina.cpp); tighter Handgun and Magnum base accuracy, with its angles on the upgrade screen (accuracy.cpp); grabs'
// health drains, paced to the 30 fps rate the game was made for (drain.cpp); the trigger buffer, which fires a press
// let go of a moment before the gun is ready (buffer.cpp). game.h holds every address and signature for this build of
// the game; settings.cpp reads TEW_Tweaks.ini.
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
    if (ts != EXPECT_TIMESTAMP) {
        modkit::log::line(1, "not the supported game version (Steam, timestamp 5566c3d1); nothing changed");
        return 0;
    }
    // wait for the DRM wrapper to decrypt the code (up to 2 minutes), then for its pages to be executable again
    int i;
    for (i = 0; i < 12000 && !code_matches(base) && !hud_code_matches(base) && !lb_code_matches(base) &&
                !stamina_code_matches(base);
         i++)
        Sleep(10);
    if (i == 12000) {
        modkit::log::line(1, "game code differs from the supported version; nothing changed");
        return 0;
    }
    for (i = 0; i < 1000 && !(modkit::executable(base + RVA_BLEND_CALL) && modkit::executable(base + RVA_SET_CALL) &&
                              modkit::executable(base + RVA_UI_SPRITE) && modkit::executable(base + RVA_UI_FX1));
         i++)
        Sleep(10);
    Sleep(500);
    bool camera_on = false;  // the buffer goes by the camera's mode
    if (!code_matches(base))
        modkit::log::line(1, "camera code differs from the supported version; field of view unchanged");
    else
        camera_on = camera::install(base, s);
    bool game_fns = game_state_code_matches(base);
    bool stamina_ok = stamina_code_matches(base);  // before the stamina call is redirected
    game_state::init(base, game_fns);
    if (s.hud_position == 1 && !game_fns)
        modkit::log::line(1, "game code differs from the supported version; HUD stays top left");
    if (s.stamina) {
        if (!stamina_ok)
            modkit::log::line(1, "stamina code differs from the supported version; stamina as the game has it");
        else
            stamina::install(base, s);
    }
    bool ui_on = false;  // the scope goes by the UI calls: they stretch its image and say when it is drawn
    if (hud::ui_calls_needed(s)) {
        if (!hud_code_matches(base)) modkit::log::line(1, "UI code differs from the supported version; HUD unchanged");
        else ui_on = hud::install(base, s);
    }
    if (s.fullscreen_scope) {
        if (!lb_code_matches(base))
            modkit::log::line(1, "letterbox code differs from the supported version; scope as the game has it");
        else if (!ui_on)
            modkit::log::line(1, "no UI calls to draw the scope by; scope as the game has it");
        else
            scope::install(base, s);
    }
    if (s.hide_crosshair_when_gun_lowered) {
        if (camera_on)
            crosshair::install(base);
        else
            modkit::log::line(1, "scope camera state unavailable; crosshair as the game has it");
    }
    if (s.grab_drain_30fps) {
        if (!drain_code_matches(base))
            modkit::log::line(1, "damage code differs from the supported version; drains as the game has them");
        else
            drain::install(base, s);
    }
    if (s.trigger_buffer_ms > 0) {
        if (!buffer_code_matches(base))
            modkit::log::line(1, "fire code differs from the supported version; no trigger buffer");
        else if (!camera_on)
            modkit::log::line(1, "no camera mode to tell a gun aim by; no trigger buffer");
        else
            buffer::install(base, s);
    }
    if (s.extra_base_accuracy) {
        if (!accuracy_code_matches(base))
            modkit::log::line(1, "accuracy code differs from the supported version; accuracy as the game has it");
        else
            accuracy::install(base, s);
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
