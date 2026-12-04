// SPDX-License-Identifier: MIT

// crosshair_test.cpp: visibility during gun raises, lowering blends, and unavailable animation data

#include "features/camera.cpp"
#include "features/crosshair.cpp"

#include "../fakes.h"
#include "arc-modkit/test.h"

using namespace tew;
using modkit::test::check;

static bool eligible;
static unsigned active_tags;
static bool game_allows(void *) { return eligible; }
static bool tagged(void *, uint16_t tag) { return (active_tags & tag) != 0; }

static void setup_player(uint8_t *player) {
    const uint16_t tags[] = {1, 2, 4};  // high aim, hip-fire raise, lowered
    memcpy(player + BODY_HIGH_TAG, tags, sizeof tags);
    crosshair::o_allowed = game_allows;
    crosshair::has_tag = tagged;
    void *vtable = player;
    memcpy(player, &vtable, sizeof vtable);
    memcpy(player + PLAYER_ANIMATION + ANIM_MODEL, &vtable, sizeof vtable);
    memcpy(player + MODEL_NETWORK, &vtable, sizeof vtable);
    memcpy(player + NETWORK_TAG_TABLE, &vtable, sizeof vtable);
    crosshair::player_vtable = vtable;
    eligible = true;
    camera::g_scoped = false;
}

static void scope_keeps_the_game_visibility_during_a_reload() {
    uint8_t player[0x2000]{};
    setup_player(player);
    active_tags = 4;
    camera::g_scoped = true;
    check(crosshair::allowed(player), "the rifle reload pose leaves the active scope visible");
    eligible = false;
    check(!crosshair::allowed(player), "the game can still hide the scope");
    camera::g_scoped = false;
    eligible = true;
    check(!crosshair::allowed(player), "lowering a gun outside the scope still hides the crosshair");
}

static void crosshair_follows_posture_only_when_the_game_would_show_it() {
    uint8_t player[0x2000]{};
    setup_player(player);
    void *vtable = player;
    for (unsigned bits = 0; bits < 8; ++bits) {
        active_tags = bits;
        check(crosshair::allowed(player) == (bits != 4), "hide only in a confirmed lowered pose");
    }
    eligible = false;
    active_tags = 3;
    check(!crosshair::allowed(player), "the game can hide a raised gun's reticle");
    eligible = true;
    active_tags = 4;
    crosshair::player_vtable = nullptr;
    check(crosshair::allowed(player), "other player types keep their own HUD");
    crosshair::player_vtable = vtable;
    memset(player + NETWORK_TAG_TABLE, 0, sizeof vtable);
    check(crosshair::allowed(player), "a player without an animation graph keeps the original visibility");
    memcpy(player + NETWORK_TAG_TABLE, &vtable, sizeof vtable);
    uint16_t invalid = 0xffff;
    memcpy(player + BODY_HIGH_TAG, &invalid, sizeof invalid);
    check(crosshair::allowed(player), "unknown animation tags keep the original visibility");
}

static void crosshair_installs_only_on_the_verified_hud_call() {
    uint8_t *base = new_image(RVA_PLAYER_VTABLE + 0x1000);
    check(!crosshair::install(base), "a different game build is refused");
    memcpy(base + RVA_SIGHT_ALLOWED, SIG_SIGHT_ALLOWED, sizeof SIG_SIGHT_ALLOWED);
    memcpy(base + RVA_ANIM_HAS_TAG, SIG_ANIM_HAS_TAG, sizeof SIG_ANIM_HAS_TAG);
    put_sig_call(base, RVA_SIGHT_ALLOWED_CALL, SIG_SIGHT_CALL, sizeof SIG_SIGHT_CALL, RVA_SIGHT_ALLOWED);
    check(crosshair::install(base) &&
              call_reaches(base + RVA_SIGHT_ALLOWED_CALL, (const void *)crosshair::allowed),
          "only the sighting HUD's visibility call is redirected");
    VirtualFree(base, 0, MEM_RELEASE);
}

static const modkit::test::Case CASES[] = {
    CASE(crosshair_follows_posture_only_when_the_game_would_show_it),
    CASE(scope_keeps_the_game_visibility_during_a_reload),
    CASE(crosshair_installs_only_on_the_verified_hud_call),
};

int main(int argc, char **argv) { return modkit::test::run(CASES, argc, argv); }
