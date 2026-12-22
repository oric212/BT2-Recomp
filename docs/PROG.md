# Progress

*Dragon Ball Z: Budokai Tenkaichi 2* (USA, SLUS-21441) as a native Windows program: the game's own code compiled to
C++, on a small layer that answers for the PS2. Not an emulator. How and why: the
[implementation plan](project/IMPLEMENTATION_PLAN.md).

**In one line:** the whole game plays and matches the original where it was compared. The work now is how it feels:
even 60 fps fights, then quicker buttons.

- **Release:** [v1.0](https://github.com/oric212/BT2-Recomp/releases/tag/v1.0), 2026-12-21 ([notes](guides/release/RELEASE_NOTES_v1.0.md)), for Windows and Linux.
- **Working on:** ["Next"](project/IMPLEMENTATION_PLAN.md#next); open work and the last gate: the [handoff](progress/ACTIVE_PASS.md).

## What works

**Compared:** against the original in PCSX2, or byte for byte with what it writes. **Played:** by the user, on several
PCs, not compared. Details: [validation record](progress/VALIDATION.md).

| Part | Checked | Notes |
| --- | --- | --- |
| Startup, controller and card checks | compared | Same state as PCSX2 at the key moments. |
| Films | compared | Both films, with sound. |
| Title and menus | compared | Main menu, Dueling menu and character selection identical; every mode played. |
| Versus battles | compared | Frame for frame as in PCSX2; all 130 fighters and 16 stages run. |
| Story mode | played | All 200 parts and 73 towns run; partly played through. |
| Sound | played | Mixed as the game's own driver mixes; judged by listening. |
| Saves | compared | Byte for byte the original's. |
| Enhancements | played | HD textures, super-sampling to 16x, widescreen, 60 fps fights, edge smoothing, fast loading, quick start. |
| Linux | compared | The scripted fight's hash equals Windows'; seen only on a software graphics driver, no sound or controllers yet ([plan](plans/linux/LINUX_PORT_PLAN.md)). |
| Online battles | played | Two PCs in different homes, joined by a code. |

All 11,139 functions of the main program and the 494 of `DBZP.BIN` are compiled to native code.

## Recent changes

Since v1.0, not released:

| Date | Change |
| --- | --- |
| 2026-12-22 | "Low input lag" shows every fight picture a game frame sooner: about 30 ms less from press to screen, at 30 and 60 fps. |
| 2026-12-22 | More even fights: at 60 fps no regular gap over 18.2 ms in ten minutes; at 30 fps 4 uneven gaps where v1.0 had 55. |
| 2026-12-22 | HD textures: background trees are solid (hollow outlines on Namek), foliage is fuller. |
| 2026-12-22 | HD textures are loaded while the game loads a fight, so it neither waits for them nor shows the original first. |

In v1.0, since v0.6:

| Date | Change |
| --- | --- |
| 2026-12-21 | Fighters' shadows with smooth, sharp edges at 2x and above, and steady at 60 fps in every picture of a dash. |
| 2026-12-21 | HD textures: the fight HUD's bars and digits are HD on Planet Namek too. |
| 2026-12-21 | Super Saiyan 2 Goku's English win lines fit the opponent again: a fault of the original disc. |
| 2026-12-21 | 60 fps: fighters' shadows move evenly and no longer jitter in a dash; the HUD's ki gauge fills without flickering. |
| 2026-12-21 | HD textures: the black border around text is wider again, and as wide on every side. |
| 2026-12-21 | 60 fps: glows brighten and fade evenly, debris flies evenly, and a super attack's flash no longer goes out for one picture. |
| 2026-12-21 | 60 fps: no more 6 seconds at 30 fps after a super attack; four fifths fewer late in-between pictures in replays. |
| 2026-12-21 | 60 fps: the destroyed Namek's lava fountains, ground and sky no longer jump. |
| 2026-12-21 | Smoke and dust without flat cuts at the ground, with finer detail. |
| 2026-12-21 | HD textures: Kaio-ken's red body as in the original; clean outlines on text. |
| 2026-12-21 | The fight HUD in widescreen at the screen's edges. |
| 2026-12-21 | Less GPU work for outlines, glow, depth of field and bloom. |
| 2026-12-15 | The longest stutter of nearly every fight is gone. |

Everything, with its measurements: [December](progress/2026-12.md), [November](progress/2026-11.md),
[October](progress/2026-10.md).

## Known problems

- **Late pictures now and then in 60 fps fights:** 7 to 14 uneven gaps a minute in v1.0, 0.2 in the code after it.
- **Screens without variable refresh:** on a 144 Hz screen the 60 pictures a second are held 2 or 3 refreshes each.
- **Weaker graphics cards:** 60 fps fights draw every frame's uploads and palettes twice.
- **The destroyed Namek at 60 fps:** thin slivers of lava at the screen's edge may remain in fast camera moves.
- **Fighters look blurry from far away:** the game draws them small; more than 16x would help.
- **Widescreen:** a guard break's glow is a third too large.
- **Online:** "Press O to recover" sometimes does not appear; no fault found yet.
- **Seen once:** base Goku stretched for a moment as he kicked.

## Numbers

Core i9-10900K, Radeon RX 9070 XT, Release build, every enhancement on (16x, HD textures, widescreen, 60 fps, light depth
of field, edge smoothing, Low input lag). More: [performance findings](reference/PERFORMANCE_FINDINGS.md).

**Dropped frames, late frames and input lag, by version:** [versions compared](reference/VERSION_COMPARISON.md).

| Everything on, fight 1 to flip 2,900, 60 fps | In use |
| --- | --- |
| Video memory | 5.4 GB (1.0 with the original picture at 30 fps) |
| Memory | 1.5 GB (0.6) |
| Processor | 1.5 cores (1.1) |
| Main renderer's GPU time a fight picture, v0.6 / v1.0, mean | 10.15 / 6.24 ms |

## How the port stands in for the PS2

| PS2 part | Checked | How |
| --- | --- | --- |
| EE CPU and kernel | played | Every function compiled to native code; threads, semaphores and interrupts native. |
| IOP services | compared | No IOP code runs: disc, file, pad, memory card, sound and CRI requests are answered on the PC ([plan](plans/iop/NATIVE_SERVICES_PLAN.md)). |
| GS and display | played | Drawn on the GPU by paraLLEl-GS; the outline, glow and depth of field have native passes ([plan](plans/graphics/HYBRID_RENDERING_PLAN.md)). |
| GIF, VIF, VU1 | compared | VU1 programs native; VU1 memory equals PCSX2's in fight frames, checked by the gate. |
| IPU and video | compared | Films decoded with PCSX2's arithmetic; Sofdec's picture decoding native. |
| Sound | played | ADX streams mixed as the game's CRI driver does; a native player for effects ([plan](plans/sound/SOUND_OUTPUT_PLAN.md)). |
| Input | played | Keyboard, XInput, DualSense, DualShock 4 and other HID pads. |
| Memory card | compared | A folder per card ([plan](plans/memory-card/MEMORY_CARD_PLAN.md)). |
| Disc and files | compared | Read from the user's image; the archive table and `DBZP.BIN` load byte for byte. |

**The comparison with PCSX2** (closed 2026-11-16): from the same state both run the same code and the results are compared
byte for byte. The fight's logic (300 frames and a whole battle), VU1 memory, textures, a fight's loaded data, the first menus and
every service answer up to the title demo are identical, or the difference is explained
([record](plans/validation/PCSX2_COMPARISON_PLAN.md)).

---

[Handoff](progress/ACTIVE_PASS.md) · [Validation record](progress/VALIDATION.md) · [Reference architecture](reference/REFERENCE_ARCHITECTURE.md) · [Runtime layout](guides/RUNTIME_LAYOUT.md) · [Recipes](guides/RECIPES.md) · [Tools](guides/TOOLS.md)
