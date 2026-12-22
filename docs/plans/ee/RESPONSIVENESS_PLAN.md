# Responsiveness and loading

The game should feel responsive and load fast (the user, 2026-10-27). Rates are the [performance plan](PERFORMANCE_PLAN.md)'s.

## Requirements

- **Nothing the game computes changes:** its state per field stays identical (the gate's hash). Only when a picture reaches the screen, and how
  long waits take on the wall clock, may change.
- **Even pictures:** less latency must not make them uneven, nor cost frame drops.
- **Choices that change the look are the user's,** with the measurement.

## Where it stands

All steps are done but run-ahead's last ones. **Next: finish [run-ahead](RUN_AHEAD_PLAN.md).** After it only the menu pauses are left, which
wait for the user's decision.

## Steps

| Step | What | State |
| --- | --- | --- |
| | **Input lag** | |
| 1 | Measure what the port adds (`BT2_LATENCY_LOG`, `tools/perf/latency_report.py`) | done |
| 2 | Pictures ahead of their deadline | done |
| 3 | Each picture shown when the game has drawn it ("Low input lag") | done, on by default |
| 4 | Fight pictures a game frame before their flip, at 30 and 60 fps | done |
| 5 | Run-ahead: another game frame less in fights | built, being finished ([plan](RUN_AHEAD_PLAN.md)) |
| | **Loading** | |
| 6 | Fast loading | done, on by default |
| 7 | Faster game code for the hitches at screen changes | done where it paid; the rest is the game's loading |
| 8 | Menu pauses when an entry changes | the user's decision |

## Where a button's delay goes

Without the port's early pictures a press in a fight first changes the picture 7 fields (about 117 ms) after the field that read it, 8 when it falls
on a frame's second field. Square acts on its release. All of it is the game's own: the motion starts a frame after the press, and each frame's list
is built in one frame, sent after the next flip and shown at the one after. The port reads the pad at the start of each field, right before the
game's code that reads it.

Press to screen in fights: PCSX2 108 ms; steps 3 and 4 brought the port to 69 ms at 60 fps and 77 at 30 (medians, `press_to_screen.py`). Run-ahead's
numbers come from another measure and do not compare with these: its plan has both sides.

## How the pictures go out

**Step 2, ahead of the deadline.** A picture ready early in its field was held to the field's end. Now it goes out at the same moment in every field:
when 99% of the last 120 pictures were ready, plus a margin (`FramePacer::waitToShow`, `host/usual_moment.h`); the deadline is waited for after it.
From flip to screen: window 27.2 to 17.0 ms, fullscreen 20.1 to 10.3 ms (medians). `BT2_PICTURE_AT_DEADLINE=1` holds as before. The single
slowest picture of the window is left out, and a moment far above its target falls quickly: a run's first picture (95 ms, its pipelines) had
held every picture of a fight's intro for 12 s.

**Step 3, Low input lag** (`host/early_picture.h`, `BT2_LOW_INPUT_LAG=1` for tool runs). The game draws the next picture right after a flip and
shows it at the following one. At the end of a field that flipped, that picture goes out before the deadline is waited for; the flip then presents
nothing, unless its registers are not the predicted ones or GS data came since. About 18.7 ms sooner. The frame's GPU work must be submitted
before the scanout (a green band around the Death Ball otherwise).

**Step 4, fight frames a game frame early.** At the end of the field in which a fight frame's list is sent, the main renderer has already drawn the
picture the game shows two flips later. It is scanned out then, with the registers of the flip after next, on the renderer's own GS thread (on the
game's thread the scanout waited for the list's packets and made late fields). The field is recognised by the pattern of the lists' starts
(`host/list_prediction.h`).

- **30 fps:** 76.7 ms press to screen against 104.3; 1,991 of 1,991 pictures equal to the one at their flip (`BT2_EARLY_CHECK`).
  `BT2_EARLY_FRAMES=0` turns it off.
- **60 fps:** the in-between picture is finished then (`InBetweenFrames::finishEarly`) and the frame's own follows a field later: 69.4 ms against
  111.1. `BT2_SIXTY_FPS_EARLY=0` turns it off.
- **Taken back:** a second renderer drawing the predicted list. At 60 fps its in-between picture equalled the frame's own, so the fight moved at 30
  ("felt really bad"). An in-between picture must be compared with **both** neighbours, not only blended all the way.

**The game's thread has a core of its own** with 6 cores or more (`reserveCoreForTheGame`, `host/thread_priority.h`; `BT2_GAME_CORE=off`): Windows put
the renderers' threads on it, and fight frames took 25 to 35 ms instead of 14.

**60 fps without a field of delay** is the default since the in-between pictures became cheap enough; `BT2_SIXTY_FPS_DELAY=1` restores the delay.

## Loading

- **Loading is the game's pacing:** the port answers disc reads at once; fades and loading screens are timed in fields as on the console.
- **Fast loading** (step 6, `host/loading_skip.h`, `BT2_FAST_LOADING=1`): silent fields that load and have no button held run without waiting for
  their deadlines, up to 30 fields after the last load. The gate's path took 102.0 s instead of 109.1, the game's state identical.
- **Hitches at screen changes** (step 7): the game loads a whole screen inside one field, 75,000 to 130,000 guest calls (a field's median is
  3,200). The gate path's four slow fields take 22, 25, 41 and 47 ms (21, 37, 60 and 70 at first) and are left so. Spreading the work would
  change the game's timing.
- **What made game code faster** (step 7): a dispatch cache (`ps2_runtime_dispatch.cpp`), a native memcpy (`ee/native_functions.cpp`, checked against
  a model of the guest function), inline main-RAM accesses (`ps2_runtime_macros.h`): 27% less game thread time on the gate's path. Left in the
  hitches: IPU decoding (about 22%), the loop guard (6%), the start-code scan `0x2DCFE8` (5%).

## Menu pauses when an entry changes (step 8)

Scrolling a menu and stopping drops its frame rate (the user, 2026-12-14). Every field keeps its deadline and pictures are even; the game itself does
not flip for 9 fields. It frees two IOP heap blocks, asks for sound, reads the disc twice (25 and 161 sectors, call `0x320148`) and decodes
(`0x2B24C8`), its loader stepping once a field. The port answers at once, so the 9 fields are the game's own steps; the original's length in PCSX2 is
not measured.

Both ways around it change something: running those fields free queues their sound (up to about 150 ms of lag after each pause), and fewer loader steps
change the game's timing. The user asked for a way without such a compromise: open.

## Verification

The gate (game state unchanged), press to screen and evenness before and after, `BT2_FIELD_LOG` for hitches and loading, and the user's feel in play.
