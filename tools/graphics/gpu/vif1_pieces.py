"""The pieces of a fight frame's VIF1 list, and how two frames' pieces pair (docs/plans/graphics/PER_PIECE_BLEND_PLAN.md).

A piece is a mesh's 34-quadword constant block (V4-32 unpack: two bone matrices at quadwords 0 to 7, their positions in
world space at 3 and 7, then pivots, light basis, projection and camera; quadwords 24 to 33 stale) and the mesh data
sent after it, up to the next constant block or the next code that is not mesh data; a block without mesh data after
it (the first of each fighter) is no piece. Its signature: the VU1 program in force (the data of the MPG uploads) and a
hash of all the mesh data (model space, the same every frame wherever the fighter stands). The runtime
(vu/vif1_blend.h, Vif1Piece) hashes a sample of it, which paired the same in the dumped fights.

Reads the lists BT2_LIST_DUMP and BT2_LIST_DUMP_FLIPS write (game-derived: they stay in work/; documents keep
numbers only).

    python tools/graphics/gpu/vif1_pieces.py <older.bin> <newer.bin> [--list]
"""
from __future__ import annotations

import argparse
import hashlib
import math
import struct
import sys
from dataclasses import dataclass, field
from pathlib import Path

CONSTANT_QUADWORDS = 34
MESH_CODES = {0x00, 0x02, 0x03, 0x10, 0x11, 0x13, 0x15, 0x17}  # NOP, OFFSET, BASE, FLUSH*, MSCALF, MSCNT


@dataclass
class Code:
    at: int        # word of the code
    cmd: int
    num: int
    imm: int
    data: int      # word of the data
    words: int     # data words


@dataclass
class Piece:
    index: int                 # in list order
    constant_at: int           # word of the constant block's data
    program: str               # hash of the VU1 program in force
    mesh: str                  # hash of the mesh data
    shape: tuple               # the mesh's codes and sizes (what place pairing sees)
    pivots: list = field(default_factory=list)   # the two bones' positions in world space (quadwords 3 and 7)

    @property
    def signature(self) -> tuple:
        return (self.program, self.mesh)


