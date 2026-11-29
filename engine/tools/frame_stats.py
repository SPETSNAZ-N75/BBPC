#!/usr/bin/env python3
"""Summarise the per-frame CSV written by BB_FRAME_LOG.

The engine records one row per frame when BB_FRAME_LOG is set. This tool converts that
file into stable medians, percentiles and stage averages, so two runs can be compared
without choosing a single 5-second Frame stats line.

Usage:
  frame_stats.py out/ab_default_*.frames.csv
  frame_stats.py --warmup 10 --window 10 out/ab_default.frames.csv
  frame_stats.py --json out/a.frames.csv out/b.frames.csv

The 1% and 0.1% lows are the frame rates of the 99th and 99.9th percentile frame times,
not the average of the slowest frames. Filtering (--max-frame-ms) is opt-in: by default
loading spikes stay in the result.
"""
import argparse
import csv
import json
import math
import os
import sys

TIME_S = 't_s'
FRAME_MS = 'frame_ms'

STAGE_FIELDS = ('stage_a_cpu_ms', 'present_wait_ms', 'tick_wait_ms', 'protect_ms',
                'resident_ms', 'create_ms', 'refresh_ms', 'write_fault_ms')
COUNT_FIELDS = ('draws', 'dispatches', 'submissions', 'compiles', 'guest_copy_mb',
                'alloc_mb', 'free_mb')


def _number(row, key):
    value = row.get(key, '')
    if value is None or value == '':
        return 0.0
    try:
        result = float(value)
    except ValueError:
        return 0.0
    return result if math.isfinite(result) else 0.0


def read_rows(path):
    with open(path, newline='', encoding='utf-8-sig') as stream:
        reader = csv.DictReader(stream)
        fields = reader.fieldnames or []
        missing = [name for name in (TIME_S, FRAME_MS) if name not in fields]
        if missing:
            raise ValueError('{}: missing column(s): {}'.format(path, ', '.join(missing)))
        rows = [row for row in reader if _number(row, FRAME_MS) > 0.0]
    if not rows:
        raise ValueError('{}: no frames with a positive frame_ms'.format(path))
    return rows


def filter_rows(rows, warmup=0.0, start=0.0, end=0.0, max_frame_ms=0.0):
    if not rows:
        return [], 0
    origin = _number(rows[0], TIME_S)
    kept = []
    for row in rows:
        at = _number(row, TIME_S) - origin
        frame_ms = _number(row, FRAME_MS)
        if at < warmup:
            continue
        if start and at < start:
            continue
        if end and at > end:
            continue
        if max_frame_ms and frame_ms > max_frame_ms:
            continue
        kept.append(row)
    return kept, len(rows) - len(kept)


def percentile(sorted_values, pct):
    if not sorted_values:
        return 0.0
    index = math.ceil(pct / 100.0 * len(sorted_values)) - 1
    index = max(0, min(len(sorted_values) - 1, index))
    return sorted_values[index]


def mean(values):
    return sum(values) / len(values) if values else 0.0


def summarise(path, rows):
    times = sorted(_number(row, FRAME_MS) for row in rows)
    if not times:
        raise ValueError('{}: no frames left after filtering'.format(path))
    count = len(times)
    mean_ms = mean(times)
    p50 = percentile(times, 50)
    p95 = percentile(times, 95)
    p99 = percentile(times, 99)
    p999 = percentile(times, 99.9)
    first = _number(rows[0], TIME_S)
    last = _number(rows[-1], TIME_S)
    span = max(0.0, last - first)
    slow = {'over_33_3_ms': sum(1 for value in times if value > 33.3),
            'over_50_ms': sum(1 for value in times if value > 50.0),
            'over_100_ms': sum(1 for value in times if value > 100.0)}
    return {
        'file': os.path.abspath(path),
        'frames': count,
        'span_s': round(span, 3),
        'wall_fps': round((count - 1) / span, 3) if span > 0.0 else 0.0,
        'frame_ms': {'mean': round(mean_ms, 3), 'p50': round(p50, 3), 'p95': round(p95, 3),
                     'p99': round(p99, 3), 'p99_9': round(p999, 3)},
        'fps': {'mean': round(1000.0 / mean_ms, 3), 'p50': round(1000.0 / p50, 3),
                'low_1pct': round(1000.0 / p99, 3), 'low_0p1pct': round(1000.0 / p999, 3)},
        'slow': {key: {'frames': value, 'percent': round(100.0 * value / count, 2)}
                 for key, value in slow.items()},
        'means': {key: round(mean([_number(row, key) for row in rows]), 3)
                  for key in STAGE_FIELDS},
        'counts': {key: round(mean([_number(row, key) for row in rows]), 3)
                   for key in COUNT_FIELDS},
    }


