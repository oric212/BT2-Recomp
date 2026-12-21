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
- **Gate:** passed 2026-12-21 14:28 with Kaio-ken's colours, the Namek pairing and the smoke (31 of 31 comparisons with the original, the scripted fight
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
     work, a fifth GPU work queued late. A larger margin for in-between pictures (3 ms on 2026-12-20, 5 ms since
     2026-12-21) cut them from about 43 to 8 of 18,000 in replays, for pictures 2.3 ms later again. The port's
     threads do not get in each other's way on the processor's cores (measured 2026-12-21).
     Pipelines compiled mid-fight: 2 a session from 8 or 9 with a completed list.
   - **GPU load** (2026-12-20, evening): the main renderer's GPU work in a fight 9.9 to 8.7 ms a frame at 16x (the
     outline's passes 1.7 to 0.5 ms), the same again in the in-between renderer; glow a third cheaper the same
     night. Late pictures about as before, and no more frequent on glow frames in the replays.
   - **Now and then a picture 2 to 5 ms late mid-fight**, 5 to 9 a minute in replays (13 before the 5 ms margin): heavy frames' in-between work, and
     graphics work finishing late.
   - **A long gap at some fights' first seconds** (one or two, 26 to 34 ms).
   The fight-start copies from the GS, GPU memory made ahead for fights and GPU memory calls without waits (all
   2026-12-15) are not yet played by the user.
2. **Input lag.** 69 ms from press to screen at 60 fps, 77 ms at 30 fps with Low input lag, on by default (PCSX2:
   108 ms). Looked at again 2026-12-21: what is left is the game's own frames; the small levers are bounded at 1 to 2
   ms each. Next: run-ahead, one game frame (about 33 ms) less; planned and measured, not built
   ([run-ahead plan](plans/ee/RUN_AHEAD_PLAN.md)).
3. **Screens without variable refresh:** 60 pictures a second on a 144 Hz screen are held 2 or 3 refreshes each;
   planned, not built.
4. **GPU load:** the depth of field's and bloom's large passes run natively since 2026-12-21: the main renderer's GPU
   work in fight 1 from about 7.4 to 5.8 ms a frame at 16x, the same picture. For weaker cards and power, not for
   stutters or input lag. Left: the in-between renderer repeating the main one's uploads and palettes.

The full order is in the [implementation plan](project/IMPLEMENTATION_PLAN.md#next).

## Recent changes

| Date | Change |
| --- | --- |
| 2026-12-21 | Smoke and dust: no more flat cuts where a puff meets the ground, and finer detail; up to 0.3 ms of GPU time a frame while there is smoke. |
| 2026-12-21 | The destroyed Namek at 60 fps: lava fountains and the sky no longer jump in in-between pictures. |
| 2026-12-21 | Kaio-ken's red body with HD textures, as in the original; relit fighters' colours nearer to the game's. |
| 2026-12-21 | Text with HD textures: clean outlines instead of a smeared shadow, no more square feet under letters. |
| 2026-12-21 | The fight HUD in widescreen moved out to the screen's edges; the clock's digits stay in their frame; a super attack's name keeps its shape too. |
| 2026-12-21 | 60 fps fights: in-between pictures planned 5 ms ahead instead of 3: four fifths fewer late ones in replays, pictures 2.3 ms later. |
| 2026-12-21 | The depth of field's and bloom's large passes run natively: about a fifth less GPU work per fight frame at 16x, the same picture. A texture first used in a native pass no longer stays empty. |
| 2026-12-21 | The destroyed Namek's flicker at 60 fps made less, not fixed (the user): the lava plane no longer stays behind in in-between pictures (bands of lava over the ground). |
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
- **The destroyed Namek** at 60 fps: the fountains and sky that jumped are fixed (2026-12-21, not yet seen by the user); thin slivers of
  lava at the screen's edge may remain during fast camera moves.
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

### Frame times: the 7-fight benchmark, before and after this pass (2026-12-21)

The user's 7 recorded fights (2026-12-15, 10.1 minutes of fighting; `work/perf/bench60-20261215-115121/`, local)
replayed in a window, silent, with every enhancement on: once with the committed build of the pass before
(`d95db0d`), once with this pass's (the destroyed Namek's fix). Fights from `latency_report.py --fights`, the rest
from the run's own report and its latency logs.

| What | Before | After |
| --- | --- | --- |
| Gaps between pictures within 1 ms of a field (fights) | 99.29% | 99.33% |
| Gaps more than 2 ms off a field (fights) | 14.3 a minute | 13.4 a minute |
| Gaps longer than 1.5 fields (fights) | 8 (the longest 34.5 ms) | 7 (the longest 36.9 ms) |
| Pictures to pictures, whole run | 99.0% within 1 ms of a field, 99.4% within 2 | 99.1%, 99.5% |
| Game fields late by over 1 ms (dropped or late frames) | 29 of 41,233, none by a whole field | 17, none by a whole field |
| In-between pictures shown / not ready in time | 18,006 / 163 | 18,006 / 163 |
| Pictures whose GPU work took longer than a field | 2 of 41,000 (the slowest 23.5 ms) | 1 (16.7 ms) |
| Time to make an in-between picture (processor, mean; the longest) | 9.9 ms (21.3) | 10.0 ms (22.2) |
| Its blend of the game's lists (median, p99) | 1.54, 2.74 ms | 1.68, 3.08 ms |
| Its VIF1 and VU1 run (median, p99) | 2.00, 3.29 ms | 1.97, 3.20 ms |
| In-between picture finished after its field's end (median, p99) | 6.3, 8.4 ms | 6.3, 8.3 ms |
| Flip to the refresh that shows it (median, p90) | 1.6, 8.3 ms | 1.6, 7.6 ms |
| Press to screen (PCSX2: 108 ms) | 69 ms at 60 fps (2026-12-09) | not measured: the tool could not take the keyboard focus unattended; nothing on the input path changed |

**The margin at 5 ms (the same day, two runs each):** gaps more than 2 ms off a field 12.7 and 13.2 a minute with 3 ms, 4.7
and 8.9 with 5; gaps longer than 1.5 fields 7 and 4, then 2 and 3; pictures 2.3 ms later.

The two runs are within their spread (repeated replays of the same build differ by about 2 gaps a minute): this
pass changed what the in-between pictures show on the destroyed Namek, not their timing; its blend costs about 0.1
to 0.3 ms more a picture. Method: [60 fps plan](plans/graphics/HIGH_FRAME_RATE_PLAN.md).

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
