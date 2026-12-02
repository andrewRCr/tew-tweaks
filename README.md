# TEW_Tweaks

Tweaks for The Evil Within on Steam, set in an ini. Version 0.7 has seven:

- **Field of view.** With the letterbox off the game's camera is tight: 65 degrees horizontally, and 48 while aiming
  a gun with the camera pulled in to 10 units from the character, so the character's head and body can leave the
  screen. The game's own `g_fov` setting changes nothing. The mod widens it, with its own setting while aiming.
- **The player HUD's height.** The health and stamina bars, matches and ammo sit where the game places them for the
  letterbox, well below the top of the screen. With the letterbox off, the mod moves them up.
- **The player HUD in the bottom right,** as a setting. The HUD keeps its layout and sits about as far from the bottom
  and right edges as the game puts it from the top and left. The inventory's key and gel counts move up, and the rifle
  scope's zoom prompt moves down, to make room. A partner's health gauge, shown while one is with you, stacks above the
  HUD. The DLCs keep their own HUD where it is.
- **A full-screen rifle scope.** With the letterbox off the game still puts its bars up while you look through the
  rifle's scope. The mod leaves them off and enlarges the scope's image to fill the screen.
- **Stamina as the game's newer (non-Steam) PC version has it.** The newer PC version (checked against the Microsoft
  Store's, 1.4.0.0) gives more stamina on Casual and Survival: at every stamina upgrade level, 2 s more sprinting at
  full speed (5 s instead of 3 before any upgrade) and 2.5 s more stamina in all. The mod makes the same change, the
  same way, and can make it on every difficulty. The upgrade screen shows the matching sprint times, as that version's
  does.
- **A fix for enemy grabs draining health too fast.** At frame rates above 30 fps, enemy grabs drain your health
  faster than intended: twice as fast at 60, nearly five times at 144. The mod keeps the intended speed at any frame
  rate.
- **A trigger buffer.** The game fires only if fire is still held when the gun is ready: once it is raised, and once it
  has recovered from the last shot. A quick press a moment too early is lost, which makes firing feel unresponsive.
  While you aim a gun, the mod keeps fire held for up to 150 ms after you let go, and lets go at the first shot, so the
  press fires as soon as the gun is ready and no more than a quick tap would. The crossbow, which fires when you let
  go, hip fire and the DLCs are left as the game has them.

## Settings

`TEW_Tweaks.ini`, beside the DLL:

| Setting        | Default | Unmodded | What it sets                                                                 |
|----------------|---------|----------|------------------------------------------------------------------------------|
| `fov`          | 78      | 65       | Horizontal field of view of the standard camera, 40 to 120 (0 off); every other mode that isn't an aim moves with it in proportion, up to this view |
| `aim_fov`      | 68      | 48       | Horizontal field of view while aiming a gun, 30 to 120 (0 off); other aims narrower than the standard camera move with it in proportion, up to the standard view |
| `aim_distance` | 25      | 0        | Added to the camera's distance from the character while aiming (the gun aim's is 10), up to 85, which puts it as far back as the standard view's 95 |
| `toward_edge`  | 62      | 0        | `[hud]`: with the letterbox off, moves the HUD this much toward its edge of the screen (up at `top_left`, down at `bottom_right`), in units of a 720-line screen (a letterbox bar is 104 at 16:9), up to 360 |
| `position`     | top_left | top_left | `[hud]`: `top_left` where the game puts the HUD, `bottom_right` in the bottom-right corner (main story only) |
| `fullscreen_scope` | 1   | 0        | `[hud]`: with the letterbox off, 1 keeps the bars off in the rifle scope and fills the screen with its image; 0 leaves the game's bars, and the raised HUD drops back below them while scoped |
| `extra_base`   | casual_survival | off | `[stamina]`: stamina as the game's newer (non-Steam) PC version has it; `casual_survival` on Casual and Survival, as that version does, `all` on every difficulty, `off` as this version has it, unmodded |
| `grab_drain_30fps` | 1   | 0        | `[fixes]`: fixes enemy grabs draining your health faster than intended above 30 fps; 1 the intended speed at any frame rate, 0 off |
| `trigger_buffer_ms` | 150 | 0       | `[gunplay]`: while aiming a gun, fire stays held up to this many milliseconds after you let go, until the gun fires; 0 off, up to 500 |
| `log`          | 1       |          | `TEW_Tweaks.log`: 0 none, 1 start-up, each camera mode and raised HUD element the first time it's used, and what the stamina setup finds when it changes, 2 also every other piece of UI, the scope's timing and each press the trigger buffer holds or passes over |

