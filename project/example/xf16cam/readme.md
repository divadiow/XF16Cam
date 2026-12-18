# XF16Cam developer notes

[Project overview](../../../README.md) · [Hardware guide](../../../docs/hardware.md) ·
[Flashing guide](../../../docs/flashing.md)

This standalone application turns the XF16/XR872ET-family camera JPEG path into
browser MJPEG or RTSP for up to three viewers without PSRAM.

- First boot starts the open setup AP `XF16CAM` at `192.168.4.1`.
- The setup AP is intentionally unauthenticated; anyone in radio range can
  access its web and media services while AP mode is active.
- Its DHCP server leases `192.168.4.100` to the setup client.
- Open `http://192.168.4.1/` to scan for Wi-Fi and save STA credentials.
- The same page accepts a streamed, verified OTA image and then reboots.
- OTA has been validated end-to-end on XR872 hardware, including retained Wi-Fi
  settings, camera reprobe, audio restart, and management-page recovery.
- Saved settings use a dedicated FDCM sector and survive firmware reflashing.
- Schema-1 settings migrate in place with network and media choices preserved;
  resolution starts conservatively at QVGA because its old reserved byte was undefined.
- Leaving the password blank for the currently saved secured SSID preserves
  that credential; a blank password for a different SSID selects an open network.
- A failed STA connection falls back to the open setup AP.
- Serial recovery: `wifi ap` or `wifi sta <ssid> <password>` saves the same
  configuration as the web page and reboots without exposing the password.
- The serial `upgrade` command is an unconditional last-resort BootROM handoff;
  it remains available even if media, storage, or configuration state is stuck.
- `ptz_netlog`, `kement_netlog` / `no_ptz_netlog` builds (`XF16CAM_NETLOG`) mirror the whole
  console to a UDP broadcast on port 5514 and to `GET /api/log`, for boards
  whose serial pins are not reachable. Run `python tools/xf16cam/udplog.py`
  on a PC in the same network to receive it; the UART output is unchanged.
- Stream: `rtsp://<device-ip>:8554/stream`
- The responsive web console has Live, Network, Storage, and System tabs, with
  a focal embedded MJPEG view that can switch exclusively with RTSP mode.
- Browser MJPEG frames are terminated as standalone, immutable JPEG images;
  both web and RTSP clients finish sending one frame before the next capture.
- Device information reports flash identity, the board pin map, uptime,
  SDK-cached boot cause, and chip temperature (XR872ET on Kement, XF16 on A9).
- Runtime diagnostics retain the minimum spare stack values for the HTTP,
  audio, and board workers.
- Demand-started AMIC capture publishes PCMU silence during its 2.1-second
  analogue settling period, preserving the media clock before live samples.
- Browser MJPEG reconnects after a transient failure, and transmit-only MJPEG
  and PCMU workers detect a closed browser without waiting for TCP retries.
- On the A9, press PA15 to change video mode. Hold PA20 for three seconds
  to restore the setup AP. PA21 stays lit once services start.
- On the J11, PB19 restores the setup AP. PB20 is a white lamp and turns
  off after startup. There is no mode button or hibernation option.
- An optional one-bit SD card can be mounted, inspected, and safely ejected from
  the web page. Camera and storage share the PA23 rail through reference-counted
  ownership; the page reports total/free space and can explicitly format FAT32.
- Transport: RTP/JPEG (RFC 2435) interleaved over RTSP/TCP
- RTSP input is framed across fragmented/coalesced TCP reads, rejects unsupported
  transports, accepts case-insensitive RTSP header/transport tokens, and applies
  bounded connection and send waits.
- Image: 320 x 240 by default, with persistent native 640 x 480 selection for
  VGA-capable landscape sensors; SP0828 remains portrait 240 x 320. JPEG quality 60.
- Sensor probing and driver dispatch use a small descriptor registry and one
  register-table backend; adding a compatible sensor does not require changes
  to the shared camera core.
- A missing or unsupported sensor is non-fatal: Wi-Fi, HTTP setup, OTA, audio,
  SD management, and diagnostics remain available while video services report
  that the camera is offline.

## Camera sensors

- GC0328 (`0x9d`): factory QVGA table, hardware validated on XF16.
- GC0329 (`0xc0`): exact XF16 factory 24 MHz VGA table, hardware validated on
  XF16; QVGA is the default and native VGA is selectable.
- GC0308 (`0x9b`): compacted XR872 SDK VGA table, QVGA by default with selectable
  native VGA; compiled but awaiting matching-sensor validation.
- GC0309 (`0xa0`): exact XF16 factory 24 MHz VGA table, hardware validated on
  XF16; QVGA is the default and native VGA is selectable.
- GC0310 (ID `0xa3:0x10`): exact XF16 factory 24 MHz VGA table, hardware
  validated on XF16; QVGA is the default and native VGA is selectable.
- GC0311 (`0xbb`): exact XF16 factory 24 MHz VGA table, hardware validated on
  XF16; QVGA is the default and native VGA is selectable.
- GC0312 (ID `0xb3:0x10`): exact XF16 factory 24 MHz VGA table, hardware
  validated on XF16; QVGA is the default and native VGA is selectable.
