// SPDX-License-Identifier: MIT

// load_test.cpp: loads the built DLL as the ASI loader or the game would and checks its start-up, one function per case
//
//   load_test.exe <folder holding the DLL and TEW_Tweaks.ini> <its name: TEW_Tweaks.asi or dinput8.dll> [case ...]
//
// the ini there is expected to set fov=70, aim_fov=60, aim_distance=5 and log=1 and leave the rest out. this test is
// not the game, so the log should show those values and "not the supported game version". exit status 0 if every
// case passes.

#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <stdio.h>
#include <string.h>

static const GUID IID_IDirectInput8W_ = {0xbf798031, 0x483a, 0x4da2, {0xaa, 0x99, 0x5d, 0x64, 0xed, 0x36, 0x97, 0x00}};
typedef HRESULT(WINAPI *di8create_fn)(HINSTANCE, DWORD, REFIID, LPVOID *, void *);

static const char *g_folder, *g_name;
static bool g_case_failed;

static void check(bool ok, const char *what) {
    if (!ok) g_case_failed = true;
    printf("%s  %s\n", ok ? "ok  " : "FAIL", what);
}

static HMODULE load() {
    char path[MAX_PATH];
    snprintf(path, sizeof path, "%s\\%s", g_folder, g_name);
    return LoadLibraryA(path);
}

static void loads_by_its_name() {
    char what[2 * MAX_PATH];
    snprintf(what, sizeof what, "load %s\\%s", g_folder, g_name);
    check(load() != nullptr, what);
}

static void direct_input_reaches_the_system_dll() {
    HMODULE m = load();
    di8create_fn create = m ? (di8create_fn)(void *)GetProcAddress(m, "DirectInput8Create") : nullptr;
    void *di = nullptr;
    HRESULT hr = create ? create(GetModuleHandleA(nullptr), 0x0800, IID_IDirectInput8W_, &di, nullptr) : E_FAIL;
    char what[96];
    snprintf(what, sizeof what, "DirectInput8Create hr=%08lx interface=%p", hr, di);
    check(SUCCEEDED(hr) && di, what);
}

static void log_shows_the_settings_and_refuses_another_exe() {
    char path[MAX_PATH], log[4096] = {0};
    if (!load()) {
        check(false, "load the DLL");
        return;
    }
    Sleep(1000);
    snprintf(path, sizeof path, "%s\\TEW_Tweaks.log", g_folder);
    HANDLE f = CreateFileA(path, GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE, nullptr, OPEN_EXISTING, 0, nullptr);
    DWORD got = 0;
    if (f != INVALID_HANDLE_VALUE) ReadFile(f, log, sizeof log - 1, &got, nullptr), CloseHandle(f);
    printf("log:\n%s", log);
    bool ok = strstr(log, "fov=70.0 aim_fov=60.0 aim_distance=5.0 safe_haven_camera=closer hud toward_edge=62.0 position=top_left "
                          "fullscreen_scope=1 hide_crosshair_when_gun_lowered=1 stamina extra_base=casual_survival fixes grab_drain_30fps=1 gunplay "
                          "trigger_buffer_ms=150 extra_base_accuracy=casual_survival log=1") &&
              strstr(log, "not the supported game version");
    check(ok, "log shows the ini's values and refuses a foreign executable");
}

struct Case {
    const char *name;
    void (*fn)();
};
#define CASE(f) {#f, f}
static const Case CASES[] = {
    CASE(loads_by_its_name),
    CASE(direct_input_reaches_the_system_dll),
    CASE(log_shows_the_settings_and_refuses_another_exe),
};

int main(int argc, char **argv) {
    if (argc < 3) return 2;
    g_folder = argv[1], g_name = argv[2];
    int run = 0, failed = 0;
    for (const Case &c : CASES) {
        bool want = argc < 4;
        for (int i = 3; i < argc; i++) want = want || !strcmp(argv[i], c.name);
        if (!want) continue;
        printf("== %s\n", c.name);
        g_case_failed = false;
        c.fn();
        run++;
        if (g_case_failed) failed++, printf("== FAIL %s\n", c.name);
    }
    if (!run) {
        printf("no case named that\n");
        return 2;
    }
    printf("%d of %d cases passed\n", run - failed, run);
    return failed ? 1 : 0;
}
