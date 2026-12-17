"""Exercise a real XF16Cam in RTSP mode without saving camera data."""

import argparse
import http.client
import ipaddress
import json
import socket
import time


def status(host):
    connection = http.client.HTTPConnection(host, timeout=6)
    try:
        connection.request("GET", "/api/system")
        reply = connection.getresponse()
        if reply.status != 200:
            raise RuntimeError(f"System status returned HTTP {reply.status}")
        return json.load(reply)
    finally:
        connection.close()


def play(host, frames, audio):
    url = f"rtsp://{host}:8554/stream"
    with socket.create_connection((host, 8554), timeout=8) as sock, sock.makefile("rb") as stream:
        def request(method, sequence, track="", headers=""):
            data = (f"{method} {url}{track} RTSP/1.0\r\n"
                    f"CSeq: {sequence}\r\n{headers}\r\n")
            sock.sendall(data.encode("ascii"))
            line = stream.readline()
            if not line.startswith(b"RTSP/1.0 200 "):
                raise RuntimeError(f"{method} failed: {line[:80]!r}")
            fields = http.client.parse_headers(stream)
            stream.read(int(fields.get("Content-Length", 0)))
            return fields

        request("DESCRIBE", 1)
        transport = "Transport: RTP/AVP/TCP;unicast;interleaved="
        video = request("SETUP", 2, "/track1", transport + "0-1\r\n")
        session = "Session: " + video["Session"].split(";")[0] + "\r\n"
        if audio:
            request("SETUP", 3, "/track2", transport + "2-3\r\n" + session)
        request("PLAY", 4, headers=session)
        video_frames = audio_packets = 0
        previous_audio = None
        deadline = time.monotonic() + 10
        while video_frames < frames or (audio and not audio_packets):
            if time.monotonic() > deadline:
                raise TimeoutError("No progress on requested media")
            header = stream.read(4)
            if len(header) != 4 or header[0] != 36:
                raise RuntimeError("Missing interleaved RTP header")
            length = int.from_bytes(header[2:], "big")
            packet = stream.read(length)
            if len(packet) != length or length < 12 or packet[0] >> 6 != 2:
                raise RuntimeError("Invalid RTP packet")
            if header[1] == 0 and packet[1] & 127 == 26 and packet[1] & 128:
                video_frames += 1
                if not audio or audio_packets:
                    deadline = time.monotonic() + 10
            elif header[1] == 2 and packet[1] & 127 == 0:
                if length != 12 + 160:
                    raise RuntimeError("Expected 20 ms of PCMU per packet")
                sequence = int.from_bytes(packet[2:4], "big")
                timestamp = int.from_bytes(packet[4:8], "big")
                if previous_audio is not None:
                    prev_seq, prev_time = previous_audio
                    if (sequence - prev_seq) % (1 << 16) != 1:
                        raise RuntimeError("Unexpected PCMU sequence number")
                    # A lagging reader can skip whole packets when the ring fills.
                    ticks = (timestamp - prev_time) % (1 << 32)
                    if not 0 < ticks < (1 << 31) or ticks % 160:
                        raise RuntimeError("Invalid PCMU timestamp advance")
                previous_audio = sequence, timestamp
                audio_packets += 1
        # Deliberately close without TEARDOWN to exercise disconnect cleanup.
        return video_frames, audio_packets


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("ip", type=ipaddress.IPv4Address)
    parser.add_argument("--cycles", type=int, default=1)
    parser.add_argument("--frames", type=int, default=10)
    parser.add_argument("--audio", action="store_true")
    args = parser.parse_args()
    if min(args.frames, args.cycles) < 1:
        parser.error("frames and cycles must be positive")
    host = str(args.ip)
    start = status(host)
    if start["media"]["mode"] != "rtsp" or not start["cam"]["ok"]:
        parser.error("Select RTSP mode and check sensor detection first")
    if start["media"]["clients"]:
        parser.error("Close existing viewers before measuring cleanup")
    print(start["ver"], start["cam"], flush=True)
    previous = start
    frames = audio = 0
    for cycle in range(1, args.cycles + 1):
        try:
            received, sound = play(host, args.frames, args.audio)
            frames += received
            audio += sound
            if cycle % 25 and cycle != args.cycles:
                continue
            for _ in range(10):
                time.sleep(0.25)
                current = status(host)
                if not current["media"]["clients"]:
                    break
            media = current["media"]
            print(f"{cycle}: up={current['up']} heap={current['heap']} "
                  f"minimum={current.get('heap_min')} frames={frames} audio={audio} "
                  f"errors={media['errors']} clients={media['clients']}", flush=True)
            if current["up"] < previous["up"] or media["frames"] < previous["media"]["frames"]:
                raise RuntimeError("Device restarted")
            if media["clients"] or media["errors"] != start["media"]["errors"]:
                raise RuntimeError("Clients failed to drain or capture errors increased")
            previous = current
        except (OSError, RuntimeError, ValueError, http.client.HTTPException) as error:
            raise SystemExit(f"Cycle {cycle}: {error}") from error


if __name__ == "__main__":
    main()
