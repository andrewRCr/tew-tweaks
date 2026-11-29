// tew_tweaks.c: TEW_Tweaks for The Evil Within, Steam build (EvilWithin.exe with PE timestamp
// 0x5566c3d1; anything else: nothing is changed). Loaded as dinput8.dll, which the game imports;
// DirectInput8Create forwards to the system's own dinput8.dll. No game files are replaced.
//
// Camera field of view. The game's third-person camera (idPlayerView) runs in modes named in the level's camera
// settings (a playerViewPref decl): "idle", "run_forward", "sneak_idle", "shotgun_aim" (the handgun's aim, and the
// general gun aim) and so on. Each mode has its own horizontal field of view ("viewingAngle"), camera distance,
// height, side offset and blend time. On a mode change the game looks the new mode up by name, copies its entry to
// the stack and hands the copy to one of two idPlayerView functions: one blends every camera value toward the
// entry's over the mode's blend time (the usual path), the other sets them at once. Each has exactly one caller.
// Both calls are redirected here. The entry is copied again, its field of view (and, for an aim, its distance) is
// changed, and the game's function runs on the changed copy. The level's settings are never written, and the game's
// own blend carries the change smoothly into and out of aiming.
//
// In the unmodded game the standard view is 65 degrees horizontally and the gun aim 48, with the aim camera 10 units
// from the character; at 16:9 that is 39.6 and 28.2 degrees vertically (measured in game 2026-11-28).
//
// The executable's code is encrypted on disk and decrypted by Steam's DRM wrapper as the game starts, after this DLL
// has loaded, so a worker thread waits for the expected code to appear before changing anything.
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <stdarg.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <wchar.h>

#define VERSION "0.2"
#define EXPECT_TIMESTAMP 0x5566c3d1u

#define RVA_BLEND 0x9125a0u       // idPlayerView: blend toward a mode entry (this, entry)
#define RVA_SET 0x912700u         // idPlayerView: set a mode entry at once (this, entry)
#define RVA_BLEND_CALL 0x9131a5u  // the blend's one call, in the mode change
#define RVA_SET_CALL 0x911f06u    // the set's one call

// Mode entry (idDeclPlayerViewPref::Detail, 0x60 bytes): +0x00 usageName (idStr: +0x00 length, +0x08 text),
// +0x28 viewingAngle (horizontal degrees), +0x2c height, +0x30 slide, +0x34 distance, +0x4c blend time (ms).
#define ENTRY_SIZE 0x60
#define ENTRY_FOV 0x28
#define ENTRY_DISTANCE 0x34

#define STANDARD_FOV 65.0f        // the unmodded standard view
#define AIM_FOV 48.0f             // the unmodded gun aim
#define SCOPE_BELOW 25.0f         // narrower modes are scopes, left alone
#define MAX_FOV 150.0f

static const uint8_t SIG_BLEND[] = {0x48, 0x89, 0x5c, 0x24, 0x08, 0x48, 0x89, 0x74, 0x24, 0x10, 0x57,
                                    0x48, 0x83, 0xec, 0x40, 0x8b, 0x5a, 0x54, 0xf3, 0x0f, 0x10, 0x52,
                                    0x28, 0x48, 0x8b, 0xf9, 0x48, 0x81, 0xc1, 0x10, 0x03, 0x00, 0x00};
static const uint8_t SIG_SET[] = {0x48, 0x89, 0x5c, 0x24, 0x08, 0x48, 0x89, 0x74, 0x24, 0x10, 0x57, 0x48,
                                  0x83, 0xec, 0x40, 0x8b, 0x81, 0x1c, 0x03, 0x00, 0x00, 0x48, 0x8b, 0xf1,
                                  0x0f, 0x29, 0x74, 0x24, 0x30, 0xf3, 0x0f, 0x10, 0x72, 0x28};
// Each call with the 8 bytes before it (lea rdx, entry; mov rcx, rdi).
static const uint8_t SIG_BLEND_CALL[] = {0x48, 0x8d, 0x54, 0x24, 0x30, 0x48, 0x8b, 0xcf, 0xe8};
static const uint8_t SIG_SET_CALL[] = {0x00, 0x48, 0x8d, 0x55, 0x87, 0x48, 0x8b, 0xcf, 0xe8};

