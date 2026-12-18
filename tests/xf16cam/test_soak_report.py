import json
import subprocess
from unittest.mock import patch, MagicMock

from soak_wifi import ping, timed_status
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

    def test_network_evidence(self):
        result = summarize([
            sample(0, up=30, ping=True, net_diag={"pbuf_fail": 1}),
            sample(1, error="status/TimeoutError", phase="connect", ping=False),
            sample(2, error="status/TimeoutError", phase="headers", ping=True),
            sample(3, up=210, ping=None, net_diag={"pbuf_fail": 3}),
            sample(4, up=240, error="mjpeg/TimeoutError", ping=True),
        ])
        counts = result["counts"]
        self.assertEqual(result["max_consecutive_status_failures"], 2)
        self.assertEqual(counts["failed_connect"], 1)
        self.assertEqual(counts["failed_headers"], 1)
        self.assertEqual(counts["ping_after_status_failure"], 1)
        self.assertEqual(counts["ping_unavailable"], 1)
        self.assertEqual(counts["pbuf_fail"], 2)

    @patch("soak_wifi.http.client.HTTPConnection")
    def test_connection_phases(self, connection):
        for method, phase in (("connect", "connect"), ("request", "send"),
                              ("getresponse", "headers")):
            client = connection.return_value = MagicMock()
            getattr(client, method).side_effect = TimeoutError
            row = {}
            with self.assertRaises(TimeoutError):
                timed_status("127.0.0.1", row)
            self.assertEqual(row["phase"], phase)
            self.assertEqual("tcp_ms" in row, phase != "connect")
            self.assertIn("http_ms", row)
            client.close.assert_called_once()
        client = connection.return_value = MagicMock()
        response = client.getresponse.return_value
        response.status = 200
        response.read.return_value = b'{"up": 1}'
        row = {}
        self.assertEqual(timed_status("127.0.0.1", row)["up"], 1)
        client.connect.assert_called_once()
        self.assertIn("headers_ms", row)

    @patch("soak_wifi.sys.platform", "win32")
    @patch("soak_wifi.subprocess.run")
    def test_ping(self, run):
        run.return_value = subprocess.CompletedProcess([], 0, b"Destination host unreachable")
        self.assertFalse(ping("127.0.0.1"))
        run.return_value.stdout = b"Reply TTL=255"
        self.assertTrue(ping("127.0.0.1"))
        run.side_effect = FileNotFoundError
        self.assertIsNone(ping("127.0.0.1"))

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
