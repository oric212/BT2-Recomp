# Films: Sofdec's picture decode as native code

Asked by the user on 2026-12-09: make the film library's (CRI Sofdec's) decoding native, to see how much faster the
films get. It follows the [robustness and speed plan](../launcher/ROBUSTNESS_AND_SPEED_PLAN.md) (D4: the films'
remaining drops are each film's first field, 31 ms for two pictures) and the way Tenkaichi3Decomp's port plays BT3's
films (a whole picture per library call, decoded natively; that plan's D4 section). Today the game's own Sofdec
library drives the port's native IPU ([IPU plan](IPU_PLAN.md), [Sofdec plan](SOFDEC_PLAN.md)).

## What was measured (2026-12-09)

Headless Release run, the default pad script, 3,500 flips (`BT2_FIELD_LOG`): two films, the logos' (flips 653 to 953)
and the opening (from flip 1,407); 1,188 film fields, 836,300 macroblocks, 8.79 s of the game thread's work: about
10.5 us a macroblock. The heaviest film fields: 31.9 ms (field 2,211, the opening's first, 2,160 macroblocks), 22.3
and 20.3 ms; a usual film field about 7.5 ms; a field outside films about 0.65 ms.

**Where a film's time goes** (`BT2_SAMPLE_PROFILE`, flips 1,407 to 2,400, 110,692 samples):

| Part | Share |
| --- | --- |
| The IPU decoder's own arithmetic (coefficients, IDCT, colour conversion, bit reader) | 20.8% |
| Game code | 31.3% (23.5% in the Sofdec picture functions, 0x317000 to 0x31C000) |
| The runtime around it: calls, checkpoints, the scratchpad, register and DMA accesses | 48.0% |

**The boundary.** `BT2_FIELD_CALLS` at a film field (2,300, about 900 macroblocks): 0x318FC8 is called once a field
(from 0x316774) and calls 0x319208 28 times, once per row of macroblocks (448 / 16); below them, per macroblock or
per block, 0x31A6C8 (6,903 calls), 0x31A338 (5,423), 0x3382B8 and 0x338268 (1,435 each), 0x318920 (1,095), 0x319960
and 0x319538 (1,007), 0x318DA8, 0x3186D0 (896), and the motion-compensation helpers called from 0x318DA8
(0x31AB70, 0x31AAF8, 0x31A8B8, 0x31A7C8 and others). So **0x318FC8 decodes one picture**: the counterpart of the
library call BT3's port replaced. Names stay neutral.

**Its contract as far as read:** one argument, the decoder's object (`a0`; fields at 0x13C, 0x140, 0x184, 0x820,
0x824, 0x848, 0x84C, 0x868, 0x878 read or written at this level). It calls 0x319208 with the picture's macroblock
count (halved for a field picture) until it returns other than 1; then it waits for the toIPU and fromIPU channels
(0x1000B420, 0x1000B400, 0x1000B020) and the IPU (IPU_CTRL bit 14), reads IPU_BP and IPU_TOP into the object, calls
0x317C40, 0x317CE0 or 0x3164C8 by case, waits on D_STAT's channel 4 bit, then calls 0x318DA8 and 0x317DA8, and
returns 1 or 0.

**What a native version could give.** It keeps the decoder's arithmetic and adds a native motion compensation; the
game code inside the picture and the runtime's work around it go. Estimate: film fields about 3 times shorter (7.5 to
about 2.5 ms), the opening's first field from 31.9 to about 10 ms, under a field. To be measured, not promised.

## What makes it hard

- **P and B pictures.** Unlike BT3's films (intra only), BT2's have P and B pictures; Sofdec does their motion
  compensation in game code (MMI). The native version must give the same bytes (the rounding of half-pixel averages).
- **The IPU and its channels stay the game's.** The game reads the IPU's bit position, its status and both DMA
  channels after the picture, and the next picture continues from them. The native version drives the port's
  `IpuDevice` itself (the same commands, in the same order), so the device's state stays exact by construction.
- **Input that runs out.** The bitstream comes through the toIPU ring as the game's demultiplexer fills it. When a
  picture's input is not all there, the game code waits; the native version must then run the generated function
  (or stop where it is and hand over, which is harder). Decided by evidence in step 1.
- **Timing.** The runtime counts the main thread's calls toward a busy field's VBLANK (`main_calls_per_field`); the
  film decoder runs on its own thread (7), so fewer calls there should move nothing. Checked, not assumed (step 3).
- **Exactness to check:** GS memory at every flip, the game's RAM at the end (the stack's dead area below the
  decoder thread's stack pointer may differ: compared apart), the IPU's and the DMA channels' registers after each
  picture, and the gate's 31 comparisons, which run through the films.

## Steps

1. **The picture's evidence.** A trace for one 0x318FC8 call (a diagnostic switch): the IPU commands in order with
   their results, the toIPU and fromIPU transfers, the memory written (ranges), the object's fields read and written,
   the thread, and whether the call ever waits or yields. For an I, a P and a B picture. Then read 0x319208 and its
   callees for the macroblock layer: the commands per macroblock, where the decoded blocks go, how motion
   compensation reads the reference pictures and writes the result, and how the colour conversion's output reaches
   the frame.
2. **A native macroblock row (0x319208)** behind `registerNativeFunctions` (`runtime/ee/native_functions.cpp`, a file
   of its own for Sofdec), with the code hash check and the generated function as the fallback. A row is the smallest
   unit whose contract is clear (count in, status out) and already removes most per-call work. Test: GS memory at every
   flip and the RAM at the end equal to the generated code's over both films; a unit test of the motion compensation's
   rounding against the MPEG-2 rule.
3. **Measure** the films' fields again (`BT2_FIELD_LOG`, headless and in a window): the gain from the row alone.
4. **The whole picture (0x318FC8)** if step 3 shows enough left around the rows: the waits and the end of the picture
   natively.
5. **The gate,** the films seen by the user in play.

## Status

**Step 1 begun (2026-12-09): the row function read.** 0x319208 (object, macroblock count) decodes one slice:

- 0x31B888 reads the slice header (the row and the first macroblock, into its stack frame); a failure ends the call.
- Then per macroblock, until the count is reached or a start code follows: 0x31A6C8 (called before each step; the
  most frequent call, about 7.7 a macroblock: by its callers the IPU's wait and command issue, to be confirmed),
  the same channel and IPU checks as the picture function (an IPU error ends the slice through 0x317C40 or 0x317CE0
  with status 2 or 4), 0x31A5A0 (object, 23): a start code next (23 zero bits) ends the slice with status 3;
  0x31A058: the macroblock address increment; 0x319B00: the macroblock's header (type, quantiser, motion vectors,
  into the frame); 0x31A708: the motion vectors' predictions; 0x3186D0: the macroblock's block decode started on the
  IPU (through 0x317FC8, 0x318920, 0x31A978, 0x3382B8 and 0x338268); then 0x318DA8 (object, buffer) finishes the
  previous macroblock (motion compensation through 0x31AB70, 0x31AAF8, 0x31A8B8, 0x31A7C8 and the others, and its
  output), the object's field 0x820 switching between two buffers. So the IPU decodes one macroblock while the game
  finishes the one before.
- Returns 1 (row done, more to come), 2 or 4 (errors), 3 (a start code: the picture's end or the next slice).

**Next in step 1:** the trace of one picture call (the IPU commands with their results, the fromIPU destinations, the
memory written, the thread and any wait), and the reading of 0x3186D0's and 0x318DA8's subtrees: where the decoded
blocks land, how motion compensation reads the reference pictures, and how the result becomes the colour-converted
frame. Nothing is built yet.
