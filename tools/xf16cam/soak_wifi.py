"""Sample an A9 without storing credentials, identifiers or video."""

import argparse
import datetime
import http.client
import ipaddress
import json
import subprocess
import sys
import time

from check_rtsp import play


def timed_status(host, row):
    """Measure one connection. A completed TCP handshake need not mean accept()."""
    conn = http.client.HTTPConnection(host, timeout=6)
    start = time.perf_counter()
    try:
        row["phase"] = "connect"
        conn.connect()
        connected = time.perf_counter()
        row["tcp_ms"] = round((connected - start) * 1000)
        row["phase"] = "send"
        conn.request("GET", "/api/system")
        row["phase"] = "headers"
        reply = conn.getresponse()
        row["headers_ms"] = round((time.perf_counter() - connected) * 1000)
        row["status_code"] = reply.status
        if reply.status != 200:
            raise RuntimeError("unexpected HTTP response")
        row["phase"] = "body"
        data = json.load(reply)
        row["phase"] = "decode"
        return data
    finally:
        row["http_ms"] = round((time.perf_counter() - start) * 1000)
        conn.close()


def ping(host):
    """Return echo reply, no reply or unavailable without logging command output."""
    windows = sys.platform == "win32"
    args = ["-4", "-n", "1", "-w", "1500"] if windows else ["-n", "-c", "1"]
    try:
        result = subprocess.run(["ping", *args, str(ipaddress.IPv4Address(host))],
                                stdout=subprocess.PIPE, stderr=subprocess.DEVNULL, timeout=2)
    except subprocess.TimeoutExpired:
        return False
    except OSError:
        return None
    # Windows may return success for an ICMP unreachable from the gateway.
    if windows:
        return result.returncode == 0 and b"ttl=" in result.stdout.lower()
    return True if result.returncode == 0 else False if result.returncode == 1 else None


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
    parser.add_argument("--ping", choices=("always", "failure"),
                        help="ping after each status request or only on failed requests")
    args = parser.parse_args()
    host = str(args.ip)
    end = time.monotonic() + args.hours * 3600
    next_frame = 0
    while time.monotonic() < end:
        now = time.monotonic()
        row = {"utc": datetime.datetime.now(datetime.timezone.utc).isoformat()}
        stage = "status"
        try:
            info = timed_status(host, row)
            if not isinstance(info, dict) or not isinstance(info.get("up"), int):
                raise ValueError("missing uptime")
            media = info["media"]
            fields = {key: media[key] for key in ("mode", "clients", "errors", "frames")}
            if "audio" in info:
                fields["audio_errors"] = info["audio"]["errors"]
            for key in ("ver", "up", "boot", "heap", "heap_min", "stack", "wifi", "previous", "net_diag"):
                row[key] = info.get(key)
            row.update(fields)
            del row["phase"]
            if args.ping == "always":
                row["ping"] = ping(host)
            if (args.web or args.rtsp) and now >= next_frame:
                next_frame = now + 300
                if args.web and media["mode"] == "web" and not media["clients"]:
                    stage = "mjpeg"
                    sample_frame(host)
                    row["jpeg"] = True
                elif args.rtsp and media["mode"] == "rtsp" and not media["clients"]:
                    stage = "rtsp"
                    row["rtsp_frames"], row["pcmu_packets"] = play(host, 10, True)
        except (OSError, ValueError, RuntimeError, KeyError, TypeError, http.client.HTTPException) as exc:
            row["error"] = stage + "/" + type(exc).__name__
            if args.ping and stage == "status":
                row["ping"] = ping(host)
        print(json.dumps(row), flush=True)
        time.sleep(max(0, min(now + 30, end) - time.monotonic()))


if __name__ == "__main__":
    main()
