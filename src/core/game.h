// SPDX-License-Identifier: MIT

// game.h: every address, structure offset and byte signature of the game build the mod supports
//
// the Evil Within's Steam build (EvilWithin.exe with PE timestamp 0x5566c3d1), and the checks that the running game
// holds the code the mod expects. a game update touches this file. addresses are relative to the image's base (RVAs).

#pragma once

#include <stddef.h>
#include <stdint.h>

namespace tew {

/// the supported build's PE timestamp
inline constexpr uint32_t EXPECT_TIMESTAMP = 0x5566c3d1u;

// ---- camera (camera.cpp) -----------------------------------------------------------------------------------------

inline constexpr uint32_t RVA_BLEND = 0x9125a0u;       ///< idPlayerView: blend toward a mode entry (this, entry)
inline constexpr uint32_t RVA_SET = 0x912700u;         ///< idPlayerView: set a mode entry at once (this, entry)
inline constexpr uint32_t RVA_BLEND_CALL = 0x9131a5u;  ///< the blend's one call, in the mode change
inline constexpr uint32_t RVA_SET_CALL = 0x911f06u;    ///< the set's one call

/// idPlayerView::prefDecl, the active idDeclPlayerViewPref (an idResource with its name at DECL_NAME)
inline constexpr int VIEW_PREF_DECL = 0x78;

/// a mode entry (idDeclPlayerViewPref::detail, 0x60 bytes): +0x00 usageName (idStr: +0x00 length, +0x08 text),
/// +0x28 viewingAngle (horizontal degrees), +0x2c height, +0x30 slide, +0x34 distance, +0x4c blend time (ms)
inline constexpr int ENTRY_SIZE = 0x60;
inline constexpr int ENTRY_FOV = 0x28;       ///< a mode entry's viewingAngle
inline constexpr int ENTRY_HEIGHT = 0x2c;    ///< a mode entry's height
inline constexpr int ENTRY_SLIDE = 0x30;     ///< a mode entry's side offset
inline constexpr int ENTRY_PIVOT = 0x3c;     ///< a mode entry's pivot distance
inline constexpr int ENTRY_DISTANCE = 0x34;  ///< a mode entry's distance

/// the blend's first bytes
inline constexpr uint8_t SIG_BLEND[] = {0x48, 0x89, 0x5c, 0x24, 0x08, 0x48, 0x89, 0x74, 0x24, 0x10, 0x57,
                                        0x48, 0x83, 0xec, 0x40, 0x8b, 0x5a, 0x54, 0xf3, 0x0f, 0x10, 0x52,
                                        0x28, 0x48, 0x8b, 0xf9, 0x48, 0x81, 0xc1, 0x10, 0x03, 0x00, 0x00};
/// the set's first bytes
inline constexpr uint8_t SIG_SET[] = {0x48, 0x89, 0x5c, 0x24, 0x08, 0x48, 0x89, 0x74, 0x24, 0x10, 0x57, 0x48,
                                      0x83, 0xec, 0x40, 0x8b, 0x81, 0x1c, 0x03, 0x00, 0x00, 0x48, 0x8b, 0xf1,
                                      0x0f, 0x29, 0x74, 0x24, 0x30, 0xf3, 0x0f, 0x10, 0x72, 0x28};
/// the blend's call with the 8 bytes before it (lea rdx, entry; mov rcx, rdi)
inline constexpr uint8_t SIG_BLEND_CALL[] = {0x48, 0x8d, 0x54, 0x24, 0x30, 0x48, 0x8b, 0xcf, 0xe8};
/// the set's call with the 8 bytes before it
inline constexpr uint8_t SIG_SET_CALL[] = {0x00, 0x48, 0x8d, 0x55, 0x87, 0x48, 0x8b, 0xcf, 0xe8};

// ---- sighting HUD (crosshair.cpp) --------------------------------------------------------------------------------

inline constexpr uint32_t RVA_SIGHT_ALLOWED_CALL = 0x983967;  ///< tngHUD_Sighting's visibility check on its player
inline constexpr uint32_t RVA_SIGHT_ALLOWED = 0x7b94d0;       ///< the player's original visibility check
inline constexpr uint32_t RVA_ANIM_HAS_TAG = 0x908cd0;        ///< whether an active Morpheme node carries the tag
inline constexpr int PLAYER_ANIMATION = 0x500;                ///< idPlayer's animation controller
inline constexpr int ANIM_MODEL = 0x8;                        ///< the animation controller's Morpheme model
inline constexpr int MODEL_NETWORK = 0xa8;                    ///< the model's animation network
inline constexpr int NETWORK_TAG_TABLE = 0xe0;                ///< node tags used by the animation tag query
inline constexpr int BODY_HIGH_TAG = 0x1b20;                  ///< BODY_AIMHIGH, BODY_AIMLOW and BODY_LOWER, three shorts
inline constexpr uint8_t SIG_SIGHT_CALL[] = {0x48, 0x8b, 0xcf, 0xe8};  ///< the HUD passes its idPlayer in rcx
inline constexpr uint8_t SIG_SIGHT_ALLOWED[] = {0x40, 0x57, 0x48, 0x83, 0xec, 0x20, 0x48, 0x89, 0x5c, 0x24, 0x30};
inline constexpr uint8_t SIG_ANIM_HAS_TAG[] = {0x48, 0x83, 0xec, 0x08, 0xb8, 0xff, 0xff, 0x00, 0x00, 0x44, 0x0f,
                                              0xb7, 0xca, 0x66, 0x3b, 0xd0, 0x75, 0x07};

// ---- UI placement (hud.cpp) --------------------------------------------------------------------------------------

inline constexpr uint32_t RVA_CALC = 0xa1710u;         ///< tngUI::uiAlignCalculator::Calc
inline constexpr uint32_t RVA_UI_SPRITE = 0x373524u;   ///< Calc's call in idSWF's sprite render; record in rsi
inline constexpr uint32_t RVA_UI_FX1 = 0x8e6b0bu;      ///< Calc's first call in tngUIEffect; effect in r14
inline constexpr uint32_t RVA_UI_FX2 = 0x8e7a25u;      ///< Calc's second call in tngUIEffect; effect in rdi
inline constexpr uint32_t RVA_UI_FX3 = 0x8e83f8u;      ///< Calc's third call in tngUIEffect; effect in rbx
inline constexpr uint32_t RVA_LETTERBOX = 0x2820b48u;  ///< r_letterBoxMode's integer value (0 = off)
// not patched, for reference: the particle code's height stretch for a decl with flag bit 1 at +0xc1 is at RVA
// 0x1548a3, and its factor (1.40625) at RVA 0x14b6658 (see hud.cpp's scope)

/// the sprite render, which keeps its idSWF* (this) at [rbp + 0x4890]; an idSWF starts with a pointer to its file
/// name
inline constexpr uint32_t RVA_UI_RENDER = 0x372980u;
inline constexpr int RENDER_THIS = 0x4890;  ///< the sprite render's idSWF*, from its frame (rbp)

/// a sprite record: +0x38 its idSWFSpriteInstance, whose +0x60 points to its name. an effect: +0x80 its
/// tngDeclParticle (+0x8 its name; +0x68 its stage list and +0x70 their count; +0xc1 flags), +0x88 its render model
/// (x, y, z scale at +0x110). a stage: +0 tngPrt_t, whose +0x60 is a tngPrtUi_t: positions 1-3 as x, y shorts, then
/// useKey2 and useKey3 (bytes at +14 and +15).
inline constexpr int SPRITE_INSTANCE = 0x38;
inline constexpr int INSTANCE_NAME = 0x60;   ///< idSWFSpriteInstance: its name
inline constexpr int EFFECT_DECL = 0x80;     ///< an effect's tngDeclParticle
inline constexpr int EFFECT_MODEL = 0x88;    ///< an effect's render model
inline constexpr int DECL_NAME = 0x8;        ///< idResource: its name
inline constexpr int DECL_STAGES = 104;      ///< tngDeclParticle: its stage list
inline constexpr int DECL_NSTAGES = 112;     ///< tngDeclParticle: its stage count
inline constexpr int DECL_FLAGS = 0xc1;      ///< tngDeclParticle: flags (bit 1: stretched with no bars)
inline constexpr int MODEL_SCALE_X = 0x114;  ///< render model: its x scale
inline constexpr int PRT_UI = 0x60;          ///< tngPrt_t: its tngPrtUi_t
inline constexpr int UI_USE_KEYS = 14;       ///< tngPrtUi_t: useKey2 and useKey3

/// Calc's first bytes
inline constexpr uint8_t SIG_CALC[] = {0x49, 0x8b, 0x00, 0x49, 0x89, 0x01, 0xf3, 0x0f, 0x10,
                                       0x41, 0x08, 0xf3, 0x0f, 0x11, 0x44, 0x24, 0x08};
/// the sprite render's first bytes
inline constexpr uint8_t SIG_UI_RENDER[] = {0x4c, 0x89, 0x4c, 0x24, 0x20, 0x4c, 0x89, 0x44, 0x24, 0x18, 0x48,
                                            0x89, 0x54, 0x24, 0x10, 0x48, 0x89, 0x4c, 0x24, 0x08, 0x55, 0x53,
                                            0x56, 0x57, 0x48, 0x8d, 0xac, 0x24, 0x98, 0xb7, 0xff, 0xff};
/// the sprite render's call to Calc with the 12 bytes before it
inline constexpr uint8_t SIG_UI_SPRITE[] = {0x40, 0x4c, 0x8d, 0x45, 0xb8, 0x48, 0x8b,
                                            0x0d, 0x9c, 0x37, 0x8b, 0x01, 0xe8};
/// the effect's first call to Calc with the 12 bytes before it
inline constexpr uint8_t SIG_UI_FX1[] = {0x80, 0x3f, 0xf3, 0x0f, 0x11, 0x45, 0xc7, 0xf3, 0x0f, 0x11, 0x4d, 0xcb, 0xe8};
/// the effect's second call to Calc with the 12 bytes before it
inline constexpr uint8_t SIG_UI_FX2[] = {0x00, 0x00, 0x80, 0x3f, 0xc7, 0x44, 0x24, 0x3c, 0x00, 0x00, 0x80, 0x3f, 0xe8};
/// the effect's third call to Calc with the 12 bytes before it
inline constexpr uint8_t SIG_UI_FX3[] = {0x00, 0x00, 0x80, 0x3f, 0xc7, 0x44, 0x24, 0x2c, 0x00, 0x00, 0x80, 0x3f, 0xe8};

/// the forced letterbox, called once a frame by its update (RVA 0x20fdc0). the controller it fills: +0 bars on,
/// +1 forced, +4 state (0 shown, 1 fading out, 2 gone).
inline constexpr uint32_t RVA_LB_FORCE = 0x20ff10u;
inline constexpr uint32_t RVA_LB_FORCE_CALL = 0x20fdd1u;  ///< its one call, in the update
/// the forced letterbox's first bytes
inline constexpr uint8_t SIG_LB_FORCE[] = {0x40, 0x53, 0x57, 0x41, 0x55, 0x41, 0x56, 0x41,
                                           0x57, 0x48, 0x83, 0xec, 0x30, 0x83, 0x3d};
/// its call with the 6 bytes before it
inline constexpr uint8_t SIG_LB_FORCE_CALL[] = {0x48, 0x8b, 0xd9, 0x0f, 0x28, 0xf1, 0xe8};

// ---- the game's state (game_state.cpp) ---------------------------------------------------------------------------

inline constexpr uint32_t RVA_GAME = 0x9ab3af0u;         ///< the idGameLocal pointer
inline constexpr uint32_t RVA_GAME_VTABLE = 0x15d0268u;  ///< idGameLocal's vtable
inline constexpr uint32_t RVA_DIFFICULTY = 0x79cb00u;    ///< its slot 0x570: 0 Casual, 1 Survival, 2 Nightmare, 3 AKUMU
inline constexpr uint32_t RVA_GAME_TYPE = 0x79d440u;     ///< its slot 0x5b8: 0 the main story, others the DLCs
inline constexpr int SLOT_DIFFICULTY = 0x570 / 8;        ///< the difficulty function's vtable slot
inline constexpr int SLOT_GAME_TYPE = 0x5b8 / 8;         ///< the game-type function's vtable slot
/// the difficulty function's first bytes
inline constexpr uint8_t SIG_DIFFICULTY[] = {0x40, 0x53, 0x48, 0x83, 0xec, 0x20, 0x8b, 0x1d, 0x4c, 0x99,
                                             0x31, 0x09, 0x85, 0xdb, 0x78, 0x23, 0x83, 0xfb, 0x04, 0x7c};
/// the game-type function's first bytes
inline constexpr uint8_t SIG_GAME_TYPE[] = {0x48, 0x89, 0x5c, 0x24, 0x08, 0x57, 0x48, 0x83, 0xec, 0x20, 0x48,
                                            0x8b, 0x01, 0x48, 0x8b, 0xf9, 0xff, 0x90, 0xf8, 0x05, 0x00, 0x00};

// ---- stamina and the upgrade screen (stamina.cpp) ----------------------------------------------------------------

inline constexpr uint32_t RVA_STAMINA_ADD = 0x964320u;  ///< idPlayer: the stamina upgrade's added seconds (this)
/// its call in the player's sprint setup (RVA 0x7f52a0, idPlayer's vtable slot 244)
inline constexpr uint32_t RVA_STAMINA_ADD_CALL = 0x7f52c4u;
inline constexpr int PLAYER_UPGRADES = 0x8b08;       ///< idPlayer: the loaded tngDeclPlayerUpgrade
inline constexpr int PLAYER_STAMINA_LEVEL = 0x8b28;  ///< idPlayer: levelSettings.staminaLevel (1 to 5)
inline constexpr int DECL_STAMINA_LIST = 0xa8;       ///< tngDeclPlayerUpgrade: staminaLv's list
inline constexpr int DECL_STAMINA_NUM = 0xb0;        ///< tngDeclPlayerUpgrade: staminaLv's count
/// the stamina function, whole
inline constexpr uint8_t SIG_STAMINA_ADD[] = {0x48, 0x8b, 0x81, 0x08, 0x8b, 0x00, 0x00, 0x83, 0xb8, 0xb0,
                                              0x00, 0x00, 0x00, 0x00, 0x7e, 0x15, 0x48, 0x63, 0x89, 0x28,
                                              0x8b, 0x00, 0x00, 0x48, 0x8b, 0x80, 0xa8, 0x00, 0x00, 0x00,
                                              0xf3, 0x0f, 0x10, 0x44, 0x88, 0xfc, 0xc3};
/// its call with the 8 bytes before it
inline constexpr uint8_t SIG_STAMINA_ADD_CALL[] = {0x48, 0x8b, 0xcf, 0x3b, 0xd8, 0x0f, 0x94, 0xc3, 0xe8};

/// the upgrade screen's key function: (menu, suffix 0 value / 1 percent / 2 increase, item, level - 1, sub)
inline constexpr uint32_t RVA_SKILL_KEY = 0x958b80u;
inline constexpr uint32_t RVA_SKILL_KEY_FMT = 0x958c56u;  ///< its lea of the key's format
inline constexpr uint32_t RVA_SKILL_FMT = 0x1610768u;     ///< the key's format
inline constexpr uint32_t RVA_SYS_LANG = 0x2140cc0u;      ///< the sys_lang cvar; its value's text pointer at +8
/// the key function's first bytes
inline constexpr uint8_t SIG_SKILL_KEY[] = {0x48, 0x89, 0x5c, 0x24, 0x08, 0x48, 0x89, 0x6c, 0x24, 0x10, 0x48,
                                            0x89, 0x74, 0x24, 0x18, 0x48, 0x89, 0x7c, 0x24, 0x20, 0x41, 0x54,
                                            0x41, 0x55, 0x41, 0x57, 0x48, 0x83, 0xec, 0x30, 0x49, 0x63};
/// the key's format, as the game holds it
inline constexpr char SKILL_FMT[] = "#str_skillmenu_text_%s_lv%d_%s";

// ---- weapon accuracy (accuracy.cpp) ------------------------------------------------------------------------------

/// idWeapon's accuracy cone scale getter: (idWeapon *) -> float, read for both shot spread and aim sway
inline constexpr uint32_t RVA_CONE_SCALE = 0x9633f0u;
inline constexpr int CONE_SCALE_MOVED = 7;          ///< the detour moves its first instruction, mov rax, [rcx+0x98]
inline constexpr int WEAPON_UPGRADE_DECL = 0x98;    ///< idWeapon: the shared upgrade decl (weapon/upgrade/*)
inline constexpr int WEAPON_ACCURACY_LEVEL = 0x80;  ///< idWeapon: accuracy upgrade level (1 to 5)
inline constexpr int DECL_UPGRADE_SETTINGS = 0x2a8; ///< idDeclWeapon: upgradeSettings sub-struct
inline constexpr int UPGRADE_ACCURACY_LIST = 0x78;  ///< upgradeSettings: accuracyOfFireLv's list (8-byte entries)
inline constexpr int UPGRADE_ACCURACY_NUM = 0x80;   ///< upgradeSettings: accuracyOfFireLv's count
inline constexpr int DECL_WEAPON_TYPE = 0x490;      ///< idDeclWeapon: weaponType enum
inline constexpr int WEAPON_TYPE_HANDGUN = 0;       ///< WEAPON_TYPE_HANDGUN (standard and burst handgun)
inline constexpr int WEAPON_TYPE_MAGNUM = 3;        ///< WEAPON_TYPE_MAGNUM
/// RVA_CONE_SCALE up to its ret, checking every weapon and decl offset it reads
inline constexpr uint8_t SIG_CONE_SCALE[] = {
    0x48, 0x8b, 0x81, 0x98, 0x00, 0x00, 0x00, 0x48, 0x85, 0xc0, 0x74, 0x09, 0x48, 0x8d, 0x90,
    0xa8, 0x02, 0x00, 0x00, 0xeb, 0x0b, 0x48, 0x8b, 0x51, 0x08, 0x48, 0x81, 0xc2, 0xa8, 0x02,
    0x00, 0x00, 0x83, 0xba, 0x80, 0x00, 0x00, 0x00, 0x00, 0x7e, 0x21, 0x48, 0x85, 0xc0, 0x75,
    0x04, 0x48, 0x8b, 0x41, 0x08, 0x48, 0x63, 0x89, 0x80, 0x00, 0x00, 0x00, 0x48, 0x05, 0xa8,
    0x02, 0x00, 0x00, 0x48, 0x8b, 0x40, 0x78, 0xf3, 0x0f, 0x10, 0x44, 0xc8, 0xf8, 0xc3};

// ---- damage to the player (drain.cpp) ----------------------------------------------------------------------------

/// the player's Damage: (this, ?, ?, idDeclDamage*, three more on the stack); returns the amount dealt in xmm0
inline constexpr uint32_t RVA_PLAYER_DAMAGE = 0x7ed120u;
inline constexpr uint32_t RVA_PLAYER_VTABLE = 0x15d4b78u;  ///< idPlayer's vtable
inline constexpr uint32_t RVA_BOXMAN_VTABLE = 0x16a6ec8u;  ///< idDlcBoxman2Player's (the Executioner), the same Damage
inline constexpr int SLOT_DAMAGE = 0x280 / 8;              ///< Damage's vtable slot in both
inline constexpr int DECL_IGNORE_SKIP = 0xc7;              ///< idDeclDamage: ignoreContinuousDamageSkip (bool)
/// idGameLocal's slot 0x110, the game's time in milliseconds: a jump to RVA_TIME_MS with this + 0x8b128, its timer
inline constexpr uint32_t RVA_GAME_TIME = 0x79cb80u;
inline constexpr uint32_t RVA_TIME_MS = 0x647e0u;  ///< a timer's time in ms: its microseconds (+8, 64-bit) / 1000
inline constexpr int SLOT_GAME_TIME = 0x110 / 8;   ///< the game time's slot in idGameLocal's vtable
inline constexpr int GAME_TIME_US = 0x8b130;       ///< idGameLocal: the game's time in microseconds (64-bit)
/// Damage's first bytes
inline constexpr uint8_t SIG_PLAYER_DAMAGE[] = {0x48, 0x8b, 0xc4, 0x4c, 0x89, 0x40, 0x18,
                                                0x48, 0x89, 0x50, 0x10, 0x55, 0x56, 0x57};
/// the game time's jump: add rcx, 0x8b128, then the jmp's e9
inline constexpr uint8_t SIG_GAME_TIME[] = {0x48, 0x81, 0xc1, 0x28, 0xb1, 0x08, 0x00, 0xe9};
/// the timer's ms: mov r8, [rcx + 8], then the divide by 1000's constant
inline constexpr uint8_t SIG_TIME_MS[] = {0x4c, 0x8b, 0x41, 0x08, 0x48, 0xb8, 0x77, 0xbe,
                                          0x9f, 0x1a, 0x2f, 0xdd, 0x24, 0x06, 0x49, 0xf7};

// ---- the fire and aim buttons, and shots (buffer.cpp) -------------------------------------------------------------

/// the player's command setter, idPresentablePlayer's: (this, usercmd_t *cmd, usercmd_t *cmd2) copies cmd into
/// ucmdTracker1 and cmd2 (or cmd) into ucmdTracker2, each after moving its current command to its previous. its
/// callers: idPlayer's command setter (a tail jump at RVA 0x88f491, with new commands) and two that apply tracker 2's
/// current command again.
inline constexpr uint32_t RVA_SET_USERCMD = 0x7c1380u;
/// its first bytes: mov [rsp+8], rbx; mov [rsp+0x10], rbp; mov [rsp+0x18], rsi
inline constexpr uint8_t SIG_SET_USERCMD[] = {0x48, 0x89, 0x5c, 0x24, 0x08, 0x48, 0x89, 0x6c,
                                              0x24, 0x10, 0x48, 0x89, 0x74, 0x24, 0x18};
inline constexpr int SET_USERCMD_MOVED = 5;  ///< the detour moves its first instruction, mov [rsp+8], rbx
inline constexpr int USERCMD_SIZE = 64;      ///< sizeof usercmd_t; buttons is its first int
inline constexpr int TRACKER2_CMD = 0x5088;  ///< idPresentablePlayer: ucmdTracker2's current command
/// usercmd_t buttons: _attack1 (fire) and _zoom (aim), by their bit in the game's button table (RVA 0x1c26910)
inline constexpr uint32_t BUTTON_FIRE = 0x1u, BUTTON_AIM = 0x20u;
/// the player's current spread in degrees: (idPresentablePlayer *) -> float
inline constexpr uint32_t RVA_SPREAD = 0x861470u;
/// its call in the fire function (RVA 0x9318b0), past the check that the gun may fire: once per shot
inline constexpr uint32_t RVA_SPREAD_CALL = 0x9324a0u;
/// the spread's first bytes
inline constexpr uint8_t SIG_SPREAD[] = {0x40, 0x57, 0x48, 0x83, 0xec, 0x40, 0x48, 0x8b,
                                         0xf9, 0x48, 0x8b, 0x0d, 0xc8, 0xd0, 0x26, 0x09};
/// before the call: the player's presentable from [this + 0x2a8] and its vtable slot 0x60, into rcx; then the e8
inline constexpr uint8_t SIG_SPREAD_CALL[] = {0x48, 0x8b, 0x8b, 0xa8, 0x02, 0x00, 0x00, 0x48, 0x8b,
                                              0x01, 0xff, 0x50, 0x60, 0x48, 0x8b, 0xc8, 0xe8};
/// the item in one of the player's hand slots: (idPresentablePlayer *, slot) -> item, or null
inline constexpr uint32_t RVA_IN_HAND = 0x8615b0u;
inline constexpr int SLOT_IN_HAND = 2;  ///< the slot the game's weapon logic asks for (RVA 0x914710)
/// its first bytes, up to its jump through the owner's vtable slot 0x678
inline constexpr uint8_t SIG_IN_HAND[] = {0x4c, 0x8b, 0x81, 0x38, 0x01, 0x00, 0x00, 0x4d, 0x85, 0xc0, 0x74, 0x0d,
                                          0x49, 0x8b, 0x00, 0x49, 0x8b, 0xc8, 0x48, 0xff, 0xa0, 0x78, 0x06, 0x00, 0x00};
/// the item as a weapon: (item) -> the item if its type is a weapon's, or null
inline constexpr uint32_t RVA_AS_WEAPON = 0xd99a80u;
/// its first bytes, up to the read of the type's number
inline constexpr uint8_t SIG_AS_WEAPON[] = {0x40, 0x53, 0x48, 0x83, 0xec, 0x20, 0x48, 0x8b, 0xd9, 0x48, 0x85,
                                            0xc9, 0x74, 0x21, 0x48, 0x8b, 0x01, 0xff, 0x10, 0x8b, 0x48, 0x54};
inline constexpr int WEAPON_DECL = 8;          ///< a weapon: its decl
inline constexpr int DECL_WEAPON_KIND = 0x2a0;  ///< a weapon's decl: its kind (int)
/// the kind that charges while fire is held and fires when it is let go (RVA 0x914710, 0x805600): weapon/harpoon_gun,
/// the crossbow (the handgun is 2, the shotgun 1, the machine gun 12, fists 0)
inline constexpr int KIND_CHARGED = 6;

// ---- checks (game.cpp) -------------------------------------------------------------------------------------------

/// the camera's two functions and their calls, each call aimed at its function
bool code_matches(const uint8_t *base);
/// Calc and its four callers, each aimed at it, and the sprite render's start
bool hud_code_matches(const uint8_t *base);

/// the sighting HUD checks visibility through the expected call and the animation tag reader matches
bool crosshair_code_matches(const uint8_t *base);
/// the forced letterbox's function and its one call
bool lb_code_matches(const uint8_t *base);
/// the difficulty and game-type functions, and idGameLocal's vtable slots pointing at them
/// @param loaded_at where the image was loaded when the slots were written, since they hold absolute addresses (in
///   the game, base)
bool game_state_code_matches_at(const uint8_t *base, uint64_t loaded_at);
/// game_state_code_matches_at for the image as loaded at base: the running game
inline bool game_state_code_matches(const uint8_t *base) { return game_state_code_matches_at(base, (uint64_t)base); }
/// the stamina function and its call, the two game functions, and idGameLocal's vtable slots pointing at them
/// @param loaded_at where the image was loaded when the slots were written, since they hold absolute addresses (in
///   the game, base)
bool stamina_code_matches_at(const uint8_t *base, uint64_t loaded_at);
/// stamina_code_matches_at for the image as loaded at base: the running game
inline bool stamina_code_matches(const uint8_t *base) { return stamina_code_matches_at(base, (uint64_t)base); }
/// the weapon accuracy cone-scale getter and the difficulty and game-type functions
/// @param loaded_at where the image was loaded when the slots were written (in the game, base)
bool accuracy_code_matches_at(const uint8_t *base, uint64_t loaded_at);
/// accuracy_code_matches_at for the image as loaded at base: the running game
inline bool accuracy_code_matches(const uint8_t *base) { return accuracy_code_matches_at(base, (uint64_t)base); }
/// the upgrade screen's key function, and its key format where it expects it
bool skill_code_matches(const uint8_t *base);
/// the player's Damage, both vtable slots pointing at it, and the game time's slot, jump and timer, so the time is the
/// 64-bit microseconds at GAME_TIME_US
/// @param loaded_at where the image was loaded when the slots were written (in the game, base)
bool drain_code_matches_at(const uint8_t *base, uint64_t loaded_at);
/// drain_code_matches_at for the image as loaded at base: the running game
inline bool drain_code_matches(const uint8_t *base) { return drain_code_matches_at(base, (uint64_t)base); }
/// the command setter, the spread and its call in the fire function, the hand and weapon functions, and the game
/// time as drain_code_matches_at checks it
/// @param loaded_at where the image was loaded when the slots were written (in the game, base)
bool buffer_code_matches_at(const uint8_t *base, uint64_t loaded_at);
/// buffer_code_matches_at for the image as loaded at base: the running game
inline bool buffer_code_matches(const uint8_t *base) { return buffer_code_matches_at(base, (uint64_t)base); }

}  // namespace tew
