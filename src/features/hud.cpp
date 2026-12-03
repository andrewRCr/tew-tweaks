// SPDX-License-Identifier: MIT

// hud.cpp: the player HUD, raised or moved to the bottom right, through the UI placement calls
//
// every piece of UI is laid out in a 1280x720 frame and placed on screen by one function,
// tngUI::uiAlignCalculator::Calc (this, flags, in xy, out {x, y, scale x, scale y}), which anchors it to an edge or
// the centre: x flags 0x1 centre, 0x2 left, 0x4 right; y flags 0x10 centre, 0x20 top, 0x40 bottom. the UI was laid
// out for the letterbox, so with it off the top-left HUD (health, stamina, matches, ammo) sits a bar's height lower
// than it would against the screen's top. Calc has four callers that matter: idSWF's sprite render, which anchors a
// sprite named "..._topLeft" and so on, and three in tngUIEffect, which use the effect's own alignment. each call is
// redirected through a stub that also passes the element (the sprite record or the effect, kept in a callee-saved
// register at each site), and when the letterbox is off the HUD's elements anchored exactly top-left are raised.
//
// Calc keeps every position in the same 1280x720 layout whatever the anchor: left and top place it at in * scale less
// the safe margin, right and bottom at the screen's width or height less (1280 or 720 - in) * scale plus the margin,
// so an anchor only says which edge takes up any extra width or height. the HUD can therefore be moved to the bottom
// right as one block, keeping its arrangement: its pieces are shifted by the same layout amount and anchored bottom
// right, so it sits as far from the bottom and right edges as the game puts it from the top and left.

#include "features/hud.h"

#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <stdio.h>
#include <string.h>

#include "features/camera.h"
#include "core/game.h"
#include "core/game_state.h"
#include "arc-modkit/hook.h"
#include "arc-modkit/log.h"
#include "arc-modkit/mem.h"
#include "features/scope.h"

