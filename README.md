# The Evil Within Tweaks

Tweaks for The Evil Within on Steam, each one a setting in `TEW_Tweaks.ini`:

- **Field of view:** separate horizontal FOV for both the standard camera and when aiming a weapon, as well as
  adjustable camera distance when aiming (mod defaults: 65 → 78 `fov`; 48 → 68 `aim_fov`; 0 → 25 `aim_distance`);
  camera modes that scale wider than the standard view are clamped appropriately (e.g., crouched, climbing stairs,
  ladders), and rifle scopes are left alone.
- **Safe haven camera:** the safe haven through the mirrors uses your chapter field of view. By default, the camera sits a little closer to your character.
- **HUD repositioning:** the player HUD (health, stamina, match/ammo count) is raised to a more natural height when
  playing without the game's letterboxing (black bars); it can also be re-anchored to the bottom-right of the screen
  rather than the top-left (mod defaults: raised, `top_left`). Partner HUD and other UI elements are adjusted
  accordingly. The height position follows the game's letterboxing: it adjusts live. Bottom-right
  anchoring does not impact DLC.
- **Fullscreen scopes:** in the unmodded game, the letterboxing applies to the rifle scopes even when otherwise
  disabled; this option removes the bars there and fills the screen with the scope instead (mod default: enabled).
- **Gun crosshair:** lowering your gun hides its crosshair. Raising it to aim or hip-fire restores the game’s usual sights.
- **Updated base stamina:** in the newer official game builds (non-Steam), the developers addressed a common gameplay
  complaint by raising the player's base stamina from 3 → 5 seconds (with upgrades scaling accordingly); the mod
  ports this change, with the upgrade screen to match (by default, as in the updated official game, this only applies
  to Casual and Survival difficulties; adjustable).
- **Enemy grab health drain FPS fix:** choking/strangling attacks that drain your health over time (until you shake
  free) no longer scale with frame rate, staying at the intended 30 FPS drain speed (mod default: enabled).
- **Gunplay responsiveness:** in the unmodded game, a "fire" input pressed and released while aiming, before the gun
  is ready (still being raised, or recovering from the last shot), is dropped rather than queued; this option buffers
  that input and the gun fires as soon as it's ready (mod default: 150 ms buffer; not for hip fire or the crossbow).
- **Extra base accuracy:** shifts the Handgun (standard and 3-round burst) and Magnum accuracy upgrade curve down by
  1.0° at every level (4.0° → 3.5° → 3.0° → 2.5° → 1.5° instead of 5.0° → 4.5° → 4.0° → 3.5° → 2.5°), tightening both
  shot spread and aim sway while keeping every upgrade step intact, with the upgrade screen to match (by default, as
  with base stamina, this applies to Casual and Survival difficulties; adjustable).

## Works with EvilWithinFix

