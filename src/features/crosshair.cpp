// SPDX-License-Identifier: MIT

// crosshair.cpp: the main-story reticle follows the character's gun posture
//
// tngHUD_Sighting uses one player visibility check for its gun effects. a hip-fire press can raise the gun before it
// fires or enters the aim camera. the body's animation tags distinguish that pose from a lowered gun, and can overlap
// during a blend. keep the reticle through the blend while either raised pose is active.

#include "features/crosshair.h"

#include "arc-modkit/hook.h"
#include "arc-modkit/log.h"
#include "arc-modkit/mem.h"
#include "core/game.h"
#include "features/camera.h"

namespace tew::crosshair {

using allowed_fn = bool (*)(void *);
using tag_fn = bool (*)(void *, uint16_t);
static allowed_fn o_allowed;
static tag_fn has_tag;
static const void *player_vtable;

static bool allowed(void *player) {
    if (!o_allowed(player)) return false;
    // this HUD also draws the rifle scope, which stays up while the reload animation lowers the gun
    if (camera::scoped()) return true;
    const void *vt = nullptr;
    uint16_t tags[3];
    auto *p = static_cast<uint8_t *>(player);
    if (!modkit::read(p, &vt) || vt != player_vtable || !modkit::read(p + BODY_HIGH_TAG, tags, sizeof tags) ||
        tags[0] == 0xffff || tags[1] == 0xffff || tags[2] == 0xffff) return true;
    auto *anim = p + PLAYER_ANIMATION;
    const uint8_t *model = nullptr, *network = nullptr;
    const void *table = nullptr;
    if (!modkit::read(anim + ANIM_MODEL, &model) || !model ||
        !modkit::read(model + MODEL_NETWORK, &network) || !network ||
        !modkit::read(network + NETWORK_TAG_TABLE, &table) || !table) return true;
    bool visible = !has_tag(anim, tags[2]) || has_tag(anim, tags[1]) || has_tag(anim, tags[0]);
    if (modkit::log::on(2)) {
        static LONG previous = -1;
        if (InterlockedExchange(&previous, visible) != visible)
            modkit::log::line(2, "crosshair: %s", visible ? "game controls visibility" : "hidden while lowered");
    }
    return visible;
}

bool install(uint8_t *base) {
    if (!crosshair_code_matches(base)) {
        modkit::log::line(1, "sighting HUD code differs from the supported version; crosshair unchanged");
        return false;
    }
    o_allowed = reinterpret_cast<allowed_fn>(base + RVA_SIGHT_ALLOWED);
    has_tag = reinterpret_cast<tag_fn>(base + RVA_ANIM_HAS_TAG);
    player_vtable = base + RVA_PLAYER_VTABLE;
    bool ok = modkit::redirect_call(base + RVA_SIGHT_ALLOWED_CALL, (const void *)allowed);
    modkit::log::line(1, ok ? "hide crosshair when gun lowered: on" : "couldn't redirect the sighting HUD; crosshair unchanged");
    return ok;
}

}  // namespace tew::crosshair
