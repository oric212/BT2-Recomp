# 60 fps battles

Fights shown at 60 pictures a second although the game steps 30 times (the user, 2026-10-20). The setting is on the Display page; `BT2_SIXTY_FPS=1` for
tool runs.

**Requirements** (the user):

- The fight stays exactly as at 30: the same speed, physics and results. 60 fps only adds pictures between the game's steps.
- It must work without changes to driver or monitor settings, also without variable refresh.
- Almost no uneven pictures; none late in a way that shows.

Input lag has its own plans: [responsiveness](../ee/RESPONSIVENESS_PLAN.md) and [run-ahead](../ee/RUN_AHEAD_PLAN.md).

## Where it stands

60 fps fights work and are smoother than v1.0: in the same stretch of the user's recorded fights, 16 uneven gaps against 29 and 58 ([versions compared](../../reference/VERSION_COMPARISON.md)). **Next: step 10,
the late pictures left,** then the open steps in order.

## Steps

| Step | What | State |
| --- | --- | --- |
| | **A right in-between picture** | |
| 1 | Study a fight frame's commands; draw one in-between picture offline | done |
| 2 | Draw them live on a second renderer | done |
| 3 | Fighters, camera and shadows halfway | done |
| 4 | Effects, sky and HUD halfway | done but for slivers of lava on the destroyed Namek |
| | **On time** | |
| 5 | Keep up with the game: own threads, drawn as the list comes, a rest in heavy stretches | done |
| 6 | Pairing and blending fast on heavy frames | done |
| 7 | No waits for GPU memory in a fight | done |
| 8 | Shown at a steady moment, timed by GPU completion | done |
| 9 | The picture due first drawn first on the graphics card | done |
| 10 | The late pictures left | **next** |
| | **On every display** | |
| 11 | Even without variable refresh | open: blend for the refresh shown |
| | **Cheaper, for weaker cards** | |
| 12 | Native outline, glow and effect chains | done |
| 13 | The in-between renderer reusing the main one's uploads and palettes | open |
| 14 | Native fights ([plan](NATIVE_FIGHT_RENDERING_PLAN.md)), only where a step cuts a measured cost | open |

## What is known

- **Where the 30 comes from:** the fight's loop (`0x102E80`, `0x102F30`) ends each frame in `0x2711E8`, whose wait `0x28C790` spins until Timer 1
  counted 400 lines, about 1.5 fields. Menus have no such wait.
- **The engine steps by a fixed amount.** With the wait lifted (`BT2_FIGHT_UNCAPPED=<flip>`) the fight runs at double speed with equal pictures.
  Half steps would change every movement's arithmetic, so results could differ: ruled out.
