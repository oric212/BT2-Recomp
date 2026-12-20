import sys, tempfile, unittest
from pathlib import Path
sys.path.insert(0, str(Path(__file__).parent))
import latency_report


class LatencyReportTest(unittest.TestCase):
    def test_join(self):
        with tempfile.TemporaryDirectory() as folder:
            log = Path(folder) / 'latency.csv'
            # Flip 1: flipped at 0, handed over at 10 ms, presented at 11 ms, shown at 20 ms. Flip 2 is held by 60 fps.
            # Flip 3 has a present the display never reported as shown.
            log.write_text('flip,1,0,10000,0\nflip,2,30000,40000,1\nflip,3,60000,70000,0\n', encoding='utf-8')
            Path(str(log) + '.presents').write_text('present,1,10100,11000\nshown,1,20000\npresent,2,70100,71000\n', encoding='utf-8')
            rows, delayed = latency_report.join(*latency_report.read(log))
            self.assertEqual(delayed, 1)
            self.assertEqual(rows[0], (10.0, 1.0, 9.0, 20.0))
            self.assertEqual(rows[1][:2], (10.0, 1.0))
            self.assertIsNone(rows[1][3])

    def test_cadence(self):
        with tempfile.TemporaryDirectory() as folder:
            log = Path(folder) / 'latency.csv'
            log.write_text('', encoding='utf-8')
            # A present whose GPU work ended after it counts from that end; a gap over 100 ms is left out.
            Path(str(log) + '.presents').write_text(
                'present,1,0,1000,500\npresent,2,0,17000,20000\npresent,3,0,37000,36000\npresent,4,0,200000,0\n', encoding='utf-8')
            _, presents, _ = latency_report.read(log)
            self.assertEqual(latency_report.cadence(presents), [19.0, 17.0])

    def test_fights(self):
        # In-between pictures (E) from 0 to 30 s, a 10 s break, a 5 s stretch (too short), main pictures (M) between.
        rows = [(t * 1000, 'E') for t in range(0, 30_001, 1000)] + [(40_000_000, 'E'), (45_000_000, 'E')]
        rows += [(500_000, 'M'), (35_000_000, 'M')]
        rows.sort()
        self.assertEqual(latency_report.fights(rows), [(0, 30_000_000)])
        self.assertEqual(latency_report.fight_gaps([(0, 'E'), (16_700, 'M'), (60_000, 'E'), (90_000, 'M')], 0, 60_000),
                         [(16_700, 0), (43_300, 16_700)])
        # The 10 s break is no pause (between fights); the 5 s break is, as a 6 s one.
        self.assertEqual(latency_report.pauses(rows), [(40_000_000, 45_000_000)])
        self.assertEqual(latency_report.pauses([(0, 'E'), (6_000_000, 'B'), (6_016_700, 'E')]), [(0, 6_000_000)])

    def test_off_field(self):
        self.assertAlmostEqual(latency_report.off_field(17_683), 1000, delta=1)
        self.assertAlmostEqual(latency_report.off_field(33_367), 0, delta=1)
        self.assertAlmostEqual(latency_report.off_field(25_000), 8317, delta=1)


if __name__ == '__main__':
    unittest.main()
