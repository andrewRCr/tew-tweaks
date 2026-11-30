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
// Player HUD (see "Player HUD" below): with the letterbox off, the top-left HUD is moved up. Rifle scope (see
// h_lbforce and scope_fill): with the letterbox off, the bars the game forces on in the scope are left off and the
// scope's image is stretched to fill the screen.
//
// Stamina (see "Stamina" below): the stamina of the game's newer PC version, which adds 2 s to every level of the
// stamina upgrade table on Casual and Survival.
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

#define VERSION "0.5"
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
// Set while the camera is in a scope mode, with the time a scope mode last came through adjust() (which runs on a
// change of mode, not every frame): the game forces its letterbox bars on there even with the letterbox off (see
// h_lbforce).
static volatile int g_scoped;
static volatile ULONGLONG g_scoped_at;
static volatile LONG g_adjust_calls;  // per 10 s at log=2, beside the UI counts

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
    int scoped = 0;
    if (!(fov >= SCOPE_BELOW)) {
        kind = "scope, unchanged";
        scoped = 1;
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
    if (scoped) g_scoped_at = GetTickCount64();
    if (g_scoped != scoped) log_line(2, "camera %s scope (%s)", scoped ? "into" : "out of", name);
    g_scoped = scoped;
    InterlockedIncrement(&g_adjust_calls);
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

// Player HUD. Every piece of UI is laid out in a 1280x720 frame and placed on screen by one function,
// tngUI::uiAlignCalculator::Calc (this, flags, in xy, out {x, y, scale x, scale y}), which anchors it to an edge or
// the centre: x flags 0x1 centre, 0x2 left, 0x4 right; y flags 0x10 centre, 0x20 top, 0x40 bottom. The UI was laid
// out for the letterbox, so with it off the top-left HUD (health, stamina, matches, ammo) sits a bar's height lower
// than it would against the screen's top. Calc has four callers that matter: idSWF's sprite render, which anchors a
// sprite named "..._topLeft" and so on, and three in tngUIEffect, which use the effect's own alignment. Each call is
// redirected through a stub that also passes the element (the sprite record or the effect, kept in a callee-saved
// register at each site), and when the letterbox is off the HUD's elements anchored exactly top-left are raised.
//
// Calc keeps every position in the same 1280x720 layout whatever the anchor: left and top place it at in * scale less
// the safe margin, right and bottom at the screen's width or height less (1280 or 720 - in) * scale plus the margin,
// so an anchor only says which edge takes up any extra width or height. The HUD can therefore be moved to the bottom
// right as one block, keeping its arrangement: its pieces are shifted by the same layout amount and anchored bottom
// right, so it sits as far from the bottom and right edges as the game puts it from the top and left.
#define RVA_CALC 0xa1710u          // uiAlignCalculator::Calc
#define RVA_UI_SPRITE 0x373524u    // in idSWF's sprite render; record in rsi (+0x38 idSWFSpriteInstance*)
#define RVA_UI_FX1 0x8e6b0bu       // in tngUIEffect; effect in r14
#define RVA_UI_FX2 0x8e7a25u       // effect in rdi
#define RVA_UI_FX3 0x8e83f8u       // effect in rbx
#define RVA_LETTERBOX 0x2820b48u   // r_letterBoxMode's integer value (0 = off)
#define LETTERBOX_ASPECT 2.5f      // r_forceAspectRatio while the letterbox is on

static const uint8_t SIG_CALC[] = {0x49, 0x8b, 0x00, 0x49, 0x89, 0x01, 0xf3, 0x0f, 0x10,
                                   0x41, 0x08, 0xf3, 0x0f, 0x11, 0x44, 0x24, 0x08};
// Each call with the 12 bytes before it.
static const uint8_t SIG_UI_SPRITE[] = {0x40, 0x4c, 0x8d, 0x45, 0xb8, 0x48, 0x8b, 0x0d, 0x9c, 0x37, 0x8b, 0x01, 0xe8};
static const uint8_t SIG_UI_FX1[] = {0x80, 0x3f, 0xf3, 0x0f, 0x11, 0x45, 0xc7, 0xf3, 0x0f, 0x11, 0x4d, 0xcb, 0xe8};
static const uint8_t SIG_UI_FX2[] = {0x00, 0x00, 0x80, 0x3f, 0xc7, 0x44, 0x24, 0x3c, 0x00, 0x00, 0x80, 0x3f, 0xe8};
static const uint8_t SIG_UI_FX3[] = {0x00, 0x00, 0x80, 0x3f, 0xc7, 0x44, 0x24, 0x2c, 0x00, 0x00, 0x80, 0x3f, 0xe8};

typedef void (*calc_fn)(void *calc, uint32_t flags, const float *in, float *out);
static calc_fn o_calc;
static const volatile int *g_letterbox;
static float g_hud_raise = 62.0f;  // in the 1280x720 layout's units
static int g_hud_corner;           // ini [hud] position: 0 top_left (where the game puts it), 1 bottom_right
// The HUD's block as the game places it, in layout units: its left edge, its top before any raise, its width and its
// height to the health gauge's end (measured in game 2026-11-29 at 3840x2160 with the letterbox off, from the match
// icon's flame to the health gauge's end and the weapon's ammo count; the stamina gauge shows below it while
// sprinting, and the health gauge grows with upgrades inside the same circle).
#define HUD_BLOCK_X 65.8f
#define HUD_BLOCK_Y 111.33f
#define HUD_BLOCK_W 115.67f
#define HUD_BLOCK_H 121.67f
#define INVENTORY_SWF "swf/inventory/inventory.swf"
#define INVENTORY_COUNTS "_bottomRight"  // the inventory's key and gel counts, on the right
#define SUBTITLE_SWF "swf/subtitles/subtitle_"
#define PROMPT "_bottomRight"  // the subtitles' bottom-right prompt (the rifle scope's zoom)
// In layout units: the HUD's shift to the bottom right, with the game's top-left margins and then, set by eye in game
// (2026-11-29), HUD_NUDGE further from the right edge and nearer the bottom; the inventory's counts moved up clear of
// it; the prompt moved down clear of it.
#define HUD_NUDGE 8.0f
#define HUD_DX (1280.0f - 2 * HUD_BLOCK_X - HUD_BLOCK_W - HUD_NUDGE)
#define HUD_DY (720.0f - 2 * HUD_BLOCK_Y - HUD_BLOCK_H + HUD_NUDGE)
#define COUNTS_UP 46.0f
#define PROMPT_DOWN 30.0f
#define RVA_LB_FORCE 0x20ff10u
#define RVA_LB_FORCE_CALL 0x20fdd1u
#define SCOPE_WINDOW_MS 1000
#define SCOPE_DRAWN_MS 100
#define SCOPE_START_MS 250
static const uint8_t SIG_LB_FORCE[] = {0x40, 0x53, 0x57, 0x41, 0x55, 0x41, 0x56, 0x41,
                                       0x57, 0x48, 0x83, 0xec, 0x30, 0x83, 0x3d};
static const uint8_t SIG_LB_FORCE_CALL[] = {0x48, 0x8b, 0xd9, 0x0f, 0x28, 0xf1, 0xe8};
typedef void (*lbforce_fn)(uint8_t *ctl, float now);
static lbforce_fn o_lbforce;
static int g_fullscreen_scope = 1;      // ini [hud] fullscreen_scope: 0 keeps the game's bars in the scope
static volatile int g_scope_bars_off;    // the hook is in
static volatile uint8_t *g_lb_ctl;       // the forced letterbox's controller, once h_lbforce has seen it
// The scope image is drawn for the letterboxed frame and stops where the bars were. The game has its own stretch for
// UI drawn with the letterbox off: a decl flag (tngDeclParticle +0xc1 bit 1, which it sets only for `_2d/damage...`)
// makes the particle code (at RVA 0x1548a3) scale its height by 1.40625 (RVA 0x14b6658, 720 / 512: the screen
// over the space between 16:9's bars) while no bars are drawn. The mod sets that flag on the scope's decl and the
// same scale on the width (the effect's render model +0x114; the model's x, y, z scale is at +0x110), so the circle
// stays round and fills the screen's height.
// Its pieces grow from where they sit, which for most is the layout's centre (640, 360); the side fills sit at
// fixed points beside the circle (x 362 and 918), so they are moved out by the same factor while it is stretched
// (tngParticleStage +0 -> tngPrt_t +0x60 -> tngPrtUi_t +0: positions 1-3, x and y as shorts).
#define SCOPE_DECL "_2d/sighting/sniper"
#define SCOPE_STRETCH 1.40625f
#define SCOPE_STAGES 16
static void *volatile g_scope_decl;
static volatile ULONGLONG g_scope_drawn_at;  // the scope's image was last placed
static ULONGLONG g_lb_began;                 // the game last began forcing the bars
static int16_t *g_scope_pos[SCOPE_STAGES], g_scope_pos0[SCOPE_STAGES][6];
static int g_scope_nkeys[SCOPE_STAGES], g_scope_npos;
static void *g_scope_stage_list;
static void *volatile g_last_element;  // for the tests
static volatile LONG g_ui_calls[4];
static ULONGLONG g_ui_count_t0;
static volatile int g_last_kind;

void hud_stub_sprite(void);
void hud_stub_fx1(void);
void hud_stub_fx2(void);
void hud_stub_fx3(void);
// Each stub: hud_calc(calc, flags, in, out, element, kind, frame), with Calc's own four arguments untouched; frame
// is the caller's rbp (the sprite render's frame pointer, used to find the SWF being drawn).
#define HUD_STUB(name, reg, kind)                                                                                    \
    ".globl " #name "\n.def " #name "; .scl 2; .type 32; .endef\n.seh_proc " #name "\n" #name ":\n"                 \
    "  subq $0x38, %rsp\n  .seh_stackalloc 0x38\n  .seh_endprologue\n  movq %" #reg ", 0x20(%rsp)\n"               \
    "  movl $" #kind ", 0x28(%rsp)\n  movq %rbp, 0x30(%rsp)\n  call hud_calc\n  addq $0x38, %rsp\n  ret\n"       \
    ".seh_endproc\n"
__asm__(".text\n" HUD_STUB(hud_stub_sprite, rsi, 0) HUD_STUB(hud_stub_fx1, r14, 1) HUD_STUB(hud_stub_fx2, rdi, 2)
            HUD_STUB(hud_stub_fx3, rbx, 3));

// One letterbox bar's height in Calc's output units (the layout window is +0 width, +4 height).
static float letterbox_bar(const float *calc) {
    float bar = (calc[1] - calc[0] / LETTERBOX_ASPECT) * 0.5f;
    return bar > 0.0f ? bar : 0.0f;
}

// Read a NUL-terminated name from game memory, safely; "?" if it can't be read.
static void read_name(const void *p, char *out, size_t size) {
    size_t n = 0;
    char chunk[16];
    out[0] = 0;
    while (p && n + 1 < size && rd((const char *)p + n, chunk, sizeof chunk)) {
        for (size_t i = 0; i < sizeof chunk && n + 1 < size; i++) {
            if (!chunk[i]) {
                out[n] = 0;
                return;
            }
            out[n++] = (chunk[i] >= 0x20 && chunk[i] < 0x7f) ? chunk[i] : '?';
        }
    }
    out[n] = 0;
    if (!n) snprintf(out, size, "?");
}

// The sprite render (RVA 0x372980) keeps its idSWF* (this) at [rbp + 0x4890], and an idSWF starts with a pointer to
// its file name. Checked by RENDER_PROLOGUE.
#define RVA_UI_RENDER 0x372980u
#define RENDER_THIS 0x4890
static const uint8_t SIG_UI_RENDER[] = {0x4c, 0x89, 0x4c, 0x24, 0x20, 0x4c, 0x89, 0x44, 0x24, 0x18, 0x48,
                                        0x89, 0x54, 0x24, 0x10, 0x48, 0x89, 0x4c, 0x24, 0x08, 0x55, 0x53,
                                        0x56, 0x57, 0x48, 0x8d, 0xac, 0x24, 0x98, 0xb7, 0xff, 0xff};

static void swf_name(void *frame, char *out, size_t size) {
    void *swf = NULL, *name = NULL;
    if (frame && rd((char *)frame + RENDER_THIS, &swf, 8) && rd(swf, &name, 8)) read_name(name, out, size);
    else snprintf(out, size, "?");
}

// The player HUD's SWF, the health and stamina bars: "swf/life_gauge/life_gauge.swf" (measured in game 2026-11-29).
// Other SWFs anchor sprites top-left too (the pause menu's title and chapter name, the loading screen) and stay put.
static int is_hud_swf(const char *name) {
    static const char want[] = "life_gauge";
    for (const char *c = name; *c; c++) {
        size_t i = 0;
        while (want[i] && c[i] && (c[i] >= 'A' && c[i] <= 'Z' ? c[i] + 32 : c[i]) == want[i]) i++;
        if (!want[i]) return 1;
    }
    return 0;
}

static void element_name(void *element, int kind, char *out, size_t size) {
    void *p = NULL, *q = NULL;
    if (kind == 0) {  // sprite record -> idSWFSpriteInstance -> name text
        if (rd((char *)element + 0x38, &p, 8) && rd((char *)p + 0x60, &q, 8)) read_name(q, out, size);
        else snprintf(out, size, "?");
    } else {  // effect -> its tngDeclParticle -> idResource name
        if (rd((char *)element + 0x80, &p, 8) && rd((char *)p + 8, &q, 8)) read_name(q, out, size);
        else snprintf(out, size, "?");
    }
}

// Log the layout once per window size and letterbox state, and each element (or, at log level 1, each raised
// element) the first time it is placed.
static uint64_t g_ui_seen[4096];
static void note_ui(const float *c, uint32_t flags, const float *in, const float *out, void *element, int kind,
                    void *frame, int letterbox, float raise, int moved) {
    static float lw = -1, lh = -1;
    static int llb = -2;
    if (c[0] != lw || c[1] != lh || letterbox != llb) {
        EnterCriticalSection(&g_cs);
        lw = c[0], lh = c[1], llb = letterbox;
        LeaveCriticalSection(&g_cs);
        log_line(1, "ui layout %.0fx%.0f scale %.3f safe %.1f,%.1f centre %.1f,%.1f letterbox %d bar %.1f", c[0],
                 c[1], c[2], c[3], c[4], c[5], c[6], letterbox, letterbox_bar(c));
    }
    if (!(g_loglevel >= 2 || raise != 0.0f || moved)) return;
    uint64_t key = ((uint64_t)(uintptr_t)element << 4) ^ ((uint64_t)flags << 48) ^ (uint64_t)kind ^ (raise != 0.0f) ^
                   ((uint64_t)moved << 1);
    if (!key) key = 1;
    uint64_t h = (key * 0x9e3779b97f4a7c15ull) >> 52;
    EnterCriticalSection(&g_cs);
    for (int i = 0; i < 64; i++, h = (h + 1) & 4095) {
        if (g_ui_seen[h] == key) {
            LeaveCriticalSection(&g_cs);
            return;
        }
        if (!g_ui_seen[h]) {
            g_ui_seen[h] = key;
            break;
        }
    }
    LeaveCriticalSection(&g_cs);
    char name[96], file[96] = "";
    element_name(element, kind, name, sizeof name);
    if (kind == 0) swf_name(frame, file, sizeof file);
    log_line(1, "ui %s%.0d %s%s%s align %#x at %.1f,%.1f -> %.1f,%.1f%s", kind ? "effect" : "sprite", kind, file,
             kind ? "" : " ", name, flags, in[0], in[1], out[0], out[1] + raise,
             moved == 1   ? " (moved to the bottom right)"
             : moved == 2 ? " (moved up for the HUD)"
             : moved == 3 ? " (moved down for the HUD)"
             : raise != 0 ? " (raised)"
                          : "");
}

// The scope decl's stage positions, and the game's values to put back.
static void scope_find_positions(uint8_t *decl) {
    uint8_t **stages = NULL;
    int n = 0;
    g_scope_npos = 0;
    if (!rd(decl + 104, &stages, 8) || !rd(decl + 112, &n, 4) || n < 0) return;
    g_scope_stage_list = stages;
    for (int i = 0; i < n && i < SCOPE_STAGES; i++) {
        uint8_t *stage = NULL, *prt = NULL, *ui = NULL, use[2];
        if (!rd(stages + i, &stage, 8) || !rd(stage, &prt, 8) || !rd(prt + 0x60, &ui, 8) || !ui) continue;
        if (!rd(ui, g_scope_pos0[g_scope_npos], 12) || !rd(ui + 14, use, 2)) continue;
        g_scope_nkeys[g_scope_npos] = use[1] ? 3 : use[0] ? 2 : 1;  // useKey2, useKey3
        g_scope_pos[g_scope_npos++] = (int16_t *)ui;
    }
}

// Each stage at the layout's centre plus its offset times k (1 puts back the game's).
static void scope_place_stages(float k) {
    for (int i = 0; i < g_scope_npos; i++)
        for (int j = 0; j < 2 * g_scope_nkeys[i]; j++) {
            float c = j & 1 ? 360.0f : 640.0f, v = c + (g_scope_pos0[i][j] - c) * k;
            g_scope_pos[i][j] = (int16_t)(v < 0 ? v - 0.5f : v + 0.5f);
        }
}

// On the scope's effect, each time it is placed: the stretch flag on its decl (once); then, while the letterbox is
// off and no bars are drawn (when the game's own height stretch applies), the same scale on its render model's
// width and its stage positions, else the game's.
static void scope_fill(uint8_t *effect, int letterbox) {
    uint8_t *decl = NULL, *model = NULL;
    if (!rd(effect + 0x80, &decl, 8) || !decl) return;
    void *list = NULL;
    rd(decl + 104, &list, 8);
    // A decl not seen before, or one loaded again in its place (its flag clear, or a new stage list).
    if (decl != g_scope_decl || !(decl[0xc1] & 2) || list != g_scope_stage_list) {
        char name[48];
        element_name(effect, 1, name, sizeof name);
        if (strcmp(name, SCOPE_DECL)) return;
        decl[0xc1] |= 2;
        scope_find_positions(decl);
        g_scope_decl = decl;
        log_line(1, "scope image stretched to the screen's height (%d stages)", g_scope_npos);
    }
    g_scope_drawn_at = GetTickCount64();
    float k = letterbox == 0 && g_lb_ctl && g_lb_ctl[0] == 0 ? SCOPE_STRETCH : 1.0f;
    scope_place_stages(k);
    if (!rd(effect + 0x88, &model, 8) || !model) return;
    memcpy(model + 0x114, &k, 4);
}

static int main_story(void);

// With the letterbox off, an element anchored exactly top-left (the life gauge's sprites, and effects) moves up by
// g_hud_raise layout units. The HUD sits at fixed layout positions chosen for 16:9 with the bars (a bar is 104 units
// there), so the amount is fixed in the layout, scaled to the screen like everything else. With position=bottom_right,
// in the main story, the same elements are shifted to the bottom right and anchored there, the raise then moving them
// down, and the inventory's key and gel counts move up out of their way.
__attribute__((used)) void hud_calc(void *calc, uint32_t flags, const float *in, float *out, void *element, int kind,
                                    void *frame) {
    o_calc(calc, flags, in, out);
    g_last_element = element, g_last_kind = kind;
    if (g_loglevel >= 2) {  // calls per site, every 10 s: shows whether each part of the HUD is placed every frame
        InterlockedIncrement(&g_ui_calls[kind & 3]);
        ULONGLONG now = GetTickCount64();
        if (now - g_ui_count_t0 >= 10000) {
            if (g_ui_count_t0)
                log_line(2, "ui calls in %llu ms: sprite %ld, effect1 %ld, effect2 %ld, effect3 %ld, camera %ld%s",
                         (unsigned long long)(now - g_ui_count_t0), InterlockedExchange(&g_ui_calls[0], 0),
                         InterlockedExchange(&g_ui_calls[1], 0), InterlockedExchange(&g_ui_calls[2], 0),
                         InterlockedExchange(&g_ui_calls[3], 0), InterlockedExchange(&g_adjust_calls, 0),
                         g_scoped ? " (scoped)" : "");
            g_ui_count_t0 = now;
        }
    }
    int letterbox = g_letterbox ? *g_letterbox : 1;
    if (kind != 0 && g_scope_bars_off) scope_fill(element, letterbox);
    float raise = 0.0f, s = ((const float *)calc)[2];
    int moved = 0;
    int bars_up = g_scoped && !g_scope_bars_off;  // the scope's bars are showing: the HUD goes back under them
    float lift = letterbox == 0 && !bars_up ? g_hud_raise : 0.0f;
    uint32_t x = flags & 0x10f, y = flags & 0x2f0;
    if (x == 0x2 && y == 0x20 && (lift > 0.0f || g_hud_corner)) {
        char file[96];
        if (kind != 0 || (swf_name(frame, file, sizeof file), is_hud_swf(file))) {
            if (g_hud_corner && main_story()) {
                float at[2] = {in[0] + HUD_DX, in[1] + HUD_DY + lift};
                o_calc(calc, (flags & ~0x22u) | 0x44u, at, out);
                moved = 1;
            } else if (lift > 0.0f) {
                raise = lift * s;
                out[1] -= raise;
            }
        }
    } else if (g_hud_corner && kind == 0 && x == 0x4 && y == 0x40) {
        char file[96], name[32];
        swf_name(frame, file, sizeof file);
        int counts = !strcmp(file, INVENTORY_SWF), prompt = !strncmp(file, SUBTITLE_SWF, sizeof SUBTITLE_SWF - 1);
        if ((counts || prompt) &&
            (element_name(element, 0, name, sizeof name), !strcmp(name, counts ? INVENTORY_COUNTS : PROMPT)) &&
            main_story()) {
            out[1] += (counts ? -COUNTS_UP : PROMPT_DOWN) * s;
            moved = counts ? 2 : 3;
        }
    }
    if (g_loglevel >= 1) note_ui(calc, flags, in, out, element, kind, frame, letterbox, raise, moved);
}

// The game's forced letterbox: once a frame its update (RVA 0x20fdc0) calls RVA 0x20ff10, which, with the letterbox
// off, still decides to show bars on the title screens and in some player states, the rifle scope among them
// (measured in game 2026-11-29: forced on two frames after the camera enters a scope mode, off one frame after it
// leaves). The controller it fills: +0 bars on, +1 forced, +4 state (0 shown, 1 fading out, 2 gone). A forcing that
// starts while the camera is scoped, within SCOPE_WINDOW_MS of entering a scope mode, is the scope's: the hook
// leaves the bars gone until the game stops forcing them. Any other (the title screens) is left alone, even if
// g_scoped went stale. fullscreen_scope = 0 (ini) keeps the game's bars.
__attribute__((used)) void h_lbforce(uint8_t *ctl, float now) {
    static int last = -1, game_forced, scopes;
    o_lbforce(ctl, now);
    g_lb_ctl = ctl;
    int letterbox = g_letterbox ? *g_letterbox : 1, forced = ctl[1], cleared = 0;
    ULONGLONG t = GetTickCount64();
    if (forced && !game_forced) {
        scopes = g_scoped && t - g_scoped_at < SCOPE_WINDOW_MS;
        g_lb_began = t;
    }
    game_forced = forced;
    // Only while the scope's image is being drawn (or as a scope begins, before it is): the game keeps forcing the
    // bars without a break from the scope into the pause screen and on to the title, and those keep their bars.
    int looking = t - g_scope_drawn_at < SCOPE_DRAWN_MS || t - g_lb_began < SCOPE_START_MS;
    if (letterbox == 0 && forced && scopes && looking) {
        int gone = 2;
        ctl[0] = 0, ctl[1] = 0;
        memcpy(ctl + 4, &gone, 4);
        cleared = 1;
    }
    int cur = forced | g_scoped << 1 | cleared << 2;
    if (cur != last && g_loglevel >= 2)
        log_line(2, "letterbox forced %d, camera %s, %s", forced, g_scoped ? "scoped" : "not scoped",
                 cleared ? "bars removed" : "left as the game has it");
    last = cur;
}

// Stamina. The player's sprint setup (RVA 0x7f52a0, idPlayer's vtable slot 244; seen in game running once as a level
// loads) sets the sprint's full-speed time to pm_sprintFullSpeedTime (3 s) plus the stamina upgrade's added seconds,
// and its total to pm_sprintMaxTime (5 s) plus 1.25 times them. The added seconds come from the upgrade table the game
// loads (player/upgradesettingbase: 0, 1, 3, 5, 7 for levels 1 to 5), read through one small function. The game's newer
// PC version (read from the Microsoft Store's, 1.4.0.0) has the same table, setup and settings, and one change: in one
// of the player's functions (its vtable slot 229), in the main story (not a DLC) and on Casual or Survival, and with a
// new setting of its own on (g_difficulty_super_easy, on by default), it writes 2, 3, 5, 7, 9 over the loaded table, so
// every level sprints 2 s longer at full speed (5 s before any upgrade) and has 2.5 s more stamina in all. Here the
// setup's call to that function is redirected: before the game reads the table, the table is set to the one the current
// game calls for, by the same checks (the game's own difficulty and game-type functions), and set back when they no
// longer hold, since the loaded table outlives a change of difficulty.
#define RVA_STAMINA_ADD 0x964320u       // idPlayer: the stamina upgrade's added seconds at the current level (this)
#define RVA_STAMINA_ADD_CALL 0x7f52c4u  // its call in the sprint setup
#define RVA_GAME 0x9ab3af0u             // the idGameLocal pointer
#define RVA_GAME_VTABLE 0x15d0268u      // idGameLocal's vtable
#define RVA_DIFFICULTY 0x79cb00u        // its slot 0x570: 0 Casual, 1 Survival, 2 Nightmare, 3 AKUMU
#define RVA_GAME_TYPE 0x79d440u         // its slot 0x5b8: 0 the main story, others the DLCs (from the map's number)
#define SLOT_DIFFICULTY (0x570 / 8)
#define SLOT_GAME_TYPE (0x5b8 / 8)
#define PLAYER_UPGRADES 0x8b08          // idPlayer: the loaded tngDeclPlayerUpgrade
#define PLAYER_STAMINA_LEVEL 0x8b28     // idPlayer: levelSettings.staminaLevel (1 to 5)
#define DECL_STAMINA_LIST 0xa8          // tngDeclPlayerUpgrade: staminaLv's list and count
#define DECL_STAMINA_NUM 0xb0
static const uint8_t SIG_STAMINA_ADD[] = {0x48, 0x8b, 0x81, 0x08, 0x8b, 0x00, 0x00, 0x83, 0xb8, 0xb0, 0x00, 0x00, 0x00,
                                          0x00, 0x7e, 0x15, 0x48, 0x63, 0x89, 0x28, 0x8b, 0x00, 0x00, 0x48, 0x8b, 0x80,
                                          0xa8, 0x00, 0x00, 0x00, 0xf3, 0x0f, 0x10, 0x44, 0x88, 0xfc, 0xc3};
static const uint8_t SIG_STAMINA_ADD_CALL[] = {0x48, 0x8b, 0xcf, 0x3b, 0xd8, 0x0f, 0x94, 0xc3, 0xe8};
static const uint8_t SIG_DIFFICULTY[] = {0x40, 0x53, 0x48, 0x83, 0xec, 0x20, 0x8b, 0x1d, 0x4c, 0x99,
                                         0x31, 0x09, 0x85, 0xdb, 0x78, 0x23, 0x83, 0xfb, 0x04, 0x7c};
static const uint8_t SIG_GAME_TYPE[] = {0x48, 0x89, 0x5c, 0x24, 0x08, 0x57, 0x48, 0x83, 0xec, 0x20, 0x48,
                                        0x8b, 0x01, 0x48, 0x8b, 0xf9, 0xff, 0x90, 0xf8, 0x05, 0x00, 0x00};
static const float STAMINA_GAME[5] = {0, 1, 3, 5, 7};   // the loaded table, as this version leaves it
static const float STAMINA_NEWER[5] = {2, 3, 5, 7, 9};  // as the newer version sets it
typedef float (*stamina_add_fn)(void *player);
typedef int (*game_int_fn)(void *game);
static stamina_add_fn o_stamina_add;
static uint8_t *g_base;
static int g_stamina = 1;  // ini [stamina] extra_base: 0 off, 1 Casual and Survival, 2 every difficulty
static const char *const STAMINA_NAMES[3] = {"off", "casual_survival", "all"};

// ini [stamina] extra_base: off, casual_survival or all, or 0, 1 or 2; anything else is the default, casual_survival.
static int ini_stamina(const wchar_t *path) {
    wchar_t v[32];
    GetPrivateProfileStringW(L"stamina", L"extra_base", L"", v, 32, path);
    if (!_wcsicmp(v, L"off") || !wcscmp(v, L"0")) return 0;
    if (!_wcsicmp(v, L"all") || !wcscmp(v, L"2")) return 2;
    return 1;
}

static int g_game_fns;  // the game's difficulty and game-type functions are the expected ones

// The difficulty and the game type (0 the main story), from the game's own functions; 0 if they can't be called.
static int game_state(int *difficulty, int *type) {
    uint8_t *game = NULL, *vt = NULL;
    void *fd = NULL, *ft = NULL;
    *difficulty = *type = -1;
    if (!g_game_fns) return 0;
    if (!rd(g_base + RVA_GAME, &game, 8) || !game || !rd(game, &vt, 8) || vt != g_base + RVA_GAME_VTABLE) return 0;
    if (!rd(vt + 8 * SLOT_DIFFICULTY, &fd, 8) || !rd(vt + 8 * SLOT_GAME_TYPE, &ft, 8)) return 0;
    if (fd != (void *)(g_base + RVA_DIFFICULTY) || ft != (void *)(g_base + RVA_GAME_TYPE)) return 0;
    *type = ((game_int_fn)ft)(game);
    *difficulty = ((game_int_fn)fd)(game);
    return 1;
}

// 1 if the newer version's table applies now, 0 if not, -1 if the game object can't be checked.
static int stamina_wanted(int *difficulty, int *type) {
    if (!game_state(difficulty, type)) return -1;
    return *type == 0 && (g_stamina == 2 || *difficulty <= 1);
}

// 1 in the main story (not a DLC, which has its own HUD), asked of the game at most once a second.
static volatile int g_main_story;
static volatile ULONGLONG g_main_story_at;
static int main_story(void) {
    ULONGLONG now = GetTickCount64();
    if (!g_main_story_at || now - g_main_story_at >= 1000) {
        int difficulty, type;
        g_main_story = game_state(&difficulty, &type) && type == 0;
        g_main_story_at = now ? now : 1;
    }
    return g_main_story;
}

static volatile int g_stamina_newer;  // the loaded table is the newer version's, as last seen by the sprint setup

__attribute__((used)) float h_stamina_add(uint8_t *player) {
    static int last_want = -2, last_difficulty = -2, last_type = -2, last_level = -2, last_set = -2;
    static LONG calls;
    uint8_t *decl = NULL;
    float *lv = NULL, cur[5];
    int n = 0, level = 0, set = -1, difficulty = -1, type = -1, want = -1;
    InterlockedIncrement(&calls);
    if (rd(player + PLAYER_UPGRADES, &decl, 8) && decl && rd(decl + DECL_STAMINA_LIST, &lv, 8) && lv &&
        rd(decl + DECL_STAMINA_NUM, &n, 4) && n == 5 && rd(lv, cur, sizeof cur)) {
        want = stamina_wanted(&difficulty, &type);
        int is_game = !memcmp(cur, STAMINA_GAME, sizeof cur), is_newer = !memcmp(cur, STAMINA_NEWER, sizeof cur);
        if (want >= 0 && (is_game || is_newer)) {
            const float *to = want ? STAMINA_NEWER : STAMINA_GAME;
            if (memcmp(cur, to, sizeof cur)) memcpy(lv, to, sizeof cur);
            set = want;
        }
        g_stamina_newer = set >= 0 ? set : is_newer;
    }
    rd(player + PLAYER_STAMINA_LEVEL, &level, 4);
    if (want != last_want || difficulty != last_difficulty || type != last_type || level != last_level ||
        set != last_set) {
        log_line(1, "stamina setup (call %ld): difficulty %d, game type %d, stamina level %d, table %s", calls,
                 difficulty, type, level,
                 set == 1   ? "the newer version's (2 3 5 7 9)"
                 : set == 0 ? "the game's own (0 1 3 5 7)"
                            : "left as it is (not one of the two known, or the game couldn't be checked)");
        last_want = want, last_difficulty = difficulty, last_type = type, last_level = level, last_set = set;
    }
    return o_stamina_add(player);
}

// The upgrade screen. Its sprint times are text in the game's language files ("3.0s" for level 1 and so on, under
// "#str_skillmenu_text_ability_stamina_lv1_value"), not worked out from the table, so on their own they keep the old
// times. The newer version adds a second set of entries, 2 s more and each language writing the number its own way
// (5.0s, 6.0s, 8.0s, 10.0s, 12.0s+ in English), and uses them while its table applies. The menu asks one function
// (RVA 0x958b80) for each entry's key and hands the key to its Flash UI, which shows the text a key names and any
// other text as it is. That function is wrapped: while the newer table is set, the stamina levels' time keys are
// answered with the newer version's text for the game's language (sys_lang).
#define RVA_SKILL_KEY 0x958b80u      // (menu, suffix 0 value / 1 percent / 2 increase, item, level - 1, sub)
#define RVA_SKILL_KEY_FMT 0x958c56u  // its lea of the key's format
#define RVA_SKILL_FMT 0x1610768u
#define RVA_SYS_LANG 0x2140cc0u      // the sys_lang cvar; its value's text pointer at +8
static const uint8_t SIG_SKILL_KEY[] = {0x48, 0x89, 0x5c, 0x24, 0x08, 0x48, 0x89, 0x6c, 0x24, 0x10, 0x48,
                                        0x89, 0x74, 0x24, 0x18, 0x48, 0x89, 0x7c, 0x24, 0x20, 0x41, 0x54,
                                        0x41, 0x55, 0x41, 0x57, 0x48, 0x83, 0xec, 0x30, 0x49, 0x63};
static const char SKILL_FMT[] = "#str_skillmenu_text_%s_lv%d_%s";
static const char STAMINA_KEY[] = "#str_skillmenu_text_ability_stamina_lv";
typedef const char *(*skill_key_fn)(void *menu, int suffix, int item, int level, int sub);
static skill_key_fn o_skill_key;
static char g_stamina_text[5][24];

// The newer version's time for upgrade level 1 to 5 as its text in a language has it; NULL for any other language.
static const char *stamina_text(int level, const char *lang, char *out, size_t size) {
    static const int secs[5] = {5, 6, 8, 10, 12};
    const char *fmt = NULL;
    if (!strcmp(lang, "english")) fmt = "%d.0s%s";
    else if (!strcmp(lang, "french") || !strcmp(lang, "italian") || !strcmp(lang, "german") ||
             !strcmp(lang, "spanish"))
        fmt = "%d,0s%s";
    else if (!strcmp(lang, "russian")) fmt = "%d.0 \xd1\x81%s";  // "с", Cyrillic
    else if (!strcmp(lang, "polish")) fmt = "%d.0 s%s";
    if (!fmt || level < 1 || level > 5) return NULL;
    snprintf(out, size, fmt, secs[level - 1], level == 5 ? "+" : "");
    return out;
}

__attribute__((used)) const char *h_skill_key(void *menu, int suffix, int item, int level, int sub) {
    const char *key = o_skill_key(menu, suffix, item, level, sub);
    size_t n = sizeof STAMINA_KEY - 1;
    if (!g_stamina_newer || !key || strncmp(key, STAMINA_KEY, n)) return key;
    int lv = key[n] - '0';
    if (lv < 1 || lv > 5 || (strcmp(key + n + 1, "_value") && strcmp(key + n + 1, "_percent"))) return key;
    char lang[16] = "";
    const char *text = NULL;
    if (rd(g_base + RVA_SYS_LANG + 8, &text, 8) && text) rd(text, lang, sizeof lang - 1);
    const char *t = stamina_text(lv, lang, g_stamina_text[lv - 1], sizeof g_stamina_text[0]);
    static int logged;
    if (!logged) {
        logged = 1;
        log_line(1, "upgrade screen: stamina times %s (%s)", t ? "as the newer version's" : "left", lang);
    }
    return t ? t : key;
}

// Executable memory within a rel32 jump of at.
static uint8_t *alloc_near(uint8_t *at) {
    uint8_t *stub = NULL;
    uint64_t start = ((uint64_t)at + 0x2000000ull) & ~0xffffull;
    for (uint64_t a = start; a < (uint64_t)at + 0x70000000ull && !stub; a += 0x10000)
        stub = VirtualAlloc((void *)a, 0x1000, MEM_RESERVE | MEM_COMMIT, PAGE_EXECUTE_READWRITE);
    return stub;
}

// A 14-byte absolute jump.
static void put_jump(uint8_t *p, const void *to) {
    uint64_t target = (uint64_t)to;
    p[0] = 0xff, p[1] = 0x25;
    memset(p + 2, 0, 4);
    memcpy(p + 6, &target, 8);
}

// Send a function's calls to fn: its first instruction, 5 bytes that run the same anywhere, becomes a jump to a stub
// that jumps to fn, and *orig gets that instruction followed by a jump back, to call the function itself.
static int detour(uint8_t *at, void *fn, void **orig) {
    uint8_t *stub = alloc_near(at);
    if (!stub) return 0;
    int64_t rel = (int64_t)(stub - (at + 5));
    if (rel > 0x7fffffffLL || rel < -0x80000000LL) return 0;
    put_jump(stub, fn);
    memcpy(stub + 16, at, 5);
    put_jump(stub + 21, at + 5);
    FlushInstructionCache(GetCurrentProcess(), stub, 64);
    *orig = stub + 16;
    DWORD old;
    if (!VirtualProtect(at, 5, PAGE_EXECUTE_READWRITE, &old)) return 0;
    int32_t r32 = (int32_t)rel;
    at[0] = 0xe9;
    memcpy(at + 1, &r32, 4);
    VirtualProtect(at, 5, old, &old);
    FlushInstructionCache(GetCurrentProcess(), at, 5);
    return 1;
}

// Point one rel32 call at fn, through a 14-byte absolute jump placed within the call's reach.
static int redirect_call(uint8_t *call, void *fn) {
    uint8_t *stub = alloc_near(call);
    if (!stub) return 0;
    int64_t rel = (int64_t)(stub - (call + 5));
    if (rel > 0x7fffffffLL || rel < -0x80000000LL) return 0;
    put_jump(stub, fn);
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

// One call: the bytes before it as expected, and aimed at target.
static int call_matches(uint8_t *base, uint32_t call, const uint8_t *sig, size_t n, uint32_t target) {
    uint8_t b[32];
    int32_t rel;
    if (!rd(base + call - (n - 1), b, n + 4) || memcmp(b, sig, n)) return 0;
    memcpy(&rel, b + n, 4);
    return call + 5 + rel == target;
}

// The expected code at Calc and its four callers, each aimed at it.
static int hud_code_matches(uint8_t *base) {
    uint8_t b[32];
    if (!rd(base + RVA_CALC, b, sizeof SIG_CALC) || memcmp(b, SIG_CALC, sizeof SIG_CALC)) return 0;
    if (!rd(base + RVA_UI_RENDER, b, sizeof SIG_UI_RENDER) || memcmp(b, SIG_UI_RENDER, sizeof SIG_UI_RENDER)) return 0;
    return call_matches(base, RVA_UI_SPRITE, SIG_UI_SPRITE, sizeof SIG_UI_SPRITE, RVA_CALC) &&
           call_matches(base, RVA_UI_FX1, SIG_UI_FX1, sizeof SIG_UI_FX1, RVA_CALC) &&
           call_matches(base, RVA_UI_FX2, SIG_UI_FX2, sizeof SIG_UI_FX2, RVA_CALC) &&
           call_matches(base, RVA_UI_FX3, SIG_UI_FX3, sizeof SIG_UI_FX3, RVA_CALC);
}

// The forced letterbox's function and its one call, aimed at it.
static int lb_code_matches(uint8_t *base) {
    uint8_t b[32];
    if (!rd(base + RVA_LB_FORCE, b, sizeof SIG_LB_FORCE) || memcmp(b, SIG_LB_FORCE, sizeof SIG_LB_FORCE)) return 0;
    return call_matches(base, RVA_LB_FORCE_CALL, SIG_LB_FORCE_CALL, sizeof SIG_LB_FORCE_CALL, RVA_LB_FORCE);
}

// The stamina function and its call, the two game functions and their vtable slots. The slots hold absolute
// addresses: loaded_at is where the image was loaded when they were written (the base itself in the game).
static int stamina_code_matches_at(uint8_t *base, uint64_t loaded_at) {
    uint8_t b[64];
    uint64_t slot;
    if (!rd(base + RVA_STAMINA_ADD, b, sizeof SIG_STAMINA_ADD) || memcmp(b, SIG_STAMINA_ADD, sizeof SIG_STAMINA_ADD))
        return 0;
    if (!rd(base + RVA_DIFFICULTY, b, sizeof SIG_DIFFICULTY) || memcmp(b, SIG_DIFFICULTY, sizeof SIG_DIFFICULTY))
        return 0;
    if (!rd(base + RVA_GAME_TYPE, b, sizeof SIG_GAME_TYPE) || memcmp(b, SIG_GAME_TYPE, sizeof SIG_GAME_TYPE)) return 0;
    if (!rd(base + RVA_GAME_VTABLE + 8 * SLOT_DIFFICULTY, &slot, 8) || slot != loaded_at + RVA_DIFFICULTY) return 0;
    if (!rd(base + RVA_GAME_VTABLE + 8 * SLOT_GAME_TYPE, &slot, 8) || slot != loaded_at + RVA_GAME_TYPE) return 0;
    return call_matches(base, RVA_STAMINA_ADD_CALL, SIG_STAMINA_ADD_CALL, sizeof SIG_STAMINA_ADD_CALL,
                        RVA_STAMINA_ADD);
}

static int stamina_code_matches(uint8_t *base) { return stamina_code_matches_at(base, (uint64_t)base); }

// The upgrade screen's key function, and its key format where it expects it.
static int skill_code_matches(uint8_t *base) {
    uint8_t b[64];
    int32_t rel;
    if (!rd(base + RVA_SKILL_KEY, b, sizeof SIG_SKILL_KEY) || memcmp(b, SIG_SKILL_KEY, sizeof SIG_SKILL_KEY)) return 0;
    if (!rd(base + RVA_SKILL_KEY_FMT, b, 7) || b[0] != 0x48 || b[1] != 0x8d || b[2] != 0x15) return 0;
    memcpy(&rel, b + 3, 4);
    if (RVA_SKILL_KEY_FMT + 7 + rel != RVA_SKILL_FMT) return 0;
    return rd(base + RVA_SKILL_FMT, b, sizeof SKILL_FMT) && !memcmp(b, SKILL_FMT, sizeof SKILL_FMT);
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
    g_hud_raise = ini_float(L"hud", L"raise", g_hud_raise, path);
    if (!(g_hud_raise >= 0.0f)) g_hud_raise = 0.0f;
    if (g_hud_raise > 360.0f) g_hud_raise = 360.0f;
    {
        wchar_t v[32];
        GetPrivateProfileStringW(L"hud", L"position", L"", v, 32, path);
        g_hud_corner = !_wcsicmp(v, L"bottom_right");
    }
    g_fullscreen_scope = GetPrivateProfileIntW(L"hud", L"fullscreen_scope", g_fullscreen_scope, path) != 0;
    g_stamina = ini_stamina(path);
    g_loglevel = GetPrivateProfileIntW(L"main", L"log", 1, path);
    if (g_loglevel > 0) {
        _snwprintf(path, MAX_PATH, L"%lsTEW_Tweaks.log", dir);
        g_log = CreateFileW(path, GENERIC_WRITE, FILE_SHARE_READ, NULL, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, NULL);
    }
    g_t0 = GetTickCount64();
    uint8_t *base = (uint8_t *)GetModuleHandleW(NULL);
    uint32_t ts = *(uint32_t *)(base + *(uint32_t *)(base + 0x3c) + 8);
    log_line(1,
             "TEW_Tweaks %s: game timestamp %08x, fov=%.1f aim_fov=%.1f aim_distance=%.1f hud raise=%.1f position=%s "
             "fullscreen_scope=%d stamina extra_base=%s log=%d",
             VERSION, ts, g_fov, g_aim_fov, g_aim_distance, g_hud_raise, g_hud_corner ? "bottom_right" : "top_left",
             g_fullscreen_scope, STAMINA_NAMES[g_stamina],
             g_loglevel);
    if (ts != EXPECT_TIMESTAMP) {
        log_line(1, "not the supported game version (Steam, timestamp 5566c3d1); nothing changed");
        return 0;
    }
    // Wait for the DRM wrapper to decrypt the code (up to 2 minutes), then for its pages to be executable again.
    int i;
    for (i = 0; i < 12000 && !code_matches(base) && !hud_code_matches(base) && !lb_code_matches(base) &&
                !stamina_code_matches(base);
         i++)
        Sleep(10);
    if (i == 12000) {
        log_line(1, "game code differs from the supported version; nothing changed");
        return 0;
    }
    for (i = 0; i < 1000 && !(executable(base + RVA_BLEND_CALL) && executable(base + RVA_SET_CALL) &&
                              executable(base + RVA_UI_SPRITE) && executable(base + RVA_UI_FX1));
         i++)
        Sleep(10);
    Sleep(500);
    if (!code_matches(base)) {
        log_line(1, "camera code differs from the supported version; field of view unchanged");
    } else {
        o_blend = (entry_fn)(void *)(base + RVA_BLEND);
        o_set = (entry_fn)(void *)(base + RVA_SET);
        int ok = redirect_call(base + RVA_BLEND_CALL, (void *)h_blend);
        ok = ok && redirect_call(base + RVA_SET_CALL, (void *)h_set);
        log_line(1, ok ? "camera field of view on" : "couldn't redirect the camera calls; field of view unchanged");
    }
    g_letterbox = (const volatile int *)(base + RVA_LETTERBOX);
    if (g_fullscreen_scope) {
        if (!lb_code_matches(base)) {
            log_line(1, "letterbox code differs from the supported version; scope as the game has it");
        } else {
            o_lbforce = (lbforce_fn)(void *)(base + RVA_LB_FORCE);
            g_scope_bars_off = redirect_call(base + RVA_LB_FORCE_CALL, (void *)h_lbforce);
            log_line(1, g_scope_bars_off ? "full-screen scope on"
                                         : "couldn't redirect the letterbox call; scope as the game has it");
        }
    }
    g_base = base;
    g_game_fns = stamina_code_matches(base);  // before the stamina call is redirected
    if (g_hud_corner && !g_game_fns) log_line(1, "game code differs from the supported version; HUD stays top left");
    if (g_stamina) {
        if (!stamina_code_matches(base)) {
            log_line(1, "stamina code differs from the supported version; stamina as the game has it");
        } else {
            o_stamina_add = (stamina_add_fn)(void *)(base + RVA_STAMINA_ADD);
            int ok = redirect_call(base + RVA_STAMINA_ADD_CALL, (void *)h_stamina_add);
            log_line(1, ok ? (g_stamina == 2 ? "stamina on (every difficulty)" : "stamina on (Casual and Survival)")
                           : "couldn't redirect the stamina call; stamina as the game has it");
            if (ok && !skill_code_matches(base)) {
                log_line(1, "upgrade screen code differs from the supported version; its sprint times as the game "
                            "has them");
            } else if (ok) {
                ok = detour(base + RVA_SKILL_KEY, (void *)h_skill_key, (void **)&o_skill_key);
                log_line(1, ok ? "upgrade screen's sprint times follow the stamina table"
                               : "couldn't wrap the upgrade screen's text; its sprint times as the game has them");
            }
        }
    }
    if (g_hud_raise > 0.0f || g_hud_corner) {
        if (!hud_code_matches(base)) {
            log_line(1, "UI code differs from the supported version; HUD unchanged");
        } else {
            o_calc = (calc_fn)(void *)(base + RVA_CALC);
            int ok = redirect_call(base + RVA_UI_SPRITE, (void *)hud_stub_sprite);
            ok = ok && redirect_call(base + RVA_UI_FX1, (void *)hud_stub_fx1);
            ok = ok && redirect_call(base + RVA_UI_FX2, (void *)hud_stub_fx2);
            ok = ok && redirect_call(base + RVA_UI_FX3, (void *)hud_stub_fx3);
            if (!ok) g_hud_raise = 0.0f, g_hud_corner = 0;  // all four or none: the HUD's parts must move together
            log_line(1, !ok              ? "couldn't redirect the UI calls; HUD unchanged"
                        : g_hud_corner ? "HUD in the bottom right"
                                       : "HUD raise on");
        }
    }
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
