// SPDX-License-Identifier: MIT

// game_patterns.h: byte patterns and whole-function masked hashes for The Evil Within (Steam)
//
// each anchor is a short pattern that occurs once in .text, with ?? for call/jump targets and RIP-relative global
// displacements. each function the mod changes or relies on is also checked whole by a 64-bit FNV-1a hash
// (modkit::scan::masked_hash) that masks out those 4-byte displacements. the comments name the 2018 Steam build's
// RVAs for reading along in a disassembly; the mod carries none of them.

#pragma once

#include <stddef.h>
#include <stdint.h>

namespace tew::pat {

// ---- unique .text anchors (scanned in one pass) ---------------------------------------------------------------------

/// idPlayerView mode-change call to blend (0x913194; e8 call at +0x11)
inline constexpr const char *kBlendCallAnchor =
    "48 8b 55 a0 e8 ?? ?? ?? ?? 48 8d 54 24 30 48 8b cf e8 ?? ?? ?? ?? 48 8d 4f 08";
inline constexpr uint32_t kBlendCallAt = 0x11;

/// idPlayerView mode-change call to set (0x911ef0; e8 call at +0x16)
inline constexpr const char *kSetCallAnchor =
    "41 b8 10 00 00 00 48 8b 55 f7 e8 ?? ?? ?? ?? 48 8d 55 87 48 8b cf e8 ?? ?? ?? ?? 90";
inline constexpr uint32_t kSetCallAt = 0x16;

/// tngHUD_Sighting visibility check on idPlayer (0x983964; e8 call at +0x03)
inline constexpr const char *kSightCallAnchor =
    "48 8b cf e8 ?? ?? ?? ?? 84 c0 74 05 40 32 ff eb 03 40 b7 01 48 8b 4b 48 40 0f b6 d7 e8 ?? ?? ?? ?? "
    "48 8b 4b 50 40 0f b6 d7 e8 ?? ?? ?? ?? 48 8b 4b 58";
inline constexpr uint32_t kSightCallAt = 0x03;

/// animation tag lookup on Morpheme network (0x908cd0)
inline constexpr const char *kAnimHasTagAnchor =
    "48 83 ec 08 b8 ff ff 00 00 44 0f b7 ca 66 3b d0 75 07";

/// idSWF::RenderSprite prologue (0x372980; keeps idSWF* at [rbp+0x4890])
inline constexpr const char *kUiRenderAnchor =
    "4c 89 4c 24 20 4c 89 44 24 18 48 89 54 24 10 48 89 4c 24 08 55 53 56 57 48 8d ac 24 98 b7 ff ff";

/// Calc call in idSWF::RenderSprite (0x373515; e8 call at +0x0f; sprite record in rsi)
inline constexpr const char *kUiSpriteAnchor =
    "8d 4c 24 40 4c 8d 45 b8 48 8b 0d ?? ?? ?? ?? e8 ?? ?? ?? ?? f3 0f 10 5c 24 40";
inline constexpr uint32_t kUiSpriteCallAt = 0x0f;

/// Calc's first call in tngUIEffect (0x8e6b02; e8 call at +0x09; effect in r14)
inline constexpr const char *kUiFx1Anchor =
    "0f 11 45 c7 f3 0f 11 4d cb e8 ?? ?? ?? ?? f3 0f 10 45 d7 f3 0f 10 4d db";
inline constexpr uint32_t kUiFx1CallAt = 0x09;

/// Calc's second call in tngUIEffect (0x8e7a15; e8 call at +0x10; effect in rdi)
inline constexpr const char *kUiFx2Anchor =
    "c7 44 24 38 00 00 80 3f c7 44 24 3c 00 00 80 3f e8 ?? ?? ?? ?? 48 8b 87 88 00 00 00";
inline constexpr uint32_t kUiFx2CallAt = 0x10;

/// Calc's third call in tngUIEffect (0x8e83e0; e8 call at +0x18; effect in rbx)
inline constexpr const char *kUiFx3Anchor =
    "c7 44 24 20 00 00 00 00 c7 44 24 28 00 00 80 3f c7 44 24 2c 00 00 80 3f e8 ?? ?? ?? ?? 48 8b 83 88 00 00 00";
inline constexpr uint32_t kUiFx3CallAt = 0x18;

/// letterbox update calling forced-letterbox check (0x20fdc0; e8 call at +0x11)
inline constexpr const char *kLbForceCallAnchor =
    "40 53 48 83 ec 30 0f 29 74 24 20 48 8b d9 0f 28 f1 e8 ?? ?? ?? ?? 83 7b 04 01";
inline constexpr uint32_t kLbForceCallAt = 0x11;

/// second r_letterBoxMode check, cross-checking the address read in lb_force (0x20fa70; cmp [rip+disp], 0 at +0x10)
inline constexpr const char *kLetterboxRef2Anchor =
    "40 55 41 55 48 8d 6c 24 b1 48 81 ec 98 00 00 00 83 3d ?? ?? ?? ?? 00 4c 8b e9 0f 85 ?? ?? ?? ??";
inline constexpr uint32_t kLetterboxRef2At = 0x10;

/// idGameLocal::GetDifficulty (0x79cb00)
inline constexpr const char *kDifficultyAnchor =
    "40 53 48 83 ec 20 8b 1d ?? ?? ?? ?? 85 db 78 23 83 fb 04 7c 16";

/// idGameLocal::GetGameType (0x79d440)
inline constexpr const char *kGameTypeAnchor =
    "48 89 5c 24 08 57 48 83 ec 20 48 8b 01 48 8b f9 ff 90 f8 05 00 00";

/// two adjacent loads of idGameLocal* (0x79b935; mov rax, [rip+disp] at +0x00 and +0x1f)
inline constexpr const char *kGamePtrRefAnchor =
    "48 8b 05 ?? ?? ?? ?? 4c 63 45 10 48 8b 48 68 42 8b 84 81 30 00 08 00 c1 e0 10 41 0b c0 89 03 "
    "48 8b 05 ?? ?? ?? ??";
inline constexpr uint32_t kGamePtrRef1At = 0x00;
inline constexpr uint32_t kGamePtrRef2At = 0x1f;

/// player sprint setup calling stamina upgrade reader (0x7f52a0; e8 call at +0x24)
inline constexpr const char *kStaminaCallAnchor =
    "48 89 5c 24 08 57 48 83 ec 20 48 8b f9 e8 ?? ?? ?? ?? 48 8b cf 8b d8 e8 ?? ?? ?? ?? "
    "48 8b cf 3b d8 0f 94 c3 e8 ?? ?? ?? ?? f3 0f 10 15 ?? ?? ?? ??";
inline constexpr uint32_t kStaminaCallAt = 0x24;

/// upgrade screen key formatter (0x958b80; lea rdx, [rip+disp] to SKILL_FMT at +0xd6)
inline constexpr const char *kSkillKeyAnchor =
    "48 89 5c 24 08 48 89 6c 24 10 48 89 74 24 18 48 89 7c 24 20 41 54 41 55 41 57 48 83 ec 30 49 63 f8";
inline constexpr uint32_t kSkillKeyFmtAt = 0xd6;

/// sys_lang cvar value pointer load (0xce00d0; mov rcx, [rip+disp] at +0x0f -> sys_lang + 8)
inline constexpr const char *kSysLangRefAnchor =
    "48 83 ec 28 ff 15 ?? ?? ?? ?? 48 85 c0 75 10 48 8b 0d ?? ?? ?? ?? 48 83 c4 28 e9 ?? ?? ?? ?? "
    "ff 15 ?? ?? ?? ??";
inline constexpr uint32_t kSysLangRefAt = 0x0f;

/// tail of idWeapon accuracy coneScale getter (0x963422, at +0x32 into 0x9633f0)
inline constexpr const char *kConeScaleAnchor =
    "48 63 89 80 00 00 00 48 05 a8 02 00 00 48 8b 40 78 f3 0f 10 44 c8 f8 c3";
inline constexpr uint32_t kConeScaleAnchorAt = 0x32;

/// idPlayer vtable store (0x7b696d; lea rax, [rip+disp] at +0x03 -> idPlayer vtable)
inline constexpr const char *kPlayerVtRefAnchor =
    "48 8b d9 48 8d 05 ?? ?? ?? ?? 48 89 01 e8 ?? ?? ?? ?? 48 8b cb e8 ?? ?? ?? ?? 48 8b cb e8 ?? ?? ?? ?? 3c 01";
inline constexpr uint32_t kPlayerVtRefAt = 0x03;

/// idPlayer::Damage prologue (0x7ed120)
inline constexpr const char *kPlayerDamageAnchor =
    "48 8b c4 4c 89 40 18 48 89 50 10 55 56 57 41 54 41 55 41 56 41 57 "
    "48 8d a8 08 fe ff ff 48 81 ec c0 02 00 00 48 c7 45 f0 fe ff ff ff";

/// idPresentablePlayer usercmd setter (0x7c1380)
inline constexpr const char *kSetUsercmdAnchor =
    "48 89 5c 24 08 48 89 6c 24 10 48 89 74 24 18 48 89 7c 24 20 41 56 48 83 ec 60 48 8b 01";

/// fire function calling spread getter (0x93247c; e8 call at +0x24)
inline constexpr const char *kSpreadCallAnchor =
    "48 8b 8b a8 02 00 00 48 85 c9 75 0f 48 8b cb e8 ?? ?? ?? ?? 48 8b 8b a8 02 00 00 "
    "48 8b 01 ff 50 60 48 8b c8 e8 ?? ?? ?? ?? f3 0f 5c c6";
inline constexpr uint32_t kSpreadCallAt = 0x24;

/// idPresentablePlayer item-in-hand getter (0x8615b0)
inline constexpr const char *kInHandAnchor =
    "4c 8b 81 38 01 00 00 4d 85 c0 74 0d 49 8b 00 49 8b c8 48 ff a0 78 06 00 00";

// ---- whole-function lengths, hashes and masked 4-byte displacement offsets ------------------------------------------

/// idPlayerView blend (0x9125a0)
inline constexpr uint32_t kBlendLen = 0x160;
inline constexpr uint64_t kBlendHash = 0xba48e7e9343c808dull;
inline constexpr uint16_t kBlendMasked[] = {0x3f, 0x60, 0x81, 0xa2, 0xc3, 0xe4, 0x105, 0x126, 0x147};

/// idPlayerView set (0x912700)
inline constexpr uint32_t kSetLen = 0x1e8;
inline constexpr uint64_t kSetHash = 0x5a7d65ef24839274ull;
inline constexpr uint16_t kSetMasked[] = {0x3f, 0x70, 0xa1, 0xd2, 0x103, 0x134, 0x165, 0x196, 0x1c7};

/// player sighting visibility check (0x7b94d0)
inline constexpr uint32_t kSightAllowedLen = 0xb6;
inline constexpr uint64_t kSightAllowedHash = 0xce2c9f2d62e38f92ull;
inline constexpr uint16_t kSightAllowedMasked[] = {0x1b, 0x2d, 0x50, 0x76};

/// Morpheme animation tag reader (0x908cd0)
inline constexpr uint32_t kAnimHasTagLen = 0xde;
inline constexpr uint64_t kAnimHasTagHash = 0x7d0985a205eceaaeull;

/// tngUI::uiAlignCalculator::Calc (0xa1710)
inline constexpr uint32_t kCalcLen = 0x1d6;
inline constexpr uint64_t kCalcHash = 0x6a23d60d54ce39b1ull;
inline constexpr uint16_t kCalcMasked[] = {0x7a, 0xbe, 0xc6, 0xe7, 0xf8, 0x15a, 0x1b7, 0x1ca};

/// forced letterbox update (0x20ff10; cmp dword ptr [rip+disp], 0 at +0x0d reads r_letterBoxMode)
inline constexpr uint32_t kLbForceLen = 0x2f5;
inline constexpr uint64_t kLbForceHash = 0xc94b27a199d56bb1ull;
inline constexpr uint16_t kLbForceMasked[] = {0xf,   0x31,  0x5a,  0x7b,  0x9a,  0xa2,  0xb6,  0xcf,  0xd7,  0xe8,
                                              0x101, 0x109, 0x11a, 0x133, 0x13b, 0x14b, 0x167, 0x19c, 0x1b0, 0x1d8,
                                              0x1ec, 0x230, 0x255, 0x25c, 0x265, 0x26d, 0x2af, 0x2b9, 0x2c6};
inline constexpr uint32_t kLbForceLetterboxAt = 0x0d;

/// idGameLocal::GetDifficulty (0x79cb00)
inline constexpr uint32_t kDifficultyLen = 0x42;
inline constexpr uint64_t kDifficultyHash = 0xdc82a0a8a807b0ceull;
inline constexpr uint16_t kDifficultyMasked[] = {0x8, 0x1d, 0x27};

/// idGameLocal::GetGameType (0x79d440)
inline constexpr uint32_t kGameTypeLen = 0x53;
inline constexpr uint64_t kGameTypeHash = 0x1db9ca0861cad8c6ull;
inline constexpr uint16_t kGameTypeMasked[] = {0x22, 0x39, 0x4f};

/// idGameLocal game-time thunk (0x79cb80: add rcx, timer_off; jmp time_ms)
inline constexpr uint32_t kGameTimeLen = 0xc;
inline constexpr uint64_t kGameTimeHash = 0x2990c452b6906635ull;
inline constexpr uint16_t kGameTimeMasked[] = {0x8};

/// timer microseconds-to-ms helper (0x647e0; mov r8, [rcx+8] at +0x00)
inline constexpr uint32_t kTimeMsLen = 0x36;
inline constexpr uint64_t kTimeMsHash = 0xc3825f9a9beac720ull;
inline constexpr uint16_t kTimeMsMasked[] = {0x27};

/// idPlayer stamina upgrade reader (0x964320)
inline constexpr uint32_t kStaminaAddLen = 0x29;
inline constexpr uint64_t kStaminaAddHash = 0x7de8a7fc037fa556ull;

/// upgrade screen key formatter (0x958b80)
inline constexpr uint32_t kSkillKeyLen = 0x10e;
inline constexpr uint64_t kSkillKeyHash = 0x0aea093a7cfe4909ull;
inline constexpr uint16_t kSkillKeyMasked[] = {0x32, 0x53, 0x6f, 0xb7, 0xbc, 0xd9, 0xe7};

/// idWeapon accuracy coneScale getter (0x9633f0)
inline constexpr uint32_t kConeScaleLen = 0x53;
inline constexpr uint64_t kConeScaleHash = 0xaa5532d946486852ull;
inline constexpr uint16_t kConeScaleMasked[] = {0x4e};

/// idPlayer::Damage (0x7ed120)
inline constexpr uint32_t kPlayerDamageLen = 0x14a3;
inline constexpr uint64_t kPlayerDamageHash = 0xa225735cb772d80cull;
inline constexpr uint16_t kPlayerDamageMasked[] = {
    0x9b,   0xa3,   0xba,   0xdb,   0xe5,   0x108,  0x127,  0x137,  0x1af,  0x1bd,  0x1fe,  0x21e,  0x231,  0x286,
    0x2ae,  0x315,  0x324,  0x32a,  0x37d,  0x3b1,  0x3ca,  0x3fd,  0x41c,  0x43a,  0x445,  0x455,  0x473,  0x483,
    0x495,  0x4a3,  0x4b1,  0x4fd,  0x50f,  0x525,  0x573,  0x57e,  0x5ef,  0x5f9,  0x60f,  0x628,  0x632,  0x638,
    0x671,  0x676,  0x6a9,  0x6b4,  0x6c1,  0x6ec,  0x6f3,  0x72a,  0x732,  0x7e4,  0x7ec,  0x7fb,  0x80a,  0x88e,
    0x8ad,  0x8b5,  0x8c0,  0x8d1,  0x8f2,  0x8fe,  0x923,  0x95a,  0x975,  0x97f,  0x9ab,  0x9d2,  0xa10,  0xa2d,
    0xa32,  0xa4e,  0xa8c,  0xad5,  0xafb,  0xb03,  0xb0b,  0xb3c,  0xbc1,  0xbfe,  0xc29,  0xc5d,  0xc83,  0xcb7,
    0xcdd,  0xcef,  0xd22,  0xd4d,  0xd64,  0xd7e,  0xdb4,  0xdc0,  0xdd2,  0xde1,  0xdee,  0xdf7,  0xe19,  0xe4b,
    0xe7f,  0xe8c,  0xe9e,  0xead,  0xeba,  0xece,  0xf05,  0xf19,  0xf2d,  0xf49,  0xf53,  0xf7a,  0xf96,  0xfe4,
    0x1000, 0x1020, 0x1041, 0x1068, 0x109d, 0x10aa, 0x10bc, 0x10cb, 0x10d8, 0x10ec, 0x111c, 0x1128, 0x113b, 0x115f,
    0x116a, 0x118c, 0x1194, 0x11d1, 0x11df, 0x1223, 0x1259, 0x1275, 0x127f, 0x12b6, 0x12c4, 0x1300, 0x130a, 0x1316,
    0x1330, 0x1365, 0x1380, 0x1388, 0x1390, 0x139d, 0x13e7, 0x1406, 0x1414, 0x1421, 0x1436, 0x143b, 0x1460};

/// idPresentablePlayer usercmd setter (0x7c1380)
inline constexpr uint32_t kSetUsercmdLen = 0x148;
inline constexpr uint64_t kSetUsercmdHash = 0xbf5aeba86b19cbb7ull;
inline constexpr uint16_t kSetUsercmdMasked[] = {0x40, 0x4a, 0x58, 0x62, 0x80, 0x91, 0x104, 0x10a, 0x144};

/// player spread getter (0x861470; calls as_weapon at +0x64 and cone_scale at +0x9f)
inline constexpr uint32_t kSpreadLen = 0x118;
inline constexpr uint64_t kSpreadHash = 0x422cac3650e3c9d1ull;
inline constexpr uint16_t kSpreadMasked[] = {0xc,  0x16, 0x29, 0x65, 0x7e, 0x8b, 0xa0,
                                             0xac, 0xb3, 0xbc, 0xcf, 0xd7, 0xec, 0x104};
inline constexpr uint32_t kSpreadAsWeaponCallAt = 0x64;
inline constexpr uint32_t kSpreadConeScaleCallAt = 0x9f;

/// idPresentablePlayer item-in-hand getter (0x8615b0)
inline constexpr uint32_t kInHandLen = 0x25;
inline constexpr uint64_t kInHandHash = 0x39c0e2c919d836d5ull;

/// item-to-weapon RTTI cast (0xd99a80, reached from spread + 0x64)
inline constexpr uint32_t kAsWeaponLen = 0x37;
inline constexpr uint64_t kAsWeaponHash = 0x279a3cc4b564fe9cull;
inline constexpr uint16_t kAsWeaponMasked[] = {0x18, 0x20};

}  // namespace tew::pat
