# Changelog

## 1.1 (2026-12-03)

- Changed: TEW_Tweaks is now `TEW_Tweaks.asi`, loaded by Ultimate ASI Loader, which comes in the zip as `dinput8.dll`
  and loads other ASI mods for the game too. To update, extract the zip into the game's folder: the loader replaces
  1.0's `dinput8.dll`, and the launch options stay as they are. Keep your `TEW_Tweaks.ini` if you edited it: the
  settings are unchanged.
- Changed: the zip's files now sit at its top level, with no folder to copy them out of: extract it into the game's
  folder, beside `EvilWithin.exe`.
- Added: without a loader, rename `TEW_Tweaks.asi` to `dinput8.dll` and leave out the bundled one; the game then loads
  it as it did 1.0.

## 1.0 (2026-12-02)

- First release for The Evil Within on Steam: a wider field of view, a raised or bottom-right HUD, full-screen rifle
  scopes, the newer builds' base stamina, grab attacks' health drain fixed to its 30 fps speed, and buffered fire
  input while aiming. A single `dinput8.dll`; no game files replaced.
