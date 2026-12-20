"""The latency the port adds between the game's flip and the display (docs/plans/ee/RESPONSIVENESS_PLAN.md step 1).

    python tools/perf/latency_report.py <BT2_LATENCY_LOG path>

Reads <path> (the game's thread: each shown flip, when it was flipped and handed to the window) and
<path>.presents (the presenter: each present's DXGI count, when it was handed over, presented and its copy
done on the GPU, and the presents the display showed with their refresh's time). A flip is joined to the first present handed over
after it, and that present to its display time when DXGI reported it as shown (DXGI names the last present
shown, so some presents have no time). Prints, in milliseconds, the median, 90th percentile and maximum of:
the pacer's hold (flip to handover), the presenter (handover to present), the display (present to the
refresh that showed it), and the whole (flip to that refresh). Flips 60 fps holds a field are counted apart.
Then the cadence: the intervals between pictures as a variable refresh display shows them (each present, or
its GPU work's end if later) and how many are within 1 and 2 ms of a field.

    python tools/perf/latency_report.py <path> --fights

Instead, each fight of a 60 fps session apart (a stretch of in-between pictures, kind B or E, with no break over 3 s,
at least 20 s long): the gaps between its pictures as presented, how many are within 1 ms of a field, more than
2 ms off, and longer than 1.5 fields, and the longest gaps with the flip before them. Then the pauses: breaks of in-between
pictures of 3 s to under 10 s between two stretches (60 fps resting after slow in-between pictures; such a pause splits
a fight in two, and a frame without an in-between picture is shown twice, so the gaps do not show it).
"""
import argparse, bisect, statistics
from pathlib import Path


def read(path):
    flips, presents, shown = [], [], {}
    for line in Path(path).read_text(encoding='utf-8').splitlines():
        kind, *values = line.split(',')
        if kind == 'flip':
            flip, flipped, handed, delayed = map(int, values)
            flips.append((flip, flipped, handed, bool(delayed)))
    for line in Path(str(path) + '.presents').read_text(encoding='utf-8').splitlines():
        kind, *values = line.split(',')
        if kind == 'present':
            count, queued, presented, *done = map(int, values)
            presents.append((queued, count, presented, max(presented, done[0]) if done else presented))
        elif kind == 'shown':
            count, at = map(int, values)
            shown.setdefault(count, at)
    presents.sort()
    return flips, presents, shown


def join(flips, presents, shown):
    """Per flip shown without the 60 fps hold: (hold, presenter, display, whole) in ms; None where unknown."""
    queued = [p[0] for p in presents]
    rows, delayed = [], 0
    for flip, flipped, handed, held in flips:
        if held:
            delayed += 1
            continue
        i = bisect.bisect_left(queued, handed)
        if i == len(presents) or presents[i][0] - handed > 5000:
            continue
        _, count, presented, _ = presents[i]
        at = shown.get(count)
        ms = lambda a, b: (b - a) / 1000
        rows.append((ms(flipped, handed), ms(handed, presented), ms(presented, at) if at else None, ms(flipped, at) if at else None))
    return rows, delayed


def cadence(presents):
    """Intervals in ms between consecutive pictures on a variable refresh display, gaps over 100 ms left out."""
    on_panel = sorted(p[3] for p in presents)
    return [d for d in ((b - a) / 1000 for a, b in zip(on_panel, on_panel[1:])) if d < 100]


FIELD_US = 1001 / 60 * 1000


def pictures(path):
    """Each picture presented, (when, kind), in order; the kinds as the presenter logs them (B and E: in-between)."""
    rows = []
    for line in Path(str(path) + '.presents').read_text(encoding='utf-8').splitlines():
        kind, *values = line.split(',')
        if kind == 'picture':
            rows.append((int(values[2]), values[1]))
    return sorted(rows)


def fights(rows, pause_us=3_000_000, shortest_us=20_000_000):
    """The fights: (first, last) in-between picture of each stretch with no break over pause_us."""
    found = []
    for at, kind in rows:
        if kind not in 'BE':
            continue
        if found and at - found[-1][1] < pause_us:
            found[-1][1] = at
        else:
            found.append([at, at])
    return [(a, b) for a, b in found if b - a >= shortest_us]


