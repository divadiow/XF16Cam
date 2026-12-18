"""Summarise XF16Cam JSONL logs. Counts describe observed intervals only."""

import argparse
from collections import Counter
from datetime import datetime
import json
from pathlib import Path


def rows(path):
    with path.open(encoding="utf-8-sig") as log:
        for number, line in enumerate(log, 1):
            try:
                yield json.loads(line)
            except json.JSONDecodeError as exc:
                if not line.endswith("\n"):
                    return  # The monitor may still be writing this row.
                raise ValueError(f"{path}:{number}: invalid JSON") from exc


NET_COUNTERS = ("ip_downs", "rx_errors", "tx_errors", "pbuf_fail",
                "accept_errors", "send_errors", "header_errors")


def counter(sample, key):
    if key in NET_COUNTERS:
        return (sample.get("net_diag") or {}).get(key)
    if key == "disconnects":
        return (sample.get("wifi") or {}).get(key)
    return sample.get(key)


def summarize(samples):
    previous = last_time = first_time = None
    counts = Counter()
    failures = Counter()
    max_gap = 0
    missed = longest = 0
    min_heap = None
    for row in samples:
        now = datetime.fromisoformat(row["utc"])
        if last_time is not None:
            max_gap = max(max_gap, (now - last_time).total_seconds())
        first_time = first_time or now
        last_time = now
        counts["samples"] += 1
        if "error" in row:
            failures[row["error"]] += 1
        if "ping" in row:
            counts["ping_unavailable" if row["ping"] is None else
                   "ping_ok" if row["ping"] else "ping_missed"] += 1
        if "up" not in row:
            missed += 1
            longest = max(longest, missed)
            if "phase" in row:
                counts["failed_" + row["phase"]] += 1
                if row.get("ping") is True:
                    counts["ping_after_status_failure"] += 1
            continue
        missed = 0
        counts["status_ok"] += 1
        counts["jpeg_checks"] += int(bool(row.get("jpeg")))
        counts["rtsp_checks"] += int(bool(row.get("rtsp_frames")))
        heap = row.get("heap_min")
        if heap is not None:
            min_heap = heap if min_heap is None else min(heap, min_heap)
        if previous is not None:
            restart = row["up"] < previous["up"]
            counts["uptime_drops"] += int(restart)
            for key in ("disconnects", "errors", "audio_errors", *NET_COUNTERS):
                before, after = counter(previous, key), counter(row, key)
                if after is not None and before is not None:
                    counts[key] += after if restart else max(0, after - before)
        previous = row
    if not first_time:
        raise ValueError("No complete samples")
    return {
        "start": first_time.isoformat(), "last": last_time.isoformat(),
        "max_gap_s": round(max_gap, 2), "min_heap_bytes": min_heap,
        "max_consecutive_status_failures": longest,
        "counts": dict(counts), "failures": dict(failures),
    }


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("logs", type=Path, nargs="+")
    for path in parser.parse_args().logs:
        print(path.name, json.dumps(summarize(rows(path)), indent=2))