namespace tew::hud {

constexpr float LETTERBOX_ASPECT = 2.5f;  // r_forceAspectRatio while the letterbox is on
// the HUD's block as the game places it, in layout units: its left edge, its top before any raise, its width and its
// height to the health gauge's end (measured in game at 3840x2160 with the letterbox off, from the match
// icon's flame to the health gauge's end and the weapon's ammo count; the stamina gauge shows below it while
// sprinting, and the health gauge grows with upgrades inside the same circle)
constexpr float HUD_BLOCK_X = 65.8f;
constexpr float HUD_BLOCK_Y = 111.33f;
constexpr float HUD_BLOCK_W = 115.67f;
constexpr float HUD_BLOCK_H = 121.67f;
#define INVENTORY_SWF "swf/inventory/inventory.swf"
#define INVENTORY_COUNTS "_bottomRight"  // the inventory's key and gel counts, on the right
#define SUBTITLE_SWF "swf/subtitles/subtitle_"
#define PROMPT "_bottomRight"  // the subtitles' bottom-right prompt (the rifle scope's zoom)
// in layout units: the HUD's shift to the bottom right, with the game's top-left margins and then, set by eye,
// HUD_NUDGE further from the right edge and nearer the bottom; the inventory's counts moved up clear of it; the prompt
// moved down clear of it
constexpr float HUD_NUDGE = 8.0f;
constexpr float HUD_DX = 1280.0f - 2 * HUD_BLOCK_X - HUD_BLOCK_W - HUD_NUDGE;
constexpr float HUD_DY = 720.0f - 2 * HUD_BLOCK_Y - HUD_BLOCK_H + HUD_NUDGE;
constexpr float COUNTS_UP = 46.0f;
constexpr float PROMPT_DOWN = 30.0f;
// the partner's health gauge, shown while a partner travels with the player: a SWF of its own, anchored top-left like
// the HUD's, which the game puts directly under the HUD's block, aligned with its left edge. its top and its ring's
// height in layout units, unraised (measured in game at 3840x2160 with the letterbox off, from a circle
// fitted to its ring's arc; with it whole on screen, both within 2 pixels). in the bottom right it goes above the
// block, so the two stack from the corner as the game stacks them from the top-left one: the game's gap, plus
// PARTNER_ROOM (set by eye), as there the match icon sits straight under it.
#define PARTNER_SWF "life_gauge_npc"
constexpr float PARTNER_TOP = 244.6f;
constexpr float PARTNER_H = 76.5f;
constexpr float PARTNER_GAP = PARTNER_TOP - HUD_BLOCK_Y - HUD_BLOCK_H;
constexpr float PARTNER_ROOM = 8.0f;
constexpr float PARTNER_DY = HUD_DY - HUD_BLOCK_H - 2 * PARTNER_GAP - PARTNER_ROOM - PARTNER_H;
typedef void (*calc_fn)(void *calc, uint32_t flags, const float *in, float *out);

static Settings g_settings;
static calc_fn o_calc;
static const volatile int *g_letterbox;
static volatile LONG g_ui_calls[4];
static ULONGLONG g_ui_count_t0;
static SRWLOCK g_lock = SRWLOCK_INIT;
static uint64_t g_ui_seen[4096];

extern "C" void hud_stub_sprite(void);
extern "C" void hud_stub_fx1(void);
extern "C" void hud_stub_fx2(void);
extern "C" void hud_stub_fx3(void);
// each stub: hud_calc(calc, flags, in, out, element, kind, frame), with Calc's own four arguments untouched; frame
// is the caller's rbp (the sprite render's frame pointer, used to find the SWF being drawn)
#define HUD_STUB(name, reg, kind)                                                                                    \
    ".globl " #name "\n.def " #name "; .scl 2; .type 32; .endef\n.seh_proc " #name "\n" #name ":\n"                 \
    "  subq $0x38, %rsp\n  .seh_stackalloc 0x38\n  .seh_endprologue\n  movq %" #reg ", 0x20(%rsp)\n"               \
    "  movl $" #kind ", 0x28(%rsp)\n  movq %rbp, 0x30(%rsp)\n  call hud_calc\n  addq $0x38, %rsp\n  ret\n"       \
    ".seh_endproc\n"
__asm__(".text\n" HUD_STUB(hud_stub_sprite, rsi, 0) HUD_STUB(hud_stub_fx1, r14, 1) HUD_STUB(hud_stub_fx2, rdi, 2)
            HUD_STUB(hud_stub_fx3, rbx, 3));

// one letterbox bar's height in Calc's output units (the layout window is +0 width, +4 height)
static float letterbox_bar(const float *calc) {
    float bar = (calc[1] - calc[0] / LETTERBOX_ASPECT) * 0.5f;
    return bar > 0.0f ? bar : 0.0f;
}

static void swf_name(void *frame, char *out, size_t size) {
    void *swf = nullptr, *name = nullptr;
    if (frame && modkit::read((char *)frame + RENDER_THIS, &swf) && modkit::read(swf, &name))
        modkit::read_text(name, out, size);
    else
        snprintf(out, size, "?");
}

// name holds want (lower case), in any case
static bool has(const char *name, const char *want) {
    for (const char *c = name; *c; c++) {
        size_t i = 0;
        while (want[i] && c[i] && (c[i] >= 'A' && c[i] <= 'Z' ? c[i] + 32 : c[i]) == want[i]) i++;
        if (!want[i]) return true;
    }
    return false;
}

// the player HUD's SWF, the health and stamina bars: "swf/life_gauge/life_gauge.swf", and the partner's,
// "swf/life_gauge/life_gauge_npc.swf". other SWFs anchor sprites top-left too (the pause menu's title and chapter name,
// the loading screen) and stay put.
static bool is_hud_swf(const char *name) { return has(name, "life_gauge"); }

static void element_name(void *element, int kind, char *out, size_t size) {
    void *p = nullptr, *q = nullptr;
    if (kind == 0) {  // sprite record -> idSWFSpriteInstance -> name text
        if (modkit::read((char *)element + SPRITE_INSTANCE, &p) && modkit::read((char *)p + INSTANCE_NAME, &q))
            modkit::read_text(q, out, size);
        else
            snprintf(out, size, "?");
    } else {  // effect -> its tngDeclParticle -> idResource name
        if (modkit::read((char *)element + EFFECT_DECL, &p) && modkit::read((char *)p + DECL_NAME, &q))
            modkit::read_text(q, out, size);
        else
            snprintf(out, size, "?");
    }
}

// log the layout once per window size and letterbox state, and each element (or, at log level 1, each raised or moved
// element) the first time it is placed
static void note_ui(const float *c, uint32_t flags, const float *in, const float *out, void *element, int kind,
                    void *frame, int letterbox, float raise, int moved) {
    static float lw = -1, lh = -1;
    static int llb = -2;
    if (c[0] != lw || c[1] != lh || letterbox != llb) {
        AcquireSRWLockExclusive(&g_lock);
        lw = c[0], lh = c[1], llb = letterbox;
        ReleaseSRWLockExclusive(&g_lock);
        modkit::log::line(1, "ui layout %.0fx%.0f scale %.3f safe %.1f,%.1f centre %.1f,%.1f letterbox %d bar %.1f",
                          c[0], c[1], c[2], c[3], c[4], c[5], c[6], letterbox, letterbox_bar(c));
    }
    if (!(modkit::log::on(2) || raise != 0.0f || moved)) return;
    uint64_t key = ((uint64_t)(uintptr_t)element << 4) ^ ((uint64_t)flags << 48) ^ (uint64_t)kind ^ (raise != 0.0f) ^
                   ((uint64_t)moved << 1);
    if (!key) key = 1;
    uint64_t h = (key * 0x9e3779b97f4a7c15ull) >> 52;
    AcquireSRWLockExclusive(&g_lock);
    for (int i = 0; i < 64; i++, h = (h + 1) & 4095) {
        if (g_ui_seen[h] == key) {
            ReleaseSRWLockExclusive(&g_lock);
            return;
        }
        if (!g_ui_seen[h]) {
            g_ui_seen[h] = key;
            break;
        }
    }
    ReleaseSRWLockExclusive(&g_lock);
    char name[96], file[96] = "";
    element_name(element, kind, name, sizeof name);
    if (kind == 0) swf_name(frame, file, sizeof file);
    modkit::log::line(1, "ui %s%.0d %s%s%s align %#x at %.1f,%.1f -> %.1f,%.1f%s", kind ? "effect" : "sprite", kind,
                      file, kind ? "" : " ", name, flags, in[0], in[1], out[0], out[1] + raise,
                      moved == 1   ? " (moved to the bottom right)"
                      : moved == 2 ? " (moved up for the HUD)"
                      : moved == 3 ? " (moved down for the HUD)"
                      : moved == 4 ? " (moved to the bottom right, above the HUD)"
                      : raise != 0 ? " (raised)"
                                   : "");
}

// the HUD rule, for one element as Calc placed it into out. with the letterbox off, an element anchored exactly
// top-left (the life gauge's sprites, and effects) moves up by the raise in layout units. the HUD sits at fixed
// layout positions chosen for 16:9 with the bars (a bar is 104 units there), so the amount is fixed in the layout,
// scaled to the screen like everything else. with position=bottom_right, in the main story, the same elements are
// shifted to the bottom right and anchored there, the raise then moving them down, the partner's gauge goes above
// them, and the inventory's key and gel counts move up out of their way, the scope's zoom prompt down. returns the
// raise applied, in screen units, and in *moved what was moved (1 the HUD, 2 the counts, 3 the prompt, 4 the
// partner's gauge).
static float place(void *calc, uint32_t flags, const float *in, float *out, void *element, int kind, void *frame,
                   int letterbox, const Settings &s, int *moved) {
    float raise = 0.0f, scale = ((const float *)calc)[2];
    *moved = 0;
    // the scope's bars are showing: the HUD goes back under them
    bool bars_up = camera::scoped() && !scope::full_screen();
    float lift = letterbox == 0 && !bars_up ? s.hud_toward_edge : 0.0f;
    bool corner = s.hud_position == 1;
    uint32_t x = flags & 0x10f, y = flags & 0x2f0;
    if (x == 0x2 && y == 0x20 && (lift > 0.0f || corner)) {
        char file[96] = "";
        if (kind == 0) swf_name(frame, file, sizeof file);
        if (kind != 0 || is_hud_swf(file)) {
            if (corner && game_state::main_story()) {
                bool partner = kind == 0 && has(file, PARTNER_SWF);
                float at[2] = {in[0] + HUD_DX, in[1] + (partner ? PARTNER_DY : HUD_DY) + lift};
                o_calc(calc, (flags & ~0x22u) | 0x44u, at, out);
                *moved = partner ? 4 : 1;
            } else if (lift > 0.0f) {
                raise = lift * scale;
                out[1] -= raise;
            }
        }
    } else if (corner && kind == 0 && x == 0x4 && y == 0x40) {
        char file[96], name[32];
        swf_name(frame, file, sizeof file);
        bool counts = !strcmp(file, INVENTORY_SWF), prompt = !strncmp(file, SUBTITLE_SWF, sizeof SUBTITLE_SWF - 1);
        if ((counts || prompt) &&
            (element_name(element, 0, name, sizeof name), !strcmp(name, counts ? INVENTORY_COUNTS : PROMPT)) &&
            game_state::main_story()) {
            out[1] += (counts ? -COUNTS_UP : PROMPT_DOWN) * scale;
            *moved = counts ? 2 : 3;
        }
    }
    return raise;
}

// every placement through the four redirected calls: the game's Calc, then the scope's stretch (scope.cpp) and the
// HUD rule
extern "C" __attribute__((used)) void hud_calc(void *calc, uint32_t flags, const float *in, float *out,
                                               void *element, int kind, void *frame) {
    o_calc(calc, flags, in, out);
    if (modkit::log::on(2)) {  // calls per site, every 10 s: shows whether each part of the HUD is placed every frame
        InterlockedIncrement(&g_ui_calls[kind & 3]);
        ULONGLONG now = GetTickCount64();
        if (now - g_ui_count_t0 >= 10000) {
            if (g_ui_count_t0)
                modkit::log::line(2,
                                  "ui calls in %llu ms: sprite %ld, effect1 %ld, effect2 %ld, effect3 %ld, "
                                  "camera %ld%s",
                                  (unsigned long long)(now - g_ui_count_t0), InterlockedExchange(&g_ui_calls[0], 0),
                                  InterlockedExchange(&g_ui_calls[1], 0), InterlockedExchange(&g_ui_calls[2], 0),
                                  InterlockedExchange(&g_ui_calls[3], 0), camera::take_mode_changes(),
                                  camera::scoped() ? " (scoped)" : "");
            g_ui_count_t0 = now;
        }
    }
    int letterbox = g_letterbox ? *g_letterbox : 1;
    if (kind != 0 && scope::full_screen()) scope::effect_placed((uint8_t *)element, letterbox);
    int moved;
    float raise = place(calc, flags, in, out, element, kind, frame, letterbox, g_settings, &moved);
    if (modkit::log::on(1))
        note_ui((const float *)calc, flags, in, out, element, kind, frame, letterbox, raise, moved);
}

bool ui_calls_needed(const Settings &s) {
    return s.hud_toward_edge > 0.0f || s.hud_position == 1 || s.fullscreen_scope;
}

bool install(uint8_t *base, const Settings &s) {
    g_settings = s;
    g_letterbox = (const volatile int *)(base + RVA_LETTERBOX);
    o_calc = (calc_fn)(void *)(base + RVA_CALC);
    bool ok = modkit::redirect_call(base + RVA_UI_SPRITE, (const void *)hud_stub_sprite);
    ok = ok && modkit::redirect_call(base + RVA_UI_FX1, (const void *)hud_stub_fx1);
    ok = ok && modkit::redirect_call(base + RVA_UI_FX2, (const void *)hud_stub_fx2);
    ok = ok && modkit::redirect_call(base + RVA_UI_FX3, (const void *)hud_stub_fx3);
    if (!ok) {  // all four or none: the parts move together
        g_settings.hud_toward_edge = 0.0f;
        g_settings.hud_position = 0;
    }
    modkit::log::line(1, !ok                                 ? "couldn't redirect the UI calls; HUD unchanged"
                         : g_settings.hud_position == 1       ? "HUD in the bottom right"
                         : g_settings.hud_toward_edge > 0.0f ? "HUD raise on"
                                                              : "UI calls redirected for the scope; HUD unchanged");
    return ok;
}

}  // namespace tew::hud