A mode that would end up wider than the standard view stops there, or at the game's own angle for it where that is
wider: at the defaults sneaking (75 unmodded) and climbing stairs (70) come to 78 with walking, and ladders keep 80.
The throwable aim, which the game keeps at the standard view, follows it. Scopes (modes under 25 degrees) are left
alone. A number at 0 turns its setting off.

## Install

Needs the Steam version of the game (its last update, 2018). Other versions are left unchanged: the DLL checks the
executable and its code before changing anything, and says so in its log.

- Copy `dinput8.dll` and `TEW_Tweaks.ini` into the game's folder, beside `EvilWithin.exe`.
- On Linux or Steam Deck (Proton), also set the game's launch options to `WINEDLLOVERRIDES="dinput8=n,b" %command%`.

To remove it, delete `dinput8.dll`, `TEW_Tweaks.ini` and `TEW_Tweaks.log`.

It works alongside [EvilWithinFix](https://github.com/TheBiemGamer/EvilWithinFix) (ultrawide, borderless window and
more), which changes none of the code this mod does (tested with its v1.2.0, 2026-12-01). Both can widen the field of
view: use one, or the two multiply.

## How it works

The game's third-person camera runs in modes named in each level's camera settings: standing, running, sneaking, a
gun aim and so on. Each mode has its own field of view, distance from the character, height and blend time. When the
mode changes, the game copies the new mode's settings and hands the copy to one of two functions. One blends the
camera toward them, the other sets them at once. The DLL redirects the one call to each. It widens the copy's field
of view (and, for an aim, its distance) and passes the copy on. The level's settings are never written, and the
game's own blend carries the change into and out of aiming. `src/camera.cpp` has the details; `src/game.hpp` holds
every address the mod uses and the bytes it checks.

The game places its UI (Flash menus and HUD, and 2D particle effects) through one function that turns a position in
a 1280x720 layout, anchored to a corner, an edge or the centre, into a position on the screen. The DLL redirects the
four calls to it. With the letterbox off, it moves up the pieces anchored to the top-left corner that make up the
player HUD: the sprites of the health and stamina gauge's Flash file, and the matches, equipped item and ammo, which
are particle effects. Other Flash files anchor top-left too (the pause menu's title, the loading screen) and stay
where they are.

Even with the letterbox off, the game decides once a frame whether to force the bars on: on the title screens, on
the pause screen, and in some player states, the rifle scope among them. The DLL redirects that call. When a forcing
begins as the camera enters a scope mode, it clears the decision for as long as the scope's image is being drawn, so
the pause screen and the title, which the game reaches without a break in the forcing, keep their bars. The scope's
image is drawn for the letterboxed frame and ends where the bars were. The game has its own stretch for UI drawn with
the letterbox off, a flag in the effect's definition that scales its height by 1.40625 (720 over the 512 between the
bars at 16:9), and it sets the flag only for its damage overlays. The DLL sets it on the scope's effect and scales
the effect's width and the positions of its pieces (the black fill beside the circle sits at a fixed point) by the
same factor, so the circle stays round and fills the screen's height.

The placement function keeps every position in the same 1280x720 layout whatever the anchor; the anchor only decides
which edge of the screen takes up any extra width or height. To put the HUD in the bottom right, the DLL shifts each of
its pieces by the same amount in the layout and anchors them there, so the HUD keeps its layout and sits about as far
from the bottom and right edges as the game puts it from the top and left (set by eye in game: a little further from
the right edge and nearer the bottom). The inventory's key and gel counts and the rifle scope's zoom prompt, which sit
in that corner, move up and down out of its way. A partner's health gauge has a Flash file of its own, which the game
puts under the HUD, aligned with its left edge; in the bottom right it goes above the HUD instead, so the two stack
from the corner as the game stacks them (with a little more room than the game's gap, set by eye, as the match icon
sits right under it there). The DLCs have their own HUD; the DLL asks the game whether one is loaded and leaves it
alone.

