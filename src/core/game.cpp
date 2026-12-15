// SPDX-License-Identifier: MIT

// game.cpp: the checks that the running game holds the code the mod patches (see game.h)

#include "core/game.h"

#include "arc-modkit/check.h"

namespace tew {

bool code_matches(const uint8_t *base) {
    return modkit::bytes_at(base, RVA_BLEND, SIG_BLEND) && modkit::bytes_at(base, RVA_SET, SIG_SET) &&
           modkit::call_matches(base, RVA_BLEND_CALL, SIG_BLEND_CALL, RVA_BLEND) &&
           modkit::call_matches(base, RVA_SET_CALL, SIG_SET_CALL, RVA_SET);
}

bool crosshair_code_matches(const uint8_t *base) {
    return modkit::bytes_at(base, RVA_SIGHT_ALLOWED, SIG_SIGHT_ALLOWED) &&
           modkit::bytes_at(base, RVA_ANIM_HAS_TAG, SIG_ANIM_HAS_TAG) &&
           modkit::call_matches(base, RVA_SIGHT_ALLOWED_CALL, SIG_SIGHT_CALL, RVA_SIGHT_ALLOWED);
}

bool hud_code_matches(const uint8_t *base) {
    return modkit::bytes_at(base, RVA_CALC, SIG_CALC) && modkit::bytes_at(base, RVA_UI_RENDER, SIG_UI_RENDER) &&
           modkit::call_matches(base, RVA_UI_SPRITE, SIG_UI_SPRITE, RVA_CALC) &&
           modkit::call_matches(base, RVA_UI_FX1, SIG_UI_FX1, RVA_CALC) &&
           modkit::call_matches(base, RVA_UI_FX2, SIG_UI_FX2, RVA_CALC) &&
           modkit::call_matches(base, RVA_UI_FX3, SIG_UI_FX3, RVA_CALC);
}

bool lb_code_matches(const uint8_t *base) {
    return modkit::bytes_at(base, RVA_LB_FORCE, SIG_LB_FORCE) &&
           modkit::call_matches(base, RVA_LB_FORCE_CALL, SIG_LB_FORCE_CALL, RVA_LB_FORCE);
}

bool game_state_code_matches_at(const uint8_t *base, uint64_t loaded_at) {
    uint64_t slot;
    if (!modkit::bytes_at(base, RVA_DIFFICULTY, SIG_DIFFICULTY) ||
        !modkit::bytes_at(base, RVA_GAME_TYPE, SIG_GAME_TYPE))
        return false;
    if (!modkit::read(base + RVA_GAME_VTABLE + 8 * SLOT_DIFFICULTY, &slot) || slot != loaded_at + RVA_DIFFICULTY)
        return false;
    return modkit::read(base + RVA_GAME_VTABLE + 8 * SLOT_GAME_TYPE, &slot) && slot == loaded_at + RVA_GAME_TYPE;
}

bool stamina_code_matches_at(const uint8_t *base, uint64_t loaded_at) {
    return game_state_code_matches_at(base, loaded_at) && modkit::bytes_at(base, RVA_STAMINA_ADD, SIG_STAMINA_ADD) &&
           modkit::call_matches(base, RVA_STAMINA_ADD_CALL, SIG_STAMINA_ADD_CALL, RVA_STAMINA_ADD);
}

bool accuracy_code_matches_at(const uint8_t *base, uint64_t loaded_at) {
    return game_state_code_matches_at(base, loaded_at) && modkit::bytes_at(base, RVA_CONE_SCALE, SIG_CONE_SCALE);
}

bool skill_code_matches(const uint8_t *base) {
    uint8_t lea[7];
    int32_t rel;
    if (!modkit::bytes_at(base, RVA_SKILL_KEY, SIG_SKILL_KEY)) return false;
    if (!modkit::read(base + RVA_SKILL_KEY_FMT, lea, 7) || lea[0] != 0x48 || lea[1] != 0x8d || lea[2] != 0x15)
        return false;
    memcpy(&rel, lea + 3, 4);
    if (RVA_SKILL_KEY_FMT + 7 + (uint32_t)rel != RVA_SKILL_FMT) return false;
    return modkit::bytes_at(base, RVA_SKILL_FMT, (const uint8_t *)SKILL_FMT, sizeof SKILL_FMT);
}

// the game time's slot, jump and timer, so the time is the 64-bit microseconds at GAME_TIME_US
static bool game_time_matches_at(const uint8_t *base, uint64_t loaded_at) {
    uint64_t slot;
    uint32_t to;
    if (!modkit::bytes_at(base, RVA_GAME_TIME, SIG_GAME_TIME) || !modkit::bytes_at(base, RVA_TIME_MS, SIG_TIME_MS))
        return false;
    if (!modkit::read(base + RVA_GAME_VTABLE + 8 * SLOT_GAME_TIME, &slot) || slot != loaded_at + RVA_GAME_TIME)
        return false;
    return modkit::rel32_target(base, RVA_GAME_TIME + sizeof SIG_GAME_TIME - 1, &to) && to == RVA_TIME_MS;
}

bool drain_code_matches_at(const uint8_t *base, uint64_t loaded_at) {
    uint64_t slot;
    if (!modkit::bytes_at(base, RVA_PLAYER_DAMAGE, SIG_PLAYER_DAMAGE)) return false;
    static const uint32_t vtables[] = {RVA_PLAYER_VTABLE, RVA_BOXMAN_VTABLE};
    for (uint32_t vt : vtables)
        if (!modkit::read(base + vt + 8 * SLOT_DAMAGE, &slot) || slot != loaded_at + RVA_PLAYER_DAMAGE) return false;
    return game_time_matches_at(base, loaded_at);
}

bool buffer_code_matches_at(const uint8_t *base, uint64_t loaded_at) {
    return modkit::bytes_at(base, RVA_SET_USERCMD, SIG_SET_USERCMD) && modkit::bytes_at(base, RVA_SPREAD, SIG_SPREAD) &&
           modkit::call_matches(base, RVA_SPREAD_CALL, SIG_SPREAD_CALL, RVA_SPREAD) &&
           modkit::bytes_at(base, RVA_IN_HAND, SIG_IN_HAND) && modkit::bytes_at(base, RVA_AS_WEAPON, SIG_AS_WEAPON) &&
           game_time_matches_at(base, loaded_at);
}

}  // namespace tew