def walk(words) -> list[Code]:
    """Every VIF code of a list with its data, sized as vu/vif1_blend.cpp's walkVif1 sizes them."""
    out, i, wl, cl = [], 0, 1, 1
    while i < len(words):
        code = words[i]
        i += 1
        cmd, imm, num = (code >> 24) & 0x7F, code & 0xFFFF, (code >> 16) & 0xFF
        data = 0
        if cmd == 0x01:
            wl, cl = (imm >> 8) & 0xFF, imm & 0xFF
        elif cmd == 0x20:
            data = 1
        elif cmd in (0x30, 0x31):
            data = 4
        elif cmd == 0x4A:
            data = (num or 256) * 2
        elif cmd in (0x50, 0x51):
            data = (imm or 65536) * 4
        elif cmd >= 0x60:
            vn, vl, n = (cmd >> 2) & 3, cmd & 3, num or 256
            elements = n if wl <= cl else cl * (n // wl) + min(n % wl, cl)
            data = ((32 >> vl) * (vn + 1) * elements + 31) // 32
        elif cmd > 0x17:
            raise ValueError(f"VIF code {cmd:#x} at word {i - 1} has no known size")
        out.append(Code(i - 1, cmd, num, imm, i, data))
        i += data
    return out


def floats(words, at: int, count: int) -> list[float]:
    return list(struct.unpack(f"<{count}f", struct.pack(f"<{count}I", *words[at:at + count])))


def is_constant_block(c: Code) -> bool:
    return c.cmd == 0x6C and c.num == CONSTANT_QUADWORDS and (c.imm & 0x3FF) == 0


def pieces(words) -> list[Piece]:
    codes = walk(words)
    program: dict[int, bytes] = {}   # VU1 micro memory by load address (MPG uploads in force)
    out: list[Piece] = []
    k = 0
    while k < len(codes):
        c = codes[k]
        if c.cmd == 0x4A:
            program[c.imm] = struct.pack(f"<{c.words}I", *words[c.data:c.data + c.words])
        if not is_constant_block(c):
            k += 1
            continue
        mesh = hashlib.blake2b(digest_size=8)
        shape = []
        j = k + 1
        while j < len(codes) and not is_constant_block(codes[j]) and (codes[j].cmd in MESH_CODES or codes[j].cmd >= 0x60):
            m = codes[j]
            if m.cmd >= 0x60:
                shape.append((m.cmd, m.num, m.imm))
                # The mesh chunks' headers (5 quadwords) carry GIF tags and counts; the rest is model-space data.
                mesh.update(struct.pack("<I", words[m.at]))
                mesh.update(struct.pack(f"<{m.words}I", *words[m.data:m.data + m.words]))
            j += 1
        prog = hashlib.blake2b(b"".join(program[a] for a in sorted(program)), digest_size=6).hexdigest()
        pivots = [floats(words, c.data + q * 4, 3) for q in (3, 7)]
        if shape:
            out.append(Piece(len(out), c.data, prog, mesh.hexdigest(), tuple(shape), pivots))
        k = j
    return out


def align(a: list, b: list, max_edits: int = 4096) -> list[tuple[int, int]] | None:
    """The aligned index pairs of a shortest edit script (Myers), as vu/vif1_blend.cpp's alignSequences finds them;
    None beyond max_edits."""
    head = 0
    while head < len(a) and head < len(b) and a[head] == b[head]:
        head += 1
    tail = 0
    while tail < len(a) - head and tail < len(b) - head and a[-1 - tail] == b[-1 - tail]:
        tail += 1
    x0, y0 = a[head:len(a) - tail], b[head:len(b) - tail]
    n, m = len(x0), len(y0)
    pairs = [(i, i) for i in range(head)]
    if n or m:
        limit = min(max_edits, n + m)
        mid = limit + 1
        v = [0] * (2 * limit + 3)
        trace, found = [], -1
        for d in range(limit + 1):
            for k in range(-d, d + 1, 2):
                x = v[mid + k + 1] if k == -d or (k != d and v[mid + k - 1] < v[mid + k + 1]) else v[mid + k - 1] + 1
                y = x - k
                while x < n and y < m and x0[x] == y0[y]:
                    x += 1
                    y += 1
                v[mid + k] = x
                if x >= n and y >= m:
                    found = d
                    break
            trace.append(v[mid - d:mid + d + 1])
            if found >= 0:
                break
        if found < 0:
            return None
        middle, x, y = [], n, m
        for d in range(found, 0, -1):
            p = trace[d - 1]
            k = x - y
            down = k == -d or (k != d and p[k - 1 + d - 1] < p[k + 1 + d - 1])
            pk = k + 1 if down else k - 1
            px = p[pk + d - 1]
            py = px - pk
            sx = px if down else px + 1
            sy = sx - k
            while x > sx and y > sy:
                x -= 1
                y -= 1
                middle.append((x, y))
            x, y = px, py
        while x > 0 and y > 0:
            x -= 1
            y -= 1
            middle.append((x, y))
        pairs += [(i + head, j + head) for i, j in reversed(middle)]
    pairs += [(len(a) - tail + i, len(b) - tail + i) for i in range(tail)]
    return pairs


def place_pairs(older_words, newer_words, older: list[Piece], newer: list[Piece]) -> dict[int, int]:
    """Pieces paired as today's blend pairs them: the unpacks aligned by code and size (Myers), a newer piece's
    constant block taking the older piece whose constant block it is aligned with."""
    uo = [c for c in walk(older_words) if c.cmd >= 0x60]
    un = [c for c in walk(newer_words) if c.cmd >= 0x60]
    pairs = align([older_words[c.at] | c.words << 32 for c in uo], [newer_words[c.at] | c.words << 32 for c in un]) or []
    piece_o = {p.constant_at: p.index for p in older}
    piece_n = {p.constant_at: p.index for p in newer}
    return {piece_n[un[j].data]: piece_o[uo[i].data] for i, j in pairs if un[j].data in piece_n and uo[i].data in piece_o}



def signature_pairs(older: list[Piece], newer: list[Piece]) -> dict[int, int]:
    """Pieces paired by signature, in list order among equal signatures."""
    queue: dict[tuple, list[int]] = {}
    for p in older:
        queue.setdefault(p.signature, []).append(p.index)
    out = {}
    for p in newer:
        q = queue.get(p.signature)
        if q:
            out[p.index] = q.pop(0)
    return out


def distance(a, b) -> float:
    return math.sqrt(sum((x - y) ** 2 for x, y in zip(a, b)))


def compare(older_words, newer_words) -> dict:
    older, newer = pieces(older_words), pieces(newer_words)
    by_place, by_signature = place_pairs(older_words, newer_words, older, newer), signature_pairs(older, newer)
    crossed = [j for j, i in by_place.items() if older[i].signature != newer[j].signature]
    moved = []
    for j, i in by_signature.items():
        moved.append(max(distance(older[i].pivots[n], newer[j].pivots[n]) for n in range(2)))
    return {
        "older_pieces": len(older), "newer_pieces": len(newer),
        "programs": sorted({p.program for p in newer}),
        "paired_by_place": len(by_place), "paired_by_signature": len(by_signature),
        "place_agrees": sum(1 for j, i in by_place.items() if by_signature.get(j) == i),
        "crossed": crossed,  # paired by place with a piece of another signature
        "unpaired_by_signature": [p.index for p in newer if p.index not in by_signature],
        "pivot_moves": sorted(moved),
        "older": older, "newer": newer, "by_place": by_place, "by_signature": by_signature,
    }


def read_words(path: Path):
    data = path.read_bytes()
    return struct.unpack(f"<{len(data) // 4}I", data)


def main(argv=None) -> int:
    parser = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    parser.add_argument("older", type=Path)
    parser.add_argument("newer", type=Path)
    parser.add_argument("--list", action="store_true", help="print each newer piece and its partners")
    args = parser.parse_args(argv)
    r = compare(read_words(args.older), read_words(args.newer))
    older, newer = r["older"], r["newer"]
    print(f"pieces: older {r['older_pieces']}, newer {r['newer_pieces']}; programs in the newer list {len(r['programs'])}")
    print(f"paired by place {r['paired_by_place']}, by signature {r['paired_by_signature']}, the same partner {r['place_agrees']}")
    print(f"paired by place with another signature: {len(r['crossed'])}; without a partner by signature: {len(r['unpaired_by_signature'])}")
    moves = r["pivot_moves"]
    if moves:
        print(f"pivot moves of signature pairs: median {moves[len(moves) // 2]:.1f}, largest {moves[-5:]}")
    if args.list:
        for p in newer:
            i, s = r["by_place"].get(p.index), r["by_signature"].get(p.index)
            note = ""
            if i is not None and older[i].signature != p.signature:
                note = f" crossed: place partner {i} program {older[i].program} chunks {len(older[i].shape)}"
            move = max(distance(older[s].pivots[n], p.pivots[n]) for n in range(2)) if s is not None else None
            print(f"{p.index:4d} program {p.program} mesh {p.mesh} chunks {len(p.shape):3d} place {i} signature {s}"
                  + (f" moved {move:.1f}" if move is not None else "") + note)
    return 0


if __name__ == "__main__":
    sys.exit(main())
