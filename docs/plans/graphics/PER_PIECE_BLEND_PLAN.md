# In-between pictures decided piece by piece

Written 2026-12-08 at the user's request ("plan it"), after the [60 fps plan](HIGH_FRAME_RATE_PLAN.md)'s step 4h.
Not started.

## Why

At 60 fps every fight frame should get an in-between picture. Today the decision is made for the whole picture:
if more than 9% of the changed pairs of the two frames' VIF1 lists carry no transform that could be blended
(`sameScene`, `vu/vif1_blend.h`), the frame gets none and its picture stays for two fields. One teleporting fighter
thus costs the whole screen a 30 fps moment. In the user's fight of 2026-12-08, 112 of 4,213 fight frames went
without an in-between picture that way (with 14 camera cuts and 8 lists that did not line up), and the user still
saw one tear with the limit at 9%.

The two faults pull against each other: a lower limit gives more hitches, a higher one more tears. The tear comes
from a single piece (a fighter's pieces paired with their afterimage, drawn another way, whose bones are then
blended between the two drawings), so the decision belongs to the piece.

## How the BT3 port does it (read for the approach only)

Tenkaichi3Decomp's port (`work/references/t3d/port/src/gs/gs_draw.c`, "in-between pictures") replays each frame's
draws with the vertex programs' matrices halfway, at the same one-field cost as here, and:

- **Pairs a piece by what it is:** a block is paired with the previous frame's block at the same place in the list
  when its signature matches: the vertex program and the first vertices of its mesh (model space, the same every
  frame), not its texture.
- **Judges a jump per piece, on the screen, with the camera taken out:** a piece whose pivot would land far from
  where the camera's move alone would have put it (most of the screen, more when the camera moves fast) is not
  blended: it is drawn as the newer frame has it. Its notes say a stricter limit took a fighter dashing close to the
  camera for a jump and made everything hitch; a short teleport is now blended as one picture halfway.
- **Drops the in-between picture only for a cut:** when the scenery in view says the camera itself jumped (most
  pieces that stand still went far, or the scenery moved by more than a third of the screen), or, with no scenery
  to ask, when nearly all fighter parts went far.
- Leaves what the game transforms itself (effects, HUD, 2D) as the newer frame has it, as here.

## What BT2's lists offer

- A fight frame's VIF1 list holds, per mesh, a constant block (a 34-quadword V4-32 unpack: two bone matrices,
  pivots, light basis, projection and camera; 24 quadwords written, the rest stale) followed by the mesh's data
  (model-space vertices, the same every frame) ([60 fps plan](HIGH_FRAME_RATE_PLAN.md), "The bones left at the newer
  pose").
- The two lists are lined up unpack by unpack by code (Myers, up to 4,096 edits); camera blocks are found and
  blended, rigid transforms are blended where the older frame has one at the same place, the game's own GS packets
  are blended by `vu/gs_packet_blend.cpp`.
- What makes a scene change: nearly all refused pairs carry no transform at all (stage and effect data whose order
  changes, auras), so the list-wide share measures the effects on screen more than the fighters.
- Repeatable cases in the CPU fight (`BT2_START_BATTLE=0,1,0`, no HD textures): flip 3,585 tears a fighter's arm when
  blended (a fighter appearing from its afterimage, 17% refused); flips 1,657, 2,017, 3,560 and 3,601 (5 to 9.7%)
  blend cleanly. `BT2_SCENE_CHANGE_DUMP` writes the lists of such frames; `BT2_SIXTY_FPS_SNAPSHOT` the pictures.

## Design

1. **Pieces.** Split each list into pieces: a constant block and the mesh data after it up to the next constant
   block. A piece's signature: the mesh data's hash (model space, so the same wherever the fighter stands) and the
   VU1 program it runs with. Whatever lies outside pieces (camera blocks, the game's GS packets, effects) is handled
   as today.
2. **Pairing.** Pair the newer frame's pieces with the older frame's by signature, in list order among equal
   signatures (as the BT3 port, by place among equals); a piece without a partner stays the newer frame's.
   An afterimage drawn with another program or other data has another signature and does not pair with the fighter.
3. **Jump per piece.** A paired piece is blended unless its pivot moved, with the camera's change taken out, by more
   than a limit measured on screen (start from the BT3 port's generous limits and measure); then its transforms stay
   the newer frame's. This replaces the bones' own 200-unit rule only where the measurements say so.
4. **Cut per picture.** Keep `cameraTurn`'s camera cut; add the BT3 port's rule that most still pieces in view going
   far is a cut; remove `sameScene`.
5. **Cost.** The lists are walked already; hashing each mesh's data once per frame (kept with the event as the
   walk is) and pairing by hash replaces part of Myers' work. Measure the in-between picture's time per step (the
   run's 60 fps line) before and after: it must stay within a field at the user's settings.

## Order of work

1. **Evidence:** from the CPU fight's dumps, list the pieces of flips 3,584 and 3,585 and find what makes the
   afterimage's pieces differ from the fighter's (program, data, size); confirm that signatures would keep them
   apart, and that flips 1,657 to 3,601 pair as today. Offline tool in `tools/graphics/` reading the dumps (numbers
   only in documents).
2. **Pieces and signatures** in `vu/vif1_blend.*` (or a focused new file), with unit tests: equal meshes pair in
   order, an afterimage-like piece (other program) does not, a moved piece keeps its place.
3. **Jump per piece and cut per picture**, with tests built from the measured limits.
4. **Checks:** the CPU fight's frames without an in-between picture by reason (49 today, 24 of them camera cuts)
   and its in-between pictures at the listed flips, by eye, against the main pictures; check mode (t = 1) still
   exact; the gate.
5. **The user's fight** with `BT2_UNPAIRED_LOG` and `BT2_SCENE_CHANGE_DUMP` (renamed for pieces as needed): fewer
   30 fps moments, and no tear. The user's look decides.

## Risks and open points

- A piece that blends between two different drawings is a tear; the signature must keep apart everything the game
  draws another way (afterimages, transformations, damage states). Step 1's evidence comes first.
- The constant block's layout is known for the fighters' meshes; the stage and other objects may use other blocks.
  Pieces whose layout is not known stay as today (paired by place, rigid transforms only).
- The user's one tear at 9% was not located; it may be another kind than the afterimage. The next fight of the user's
  should record the lists so it can be found.
