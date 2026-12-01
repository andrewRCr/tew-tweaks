// SPDX-License-Identifier: MIT

// game.hpp: every address, structure offset and byte signature of the game build the mod supports.
//
// The Evil Within's Steam build (EvilWithin.exe with PE timestamp 0x5566c3d1), and the checks that the running game
// holds the code the mod expects. A game update touches this file. Addresses are relative to the image's base (RVAs).
#pragma once

#include <stddef.h>
#include <stdint.h>

namespace tew {

/// The supported build's PE timestamp.
inline constexpr uint32_t EXPECT_TIMESTAMP = 0x5566c3d1u;

// ---- Camera (camera.cpp) -----------------------------------------------------------------------------------------

inline constexpr uint32_t RVA_BLEND = 0x9125a0u;       ///< idPlayerView: blend toward a mode entry (this, entry)
inline constexpr uint32_t RVA_SET = 0x912700u;         ///< idPlayerView: set a mode entry at once (this, entry)
inline constexpr uint32_t RVA_BLEND_CALL = 0x9131a5u;  ///< the blend's one call, in the mode change
inline constexpr uint32_t RVA_SET_CALL = 0x911f06u;    ///< the set's one call

/// A mode entry (idDeclPlayerViewPref::Detail, 0x60 bytes): +0x00 usageName (idStr: +0x00 length, +0x08 text),
/// +0x28 viewingAngle (horizontal degrees), +0x2c height, +0x30 slide, +0x34 distance, +0x4c blend time (ms).
inline constexpr int ENTRY_SIZE = 0x60;
inline constexpr int ENTRY_FOV = 0x28;       ///< a mode entry's viewingAngle
inline constexpr int ENTRY_DISTANCE = 0x34;  ///< a mode entry's distance

/// The blend's first bytes.
inline constexpr uint8_t SIG_BLEND[] = {0x48, 0x89, 0x5c, 0x24, 0x08, 0x48, 0x89, 0x74, 0x24, 0x10, 0x57,
                                        0x48, 0x83, 0xec, 0x40, 0x8b, 0x5a, 0x54, 0xf3, 0x0f, 0x10, 0x52,
                                        0x28, 0x48, 0x8b, 0xf9, 0x48, 0x81, 0xc1, 0x10, 0x03, 0x00, 0x00};
/// The set's first bytes.
inline constexpr uint8_t SIG_SET[] = {0x48, 0x89, 0x5c, 0x24, 0x08, 0x48, 0x89, 0x74, 0x24, 0x10, 0x57, 0x48,
                                      0x83, 0xec, 0x40, 0x8b, 0x81, 0x1c, 0x03, 0x00, 0x00, 0x48, 0x8b, 0xf1,
                                      0x0f, 0x29, 0x74, 0x24, 0x30, 0xf3, 0x0f, 0x10, 0x72, 0x28};
/// The blend's call with the 8 bytes before it (lea rdx, entry; mov rcx, rdi).
inline constexpr uint8_t SIG_BLEND_CALL[] = {0x48, 0x8d, 0x54, 0x24, 0x30, 0x48, 0x8b, 0xcf, 0xe8};
/// The set's call with the 8 bytes before it.
inline constexpr uint8_t SIG_SET_CALL[] = {0x00, 0x48, 0x8d, 0x55, 0x87, 0x48, 0x8b, 0xcf, 0xe8};

// ---- UI placement (hud.cpp) --------------------------------------------------------------------------------------

inline constexpr uint32_t RVA_CALC = 0xa1710u;         ///< tngUI::uiAlignCalculator::Calc
inline constexpr uint32_t RVA_UI_SPRITE = 0x373524u;   ///< Calc's call in idSWF's sprite render; record in rsi
inline constexpr uint32_t RVA_UI_FX1 = 0x8e6b0bu;      ///< Calc's first call in tngUIEffect; effect in r14
inline constexpr uint32_t RVA_UI_FX2 = 0x8e7a25u;      ///< Calc's second call in tngUIEffect; effect in rdi
inline constexpr uint32_t RVA_UI_FX3 = 0x8e83f8u;      ///< Calc's third call in tngUIEffect; effect in rbx
inline constexpr uint32_t RVA_LETTERBOX = 0x2820b48u;  ///< r_letterBoxMode's integer value (0 = off)
// Not patched, for reference: the particle code's height stretch for a decl with flag bit 1 at +0xc1 is at RVA
// 0x1548a3, and its factor (1.40625) at RVA 0x14b6658 (see hud.cpp's scope).

/// The sprite render, which keeps its idSWF* (this) at [rbp + 0x4890]; an idSWF starts with a pointer to its file
/// name.
inline constexpr uint32_t RVA_UI_RENDER = 0x372980u;
inline constexpr int RENDER_THIS = 0x4890;  ///< the sprite render's idSWF*, from its frame (rbp)

/// A sprite record: +0x38 its idSWFSpriteInstance, whose +0x60 points to its name. An effect: +0x80 its
/// tngDeclParticle (+0x8 its name; +0x68 its stage list and +0x70 their count; +0xc1 flags), +0x88 its render model
/// (x, y, z scale at +0x110). A stage: +0 tngPrt_t, whose +0x60 is a tngPrtUi_t: positions 1-3 as x, y shorts, then
/// useKey2 and useKey3 (bytes at +14 and +15).
inline constexpr int SPRITE_INSTANCE = 0x38;
inline constexpr int INSTANCE_NAME = 0x60;   ///< idSWFSpriteInstance: its name
inline constexpr int EFFECT_DECL = 0x80;     ///< an effect's tngDeclParticle
inline constexpr int EFFECT_MODEL = 0x88;    ///< an effect's render model
inline constexpr int DECL_NAME = 0x8;        ///< tngDeclParticle: its name
inline constexpr int DECL_STAGES = 104;      ///< tngDeclParticle: its stage list
inline constexpr int DECL_NSTAGES = 112;     ///< tngDeclParticle: its stage count
inline constexpr int DECL_FLAGS = 0xc1;      ///< tngDeclParticle: flags (bit 1: stretched with no bars)
inline constexpr int MODEL_SCALE_X = 0x114;  ///< render model: its x scale
inline constexpr int PRT_UI = 0x60;          ///< tngPrt_t: its tngPrtUi_t
inline constexpr int UI_USE_KEYS = 14;       ///< tngPrtUi_t: useKey2 and useKey3

/// Calc's first bytes.
inline constexpr uint8_t SIG_CALC[] = {0x49, 0x8b, 0x00, 0x49, 0x89, 0x01, 0xf3, 0x0f, 0x10,
                                       0x41, 0x08, 0xf3, 0x0f, 0x11, 0x44, 0x24, 0x08};
/// The sprite render's first bytes.
inline constexpr uint8_t SIG_UI_RENDER[] = {0x4c, 0x89, 0x4c, 0x24, 0x20, 0x4c, 0x89, 0x44, 0x24, 0x18, 0x48,
                                            0x89, 0x54, 0x24, 0x10, 0x48, 0x89, 0x4c, 0x24, 0x08, 0x55, 0x53,
                                            0x56, 0x57, 0x48, 0x8d, 0xac, 0x24, 0x98, 0xb7, 0xff, 0xff};
/// The sprite render's call to Calc with the 12 bytes before it.
inline constexpr uint8_t SIG_UI_SPRITE[] = {0x40, 0x4c, 0x8d, 0x45, 0xb8, 0x48, 0x8b,
                                            0x0d, 0x9c, 0x37, 0x8b, 0x01, 0xe8};
/// The effect's first call to Calc with the 12 bytes before it.
inline constexpr uint8_t SIG_UI_FX1[] = {0x80, 0x3f, 0xf3, 0x0f, 0x11, 0x45, 0xc7, 0xf3, 0x0f, 0x11, 0x4d, 0xcb, 0xe8};
/// The effect's second call to Calc with the 12 bytes before it.
inline constexpr uint8_t SIG_UI_FX2[] = {0x00, 0x00, 0x80, 0x3f, 0xc7, 0x44, 0x24, 0x3c, 0x00, 0x00, 0x80, 0x3f, 0xe8};
/// The effect's third call to Calc with the 12 bytes before it.
inline constexpr uint8_t SIG_UI_FX3[] = {0x00, 0x00, 0x80, 0x3f, 0xc7, 0x44, 0x24, 0x2c, 0x00, 0x00, 0x80, 0x3f, 0xe8};

/// The forced letterbox, called once a frame by its update (RVA 0x20fdc0). The controller it fills: +0 bars on,
/// +1 forced, +4 state (0 shown, 1 fading out, 2 gone).
inline constexpr uint32_t RVA_LB_FORCE = 0x20ff10u;
inline constexpr uint32_t RVA_LB_FORCE_CALL = 0x20fdd1u;  ///< its one call, in the update
/// The forced letterbox's first bytes.
inline constexpr uint8_t SIG_LB_FORCE[] = {0x40, 0x53, 0x57, 0x41, 0x55, 0x41, 0x56, 0x41,
                                           0x57, 0x48, 0x83, 0xec, 0x30, 0x83, 0x3d};
/// Its call with the 6 bytes before it.
inline constexpr uint8_t SIG_LB_FORCE_CALL[] = {0x48, 0x8b, 0xd9, 0x0f, 0x28, 0xf1, 0xe8};

// ---- The game's state (game_state.cpp) ---------------------------------------------------------------------------

inline constexpr uint32_t RVA_GAME = 0x9ab3af0u;         ///< the idGameLocal pointer
inline constexpr uint32_t RVA_GAME_VTABLE = 0x15d0268u;  ///< idGameLocal's vtable
inline constexpr uint32_t RVA_DIFFICULTY = 0x79cb00u;    ///< its slot 0x570: 0 Casual, 1 Survival, 2 Nightmare, 3 AKUMU
inline constexpr uint32_t RVA_GAME_TYPE = 0x79d440u;     ///< its slot 0x5b8: 0 the main story, others the DLCs
inline constexpr int SLOT_DIFFICULTY = 0x570 / 8;        ///< the difficulty function's vtable slot
inline constexpr int SLOT_GAME_TYPE = 0x5b8 / 8;         ///< the game-type function's vtable slot
/// The difficulty function's first bytes.
inline constexpr uint8_t SIG_DIFFICULTY[] = {0x40, 0x53, 0x48, 0x83, 0xec, 0x20, 0x8b, 0x1d, 0x4c, 0x99,
                                             0x31, 0x09, 0x85, 0xdb, 0x78, 0x23, 0x83, 0xfb, 0x04, 0x7c};
/// The game-type function's first bytes.
inline constexpr uint8_t SIG_GAME_TYPE[] = {0x48, 0x89, 0x5c, 0x24, 0x08, 0x57, 0x48, 0x83, 0xec, 0x20, 0x48,
                                            0x8b, 0x01, 0x48, 0x8b, 0xf9, 0xff, 0x90, 0xf8, 0x05, 0x00, 0x00};

// ---- Stamina and the upgrade screen (stamina.cpp) ----------------------------------------------------------------

inline constexpr uint32_t RVA_STAMINA_ADD = 0x964320u;  ///< idPlayer: the stamina upgrade's added seconds (this)
/// Its call in the player's sprint setup (RVA 0x7f52a0, idPlayer's vtable slot 244).
inline constexpr uint32_t RVA_STAMINA_ADD_CALL = 0x7f52c4u;
inline constexpr int PLAYER_UPGRADES = 0x8b08;       ///< idPlayer: the loaded tngDeclPlayerUpgrade
inline constexpr int PLAYER_STAMINA_LEVEL = 0x8b28;  ///< idPlayer: levelSettings.staminaLevel (1 to 5)
inline constexpr int DECL_STAMINA_LIST = 0xa8;       ///< tngDeclPlayerUpgrade: staminaLv's list
inline constexpr int DECL_STAMINA_NUM = 0xb0;        ///< tngDeclPlayerUpgrade: staminaLv's count
/// The stamina function, whole.
inline constexpr uint8_t SIG_STAMINA_ADD[] = {0x48, 0x8b, 0x81, 0x08, 0x8b, 0x00, 0x00, 0x83, 0xb8, 0xb0,
                                              0x00, 0x00, 0x00, 0x00, 0x7e, 0x15, 0x48, 0x63, 0x89, 0x28,
                                              0x8b, 0x00, 0x00, 0x48, 0x8b, 0x80, 0xa8, 0x00, 0x00, 0x00,
                                              0xf3, 0x0f, 0x10, 0x44, 0x88, 0xfc, 0xc3};
/// Its call with the 8 bytes before it.
inline constexpr uint8_t SIG_STAMINA_ADD_CALL[] = {0x48, 0x8b, 0xcf, 0x3b, 0xd8, 0x0f, 0x94, 0xc3, 0xe8};

/// The upgrade screen's key function: (menu, suffix 0 value / 1 percent / 2 increase, item, level - 1, sub).
inline constexpr uint32_t RVA_SKILL_KEY = 0x958b80u;
inline constexpr uint32_t RVA_SKILL_KEY_FMT = 0x958c56u;  ///< its lea of the key's format
inline constexpr uint32_t RVA_SKILL_FMT = 0x1610768u;     ///< the key's format
inline constexpr uint32_t RVA_SYS_LANG = 0x2140cc0u;      ///< the sys_lang cvar; its value's text pointer at +8
/// The key function's first bytes.
inline constexpr uint8_t SIG_SKILL_KEY[] = {0x48, 0x89, 0x5c, 0x24, 0x08, 0x48, 0x89, 0x6c, 0x24, 0x10, 0x48,
                                            0x89, 0x74, 0x24, 0x18, 0x48, 0x89, 0x7c, 0x24, 0x20, 0x41, 0x54,
                                            0x41, 0x55, 0x41, 0x57, 0x48, 0x83, 0xec, 0x30, 0x49, 0x63};
/// The key's format, as the game holds it.
inline constexpr char SKILL_FMT[] = "#str_skillmenu_text_%s_lv%d_%s";

// ---- Damage to the player (drain.cpp) ----------------------------------------------------------------------------

/// The player's Damage: (this, ?, ?, idDeclDamage*, three more on the stack); returns the amount dealt in xmm0.
inline constexpr uint32_t RVA_PLAYER_DAMAGE = 0x7ed120u;
inline constexpr uint32_t RVA_PLAYER_VTABLE = 0x15d4b78u;  ///< idPlayer's vtable
inline constexpr uint32_t RVA_BOXMAN_VTABLE = 0x16a6ec8u;  ///< idDlcBoxman2Player's (The Executioner), the same Damage
inline constexpr int SLOT_DAMAGE = 0x280 / 8;              ///< Damage's vtable slot in both
inline constexpr int DECL_IGNORE_SKIP = 0xc7;              ///< idDeclDamage: ignoreContinuousDamageSkip (bool)
/// idGameLocal's slot 0x110, the game's time in milliseconds: a jump to RVA_TIME_MS with this + 0x8b128, its timer.
inline constexpr uint32_t RVA_GAME_TIME = 0x79cb80u;
inline constexpr uint32_t RVA_TIME_MS = 0x647e0u;  ///< a timer's time in ms: its microseconds (+8, 64-bit) / 1000
inline constexpr int SLOT_GAME_TIME = 0x110 / 8;   ///< the game time's slot in idGameLocal's vtable
inline constexpr int GAME_TIME_US = 0x8b130;       ///< idGameLocal: the game's time in microseconds (64-bit)
/// Damage's first bytes.
inline constexpr uint8_t SIG_PLAYER_DAMAGE[] = {0x48, 0x8b, 0xc4, 0x4c, 0x89, 0x40, 0x18,
                                                0x48, 0x89, 0x50, 0x10, 0x55, 0x56, 0x57};
/// The game time's jump: add rcx, 0x8b128, then the jmp's e9.
inline constexpr uint8_t SIG_GAME_TIME[] = {0x48, 0x81, 0xc1, 0x28, 0xb1, 0x08, 0x00, 0xe9};
/// The timer's ms: mov r8, [rcx + 8], then the divide by 1000's constant.
inline constexpr uint8_t SIG_TIME_MS[] = {0x4c, 0x8b, 0x41, 0x08, 0x48, 0xb8, 0x77, 0xbe,
                                          0x9f, 0x1a, 0x2f, 0xdd, 0x24, 0x06, 0x49, 0xf7};

// ---- Checks (game.cpp) -------------------------------------------------------------------------------------------

/// The camera's two functions and their calls, each call aimed at its function.
bool code_matches(const uint8_t *base);
/// Calc and its four callers, each aimed at it, and the sprite render's start.
bool hud_code_matches(const uint8_t *base);
/// The forced letterbox's function and its one call.
bool lb_code_matches(const uint8_t *base);
/// The stamina function and its call, the two game functions, and idGameLocal's vtable slots pointing at them.
/// @param loaded_at where the image was loaded when the slots were written, since they hold absolute addresses (in
///   the game, base)
bool stamina_code_matches_at(const uint8_t *base, uint64_t loaded_at);
/// stamina_code_matches_at for the image as loaded at base: the running game.
inline bool stamina_code_matches(const uint8_t *base) { return stamina_code_matches_at(base, (uint64_t)base); }
/// The upgrade screen's key function, and its key format where it expects it.
bool skill_code_matches(const uint8_t *base);
/// The player's Damage, both vtable slots pointing at it, and the game time's slot, jump and timer, so the time is the
/// 64-bit microseconds at GAME_TIME_US.
/// @param loaded_at where the image was loaded when the slots were written (in the game, base)
bool drain_code_matches_at(const uint8_t *base, uint64_t loaded_at);
/// drain_code_matches_at for the image as loaded at base: the running game.
inline bool drain_code_matches(const uint8_t *base) { return drain_code_matches_at(base, (uint64_t)base); }

}  // namespace tew
