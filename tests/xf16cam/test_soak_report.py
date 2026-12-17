import json
from pathlib import Path
from tempfile import TemporaryDirectory
import unittest

from soak_report import rows, summarize


def sample(minute, **data):
    return dict(utc=f"2026-01-01T00:{minute:02}:00+00:00", **data)


class TestReport(unittest.TestCase):
    def test_gaps_restart_and_failures(self):
        result = summarize([
            sample(0, up=100, wifi={"disconnects": 2}, errors=1, heap_min=90000),
            sample(1, error="status/TimeoutError"),
            sample(3, up=280, wifi={"disconnects": 3}, errors=2, jpeg=True),
            sample(4, up=20, wifi={"disconnects": 1}, errors=0, rtsp_frames=10),
            sample(5, up=80, wifi=None, errors=0, error="rtsp/TimeoutError"),
        ])
        counts = result["counts"]
        self.assertEqual(counts["uptime_drops"], 1)
        self.assertEqual(counts["disconnects"], 2)
        self.assertEqual(counts["errors"], 1)
        self.assertEqual(counts["status_ok"], 4)
        self.assertEqual(counts["jpeg_checks"], 1)
        self.assertEqual(counts["rtsp_checks"], 1)
        self.assertEqual(result["max_gap_s"], 120)
        self.assertEqual(result["min_heap_bytes"], 90000)
        self.assertEqual(result["failures"], {"status/TimeoutError": 1, "rtsp/TimeoutError": 1})

    def test_live_log(self):
        with TemporaryDirectory() as directory:
            path = Path(directory) / "live.jsonl"
            row = sample(0, error="status/TimeoutError")
            path.write_text(json.dumps(row) + "\n{", encoding="utf-8")
            self.assertEqual(list(rows(path)), [row])
            with path.open("a") as log:
                log.write("\n")
            with self.assertRaises(ValueError):
                list(rows(path))


if __name__ == "__main__":
    unittest.main()
