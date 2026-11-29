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

static void put_call(uint8_t *base, uint32_t rva, const uint8_t *before, uint32_t target) {
    memcpy(base + rva - 8, before, 9);
    int32_t rel = (int32_t)(target - (rva + 5));
    memcpy(base + rva + 1, &rel, 4);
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
    }

    printf("%d of %d checks passed\n", g_checks - g_fail, g_checks);
    return g_fail != 0;
}
