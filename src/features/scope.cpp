// SPDX-License-Identifier: MIT

// scope.cpp: the rifle scope full-screen, without the game's letterbox bars
//
// with the letterbox off the game still forces bars while the rifle scope is up, and the scope's image is drawn for
// the letterboxed frame. the forced letterbox's call is redirected so the bars stay gone while the scope's image is
// drawn, and the image, which reaches the screen through the UI placement calls hud.cpp redirects, is stretched to
// the screen's height.

#include "features/scope.h"

#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <string.h>

#include "features/camera.h"
#include "core/game.h"
#include "arc-modkit/hook.h"
#include "arc-modkit/log.h"
#include "arc-modkit/mem.h"

namespace tew::scope {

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

typedef void (*lbforce_fn)(uint8_t *ctl, float now);

static const volatile int *g_letterbox;
static lbforce_fn o_lbforce;
static volatile bool g_full_screen;      // the letterbox hook is in
static volatile uint8_t *g_lb_ctl;       // the forced letterbox's controller, once h_lbforce has seen it
static void *volatile g_scope_decl;
static volatile ULONGLONG g_scope_drawn_at;  // the scope's image was last placed
static ULONGLONG g_lb_began;                 // the game last began forcing the bars
static int16_t *g_scope_pos[SCOPE_STAGES], g_scope_pos0[SCOPE_STAGES][6];
static int g_scope_nkeys[SCOPE_STAGES], g_scope_npos;
static void *g_scope_stage_list;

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

// on each effect the UI calls place, for the scope's: the stretch flag on its decl (once); then, while the letterbox is
// off and no bars are drawn (when the game's own height stretch applies), the same scale on its render model's
// width and its stage positions, else the game's
void effect_placed(uint8_t *effect, int letterbox) {
    uint8_t *decl = nullptr, *model = nullptr;
    if (!modkit::read(effect + EFFECT_DECL, &decl) || !decl) return;
    void *list = nullptr;
    modkit::read(decl + DECL_STAGES, &list);
    // a decl not seen before, or one loaded again in its place (its flag clear, or a new stage list)
    if (decl != g_scope_decl || !(decl[DECL_FLAGS] & 2) || list != g_scope_stage_list) {
        char name[48] = "";
        void *text = nullptr;
        if (modkit::read(decl + DECL_NAME, &text)) modkit::read_text(text, name, sizeof name);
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

bool full_screen() { return g_full_screen; }

bool install(uint8_t *base, const Settings &) {
    g_letterbox = (const volatile int *)(base + RVA_LETTERBOX);
    o_lbforce = (lbforce_fn)(void *)(base + RVA_LB_FORCE);
    g_full_screen = modkit::redirect_call(base + RVA_LB_FORCE_CALL, (const void *)h_lbforce);
    modkit::log::line(1, g_full_screen ? "full-screen scope on"
                                          : "couldn't redirect the letterbox call; scope as the game has it");
    return g_full_screen;
}

}  // namespace tew::scope
