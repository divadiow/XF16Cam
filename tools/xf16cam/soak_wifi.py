"""Sample an A9 without storing credentials, identifiers or video."""

import argparse
import datetime
import http.client
import ipaddress
import json
import time

from check_rtsp import play, status


def sample_frame(host):
    conn = http.client.HTTPConnection(host, timeout=6)
    try:
        conn.request("GET", "/stream.mjpeg")
        response = conn.getresponse()
        if response.status != 200:
            raise RuntimeError(f"HTTP {response.status}")
        data = bytearray()
        deadline = time.monotonic() + 10
        while len(data) < 110000 and time.monotonic() < deadline:
            chunk = response.read1(4096)
            if not chunk:
                break
            data.extend(chunk)
            start = data.find(b"\xff\xd8")
            if start >= 0 and data.find(b"\xff\xd9", start + 2) >= 0:
                return
        raise RuntimeError("Incomplete JPEG")
    finally:
        conn.close()


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("ip", type=ipaddress.IPv4Address)
    parser.add_argument("--hours", type=float, default=24)
    parser.add_argument("--web", action="store_true", help="sample MJPEG every five minutes")
    parser.add_argument("--rtsp", action="store_true", help="sample RTSP video and audio every five minutes")
    args = parser.parse_args()
    host = str(args.ip)
    end = time.monotonic() + args.hours * 3600
    next_frame = 0
    while time.monotonic() < end:
        now = time.monotonic()
        row = {"utc": datetime.datetime.now(datetime.timezone.utc).isoformat()}
        stage = "status"
        try:
            info = status(host)
            row["http_ms"] = round((time.monotonic() - now) * 1000)
            for key in ("ver", "up", "boot", "heap", "heap_min", "stack", "wifi", "previous"):
                row[key] = info.get(key)
            media = info["media"]
            for key in ("mode", "clients", "errors", "frames"):
                row[key] = media[key]
            if "audio" in info:
                row["audio_errors"] = info["audio"]["errors"]
            if (args.web or args.rtsp) and now >= next_frame:
                next_frame = now + 300
                if args.web and media["mode"] == "web" and not media["clients"]:
                    stage = "mjpeg"
                    sample_frame(host)
                    row["jpeg"] = True
                elif args.rtsp and media["mode"] == "rtsp" and not media["clients"]:
                    stage = "rtsp"
                    row["rtsp_frames"], row["pcmu_packets"] = play(host, 10, True)
        except (OSError, ValueError, RuntimeError, KeyError, http.client.HTTPException) as exc:
            row["error"] = stage + "/" + type(exc).__name__
        print(json.dumps(row), flush=True)
        time.sleep(max(0, min(now + 30, end) - time.monotonic()))


if __name__ == "__main__":
    main()
