# GS readback (local→host transfers)

The game reads a rectangle of GS memory back into EE memory. Part of the [implementation plan](../../project/IMPLEMENTATION_PLAN.md#next); the pixels come from the GS backends ([GPU rendering plan](GPU_RENDERING_PLAN.md)).

## Evidence (2026-10-13)

- **Where:** battle loading, after character and map selection. Main calls the GS library's store-image routine (`0x310D08`), reached through `0x27A4E8`. It was first seen as a stop at EE syscall `0x70` (GsGetIMR), which the kernel model did not answer.
- **The sequence the routine drives** (read from the disassembly of the game's own copy of the library, not from a capture):
  1. Wait until VIF1's DMA channel is idle (`D1_CHCR` bit 8).
  2. `GsGetIMR`, then `GsPutIMR(mask | 0x200)`: FINISH interrupts off. The routine keeps PutIMR's result and puts it back at the end, so PutIMR returns the previous mask.
  3. Write 2 to `GS_CSR` (clear the FINISH event), then send a 7-quadword packet through VIF1 in normal DMA mode (`D1_QWC` 7, `D1_MADR`, `D1_CHCR` `0x101`). The packet holds VIF codes (among them MSKPATH3 and DIRECT) and a GIF packet with BITBLTBUF, TRXPOS, TRXREG, FINISH and TRXDIR = 1.
  4. Wait for the channel, then for `GS_CSR` bit 1 (FINISH).
  5. `VIF1_STAT` = `0x800000` (FDR: the FIFO runs from the GS to the EE) and `GS_BUSDIR` = 1.
  6. Take the pixels: whole 8-quadword groups by a VIF1 DMA to memory (`D1_CHCR` `0x100`), the rest quadword by quadword from the VIF1 FIFO (`0x10005000`) whenever `VIF1_STAT`'s FQC field is nonzero. If the size is not a whole number of quadwords the routine first rounds the height in TRXREG up, so the transfer always ends on a quadword; the extra quadwords are read and dropped.
  7. `VIF1_STAT` = 0, `GS_BUSDIR` = 0, `GsPutIMR(previous)`, clear FINISH again, and write one quadword of VIF codes to the FIFO (MSKPATH3 off).

## Design

- **GS model (`GsCommandSink`):** TRXDIR = 1 records the source rectangle as the pending download; each FINISH write counts one FINISH event. `readDownload` hands out the transfer's bytes in order. The CPU model reads PSMCT32 and PSMCT24 buffers from its own VRAM and refuses other formats by name; with the GPU renderer drawing it only tracks the position.
- **GPU renderer:** paraLLEl-GS performs the local→host transfer itself when it sees TRXDIR = 1; `GpuGsBackend::readFifo` returns its data (`read_transfer_fifo`). In GPU-only mode the probe connects it as the runtime's `gs_download_source`.
- **EE side (`runtime/ee/ee_gs_readback.cpp`):** the registers of the sequence, valid in the frame phase on main:
  - `D1_MADR`, and `D1_CHCR` `0x101` (VIF codes from memory, checked as a whole before they run) and `0x100` (download data to memory);
  - `VIF1_STAT` writes (FDR only) and reads (FDR, FQC = quadwords left, at most 16);
  - `GS_CSR` bit 1: set by a FINISH write, cleared by writing 2; `GS_BUSDIR`;
  - VIF1 FIFO reads (download data) and writes (VIF codes);
  - syscalls `0x70` and `0x71` (the GS interrupt mask).
- **VIF1:** MSKPATH3 sets a register bit. Transfers complete synchronously, so nothing is ever in flight on PATH3; a GIF channel start while the bit is set is refused instead of being queued.
- **Time:** every step completes at once. The status reads of the routine's wait loops see the finished state on their first read.

## Verification

- Unit tests: the sink's download (size, order, format refusal, FINISH count), the VIF1 MSKPATH3 bit, and the EE sequence end to end against a seeded CPU VRAM.
- Still open: a PCSX2 capture of the destination buffer after the routine returns, to compare the pixels the GPU renderer returns with the original.

## Deferred readbacks (2026-12-15)

**State: built in the working tree, not committed** until a replay shows it helps (the handoff).

**Why.** The user's recorded 60 fps fights (`work/perf/bench60-20261215-115121/`) showed their worst late fields 1 to
3 s into each fight (4 to 8 ms late live; 88 to 154 ms in the headless replay, same flips). Sampled and traced: the game
thread waited in the GS thread's drain, the GS thread in paraLLEl-GS's `wait_timeline` at `init_transfer` of a
local->host transfer, i.e. for every GPU submission before it. The game reads the displayed frame back 2 to 4 times
in each fight's first seconds: `0x281360` -> `0x27AB98` (when the request byte at `+0x54` is 1 and the setting at
`0x4D8 & 3` is on) -> `0x27A970`, which reads both 512x224 PSMCT24 field halves of the front buffer (0 or 0xE00, and
+0x700) through the store-image routine (`0x27A448`, `0x310D08`) into a packet in EE memory; that packet uploads the
copy to 0x1C00 and 0x2300 only after the next flip, for a fading whole-screen effect (`0x27A740`). 19 of the session's
slow fight fields were these reads.

**What.** The bytes are not needed until the next frame, so the read no longer waits:
- paraLLEl-GS (`parallel_gs_deferred_readbacks.patch`, `Hacks::deferred_readbacks`, main renderer only): at TRXDIR =
  1 it submits the pending work with the source's write-back and a GPU copy of single-rate GS memory into a staging
  buffer of its own, in queue order, and returns; `take_deferred_readback` later waits for that copy and swizzles the
  rectangle out. Host writes into its host copy (CPU-forwarded uploads, `map_vram_write`) wait for pending copies.
- EE side (`ee/gs_downloads_later.*`): the DMA to memory notes where each part goes; the parts are written when
  settled: at the start of the next field (after the pacer's wait, so in a 30 Hz fight the idle field's slack absorbs
  any wait), before a VIF1 or GIF DMA whose source holds a pending part, before scratchpad, IPU and SIF DMA, at a FIFO
  read, before a state hash, and before the run's memory dump. `BT2_SYNC_READBACKS=1` reads synchronously as before.

**Checked: exact; not yet shown to help.** Unit tests (`gs-downloads-later`). Replay to flip 6420 (fight 1 and
fight 2's start, 18 readbacks): the guest-memory hash of all 10,657 fields and the 6.2 MB of readback bytes identical to
the synchronous run. Timing is open: in the replays (headless paced and silent windowed) the graphics card ran far
behind the user's live session (windowed: 54 pictures over a field, the slowest 129 ms, against 23 and 33 ms live), so
the deferred wait still landed in the next field (headless paced: 45 late fight fields against 35 synchronous; windowed:
fight 1's readbacks no longer late, fight 2's last one 42.9 ms late). Next: a replay whose graphics timing matches the
live session ([implementation plan](../../project/IMPLEMENTATION_PLAN.md#next), item 1), then the comparison again; without a gain, `BT2_SYNC_READBACKS` behaviour goes back as the default.

**Limit.** EE code reading a pending part before it settles would see the old bytes; BT2's routine only builds the
packet. The state-hash comparison above would show any such read in the replayed stretch.

## Stop conditions

A download format the CPU model does not read (when it draws), a scratchpad destination, a FIFO read without data, a `VIF1_STAT` or `GS_BUSDIR` value outside the sequence, or a GIF channel start while PATH3 is masked stops at a checked boundary.
