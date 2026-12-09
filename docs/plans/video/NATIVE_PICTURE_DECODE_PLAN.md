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

**The picture call traced (2026-12-09, `BT2_IPU_TRACE`, `BT2_SOFDEC_DIFF`; both in the [tools guide](../../guides/TOOLS.md)):**

- **Atomic.** It runs on thread 7 and no other guest thread runs during it; no IPU command waited for input in the
  traced flips.
- **Per macroblock:** VDEC for the address increment (`0x30000000`), the type (`0x34000000`), the motion codes
  (`0x38000000`) with FDEC for their residual bits, FDEC for fixed fields; then fromIPU pointed at the scratchpad
  (`0x70001800` or `0x70003300`, alternating; 48 quadwords: the 384 16-bit values) and BDEC (`0x24......`). The
  bitstream helpers: 0x31A4B8 reads n bits through FDEC, caching 32 bits in the object at 0x848 and the count at
  0x84C; 0x31A338 waits for a result and refills the input through 0x3164C8; 0x31A6C8 waits while the IPU is busy.
- **Motion compensation:** 0x31A978 builds a toSPR DMA chain at 0x3A6D80 that copies the reference regions into the
  scratchpad (0x70000000, 0x70001B00); kernels chosen by function pointer in the macroblock's job record (two records,
  0x140 bytes apart at object 0x5A0) build a 16-bit prediction at 0x70003600: whole-pixel copies (0x31AAF8 luma,
  0x31AB70 chroma) and half-pixel averages rounded the standard MPEG way (`(a+b+1)>>1`, `(a+b+c+d+2)>>2`).
- **Output:** 0x31A8B8 (intra: clamp to 0..255 and pack) or 0x31A7C8 (inter: prediction plus residual, clamped and
  packed) writes the macroblock's 384 bytes (Y 256, Cb 64, Cr 64) to the picture buffer through the uncached alias, in
  column order (macroblock (x, y) at buffer + (x * 28 + y) * 384). The colour conversion later reads these buffers.
- **What a call changes** (12 pictures of the logos' film, I, P and B): the picture buffer (896 * 384 = 344,064
  bytes, all of it), the object's fields 0x1C4, 0x6C8 to 0x6D1 and 0x808 to 0x849, the stack below thread 7's
  stack pointer (dead), the IPU's registers (the command result, IPU_CTRL's picture type, the bit position, the top
  bits) and both IPU DMA channels' progress, 0 to 4,254 bytes of scratchpad leftovers, and caller-saved registers
  (v0's low word is 1; the rest hold the last kernels' values, dead to the caller by the MIPS calling convention).

