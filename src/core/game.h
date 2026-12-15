// SPDX-License-Identifier: MIT

// game.h: resolved addresses, verified structure offsets and pattern finder for The Evil Within (Steam)
//
// the mod carries no build addresses. find_game scans .text once through arc-modkit's scan.h, checks every hooked or
// called function whole by masked FNV-1a hash, extracts globals, vtables and field offsets from the matched code, and
// cross-checks every address read in more than one place. each subsystem records its own ok flag and one-line reason
// when missing, found twice or changed, leaving that subsystem untouched.

#pragma once

#include <stddef.h>
#include <stdint.h>
#include <wchar.h>

namespace tew {

/// PE timestamp of the Steam build the tests cover, for logging only
inline constexpr uint32_t KNOWN_STEAM_TIMESTAMP = 0x5566c3d1u;

// ---- fixed data-structure offsets (part of the game's decl and object layouts) --------------------------------------

/// idPlayerView::prefDecl, the active idDeclPlayerViewPref (an idResource with its name at DECL_NAME)
inline constexpr int VIEW_PREF_DECL = 0x78;
/// a mode entry (idDeclPlayerViewPref::detail, 0x60 bytes): +0x00 usageName (idStr), +0x28 viewingAngle, +0x2c height,
/// +0x30 slide, +0x34 distance, +0x3c pivot
inline constexpr int ENTRY_SIZE = 0x60;
inline constexpr int ENTRY_FOV = 0x28;       ///< mode entry viewingAngle (horizontal degrees)
inline constexpr int ENTRY_HEIGHT = 0x2c;    ///< mode entry height
inline constexpr int ENTRY_SLIDE = 0x30;     ///< mode entry side offset
inline constexpr int ENTRY_DISTANCE = 0x34;  ///< mode entry distance
inline constexpr int ENTRY_PIVOT = 0x3c;     ///< mode entry pivot distance

/// idPlayer animation and sighting tag fields (crosshair.cpp)
inline constexpr int PLAYER_ANIMATION = 0x500;   ///< idPlayer's animation controller
inline constexpr int ANIM_MODEL = 0x8;           ///< animation controller's Morpheme model
inline constexpr int MODEL_NETWORK = 0xa8;       ///< model's animation network
inline constexpr int NETWORK_TAG_TABLE = 0xe0;   ///< node tags used by the animation tag query
inline constexpr int BODY_HIGH_TAG = 0x1b20;     ///< BODY_AIMHIGH, BODY_AIMLOW and BODY_LOWER, three shorts

/// UI sprite, effect and particle offsets (hud.cpp, scope.cpp)
inline constexpr int RENDER_THIS = 0x4890;     ///< idSWF::RenderSprite's idSWF*, from its frame (rbp)
inline constexpr int SPRITE_INSTANCE = 0x38;   ///< sprite record: idSWFSpriteInstance*
inline constexpr int INSTANCE_NAME = 0x60;     ///< idSWFSpriteInstance: name text pointer
inline constexpr int EFFECT_DECL = 0x80;       ///< tngUIEffect: tngDeclParticle*
inline constexpr int EFFECT_MODEL = 0x88;      ///< tngUIEffect: render model
inline constexpr int DECL_NAME = 0x8;          ///< idResource: name text pointer
inline constexpr int DECL_STAGES = 104;        ///< tngDeclParticle: stage list
inline constexpr int DECL_NSTAGES = 112;       ///< tngDeclParticle: stage count
inline constexpr int DECL_FLAGS = 0xc1;        ///< tngDeclParticle: flags (bit 1: stretched with no bars)
inline constexpr int MODEL_SCALE_X = 0x114;    ///< render model: x scale
inline constexpr int PRT_UI = 0x60;            ///< tngPrt_t: tngPrtUi_t
inline constexpr int UI_USE_KEYS = 14;         ///< tngPrtUi_t: useKey2 and useKey3

/// idGameLocal vtable slots (checked in .rdata)
inline constexpr int SLOT_GAME_TIME = 0x110 / 8;   ///< game time in ms
inline constexpr int SLOT_DIFFICULTY = 0x570 / 8;  ///< 0 Casual, 1 Survival, 2 Nightmare, 3 AKUMU
inline constexpr int SLOT_GAME_TYPE = 0x5b8 / 8;   ///< 0 main story, others DLCs
/// idPlayer and idDlcBoxman2Player vtable slot for Damage
inline constexpr int SLOT_DAMAGE = 0x280 / 8;
/// idDeclDamage: ignoreContinuousDamageSkip (bool)
inline constexpr int DECL_IGNORE_SKIP = 0xc7;

/// upgrade screen format checked in .rdata
inline constexpr char SKILL_FMT[] = "#str_skillmenu_text_%s_lv%d_%s";

/// weapon and usercmd constants (accuracy.cpp, buffer.cpp)
inline constexpr int DECL_WEAPON_TYPE = 0x490;  ///< idDeclWeapon: weaponType enum
inline constexpr int WEAPON_TYPE_HANDGUN = 0;   ///< WEAPON_TYPE_HANDGUN (standard and burst handgun)
inline constexpr int WEAPON_TYPE_MAGNUM = 3;    ///< WEAPON_TYPE_MAGNUM
inline constexpr int DECL_WEAPON_KIND = 0x2a0;  ///< idDeclWeapon: weaponMotionIndex / kind
inline constexpr int KIND_CHARGED = 6;          ///< weapon/harpoon_gun (crossbow), fires on release
inline constexpr int SET_USERCMD_MOVED = 5;     ///< detour moves mov [rsp+8], rbx
inline constexpr int SKILL_KEY_MOVED = 5;       ///< detour moves mov [rsp+8], rbx
inline constexpr int CONE_SCALE_MOVED = 7;      ///< detour moves mov rax, [rcx+0x98]
inline constexpr int USERCMD_SIZE = 64;         ///< sizeof usercmd_t; buttons is its first int
inline constexpr int TRACKER2_CMD = 0x5088;     ///< idPresentablePlayer: ucmdTracker2's current command
inline constexpr uint32_t BUTTON_FIRE = 0x1u;   ///< _attack1
inline constexpr uint32_t BUTTON_AIM = 0x20u;   ///< _zoom
inline constexpr int SLOT_IN_HAND = 2;          ///< weapon inventory slot

// ---- resolved runtime addresses per subsystem -----------------------------------------------------------------------

/// resolved camera hook targets
struct CameraCode {
    bool ok = false;       ///< true when both calls and target functions matched
    char why[128] = {};    ///< one-line failure reason when !ok
    uint8_t *blend = nullptr;       ///< idPlayerView blend function
    uint8_t *set = nullptr;         ///< idPlayerView set function
    uint8_t *blend_call = nullptr;  ///< call site to blend
    uint8_t *set_call = nullptr;    ///< call site to set
};

/// resolved crosshair hook targets
struct CrosshairCode {
    bool ok = false;
    char why[128] = {};
    uint8_t *sight_allowed = nullptr;       ///< player visibility check
    uint8_t *sight_allowed_call = nullptr;  ///< call site in tngHUD_Sighting
    uint8_t *anim_has_tag = nullptr;        ///< Morpheme tag reader
    const uint8_t *player_vtable = nullptr; ///< idPlayer vtable
};

/// resolved UI placement targets
struct HudCode {
    bool ok = false;
    char why[128] = {};
    uint8_t *calc = nullptr;        ///< tngUI::uiAlignCalculator::Calc
    uint8_t *ui_sprite = nullptr;   ///< Calc call in idSWF::RenderSprite
    uint8_t *ui_fx1 = nullptr;      ///< first Calc call in tngUIEffect
    uint8_t *ui_fx2 = nullptr;      ///< second Calc call in tngUIEffect
    uint8_t *ui_fx3 = nullptr;      ///< third Calc call in tngUIEffect
    const volatile int *letterbox = nullptr;  ///< r_letterBoxMode int value
};

/// resolved forced-letterbox hook targets
struct ScopeCode {
    bool ok = false;
    char why[128] = {};
    uint8_t *lb_force = nullptr;       ///< forced-letterbox function
    uint8_t *lb_force_call = nullptr;  ///< call site in letterbox update
    const volatile int *letterbox = nullptr;  ///< r_letterBoxMode int value
};

/// resolved idGameLocal state accessors and timer offset
struct GameStateCode {
    bool ok = false;
    char why[128] = {};
    const uint8_t *game_ptr = nullptr;     ///< address holding idGameLocal*
    const uint8_t *game_vtable = nullptr;  ///< idGameLocal vtable
    const uint8_t *difficulty = nullptr;   ///< idGameLocal::GetDifficulty
    const uint8_t *game_type = nullptr;    ///< idGameLocal::GetGameType
    bool time_ok = false;                  ///< true when game_time and time_ms also matched
    char time_why[128] = {};               ///< reason when !time_ok
    int game_time_us = 0;                  ///< idGameLocal offset to 64-bit game time in microseconds
};

/// resolved stamina hook target and extracted field offsets
struct StaminaCode {
    bool ok = false;
    char why[128] = {};
    uint8_t *stamina_add = nullptr;       ///< idPlayer stamina upgrade reader
    uint8_t *stamina_add_call = nullptr;  ///< call site in sprint setup
    int player_upgrades = 0;              ///< idPlayer: tngDeclPlayerUpgrade*
    int player_stamina_level = 0;         ///< idPlayer: staminaLevel (1..5)
    int decl_stamina_list = 0;            ///< tngDeclPlayerUpgrade: staminaLv list
    int decl_stamina_num = 0;             ///< tngDeclPlayerUpgrade: staminaLv count
};

/// resolved upgrade-screen key formatter and language cvar pointer
struct SkillMenuCode {
    bool ok = false;
    char why[128] = {};
    uint8_t *skill_key = nullptr;          ///< upgrade screen key formatter
    const uint8_t *sys_lang_str = nullptr; ///< address holding sys_lang value text pointer (sys_lang + 8)
};

/// resolved weapon accuracy cone-scale getter and extracted field offsets
struct AccuracyCode {
    bool ok = false;
    char why[128] = {};
    uint8_t *cone_scale = nullptr;      ///< idWeapon accuracy coneScale getter
    int weapon_upgrade_decl = 0;        ///< idWeapon: shared upgrade decl (+0x98)
    int weapon_decl = 0;                ///< idWeapon: weapon decl fallback (+0x08)
    int weapon_accuracy_level = 0;      ///< idWeapon: accuracy level 1..5 (+0x80)
    int decl_upgrade_settings = 0;      ///< idDeclWeapon: upgradeSettings (+0x2a8)
    int upgrade_accuracy_list = 0;      ///< upgradeSettings: accuracyOfFireLv list (+0x78)
    int upgrade_accuracy_num = 0;       ///< upgradeSettings: accuracyOfFireLv count (+0x80)
};

/// resolved grab-drain vtable slots
struct DrainCode {
    bool ok = false;
    char why[128] = {};
    uint8_t *player_damage = nullptr;  ///< idPlayer::Damage
    uint8_t *player_slot = nullptr;    ///< idPlayer vtable Damage slot
    uint8_t *boxman_slot = nullptr;    ///< idDlcBoxman2Player vtable Damage slot
};

/// resolved trigger-buffer targets
struct BufferCode {
    bool ok = false;
    char why[128] = {};
    uint8_t *set_usercmd = nullptr;  ///< idPresentablePlayer usercmd setter
    uint8_t *spread = nullptr;       ///< player spread getter
    uint8_t *spread_call = nullptr;  ///< spread call in fire function
    uint8_t *in_hand = nullptr;      ///< item-in-hand getter
    uint8_t *as_weapon = nullptr;    ///< item-to-weapon RTTI cast
    int weapon_decl = 0;             ///< idWeapon: decl pointer offset (+0x08)
};

/// all resolved addresses and offsets found in one scan pass
struct GameCode {
    bool has_sections = false;
    char why[128] = {};
    CameraCode camera;
    CrosshairCode crosshair;
    HudCode hud;
    ScopeCode scope;
    GameStateCode game_state;
    StaminaCode stamina;
    SkillMenuCode skill_menu;
    AccuracyCode accuracy;
    DrainCode drain;
    BufferCode buffer;
};

/// whether exe_path names EvilWithin.exe (case-insensitive basename)
bool is_game(const wchar_t *exe_path);

/// fast DRM-decryption probe: true once .text holds the camera and UI anchors (before running full find_game)
bool code_ready(const uint8_t *base);

/// scan the image at base in one pass, check all functions whole by masked hash, and resolve every subsystem.
/// @param base where the image bytes sit in memory
/// @param loaded_at the base address the image's .rdata pointers were relocated for (in the running game, (uint64_t)base)
/// @param out receives every subsystem's resolved addresses or failure reason
/// @return true if the PE sections were readable and scanned (check each subsystem's .ok)
bool find_game_at(const uint8_t *base, uint64_t loaded_at, GameCode *out);

/// find_game_at for the running game (loaded_at == base)
inline bool find_game(const uint8_t *base, GameCode *out) { return find_game_at(base, (uint64_t)base, out); }

}  // namespace tew