typedef void (*entry_fn)(void *view, const void *entry);
typedef HRESULT(WINAPI *di8create_fn)(HINSTANCE, DWORD, REFIID, LPVOID *, void *);

static HMODULE g_self;
static HANDLE g_log = INVALID_HANDLE_VALUE;
static CRITICAL_SECTION g_cs;
static int g_loglevel = 1;
static LONG g_lines;
static ULONGLONG g_t0;
static float g_fov = 78.0f, g_aim_fov = 68.0f, g_aim_distance = 25.0f;
static entry_fn o_blend, o_set;

// Modes already logged (level 1 logs each mode the first time it is used).
static char g_seen[256][48];
static int g_nseen;

static void log_line(int level, const char *fmt, ...) {
    char buf[1024];
    va_list ap;
    if (level > g_loglevel || g_log == INVALID_HANDLE_VALUE || InterlockedIncrement(&g_lines) > 20000) return;
    int n = snprintf(buf, sizeof buf, "%9llu ", (unsigned long long)(GetTickCount64() - g_t0));
    va_start(ap, fmt);
    n += vsnprintf(buf + n, sizeof buf - n - 2, fmt, ap);
    va_end(ap);
    if (n > (int)sizeof buf - 2) n = sizeof buf - 2;
    buf[n++] = '\n';
    DWORD w;
    EnterCriticalSection(&g_cs);
    WriteFile(g_log, buf, (DWORD)n, &w, NULL);
    LeaveCriticalSection(&g_cs);
}

static int rd(const void *addr, void *out, size_t n) {
    SIZE_T got = 0;
    memset(out, 0, n);
    if ((uintptr_t)addr < 0x10000) return 0;
    return ReadProcessMemory(GetCurrentProcess(), addr, out, n, &got) && got == n;
}

// The mode's name, lower-cased, from the entry's idStr; "?" if it can't be read.
static void entry_name(const uint8_t *entry, char *out, size_t size) {
    int32_t len;
    const char *text;
    memcpy(&len, entry, 4);
    memcpy(&text, entry + 8, 8);
    if (len <= 0 || (size_t)len >= size || !rd(text, out, (size_t)len)) {
        snprintf(out, size, "?");
        return;
    }
    out[len] = 0;
    for (char *c = out; *c; c++)
        if (*c >= 'A' && *c <= 'Z') *c = (char)(*c - 'A' + 'a');
}

