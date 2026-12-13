# Current progress

BT2 Recomp is a port of *Dragon Ball Z: Budokai Tenkaichi 2* (USA version, SLUS-21441) to Windows. The game's own
code is translated into C++ and runs as an ordinary PC program, on a small layer that stands in for the PS2. It is
not an emulator. The [implementation plan](project/IMPLEMENTATION_PLAN.md) explains the approach.

![BT2 port status](progress/dashboard.svg?v=fc124425)

| Part of the game | Status | What this means |
| --- | --- | --- |
| Startup | ✅ Matches the original | The game starts and reaches its main loop. Its state at key moments is the same as in PCSX2. |
| Controller and memory card checks | ✅ Matches the original | The checks at boot work, and the "no memory card" message appears as on the PS2. |
| Films | ✅ Matches the original | The logo and opening films play with sound. Every picture is decoded exactly as PCSX2 decodes it. |
| Title and menus | ✅ Matches the original | The main menu, the Dueling menu and character selection behave exactly as in PCSX2. Every mode has been played. |
| Versus battle | ✅ Matches the original | A fight runs exactly as in PCSX2, frame by frame. All 130 fighters and all 16 stages have been run. |
| Story mode | 🟢 Tested | Partly played. All 200 story parts and 73 towns have been run. |
| Sound | 🟢 Tested | Music, voices and effects are mixed the way the game's own sound driver mixes them. Checked by listening. |
| Saves | ✅ Matches the original | Save files are identical, byte for byte, to the ones the original game writes. |
| Enhancements | 🟢 Tested | HD textures, super-sampling up to 16x, widescreen, 60 fps battles, edge smoothing, fast loading and quick start. |
| Online battle | 🟢 Tested | Two players on different PCs fight over the internet, joined by a code. Played between two homes. |

**Code:** all 11,139 functions of the game's main program, and the 494 in its `DBZP.BIN` file, are compiled to
native code. **Checks:** every change must pass the gate before it is committed: the unit tests, 31 comparisons of
startup with the original game, and a scripted fight whose result must equal a recorded one.

What the statuses mean ([full definitions](project/PROGRESS_TRACKING.md), [how each part was checked](progress/VALIDATION.md)):

- ✅ **Matches the original:** compared with the original game running in PCSX2, for the part described.
- 🟢 **Tested:** played or listened to on several PCs, but not compared with PCSX2.
- 🔵 **Runs:** reached by automated runs only.
- 🔧 **Incomplete**, ⛔ **Blocking**, ⏳ **Not reached yet.**

## Where things stand

