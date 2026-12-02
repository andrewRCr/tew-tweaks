# TEW_Tweaks

Tweaks for The Evil Within on Steam, each one a setting in `TEW_Tweaks.ini`:

- **Field of view.** A wider camera, with a setting of its own while you aim a gun and the aim camera further back, so
  your character stays on screen with the letterbox off.
- **The HUD's place.** With the letterbox off, the health and stamina bars, matches and ammo move up toward the corner,
  or to the bottom right of the screen.
- **A full-screen rifle scope.** With the letterbox off, the scope keeps the bars off too, and its image fills the
  screen.
- **More stamina, as the game's newer (non-Steam) PC version has it:** 2 s more sprinting at full speed at every
  upgrade level, on Casual and Survival as that version does, or on every difficulty, with the upgrade screen to match.
- **Enemy grabs drain health at the intended speed.** Above 30 fps grabs drain your health too fast (twice as fast at
  60); the mod keeps the 30 fps rate at any frame rate.
- **A trigger buffer.** While you aim, a shot pressed a moment before the gun is ready still fires as soon as it is
  ready, rather than being lost.

## What it needs

- The Evil Within on Steam, at its last update (2018). On any other version, such as the Microsoft Store's, the mod
  changes nothing, and its log says so.
- Windows, or Linux and Steam Deck through Proton. No loader: the game loads the mod's `dinput8.dll` itself.

## Install

- Copy `dinput8.dll` and `TEW_Tweaks.ini` into the game's folder, beside `EvilWithin.exe`.
- On Linux or Steam Deck (Proton), also set the game's launch options to `WINEDLLOVERRIDES="dinput8=n,b" %command%`.

To remove it, delete `dinput8.dll`, `TEW_Tweaks.ini` and `TEW_Tweaks.log`, and the launch options if you set them.

It works alongside [EvilWithinFix](https://github.com/TheBiemGamer/EvilWithinFix), which adds ultrawide support, a
borderless window and more. Both can widen the field of view: use one, or the two multiply.

## Settings

`TEW_Tweaks.ini`, beside the DLL:

| Setting        | Default | Unmodded | What it sets                                                                 |
|----------------|---------|----------|------------------------------------------------------------------------------|
| `fov`          | 78      | 65       | `[fov]`: horizontal field of view of the standard camera, 40 to 120 (0 off); every other mode that isn't an aim moves with it in proportion, up to this view |
| `aim_fov`      | 68      | 48       | `[fov]`: horizontal field of view while aiming a gun, 30 to 120 (0 off); other aims narrower than the standard camera move with it in proportion, up to the standard view |
| `aim_distance` | 25      | 0        | `[fov]`: added to the camera's distance from the character while aiming (the gun aim's is 10), up to 85, which puts it as far back as the standard view's 95 |
| `toward_edge`  | 62      | 0        | `[hud]`: with the letterbox off, moves the HUD this much toward its edge of the screen (up at `top_left`, down at `bottom_right`), in units of a 720-line screen (a letterbox bar is 104 at 16:9), up to 360 |
| `position`     | top_left | top_left | `[hud]`: `top_left` where the game puts the HUD, `bottom_right` in the bottom-right corner (main story only) |
| `fullscreen_scope` | 1   | 0        | `[hud]`: with the letterbox off, 1 keeps the bars off in the rifle scope and fills the screen with its image; 0 leaves the game's bars, and the raised HUD drops back below them while scoped |
| `extra_base`   | casual_survival | off | `[stamina]`: in the main story, stamina as the game's newer (non-Steam) PC version has it; `casual_survival` on Casual and Survival, as that version does, `all` on every difficulty, `off` as this version has it, unmodded |
| `grab_drain_30fps` | 1   | 0        | `[fixes]`: fixes enemy grabs draining your health faster than intended above 30 fps; 1 the intended speed at any frame rate, 0 off |
| `trigger_buffer_ms` | 150 | 0       | `[gunplay]`: while aiming a gun, fire stays held up to this many milliseconds after you let go, until the gun fires; 0 off, up to 500. Main story only, and not for the crossbow or hip fire |
| `log`          | 1       |          | `TEW_Tweaks.log`: 0 none, 1 start-up, each camera mode and raised HUD element the first time it's used, and what the stamina setup finds when it changes, 2 also every other piece of UI, the scope's timing and each press the trigger buffer holds or passes over |

A mode that would end up wider than the standard view stops there, or at the game's own angle for it where that is
wider: at the defaults sneaking (75 unmodded) and climbing stairs (70) come to 78 with walking, and ladders keep 80.
The throwable aim, which the game keeps at the standard view, follows it. Scopes (modes under 25 degrees) are left
alone. A number at 0 turns its setting off.

## Tested

Version 1.0 was tested on the Steam version's last update with the letterbox off, on Nightmare saves in the main
story: on Linux under Proton 11.0 at 3840x2160 (16:9) and 60 fps, and on Windows 11 at 2560x1440 (16:9). Version 0.7,
which patches the game in the same places, was also tested alongside EvilWithinFix v1.2.0.

Not tested: other resolutions and aspect ratios (ultrawide among them), and the DLCs. The upgrade screen's
new sprint times were seen in game in English only; the other six languages' text was checked against the newer
version's files. No known issues.

## Build

C++20, built with llvm-mingw 20261117 (UCRT), no outside libraries. From this folder:

    python3 build.py <llvm-mingw>/bin/x86_64-w64-mingw32-clang++ [out dir]

builds `dinput8.dll` into `build/` (or the folder given) and copies the ini beside it; the same compiler gives the
same bytes. To build and run every test, outside the game (under Wine when not on Windows):

    python3 tests/run.py <llvm-mingw>/bin/x86_64-w64-mingw32-clang++ [--image <memory image of the running game>]

With `--image`, they also check each part's patch sites against the real game's code.
