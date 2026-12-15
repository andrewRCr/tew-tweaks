// SPDX-License-Identifier: MIT

// skill_menu_test.cpp: tests of the shared upgrade screen key hook (core/skill_menu.cpp)
//
//   skill_menu_test.exe [case ...]

#include "core/skill_menu.cpp"

#include "../fakes.h"
#include "arc-modkit/test.h"

using namespace tew;
using modkit::test::check;

static const size_t SKILL_IMAGE = RVA_SYS_LANG + 0x1000;
static const char *g_fake_key;

static uint8_t *skill_image() {
    uint8_t *base = new_image(SKILL_IMAGE);
    // stand-in key function starting with SIG_SKILL_KEY's first 5 bytes: mov [rsp+8], rbx; mov rax, &g_fake_key; mov rax, [rax]; ret
    uint8_t stub[] = {0x48, 0x89, 0x5c, 0x24, 0x08, 0x48, 0xb8, 0, 0, 0, 0, 0, 0, 0, 0, 0x48, 0x8b, 0x00, 0xc3};
    uint64_t pk = (uint64_t)&g_fake_key;
    memcpy(stub + 7, &pk, 8);
    memcpy(base + RVA_SKILL_KEY, SIG_SKILL_KEY, sizeof SIG_SKILL_KEY);
    memcpy(base + RVA_SKILL_KEY, stub, sizeof stub);
    // copy full signature check bytes? SIG_SKILL_KEY is 32 bytes; keep it intact for code_match tests in a separate helper
    return base;
}

static uint8_t *skill_match_image() {
    uint8_t *base = new_image(SKILL_IMAGE);
    memcpy(base + RVA_SKILL_KEY, SIG_SKILL_KEY, sizeof SIG_SKILL_KEY);
    int32_t rel = (int32_t)(RVA_SKILL_FMT - (RVA_SKILL_KEY_FMT + 7));
    uint8_t lea[7] = {0x48, 0x8d, 0x15};
    memcpy(lea + 3, &rel, 4);
    memcpy(base + RVA_SKILL_KEY_FMT, lea, 7);
    memcpy(base + RVA_SKILL_FMT, SKILL_FMT, sizeof SKILL_FMT);
    return base;
}

static void skill_menu_code_match() {
    uint8_t *base = new_image(SKILL_IMAGE);
    check(!skill_code_matches(base), "skill_menu: an empty image doesn't match");
    memcpy(base + RVA_SKILL_KEY, SIG_SKILL_KEY, sizeof SIG_SKILL_KEY);
    int32_t rel = (int32_t)(RVA_SKILL_FMT - (RVA_SKILL_KEY_FMT + 7));
    uint8_t lea[7] = {0x48, 0x8d, 0x15};
    memcpy(lea + 3, &rel, 4);
    memcpy(base + RVA_SKILL_KEY_FMT, lea, 7);
    check(!skill_code_matches(base), "skill_menu: missing key format doesn't match");
    memcpy(base + RVA_SKILL_FMT, SKILL_FMT, sizeof SKILL_FMT);
    check(skill_code_matches(base), "skill_menu: the expected code matches");
    VirtualFree(base, 0, MEM_RELEASE);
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
    uint8_t *empty = new_image(SKILL_IMAGE);
    check(skill_menu::attach(empty, rewrite_a) == skill_menu::MISMATCH && empty[RVA_SKILL_KEY] == 0,
          "skill_menu: returns MISMATCH and leaves code alone when signatures don't match");
    VirtualFree(empty, 0, MEM_RELEASE);

    uint8_t *base = skill_match_image();
    check(skill_menu::attach(base, rewrite_a) == skill_menu::ATTACHED, "skill_menu: first attach succeeds");
    uint8_t first_jmp[5];
    memcpy(first_jmp, base + RVA_SKILL_KEY, 5);
    check(first_jmp[0] == 0xe9, "skill_menu: RVA_SKILL_KEY starts with a jump");
    check(skill_menu::attach(base, rewrite_b) == skill_menu::ATTACHED &&
              !memcmp(base + RVA_SKILL_KEY, first_jmp, 5),
          "skill_menu: second attach reuses the existing detour without repatching");
    VirtualFree(base, 0, MEM_RELEASE);

    // dispatch through a runnable stand-in key function
    uint8_t *run_base = skill_image();
    skill_menu::g_base = run_base;
    skill_menu::g_num_rewriters = 0;
    skill_menu::add_rewriter(rewrite_a);
    skill_menu::add_rewriter(rewrite_b);
    uint8_t *fn = run_base + RVA_SKILL_KEY;
    check(modkit::detour(fn, 5, (const void *)skill_menu::h_skill_key, (void **)&skill_menu::o_skill_key),
          "skill_menu: detour installs on runnable stand-in");
    static char lang[16] = "english";
    char *lp = lang;
    memcpy(run_base + RVA_SYS_LANG + 8, &lp, 8);
    typedef const char *(*key_fn)(void *, int, int, int, int);
    auto call = (key_fn)(void *)fn;

    g_fake_key = "key_a";
    check(!strcmp(call(nullptr, 0, 0, 0, 0), "A_EN"), "skill_menu: first rewriter handles its key");
    g_fake_key = "key_b";
    check(!strcmp(call(nullptr, 0, 0, 0, 0), "key_b"), "skill_menu: unmatched language passes key through");
    snprintf(lang, sizeof lang, "german");
    check(!strcmp(call(nullptr, 0, 0, 0, 0), "B_DE"), "skill_menu: second rewriter handles its key");
    g_fake_key = "key_other";
    check(!strcmp(call(nullptr, 0, 0, 0, 0), "key_other"), "skill_menu: other keys pass through untouched");

    skill_menu::g_base = nullptr;
    skill_menu::g_num_rewriters = 0;
    VirtualFree(run_base, 0, MEM_RELEASE);
}

static const modkit::test::Case CASES[] = {
    CASE(skill_menu_code_match),
    CASE(skill_menu_attaches_once_and_dispatches),
};

int main(int argc, char **argv) { return modkit::test::run(CASES, argc, argv); }
