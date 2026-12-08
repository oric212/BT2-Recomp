# BT2 Recomp v0.3

*Dragon Ball Z: Budokai Tenkaichi 2* (PS2, USA, SLUS-21441) as a native Windows program. The game's own code is recompiled for the PC; it is not an emulator.

**You need your own copy of the game.** Nothing of the game is in this download: put your USA disc image (`.iso`) into the `data` folder.

## New in v0.3

### Fewer stutters: shaders compiled before the first frame

The graphics card compiles each shader the first time the game uses it. Before v0.3 many of them were compiled in the middle of play, and the game waited for them: short freezes in the first fights after installing, after a driver update or after a new release. v0.3 compiles the shaders the game draws with when it starts (about a second), and a draw no longer compiles a shader a second time while it is already being compiled.

Measured with the same story fight at 16x, HD textures and 60 fps, in a window:

| | Before | v0.3 |
| --- | --- | --- |
| **First run** (the driver's shader cache emptied) | 54 waits for a shader, 8.6 s in all; 1,013 of 9,598 fight fields late; 4,325 of 4,775 in-between pictures shown | 3 waits, 48 ms; 22 fields late; every in-between picture shown |
| **Later runs** (the driver's cache already filled) | short waits during the first seconds (up to 130 ms) | 3 ms of waits in all; 14 fields late |

You will see the difference most in the first fights after installing v0.3 or updating your graphics driver.

### Smoother 60 fps battles

- **No more tearing in 60 fps fights.** The pictures made between the game's frames now pair the two fighters piece by piece. Before, a fighter could be torn apart when the game drew the fighters in a different order.
- **More frames get their in-between picture,** so fewer moments drop to 30 fps. In a tester's fight, the frames without one went from 3.3% to 0.6%.
- **A fighter whose limb turns quickly no longer stretches** in the in-between picture.

### Bug fixes

- **HD textures: fighters keep their lines.** With an HD texture pack, parts of a fighter's body (Frieza's tail and legs, and other fighters' clothes and skin) could lose their stripes and lines from one frame to the next. Fixed for every fighter.
- **The game starts without a sound device.** With no speakers or headphones connected, v0.2 closed after a few seconds. Now it runs without sound and says so in its log.

### When something goes wrong

- **Crash reports.** If the game crashes, it writes a crash report next to its log, and the launcher explains what happened.
- **Make a report:** in the launcher, Settings > Help > Make a report puts everything a bug report needs into one zip. That includes your PC, graphics card, driver, settings and the last run's log, but nothing of the game. Please attach it to reports.
- **Clearer messages** when the game has to stop, with what to try.
- **A frame-drop summary** at the end of `user\last-run.log`, so slowdowns can be traced.

## Updating from v0.2

Unzip v0.3 into a new folder and copy your `saves` folder, `user\settings`, and `data` (your disc image and texture packs) from the old one. Your settings from v0.2 work as they are. For online battles both players need v0.3.

## Install and play

1. Download `BT2-Recomp-v0.3.zip` and unzip it anywhere (not inside Program Files).
2. Put your game's `.iso` into the `data` folder.
3. Start `bt2-launcher.exe`, look through Settings, choose **Play**.

Windows 10 or 11 (64-bit) and a graphics card with Vulkan drivers. `README.txt` in the download has the details; `ONLINE-SETUP.txt` explains online battles.

## Known issues

- Story mode has been partly tested.
- 60 fps battles: the destroyed Namek stage can still flicker when the camera swings fast.
- HD textures: fighters under water are not in HD.
- Widescreen: some glows (a guard break, for example) are drawn larger than on the PS2.
- Online: the "press O to recover" prompt is sometimes not shown.

If something goes wrong, use **Make a report** in the launcher and attach the zip to your report.
