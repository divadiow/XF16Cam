# XF16Cam

[![Build XF16Cam](https://github.com/divadiow/XF16Cam/actions/workflows/build-xf16cam.yml/badge.svg)](https://github.com/divadiow/XF16Cam/actions/workflows/build-xf16cam.yml)

XF16Cam is experimental firmware for the **1 MiB XF16 A9**. It streams
the hardware JPEG encoder's output over HTTP or RTSP, with PCMU audio
from the onboard microphone. No PSRAM, SD card or cloud service is required.

The fixed A9 is the reference board. Watchdog resets during extended
streaming are still under investigation.

[Identify your board](#is-this-your-a9) · [Choose a build](#which-build-do-i-need) · [Flash an A9](docs/flashing.md) · [Kement camera](docs/kement.md)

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

## Is this your A9?

Open the case and look for **XF16** on the main chip and an **8 Mbit (1 MiB)**
SPI flash chip. Beken and Taixin cameras can look identical from the outside
and need different firmware. Compare the [board markings and pinout](docs/hardware.md)
before connecting a serial adapter.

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

## Which build do I need?

[Build from source](project/example/xf16cam/readme.md#linux-build) or use
a [GitHub Actions artifact](https://github.com/divadiow/XF16Cam/actions/workflows/build-xf16cam.yml).
Select the run for the branch and commit you want. Artifacts expire after 14 days.

| Board | Build | With network logging |
| --- | --- | --- |
| **Fixed A9, 1 MiB** | **`no_ptz`** | `no_ptz_netlog` |
| J11 with motors, 1 MiB | `ptz` | `ptz_netlog` |
| [Kement XR872ET, 4 MiB (video experiment)](docs/kement.md) | `kement` | `kement_netlog` |

**Never flash a PTZ image on a fixed A9.** The J11 motor pins overlap the
A9 flash pins. The updater cannot distinguish these two boards.

Each download includes a full `.img` for UART and a compressed `-ota.img`
for the web updater. Choose a `_netlog` build only when you need the console
log over the network. It broadcasts on UDP port 5514 and serves `/api/log`.

## A9 setup

**Use a trusted network.** Anyone who can reach the camera can watch the
stream, change settings and install firmware. The setup network is open.

[Back up the A9 and flash the full image over UART](docs/flashing.md).
On the pictured board, the micro-USB data contacts carry UART signals.

The setup AP is `XF16CAM`. Open [192.168.4.1](http://192.168.4.1/) to
configure Wi-Fi. RTSP is the default. Select **Browser video** on the
Live tab for MJPEG.

| Viewer | Video mode | Address |
| --- | --- | --- |
| Web browser | Browser video | `http://<camera-ip>/` |
| MJPEG recorder | Browser video | `http://<camera-ip>/stream.mjpeg` |
| VLC or FFmpeg | RTSP over TCP | `rtsp://<camera-ip>:8554/stream` |

Changing mode reboots the camera. Up to three viewers share one JPEG buffer,
so a slow connection can reduce the frame rate for everyone.
See [stream formats and clients](docs/streaming.md).

On the fixed A9, press **Mode** to switch video modes. Hold **Setup** for
three seconds to restore the open setup network. See [buttons and LEDs](docs/hardware.md#buttons-and-leds).

## Supported camera sensors

Check **System** for the sensor detected at startup. The
[sensor table](docs/hardware.md#camera-sensors) lists probe IDs, resolutions
and which drivers have been tested on hardware. Most sensors start at
320 × 240. The SP0828 runs in portrait at 240 × 320.

## Current limitations

- SD support covers mounting, ejecting and formatting. Recording is external.
- Battery voltage is approximate. There is no automatic low-voltage shutdown.
- J11 motor and IR controls still need hardware confirmation.
- The Kement target covers the camera only. Doorbell functions are unimplemented.

## Reference

- [Controls and HTTP API](FEATURES.md)
- [Building, testing and flash layouts](project/example/xf16cam/readme.md)
- [Long-running XF16 A9 investigation on Elektroda](https://www.elektroda.com/rtvforum/topic4074636.html)
- [Camera-module and sensor identification research](https://www.elektroda.com/rtvforum/topic4121965.html)
- [XRADIO Skylark SDK](https://github.com/XradioTech/xradio-skylark-sdk)

The teardown photographs were made by `divadiow` during the original
XF16 investigation. See the [image provenance notes](docs/images/README.md).
