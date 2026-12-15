// SPDX-License-Identifier: MIT

// skill_menu_test.cpp: tests of the shared upgrade screen key hook (core/skill_menu.cpp)
//
//   skill_menu_test.exe [case ...]

#include "core/skill_menu.cpp"

#include "../fakes.h"
#include "arc-modkit/test.h"

using namespace tew;
using modkit::test::check;

static const char *g_fake_key;

// build a small runnable key function starting with mov [rsp+8], rbx (5 bytes) and returning g_fake_key
static uint8_t *skill_image(SkillMenuCode *out) {
    uint8_t *base = new_image(0x2000);
    uint8_t stub[] = {0x48, 0x89, 0x5c, 0x24, 0x08, 0x48, 0xb8, 0, 0, 0, 0, 0, 0, 0, 0, 0x48, 0x8b, 0x00, 0xc3};
    uint64_t pk = (uint64_t)&g_fake_key;
    memcpy(stub + 7, &pk, 8);
    memcpy(base + 0x100, stub, sizeof stub);
    FlushInstructionCache(GetCurrentProcess(), base, 0x2000);
    *out = {};
    out->ok = true;
    out->skill_key = base + 0x100;
    out->sys_lang_str = base + 0x800;
    return base;
}

static const char *rewrite_a(const char *key, const char *lang) {
    if (!strcmp(key, "key_a") && !strcmp(lang, "english")) return "A_EN";
    return nullptr;
}

static const char *rewrite_b(const char *key, const char *lang) {
    if (!strcmp(key, "key_b") && !strcmp(lang, "german")) return "B_DE";
    return nullptr;
}

static void skill_menu_attaches_once_and_dispatches() {
    SkillMenuCode bad = {};
    check(skill_menu::attach(bad, rewrite_a) == skill_menu::MISMATCH,
          "skill_menu: returns MISMATCH when SkillMenuCode isn't resolved");

    SkillMenuCode code = {};
    uint8_t *base = skill_image(&code);
    skill_menu::g_skill_key = nullptr;
    skill_menu::g_num_rewriters = 0;

    check(skill_menu::attach(code, rewrite_a) == skill_menu::ATTACHED, "skill_menu: first attach succeeds");
    uint8_t first_jmp[5];
    memcpy(first_jmp, code.skill_key, 5);
    check(first_jmp[0] == 0xe9, "skill_menu: skill_key starts with a jump");
    check(skill_menu::attach(code, rewrite_b) == skill_menu::ATTACHED && !memcmp(code.skill_key, first_jmp, 5),
          "skill_menu: second attach reuses the existing detour without repatching");

    static char lang[16] = "english";
    char *lp = lang;
    memcpy(base + 0x800, &lp, 8);
    typedef const char *(*key_fn)(void *, int, int, int, int);
    auto call = (key_fn)(void *)code.skill_key;

    g_fake_key = "key_a";
    check(!strcmp(call(nullptr, 0, 0, 0, 0), "A_EN"), "skill_menu: first rewriter handles its key");
    g_fake_key = "key_b";
    check(!strcmp(call(nullptr, 0, 0, 0, 0), "key_b"), "skill_menu: unmatched language passes key through");
    snprintf(lang, sizeof lang, "german");
    check(!strcmp(call(nullptr, 0, 0, 0, 0), "B_DE"), "skill_menu: second rewriter handles its key");
    g_fake_key = "key_other";
    check(!strcmp(call(nullptr, 0, 0, 0, 0), "key_other"), "skill_menu: other keys pass through untouched");

    skill_menu::g_skill_key = nullptr;
    skill_menu::g_sys_lang_str = nullptr;
    skill_menu::g_num_rewriters = 0;
    VirtualFree(base, 0, MEM_RELEASE);
}

static const modkit::test::Case CASES[] = {
    CASE(skill_menu_attaches_once_and_dispatches),
};

int main(int argc, char **argv) { return modkit::test::run(CASES, argc, argv); }
