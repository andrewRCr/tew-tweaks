// SPDX-License-Identifier: MIT

// hud.cpp: the player HUD and the rifle scope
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
constexpr ULONGLONG SCOPE_WINDOW_MS = 1000;
constexpr ULONGLONG SCOPE_DRAWN_MS = 100;
constexpr ULONGLONG SCOPE_START_MS = 250;
// the scope image is drawn for the letterboxed frame and stops where the bars were. the game has its own stretch for UI
// drawn with the letterbox off: a decl flag (tngDeclParticle +0xc1 bit 1, which it sets only for `_2d/damage...`) makes
// the particle code scale its height by 1.40625 (720 / 512: the screen over the space between 16:9's bars) while no
// bars are drawn (game.h has where). the mod sets that flag on the scope's decl and the same scale on the width (the
// effect's render model +0x114; the model's x, y, z scale is at +0x110), so the circle stays round and fills the
// screen's height.
// its pieces grow from where they sit, which for most is the layout's centre (640, 360); the side fills sit at
// fixed points beside the circle (x 362 and 918), so they are moved out by the same factor while it is stretched
// (tngParticleStage +0 -> tngPrt_t +0x60 -> tngPrtUi_t +0: positions 1-3, x and y as shorts).
#define SCOPE_DECL "_2d/sighting/sniper"
constexpr float SCOPE_STRETCH = 1.40625f;
constexpr int SCOPE_STAGES = 16;

typedef void (*calc_fn)(void *calc, uint32_t flags, const float *in, float *out);
typedef void (*lbforce_fn)(uint8_t *ctl, float now);

static Settings g_settings;
static calc_fn o_calc;
static const volatile int *g_letterbox;
static lbforce_fn o_lbforce;
static volatile bool g_scope_bars_off;   // the letterbox hook is in
static volatile uint8_t *g_lb_ctl;       // the forced letterbox's controller, once h_lbforce has seen it
static void *volatile g_scope_decl;
static volatile ULONGLONG g_scope_drawn_at;  // the scope's image was last placed
static ULONGLONG g_lb_began;                 // the game last began forcing the bars
static int16_t *g_scope_pos[SCOPE_STAGES], g_scope_pos0[SCOPE_STAGES][6];
static int g_scope_nkeys[SCOPE_STAGES], g_scope_npos;
static void *g_scope_stage_list;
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

// the scope decl's stage positions, and the game's values to put back
static void scope_find_positions(uint8_t *decl) {
    uint8_t **stages = nullptr;
    int n = 0;
    g_scope_npos = 0;
    if (!modkit::read(decl + DECL_STAGES, &stages) || !modkit::read(decl + DECL_NSTAGES, &n) || n < 0) return;
    g_scope_stage_list = stages;
    for (int i = 0; i < n && i < SCOPE_STAGES; i++) {
        uint8_t *stage = nullptr, *prt = nullptr, *ui = nullptr, use[2];
        if (!modkit::read(stages + i, &stage) || !modkit::read(stage, &prt) || !modkit::read(prt + PRT_UI, &ui) || !ui)
            continue;
        if (!modkit::read(ui, g_scope_pos0[g_scope_npos], 12) || !modkit::read(ui + UI_USE_KEYS, use, 2)) continue;
        g_scope_nkeys[g_scope_npos] = use[1] ? 3 : use[0] ? 2 : 1;  // useKey2, useKey3
        g_scope_pos[g_scope_npos++] = (int16_t *)ui;
    }
}

// each stage at the layout's centre plus its offset times k (1 puts back the game's)
static void scope_place_stages(float k) {
    for (int i = 0; i < g_scope_npos; i++)
        for (int j = 0; j < 2 * g_scope_nkeys[i]; j++) {
            float c = j & 1 ? 360.0f : 640.0f, v = c + (g_scope_pos0[i][j] - c) * k;
            g_scope_pos[i][j] = (int16_t)(v < 0 ? v - 0.5f : v + 0.5f);
        }
}