For the display side, [EvilWithinFix](https://github.com/TheBiemGamer/EvilWithinFix) by TheBiemGamer adds ultrawide
support, borderless fullscreen, a camera sway fix and more. TEW_Tweaks covers gameplay and aiming; the two are made to
run together, and each TEW_Tweaks release is tested alongside it.

- Both can widen the field of view. EvilWithinFix's `FOV.Scale` widens every view alike, aiming included; TEW_Tweaks
  sets the standard and aiming views separately. Use one: set `FOV.Scale` to 1, or TEW_Tweaks' `fov` and `aim_fov` to
  0. With both on, they stack. TEW_Tweaks' aiming distance works either way.
- From version 1.4.0, EvilWithinFix comes as `EvilWithinFix.asi` with the same Ultimate ASI Loader as `dinput8.dll`
  (v10.1.2). Extract both zips into the game's folder in either order: EvilWithinFix 1.4.0's `dinput8.dll` and this
  one's are the same file.

## What it needs

- The Evil Within on Steam, at its last update (2018). On any other version, such as the Microsoft Store's, the mod
  changes nothing, and its log says so.
- Windows, or Linux and Steam Deck through Proton. The zip includes Ultimate ASI Loader as `dinput8.dll`, which loads
  `TEW_Tweaks.asi` and any other ASI mods.

## Install

- Extract the zip into the game's folder, beside `EvilWithin.exe`. If you have edited `TEW_Tweaks.ini`, keep yours
  when asked; a line it lacks takes its default.
- On Linux or Steam Deck (Proton), also set the game's launch options to `WINEDLLOVERRIDES="dinput8=n,b" %command%`.

**About `dinput8.dll`.** `.asi` mods need an ASI loader to start them, and the zip includes one as `dinput8.dll`
(Ultimate ASI Loader v10.1.2). One loader starts every `.asi` mod: if your game folder already has an ASI loader from
another mod (`dinput8.dll` or `winmm.dll`), keep yours and leave ours out. If your `dinput8.dll` came with a non-ASI
mod, rename the bundled loader to `winmm.dll`. You can also skip the loader altogether and rename `TEW_Tweaks.asi`
itself to `dinput8.dll` (leaving the bundled `dinput8.dll` out), though other `.asi` mods won't load that way and a
mod bundling a loader as `dinput8.dll` would replace it. On Linux or Steam Deck, set the game's launch options to
`WINEDLLOVERRIDES="dinput8=n,b" %command%`, using whichever DLL name you installed. The mod is running if
`TEW_Tweaks.log` appears beside it after the game starts.

To remove it, delete `TEW_Tweaks.asi`, `TEW_Tweaks.ini`, `TEW_Tweaks.log`, `TEW_Tweaks_README.txt`,
`TEW_Tweaks_LICENSE.txt`, `TEW_Tweaks_THIRD-PARTY.md` and `EXTRACT_TO_GAME_FOLDER.txt`. Delete `dinput8.dll` (or
`winmm.dll`, if renamed) and the launch options too, unless another ASI mod still uses the loader.

## Settings

`TEW_Tweaks.ini`, beside `TEW_Tweaks.asi`:

| Setting        | Default | Unmodded | What it sets                                                                 |
|----------------|---------|----------|------------------------------------------------------------------------------|
| `fov`          | 78      | 65       | `[fov]`: horizontal field of view of the standard camera, 40 to 120 (0 off); every other mode that isn't an aim moves with it in proportion, up to this view |
| `aim_fov`      | 68      | 48       | `[fov]`: horizontal field of view while aiming a gun, 30 to 120 (0 off); other aims narrower than the standard camera move with it in proportion, up to the standard view |
| `aim_distance` | 25      | 0        | `[fov]`: added to the camera's distance from the character while aiming (the gun aim's is 10), up to 85, which puts it as far back as the standard view's 95 |
| `safe_haven_camera` | closer | off | `[fov]`: camera in the safe haven through the mirrors while standing, walking, sneaking, and aiming a gun. `match` uses chapter framing with your FOV and aim settings. `closer` reduces that final distance by 15% for a tighter view (a milder version of the original close-up). Your field of view, camera height, and shoulder offset stay the same. `off` keeps the safe haven’s original camera. |
| `toward_edge`  | 62      | 0        | `[hud]`: with the letterbox off, moves the HUD this much toward its edge of the screen (up at `top_left`, down at `bottom_right`), in units of a 720-line screen (a letterbox bar is 104 at 16:9), up to 360 |
| `position`     | top_left | top_left | `[hud]`: `top_left` where the game puts the HUD, `bottom_right` in the bottom-right corner (main story only) |
| `fullscreen_scope` | 1   | 0        | `[hud]`: with the letterbox off, 1 keeps the bars off in the rifle scope and fills the screen with its image; 0 leaves the game's bars, and the raised HUD drops back below them while scoped |
| `hide_crosshair_when_gun_lowered` | 1 | 0 | `[hud]`: in the main story, hide the crosshair when you lower your gun. While you aim or hold the gun up for hip fire, each weapon uses its usual sights. Set to 0 for the game’s usual crosshair. |
| `extra_base`   | casual_survival | off | `[stamina]`: in the main story, stamina as the game's newer (non-Steam) PC version has it; `casual_survival` on Casual and Survival, as that version does, `all` on every difficulty, `off` as this version has it, unmodded |
| `grab_drain_30fps` | 1   | 0        | `[fixes]`: fixes enemy grabs draining your health faster than intended above 30 fps; 1 the intended speed at any frame rate, 0 off |
| `trigger_buffer_ms` | 150 | 0       | `[gunplay]`: while aiming a gun, fire stays held up to this many milliseconds after you let go, until the gun fires; 0 off, up to 500. Main story only, and not for the crossbow or hip fire |
| `extra_base_accuracy` | casual_survival | off | `[gunplay]`: in the main story, shifts Handgun (standard and burst) and Magnum spread and aim sway down by 1.0° at every upgrade level (4.0° to 1.5° instead of 5.0° to 2.5°), with matching upgrade-screen text; `casual_survival` on Casual and Survival, `all` on every difficulty, `off` unmodded |
| `log`          | 1       |          | `TEW_Tweaks.log`: 0 none, 1 start-up, each camera mode and raised HUD element the first time it's used, and what the stamina setup finds when it changes, 2 also every other piece of UI, the scope's timing and each press the trigger buffer holds or passes over |

A mode that would end up wider than the standard view stops there, or at the game's own angle for it where that is
wider: at the defaults sneaking (75 unmodded) and climbing stairs (70) come to 78 with walking, and ladders keep 80.
The throwable aim, which the game keeps at the standard view, follows it. Scopes (modes under 25 degrees) are left
alone. A number at 0 turns its setting off.

## Tested

Version 1.3 was tested in the main story of the Steam build with letterboxing off, on SteamOS under Proton 11.0
at 3840x2160 (`extra_base_accuracy=all` on Nightmare, Handgun levels 1 and 5 and Magnum level 1) and on Windows 11
at 2560x1440, using the bundled loader and EvilWithinFix 1.4.0. The Windows test kept a settings file from version
1.1, confirming that the missing `extra_base_accuracy` key took its default (`casual_survival`): leaving Nightmare
unmodded and boosting Survival when switching saves in the same session.

Not tested: other resolutions and aspect ratios (ultrawide among them), and the DLCs. The upgrade screen's
new sprint times and accuracy angles were seen in game in English only; the other six languages' text was checked
against the game's language files. No known issues.

## Build

C++20, built with llvm-mingw 20261117 (UCRT), no outside libraries. `src/arc-modkit/` is a copy of
[arc-modkit](https://github.com/andrewRCr/arc-modkit), the shared code these mods are built on. From this folder:

    python3 build.py <llvm-mingw>/bin/x86_64-w64-mingw32-clang++ [out dir]

builds `TEW_Tweaks.asi` into `build/` (or the folder given) and copies the ini beside it; the same compiler gives
the same bytes. To build and run every test, outside the game (under Wine when not on Windows):

    python3 tests/run.py <llvm-mingw>/bin/x86_64-w64-mingw32-clang++ [--image <memory image of the running game>]

With `--image`, they also check each part's patch sites against the real game's code.
