import struct
import sys
import unittest
from pathlib import Path

sys.path.insert(0, str(Path(__file__).parent))
import vif1_pieces as v  # noqa: E402


def f(x):
    return struct.unpack('<I', struct.pack('<f', x))[0]


def piece(x, mesh, program=None):
    """A piece as a fighter's list sends it (synthetic): an optional MPG, a 34-quadword constant block with two
    bones at (x, 0, 0), MSCALF, a 5-quadword header and 10 quadwords of vertices, MSCNT."""
    words = []
    if program is not None:
        words += [0x4A010000, program, program]
    words.append(0x6C220000)
    for q in range(34):
        r = q % 4
        for k in range(4):
            words.append(f((x if k == 0 else 1.0 if k == 3 else 0.0) if r == 3 else (1.0 if k == r else 0.0)) if q < 8 else f(2.0))
    words.append(0x15000000)
    words += [0x6C058000] + [0x1000 + w for w in range(20)]
    words += [0x6C0A8005] + [f(mesh * 100 + w) for w in range(40)]
    words.append(0x17000000)
    return words


def listing(*pieces):
    words = [0x01000101]
    for p in pieces:
        words += p
    return words


class PiecesTest(unittest.TestCase):
    def test_pieces_and_positions(self):
        ps = v.pieces(listing(piece(10, 1), piece(100, 2)))
        self.assertEqual(len(ps), 2)
        self.assertEqual(ps[0].pivots[0], [10.0, 0.0, 0.0])
        self.assertNotEqual(ps[0].signature, ps[1].signature)

    def test_swapped_order_pairs_by_signature(self):
        older = listing(piece(10, 1), piece(100, 2))
        newer = listing(piece(102, 2), piece(12, 1))
        r = v.compare(older, newer)
        self.assertEqual(r['by_signature'], {0: 1, 1: 0})
        self.assertEqual(r['crossed'], [0, 1])  # the alignment by codes takes the other piece
        self.assertEqual(r['pivot_moves'], [2.0, 2.0])

    def test_program_is_part_of_the_signature(self):
        older = listing(piece(10, 1, 7), piece(100, 1, 9))
        newer = listing(piece(102, 1, 9), piece(12, 1, 7))
        self.assertEqual(v.compare(older, newer)['by_signature'], {0: 1, 1: 0})

    def test_align_matches_a_shortest_edit_script(self):
        pairs = v.align([1, 2, 3, 4, 5, 6], [1, 3, 4, 7, 5, 6, 8])
        self.assertEqual(len(pairs), 5)
        self.assertEqual(pairs[1], (2, 1))
        self.assertEqual(pairs[3], (4, 4))
        self.assertIsNone(v.align([1, 2, 3, 4, 5, 6], [9] * 6, 3))


if __name__ == '__main__':
    unittest.main()
