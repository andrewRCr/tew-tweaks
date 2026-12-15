// SPDX-License-Identifier: MIT

// game_test.cpp: tests of the code checks (core/game.cpp) against the real game
//
//   game_test.exe [--image <file>] [case ...]
//
// with --image, a memory image of the running Steam EvilWithin.exe (its bytes from the image base to SizeOfImage),
// the code checks run against the real code; without it, the case is skipped. the made-up images that check each
// part's code match are in that part's test

#include "core/game.cpp"

#include "../fakes.h"
#include "arc-modkit/test.h"

using namespace tew;
using modkit::test::check;

// ---- the real game -----------------------------------------------------------------------------------------------

static void real_game_code_matches() {
    const char *image = modkit::test::option("--image");
    if (!image) return modkit::test::skip("no --image: the real code isn't checked");
    HANDLE f = CreateFileA(image, GENERIC_READ, FILE_SHARE_READ, nullptr, OPEN_EXISTING, 0, nullptr);
    LARGE_INTEGER sz = {};
    GetFileSizeEx(f, &sz);
    uint8_t *img = (uint8_t *)VirtualAlloc(nullptr, (SIZE_T)sz.QuadPart, MEM_RESERVE | MEM_COMMIT, PAGE_READWRITE);
    DWORD got = 0;
    size_t done = 0;
    while (img && done < (size_t)sz.QuadPart &&
           ReadFile(f, img + done,
                    (DWORD)((size_t)sz.QuadPart - done > (1u << 30) ? (1u << 30) : (size_t)sz.QuadPart - done), &got,
                    nullptr) &&
           got)
        done += got;
    CloseHandle(f);
    bool all = done == (size_t)sz.QuadPart && done > 0x400;
    check(all && modkit::pe_timestamp(img) == EXPECT_TIMESTAMP, "the image's PE timestamp is the supported build's");
    check(all && code_matches(img), "the real code matches");
    check(all && crosshair_code_matches(img), "the real sighting HUD and animation tag reader match");
    check(all && hud_code_matches(img), "the real UI code matches");
    check(all && lb_code_matches(img), "the real letterbox code matches");
    check(all && skill_code_matches(img), "the real upgrade screen code matches");
    check(all && stamina_code_matches_at(img, 0x140000000ull),
          "the real stamina code matches (vtable slots as written at the image's base, 0x140000000)");
    check(all && accuracy_code_matches_at(img, 0x140000000ull), "the real accuracy code matches");
    check(all && drain_code_matches_at(img, 0x140000000ull), "the real damage code and game time match");
    check(all && buffer_code_matches_at(img, 0x140000000ull), "the real fire and command code matches");
    if (img) VirtualFree(img, 0, MEM_RELEASE);
}

static const modkit::test::Case CASES[] = {
    CASE(real_game_code_matches),
};

int main(int argc, char **argv) { return modkit::test::run(CASES, argc, argv); }