Every mode of the game can be played. The current release is
[v0.5](https://github.com/oric212/BT2-Recomp/releases/tag/v0.5) (2026-12-10). It works with a keyboard, Xbox
controllers, DualSense, DualShock 4 and most other gamepads, and it has been played on several PCs and online between
two homes.

The port has been checked against the original game running in PCSX2, the PS2 emulator: the fight, the menus checked
and the PS2 services match, and wherever something differs, the reason is known (next section).

**The focus now (the user, 2026-12-09) is speed and how the game feels to play:** buttons that answer sooner, and
even pictures at 60 and 30 fps on every screen. Then the graphics glitches players reported (see
[Open reports](#open-reports)).

## Comparison with PCSX2

**How it was done:** PCSX2 runs the original game and pauses at a chosen moment. The port then loads PCSX2's exact
state from that moment, runs the same piece of game code, and the two results are compared byte for byte. Because
both start from the same state, any difference is a fault in the port and not a matter of timing.
The [comparison page](plans/validation/PCSX2_COMPARISON_PLAN.md) has the full plan and record.

| What was compared | Result |
| --- | --- |
| The fight's logic | Every step of a fight frame is identical, for 300 frames in a row and for a whole battle. |
| The fight's graphics | The graphics programs (VU1) leave identical memory, and all textures are identical. The finished pictures differ only by small rounding differences between the two renderers. |
| Memory when a fight starts | The fighters' and the stage's data are identical. Every other difference has a known, harmless cause. |
| PS2 services (disc, sound, memory card, controllers) | From boot to the title demo, every answer the game receives is identical or the difference is explained. |
| Menus | The main menu, the Dueling menu and character selection are identical. |
| Input lag | The game's own delay is the same. From button press to screen: 104 ms in the port, 108 ms in PCSX2. |

The comparison was finished on 2026-11-16, because it covers everything the port needs. Two optional items are left
for later: comparing the story map and a town, and adding the stored fight comparisons to the gate.

It found eight faults, all now fixed: three in how CPU instructions were translated (`sqrt.s` twice, and
`movn`/`movz`), one in the VU1 graphics programs, three in the answers of the port's PS2 services, and one in the
film decoder's rounding.

## Latest

- **2026-12-13: the fight HUD in widescreen; 60 fps only in fights; a sharper radar.** In widescreen the fight's bars,
  portraits, timer, counters and radar keep their original shape, each at its own side of the screen (setting "Fight HUD at
  4:3", on by default). 60 fps battles no longer add pictures on the story map and other screens that run at 30
  like a fight. The radar, a picture the game draws and pastes back, keeps the full detail at high super-sampling.
  Checked in tests and pictures of the CPU fight and the story map; not yet looked at by the user in play.
- **2026-12-10: sharper clouds, afterimages and glows; Alt+F4 closes cleanly.** One of the port's own graphics
  passes drew the sky's clouds, a dashing fighter's speed lines and afterimages, and the glows at the game's own
  resolution even at 16x; they now have full detail (about 0.3 ms more graphics work a frame). Closing the game with
  Alt+F4 during a fight waited until a freeze check ended it and showed a crash message; it now closes at once.
  Beam struggles by buttons can now be won against the strongest CPU (it out-turned the most presses could give);
  about 9 presses a second beat it.
- **2026-12-10: release v0.5.** Everything below since v0.3, in one download.
- **2026-12-10: pictures no longer wait for the screen's refresh.** On a 144 Hz screen Windows composed the game's
  fullscreen picture in most runs, and a quarter of the pictures were never shown. Each picture now goes to the
  screen at its next refresh without tearing, as the BT3 port does: fullscreen is shown directly, nothing dropped, and
  a picture reaches the screen in about 17 ms instead of 34. The user saw it smoother. The fullscreen game also stays
  above the taskbar now.
- **2026-12-10: pictures reach the screen evenly.** At 60 fps the in-between pictures were right but reached the
  screen late and unevenly behind the next frame's graphics work; they are now prepared ahead and shown at their
  time. At 30 fps the early picture no longer waits on the game's thread.
- **2026-12-09: buttons answer sooner at 60 fps.** The in-between picture and the frame's own picture go out a field
  apart as soon as the game has sent the frame: 69 ms from a button to the screen instead of 111. A first attempt the
  same night was taken back after the user's play (its in-between pictures did not move).
- **2026-12-09: a smooth outline, and every button press counts.** The fighters' ink outline is drawn per sample:
  thin and even, without the dark copies beside fighters far away. Presses between two of the game's reads are no
  longer lost (beam struggles, Dragon Rushes).
- **2026-12-09: fights keep their HD detail.** A depth-of-field pass the game runs every fight frame made the whole
  picture fall back to the game's own resolution at 16x; beams, ki blasts, fighters and stages now keep full detail.
- **2026-12-09: HD textures follow every palette the game draws.** Colours the game builds on the graphics chip
  (lighting, a hit's flash, Turles' face lines) are drawn by the port the moment the game draws them, so HD textures
  show the right variant (wrong palettes in a scripted fight: 14 of 10,628, before about 3,700 of 13,400). Burter's
  and every fighter's body lines also stay with HD textures.
- **2026-12-09: steadier and faster.** The game's thread has a processor core of its own (late fight frames in 75 s:
  7 instead of 33 to 87); the presenter's wait uses a precise timer (off-beat pictures 6.2% to 1.7%); the films are
  decoded by native code (35% less processor time); a record of the last 20 seconds is saved with a crash, a freeze
  or F8; a graphics driver reset ends with a plain message.
- **2026-12-08: release v0.3.**
- Older entries: [December](progress/2026-12.md), [November](progress/2026-11.md), [October](progress/2026-10.md).

## Open reports

Problems that players reported and that are not fixed yet:

- **Smoothness on screens without variable refresh.** At 144 Hz without FreeSync or G-Sync, 60 pictures a second
  are held 2 or 3 refreshes each; planned, not built ([60 fps plan](plans/graphics/HIGH_FRAME_RATE_PLAN.md)).
- At 60 fps, **some frames still get no in-between picture** (in the user's fight of 2026-12-09: 6 not ready in time,
  28 left out to keep a steady 30, 56 that could not be paired, of about 6,200), and a few fight frames are late.
- **Super attacks and energy blasts stutter for a moment at 60 fps** (the user, 2026-12-09): the game waited for
  slow in-between pictures; not seen since the game's thread got a core of its own, the fix stays planned
  ([robustness and speed plan](plans/launcher/ROBUSTNESS_AND_SPEED_PLAN.md), D8).
- **Fighters look blurry from far away.** Not found yet whether the game draws other textures or models there.
- At 60 fps, the **destroyed Namek** stage still flickers ([60 fps plan](plans/graphics/HIGH_FRAME_RATE_PLAN.md)).
- With widescreen, the glow of a **guard break** is drawn a third too large.
- Online, **"Press O to recover"** sometimes does not appear. No fault has been found in the port yet
  ([online plan](plans/online/ONLINE_BATTLE_PLAN.md)).
- Base Goku looked **stretched for a moment** as he kicked, once, in a test window.

**Fixed, waiting for the user's play:** smoothness on their 144 Hz screen, buttons at 60 fps, Burter's lines,
Frieza's red dome and Turles' face lines with HD textures, mashing in beam struggles.
**Not yet tried by a player:** the DualShock 4 and 8BitDo pads, online with the release download, beam struggles by
buttons, and a second controller.

## Measurements

Measured on one PC (Core i9-10900K, Radeon RX 9070 XT, a 4K 144 Hz FreeSync screen) with the Release build, during a
fight with every enhancement on. More in the [performance findings](reference/PERFORMANCE_FINDINGS.md).

| What | Result |
| --- | --- |
| Game speed | 29.97 frames a second, the PS2's own speed, including during super attacks. |
| Processor time for the game | 10 to 14 ms of each 33 ms frame. |
| Graphics card time | 6 ms a frame with no enhancements; about 10 ms with 16x super-sampling, HD textures and widescreen. |
| In-between pictures (60 fps) | 10.8 ms of work each (the longest 33.7 ms) at 16x with HD. |
| Pictures on the screen (fullscreen, 144 Hz FreeSync) | None dropped; 67 to 82% exactly a field apart at 60 fps; 17 ms from present to screen. |
| Button press to screen | 69 ms at 60 fps; 104 to 108 ms at 30 fps with Low input lag (PCSX2: 108 ms); 76 ms with predicted frames (opt-in, 30 fps); 133 ms with Low input lag off. |
| Memory | 0.7 to 0.85 GB of RAM, and 0.8 to 1.2 GB of video memory. |

## Parts of the port

For developers: the PS2's parts, and how the port handles each one.

| Part | Status | What it is, and how the port handles it |
| --- | --- | --- |
| EE CPU and kernel | 🟢 Tested | The PS2's main processor and its system calls. Every game function is compiled to native code. Floating-point rounding and register sizes were checked against PCSX2. Threads, semaphores and interrupts are handled natively. |
| IOP services | ✅ Matches the original | The PS2's second processor handles the disc, files, controllers, memory card, sound and the CRI middleware. The port answers these requests itself and runs no IOP code. Its answers equal PCSX2's from boot to the title demo ([plan](plans/iop/NATIVE_SERVICES_PLAN.md)). |
| GS and display | 🟢 Tested | The PS2's graphics chip. Its commands are drawn on your graphics card by paraLLEl-GS, on its own threads. The outline, glow and depth-of-field effects have their own native passes. |
| GIF / VIF / VU | ✅ Matches the original | The paths that carry graphics data to the GS, and the VU1 vector unit that prepares it. The VU1 programs run natively, and VU1's memory equals PCSX2's in fight frames; the gate checks this. |
| IPU / video | ✅ Matches the original | The PS2's video decoder. Both films are decoded with PCSX2's arithmetic; the Sofdec library's picture decoding runs as native code, checked identical to the game's own. |
| Sound | 🟢 Tested | Music and voice streams (ADX) are mixed the way the game's CRI sound driver mixes them, and a native player plays the sound effects, at 48 kHz stereo ([plan](plans/sound/SOUND_OUTPUT_PLAN.md)). |
| Input | 🟢 Tested | Keyboard, Xbox controllers (XInput), and the DualSense, DualShock 4 and generic gamepads (HID). Buttons can be changed in the launcher and in the in-game menu. |
| Memory card | ✅ Matches the original | Each memory card is a folder on the PC. Saves are byte-identical to the original's ([plan](plans/memory-card/MEMORY_CARD_PLAN.md)). |
| Disc and files | ✅ Matches the original | The game is read from your disc image. Its archive table and its `DBZP.BIN` file load byte-identical to the original. |

## Next

1. **The user's play with v0.5**, above all the smoothness on their 144 Hz screen and the buttons at 60 fps.
2. **Even pictures on screens without variable refresh:** each in-between picture placed for the refresh it is seen
   on, and 72 pictures a second at 144 Hz.
3. **Shorter input lag at 30 fps** with the same early pictures as at 60 fps
   ([responsiveness plan](plans/ee/RESPONSIVENESS_PLAN.md)).
4. **No stutter in heavy moments at 60 fps,** and **cheaper in-between pictures** by drawing again only what moves.
5. **The open reports** above, starting with the fighters far away.
6. **Later:** a replay of a player's session for bug reports, rendering above 16x for 4K screens, HD versions of the
   textures the HD pack lacks, and an automated run of every fighter on every stage.
7. **Decisions for the project owner:** a matchmaking server and rollback for online play.

[Active handoff](progress/ACTIVE_PASS.md) · [Validation record](progress/VALIDATION.md) · [components.json](progress/components.json) · [Reference architecture](reference/REFERENCE_ARCHITECTURE.md) · [Runtime layout](guides/RUNTIME_LAYOUT.md) · [Tools](guides/TOOLS.md)