// on the scope's effect, each time it is placed: the stretch flag on its decl (once); then, while the letterbox is
// off and no bars are drawn (when the game's own height stretch applies), the same scale on its render model's
// width and its stage positions, else the game's
static void scope_fill(uint8_t *effect, int letterbox) {
    uint8_t *decl = nullptr, *model = nullptr;
    if (!modkit::read(effect + EFFECT_DECL, &decl) || !decl) return;
    void *list = nullptr;
    modkit::read(decl + DECL_STAGES, &list);
    // a decl not seen before, or one loaded again in its place (its flag clear, or a new stage list)
    if (decl != g_scope_decl || !(decl[DECL_FLAGS] & 2) || list != g_scope_stage_list) {
        char name[48];
        element_name(effect, 1, name, sizeof name);
        if (strcmp(name, SCOPE_DECL)) return;
        decl[DECL_FLAGS] |= 2;
        scope_find_positions(decl);
        g_scope_decl = decl;
        modkit::log::line(1, "scope image stretched to the screen's height (%d stages)", g_scope_npos);
    }
    g_scope_drawn_at = GetTickCount64();
    float k = letterbox == 0 && g_lb_ctl && g_lb_ctl[0] == 0 ? SCOPE_STRETCH : 1.0f;
    scope_place_stages(k);
    if (!modkit::read(effect + EFFECT_MODEL, &model) || !model) return;
    memcpy(model + MODEL_SCALE_X, &k, 4);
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
    bool bars_up = camera::scoped() && !g_scope_bars_off;  // the scope's bars are showing: the HUD goes back under them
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

// every placement through the four redirected calls: the game's Calc, then the scope's stretch and the HUD rule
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
    if (kind != 0 && g_scope_bars_off) scope_fill((uint8_t *)element, letterbox);
    int moved;
    float raise = place(calc, flags, in, out, element, kind, frame, letterbox, g_settings, &moved);
    if (modkit::log::on(1))
        note_ui((const float *)calc, flags, in, out, element, kind, frame, letterbox, raise, moved);
}

// the game's forced letterbox: once a frame its update calls the force function, which, with the letterbox off, still
// decides to show bars on the title screens and in some player states, the rifle scope among them (forced from two
// frames after the camera enters a scope mode until one frame after it leaves). a forcing that starts while the camera
// is scoped, within SCOPE_WINDOW_MS of entering a scope mode, is the scope's: the hook leaves the bars gone until the
// game stops forcing them. any other (the title screens) is left alone, even if the scope state went stale.
// fullscreen_scope = 0 (ini) keeps the game's bars.
static void h_lbforce(uint8_t *ctl, float now) {
    static int last = -1, game_forced, scopes;
    o_lbforce(ctl, now);
    g_lb_ctl = ctl;
    int letterbox = g_letterbox ? *g_letterbox : 1, forced = ctl[1], cleared = 0;
    ULONGLONG t = GetTickCount64();
    if (forced && !game_forced) {
        scopes = camera::scoped() && t - camera::scoped_at() < SCOPE_WINDOW_MS;
        g_lb_began = t;
    }
    game_forced = forced;
    // only while the scope's image is being drawn (or as a scope begins, before it is): the game keeps forcing the
    // bars without a break from the scope into the pause screen and on to the title, and those keep their bars
    bool looking = t - g_scope_drawn_at < SCOPE_DRAWN_MS || t - g_lb_began < SCOPE_START_MS;
    if (letterbox == 0 && forced && scopes && looking) {
        int gone = 2;
        ctl[0] = 0, ctl[1] = 0;
        memcpy(ctl + 4, &gone, 4);
        cleared = 1;
    }
    int cur = forced | camera::scoped() << 1 | cleared << 2;
    if (cur != last && modkit::log::on(2))
        modkit::log::line(2, "letterbox forced %d, camera %s, %s", forced, camera::scoped() ? "scoped" : "not scoped",
                          cleared ? "bars removed" : "left as the game has it");
    last = cur;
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

bool install_scope(uint8_t *base, const Settings &) {
    g_letterbox = (const volatile int *)(base + RVA_LETTERBOX);
    o_lbforce = (lbforce_fn)(void *)(base + RVA_LB_FORCE);
    g_scope_bars_off = modkit::redirect_call(base + RVA_LB_FORCE_CALL, (const void *)h_lbforce);
    modkit::log::line(1, g_scope_bars_off ? "full-screen scope on"
                                          : "couldn't redirect the letterbox call; scope as the game has it");
    return g_scope_bars_off;
}

}  // namespace tew::hud
