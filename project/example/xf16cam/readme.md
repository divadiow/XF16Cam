# XF16Cam developer notes

[Project overview](../../../README.md) · [Hardware guide](../../../docs/hardware.md) ·
[Flashing guide](../../../docs/flashing.md)

Start with the [Linux build](#linux-build) or run `buildXF16Cam.bat no_ptz`
on Windows with Docker. The batch file replaces the contents of `dist/`.
See [build variants](../../../README.md#which-build-do-i-need) for the other targets.

## Application layout

- `main.c` owns capture, the shared JPEG buffer and the media listeners.
  The SDK starts Wi-Fi and lwIP. The RTSP parser handles fragmented and
  coalesced requests. Video uses RTP/JPEG over interleaved TCP.
- `xf16cam_http.c` serves the [web console and API](../../../FEATURES.md).
  The serial console stays available for [recovery](../../../docs/flashing.md#serial-recovery-commands).
- `xf16cam_audio.c` starts the microphone on demand. During the initial
  2.1 seconds it sends PCMU silence while the analogue input settles.
- `xf16cam_sensor.c` selects a driver at startup. An unknown sensor leaves
  the management services available for diagnosis and OTA.

## Camera sensors

The [hardware guide](../../../docs/hardware.md#camera-sensors) lists IDs,
resolutions and validation status. See [Kement](../../../docs/kement.md)
for the shared OV ID and PA22 retry.

Each sensor has a compact CSI profile for byte order, PCLK/HREF/VREF polarity,
and sync type, so new sensors can override these without changing the SDK.
Optional descriptor-owned probe tables also cover sensors such as GC0329 whose
factory probe uses a short reset or wake sequence before reading the ID.

The OV7670 uses the XRADIO SDK's exposure, gamma and colour tuning from
`src/driver/component/csi_camera/ov7670/ov7670_cfg.h`. The original demo
outputs RGB565. XF16Cam uses a separate YUV profile for its 24 MHz clock.
See the [OV7670 datasheet](https://www.voti.nl/docs/OV7670.pdf) for SCCB,
sync and output format, and the [Linux driver](https://github.com/torvalds/linux/blob/master/drivers/media/i2c/ov7670.c)
for the VGA window coordinates. The OV7670 and OV7690 share the address
and product ID. The probe reads both ID bytes before issuing a reset.

The GC0309, GC0310, GC0311, GC0312, GC0329, OV7690, SP0A19, and SP0A39
sequences are byte-exact from XF16 factory firmware; GC0310 and GC0312 share
their byte-identical table. The Taixin-derived HI704, SP0A20, and SP0828 tables
are deliberately limited to byte-exact sequences corroborated by the supplied
factory-firmware research bundle. Alternative SP0828 tables are not included:
the FTY/X5/X6 variant matches the XR872 A9 family and its fixed 24 MHz sensor
clock. Register tables live in XIP flash and share one retrying SCCB writer,
avoiding per-sensor code and runtime state. Those three tables were adapted from
the camera-driver evidence associated with `NonPIayerCharacter/OpenTXW81X`; its
repository currently has no visible top-level licence, so provenance should be
resolved before redistributing them beyond this research firmware.

All sensors, including GC0328, use the same probe and retrying table loader;
GC0328 retains its validated power-cycle, register-delay, and settle timings.

## Capture and power

The 104,046-byte capture arena is the checked worst-case bound for one aligned
100 KiB JPEG buffer. The sender holds the capture lock until it finishes
with the frame. The encoder can then reuse the buffer for the next capture.

On the A9, the camera and SD card share the PA23 supply. Boot probes the
sensor and releases camera power. A mounted card keeps the rail on even
without a viewer. See [battery and power](../../../docs/hardware.md#battery-and-power)
for PA16 voltage readings and PA20 wake.

## Testing a camera

Run these commands from the repository root. Replace the example address
with the one shown on the serial console. The camera must be in RTSP mode.
Close VLC and other viewers before testing.

```sh
python3 tools/xf16cam/check_rtsp.py 192.168.4.1 --audio --frames 30
python3 tools/xf16cam/check_rtsp.py 192.168.4.1 --cycles 1000 --frames 1
```

The first command checks JPEG frame markers and verifies PCMU packet
lengths, sequence numbers and timestamps. A slow reader can skip whole
20 ms audio intervals. The test does not judge picture or sound quality.

The second closes the socket without sending TEARDOWN, as a player
might when you close its window.
Every 25 connections the script checks that clients drain and capture errors
stay flat. It also reports free heap and the minimum since boot. No audio or
video is written to disk.

If a run stops, keep the UART log and check `/api/system` for the boot reason
and uptime. A watchdog reset during testing is a failure even if the next
connection succeeds. Repeat with the SD card mounted and ejected to cover
both states of the shared camera rail.

### Two browser viewers

Select web mode and close the camera page so it releases its stream.
Run the following with your camera's address.

```sh
python3 tools/xf16cam/check_mjpeg.py 192.168.4.1 --cycles 30 --timeout 3
```

One viewer keeps reading while the other repeatedly opens a stream, reads
one JPEG and disconnects. The test checks frame boundaries, declared lengths
and JPEG markers. It reports the median and longest successful first-frame
times. A timeout fails the test even if the camera reports no capture errors.
The timeout is in seconds. Keep the same sensor, resolution and network
when comparing firmware builds.

## Checking Wi-Fi stability

Open Network and reload the page to refresh signal strength and channel.
A reading of -45 dBm is stronger than -75 dBm. Disconnects count lost
associations since boot, excluding failed attempts to join. An HTTP timeout
alone does not tell you whether the camera lost its Wi-Fi connection.

Set `CAMERA_IP` to the camera's LAN address and run from the repository root.

```sh
python3 tools/xf16cam/soak_wifi.py "$CAMERA_IP" --hours 24 --web --ping failure > wifi.jsonl
```

The script samples `/api/system` every 30 seconds. The optional `--web`
checks JPEG markers every five minutes when web mode has no viewers.
For RTSP mode use `--rtsp` to receive ten video frames and check PCMU audio
at the same interval. Both options skip busy cameras and leave the selected
mode alone. Only counts and diagnostics are saved.

The monitor times the TCP handshake (`tcp_ms`), the interval from connection
to HTTP headers (`headers_ms`) and the full request (`http_ms`). A failed
sample records the phase reached. `--ping failure` sends one IPv4 echo
request after a failed status check. `--ping always` also probes after
successful checks. Omit the option for the least traffic. Probing can
affect radio sleep behaviour. A ping reply after a timeout proves only
that the camera answered the later probe.

On a fixed A9 the Network page shows a summary. For more detail, inspect
`net_diag` in `/api/system` or in the monitor log.

- `associated` reflects station events (−1 until known). `has_ip` requires
  the interface and link to be up with an IPv4 address. `ip_downs` counts
  network-down events separately from Wi-Fi disconnections.
- `ps_mode` is the last power-save request (−1 unknown, 0 active, 1 power
  save). `ps_result` is the driver's return code, meaningful only after
  a request. Zero means accepted. Neither field measures time asleep.
- `rx` and `tx` count successful handoffs to lwIP and the WLAN driver.
  `rx_errors` and `tx_errors` count rejected handoffs. `pbuf_fail` counts
  observed packet buffer allocation failures. These counters cannot see
  every internal driver drop. `last_rx_ms`, `last_tx_ms` and `gap_end_ms`
  are times since boot. `max_rx_gap_ms` includes quiet periods and only
  updates when another packet arrives.
- `accepted`, `requests` and `handled` count accepted sockets, parsed HTTP
  headers and handler returns respectively. The current status request
  is still running when sampled. Streams count at handoff. `last_done_ms`
  and `max_handle_ms` track dispatcher progress and duration, including
  slow clients. `header_errors` counts early receive failures or closes,
  and `send_errors` counts failed sends, not distinct clients.

Summarise one or more logs while the test runs or after it finishes.

```sh
python3 tools/xf16cam/soak_report.py wifi.jsonl
```

Counts cover changes observed after the first sample. An uptime drop
indicates a restart but does not identify its cause. Compare gaps and
HTTP errors with uptime, capture errors and `wifi.disconnects`. Check the
router log for the same UTC times.
The API returns `wifi: null` in setup AP mode or without a radio reading.
A null disconnect count means event tracking is unavailable.

`wifi.last_reason` is the numeric reason reported by the
Wi-Fi driver at the last disconnect. A missing or zero reason appears as
`null`. An AP and a station can both initiate a disconnect, so compare the
code with the router log. `wifi.rejoin_ms` measures the interval between
the SDK disconnect and connected events. It stays null until the first
rejoin and excludes any further wait for DHCP or streaming to resume.

## Linux build

The GitHub Actions workflow builds with Arm GNU Toolchain 8-2019-q3 on
Ubuntu 22.04. Each run uploads an `xf16cam-<variant>-xr872-<sha>` artifact containing:

- `xf16cam-<variant>-xr872-v<version>.img`: the complete image for serial flashing
- `xf16cam-<variant>-xr872-v<version>-ota.img`: compressed image for the web updater
- `SHA256SUMS`: image checksum
- `size.txt`: linked application memory usage
- `sections.txt`: per-section linked memory usage
- `symbols.txt`: linked symbols sorted by size
- `xf16cam.map.gz`: compressed linker map for placement and growth analysis
- `image-budget.txt`: app, XIP, OTA, and reserved-tail usage/headroom

For a fixed A9, start in a clean checkout with Arm GCC on PATH. Run the
host tests with a native C compiler that supports ASan and UBSan. These
checks add no code to the camera. Use separate clean trees for other
variants because make can reuse objects built with different flags.

```sh
printf '%s\n' \
  '__CONFIG_CHIP_TYPE ?= xr872' \
  '__CONFIG_HOSC_TYPE ?= 40' > .config
chmod +x tools/mkimage
bash tests/xf16cam/run_host_tests.sh
make -C project/example/xf16cam/gcc PRJ_EXTRA_SYMBOLS=-DNO_PTZ \
  CC_DIR="$(dirname "$(command -v arm-none-eabi-gcc)")" \
  image
make -C project/example/xf16cam/gcc PRJ_EXTRA_SYMBOLS=-DNO_PTZ \
  CC_DIR="$(dirname "$(command -v arm-none-eabi-gcc)")" image_xz
```

The serial image is `project/example/xf16cam/image/xr872/xr_system.img`.
CI and Docker package the web update as `-ota.img`. When building by hand,
run the budget check after `image` and `image_xz` with the exact build variant.

```sh
python3 tools/xf16cam/check_image_budget.py --variant no_ptz \
  --image-dir project/example/xf16cam/image/xr872 --ota-output no_ptz-ota.img
```

For J11, use an empty `PRJ_EXTRA_SYMBOLS` and package with `--variant ptz`.
For Kement, use `PRJ_EXTRA_SYMBOLS="-DNO_PTZ -DXF16CAM_KEMENT"` for both
make commands and package with `--variant kement`. Name the output for
the selected board. Logging builds add `-DXF16CAM_NETLOG` and use the
matching `_netlog` variant.

## Kement 4 MiB flash layout

Kement uses compressed OTA with one running image. The full UART image
sets the partition offsets in the bootloader header.
The web updater strips the eight-byte `KEM4XZ01` marker before staging
the SDK package. The raw `xr_system_img_xz.img` lacks that marker and
must never be uploaded to a doorbell. The marker identifies a layout
and provides no authentication.

| Range in KiB (end exclusive) | Contents |
| --- | --- |
| 0–32 | Bootloader |
| 32–96 | SRAM-loaded application |
| 96–1493 | XIP application |
| 1493–1532 | WLAN sections |
| 1532–1536 | Guard space |
| 1536–1540 | OTA metadata |
| 1540–2564 | Compressed OTA staging |
| 2564–4088 | Unallocated (1,524 KiB) |
| 4088–4092 | XF16Cam settings |
| 4092–4096 | SDK system information |

The settings sectors can contain erased bytes or vendor records at first
boot. FDCM rewrites an incompatible sector on the first save. Unallocated
flash may still contain factory data. Erase it before allocating it to
another feature.

## A9 and PTZ 1 MiB flash layout

- `0-32 KiB`: bootloader and reserved space
- `32-96 KiB`: SRAM-loaded application
- `96-597 KiB`: XIP application
- `597-635 KiB`: WLAN firmware
- `635-636 KiB`: reserved primary-image growth
- `636-640 KiB`: guard space
- `640-644 KiB`: SDK OTA metadata
- `644-1016 KiB`: compressed, verified OTA staging image
- `1016-1020 KiB`: XF16Cam configuration (FDCM)
- `1020-1024 KiB`: SDK system information

An upload is written directly to the staging area in 2 KiB pieces. It is not
selected by the bootloader until its image structure and MD5 have passed SDK
verification, so a failed or interrupted upload leaves the current firmware
bootable. Do not upload the full serial image through the web page.

CI additionally requires at least 8 KiB free in the SRAM-loaded app slot and
64 KiB free in both the XIP and compressed-OTA areas. This prevents ordinary
feature growth from silently consuming the final usable bytes. A symbol-placement
check also requires the flash identity query to remain in SRAM and uninlined,
preventing code from disabling XIP while it is executing from flash.
