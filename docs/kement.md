# Kement XR872ET camera experiment

[Builds](../README.md#which-build-do-i-need) · [Streaming](streaming.md) · [Flash layout](../project/example/xf16cam/readme.md#kement-4-mib-flash-layout)

The `kement` target brings up the parallel camera on the XR872ET doorbell
PCB with 4 MiB flash. It provides video at 320 × 240 and 640 × 480.
Doorbell functions are unimplemented. Audio, SD, battery monitoring and
hibernation are disabled.

## Flash layout and setup

Back up the entire flash before installation. XF16Cam uses the last two
sectors for settings and can overwrite the factory device ID even if you
only write the firmware image. A full erase is optional.

- **First installation over UART** — write the full `kement` or
  `kement_netlog` image at address zero.
- **Web updates** — use the Kement `-ota.img` from the build artifact.
  Keep power connected until the doorbell restarts.

Join **XF16CAM** and open [192.168.4.1](http://192.168.4.1/) to set up Wi-Fi.
The A9 wiring and button instructions do not apply to the doorbell.

## Sensor and picture settings

An OV ID of `76:73` is consistent with both OV7670 and OV7675. The ribbon
marking, reset registers and PA22 level do not reliably distinguish them.
**Live** shows the active profile and the PA22 level that produced a response.
In `/api/system`, look for `cam.name`, `ov.profile` and `ov.path`.

| Profile | When to use it |
| --- | --- |
| Standard | Dim scenes where shadow detail matters more than frame rate. |
| Fast | Motion and everyday use. |
| Tuned | Good lighting. It can look sharper but lose shadow detail. |
| Factory | Compare the factory video settings for the detected PA22 level. |

**Rotate 180 degrees** saves the orientation for MJPEG and RTSP and
reboots the board. Factory uses its own orientation. The saved setting
applies again when you select Standard, Fast or Tuned.

Factory selects a register sequence by PA22 level. Its native video
size is 640 × 480. The 320 × 240 mode scales down that VGA picture.

## Sensor bus and probe

The sensor uses I²C0 on PA19 (SCL) and PA20 (SDA), PA22 for sensor control
and PA0–PA11 for video. The doorbell build leaves PA23 alone.

The driver probes with PA22 low first. After an unsuccessful scan it
restarts I²C and retries the OV probe with PA22 high. In the SCCB log,
`read_ok` describes the transaction. A returned ID of `ff/ff` is no match.

| Address | Registers | Probe |
| --- | --- | --- |
| `0x21` | `0A/0B` | OV, requires `76:73` |
| `0x21` | `F0/F1` | GalaxyCore, including GC0328C under the GC0328 name |
| `0x52` | `00/01` | BG0323 diagnostics only, no driver |