def pauses(rows, pause_us=3_000_000, longest_us=10_000_000):
    """Breaks of in-between pictures from pause_us to under longest_us: (last in-between picture before, first after)."""
    between = [at for at, kind in rows if kind in 'BE']
    return [(a, b) for a, b in zip(between, between[1:]) if pause_us <= b - a < longest_us]


def fight_gaps(rows, first, last):
    """Gaps in microseconds between the pictures presented from first to last: (gap, when it began)."""
    stretch = [at for at, _ in rows if first <= at <= last]
    return [(b - a, a) for a, b in zip(stretch, stretch[1:])]


def off_field(gap):
    """How far a gap is from one field or two, in microseconds."""
    return min(abs(gap - FIELD_US), abs(gap - 2 * FIELD_US))


def report_fights(log, flips):
    rows = pictures(log)
    flip_times = sorted((flipped, flip) for flip, flipped, _, _ in flips)
    at_flip = lambda t: flip_times[max(bisect.bisect_left(flip_times, (t, 0)) - 1, 0)][1]
    start = rows[0][0] if rows else 0
    totals = [0, 0, 0, 0, 0.0]
    for n, (first, last) in enumerate(fights(rows), 1):
        gaps = fight_gaps(rows, first, last)
        minutes = (last - first) / 60e6
        within = sum(off_field(g) <= 1000 for g, _ in gaps)
        off = sum(off_field(g) > 2000 for g, _ in gaps)
        long = sorted((g for g in gaps if g[0] > 1.5 * FIELD_US), reverse=True)
        print(f'fight {n}: {(first - start) / 1e6:.0f} to {(last - start) / 1e6:.0f} s, flips {at_flip(first)} to '
              f'{at_flip(last)} ({minutes:.2f} min): {within / len(gaps):.2%} within 1 ms of a field, '
              f'{off} more than 2 ms off ({off / minutes:.1f} a minute), {len(long)} longer than 1.5 fields, '
              f'the longest {max(g for g, _ in gaps) / 1000:.1f} ms')
        for gap, at in long[:5]:
            print(f'    {gap / 1000:.1f} ms after flip {at_flip(at)}')
        for i, value in enumerate((len(gaps), within, off, len(long), minutes)):
            totals[i] += value
    if totals[0]:
        print(f'all fights ({totals[4]:.2f} min): {totals[1] / totals[0]:.2%} within 1 ms of a field, '
              f'{totals[2] / totals[4]:.1f} a minute more than 2 ms off, {totals[3]} longer than 1.5 fields')
    for first, last in pauses(rows):
        print(f'60 fps paused {(last - first) / 1e6:.1f} s, flips {at_flip(first)} to {at_flip(last)}')


def summary(values):
    values = sorted(v for v in values if v is not None)
    if not values:
        return 'no samples'
    return f'median {statistics.median(values):6.2f}, p90 {values[int(len(values) * 0.9)]:6.2f}, max {values[-1]:6.2f} ({len(values)} samples)'


def main():
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument('log', type=Path)
    parser.add_argument('--fights', action='store_true', help='Each fight of a 60 fps session apart.')
    args = parser.parse_args()
    flips, presents, shown = read(args.log)
    if args.fights:
        report_fights(args.log, flips)
        return
    rows, delayed = join(flips, presents, shown)
    print(f'{len(rows)} flips joined to a present; {delayed} held a field by 60 fps (not joined)')
    for index, name in enumerate(('pacer hold (flip to handover)', 'presenter (handover to present)',
                                  'display (present to its refresh)', 'whole (flip to its refresh)')):
        print(f'{name:34} {summary(r[index] for r in rows)}')
    intervals = cadence(presents)
    if intervals:
        field = 1001 / 60
        within = lambda ms: sum(abs(d - field) <= ms or abs(d - 2 * field) <= ms for d in intervals) / len(intervals)
        print(f'{"cadence (picture to picture)":34} {summary(intervals)}')
        print(f'{"":34} {within(1):.1%} within 1 ms of a field or two, {within(2):.1%} within 2 ms')


if __name__ == '__main__':
    main()