- HI704 (`0x96`): factory FTY/X5/X6 VGA table, hardware validated on XF16;
  QVGA is the default, native VGA is selectable, and its profile selects the
  sensor's required rising PCLK edge.
- OV7670 (ID `0x76:0x73`): QVGA by default, selectable VGA. The sensor
  supplies VGA YUYV and the XR872 JPEG scaler produces QVGA. Hardware
  validation is pending, including the rising PCLK edge and colour order.
- OV7690 (ID `0x76:0x91`): exact XF16 factory 24 MHz VGA table, QVGA by default
  with selectable native VGA; compiled but awaiting matching-sensor validation.
- SP0A19 (`0xa6`): exact XF16 factory 24 MHz VGA table, hardware validated on
  XF16; QVGA is the default and native VGA is selectable.
- SP0A20 (`0x2b`): factory HQT6 VGA table, hardware validated on XF16; QVGA is
  the default and native VGA is selectable.
- SP0A39 (ID `0x0a:0x39`): exact XF16 factory 24 MHz VGA table, QVGA by default
  with selectable native VGA; community validated on an XF16 PTZ, with target
  A9 validation still pending.
- SP0828 (`0x0c`): factory FTY/X5/X6 24 MHz portrait table at 240 x 320;
  hardware validated on XF16.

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

For VLC, force RTSP-over-TCP if it does not select it automatically. For
FFmpeg/ffplay use `-rtsp_transport tcp`.

All sensors, including GC0328, use the same probe and retrying table loader;
GC0328 retains its validated power-cycle, register-delay, and settle timings.
The 104,046-byte capture arena is the checked worst-case bound for one aligned
100 KiB JPEG buffer and contains no YUV framebuffer. Still capture keeps that
buffer immutable while a frame is transmitted, so the larger per-frame ceiling
costs slightly less SRAM than the former pair of 50 KiB buffers.
Frames are acquired one at a time so a slow network client cannot race the
hardware encoder and observe a buffer while it is being overwritten.
The shared PA23 camera/SD rail, capture arena, and AMIC are demand-driven: boot
probes the sensor, then releases resources. Camera and mounted storage hold
separate rail references; ejecting the card permits power-down when media is idle.
XF16Cam owns camera power, CSI/JPEG, and its media listeners; the SDK platform
starts the underlying Wi-Fi/lwIP services. `PRJCONF_CONSOLE_EN` remains enabled
for serial recovery and reflashing.

## Confirmed XF16 hardware

- Camera CSI: PA0-PA11; camera control: PA14; camera power rail: PA23
- Factory status LED in case of NO_PTZ version: PA21; mode button: PA15; setup/reset button: PA20
- White/fill/"luming" LED in case of PTZ version: PB20; no mode button; setup/reset button: PB19
- IR illumination LED in case of PTZ version: PA22
- Microphone: XR872 internal codec analog microphone (AMIC) input, not a GPIO
- SD card: PB16 CMD, PB17 D0, PB18 CLK
- Console: PB0 TX, PB1 RX; SPI flash: PB2-PB7

The button pins and roles were recovered from the factory application's board
configuration. Both inputs are active-low and use internal pull-ups.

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

Run this from the repository root with the camera's IP address.

```sh
python tools/xf16cam/soak_wifi.py 192.168.1.105 --hours 24 --web --ping failure > wifi.jsonl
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
Ubuntu 22.04. Each run uploads an `xf16cam-<variant>-xr872` artifact containing:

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
python3 tools/xf16cam/check_image_budget.py --variant kement \
  --image-dir project/example/xf16cam/image/xr872 --ota-output kement-ota.img
```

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

## Battery and power-management plan

Factory-firmware analysis identifies PA16/ADC6 as the battery-divider input
(2.5 V ADC reference, approximately 1.7:1 divider) and PA20 as wake input 6.
The factory averages ten ADC samples after dropping the minimum and maximum,
warns at 3.4 V, and hibernates after repeated readings at or below 3.3 V.
PA23 controls the camera/peripheral rail; it is not a main battery relay.
No reliable charger-status GPIO has been found, and PA21 is the status LED.

The System tab can take an explicit raw/approximate millivolt reading from
PA16 and can enter hibernation on request; PA20 is configured as its falling-edge
wake source. Charging state remains unknown. XF16Cam deliberately does not yet
estimate battery percentage or sleep automatically. The ADC display uses the
median of eleven conversions: hardware testing found occasional analogue
outliers while Wi-Fi, camera and AMIC were active, whereas the median tracked
the attached battery consistently. A missing battery can produce a zero, floating, or
charger-regulated ADC value, so copying the factory cutoff before calibration
could make USB-powered devices repeatedly hibernate. The safe implementation
order is:

1. Add read-only PA16 raw/millivolt telemetry and report charging as unknown.
   (Implemented; calibration pending.)
2. Add explicit hibernation with PA20 wake. (Implemented; battery-hardware
   validation and wake-reason diagnostics pending.)
3. Make AMIC capture and the camera rail demand-driven. (Implemented.)
4. Treat OTA, settings/SD writes, and active media clients as sleep inhibitors.
5. Calibrate against a multimeter with the battery attached, then enable
   percentage estimates and repeated-sample low-voltage hibernation.

These features can remain local to XF16Cam; the current SDK already provides
standby, hibernation, wake-I/O, wake-timer, and wake-reason APIs.
