# Stream formats and clients

[XF16Cam](../README.md) · [HTTP API](../FEATURES.md) · [A9 flashing](flashing.md)

Choose **RTSP** or **Browser video** on the Live tab. A mode change saves
the setting and reboots the camera. Replace `<camera-ip>` with its LAN address.

## VLC and FFmpeg

Open `rtsp://<camera-ip>:8554/stream` in VLC and select RTP over RTSP (TCP).
The camera sends JPEG video and, on A9 and J11, PCMU audio. The player must
support interleaved TCP. A recorder that requires H.264 cannot use this feed directly.

Replace the example IP with your own. Use FFplay to preview or FFmpeg to
save one minute without re-encoding.

```sh
ffplay -rtsp_transport tcp rtsp://192.168.4.1:8554/stream
ffmpeg -rtsp_transport tcp -i rtsp://192.168.4.1:8554/stream -t 60 -c copy camera.mkv
```

## Browser and MJPEG clients

Select **Browser video** and open `http://<camera-ip>/`. The web console
plays microphone audio separately. The MJPEG URL carries video only.

| Client | MJPEG input |
| --- | --- |
| Synology Surveillance Station | User-defined HTTP camera, port `80`, path `/stream.mjpeg` |
| Home Assistant | MJPEG camera URL `http://<camera-ip>/stream.mjpeg` |

Surveillance Station's browser viewer can show intermittent black frames
with RTP/JPEG over RTSP. HTTP MJPEG is the better starting point there.
