#!/usr/bin/env bash
set -euo pipefail
cd "$(dirname "$0")/../.."
app=project/example/xf16cam
out=$(mktemp -d)
trap 'rm -rf "$out"' EXIT
"${CC:-cc}" -std=c11 -Wall -Wextra -Werror -O1 -g -fno-omit-frame-pointer \
    -fsanitize=address,undefined -fno-sanitize-recover=all \
    -Iinclude -I"$app" tests/xf16cam/test_rtsp_parser.c \
    "$app/xf16cam_rtsp_parser.c" -o "$out/test_rtsp"
"$out/test_rtsp"
"${CC:-cc}" -std=c11 -Wall -Wextra -Werror -O1 -g -fno-omit-frame-pointer \
    -fsanitize=address,undefined -fno-sanitize-recover=all \
    -I"$app" tests/xf16cam/test_audio_ring.c -o "$out/test_audio"
"$out/test_audio"
"${CC:-cc}" -std=c11 -Wall -Wextra -Werror -O1 -g -fno-omit-frame-pointer \
    -fsanitize=address,undefined -fno-sanitize-recover=all \
    -I"$app" tests/xf16cam/test_diag.c -o "$out/test_diag"
"$out/test_diag"
"${CC:-cc}" -std=c11 -Wall -Wextra -Werror -O1 -g -fno-omit-frame-pointer \
    -fsanitize=address,undefined -fno-sanitize-recover=all \
    -I"$app" tests/xf16cam/test_capture_stall.c -o "$out/test_capture_stall"
"$out/test_capture_stall"
# The XR872 ioctl ABI passes a pointer in a 32-bit argument. The host
# stub checks commands only and never dereferences that argument.
for board in a9 kement; do
    flags=()
    if [[ $board == kement ]]; then flags=(-DNO_PTZ -DXF16CAM_KEMENT); fi
    "${CC:-cc}" -std=c11 -Wall -Werror -O1 -g -fno-omit-frame-pointer \
        -fsanitize=address,undefined -fno-sanitize-recover=all \
        "${flags[@]}" -Wno-pointer-to-int-cast -D__CONFIG_CHIP_ARCH_VER=2 -D__CONFIG_CHIP_XR872 \
        -Iinclude -Iinclude/driver/cmsis -I"$app" -I"$app/gcc" tests/xf16cam/test_sensor.c \
        "$app/xf16cam_sensor_tables.c" -o "$out/test_sensor"
    "$out/test_sensor"
done
"${CC:-cc}" -std=c11 -Wall -Wextra -Werror -O1 -g -fno-omit-frame-pointer \
    -fsanitize=address,undefined -fno-sanitize-recover=all \
    -Iinclude -I"$app" tests/xf16cam/test_kement_ota.c -o "$out/test_kement_ota"
"$out/test_kement_ota"
python3 tests/xf16cam/test_image_budget.py
PYTHONPATH=tools/xf16cam python3 -B tests/xf16cam/test_mjpeg.py
PYTHONPATH=tools/xf16cam python3 -B tests/xf16cam/test_soak_report.py
