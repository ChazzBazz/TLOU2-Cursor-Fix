# TLOU2 Cursor Fix - no more G-Sync/VRR stutter in mouse menus

In The Last of Us Part II Remastered on PC, opening anything that shows the mouse cursor (weapon cross, pause menu,
workbench) can cause heavy stutter, frame-time spikes and screen flashing when G-Sync/VRR is on. The same menus are smooth
with a controller.

This ReShade add-on fixes that. It keeps the Windows cursor hidden while you play, like the game does with a controller, and
draws the game's own cursor into the picture instead.

Does not replace any game files.

**Code written by Claude, directed/tested by a human**

## Requirements

- The Last of Us Part II Remastered, **Steam version**, patch 1.6. The Epic version hasn't been tested.
- [ReShade](https://reshade.me) **6.9 or newer**, the edition **with full add-on support**. The normal edition can't load
  add-ons like this one.

## Install

1. Install ReShade with full add-on support for `tlou-ii.exe` (choose DirectX 10/11/12). You don't need any effects.
2. Put `TLOU2CursorFix.addon64` next to `tlou-ii.exe` in `steamapps\common\The Last of Us Part II`
3. Start the game.

Uninstall: delete `TLOU2CursorFix.addon64`.

## Settings

Press **F10** in the game to switch between the fix and the normal Windows cursor.

The other settings are in ReShade's menu (Home key by default), on the **Add-ons** tab. They are saved in `ReShade.ini`
under `[TLOU2CursorFix]`:

| Setting | Default | What it does |
| --- | --- | --- |
| `Enabled` | 1 | 1 = fix on, 0 = normal Windows cursor |
| `SizePercent` | 100 | Cursor size, 50 to 200 |
| `ToggleKey` | 121 | Toggle key as a decimal [key code](https://learn.microsoft.com/windows/win32/inputdev/virtual-key-codes) (121 = F10, 0 = none). Restart the game after changing it |

The Add-ons tab also shows average fps, 1% low and worst frame for gameplay, menus with the Windows cursor and menus with
the drawn cursor, so you can compare them on your own PC.

## Good to know

- The cursor is now part of the game's picture, so it moves at the game's frame rate. At low fps it feels less instant than
  the Windows cursor.
- When you alt-tab, the normal Windows cursor comes back.

Works with frame generation. However, Nvidia frame gen can crash the game because it needs Reflex to be enabled, and Reflex crashes the game for some players. This is an issue with the game itself, not this mod.

To potentially stop the crashes, add **-noStreamline** to the game's launch options in Steam. You won't be able to use Nvidia frame gen, but you can still use AMD frame gen (or just use Reflex by itself). DLSS upscaling still works too.

## Building from source

You only need this if you want to build `TLOU2CursorFix.addon64` yourself instead of using the release.

1. Click the green **Code** button on this page, then **Download ZIP**, and unzip it.
2. Install [Visual Studio Community](https://visualstudio.microsoft.com/vs/community/) (free) and tick the
   **Desktop development with C++** workload in the installer.
3. Double-click `build_tlou2cursorfix.bat`.

Your build will not have the same SHA-256 as the release file, but it is built from the same source.

## What it does (for anyone who wants to check)

- It redirects two Windows functions the game imports, `ShowCursor` and `GetCursorInfo`. Both are found by name, not by
  fixed addresses. No game code is changed.
- When the game asks for the cursor, the add-on remembers that but keeps the Windows cursor hidden while the game is in
  front. Each frame it draws the same cursor image through ReShade.
- It reads the cursor position, and the toggle key with `GetAsyncKeyState` only while the game is in front.
- Nothing is recorded, saved or sent anywhere, apart from its settings in `ReShade.ini` and frame-time lines in
  `ReShade.log`. It never touches the network.

## Credits

- Code written by Claude, directed/tested by a human
- Thanks to crosire for ReShade

## Antivirus

[VirusTotal scan of the 1.0.0 release](https://www.virustotal.com/gui/file/12c1cb4db3e41f7af2ba84d35a4ed152f278b359d31d4390977011b447f39364). If a scanner flags the file, it is most likely a false positive: the add-on
redirects two of the game's Windows functions, which is something scanners look for. The full source is in this repository.

SHA-256 of `TLOU2CursorFix.addon64` 1.0.0:

```
12c1cb4db3e41f7af2ba84d35a4ed152f278b359d31d4390977011b447f39364
```

## Licence

MIT, see `LICENSE`.

The Last of Us is a trademark of its owners. This project is not affiliated with or endorsed by them, and contains no game
files or game code.
