# BT2 Recomp v0.5

*Dragon Ball Z: Budokai Tenkaichi 2* (PS2, USA) running natively on Windows. This is not an emulator: the game's own code has been rebuilt for the PC.

**You need your own copy of the game.** Nothing from the game is included. Put your USA disc image (`.iso`) in the `data` folder.

## What's new

### Faster, smoother fights at 60 fps

- **Quicker response:** at 60 fps a button press now reaches the screen in about 70 ms, down from about 110 ms.
- **Fluid motion:** every picture arrives right on time, and the game no longer waits for your screen's refresh, so Windows shows it directly. On a 144 Hz FreeSync screen no pictures are dropped any more, and each one reaches the screen in half the time.
- **No lost inputs:** every press counts, even fast mashing in beam struggles and Dragon Rushes, and even a quick tap between two frames. Player 2 too.

### Sharper, cleaner fights

- **Full detail everywhere:** with super-sampling on, beams, ki blasts, ki charging, glows, fighters and stages now all keep their HD detail. Before, an effect the game runs every frame pulled the whole picture back down to the PS2's resolution.
- **A clean HD outline:** the black outline around fighters is now thin and even, and the dark double outline around distant fighters is gone.
- **HD textures that keep up:** fighters whose colors change mid-fight (power-ups, hits) keep the right HD textures, and fighters like Burter keep the markings on their bodies.
- **Edge smoothing:** a new optional setting (Graphics, More) that smooths the edges the game draws itself, like the menus and the HUD.
- The settings now show the actual resolution each super-sampling choice renders at.

### Films

- The logo and story films are decoded faster and start smoothly.

### More reliable

- If the graphics driver resets or the game stops responding, the game closes cleanly and tells you what happened instead of freezing.
- **F8 saves a record** of the last 20 seconds of play. Press it right after anything looks wrong and send us the file from the `user` folder.
- In fullscreen, the game stays above the Windows taskbar.

## Updating from v0.3

Unzip v0.5 into a new folder. Then copy these from your old folder: `saves` (your progress), `user\settings` (your settings) and `data` (your disc image and texture packs).

For online battles, both players need v0.5.

## How to play

1. Download `BT2-Recomp-v0.5.zip` and unzip it anywhere except inside Program Files.
2. Put your game's `.iso` in the `data` folder.
3. Open `bt2-launcher.exe`, check Settings if you like, and choose **Play**.

You need Windows 10 or 11 (64-bit) and a graphics card with Vulkan support (almost any card from the last ten years). For 16x super-sampling at 60 fps, a recent mid-range card or better is recommended. `README.txt` has more details, and `ONLINE-SETUP.txt` explains online battles.

## Known problems

- Story mode hasn't been fully tested yet.
- At 60 fps, the destroyed Namek stage can flicker when the camera moves fast.
- In widescreen, some glow effects (like a guard break) look bigger than on the PS2.
- Online, the "Press O to recover" message sometimes doesn't show up.
- Effects the HD texture pack doesn't cover (beams, ki blasts) are sharper now but still use their original textures.

Found something else? Use **Make a report** in the launcher and send us the file.
