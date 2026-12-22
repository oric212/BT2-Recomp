# Run-ahead

In fights every press reaches the screen a game frame (33 ms) sooner. Part of the one setting "Low input lag" (`BT2_LOW_INPUT_LAG=1`);
`BT2_RUN_AHEAD=0` or `1` overrides it for comparisons. It is the last cut of the [responsiveness plan](RESPONSIVENESS_PLAN.md).

**Requirement** (the user): less input lag must not cost frame drops or slowdowns; every press gains; fights at least as smooth as v1.0, with
almost no uneven pictures at 60 fps and none at 30.

## Where it stands

Built, measured and through the gate at 30 and 60 fps. **Next: step 9, the user's play.**

## Steps

| Step | What | State |
| --- | --- | --- |
| 1 | Trace a fight frame: what is ready when | done |
| 2 | Draw each picture as soon as its list is built, at 30 and 60 fps | done |
| 3 | No late fields: keep the processor awake before the logic | done |
| 4 | One setting with "Low input lag" | done |
| 5 | Even pictures at 60 fps, better than v1.0 | done; how: [60 fps plan](../graphics/HIGH_FRAME_RATE_PLAN.md), "Late in-between pictures" |
| 6 | The last two uneven moments at 30 fps, the same in every run | done: below |
| 7 | Exactness with the final code: sound and pictures with the setting on and off, at 30 and 60 fps | done |
| 8 | The gate | done |
| 9 | The user's play | open |
| 10 | Linux: nothing known stands in the way | open |

## How it works

Code: `probe/run_ahead.*`. A fight frame, traced on the user's recorded fight (1,382 frames, all alike):

| Moment (median) | What |
| --- | --- |
| 0 ms | The fight's wait (`0x28C790`). |
| to 0.3 ms | Two fields end; after each the controllers are read. |
| 0.4 ms | The flip. |
| 1.0 ms | The display list the frame **before** built is sent. |
| then about 7 ms | The frame's logic, with those controller readings; it builds the next list. |

So at the wait the next picture's list is complete, a game frame before the game sends it, and nothing up to the list depends on what the player
does in the two fields. The port:

1. runs that prelude at once, its fields' sound kept and the controllers as last read;
2. shows the picture when its list is drawn (at 60 fps the in-between picture, then the frame's own a field later);
3. lets the two fields pass in the game's time: each is heard at its deadline, then the controllers are read and written into the blocks the
   prelude's fields wrote (`EeRuntime::writePadBlocks`);
4. runs the logic once, with what the game would have read.

Nothing is guessed, saved, put back or run twice, and both readings of a frame gain. It is off in fast forward, fast loading and online play.

**The processor's wake-up.** The logic starts right after a field in which the processor was nearly idle, and at first ran two to three times as
long in 8 to 39 fields a fight. The wait's last 10 ms are therefore spent awake instead of 6 (`FramePacer::run_ahead_wake`, only in fights with
run-ahead). A higher thread priority changed nothing.

**The last uneven moments at 30 fps** (step 6), each a longer gap and a shorter one after it:

- **Flip 2,351:** an effect drew ten HD textures for the first time, and the renderer's thread waited 4 ms for their files. The files drawn in earlier
  sessions are now loaded as the game starts (`HdTexturePack::rememberUsed`, `BT2_HD_USED`): none was late at its first draw (113 before), and the gap fell from
  41 to 44 ms to 37. Without HD textures it is 35. A session that meets a texture for the first time still waits.
- **Flip 2,218:** a camera cut; the game itself sends that frame's list late, with and without HD textures. Left.

## Measured (Release, the user's settings, windowed)

The user's first recorded fight, one number a run. Gaps over flips 1,960 to 5,250.

| What | v1.0 | Now |
| --- | --- | --- |
| Press to screen, 60 fps (mean of 11 presses; v1.0's calculated) | 78.8 ms | 50.7 ms |
| Press to screen, 30 fps | 61.6 ms | 31.0 ms |
| Presses that gained | | 22 of 22 |
| Late fight fields (over 1 ms), 60 fps, of 6,687 | 3, 4 | 0, 0, 0 |
| Late fight fields, 30 fps | 0 | 0, 0 |
| Gaps more than 2 ms off, 60 fps, of about 6,582 | 27, 22 | 2, 2 |
| Gaps more than 2 ms off, 30 fps, of 3,291 | 55 | 4 |

The seven recorded fights at 60 fps are in the [version comparison](../../reference/VERSION_COMPARISON.md): 16 uneven gaps where v1.0 had 29 and 58 (fights 1 to 3), and 3 late fields
of 35,988 in all.

- **Press to screen** runs from the field that reads the press to the first picture sent to the window that shows it: Start pressed on scripted
  fields, 6 on a frame's first reading and 5 on its last. v1.0's side is the frame that shows the press without run-ahead plus v1.0's median time
  from flip to picture. The controller's own delay and the panel are not in it.
- **Exactness** with the final code: the gate's scripted fight on the baseline's hash; the recorded fight to flip 3,300, setting on and off, at 30 and 60 fps:
  no differing sound sample, equal VU1 runs and instructions, 21 of 21 pictures identical.

## Ways not taken

| Way | Why not |
| --- | --- |
| Every frame run twice from a saved state (RetroArch's run-ahead), built 2026-12-22 | 43% of the fight's fields late; the user found v1.0 smoother. |
| A frame run again, undrawn, only when its input changed (RetroArch's preemptive frames; the BT3 port's "render skip"), built the same day | A press on a frame's last reading rarely gained; 12 late fields at 30 fps. |

Both repeated logic that was never part of the picture they showed. The state save they used stays for the rerun check
(`BT2_RERUN_CHECK=<flip>[:<count>]`, `ee/frame_save.*`, `probe/rerun_check.*`): a fight frame writes about 264 pages (1 MiB), a save takes
about 0.95 ms and a restore 1.2 ms, and 1,998 of 2,000 frames rerun byte-equal (the two others read GS memory back). It would also serve online
rollback ([online plan](../online/ONLINE_BATTLE_PLAN.md), step 4). Save states for players are not planned.
