// SPDX-License-Identifier: MIT

// game_test.cpp: tests of executable check and pattern/hash code finder (core/game.cpp)
//
//   game_test.exe [--image <file>] [case ...]
//
// with --image, a memory image of the running Steam EvilWithin.exe (its bytes from the image base to SizeOfImage),
// find_game_at runs against the real code and checks every resolved subsystem, extracted offset, and mutation refusal;
// without it, the real-image case is skipped.

#include "core/game.cpp"

#include "../fakes.h"
#include "arc-modkit/check.h"
#include "arc-modkit/test.h"

using namespace tew;
using modkit::test::check;

// ---- executable name & empty image ----------------------------------------------------------------------------------

static void is_game_checks_exe_name() {
    check(is_game(L"EvilWithin.exe"), "bare EvilWithin.exe matches");
    check(is_game(L"C:\\Steam\\steamapps\\common\\TheEvilWithin\\EvilWithin.exe"), "Windows path matches");
    check(is_game(L"/games/the_evil_within/evilwithin.exe"), "POSIX path and lowercase match");
    check(!is_game(L"C:\\test\\load_test.exe"), "another exe doesn't match");
    check(!is_game(L"EvilWithin.exe.bak"), "suffix doesn't match");
    check(!is_game(L""), "empty path doesn't match");
    check(!is_game(nullptr), "null path doesn't match");
}

static void find_game_rejects_empty_image() {
    uint8_t *empty = new_image(0x2000);
    GameCode g = {};
    check(!code_ready(empty), "code_ready is false on an empty buffer");
    check(!find_game(empty, &g) && !g.has_sections && g.why[0] != 0,
          "find_game rejects an image without readable PE sections");
    check(!g.camera.ok && !g.hud.ok && !g.stamina.ok && !g.accuracy.ok && !g.drain.ok && !g.buffer.ok,
          "every subsystem stays !ok");
    VirtualFree(empty, 0, MEM_RELEASE);
}

// ---- the real game --------------------------------------------------------------------------------------------------

static void real_game_find_and_verify() {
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
    check(all && modkit::pe_timestamp(img) == KNOWN_STEAM_TIMESTAMP, "image PE timestamp is the known Steam build's");
    check(all && code_ready(img), "code_ready sees the decrypted .text anchors");

    GameCode g = {};
    check(all && find_game_at(img, 0x140000000ull, &g) && g.has_sections, "find_game_at scans the real PE sections");
    check(g.camera.ok, g.camera.ok ? "camera resolved and hashed" : g.camera.why);
    check(g.crosshair.ok, g.crosshair.ok ? "crosshair resolved and hashed" : g.crosshair.why);
    check(g.hud.ok, g.hud.ok ? "hud resolved and hashed" : g.hud.why);
    check(g.scope.ok, g.scope.ok ? "scope resolved and hashed" : g.scope.why);
    check(g.game_state.ok, g.game_state.ok ? "game_state resolved and hashed" : g.game_state.why);
    check(g.game_state.time_ok, g.game_state.time_ok ? "game_state time resolved and hashed" : g.game_state.time_why);
    check(g.stamina.ok, g.stamina.ok ? "stamina resolved and hashed" : g.stamina.why);
    check(g.skill_menu.ok, g.skill_menu.ok ? "skill_menu resolved and hashed" : g.skill_menu.why);
    check(g.accuracy.ok, g.accuracy.ok ? "accuracy resolved and hashed" : g.accuracy.why);
    check(g.drain.ok, g.drain.ok ? "drain resolved and hashed" : g.drain.why);
    check(g.buffer.ok, g.buffer.ok ? "buffer resolved and hashed" : g.buffer.why);

    check(g.game_state.game_time_us == 0x8b130, "extracted game_time_us offset is 0x8b130");
    check(g.stamina.player_upgrades == 0x8b08 && g.stamina.player_stamina_level == 0x8b28 &&
              g.stamina.decl_stamina_list == 0xa8 && g.stamina.decl_stamina_num == 0xb0,
          "extracted stamina offsets match Steam build");
    check(g.accuracy.weapon_upgrade_decl == 0x98 && g.accuracy.weapon_decl == 8 &&
              g.accuracy.weapon_accuracy_level == 0x80 && g.accuracy.decl_upgrade_settings == 0x2a8 &&
              g.accuracy.upgrade_accuracy_list == 0x78 && g.accuracy.upgrade_accuracy_num == 0x80 &&
              g.buffer.weapon_decl == 8,
          "extracted accuracy and weapon offsets match Steam build");

    // mutating one unmasked byte inside cone_scale fails accuracy only and leaves unrelated subsystems intact
    if (g.accuracy.ok && g.accuracy.cone_scale) {
        g.accuracy.cone_scale[10] ^= 0xff;
        GameCode g2 = {};
        find_game_at(img, 0x140000000ull, &g2);
        g.accuracy.cone_scale[10] ^= 0xff;
        check(!g2.accuracy.ok && strstr(g2.accuracy.why, "has changed") != nullptr && g2.camera.ok && g2.hud.ok &&
                  g2.stamina.ok,
              "mutated byte in cone_scale fails accuracy with 'has changed' and keeps other subsystems ok");
    }

    // mutating a camera anchor fails camera only
    if (g.camera.ok && g.camera.blend_call) {
        g.camera.blend_call[0] ^= 0xff;
        GameCode g3 = {};
        find_game_at(img, 0x140000000ull, &g3);
        g.camera.blend_call[0] ^= 0xff;
        check(!g3.camera.ok && g3.hud.ok && g3.accuracy.ok,
              "mutated camera anchor fails camera only and keeps other subsystems ok");
    }

    if (img) VirtualFree(img, 0, MEM_RELEASE);
}

static const modkit::test::Case CASES[] = {
    CASE(is_game_checks_exe_name),
    CASE(find_game_rejects_empty_image),
    CASE(real_game_find_and_verify),
};

int main(int argc, char **argv) { return modkit::test::run(CASES, argc, argv); }
