"""Measure first-frame delays while a second MJPEG viewer stays connected."""

import argparse
import concurrent.futures
import http.client
import ipaddress
import statistics
import threading
import time

from check_rtsp import status


def read_frame(response):
    if response.readline(128) != b"--xf16frame\r\n":
        raise RuntimeError("Missing frame boundary")
    headers = http.client.parse_headers(response)
    size = int(headers.get("Content-Length", "0"))
    if not 4 <= size <= 110000:
        raise RuntimeError(f"Invalid JPEG length {size}")
    data = response.read(size)
    if (len(data) != size or not data.startswith(b"\xff\xd8")
            or not data.endswith(b"\xff\xd9") or response.read(2) != b"\r\n"):
        raise RuntimeError("Incomplete JPEG part")


def stream(host, timeout, stop=None, ready=None):
    conn = http.client.HTTPConnection(host, timeout=timeout)
    try:
        conn.request("GET", "/stream.mjpeg")
        response = conn.getresponse()
        if response.status != 200:
            raise RuntimeError(f"Stream returned HTTP {response.status}")
        frames = 0
        while stop is None or not stop.is_set():
            read_frame(response)
            frames += 1
            if stop is None:
                break
            ready.set()
        return frames
    finally:
        conn.close()


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("ip", type=ipaddress.IPv4Address)
    parser.add_argument("--cycles", type=int, default=30)
    parser.add_argument("--timeout", type=float, default=5)
    args = parser.parse_args()
    if args.cycles < 1 or not 0 < args.timeout <= 60:
        parser.error("Use positive cycles and a timeout of at most 60 seconds")
    host = str(args.ip)
    start = status(host)
    media = start["media"]
    if media["mode"] != "web" or media["clients"] or not start["cam"]["ok"]:
        parser.error("Select web mode with a working sensor and close all viewers")
    print(start["ver"], start["cam"], flush=True)
    ready, stop = threading.Event(), threading.Event()
    delays = []
    with concurrent.futures.ThreadPoolExecutor(max_workers=1) as pool:
        viewer = pool.submit(stream, host, args.timeout, stop, ready)
        try:
            if not ready.wait(args.timeout + 2):
                if viewer.done():
                    viewer.result()
                raise RuntimeError("First viewer did not start")
            for cycle in range(1, args.cycles + 1):
                if viewer.done():
                    viewer.result()
                    raise RuntimeError("First viewer stopped")
                then = time.monotonic()
                try:
                    stream(host, args.timeout)
                except (OSError, RuntimeError, ValueError, http.client.HTTPException) as error:
                    print(f"Cycle {cycle}: {error}", flush=True)
                else:
                    delay = time.monotonic() - then
                    if delay > args.timeout:
                        print(f"Cycle {cycle}: first frame took {delay:.3f}s", flush=True)
                    else:
                        delays.append(delay)
                time.sleep(0.25)
        finally:
            stop.set()
        frames = viewer.result()
    for _ in range(20):
        time.sleep(0.25)
        end = status(host)
        if not end["media"]["clients"]:
            break
    current = end["media"]
    print(f"First viewer {frames} frames, reconnects {len(delays)}/{args.cycles}, "
          f"clients {current['clients']}, capture errors {current['errors'] - media['errors']}")
    if delays:
        print(f"First frame median {statistics.median(delays):.3f}s, max {max(delays):.3f}s")
    if (len(delays) != args.cycles or current["clients"] or end["up"] < start["up"]
            or current["errors"] != media["errors"] or current["frames"] < media["frames"]):
        raise SystemExit("MJPEG regression check failed")


if __name__ == "__main__":
    main()
