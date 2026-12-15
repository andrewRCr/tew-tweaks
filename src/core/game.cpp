// SPDX-License-Identifier: MIT

// game.cpp: finding and verifying The Evil Within's code by byte patterns and whole-function masked hashes

#include "core/game.h"

#include <stdarg.h>
#include <stdio.h>
#include <string.h>

#include "arc-modkit/mem.h"
#include "arc-modkit/scan.h"
#include "core/game_patterns.h"

namespace tew {

namespace {

bool fail(char *why, size_t n, const char *fmt, ...) {
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(why, n, fmt, ap);
    va_end(ap);
    return false;
}

int32_t i32_at(const uint8_t *p) {
    int32_t v;
    memcpy(&v, p, 4);
    return v;
}

uint64_t u64_at(const uint8_t *p) {
    uint64_t v;
    memcpy(&v, p, 8);
    return v;
}

// target of a 5-byte rel32 call (e8) or jmp (e9), checked to stay inside [lo, hi)
const uint8_t *rel32_branch(const uint8_t *at, uint8_t opcode, const uint8_t *lo, const uint8_t *hi) {
    if (at[0] != opcode) return nullptr;
    const uint8_t *to = at + 5 + i32_at(at + 1);
    return to >= lo && to < hi ? to : nullptr;
}

// RIP-relative address of an instruction whose 4-byte displacement sits at disp_off inside an insn_len-byte instruction
const uint8_t *rip_target(const uint8_t *insn, uint32_t disp_off, uint32_t insn_len, const uint8_t *lo,
                          const uint8_t *hi) {
    const uint8_t *to = insn + insn_len + i32_at(insn + disp_off);
    return to >= lo && to < hi ? to : nullptr;
}

bool check_hash(const uint8_t *fn, const uint8_t *text, uint32_t text_size, uint32_t len, uint64_t hash,
                const uint16_t *masked, size_t n_masked, const char *what, char *why, size_t n) {
    if (!fn || fn < text || (size_t)(fn - text) + len > text_size)
        return fail(why, n, "%s runs out of the code", what);
    if (modkit::scan::masked_hash(fn, len, masked, n_masked) != hash) return fail(why, n, "%s has changed", what);
    return true;
}

template <size_t N>
bool check_hash_a(const uint8_t *fn, const uint8_t *text, uint32_t text_size, uint32_t len, uint64_t hash,
                  const uint16_t (&masked)[N], const char *what, char *why, size_t n) {
    return check_hash(fn, text, text_size, len, hash, masked, N, what, why, n);
}

enum AnchorId {
    A_BLEND_CALL,
    A_SET_CALL,
    A_SIGHT_CALL,
    A_ANIM_HAS_TAG,
    A_UI_RENDER,
    A_UI_SPRITE,
    A_UI_FX1,
    A_UI_FX2,
    A_UI_FX3,
    A_LB_FORCE_CALL,
    A_LETTERBOX_REF2,
    A_DIFFICULTY,
    A_GAME_TYPE,
    A_GAME_PTR_REF,
    A_STAMINA_CALL,
    A_SKILL_KEY,
    A_SYS_LANG_REF,
    A_CONE_SCALE,
    A_PLAYER_VT_REF,
    A_PLAYER_DAMAGE,
    A_SET_USERCMD,
    A_SPREAD_CALL,
    A_IN_HAND,
    A_COUNT
};

static const char *const kAnchorText[A_COUNT] = {
    pat::kBlendCallAnchor,     pat::kSetCallAnchor,   pat::kSightCallAnchor,   pat::kAnimHasTagAnchor,
    pat::kUiRenderAnchor,      pat::kUiSpriteAnchor,  pat::kUiFx1Anchor,       pat::kUiFx2Anchor,
    pat::kUiFx3Anchor,         pat::kLbForceCallAnchor, pat::kLetterboxRef2Anchor, pat::kDifficultyAnchor,
    pat::kGameTypeAnchor,      pat::kGamePtrRefAnchor, pat::kStaminaCallAnchor, pat::kSkillKeyAnchor,
    pat::kSysLangRefAnchor,    pat::kConeScaleAnchor, pat::kPlayerVtRefAnchor, pat::kPlayerDamageAnchor,
    pat::kSetUsercmdAnchor,    pat::kSpreadCallAnchor, pat::kInHandAnchor,
};

const uint8_t *anchor_once(const modkit::scan::Found *found, AnchorId id, const uint8_t *text, const char *what,
                           char *why, size_t n) {
    if (found[id].count != 1) return fail(why, n, "%s found %u times", what, (unsigned)found[id].count), nullptr;
    return text + found[id].at;
}

}  // namespace

bool is_game(const wchar_t *exe_path) {
    if (!exe_path) return false;
    const wchar_t *name = exe_path;
    for (const wchar_t *p = exe_path; *p; p++)
        if (*p == L'\\' || *p == L'/') name = p + 1;
    return _wcsicmp(name, L"EvilWithin.exe") == 0;
}

bool code_ready(const uint8_t *base) {
    uint32_t text_rva = 0, text_size = 0;
    if (!modkit::scan::section(base, ".text", &text_rva, &text_size) || text_size < 0x1000) return false;
    modkit::scan::Pattern pats[2];
    modkit::scan::Found found[2];
    if (!modkit::scan::parse(pat::kBlendCallAnchor, &pats[0]) || !modkit::scan::parse(pat::kUiSpriteAnchor, &pats[1]))
        return false;
    modkit::scan::find(base + text_rva, text_size, pats, 2, found);
    return found[0].count == 1 || found[1].count == 1;
}

bool find_game_at(const uint8_t *base, uint64_t loaded_at, GameCode *out) {
    *out = {};
    uint32_t text_rva = 0, text_size = 0, rdata_rva = 0, rdata_size = 0, data_rva = 0, data_size = 0;
    if (!modkit::scan::section(base, ".text", &text_rva, &text_size) ||
        !modkit::scan::section(base, ".rdata", &rdata_rva, &rdata_size) ||
        !modkit::scan::section(base, ".data", &data_rva, &data_size))
        return fail(out->why, sizeof out->why, "missing .text, .rdata or .data section");

    const uint8_t *text = base + text_rva, *text_end = text + text_size;
    const uint8_t *rdata = base + rdata_rva, *rdata_end = rdata + rdata_size;
    const uint8_t *data = base + data_rva, *data_end = data + data_size;

    modkit::scan::Pattern pats[A_COUNT];
    modkit::scan::Found found[A_COUNT];
    for (int i = 0; i < A_COUNT; i++) {
        if (!modkit::scan::parse(kAnchorText[i], &pats[i]))
            return fail(out->why, sizeof out->why, "pattern %d failed to parse", i);
    }
    modkit::scan::find(text, text_size, pats, A_COUNT, found);
    out->has_sections = true;

    // ---- camera ----
    {
        auto &c = out->camera;
        const uint8_t *bc = anchor_once(found, A_BLEND_CALL, text, "camera blend call", c.why, sizeof c.why);
        const uint8_t *sc = bc ? anchor_once(found, A_SET_CALL, text, "camera set call", c.why, sizeof c.why) : nullptr;
        if (sc) {
            const uint8_t *bcall = bc + pat::kBlendCallAt, *scall = sc + pat::kSetCallAt;
            const uint8_t *bfn = rel32_branch(bcall, 0xe8, text, text_end);
            const uint8_t *sfn = rel32_branch(scall, 0xe8, text, text_end);
            if (check_hash_a(bfn, text, text_size, pat::kBlendLen, pat::kBlendHash, pat::kBlendMasked, "camera blend",
                             c.why, sizeof c.why) &&
                check_hash_a(sfn, text, text_size, pat::kSetLen, pat::kSetHash, pat::kSetMasked, "camera set", c.why,
                             sizeof c.why)) {
                c.blend = (uint8_t *)bfn;
                c.set = (uint8_t *)sfn;
                c.blend_call = (uint8_t *)bcall;
                c.set_call = (uint8_t *)scall;
                c.ok = true;
            }
        }
    }

    // ---- scope (also supplies and cross-checks r_letterBoxMode for hud) ----
    const volatile int *letterbox = nullptr;
    {
        auto &c = out->scope;
        const uint8_t *lc = anchor_once(found, A_LB_FORCE_CALL, text, "letterbox force call", c.why, sizeof c.why);
        const uint8_t *r2 =
            lc ? anchor_once(found, A_LETTERBOX_REF2, text, "letterbox second ref", c.why, sizeof c.why) : nullptr;
        if (r2) {
            const uint8_t *lcall = lc + pat::kLbForceCallAt;
            const uint8_t *lfn = rel32_branch(lcall, 0xe8, text, text_end);
            if (check_hash_a(lfn, text, text_size, pat::kLbForceLen, pat::kLbForceHash, pat::kLbForceMasked,
                             "letterbox force", c.why, sizeof c.why)) {
                const uint8_t *lb1 = rip_target(lfn + pat::kLbForceLetterboxAt, 2, 7, data, data_end);
                const uint8_t *lb2 = rip_target(r2 + pat::kLetterboxRef2At, 2, 7, data, data_end);
                if (!lb1 || lb1 != lb2) {
                    fail(c.why, sizeof c.why, "r_letterBoxMode address disagrees between two sites");
                } else {
                    letterbox = (const volatile int *)lb1;
                    c.lb_force = (uint8_t *)lfn;
                    c.lb_force_call = (uint8_t *)lcall;
                    c.letterbox = letterbox;
                    c.ok = true;
                }
            }
        }
    }

    // ---- hud ----
    {
        auto &c = out->hud;
        const uint8_t *ur = anchor_once(found, A_UI_RENDER, text, "sprite render", c.why, sizeof c.why);
        const uint8_t *s0 = ur ? anchor_once(found, A_UI_SPRITE, text, "UI sprite call", c.why, sizeof c.why) : nullptr;
        const uint8_t *s1 = s0 ? anchor_once(found, A_UI_FX1, text, "UI effect call 1", c.why, sizeof c.why) : nullptr;
        const uint8_t *s2 = s1 ? anchor_once(found, A_UI_FX2, text, "UI effect call 2", c.why, sizeof c.why) : nullptr;
        const uint8_t *s3 = s2 ? anchor_once(found, A_UI_FX3, text, "UI effect call 3", c.why, sizeof c.why) : nullptr;
        if (s3) {
            const uint8_t *c0 = s0 + pat::kUiSpriteCallAt, *c1 = s1 + pat::kUiFx1CallAt;
            const uint8_t *c2 = s2 + pat::kUiFx2CallAt, *c3 = s3 + pat::kUiFx3CallAt;
            const uint8_t *calc = rel32_branch(c0, 0xe8, text, text_end);
            if (!letterbox) {
                fail(c.why, sizeof c.why, "r_letterBoxMode unavailable (%s)", out->scope.why);
            } else if (!calc || rel32_branch(c1, 0xe8, text, text_end) != calc ||
                       rel32_branch(c2, 0xe8, text, text_end) != calc ||
                       rel32_branch(c3, 0xe8, text, text_end) != calc) {
                fail(c.why, sizeof c.why, "UI placement calls don't all target Calc");
            } else if (c0 < ur || (size_t)(c0 - ur) > 0x2000) {
                fail(c.why, sizeof c.why, "UI sprite call isn't inside sprite render");
            } else if (check_hash_a(calc, text, text_size, pat::kCalcLen, pat::kCalcHash, pat::kCalcMasked, "Calc",
                                    c.why, sizeof c.why)) {
                c.calc = (uint8_t *)calc;
                c.ui_sprite = (uint8_t *)c0;
                c.ui_fx1 = (uint8_t *)c1;
                c.ui_fx2 = (uint8_t *)c2;
                c.ui_fx3 = (uint8_t *)c3;
                c.letterbox = letterbox;
                c.ok = true;
            }
        }
    }

    // ---- game_state (idGameLocal pointer, vtable, difficulty, game_type, game_time) ----
    {
        auto &c = out->game_state;
        const uint8_t *diff = anchor_once(found, A_DIFFICULTY, text, "difficulty getter", c.why, sizeof c.why);
        const uint8_t *gtype =
            diff ? anchor_once(found, A_GAME_TYPE, text, "game type getter", c.why, sizeof c.why) : nullptr;
        const uint8_t *gref =
            gtype ? anchor_once(found, A_GAME_PTR_REF, text, "idGameLocal ref", c.why, sizeof c.why) : nullptr;
        if (gref &&
            check_hash_a(diff, text, text_size, pat::kDifficultyLen, pat::kDifficultyHash, pat::kDifficultyMasked,
                         "difficulty getter", c.why, sizeof c.why) &&
            check_hash_a(gtype, text, text_size, pat::kGameTypeLen, pat::kGameTypeHash, pat::kGameTypeMasked,
                         "game type getter", c.why, sizeof c.why)) {
            const uint8_t *gp1 = rip_target(gref + pat::kGamePtrRef1At, 3, 7, data, data_end);
            const uint8_t *gp2 = rip_target(gref + pat::kGamePtrRef2At, 3, 7, data, data_end);
            if (!gp1 || gp1 != gp2) {
                fail(c.why, sizeof c.why, "idGameLocal pointer disagrees between two sites");
            } else {
                // find unique idGameLocal vtable in .rdata where SLOT_DIFFICULTY and SLOT_GAME_TYPE hold diff and gtype
                const uint64_t diff_va = loaded_at + (uint64_t)(diff - base);
                const uint64_t type_va = loaded_at + (uint64_t)(gtype - base);
                const uint8_t *vt = nullptr;
                uint32_t vt_count = 0;
                const size_t min_off = (size_t)SLOT_DIFFICULTY * 8;
                const size_t need_end = (size_t)(SLOT_GAME_TYPE + 1) * 8;
                for (size_t i = min_off; i + 8 <= rdata_size; i += 8) {
                    if (u64_at(rdata + i) != diff_va) continue;
                    size_t v = i - min_off;
                    if (v + need_end <= rdata_size && u64_at(rdata + v + (size_t)SLOT_GAME_TYPE * 8) == type_va) {
                        vt = rdata + v;
                        vt_count++;
                    }
                }
                if (vt_count != 1) {
                    fail(c.why, sizeof c.why, "idGameLocal vtable found %u times", (unsigned)vt_count);
                } else {
                    c.game_ptr = gp1;
                    c.game_vtable = vt;
                    c.difficulty = diff;
                    c.game_type = gtype;
                    c.ok = true;

                    // game time from SLOT_GAME_TIME of the found vtable
                    uint64_t gt_va = u64_at(vt + (size_t)SLOT_GAME_TIME * 8);
                    const uint8_t *gt = gt_va >= loaded_at ? base + (gt_va - loaded_at) : nullptr;
                    if (check_hash_a(gt, text, text_size, pat::kGameTimeLen, pat::kGameTimeHash, pat::kGameTimeMasked,
                                     "game time thunk", c.time_why, sizeof c.time_why)) {
                        int32_t timer_off = i32_at(gt + 3);
                        const uint8_t *tms = rel32_branch(gt + 7, 0xe9, text, text_end);
                        if (check_hash_a(tms, text, text_size, pat::kTimeMsLen, pat::kTimeMsHash, pat::kTimeMsMasked,
                                         "timer ms helper", c.time_why, sizeof c.time_why)) {
                            int8_t us_off = (int8_t)tms[3];  // mov r8, [rcx + 8]
                            c.game_time_us = timer_off + us_off;
                            c.time_ok = true;
                        }
                    }
                }
            }
        }
    }

    // ---- player vtable (used by crosshair and cross-checked by drain) ----
    const uint8_t *player_vt = nullptr;
    char player_vt_why[128] = {};
    {
        const uint8_t *vr = anchor_once(found, A_PLAYER_VT_REF, text, "idPlayer vtable ref", player_vt_why,
                                        sizeof player_vt_why);
        if (vr) {
            player_vt = rip_target(vr + pat::kPlayerVtRefAt, 3, 7, rdata, rdata_end);
            if (!player_vt) fail(player_vt_why, sizeof player_vt_why, "idPlayer vtable isn't in .rdata");
        }
    }

    // ---- crosshair ----
    {
        auto &c = out->crosshair;
        const uint8_t *sc = anchor_once(found, A_SIGHT_CALL, text, "sighting HUD call", c.why, sizeof c.why);
        const uint8_t *tag =
            sc ? anchor_once(found, A_ANIM_HAS_TAG, text, "animation tag reader", c.why, sizeof c.why) : nullptr;
        if (tag) {
            const uint8_t *scall = sc + pat::kSightCallAt;
            const uint8_t *sfn = rel32_branch(scall, 0xe8, text, text_end);
            if (!player_vt) {
                fail(c.why, sizeof c.why, "idPlayer vtable unavailable (%s)", player_vt_why);
            } else if (check_hash_a(sfn, text, text_size, pat::kSightAllowedLen, pat::kSightAllowedHash,
                                    pat::kSightAllowedMasked, "sighting visibility check", c.why, sizeof c.why) &&
                       check_hash(tag, text, text_size, pat::kAnimHasTagLen, pat::kAnimHasTagHash, nullptr, 0,
                                  "animation tag reader", c.why, sizeof c.why)) {
                c.sight_allowed = (uint8_t *)sfn;
                c.sight_allowed_call = (uint8_t *)scall;
                c.anim_has_tag = (uint8_t *)tag;
                c.player_vtable = player_vt;
                c.ok = true;
            }
        }
    }

    // ---- stamina ----
    {
        auto &c = out->stamina;
        const uint8_t *sc = anchor_once(found, A_STAMINA_CALL, text, "stamina call", c.why, sizeof c.why);
        if (sc) {
            const uint8_t *scall = sc + pat::kStaminaCallAt;
            const uint8_t *sfn = rel32_branch(scall, 0xe8, text, text_end);
            if (!out->game_state.ok) {
                fail(c.why, sizeof c.why, "game state unavailable (%s)", out->game_state.why);
            } else if (check_hash(sfn, text, text_size, pat::kStaminaAddLen, pat::kStaminaAddHash, nullptr, 0,
                                  "stamina reader", c.why, sizeof c.why)) {
                c.stamina_add = (uint8_t *)sfn;
                c.stamina_add_call = (uint8_t *)scall;
                c.player_upgrades = i32_at(sfn + 3);
                c.decl_stamina_num = i32_at(sfn + 9);
                c.player_stamina_level = i32_at(sfn + 0x13);
                c.decl_stamina_list = i32_at(sfn + 0x1a);
                c.ok = true;
            }
        }
    }

    // ---- skill_menu ----
    {
        auto &c = out->skill_menu;
        const uint8_t *sk = anchor_once(found, A_SKILL_KEY, text, "upgrade screen key builder", c.why, sizeof c.why);
        const uint8_t *sl =
            sk ? anchor_once(found, A_SYS_LANG_REF, text, "sys_lang cvar ref", c.why, sizeof c.why) : nullptr;
        if (sl && check_hash_a(sk, text, text_size, pat::kSkillKeyLen, pat::kSkillKeyHash, pat::kSkillKeyMasked,
                               "upgrade screen key builder", c.why, sizeof c.why)) {
            const uint8_t *fmt = rip_target(sk + pat::kSkillKeyFmtAt, 3, 7, rdata, rdata_end);
            const uint8_t *lang_str = rip_target(sl + pat::kSysLangRefAt, 3, 7, data, data_end);
            if (!fmt || (size_t)(rdata_end - fmt) < sizeof SKILL_FMT || memcmp(fmt, SKILL_FMT, sizeof SKILL_FMT)) {
                fail(c.why, sizeof c.why, "upgrade screen format string differs");
            } else if (!lang_str) {
                fail(c.why, sizeof c.why, "sys_lang pointer isn't in .data");
            } else {
                // cross-check cvar name at (sys_lang_str - 8) + 0x30 when the cvar has been initialized
                const uint8_t *cvar = lang_str - 8;
                uint64_t name_va = cvar >= data && cvar + 0x38 <= data_end ? u64_at(cvar + 0x30) : 0;
                const uint8_t *name_p = name_va >= loaded_at ? base + (name_va - loaded_at) : nullptr;
                if (name_va && (!name_p || name_p < rdata || name_p + 9 > rdata_end || memcmp(name_p, "sys_lang", 9))) {
                    fail(c.why, sizeof c.why, "sys_lang cvar name mismatch");
                } else {
                    c.skill_key = (uint8_t *)sk;
                    c.sys_lang_str = lang_str;
                    c.ok = true;
                }
            }
        }
    }

    // ---- accuracy ----
    {
        auto &c = out->accuracy;
        const uint8_t *ca = anchor_once(found, A_CONE_SCALE, text, "accuracy coneScale getter", c.why, sizeof c.why);
        if (ca) {
            const uint8_t *fn = (size_t)(ca - text) >= pat::kConeScaleAnchorAt ? ca - pat::kConeScaleAnchorAt : nullptr;
            if (!out->game_state.ok) {
                fail(c.why, sizeof c.why, "game state unavailable (%s)", out->game_state.why);
            } else if (check_hash_a(fn, text, text_size, pat::kConeScaleLen, pat::kConeScaleHash, pat::kConeScaleMasked,
                                    "accuracy coneScale getter", c.why, sizeof c.why)) {
                int upg1 = i32_at(fn + 0x0f), upg2 = i32_at(fn + 0x1c), upg3 = i32_at(fn + 0x3b);
                int wd1 = (int8_t)fn[0x18], wd2 = (int8_t)fn[0x31];
                if (upg1 != upg2 || upg1 != upg3 || wd1 != wd2) {
                    fail(c.why, sizeof c.why, "accuracy decl offsets disagree");
                } else {
                    c.cone_scale = (uint8_t *)fn;
                    c.weapon_upgrade_decl = i32_at(fn + 3);
                    c.weapon_decl = wd1;
                    c.decl_upgrade_settings = upg1;
                    c.upgrade_accuracy_num = i32_at(fn + 0x22);
                    c.weapon_accuracy_level = i32_at(fn + 0x35);
                    c.upgrade_accuracy_list = (int8_t)fn[0x42];
                    c.ok = true;
                }
            }
        }
    }

    // ---- drain ----
    {
        auto &c = out->drain;
        const uint8_t *dmg = anchor_once(found, A_PLAYER_DAMAGE, text, "player Damage", c.why, sizeof c.why);
        if (dmg) {
            if (!out->game_state.ok || !out->game_state.time_ok) {
                fail(c.why, sizeof c.why, "game time unavailable (%s)",
                     out->game_state.ok ? out->game_state.time_why : out->game_state.why);
            } else if (!player_vt) {
                fail(c.why, sizeof c.why, "idPlayer vtable unavailable (%s)", player_vt_why);
            } else if (check_hash_a(dmg, text, text_size, pat::kPlayerDamageLen, pat::kPlayerDamageHash,
                                    pat::kPlayerDamageMasked, "player Damage", c.why, sizeof c.why)) {
                const uint64_t dmg_va = loaded_at + (uint64_t)(dmg - base);
                const size_t slot_off = (size_t)SLOT_DAMAGE * 8;
                const uint8_t *slots[3] = {};
                uint32_t nslots = 0;
                for (size_t i = slot_off; i + 8 <= rdata_size; i += 8) {
                    if (u64_at(rdata + i) != dmg_va) continue;
                    if (nslots < 3) slots[nslots] = rdata + i;
                    nslots++;
                }
                const uint8_t *p_slot = player_vt + slot_off;
                if (nslots != 2 || (slots[0] != p_slot && slots[1] != p_slot)) {
                    fail(c.why, sizeof c.why, "player Damage vtable slots found %u times (expected 2 incl. idPlayer)",
                         (unsigned)nslots);
                } else {
                    c.player_damage = (uint8_t *)dmg;
                    c.player_slot = (uint8_t *)p_slot;
                    c.boxman_slot = (uint8_t *)(slots[0] == p_slot ? slots[1] : slots[0]);
                    c.ok = true;
                }
            }
        }
    }

    // ---- buffer ----
    {
        auto &c = out->buffer;
        const uint8_t *su = anchor_once(found, A_SET_USERCMD, text, "usercmd setter", c.why, sizeof c.why);
        const uint8_t *sc = su ? anchor_once(found, A_SPREAD_CALL, text, "spread call", c.why, sizeof c.why) : nullptr;
        const uint8_t *ih = sc ? anchor_once(found, A_IN_HAND, text, "item-in-hand getter", c.why, sizeof c.why)
                               : nullptr;
        if (ih) {
            const uint8_t *scall = sc + pat::kSpreadCallAt;
            const uint8_t *sfn = rel32_branch(scall, 0xe8, text, text_end);
            if (!out->game_state.ok || !out->game_state.time_ok) {
                fail(c.why, sizeof c.why, "game time unavailable (%s)",
                     out->game_state.ok ? out->game_state.time_why : out->game_state.why);
            } else if (check_hash_a(su, text, text_size, pat::kSetUsercmdLen, pat::kSetUsercmdHash,
                                    pat::kSetUsercmdMasked, "usercmd setter", c.why, sizeof c.why) &&
                       check_hash_a(sfn, text, text_size, pat::kSpreadLen, pat::kSpreadHash, pat::kSpreadMasked,
                                    "spread getter", c.why, sizeof c.why) &&
                       check_hash(ih, text, text_size, pat::kInHandLen, pat::kInHandHash, nullptr, 0,
                                  "item-in-hand getter", c.why, sizeof c.why)) {
                const uint8_t *aw = rel32_branch(sfn + pat::kSpreadAsWeaponCallAt, 0xe8, text, text_end);
                const uint8_t *cs = rel32_branch(sfn + pat::kSpreadConeScaleCallAt, 0xe8, text, text_end);
                if (!check_hash_a(aw, text, text_size, pat::kAsWeaponLen, pat::kAsWeaponHash, pat::kAsWeaponMasked,
                                  "item-to-weapon cast", c.why, sizeof c.why)) {
                    // fail() already populated c.why
                } else if (out->accuracy.ok && cs != out->accuracy.cone_scale) {
                    fail(c.why, sizeof c.why, "spread's coneScale call disagrees with accuracy getter");
                } else {
                    c.set_usercmd = (uint8_t *)su;
                    c.spread = (uint8_t *)sfn;
                    c.spread_call = (uint8_t *)scall;
                    c.in_hand = (uint8_t *)ih;
                    c.as_weapon = (uint8_t *)aw;
                    c.weapon_decl = out->accuracy.ok ? out->accuracy.weapon_decl : 8;
                    c.ok = true;
                }
            }
        }
    }

    return true;
}

}  // namespace tew