**The design this gives.** A native 0x318FC8 that issues the same IPU commands to the port's `IpuDevice` (so the
IPU, its DMA channels and the residual buffers in the scratchpad stay exact by construction), does the motion
compensation and the add-and-clamp in C++, writes the picture buffer directly, and sets the object's fields as the
game does. In two stages: first the pictures exact (GS memory at every flip, the picture buffers), measured; then the
leftovers (the scratchpad's prediction and reference copies, the DMA chain at 0x3A6D80, the job records) exact, or
shown dead with evidence.

**The slice header and the bitstream fields (read 2026-12-09).** 0x31B888 finds the next start code (0x31A5A0 peeks
24 then 32 bits; a code outside the slice range 0x101 to 0x1AF ends the picture), reads the 5-bit quantiser scale into
object 0x1C4, skips the extra-information bytes (a 1 bit, then 8 bits, while it is 1), then the first macroblock's
address increment (0x31A058), and sets the row's macroblock address to (row - 1) * width + increment - 1. The object's
bitstream fields mirror the IPU: 0x848 the next 32 bits (an FDEC's result, or IPU_TOP after a VDEC), 0x84C the bits
of them still valid (32, or 32 - (IPU_BP & 31) after a VDEC while the input is short), 0x828 and 0x82C the last
command's kind, 0x12C a flag for an invalid code. The address increment takes VDEC's escapes (0x22 stuffing, 0x23
escape: +33) and checks a start code after it (0x31A5A0 with 11 bits, 15 at object 0x858).

**Built (2026-12-09): the whole picture natively (steps 2 and 4 together).** `runtime/ee/sofdec_picture.cpp` replaces
0x318FC8 through `registerNativeFunctions`, behind a hash of the picture subtree (0x317FC8 to 0x31BA28, 0x31C7F8 to
0x31C9E8) and the kernel tables (0x368228, 0x40 bytes). Each member stands for one guest function and has its effects
in the same order: the IPU's and the DMA channels' registers through `EeRuntime::ipuRead` and `ipuWrite` (a read of
IPU_TOP can pull input, so the order is kept), the object's fields, the row's locals in its own stack frame, the job
records, the toSPR chain at 0x3A6D80, the scratchpad prediction and the picture buffer. The 16 prediction kernels are
in C++ with the game's rounding, including its two quirks (the averaging kernels' upper lanes and chroma round by
sign; the four-tap averaging kernel rounds its first row with +2, the rest with +1). Guest code still runs for the
input refill (0x3164C8), the error reports, field pictures and dual-prime prediction (0x317FC8), and a kernel pointer
that is not one of the 16; neither film reaches the last three. It falls back to the generated function on thread 1,
with a watched quadword or without the IPU context. `BT2_NO_NATIVE_SOFDEC` keeps the generated one (for measuring).

**Checked:** `BT2_NATIVE_CHECK` (then `BT2_SOFDEC_CHECK`; `runtime/probe/native_check.cpp`) runs each picture
natively, restores the state and runs the generated function, then compares main RAM (but the 4 KB of dead stack
below the entry), the scratchpad, the IPU's and the DMA channels' registers and the GPRs: 0 differences in all 1,188
pictures of both films (Release, 3,500 flips with the default pad script). The replacement declares dead what the
MIPS calling convention leaves to the callee: the caller-saved GPRs but v0, v0's upper 64 bits, HI and LO (the
subtree's multiplies are not mirrored).

**Measured (step 3, Release, headless, 3,500 flips, `BT2_FIELD_LOG`):**

| | Generated | Native |
| --- | --- | --- |
| Game-thread time of the 1,188 film fields | 8.41 s | 5.97 s (-29%) |
| Average film field | 7.1 ms | 5.0 ms |
| Opening's first field (2,160 macroblocks) | 31.6 ms | 25.6 ms |
| Logos' first field (1,024 macroblocks) | 20.6 ms | 16.7 ms |
| One picture, in the check's own timing | 5.3 ms | 3.2 ms |

Less than the plan's estimate (3 times): a sampled profile of the opening film with the native decode gives the
native picture code 20% of the samples (`Decoder::at`, the address check of each guest access, 6%), the IPU's block
decode 19%, its colour conversion 8%, its device and input 8%, register and DMA access 6%, and the rest of the game
and the runtime around it about 30%. What is left to take: the per-access address checks (one span per buffer, the
picture buffer written in whole macroblocks), the register calls inside the wait loops, and the IPU's own decoding.

**The films' first fields under a field (2026-12-09, the user's request).** Each film's first field decodes
several pictures (the opening's 2,160 macroblocks) and still went over 16.7 ms. Its profile: half of it game code
outside the picture decode, chiefly the film library's byte-by-byte start-code scan (0x2DCFE8) and memcpy, which
fell back to generated code for its copies into RAM's uncached alias (244 copies of 2,018 bytes in that field). Done:

- memcpy's replacement takes the uncached alias (plain RAM here), with the alias's access counters; tests added.
- The start-code scan as host code (`runtime/ee/start_code_scan.cpp`): the same state machine, registers, stack
  stores and checkpoints, `memchr` to the next zero byte; main's thread keeps the generated function.
- The picture decoder reaches its object through one host pointer; reference rows read in place.
- The IPU's inverse DCT does its column pass four columns at a time in 32-bit lanes (the same integer arithmetic;
  a unit test compares it with the scalar passes on 20,000 random blocks).
- `BT2_NATIVE_CHECK=<file>:<address>[:<calls>[:<first flip>]]` checks any replacement against its generated function:
  the scan (5,000 calls) and memcpy (3,000 calls) exact, registers, HI and LO included.

| Release, headless, 3,500 flips | Generated | Native, first version | Now |
| --- | --- | --- | --- |
| Opening's first field | 31.6 ms | 25.6 ms | 15.9 to 16.2 ms |
| Logos' first field | 20.6 ms | 16.7 ms | 12.4 to 12.8 ms |
| Film fields over 16.7 ms | 2 | 2 | 0 |
| Slowest 1% of film fields | 8.9 ms | 6.1 ms | 5.6 ms |
| Game-thread time of the 1,188 film fields | 8.41 s | 5.97 s | 5.44 s |

**Still over a field: the menu video's first field.** The scripted fight's run (`tools/gate/pad-fight.txt`) plays
a third, smaller video in the menus (flips 4,325 to 4,404, about 255 macroblocks a field, 22,000 in all); its first
field takes 18.3 ms. Its profile leads with the IPU's coefficient decoding (11%, the bit reader 3% more): the lookup
tables and the bit ring are in place, so the next gain there is a bit reader that keeps a window across a block's
coefficients instead of three calls into `IpuInput` for each.

Next: step 5 (the films seen by the user in play); the menu video's first field.