How long you can sprint comes from the game's stamina upgrade table, which gives the seconds each upgrade level adds:
the sprint runs at full speed for 3 s plus that many, and lasts 5 s plus 1.25 times that many. The newer PC version's
one change to stamina is to that table: in the main story on Casual and Survival, it replaces the game's 0, 1, 3, 5, 7
with 2, 3, 5, 7, 9. The game reads the table through one small function when it works out the sprint's lengths. The
DLL redirects that call and, just before it, sets the table to the one the current game calls for, checking the
difficulty and whether a DLC is loaded through the game's own functions. It writes only over one of those two tables,
so a table that is anything else is left alone.

The upgrade screen's sprint times are text in the game's language files, not worked out from the table. The newer
version adds a second set with 2 s more and shows it while its table applies. The DLL wraps the one function the menu
asks for each text's key: while the newer table is set, the stamina levels' times are answered with that version's
text for the game's language, which the menu shows as it is.

While an enemy holds the player, the game applies a damage type to the player once every game frame, a fixed amount
each time. The engine guards against repeated damage (a repeat within 1.5 s counts only beyond the largest hit in
that time), but these damage types switch the guard off, so the drain follows the frame rate. The game reaches the
player's damage function through the player's table of virtual functions, and the DLL puts its own function in that
slot. For a damage type with the guard off, a repeat in a later frame goes through only once a 30th of a second of
game time has built up since the last one that did, so at 60 fps every other one is held back and the drain runs as it
does at 30. Single hits, such as the bite that ends a grab, and all other damage go through unchanged.

While the player aims, the game's weapon logic asks for a shot on each frame that fire is held and the gun is ready,
so a press let go of before then is never fired. The buttons reach that logic in the player's commands, one a frame,
through one function, which the DLL wraps. When the player lets go of fire while aiming and no shot has gone off since
the press, the DLL keeps the fire button set in the commands it passes on, for up to `trigger_buffer_ms` of game time.
It counts shots where the game's fire function reads the spread, once per shot, and lets go at the first one, when aim
is let go, when the player presses fire again, or when the time is up. A hold starts only with the camera in the gun
aim or a scope, so not for hip fire, while a gun is being drawn (the game lets a held press fire as the gun comes out
of its holster, before the aim camera has moved, which a buffered tap would make easy to do by accident), in a grab or
in a melee stance; and only with a weapon in hand that fires when pressed, so not for the crossbow, whose shot comes
when fire is let go.

The executable's code is encrypted on disk by Steam's DRM and decrypted as the game starts, after the DLL has
loaded. The DLL waits for the expected code to appear, then makes its changes. Each part checks its own code and is
left out, with a line in the log, if that code differs.

## Build

C++20, built with llvm-mingw 20261117 (UCRT), with no exceptions, no RTTI and no outside libraries:

    python3 build.py <llvm-mingw's x86_64-w64-mingw32-clang++> [out dir]

It builds `dinput8.dll` from `src/*.cpp` (no PE timestamp, so the same compiler gives the same bytes) and copies the
ini into `build/`. The source, a file per concern:

| File | What it holds |
| --- | --- |
| `src/main.cpp` | The DLL's entry point, `DirectInput8Create`, and the start-up thread that checks the game and installs each part. |
| `src/settings.cpp` | `TEW_Tweaks.ini`, read once into one struct that each part is given. |
| `src/game.hpp`, `src/game.cpp` | This build of the game: every address, structure offset and byte signature, and the checks that the running game holds that code. A game update changes these. |
| `src/game_state.cpp` | The difficulty, and whether this is the main story, from the game's own functions. |
| `src/camera.cpp` | The field of view and the aim's distance. |
| `src/hud.cpp` | The HUD's height and position, and the full-screen rifle scope. |
| `src/stamina.cpp` | Stamina, and the upgrade screen's sprint times. |
| `src/drain.cpp` | Grabs' health drain, paced to the 30 fps rate. |
| `src/buffer.cpp` | The trigger buffer. |
| `src/modkit/` | A copy of modkit (MIT, its own `LICENSE`): the log, memory reads, hooking, code checks and ini reading this mod shares with others. Its `STAMP` holds modkit's version and the hash of the copied files; the copy isn't edited here. |

