"""Exercise the BB_FRAME_LOG summary used for performance baselines."""
import contextlib
import csv
import io
import json
import sys
import tempfile
import unittest
from pathlib import Path

from paths import ROOT

sys.path.insert(0, str(ROOT / 'tools'))
import frame_stats


HEADER = ['t_s', 'frame_ms', 'stage_a_cpu_ms', 'present_wait_ms', 'draws']


class FrameStatsTests(unittest.TestCase):
    def make_csv(self, directory, rows):
        path = Path(directory) / 'run.frames.csv'
        with path.open('w', newline='') as stream:
            writer = csv.writer(stream)
            writer.writerow(HEADER)
            writer.writerows(rows)
        return path

    def test_percentiles_and_slow_counts(self):
        with tempfile.TemporaryDirectory() as directory:
            path = self.make_csv(directory, [(0.0, 10, 1, 2, 100), (0.1, 20, 1, 2, 100), (0.2, 30, 1, 2, 100), (0.3, 40, 1, 2, 100), (0.4, 50, 1, 2, 100)])
            result = frame_stats.summarise(str(path), frame_stats.read_rows(str(path)))
        self.assertEqual(result['frames'], 5)
        self.assertEqual(result['frame_ms']['mean'], 30.0)
        self.assertEqual(result['frame_ms']['p50'], 30.0)
        self.assertEqual(result['frame_ms']['p99'], 50.0)
        self.assertEqual(result['fps']['low_1pct'], 20.0)
        self.assertEqual(result['slow']['over_33_3_ms']['frames'], 2)
        self.assertEqual(result['slow']['over_50_ms']['frames'], 0)
        self.assertEqual(result['means']['stage_a_cpu_ms'], 1.0)

    def test_filter_warmup_and_max_frame(self):
        with tempfile.TemporaryDirectory() as directory:
            path = self.make_csv(directory, [(0.0, 10, 0, 0, 0), (1.0, 20, 0, 0, 0), (2.0, 30, 0, 0, 0), (3.0, 40, 0, 0, 0), (4.0, 50, 0, 0, 0)])
            rows, dropped = frame_stats.filter_rows(frame_stats.read_rows(str(path)), warmup=1.0, max_frame_ms=35.0)
        self.assertEqual(len(rows), 2)
        self.assertEqual(dropped, 3)
        self.assertEqual([frame_stats._number(row, 'frame_ms') for row in rows], [20.0, 30.0])

    def test_json_output_and_window(self):
        with tempfile.TemporaryDirectory() as directory:
            path = self.make_csv(directory, [(0.0, 10, 0, 0, 0), (1.0, 20, 0, 0, 0), (2.0, 30, 0, 0, 0)])
            output = io.StringIO()
            with contextlib.redirect_stdout(output):
                self.assertEqual(frame_stats.main(['--json', '--window', '1', str(path)]), 0)
        parsed = json.loads(output.getvalue())
        self.assertEqual(parsed['files'][0]['frames'], 3)
        self.assertEqual(len(parsed['files'][0]['windows']), 3)

    def test_missing_columns_are_rejected(self):
        with tempfile.TemporaryDirectory() as directory:
            path = Path(directory) / 'bad.csv'
            path.write_text('t_s,other\n0,1\n')
            with self.assertRaises(ValueError):
                frame_stats.read_rows(str(path))


if __name__ == '__main__':
    unittest.main()