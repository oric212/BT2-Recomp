# BT2 Recomp v0.6

*Dragon Ball Z: Budokai Tenkaichi 2* (PS2, USA) running natively on Windows. This is not an emulator: the game's own code has been rebuilt for the PC.

**You need your own copy of the game.** Nothing from the game is included. Put your USA disc image (`.iso`) in the `data` folder.

## What's new

### Smoother 60 fps fights

- **60 fps from the first second:** v0.5 often started a fight at 15 to 30 pictures a second for up to half a minute. Fights now run at 60 from the start.
- **No more dips** to 55 to 58 pictures a second early in a fight.
- **Camera cuts** (super attacks, intros) no longer stall for several frames, and the screen keeps its 60 pictures a second through them.
- **Heavy moments** on slower PCs: when the PC falls behind (a big super attack), the game switches smoothly to 30 for a moment instead of stuttering, then returns to 60.
- Less graphics work for each frame, so there's more headroom on every card.
- **60 fps only in fights:** the story map and other screens run at the game's own rate, as intended.

### Quicker buttons at 30 fps

- With **Low input lag** (on by default), fights at 30 fps now show a press in about 77 ms instead of 104 (the PS2 in PCSX2: about 108).

### Widescreen fight HUD

- **Fight HUD at 4:3** (Graphics, More; on by default): in widescreen, the health bars, radar and counters keep their original shape, each at its own side of the screen, instead of being stretched.
- The health bar no longer warps when a fighter is hit, and the radar no longer flashes blue as a fight starts. The radar is sharper.

### Sharper effects and fixes

- Glows, speed lines and afterimages keep their full super-sampled detail.
- **Beam struggles by buttons** can now be won against the strongest CPU (Square, or X on an Xbox pad).
- Alt+F4 closes the game at once, even in a fight.

## Updating from v0.5

Unzip v0.6 into a new folder. Then copy these from your old folder: `saves` (your progress), `user\settings` (your settings) and `data` (your disc image and texture packs).

For online battles, both players need v0.6.

## How to play

1. Download `BT2-Recomp-v0.6.zip` and unzip it anywhere except inside Program Files.
2. Put your game's `.iso` in the `data` folder.
3. Open `bt2-launcher.exe`, check Settings if you like, and choose **Play**.

You need Windows 10 or 11 (64-bit) and a graphics card with Vulkan support (almost any card from the last ten years). For 16x super-sampling at 60 fps, a recent mid-range card or better is recommended. `README.txt` has more details, and `ONLINE-SETUP.txt` explains online battles.

## Known problems

- Story mode hasn't been fully tested yet.
- Menus pause briefly when a new entry loads while you scroll (the game's own loading).
- At 60 fps, the destroyed Namek stage can flicker when the camera moves fast.
- In widescreen, some glow effects (like a guard break) look bigger than on the PS2.
- Fighters far from the camera look blurry (the game draws them without detail levels).
- Online, the "Press O to recover" message sometimes doesn't show up.

Found something else? Use **Make a report** in the launcher and send us the file.