def windows(rows, seconds):
    if seconds <= 0.0 or not rows:
        return []
    origin = _number(rows[0], TIME_S)
    groups = {}
    for row in rows:
        bucket = int((_number(row, TIME_S) - origin) // seconds)
        groups.setdefault(bucket, []).append(row)
    result = []
    for bucket in sorted(groups):
        subset = groups[bucket]
        times = sorted(_number(row, FRAME_MS) for row in subset)
        result.append({'start_s': round(bucket * seconds, 3),
                       'end_s': round((bucket + 1) * seconds, 3),
                       'frames': len(subset),
                       'fps': round(1000.0 / mean(times), 3),
                       'p99_ms': round(percentile(times, 99), 3)})
    return result


def print_summary(result, window_rows, label):
    fps = result['fps']
    frame = result['frame_ms']
    slow = result['slow']
    means = result['means']
    counts = result['counts']
    print('{}  {} frames in {:.1f} s ({:.1f} FPS wall)'.format(label, result['frames'], result['span_s'], result['wall_fps']))
    print('  frame ms: p50 {:.2f}  p95 {:.2f}  p99 {:.2f}  p99.9 {:.2f}  mean {:.2f}'.format(frame['p50'], frame['p95'], frame['p99'], frame['p99_9'], frame['mean']))
    print('  FPS:      mean {:.1f}  p50 {:.1f}  1% low {:.1f}  0.1% low {:.1f}'.format(fps['mean'], fps['p50'], fps['low_1pct'], fps['low_0p1pct']))
    print('  slow:     >33.3 ms {} ({:.1f}%)  >50 ms {} ({:.1f}%)  >100 ms {} ({:.1f}%)'.format(slow['over_33_3_ms']['frames'], slow['over_33_3_ms']['percent'], slow['over_50_ms']['frames'], slow['over_50_ms']['percent'], slow['over_100_ms']['frames'], slow['over_100_ms']['percent']))
    print('  stage ms: A {:.2f}  present {:.2f}  tick {:.2f}  protect {:.2f}  resident {:.2f}  create {:.2f}  refresh {:.2f}  faults {:.2f}'.format(means['stage_a_cpu_ms'], means['present_wait_ms'], means['tick_wait_ms'], means['protect_ms'], means['resident_ms'], means['create_ms'], means['refresh_ms'], means['write_fault_ms']))
    print('  per frame: draws {:.0f}  dispatches {:.0f}  submissions {:.1f}  compiles {:.2f}  copies {:.2f} MB'.format(counts['draws'], counts['dispatches'], counts['submissions'], counts['compiles'], counts['guest_copy_mb']))
    if window_rows:
        print('  windows:')
        for row in window_rows:
            print('    {:7.1f}-{:<7.1f} {:6.1f} FPS  p99 {:6.2f} ms  ({} frames)'.format(row['start_s'], row['end_s'], row['fps'], row['p99_ms'], row['frames']))


def parse_args(argv):
    parser = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    parser.add_argument('files', nargs='+', help='BB_FRAME_LOG CSV files')
    parser.add_argument('--warmup', type=float, default=0.0, help='drop frames before this many seconds (default 0)')
    parser.add_argument('--start', type=float, default=0.0, help='keep frames at or after this many seconds (default 0)')
    parser.add_argument('--end', type=float, default=0.0, help='keep frames at or before this many seconds (default all)')
    parser.add_argument('--max-frame-ms', type=float, default=0.0, help='drop frames slower than this; off by default')
    parser.add_argument('--window', type=float, default=0.0, help='print per-window FPS/p99 every N seconds (default off)')
    parser.add_argument('--json', action='store_true', help='machine-readable output')
    return parser.parse_args(argv)


def main(argv=None):
    args = parse_args(sys.argv[1:] if argv is None else argv)
    results = []
    for path in args.files:
        try:
            rows, dropped = filter_rows(read_rows(path), args.warmup, args.start, args.end, args.max_frame_ms)
            if not rows:
                raise ValueError('{}: no frames left after filtering'.format(path))
            result = summarise(path, rows)
            result['dropped_rows'] = dropped
            result['windows'] = windows(rows, args.window)
            results.append(result)
        except (OSError, ValueError) as error:
            print('frame_stats: {}'.format(error), file=sys.stderr)
            return 2
    if args.json:
        print(json.dumps({'files': results}, indent=2, sort_keys=True))
        return 0
    for index, result in enumerate(results):
        label = os.path.basename(result['file'])
        if len(results) > 1:
            label = '[{}] {}'.format(index + 1, label)
        if result['dropped_rows']:
            label += '  ({} rows filtered)'.format(result['dropped_rows'])
        print_summary(result, result['windows'], label)
        if index + 1 < len(results):
            print()
    return 0


if __name__ == '__main__':
    raise SystemExit(main())