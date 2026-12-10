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
[v0.3](https://github.com/oric212/BT2-Recomp/releases/tag/v0.3). It works with a keyboard, Xbox controllers,
DualSense, DualShock 4 and most other gamepads, and it has been played on several PCs and online between two homes.

The port has been checked against the original game running in PCSX2, the PS2 emulator: the fight, the menus checked
and the PS2 services match, and wherever something differs, the reason is known (next section).

**The focus now (the user, 2026-12-09) is speed and how the game feels to play:** shorter input lag, no tearing, and
an in-between picture for every frame at 60 fps. Then the graphics glitches players reported (see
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

- **2026-12-10: pictures no longer wait for the screen's refresh.** Waiting for it made Windows compose the fullscreen
  picture in most runs on a 144 Hz screen, and a quarter of the pictures were never shown. Now each picture is shown
  at the next refresh without tearing, as the BT3 port does: fullscreen is flipped directly, nothing dropped, the
  picture reaches the screen in about 17 ms instead of 34. The user saw it smoother.

- **2026-12-10: presents at the display's refreshes tried; what decides smoothness found.** Fullscreen on the 144 Hz
  display is sometimes flipped directly by Windows (no picture dropped, 86% of pictures a field apart with FreeSync)
  and sometimes composed (22 to 34% dropped), from run to run. A window is always composed and, at a light load,
  steady (0.5% dropped); the heavy fight drops 13% there. Presenting at the middle of a refresh cut that to 0.5% but
  made the other cases uneven, so it stays an experiment (`BT2_REFRESH_SLOTS=1`), off by default.

- **2026-12-10: why 144 Hz judders, and the plan.** On a 144 Hz display without VRR the game's even presents are
  composed by Windows and a share of them never shown; a 60 fps picture is held 2 or 3 refreshes. Exclusive
  fullscreen did not change it. The plan: present at the display's refreshes with each picture blended for the moment
  it is seen, and 72 pictures a second at 144 Hz. Not built yet.

- **2026-12-10: pictures reach the screen evenly.** At 60 fps the in-between pictures were right (halfway between
  frames) and presented a field apart, but reached the display late and unevenly behind the next frame's GPU work
  (intervals 9 to 25 ms); their presents are now prepared ahead and flipped at their time on a high-priority queue
  (16.5 and 17.0 ms), and the presenter no longer drops an in-between picture when a frame is ready early. At 30 fps
  the early picture no longer waits on the game's thread (late fields in a fight 78 to 4). Waiting for the user's
  play.

- **2026-12-09: a smooth outline, and every button press counts.** The fighters' ink outline is now drawn per sample
  instead of in game-pixel steps: thin and even, and the dark copies beside fighters far away are gone (0.2 ms more
  GPU time a frame; 60 fps check mode exact). Presses are counted between fields and each one is shown to the game
  down and then up long enough for its reads: before, mashing in a beam struggle or a Dragon Rush could merge two
  presses into one. Unit-tested; waiting for the user's play.

- **2026-12-09: fights keep their HD detail.** A depth-of-field pass the game runs every fight frame wrote only a
  few bits of each pixel, and paraLLEl-GS, counting it as opaque, drew it with one sample per game pixel: from then on
  the whole picture (fighters' edges, trees, ground, glows, beams, ki blasts) was back at the game's own resolution
  at 16x. A patch keeps such passes super-sampled: the HD pack's detail and smooth effects, 0.7 ms more GPU time a
  frame. Waiting for the user's look. 120 fps and true 4K rendering worked out and not built (too much GPU work at
  the user's settings; the user decides).
- **2026-12-09: buttons answer sooner at 60 fps.** At the end of the field the game sends a fight frame in, its
  picture is already drawn; the port now shows the in-between picture and that picture from then, a field apart,
  instead of two fields later: 69.4 ms from a button to the screen instead of 111.1 (median of about 40 presses), the
  in-between pictures checked to lie between their neighbours, no more late frames than before. On with 60 fps and
  Low input lag (`BT2_SIXTY_FPS_EARLY=0` turns it off). Waiting for the user's play.
- **2026-12-09: early pictures at 60 fps tried and taken back.** Built to answer buttons sooner at 60 fps (75.7 ms
  from press to screen instead of 111.1), but the user found fights "really bad" in play: its in-between pictures were
  copies of the next frame, so fights moved at 30. The fighters come in parts of the frame the early drawing did not
  blend. The 60 fps fights are as before; a design that works is written down. The frame rate display now counts the
  in-between pictures at 60 fps.
- **2026-12-09: a steadier picture at 60 fps.** The user found the game jerky at times. On their display, about one in
  16 in-between pictures went out up to a millisecond late, because the port's wait for the picture's moment woke too
  late. It now waits with a precise timer: off-beat pictures in a fight from 6.2% to 1.7%. Waiting for the user's
  look; the late-feeling buttons at 60 fps are next.
- **2026-12-09: the user's 22-minute session read; cheaper state copies.** Few late frames (23 of 69,655 in fights)
  and the game never waited for the 60 fps pictures, so the super-attack stutter did not show in it. The user still
  felt the game slow at times, which these counts do not show: asked what they saw. The second renderer's copies of
  the graphics memory now move half as much, as the Linux fork does (about 0.56 ms of graphics card time less a fight
  frame at 60 fps, pictures unchanged).
- **2026-12-09: HD textures follow every palette the game draws.** Fighters' colours that the game builds on the
  graphics chip (lighting, a hit's flash, Turles' face lines shown or hidden) were named from a copy a few frames old,
  so HD textures could show the wrong variant for a moment: Turles' face without its lines, Frieza's dome red. The port
  now draws those palettes itself, exactly as the chip does, the moment the game draws them: in a scripted fight 14
  wrong of 10,628 checked palettes (all at the fight's first frame) instead of about 3,700 of 13,400. Waiting for the
  user's look at Turles and Frieza.
- **2026-12-09: fewer late frames, and pictures a frame sooner (opt-in).** The game's thread now has a processor core
  of its own: Windows had been putting the port's graphics threads on the same core, which slowed the game's busiest
  frames. In a scripted fight, 7 late fight frames in 75 seconds instead of 33 to 87. The new early pictures (each
  fight frame drawn as soon as the game has built it, `BT2_PREDICTED_FRAMES=1`, 30 fps only) bring button press to
  screen to 76 ms instead of 108, every picture identical to the normal one. It stays off by default until it has been
  played with.
- **2026-12-09: Burter's body keeps its lines with HD textures.** The fault Frieza had: parts of a fighter drawn from
  the pack's plain copy of a texture instead of the one with lines. Burter's arms are lit darker than the pack's
  copies, so the plain copy looked closer. The port now compares how much detail each copy has as a ratio, which
  picks the lined copy for every fighter checked (43 wrong picks in a Burter fight before, none after). Not yet seen in
  play.
- **2026-12-09: Full Power Frieza's red dome explained, not fixed yet.** For a moment after a hit, the port can name
  a fighter's colours from a copy taken during the hit's flash, and draws the red HD texture. The fix is planned
  ([HD textures plan](plans/graphics/HD_TEXTURES_PLAN.md)).
- **2026-12-09: the films decoded by native code.** The film library's picture decoding now runs as hand-written code,
  every picture checked identical to the game's own. Films take 35% less processor time and no film field is over a
  field's time any more, so they should no longer drop a frame as they start.
- **2026-12-09: a record of the last 20 seconds, and clean stops.** The game keeps a record of the last 20 seconds of
  play (frame times, buttons), saved with a crash, a freeze or the F8 key. A graphics driver reset or a frozen game now
  ends with a plain message and an offer to start again.
- **2026-12-08: release v0.3.** Smoother 60 fps fights (in-between pictures paired fighter by fighter; the tearing
  gone in the user's fight), fighters' HD bodies keep their lines, no shader stutter after a driver update, crash
  reports and Make a report, edge smoothing.
- Older entries: [December](progress/2026-12.md), [November](progress/2026-11.md), [October](progress/2026-10.md).

## Open reports

Problems that players reported and that are not fixed yet:

- At 60 fps, **some frames still get no in-between picture** (in the user's fight of 2026-12-09: 6 not ready in time,
  28 left out to keep a steady 30, 56 that could not be paired, of about 6,200), and a few fight frames are late.
  Next after the HD textures fix ([implementation plan](project/IMPLEMENTATION_PLAN.md)).
- **Full Power Frieza's purple domes turn red** for a moment, after a hit, and **Turles' face loses its lines** for a
  moment (the user, 2026-12-09). One cause: HD textures followed a copy of the fighter's colours taken a few frames
  earlier. Fixed for every fighter on 2026-12-09, measured in a scripted fight; waiting for the user's look
  ([HD textures plan](plans/graphics/HD_TEXTURES_PLAN.md)).
- **Super attacks and energy blasts stutter for a moment at 60 fps** (the user, 2026-12-09). In their run the game
  waited for the 60 fps in-between pictures, which took up to 54 ms in those scenes: three late frames each time
  before the port turns them off for a moment. Not seen in their 22-minute session after the game's thread got a core
  of its own (no wait over 2 ms); the planned fix stays: never wait for them, and turn them off from the first slow one
  ([robustness and speed plan](plans/launcher/ROBUSTNESS_AND_SPEED_PLAN.md), D8).
- **The game felt slow at times** (the user, 2026-12-09, 60 fps): buttons answering late and a jerky picture. The
  jerk: in-between pictures presented up to a millisecond late, fixed 2026-12-09 (their look left). The buttons: at 60
  fps with Low input lag the pictures now go out two fields sooner (69.4 ms instead of 111; 2026-12-09,
  [responsiveness plan](plans/ee/RESPONSIVENESS_PLAN.md), step 7); the user's play left.
- **Fighters look blurry from far away.** Not found yet whether the game draws other textures or models there; the
  BT3 projects have no fix for it (same plan).
- At 60 fps, the **destroyed Namek** stage still flickers ([60 fps plan](plans/graphics/HIGH_FRAME_RATE_PLAN.md)).
- With widescreen, the glow of a **guard break** is drawn a third too large.
- Online, **"Press O to recover"** sometimes does not appear. No fault has been found in the port yet
  ([online plan](plans/online/ONLINE_BATTLE_PLAN.md)).
- Base Goku looked **stretched for a moment** as he kicked, once, in a test window.

**Fixed, waiting for the user's play:** Burter's (and every fighter's) lines with HD textures.
**Not yet tried by a player:** the DualShock 4 and 8BitDo pads, online with the release download, Variable refresh
rate, beam struggles by buttons, and a second controller.

## Measurements

Measured on one PC (Core i9-10900K, Radeon RX 9070 XT) with the Release build, during a fight with every
enhancement on. More in the [performance findings](reference/PERFORMANCE_FINDINGS.md).

| What | Result |
| --- | --- |
| Game speed | 29.97 frames a second, the PS2's own speed, including during super attacks. |
| 60 fps battles | One extra picture between each two game frames, 6.3 ms to draw. |
| Processor time for the game | 10 to 14 ms of each 33 ms frame. |
| Graphics card time | 6 ms a frame with no enhancements; 8 to 10 ms with 16x super-sampling, HD textures and widescreen. |
| Button press to screen | 104 to 108 ms with Low input lag on (PCSX2: 108 ms); 76 ms with early pictures (opt-in, 30 fps); 111 ms at 60 fps; 133 ms with Low input lag off. |
| State copies for the second renderers | 0.3 ms of graphics card time each at 16x, two a fight frame at 60 fps (0.6 ms before 2026-12-09). |
| In-between pictures (60 fps) | 10.8 ms of work each (the longest 33.7 ms) in a CPU fight at 16x with HD; 11.8 ms in the user's fight. |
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

1. **Shorter input lag:** each fight frame's picture drawn as soon as the game has built its lists. Built and exact
   (every predicted picture equal to the game's), opt-in until the user has played with it: 76 ms from press to
   screen instead of 108 ([responsiveness plan](plans/ee/RESPONSIVENESS_PLAN.md), step 7).
2. **An in-between picture for every frame at 60 fps:** less work for each one, by drawing again only what moves.
3. **The open reports** above, starting with the fighters far away.
4. **Later:** a replay of a player's session for bug reports, rendering for 4K screens, HD versions of the textures
   the HD pack lacks, and an automated run of every fighter on every stage.
7. **Decisions for the project owner:** a matchmaking server and rollback for online play.

[Active handoff](progress/ACTIVE_PASS.md) · [Validation record](progress/VALIDATION.md) · [components.json](progress/components.json) · [Reference architecture](reference/REFERENCE_ARCHITECTURE.md) · [Runtime layout](guides/RUNTIME_LAYOUT.md) · [Tools](guides/TOOLS.md)
