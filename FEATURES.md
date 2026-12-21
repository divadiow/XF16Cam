# XF16Cam HTTP API

[Setup](README.md#a9-setup) · [Streaming](docs/streaming.md) · [Kement](docs/kement.md)

Use `http://<camera-ip>` on a trusted network. The camera accepts requests
without authentication. Send form fields as `application/x-www-form-urlencoded`.
The firmware upload takes the binary image directly.

## Status and streams

| GET | Response |
| --- | --- |
| `/` | Web console |
| `/api/system` | JSON with firmware, boot reason, sensor, Wi-Fi, memory and stream counters |
| `/api/scan` | Nearby Wi-Fi networks |
| `/stream.mjpeg` | Multipart JPEG in Browser video mode |
| `/stream.pcmu` | Raw 8 kHz mono PCMU audio on A9 and J11 |
| `/api/audio` | Microphone activity, levels and packet counters on A9 and J11 |
| `/api/log` | Recent console output on `_netlog` builds |

A warm reset can leave a `previous` record in SRAM. A power cycle can
erase it. `previous.clients` is the viewer count at the last watchdog feed.
`feed_ms`, `board_ms`, `capture_ms` and `frame_ms` give the last feed,
board poll, capture attempt and completed frame in milliseconds since the
previous boot. These 32-bit counters wrap. An idle camera may have no recent
frame. For a fault, keep `exception`, `pc`, `lr` and `cfsr` with the exact build.

## Settings and updates

These requests restart the camera on success.

| POST | Data |
| --- | --- |
| `/api/media` | `mode=web` or `mode=rtsp` |
| `/api/resolution` | `resolution=qvga` or `resolution=vga` on supported sensors |
| `/api/wifi` | `ssid` and `password`. A blank password keeps the saved password for the same network. |
| `/api/ap` | Restore the open setup network |
| `/api/reboot` | Restart without changing settings |
| `/api/ota` | Raw [OTA image](docs/flashing.md#web-ota) for the same board |
| `/api/ov-profile` | Kement OV only. Set `profile` to `std`, `fast`, `tuned`, `factory`, `rotate` or `upright`. |

## Board controls

| Board | Request | Action |
| --- | --- | --- |
| Fixed A9 | `POST /api/hibernate` | Sleep until PA20 wakes the camera |
| A9 and J11 | `POST /api/power` | Read approximate battery voltage |
| A9 and J11 | `POST /api/sd/refresh` | Check or mount the card |
| A9 and J11 | `POST /api/sd/eject` | Unmount the card |
| A9 and J11 | `POST /api/sd/format` | **Erase the card** and format it as FAT32 |
| J11 | `POST /api/ptz` | Set `mode` to `up`, `down`, `left`, `right` or `home` |
| J11 | `GET` or `POST /api/led` | Read the white lamp or set `led_on=true` or `false` |
| J11 | `GET` or `POST /api/ir_led` | Read the IR lamp or set `ir_led_on=true` or `false` |

Automatic day/night control on J11 can override the IR setting.
See [serial recovery](docs/flashing.md#serial-recovery-commands) if the web console is unreachable.
