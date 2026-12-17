# XF16Cam

[![Build XF16Cam](https://github.com/divadiow/XF16Cam/actions/workflows/build-xf16cam.yml/badge.svg)](https://github.com/divadiow/XF16Cam/actions/workflows/build-xf16cam.yml)

XF16Cam runs on the original **1 MiB XF16 A9**. Watch in a browser or use
RTSP with VLC, FFmpeg or a recorder. The camera works on your LAN without a
cloud account, PSRAM or an SD card.

## Which build do I need?

Download the artifact for your board from a successful [Actions run](https://github.com/divadiow/XF16Cam/actions/workflows/build-xf16cam.yml).
Use the full `.img` for UART and the smaller `-ota.img` for web updates.

| Artifact variant | Board | When to use it |
| --- | --- | --- |
| **`no_ptz`** | **Original fixed A9** | Everyday use. Start here for a 1 MiB A9. |
| `no_ptz_netlog` | Fixed A9 | Troubleshooting without a serial cable |
| `ptz` | J11 motorised board | Motor and IR controls. Requires matching flash wiring. |
| `ptz_netlog` | J11 motorised board | J11 with network logging |
| `kement` | Kement XR872ET doorbell | 4 MiB, experimental video only |
| `kement_netlog` | Kement XR872ET doorbell | Same camera profile with network logging |

**Never install a PTZ image on a fixed A9.** The motor driver uses pins that
the A9 needs for its flash. The updater cannot tell these boards apart.
The logging builds broadcast console output on UDP port 5514 and expose
`/api/log`. Use them only on a private test network.

<table>
  <tr>
    <td width="74%"><img src="docs/images/xf16cam-web-console.png" alt="XF16Cam desktop web console showing a GC0311 at 640 x 480"></td>
    <td width="26%"><img src="docs/images/xf16cam-web-console-mobile.png" alt="XF16Cam responsive mobile web console"></td>
  </tr>
  <tr>
    <td align="center">Desktop live view</td>
    <td align="center">Responsive phone layout</td>
  </tr>
</table>

Choose browser video for a live picture and microphone audio in the web
interface. Choose RTSP for a player or recorder. Changing mode reboots the
camera. Up to three viewers can connect in the selected mode. They share one
JPEG buffer, so a slow connection can reduce the frame rate for everyone.

## Kement XR872ET doorbell

On one Kement XR872ET reporting OV ID `76:73`, 0.17.27 delivered browser video at
320×240 and 640×480. If 0.17.26 detects the sensor but the frame count
stays at zero, update to 0.17.27 or later for the Kement sync fix.
**Kement 0.17.36 requires a one-time UART installation** when coming
from factory firmware or XF16Cam 0.17.35 and earlier. Both `kement` and
`kement_netlog` now require 4 MiB flash. Check the capacity and save a
full backup before writing. Flash the complete serial `.img` at address
zero. Avoid a whole-chip erase to preserve the factory records at the end
of flash. Settings have moved, so expect to set up Wi-Fi again.

For subsequent updates use the matching Kement `-ota.img` from the build
artifact. The web updater checks the layout before erasing the staging
area. Never use a Kement image on an A9 or PTZ board.

Both factory images select I2C0 on PA19 (SCL) and PA20 (SDA), with PA22
pulsed high then low before probing. The parallel camera bus uses PA0–PA11.
We have yet to confirm how the camera supply and doorbell power latch work.
The build leaves PA23 alone and does not drive the A9 LEDs or read its buttons.
Audio, SD, battery measurement and hibernation are disabled. Use the web
console or the serial command **wifi ap** to return to setup mode.

Check the serial log for the detected sensor and frame size. A working
web page alone does not confirm video. Test a JPEG and an RTSP stream,
then reconnect after the camera has been idle.

### Kement sensor identification

The two factory dumps contain probes for GC0328C, BG0323, OV7670 and
OV7675. XF16Cam includes GC0328C under the GC0328 name. BG0323 has
diagnostic reads only.

On Kement, **Live** shows the OV ID, the PA22 level that worked and
the active profile. A successful read of `76:73` fits both models.
From 0.17.35, `/api/system` reports `cam.name` as `OV 76:73`. Read
`ov.profile` for the active settings and `ov.path` for the PA22 level.

Both the YXK-T15 marked 7675 and the YXK-T18 marked 7670 reported
`01/0D` at registers 1E and 3A after reset. The T15 responded with PA22
low and the T18 needed the high retry. Neither observation identifies
the chip. From 0.17.31 **Live** shows the raw 1E/3A/3D values instead
of guessing a model. Choose a profile by the picture it produces.

Both modules use the same OV driver. From 0.17.33 the Live page names
the profiles by use. Existing selections and API values still work.

| Live profile | Previous name | When to use it |
| --- | --- | --- |
| Standard | OV7670 | Start here for dim scenes. The slower frame rate can show more shadow detail. |
| Fast | OV7670 Fast | Try this for motion and everyday use. Both tested modules delivered usable video. |
| Tuned | OV7675 | Alternative exposure and colour tuning. It can look sharper in good light but lose shadow detail. |
| Factory | — | Compare the factory video settings for the detected PA22 level. |

If the picture is upside down, choose **Rotate 180 degrees** on Live.
This saves the setting for MJPEG and RTSP and reboots the doorbell.
Factory uses its own orientation. Your saved rotation returns when you
switch back to Standard, Fast or Tuned.

### Comparing factory video

Choose **Factory** at 640x480 to try the video startup settings from
the two Kement Z26 dumps. The PA22 level that returned the ID selects
the register sequence (low at file offset `0xfee1f`, high at `0xfe4f3`).
This profile uses the factory pixel clock edge and JPEG quality 36.
It skips XF16Cam's colour adjustments. At 320x240 XF16Cam scales the
VGA picture down. The factory 320x240 sequence serves the QR scanner.
Automatic day/night switching is outside this comparison.

The T15 delivered about 15 fps on the low path. Forcing the high sequence
on that module produced black frames despite a zero error count. The
high sequence still needs testing on the T18. If video is black, select
**Standard** on Live.

To change profiles over HTTP, POST `profile=std`, `fast`, `tuned` or
`factory` to `/api/ov-profile`. The older values `ov7670` and `ov7675`
still select Standard and Tuned. A change reboots the doorbell.

If no sensor matches, changing profiles cannot bypass detection. Collect
the SCCB lines from UART or the network log. From 0.17.29, Kement
restarts I²C after a failed scan and retries just the OV pair with PA22
high, as the factory firmware does. The line after **retry OV with PA22
high** shows the second result. XF16Cam still requires a successful
76:73 match before loading either profile. Only interpret a byte
when its corresponding read_ok flag is 1. The checks read OV PID/VER at
address 0x21, registers 0A/0B, GC registers F0/F1 at the same address,
and BG registers 00/01 at 0x52. The factory BG path accepts 03:23 or 03:28.

## Is this your A9?

> [!WARNING]
> **A9 describes a product style, not a chipset.** Near-identical cameras have
> shipped with incompatible Beken and Taixin processors. Do not flash XF16Cam
> merely because the case or listing says “A9”.

The supported board has an IC marked `XF16`, commonly with the second line
`PB380EA6341`, a 1 MiB (8 Mbit) SOIC-8 SPI flash, a microSD slot, two side
buttons, and an 18-pin camera-module connector. One known PCB revision is
marked `J9_001_V1.2_20221222`; markings may vary.

<table>
  <tr>
    <td><img src="docs/images/a9-xf16-camera-side.jpg" alt="A9 XF16 PCB camera and microphone side"></td>
    <td><img src="docs/images/a9-xf16-processor-side.jpg" alt="A9 XF16 PCB processor and microSD side"></td>
  </tr>
  <tr>
    <td align="center">Camera, microphone, and module connector</td>
    <td align="center">XF16, microSD slot, USB, and side buttons</td>
  </tr>
</table>

Factory firmware calls this an ET 1 MiB-flash target and contains several
XR872ET board-profile strings. ROMs recovered from an XF16 A9 and a known
XR872ET device have also matched. The evidence therefore points to a custom
68-pin **XR872ET-family implementation**, not a literal package-for-package
rebadge of the catalogue QFN40 XR872ET. It runs at 240 MHz and this camera has
no PSRAM. See the [hardware guide](docs/hardware.md) for the evidence, pin map,
and more identification detail.

## Getting started

1. Open the camera and confirm the XF16 marking and 1 MiB board layout above.
2. Follow the [serial flashing guide](docs/flashing.md) to make a full factory
   backup and write the **complete** `xf16cam-no_ptz-xr872-v<version>.img` with
   [Easy Flasher](https://github.com/openshwprojects/BK7231GUIFlashTool/releases/latest)
   in `XR872` mode. On these boards, the flashing UART is routed through the
   micro-USB connector's D- and D+ contacts; it is not a USB data interface.
3. After first boot, join the open Wi-Fi network `XF16CAM`. The camera is
   `192.168.4.1` and gives the connected setup device `192.168.4.100`.
4. Open `http://192.168.4.1/`, scan for your Wi-Fi network, enter its password,
   and save. The camera reboots into station mode; the web console remains
   available at its new address.
5. Select **Browser video** in the Live page, or open the default RTSP stream at:

   ```text
   rtsp://<camera-ip>:8554/stream
   ```

   VLC and FFmpeg should use RTSP-over-TCP. In FFmpeg/ffplay, add
   `-rtsp_transport tcp`.

Until tagged releases are introduced, complete serial and compressed OTA images
are available from successful [GitHub Actions builds](https://github.com/divadiow/XF16Cam/actions/workflows/build-xf16cam.yml).
Workflow artifacts are retained for 14 days. The [developer notes](project/example/xf16cam/readme.md)
also cover a reproducible Linux build.

## A9 buttons and LEDs

| Control | XF16Cam function |
| --- | --- |
| PA15 mode button | Press and release to switch Browser MJPEG ↔ RTSP, save the choice, and reboot. |
| PA20 setup button | Hold for 3 seconds to restore the open `XF16CAM` setup AP and reboot. It is also configured as the hibernation wake input. |
| PA21 status LED | Blinks while starting, stays on when services are ready, and turns off for hibernation. This is usually the blue LED on the tested A9. |
| Red LED | Not controlled or characterised by XF16Cam; it may be part of the board's power/charging circuit. |

The same media and setup operations are available from the web console. PA20
remains the physical wake control after manual hibernation.

## Supported camera sensors

The camera probes the sensor at startup. Check the System tab or the UART
boot log to see which driver it selected.

| Validation status | Sensors |
| --- | --- |
| Hardware-tested on the XF16 A9 | GC0328, GC0329, GC0309, GC0310, GC0311, GC0312, HI704, SP0A19, SP0A20, SP0828 |
| Included; matching A9 hardware still needed | GC0308, OV7670, OV7690, SP0A39 |

SP0A39 has additionally been community-tested on a different XF16 PTZ camera,
but not yet on the target A9 board; that report covers sensor video, not PTZ or
IR control. Most landscape sensors default to 320 × 240; native 640 × 480 is
selectable on supported VGA sensors. SP0828 uses its native portrait 240 × 320
mode. The [hardware guide](docs/hardware.md#camera-sensors) lists IDs and
per-sensor resolution support.

## Investigating a restart

Check **System** or `GET /api/system` before cycling power. The boot reason
describes the current boot. From 0.17.25, `previous` contains the last valid
SRAM record from a warm reset, or `null` if unavailable. Retention on A9
hardware is still under test. No diagnostic data is written to flash.

- `feed_ms` and `board_ms` are the last watchdog feed and board poll.
  `capture_ms` and `frame_ms` mark the last capture attempt and completed JPEG.
  These are 32-bit millisecond ticks from the previous boot. Zero can mean
  the event never occurred. An idle camera can go hours without a frame.
- `clients` is sampled at the last feed. `canary` flags a compiler stack
  guard failure. `exception` is the Cortex-M exception number. For a fault,
  save `pc`, `lr` and `cfsr` with the exact firmware build. A watchdog timeout
  alone does not supply a fault frame.

Each boot replaces the record. Save the JSON before rebooting again.
The Wi-Fi soak logger includes it in new runs.

## Current limitations

- The fixed A9 is the reference board. J11 builds are cross-compiled here.
  We still need hardware reports for the motors and IR controls.
- The setup AP, HTTP console, RTSP stream, configuration, and OTA endpoint have
  no authentication or TLS. Use this research firmware only on a trusted local
  network; anyone who can reach it can view, configure, or update it.
- Browser MJPEG and RTSP cannot run simultaneously, and
  the RTSP server supports interleaved TCP transport only.
- SD-card management works, but still-photo and video recording are not yet
  implemented.
- Battery voltage is approximate and uncalibrated. Charging state, percentage,
  automatic low-voltage cutoff, and the red LED remain unknown.
- OTA images are structurally checked and MD5-verified, but are not
  cryptographically signed.

## Documentation and research

- [Hardware identification, pin map, sensors, and power notes](docs/hardware.md)
- [Backup, serial flashing, first boot, recovery, and OTA](docs/flashing.md)
- [Build, architecture, memory budget, and sensor-driver notes](project/example/xf16cam/readme.md)
- [Long-running XF16 A9 investigation on Elektroda](https://www.elektroda.com/rtvforum/topic4074636.html)
- [Camera-module and sensor identification research](https://www.elektroda.com/rtvforum/topic4121965.html)
- [XRADIO Skylark SDK](https://github.com/XradioTech/xradio-skylark-sdk)

The teardown photographs above were made by `divadiow` during the original
XF16 investigation. See the [image provenance notes](docs/images/README.md).
