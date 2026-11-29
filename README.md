# TEW_Tweaks

Tweaks for The Evil Within on Steam, set in an ini. Version 0.2 has one: the camera's field of view, with its own
setting while aiming.

With the letterbox off the game's camera is tight: 65 degrees horizontally, and 48 while aiming a gun with the camera
pulled in to 10 units from the character, so the character's head and body can leave the screen. The game's own
`g_fov` setting changes nothing.

## Settings

`TEW_Tweaks.ini`, beside the DLL:

| Setting        | Default | Unmodded | What it sets                                                                 |
|----------------|---------|----------|------------------------------------------------------------------------------|
| `fov`          | 78      | 65       | Horizontal field of view of the standard camera; every other mode that isn't an aim moves with it in proportion, up to this view |
| `aim_fov`      | 68      | 48       | Horizontal field of view while aiming a gun; other aims narrower than the standard camera move with it in proportion, up to the standard view |
| `aim_distance` | 25      | 0        | Added to the camera's distance from the character while aiming (the gun aim's is 10) |
| `log`          | 1       |          | `TEW_Tweaks.log`: 0 none, 1 start-up and each camera mode the first time it's used |

A mode that would end up wider than the standard view stops there, or at the game's own angle for it where that is
wider: at the defaults sneaking (75 unmodded) and climbing stairs (70) come to 78 with walking, and ladders keep 80.
The throwable aim, which the game keeps at the standard view, follows it. Scopes (modes under 25 degrees) are left
alone. 0 leaves a setting as the game has it.

## Install

Needs the Steam version of the game (its last update, 2018). Other versions are left unchanged: the DLL checks the
executable and its code before changing anything, and says so in its log.

- Copy `dinput8.dll` and `TEW_Tweaks.ini` into the game's folder, beside `EvilWithin.exe`.
- On Linux or Steam Deck (Proton), also set the game's launch options to `WINEDLLOVERRIDES="dinput8=n,b" %command%`.

To remove it, delete `dinput8.dll`, `TEW_Tweaks.ini` and `TEW_Tweaks.log`.

## How it works

The game's third-person camera runs in modes named in each level's camera settings: standing, running, sneaking, a
gun aim and so on. Each mode has its own field of view, distance from the character, height and blend time. When the
mode changes, the game copies the new mode's settings and hands the copy to one of two functions. One blends the
camera toward them, the other sets them at once. The DLL redirects the one call to each. It widens the copy's field
of view (and, for an aim, its distance) and passes the copy on. The level's settings are never written, and the
game's own blend carries the change into and out of aiming. `src/tew_tweaks.c` has the details, including the
addresses and the bytes it checks.

The executable's code is encrypted on disk by Steam's DRM and decrypted as the game starts, after the DLL has
loaded. The DLL waits for the expected code to appear, then makes its change.

## Build

    python3 build.py <llvm-mingw's x86_64-w64-mingw32-clang> [out dir]

It builds `dinput8.dll` (no PE timestamp, so the same compiler gives the same bytes) and copies the ini into
`build/`. Built with llvm-mingw 20261117 (UCRT).

Tests, run outside the game under Wine:

    x86_64-w64-mingw32-clang -O2 -static -o patch_test.exe tests/patch_test.c
    wine patch_test.exe [memory image of the running game's EvilWithin.exe]
    x86_64-w64-mingw32-clang -O2 -static -o load_test.exe tests/load_test.c
    WINEDLLOVERRIDES="dinput8=n,b" wine load_test.exe <folder holding dinput8.dll and a test ini>

`patch_test` checks the mode rules, the hooks and the code checks on a made-up image (and, given one, on the real
code). `load_test` loads the DLL, checks that `DirectInput8Create` reaches the system's dinput8, and checks the log.
The test ini is `fov=70`, `aim_fov=60`, `aim_distance=5`, `log=1`.

## Tested

- 2026-11-28, in game (Steam build 2708258, Proton 11.0, 3840x2160): the standard view measured 65 degrees
  horizontally (39.6 vertically) and the handgun's aim 48 (28.2), with the aim camera at distance 10. The defaults
  came from trying values in the running game: 78 degrees standard, 68 aiming, aim distance 30.
- 2026-11-29, 0.1 in game, with the default ini: it loaded and redirected both calls. With no input after loading a
  save, the standard view measured 78 degrees; the handgun's aim 68, with the camera at distance 30 and the game's own
  350 ms blend; the throwable aim, running and sprinting 78. Cutscenes and scripted cameras blended from these
  smoothly. Sneaking measured 90 (75 unmodded), too wide in play.
- 2026-11-29, 0.2 outside the game, under Wine proton-11.0-3: `patch_test` passed all 40 checks, including the code
  checks against the game's code; `load_test` passed.
- 2026-11-29, 0.2 in game, with the default ini: its log showed the standard view and running at 65 -> 78 degrees,
  each sneaking mode at 75 -> 78, and the handgun's aim at 48 -> 68 with the camera at distance 10 -> 35.