- **Other screens use the same frame end** (the story map, `0x24BE18`, `0x299608`, `0x2998D8`, DBZP's `0x3BC000` and `0x3BC5A8`), so a frame counts
  as a fight's only while a fight frame function runs (`EeRuntime::fight_step`).
- **The game's data:** a fight frame sends one VIF1 list (about 600,000 words) right after the flip before it. Between two frames its structure is
  nearly the same; vertex data does not change, only bone matrices, cameras and the packets the game builds itself.

## How it works

"Way 4" in the code: the in-between picture is the game's own command stream, drawn again with its transforms halfway
(`gs/gpu/in_between_frames.*`).

- **Two renderers.** The main one draws the game's frames and keeps its GPU state after each flip; a second one takes that state and runs the next
  frame's list, blended against the last frame's, on a copy of VIF1/VU1, as the list comes. It runs on the async compute queue; scanouts and
  window copies share the graphics queue. Each renderer has a GS thread of its own (`gs_render_thread.*`).
- **What moves halfway** (`vu/vif1_blend.*`): the bones' rigid transforms, each axis keeping its length; every copy of the camera; a shadow's
  light. The fighters' meshes pair by signature ([per-piece plan](PER_PIECE_BLEND_PLAN.md)). What has no partner stays the newer frame's.
- **The game's own GS packets** (`vu/gs_packet_blend.*`): below, "What the blend does with effects".
- **No in-between picture** across a camera cut, or where the lists are too different to pair. A cut repeats the frame before.
- **Too slow:** 3 waits in 8 flips rest the in-between pictures for 90 flips, a steady 30 (`in_between_pace.h`); 60 fps turns off for the run only
  when they rested on over half of the last 1,024 flips.
- **Checks:** `BT2_SIXTY_FPS=check` blends all the way, which must equal the main picture; an in-between picture must also differ from **both**
  neighbours. The game's state hash is the same with 60 fps on and off.

## Late in-between pictures (steps 6 to 10)

An in-between picture is presented when such pictures are usually ready: the 99th percentile of recent ones plus a margin (`host/usual_moment.h`).
The frame's own follows a field later. A late one shows as an uneven gap.

**Now:** over all seven recorded fights (10 minutes, one run) no gap between regular pictures is longer than 18.2 ms; two are more than 2 ms off: a camera cut, and
one too short. v1.0 had 29 and 58 in fights 1 to 3 ([all numbers](../../reference/VERSION_COMPARISON.md)). What brought it there:

| Cause | Fix |
| --- | --- |
| The finished in-between picture's scanout waited on the graphics queue behind the main renderer's whole picture, due a field later: up to 17 ms late | The main renderer's input is held until the in-between picture is copied to the window (`drawBeforeMain`, `GsRenderThread::hold`). The order changes no picture. |
| The usual moment rose at once when a picture came late, itself an uneven gap | It rises gently (`UsualMoment`, `Rise::Gentle`), half a millisecond a picture at most |
| The tail of ordinary pictures, 2 to 5.5 ms late | Margin 11 ms; 6 ms for run-ahead's pictures at 30 fps ("The margin", below) |
| A late picture pushed the next ones | The frame's picture keeps its planned moment, at least half a field after a late one |
| Pairing took 9 to 19 ms when a fighter was drawn a second time | Pieces without a partner align as one unit; a list inside the other pairs in one pass |
| A glow's 1,720 triangles tried against each other: 8 to 51 ms, 60 fps rested for 6 s | Positions read once, candidates taken outward from the triangle's place: 1.5 to 2.1 ms |
| HD files first drawn in a fight held the renderer up to 4 ms | Loaded ahead from what the game loads ([HD textures](HD_TEXTURES_PLAN.md), step 12) |
| The renderers' shared table of texture hashes was emptied at its limit: 5 ms at once | A table of a fixed size, one entry replaced at a time |
| Pipelines compiled in a fight's first frames | The benchmark's missing ones added to `pipeline_list.inc` (`BT2_PIPELINE_RECORD`) |

**Left (step 10):** one picture the graphics card finished 17 ms late (flip 4,311, 37.1 ms) in one run of eight, cause unknown. Hiding it would take
about 10 ms more input lag. Nothing else regular is over 18.2 ms.

**Camera cuts:** when the game sends a cut's list a field late, the new picture goes out when it is drawn, 33.5 ms after the one before; with the old picture
repeated first it took 50 (fight 3, flip 10,634). The rest is the game's own time, left as it is (the user).

**Slow pictures have no single cause.** In the slowest 2% the blend, VU1 and both GS threads take 1.3 to 1.5 times as long together, with about 15%
more GS data, in the heaviest passages, and mostly not in the same frames from run to run.

**Ruled out by measurement** (do not try again without new evidence): thread priorities of the in-between threads; threads sharing a core; a higher
queue priority for the in-between renderer; the card's clock and load; less shading (4x instead of 16x); a faster GS thread; the HUD; glow's GPU time;
fewer in-between pictures at fight starts.

### The margin

`BT2_EARLY_MARGIN_US` sets it. It is 11 ms. What a longer one leaves was computed from a seven-fight run at 7 ms (40,497 regular gaps), each picture's
lateness less the extra time:

| Margin | Longest regular gap | Over 18 ms | Over 19 ms |
| --- | --- | --- | --- |
| 7 ms | 22.3 ms | 18 | 12 |
| 9 ms | 20.3 ms | 7 | 5 |
| 11 ms | 19.3 ms | 4 | 1 |
| 13 ms | 19.3 ms | 4 | 1 |

What 11 ms left there was the moment's own steps, now half a millisecond at most. Measured with both: 18.2 ms, 3 over 18, none over 19. The price against
7 ms is 3.5 to 4.4 ms of input lag at 60 fps; run-ahead still gains about 24 on v1.0.

## Memory in fights (step 7)

### Memory grown mid-fight

A new 64 MB block of GPU memory took the driver 2 to 6 ms under the device's lock and stalled every thread. `gs/gpu/gpu_memory_reserve.*`
(`granite_memory_reserve.patch`) makes a fight's blocks ahead, at the load before it, on a thread of its own: the most of each kind used so far plus a
spare, about 4 GB at 16x with HD, returned 5 s after the fight. The user's aim: about 6 GB of video memory in use, more only where needed.
`BT2_GPU_MEMORY_RESERVE=0` turns it off.

### GPU memory calls without waits

Mapping a recycled block again took 19 to 21 ms under the same lock: the longest gap of nearly every fight. Blocks are now mapped once for
their life, and memory is freed after the lock is let go (`granite_memory_without_waits.patch`).

## GPU cost (steps 12 to 14)

### The GPU's load measured

The card is not full (`tools/perf/gpu_clock_log.py`, `BT2_GPU_BUSY`, `BT2_GPU_PASS_TIMES`). In fight 1 at 16x it works 44% of the time: overlays add the
graphics and compute queues and show about 90%. The clock stays high from a fight's first frame. Less GPU work therefore helps weaker cards, power and
heat, not this PC's stutters.

**Fight starts: the graphics card slow for a while.** On 2026-12-15 the card ran each fight's start at half clock, making fight 4's first frames 20 to
27 ms. It did not come back on 2026-12-20 and its cause is unknown. Then, neither light load, an idle compute thread (RT64's way) nor resting the
in-between pictures raised the clock; only near-full load did. Asking the driver (AMD's ADLX, NVIDIA's profiles) was not tried.

### The native passes' GPU cost

A main frame in fight 1 at 16x (flips 3,000 to 3,700) went from 9.9 ms to about 5.8; the in-between renderer draws nearly the same again.

- **Outline** (`ink-band`, `ink-edges`): sample counts fixed when compiled, 1.73 to 0.50 ms.
- **Glow:** shaded per 2 x 2 samples at 16x, 0.80 to 0.54 ms a call (the user: "looks fine").

### The effect chains native

The game's blur, bloom and depth-of-field chains cost through the renderer's binning and general shader, not their filtering.

- **`filtered-layers`** (`gs/gpu/native/filtered_layers.cpp`): a bilinear picture from a smaller buffer over most of the frame, at 4x and 16x, filtered
  per sample as the renderer does.
- **`screen-layers`** also takes 1:1 copies of super-sampled buffers.
- **Exact:** GS memory equal at every flip but 13 of the 3,040 checked, where the renderer's own result changes with where its render passes break
  (faint, a beam's light on the ground). With HD textures two runs of one build differ, so nothing exact can be said there.
- **Left to the renderer:** the small blur buffers (0.4 ms), the copy into the depth buffer's memory (0.17 ms), filtered layers at 2x and 8x.

### Next for a whole frame's GPU cost

Steps 13 and 14, in that order. The main renderer sends 1.95 MB of uploads and 52 palette updates (1.5 ms) a frame, and the in-between renderer repeats
them.

Not worth it alone: the GS thread in two stages (1 to 2 ms of input lag, no fewer late pictures).

## What the blend does with effects (steps 3 and 4)

The game builds effects, the sky, lava, dust and the HUD itself, in screen space, and their order changes between frames. In `vu/gs_packet_blend.*`:

- **Pairing:** first where a unit was on the screen, then where the older camera puts it (both frames' cameras are in the lists), then by its place on
  the texture, then by nearness within 128 pixels. A partner far beyond the usual distance for its kind is refused.
- **What stands still in the world** goes through the in-between camera, as the stage does. A mesh moves as one, by those of its units that have a say:
  not those without a partner or only clipped anew.
- **Cut polygons:** the game cuts polygons just outside the frame (x 541.69 and -29.75, y -26 and 473.94). A corner on such a line stays on it and
  joins nothing.
- **Colour** of textured, blended triangles goes halfway; a change of more than 64 of 128 is a flash and stays the newer frame's.
- **Debris and moved textures:** a colour found once in each frame pairs two pieces; a layer of 8 units and more pairs with one that differs only in
  its texture's address.
- **The HUD** (untextured or its texture in texels, all at one depth) does not go with the camera.
- **Shadows** (in `vif1_blend`): the light's camera goes halfway too, its turn and scale equal within a hundred-thousandth.

Lightning, arcs and speed lines are drawn anew each frame and stay the newer frame's.

**Open: the destroyed Namek (stage 15).** The bands of lava and the split fountains are fixed; thin slivers of lava can still show at the screen's left
edge in fast camera moves (players' report). Not yet seen by the user since the last fix. Reproduce with `BT2_START_BATTLE=0,1,15`, flips 700 to 920;
the benchmark's fights 2 and 4 are on that stage. To judge a picture, count its pixels unlike both neighbours.

**The bones left at the newer pose** (about 10%) need nothing: 95% are words the unpack reads past the constant block, which VU1 never uses.

## On the display (steps 8 and 11)

- **Presenting:** without waiting for the refresh, at the picture's time, the newest picture shown at the next refresh and no tearing
  (`granite_dxgi_no_tearing.patch`). "Variable refresh rate" allows tearing; `BT2_PRESENT_WAIT=1` waits for the refresh.
- **Timed by GPU completion:** the presenter waits for a picture's copy before presenting it, since a variable-refresh panel shows a picture when its
  GPU work is done. The present itself is prepared ahead (`granite_dxgi_prepared_present.patch`).
- **Fullscreen can be composed by Windows,** which drops about 30% of the pictures. On 2026-12-10 it did so with a minimal program too, so the cause is
  outside the port; AMD Software was open in every such run checked. Check the mode with PresentMon.

### Smooth on a 144 Hz display without VRR

Planned. 60 pictures on 144 refreshes are held 2 or 3 refreshes each in turn (13.9 and 20.8 ms), and each picture is blended for a time a
field apart, not for the refresh that shows it.

1. **Present at the display's refreshes.** Tried (`host/refresh_slots.h`, `BT2_REFRESH_SLOTS=1`) and left off: its grid does not match the compositor's
   deadlines, and under VRR it quantizes what should stay free.
2. **Blend for the refresh shown:** the in-between picture's weight is the time of its refresh between the two frames. The next step.
3. **As many pictures as the display shows evenly:** 72 a second at 144 Hz, at their own weights. Up to two more in-between pictures a frame, so only
   where the PC keeps up.

Check each with PresentMon and the user's eyes, at 60 and 30.

## Ways not taken

- **120 fps:** built and removed on 2026-12-14 ("visual artifacting"). What the blend does not move stood still for three pictures. If ever tried again:
  the nearer frame's data on each side of halfway first, and a renderer of its own for the later pictures.
- **Generated pictures** (optical flow, as FSR 3): guessed, smears the HUD and effects. Only a fallback for cards that cannot draw the frame twice.
- **Scaling each system of the engine by hand:** a long tail of things at double speed, and not the same fight.

## Measuring

The benchmark is the user's 7 recorded fights ([recipes](../../guides/RECIPES.md)). Two runs of one build differ by several gaps a minute, so compare two or
more alternating runs. `BT2_LATENCY_LOG` gives every present, `BT2_EARLY_TIMES_LOG` each in-between picture's parts, `BT2_UNPAIRED_LOG` the frames without
one. A frame without an in-between picture is shown twice and its gaps look even: read the counts too.