Tests, run outside the game (under Wine when not on Windows), with one command:

    python3 tests/run.py <x86_64-w64-mingw32-clang++> [--image <memory image of the running game's EvilWithin.exe>]

It checks the modkit copy against its `STAMP`, builds the DLL and both tests, and runs them. `patch_test` checks the
camera mode rules, the HUD and scope rules, the stamina table, the grab drain's pacing at each frame rate, the trigger
buffer's rule over runs of presses, the settings, the hooks, each part's install and the code checks on made-up images
(and, given one, on the real code), one named case per function;
`build/patch_test.exe [--image <file>] [case ...]` runs some alone. `load_test` loads the DLL from a folder of its own
with a test ini (`fov=70`, `aim_fov=60`, `aim_distance=5`, `log=1`), checks that `DirectInput8Create` reaches the
system's dinput8, and checks the log. The start-up thread's order (which part installs when, after the game's code
is decrypted) is checked only in the game.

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
- 2026-11-29, 0.3 outside the game, under Wine proton-11.0-3: `patch_test` passed all 98 checks, including the code
  checks against the game's code; `load_test` passed.
- 2026-11-29, 0.3 in game (3840x2160, letterbox off): with `raise=62` the health and stamina bars, matches and ammo
  moved up together; with the letterbox on nothing moved. The pause menu's title and chapter name, the inventory, the
  weapon wheel, the title and loading screens stayed where the game puts them. In the rifle scope, at both zoom
  levels, the bars stayed off and the scope's image filled the screen with the circle round and the side fill meeting
  it, with no flash of bars going in or out; pausing while scoped and quitting to the title from there kept those
  screens' bars. An earlier 0.3 build that kept the scope's bars, as `fullscreen_scope=0` does, dropped the raised
  HUD back below them while scoped and raised it again after.
- 2026-11-29, 0.4 outside the game, under Wine proton-11.0-3: `patch_test` passed all 126 checks, including the code
  checks against the game's code; `load_test` passed.
- 2026-11-29, 0.4 in game, on a Nightmare save with no stamina upgrade: at `casual_survival` the log read the
  difficulty as Nightmare and left the table as the game has it. At `all` the table read from the game's memory was
  2, 3, 5, 7, 9, and the sprint ran 5.0 s at full speed and 7.5 s in all, refilling at the same rate as before (4.5 s
  from empty): the values the newer version's table gives. It felt right in play. These were measured with an earlier
  0.4 build whose setting took numbers; this build differs only in how it reads the setting and in its log text, and
  its log at `all` showed the same table set as the level loaded.
- 2026-11-29, 0.5 outside the game, under Wine proton-11.0-3: `patch_test` passed all 158 checks, including the code
  checks against the game's code; `load_test` passed.
- 2026-11-29, 0.5 in game (3840x2160, letterbox off), with `position=bottom_right`: the health gauge, matches, weapon
  and ammo moved to the bottom-right corner together, and the log showed the crossbow's bolt icon and its change
  prompt moving with them. While sprinting the stamina gauge stayed clear of the screen's edges. In the inventory the
  key and gel counts sat above the HUD, and in the rifle scope the zoom prompt sat below the health gauge's end. The
  pause screen hides the HUD as before. The position was set by eye in the running game with an earlier 0.5 build
  whose values could be changed live; this build has those values built in, and its log and a screenshot showed the
  HUD where they put it. Not tried in the DLCs.
- 2026-11-29, 0.5 in game, with the newer version's table set (English): the upgrade screen showed Maximum Sprint
  Time as 5.0s, 6.0s, 8.0s, 10.0s and 12.0s+ for levels 1 to 5 and 5.0s in its list, with the steps between them
  unchanged; before, 3.0s to 10.0s+. The other six languages' text was checked against the newer version's files, not
  in game.
- 2026-11-29, 0.5 rewritten in C++ (the same changes, a file per feature, the shared code from modkit 0.1.0),
  outside the game, under Wine proton-11.0-3: `patch_test` passed all 176 checks in 27 cases: the C build's 158 check
  lines unchanged (the HUD stubs' element and kind now read from the log), including the code checks against the
  game's code, and 18 new checks that each part's install patches the calls it should and logs what the C build logged
  in game; `load_test` passed; two builds gave the same bytes; the DLL exports only `DirectInput8Create` and imports
  what the C build did.
- 2026-11-29, the same C++ build in game (3840x2160, letterbox off; `position=bottom_right`, `extra_base=all`, the
  other settings at their defaults), loading a Nightmare save, aiming, running, sprinting, sneaking and using the rifle
  scope: everything looked as before, and the log matched the C build's for the same settings line for line: each
  part installed, the camera modes' angles and the aim's distance, the HUD moved to the bottom right, the newer
  version's stamina table set, and the scope stretched to the screen.
- 2026-11-29, `[hud] raise` renamed `toward_edge`, outside the game, under Wine proton-11.0-3: `patch_test` passed
  183 checks in 28 cases, including the new setting read at its default, its range and in place of an old `raise`
  line; `load_test` passed with `toward_edge` in the start-up line.
- 2026-11-30, the partner's health gauge, in game (3840x2160, letterbox off, `position=bottom_right`, chapter 6): with
  the HUD moved, the game's placement left it mostly below the screen. Moved with it and stacked above, it sat whole
  above the HUD, aligned with its left edge, where it measured within 2 pixels of the size worked out for it; the extra
  room above the match icon was set by eye. It hides in the inventory, as on the pause screen.
- 2026-11-30, the grab drain unmodded, in game (Nightmare, a village enemy's grab): the drain while held, a damage
  type the game calls choking, took 0.75 health every 33.3 ms at 30 fps (`r_swapInterval -2`) and 0.75 every 16.7 ms
  at 60 (`-1`): 22.5 and 45 health a second, with the engine's guard against repeated damage switched off for it.
- 2026-11-30, 0.6 outside the game, under Wine proton-11.0-3: `patch_test` passed 220 checks in 33 cases, including
  the partner's gauge above the HUD at each `toward_edge`, the drain's pacing from 20 to 144 fps and with two drains
  at once, its install through both players' vtable slots, the new setting, and the damage code and game time checked
  against the game's code; `load_test` passed; two builds gave the same bytes.
- 2026-11-30, the grab drain fix in game (60 fps, Nightmare, a village enemy's grab), with a test build of this code
  that also logged each hit (the setting then named `grab_drain`): the choking drain landed 60 times in 2.0 s, 33.9 ms
  apart on average, 22.1 health a second against 45 unmodded, and the log named choking as the drain it paced. It felt
  better in play.
- 2026-11-29, firing unmodded, with a build that logged the trigger and each shot (handgun, Nightmare): a press when
  the gun was ready fired within a frame (6 to 25 ms); a press let go of before the gun was ready was never fired: 4
  quick presses of 6 made while the gun was being raised (330 to 350 ms from pressing aim), and every quick press
  between shots, which came about a second apart.
- 2026-11-30, 0.7 outside the game, under Wine proton-11.0-3: `patch_test` passed 278 checks in 37 cases, including
  the trigger buffer's rule over runs of presses (a tap when ready, early taps, the time running out, aim let go, hip
  fire, a press again, an automatic weapon, time going back), its install, which weapons and camera modes it starts
  for, the new setting, and the fire and command code checked against the game's code; `load_test` passed; two builds
  gave the same bytes.
- 2026-11-30, 0.7's trigger buffer in game (60 fps, Nightmare), with a test build of this code that also logged the
  trigger and each shot: early taps with the handgun and the machine gun fired as soon as the gun was ready, 16 to 132
  ms after being let go; the machine gun fired one or two rounds for each, as quick taps of 126 to 190 ms did unmodded
  in the same session; letting go of aim straight after a tap fired nothing; the crossbow, hip fire and melee behaved as
  unmodded. A first build also held fire while a gun was drawn from its holster, which fired as it came out (about 240
  ms after aim, the spread still wide) and felt wrong, and in a grab; holds now start only in the gun aim or a scope,
  and with that build a tap while drawing was dropped, as unmodded, and a tap just after raising a gun already in hand
  fired 115 ms after being let go, with the spread settled.
- 2026-12-01, 0.7 in game alongside EvilWithinFix v1.2.0 (its ini at defaults except no borderless window and no
  console-setting tweaks; 3840x2160, 16:9, so its ultrawide change did nothing): both loaded. Its log showed all five
  of its code hooks placed; this mod's showed every part installed, the stamina setup run and the scope image
  stretched, and everything looked and played as without it. EvilWithinFix's cutscene-bar setting also removes the
  bars on the pause and title screens. Not tested at an ultrawide resolution.
