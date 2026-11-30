// load_test.c: loads a built dinput8.dll as the game would and checks its start-up outside the game.
//
//   load_test.exe <folder holding dinput8.dll and TEW_Tweaks.ini>
//
// Expects the log to show the ini's values and "not the supported game version" (this test is not the game), and
// DirectInput8Create to reach the system's dinput8 and create an interface. Exit status 0 if every check passes.
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <stdio.h>
#include <string.h>

static const GUID IID_IDirectInput8W_ = {0xbf798031, 0x483a, 0x4da2, {0xaa, 0x99, 0x5d, 0x64, 0xed, 0x36, 0x97, 0x00}};
typedef HRESULT(WINAPI *di8create_fn)(HINSTANCE, DWORD, REFIID, LPVOID *, void *);

int main(int argc, char **argv) {
    char path[MAX_PATH], log[4096] = {0};
    int fail = 0;
    if (argc < 2) return 2;
    snprintf(path, sizeof path, "%s\\dinput8.dll", argv[1]);
    HMODULE m = LoadLibraryA(path);
    printf("%s  load %s\n", m ? "ok  " : "FAIL", path);
    if (!m) return 1;
    di8create_fn create = (di8create_fn)(void *)GetProcAddress(m, "DirectInput8Create");
    void *di = NULL;
    HRESULT hr = create ? create(GetModuleHandleA(NULL), 0x0800, &IID_IDirectInput8W_, &di, NULL) : E_FAIL;
    printf("%s  DirectInput8Create hr=%08lx interface=%p\n", SUCCEEDED(hr) && di ? "ok  " : "FAIL", hr, di);
    fail |= !(SUCCEEDED(hr) && di);
    Sleep(1000);
    snprintf(path, sizeof path, "%s\\TEW_Tweaks.log", argv[1]);
    HANDLE f = CreateFileA(path, GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE, NULL, OPEN_EXISTING, 0, NULL);
    DWORD got = 0;
    if (f != INVALID_HANDLE_VALUE) ReadFile(f, log, sizeof log - 1, &got, NULL), CloseHandle(f);
    printf("log:\n%s", log);
    int ok = strstr(log, "fov=70.0 aim_fov=60.0 aim_distance=5.0 hud raise=62.0 position=top_left fullscreen_scope=1 stamina extra_base=casual_survival log=1") && strstr(log, "not the supported game version");
    printf("%s  log shows the ini's values and refuses a foreign executable\n", ok ? "ok  " : "FAIL");
    fail |= !ok;
    return fail;
}