static void log_mode(const char *name, const char *kind, float fov0, float fov1, float d0, float d1) {
    if (g_loglevel < 1) return;
    EnterCriticalSection(&g_cs);
    for (int i = 0; i < g_nseen; i++)
        if (!strcmp(g_seen[i], name)) {
            LeaveCriticalSection(&g_cs);
            return;
        }
    if (g_nseen < 256) snprintf(g_seen[g_nseen++], sizeof g_seen[0], "%s", name);
    LeaveCriticalSection(&g_cs);
    if (d0 != d1)
        log_line(1, "mode %s (%s): fov %.1f -> %.1f, distance %.1f -> %.1f", name, kind, fov0, fov1, d0, d1);
    else
        log_line(1, "mode %s (%s): fov %.1f -> %.1f", name, kind, fov0, fov1);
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

// Copy a mode entry and change its field of view and, for an aim, its distance. Every mode moves in proportion with
// its anchor: the standard view for views, the gun aim for aims. None ends up wider than the standard view (or the
// gun aim, if that is set wider) unless the game already sets it wider: at the defaults sneaking (75 unmodded) and
// stairs (70) come to 78 with walking, ladders keep 80, and a melee or launcher aim of 60 stops at 78, not 85.
static void adjust(const uint8_t *in, uint8_t *out) {
    char name[48];
    float fov, dist;
    memcpy(out, in, ENTRY_SIZE);
    memcpy(&fov, in + ENTRY_FOV, 4);
    memcpy(&dist, in + ENTRY_DISTANCE, 4);
    entry_name(in, name, sizeof name);
    float nfov = fov, ndist = dist;
    const char *kind;
    if (!(fov >= SCOPE_BELOW)) {
        kind = "scope, unchanged";
    } else if (strstr(name, "aim") && fov < STANDARD_FOV) {
        kind = "aim";
        if (g_aim_fov > 0) {
            float cap = g_fov > 0 ? g_fov : STANDARD_FOV;
            if (g_aim_fov > cap) cap = g_aim_fov;
            nfov = scaled(fov, g_aim_fov / AIM_FOV, cap);
        }
        if (g_aim_distance != 0) {
            ndist = dist + g_aim_distance;
            if (ndist < 0.0f) ndist = 0.0f;
        }
    } else {
        kind = "view";
        if (g_fov > 0) nfov = scaled(fov, g_fov / STANDARD_FOV, g_fov);
    }
    memcpy(out + ENTRY_FOV, &nfov, 4);
    memcpy(out + ENTRY_DISTANCE, &ndist, 4);
    log_mode(name, kind, fov, nfov, dist, ndist);
}

static void h_blend(void *view, const void *entry) {
    uint64_t copy[ENTRY_SIZE / 8];
    adjust(entry, (uint8_t *)copy);
    o_blend(view, copy);
}

static void h_set(void *view, const void *entry) {
    uint64_t copy[ENTRY_SIZE / 8];
    adjust(entry, (uint8_t *)copy);
    o_set(view, copy);
}

// Point one rel32 call at fn, through a 14-byte absolute jump placed within the call's reach.
static int redirect_call(uint8_t *call, void *fn) {
    uint8_t *stub = NULL;
    uint64_t start = ((uint64_t)call + 0x2000000ull) & ~0xffffull;
    for (uint64_t a = start; a < (uint64_t)call + 0x70000000ull && !stub; a += 0x10000)
        stub = VirtualAlloc((void *)a, 0x1000, MEM_RESERVE | MEM_COMMIT, PAGE_EXECUTE_READWRITE);
    if (!stub) return 0;
    int64_t rel = (int64_t)(stub - (call + 5));
    if (rel > 0x7fffffffLL || rel < -0x80000000LL) return 0;
    uint64_t target = (uint64_t)fn;
    stub[0] = 0xff, stub[1] = 0x25;
    memset(stub + 2, 0, 4);
    memcpy(stub + 6, &target, 8);
    FlushInstructionCache(GetCurrentProcess(), stub, 14);
    DWORD old;
    if (!VirtualProtect(call, 5, PAGE_EXECUTE_READWRITE, &old)) return 0;
    int32_t r32 = (int32_t)rel;
    memcpy(call + 1, &r32, 4);
    VirtualProtect(call, 5, old, &old);
    FlushInstructionCache(GetCurrentProcess(), call, 5);
    return 1;
}

// The expected code at both functions and both calls, each call aimed at its function.
static int code_matches(uint8_t *base) {
    uint8_t b[64];
    int32_t rel;
    if (!rd(base + RVA_BLEND, b, sizeof SIG_BLEND) || memcmp(b, SIG_BLEND, sizeof SIG_BLEND)) return 0;
    if (!rd(base + RVA_SET, b, sizeof SIG_SET) || memcmp(b, SIG_SET, sizeof SIG_SET)) return 0;
    if (!rd(base + RVA_BLEND_CALL - 8, b, 13) || memcmp(b, SIG_BLEND_CALL, 9)) return 0;
    memcpy(&rel, b + 9, 4);
    if (RVA_BLEND_CALL + 5 + rel != RVA_BLEND) return 0;
    if (!rd(base + RVA_SET_CALL - 8, b, 13) || memcmp(b, SIG_SET_CALL, 9)) return 0;
    memcpy(&rel, b + 9, 4);
    if (RVA_SET_CALL + 5 + rel != RVA_SET) return 0;
    return 1;
}

static int executable(void *p) {
    MEMORY_BASIC_INFORMATION mbi;
    if (!VirtualQuery(p, &mbi, sizeof mbi)) return 0;
    return (mbi.Protect & (PAGE_EXECUTE | PAGE_EXECUTE_READ | PAGE_EXECUTE_READWRITE | PAGE_EXECUTE_WRITECOPY)) != 0;
}

static float ini_float(const wchar_t *sec, const wchar_t *key, float def, const wchar_t *path) {
    wchar_t buf[64], *end;
    GetPrivateProfileStringW(sec, key, L"", buf, 64, path);
    float v = wcstof(buf, &end);
    return end == buf ? def : v;
}

static DWORD WINAPI worker(LPVOID unused) {
    (void)unused;
    wchar_t dir[MAX_PATH], path[MAX_PATH];
    DWORD n = GetModuleFileNameW(g_self, dir, MAX_PATH);
    while (n && dir[n - 1] != L'\\' && dir[n - 1] != L'/') n--;
    dir[n] = 0;
    _snwprintf(path, MAX_PATH, L"%lsTEW_Tweaks.ini", dir);
    g_fov = ini_float(L"fov", L"fov", g_fov, path);
    g_aim_fov = ini_float(L"fov", L"aim_fov", g_aim_fov, path);
    g_aim_distance = ini_float(L"fov", L"aim_distance", g_aim_distance, path);
    g_loglevel = GetPrivateProfileIntW(L"main", L"log", 1, path);
    if (g_loglevel > 0) {
        _snwprintf(path, MAX_PATH, L"%lsTEW_Tweaks.log", dir);
        g_log = CreateFileW(path, GENERIC_WRITE, FILE_SHARE_READ, NULL, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, NULL);
    }
    g_t0 = GetTickCount64();
    uint8_t *base = (uint8_t *)GetModuleHandleW(NULL);
    uint32_t ts = *(uint32_t *)(base + *(uint32_t *)(base + 0x3c) + 8);
    log_line(1, "TEW_Tweaks %s: game timestamp %08x, fov=%.1f aim_fov=%.1f aim_distance=%.1f log=%d", VERSION,
             ts, g_fov, g_aim_fov, g_aim_distance, g_loglevel);
    if (ts != EXPECT_TIMESTAMP) {
        log_line(1, "not the supported game version (Steam, timestamp 5566c3d1); nothing changed");
        return 0;
    }
    // Wait for the DRM wrapper to decrypt the code (up to 2 minutes), then for its pages to be executable again.
    int i;
    for (i = 0; i < 12000 && !code_matches(base); i++) Sleep(10);
    if (i == 12000) {
        log_line(1, "game code differs from the supported version; nothing changed");
        return 0;
    }
    for (i = 0; i < 1000 && !(executable(base + RVA_BLEND_CALL) && executable(base + RVA_SET_CALL)); i++) Sleep(10);
    Sleep(500);
    if (!code_matches(base)) {
        log_line(1, "game code changed while starting; nothing changed");
        return 0;
    }
    o_blend = (entry_fn)(void *)(base + RVA_BLEND);
    o_set = (entry_fn)(void *)(base + RVA_SET);
    int ok = redirect_call(base + RVA_BLEND_CALL, (void *)h_blend);
    ok = ok && redirect_call(base + RVA_SET_CALL, (void *)h_set);
    log_line(1, ok ? "camera field of view on" : "couldn't redirect the camera calls; field of view unchanged");
    return 0;
}

__declspec(dllexport) HRESULT WINAPI DirectInput8Create(HINSTANCE inst, DWORD ver, REFIID riid, LPVOID *out,
                                                        void *outer) {
    static di8create_fn real;
    if (!real) {
        wchar_t sys[MAX_PATH], p[MAX_PATH], got[MAX_PATH];
        UINT ns = GetSystemDirectoryW(sys, MAX_PATH);
        _snwprintf(p, MAX_PATH, L"%ls\\dinput8.dll", sys);
        HMODULE m = LoadLibraryW(p);
        DWORD ng = m ? GetModuleFileNameW(m, got, MAX_PATH) : 0;
        if (m && ng > ns && _wcsnicmp(got, sys, ns) == 0 && m != g_self)
            real = (di8create_fn)(void *)GetProcAddress(m, "DirectInput8Create");
        if (!real) log_line(1, "system dinput8.dll not found");
    }
    if (!real) return E_FAIL;
    return real(inst, ver, riid, out, outer);
}

BOOL WINAPI DllMain(HINSTANCE inst, DWORD reason, LPVOID reserved) {
    (void)reserved;
    if (reason == DLL_PROCESS_ATTACH) {
        g_self = inst;
        DisableThreadLibraryCalls(inst);
        InitializeCriticalSection(&g_cs);
        HANDLE t = CreateThread(NULL, 0, worker, NULL, 0, NULL);
        if (t) CloseHandle(t);
    }
    return TRUE;
}
