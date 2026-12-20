# Progress

*Dragon Ball Z: Budokai Tenkaichi 2* (USA, SLUS-21441) as a native Windows program: the game's own code compiled to
C++, on a small layer that answers for the PS2. Not an emulator. How and why: the
[implementation plan](project/IMPLEMENTATION_PLAN.md).

**In one line:** the whole game plays and matches the original where it was compared. The work now is how it feels:
fights without stutters at 60 fps, then quicker buttons.

- **Release:** [v0.6](https://github.com/oric212/BT2-Recomp/releases/tag/v0.6), 2026-12-14. Work since then is on
  `master` and not released.
- **Focus** (the user, 2026-12-09): frame times, input lag and even pictures at 60 and 30 fps; then the glitches
  players reported.
- **Gate:** passed 2026-12-21 00:19 with the faster GS packet blend (31 of 31 comparisons with the original, the scripted fight
  on its recorded hash `aeff76be1011da3b`).

## What works

How each part was checked: **compared** means against the original game in PCSX2 (or byte for byte with what it
writes); **played** means by the user, on several PCs, not compared; **automated** means reached only by test runs.
The details are in the [validation record](progress/VALIDATION.md).

| Part | Checked | Notes |
| --- | --- | --- |
| Startup, controller and card checks | compared | Same state as PCSX2 at the key moments; the "no memory card" message as on the PS2. |
| Films | compared | Both films decoded with PCSX2's arithmetic, with sound. |
| Title and menus | compared | Main menu, Dueling menu, character selection identical; every mode played. |
| Versus battles | compared | Frame for frame as in PCSX2; all 130 fighters and 16 stages run. |
| Story mode | played | All 200 parts and 73 towns run; partly played through. |
| Sound | played | Mixed as the game's own driver mixes; judged by listening. |
| Saves | compared | Byte for byte the original's. |
| Enhancements | played | HD textures, super-sampling to 16x, widescreen, 60 fps fights, edge smoothing, fast loading, quick start. |
| Online battles | played | Two PCs in different homes, joined by a code. |

**Code:** all 11,139 functions of the main program and the 494 of `DBZP.BIN` are compiled to native code; the gate's
runs interpret nothing.

## Now

1. **Stutters in 60 fps fights** (the user, 2026-12-15: "still stutters, but fewer than before"). Measured on the
   user's 7 recorded fights (Numbers, below). Left:
   - **The glow stutter found and fixed (2026-12-21):** processor work, not the GPU. The in-between picture's blend
     of the game's own GS packets took 8 ms on glow frames and 47 ms after fight 3's super attack, where 60 fps
     rested and the fight showed 30 pictures a second for 6 s; now 1.5 and 2.1 ms, the same output. Not yet played
     by the user.
   - **Revised 2026-12-20:** the graphics card's clock is high from each fight's first frame (read from its driver;
     the half clock of 2026-12-15 does not come back), and the GPU works 44% of each frame with both renderers (an
     overlay's 90% adds its two queues). Two thirds of the late pictures left are the in-between picture's processor
     work, a fifth GPU work queued late. A 3 ms margin for in-between pictures (2026-12-20) cut
     those late ones by about two thirds in replays, for pictures 2.2 ms later.
     Pipelines compiled mid-fight: 2 a session from 8 or 9 with a completed list.
   - **GPU load** (2026-12-20, evening): the main renderer's GPU work in a fight 9.9 to 8.7 ms a frame at 16x (the
     outline's passes 1.7 to 0.5 ms), the same again in the in-between renderer; glow a third cheaper the same
     night. Late pictures about as before, and no more frequent on glow frames in the replays.
   - **Now and then a picture 2 to 5 ms late mid-fight**, about 12 a minute: heavy frames' in-between work, and
     graphics work finishing late.
   - **A long gap at some fights' first seconds** (one or two, 26 to 34 ms).
   The fight-start copies from the GS, GPU memory made ahead for fights and GPU memory calls without waits (all
   2026-12-15) are not yet played by the user.
2. **Input lag.** 69 ms from press to screen at 60 fps, 77 ms at 30 fps with Low input lag, on by default (PCSX2:
   108 ms). Next: run-ahead, one game frame (about 33 ms) less; planned and measured, not built.
3. **Screens without variable refresh:** 60 pictures a second on a 144 Hz screen are held 2 or 3 refreshes each;
   planned, not built.

The full order is in the [implementation plan](project/IMPLEMENTATION_PLAN.md#next).

## Recent changes

| Date | Change |
| --- | --- |
| 2026-12-21 | The glow stutter: the in-between picture's GS packet blend 4 to 22 times faster (same output); no more 6 s at 30 fps after a super attack. |
| 2026-12-20 | Glow a third cheaper on the GPU (shaded per 2 x 2 samples at 16x); the HUD found to cost nothing measurable. |
| 2026-12-20 | The outline's native passes cheaper: 2.3 ms less GPU work per fight frame at 16x, the picture unchanged. |
| 2026-12-15 | 60 fps fights: GPU memory calls no longer hold up the renderers (blocks stay mapped, frees after the memory lock): the longest stutter of nearly every fight is gone. |
| 2026-12-15 | 60 fps fights: the GPU memory a fight needs is made at the load before it and given back after it. |
| 2026-12-15 | Fight starts: the game's copies of the picture back from the GS no longer wait for the graphics card. Fast loading no longer runs fields free when the volume is 0. |
| 2026-12-15 | The user's 7 recorded fights became the 60 fps benchmark, replayable exactly (`bt2-game` passes `BT2_PAD_RECORD` on). |
| 2026-12-14 | 60 fps fights: an afterimage no longer makes its in-between picture late; a late in-between picture no longer delays the frame's picture after it. |
| 2026-12-14 | 120 fps tried and removed (never released): effects and the HUD moved out of step. Fights offer 30 or 60. |
| 2026-12-14 | The frame rate display holds its number; settings as five tabs. |
| 2026-12-14 | Release v0.6. |
| 2026-12-14 | Camera cuts repeat their picture at the in-between moment; cuts in super attacks hold one frame. |
| 2026-12-14 | 60 fps from a fight's start. |
| 2026-12-13 | Early fight frames at 30 fps with Low input lag; the fight HUD at 4:3 in widescreen. |
| 2026-12-10 | Release v0.5. Pictures no longer wait for the screen's refresh. |

Everything else, with the measurements: [December](progress/2026-12.md), [November](progress/2026-11.md),
[October](progress/2026-10.md).

## Known problems

Reported by players and not fixed:

- **Stutters now and then in 60 fps fights** (Now, item 1).
- **Fighters look blurry from far away.** The game draws them with the same model and textures as near, without
  mip levels: they are only small. More samples than 16x would help (the user's decision).
- **The destroyed Namek** stage flickers at 60 fps.
- **Widescreen:** a guard break's glow is drawn a third too large.
- **Online:** "Press O to recover" sometimes does not appear; no fault found in the port yet.
- **Seen once:** base Goku stretched for a moment as he kicked.

Fixed and waiting for the user's look: camera cuts in super attacks, the health bar on hits, the radar as a fight
starts, Burter's lines, Frieza's red dome and Turles' face with HD textures. Not yet tried by a player: the DualShock 4
and 8BitDo pads, a second controller, online with the release download.

## Numbers

One PC (Core i9-10900K, Radeon RX 9070 XT, 4K 144 Hz FreeSync), Release build, every enhancement on (16x, HD
textures, widescreen, 60 fps, light depth of field, edge smoothing, Low input lag). More:
[performance findings](reference/PERFORMANCE_FINDINGS.md).

### The 60 fps benchmark: the user's recorded fights

The user played 7 fights fullscreen at their settings (2026-12-15; 10.0 minutes of fighting) with their input
recorded: `work/perf/bench60-20261215-115121/` (local, not committed). The replay gives the same game output as the
live session; a silent windowed replay times like it. The latest replay (2026-12-15, the committed code), fights only
(`latency_report.py --fights`):

| What | All 7 fights |
| --- | --- |
| Gaps within 1 ms of a field | 99.30% (99.00 to 99.60% per fight) |
| Gaps more than 2 ms off | 12.5 a minute |
| Gaps longer than 1.5 fields | 19: 14 in fight 4's first 0.3 s, 5 at other fights' first seconds or now and then (26 to 34 ms) |
| Usual hitch | an in-between picture 2 to 5 ms late |

### The CPU fight (2026-12-14, windowed)

| What | |
| --- | --- |
| Game speed | 29.97 frames a second, the PS2's own |
| Seconds of the fight at a full 60 pictures | 87 and 89 of 97 (two runs) |
| Seconds until 60 pictures a second | 4 |
| Graphics work on the game's GS thread | 8.2 ms a frame |
| One in-between picture (60 fps) | 10.8 ms |
| Press to screen (PCSX2: 108 ms) | 69 ms at 60 fps, 77 ms at 30 fps |
| Memory (2026-12-09) | 0.7 to 0.85 GB RAM, 0.8 to 1.2 GB video memory |

Method: [60 fps plan](plans/graphics/HIGH_FRAME_RATE_PLAN.md).

## How the port stands in for the PS2

| PS2 part | Checked | How |
| --- | --- | --- |
| EE CPU and kernel | played | Every function compiled to native code; rounding and register sizes checked against PCSX2; threads, semaphores and interrupts native. |
| IOP services | compared | No IOP code runs: disc, file, pad, memory card, sound and CRI requests are answered on the PC, identical to PCSX2's answers up to the title demo ([plan](plans/iop/NATIVE_SERVICES_PLAN.md)). |
| GS and display | played | Drawn on the GPU by paraLLEl-GS on threads of its own; the outline, glow and depth of field have native passes; the game's copies back from the GS answered exactly ([plan](plans/graphics/GS_READBACK_PLAN.md)). |
| GIF, VIF, VU1 | compared | VU1 programs native; VU1 memory equals PCSX2's in fight frames, checked by the gate. |
| IPU and video | compared | Films decoded with PCSX2's arithmetic; Sofdec's picture decoding native. |
| Sound | played | ADX streams mixed as the game's CRI driver does; a native player for effects; 48 kHz stereo ([plan](plans/sound/SOUND_OUTPUT_PLAN.md)). |
| Input | played | Keyboard, XInput, and DualSense, DualShock 4 and other HID pads; every button changeable. |
| Memory card | compared | A folder per card; saves byte for byte the original's ([plan](plans/memory-card/MEMORY_CARD_PLAN.md)). |
| Disc and files | compared | Read from the user's image; the archive table and `DBZP.BIN` load byte for byte. |

## The comparison with PCSX2

PCSX2 runs the original and pauses at a chosen moment; the port loads that exact state, runs the same code, and the
results are compared byte for byte. Closed 2026-11-16: the fight's logic (300 frames and a whole battle), VU1 memory,
textures, the data loaded for a fight, the first menus and every service answer up to the title demo are identical or
the difference is explained. It found eight faults, all fixed. Record: [comparison plan](plans/validation/PCSX2_COMPARISON_PLAN.md).

---

[Handoff](progress/ACTIVE_PASS.md) · [Validation record](progress/VALIDATION.md) · [Reference architecture](reference/REFERENCE_ARCHITECTURE.md) · [Runtime layout](guides/RUNTIME_LAYOUT.md) · [Tools](guides/TOOLS.md)
